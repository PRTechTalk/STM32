#include "gc9a01_internal.h"
static gc9a01_bus_t bus;
static gc9a01_diagnostics_t diagnostics;
static uint8_t targets;
static bool ready, pending;
static uint32_t pending_start;
static gc9a01_profile_t profile;
const gc9a01_profile_t *GC9A01_GetProfile(void) { return &profile; }
static gc9a01_status_t record(gc9a01_status_t status, bool dma)
{
  if (status != GC9A01_OK) {
    diagnostics.last_error = status;
    ++diagnostics.transfer_errors;
    if (dma) ++diagnostics.dma_errors;
  }
  return status;
}
uint32_t gc9a01_millis(void) { return bus.millis ? bus.millis(bus.context) : 0U; }
uint32_t gc9a01_micros(void) { return bus.micros ? bus.micros(bus.context) : gc9a01_millis()*1000U; }
void gc9a01_delay(uint32_t ms) { if (bus.delay_ms) bus.delay_ms(bus.context,ms); }
const gc9a01_diagnostics_t *GC9A01_GetDiagnostics(void) { return &diagnostics; }
gc9a01_status_t GC9A01_Poll(bool *complete)
{
  if (!complete) return GC9A01_INVALID_ARGUMENT;
  *complete=false;
  if (!ready) return GC9A01_NOT_READY;
  if (!pending) { *complete=true; return GC9A01_OK; }
  if (bus.busy(bus.context)) {
    if (gc9a01_millis()-pending_start < bus.timeout_ms) return GC9A01_OK;
    bus.abort(bus.context);
    bus.select(bus.context,0);
    pending=false;
    *complete=true;
    return record(GC9A01_TIMEOUT,true);
  }
  pending=false;
  bus.select(bus.context,0);
  *complete=true;
  return record(bus.transfer_status(bus.context),true);
}
gc9a01_status_t GC9A01_Wait(void)
{
  uint32_t start=gc9a01_micros();
  bool complete=false;
  gc9a01_status_t result;
  do { result=GC9A01_Poll(&complete); } while(result==GC9A01_OK && !complete);
  profile.wait_us+=(uint32_t)(gc9a01_micros()-start);
  return result;
}
gc9a01_status_t GC9A01_Select(uint8_t mask)
{
  gc9a01_status_t result = GC9A01_Wait();
  if (result != GC9A01_OK) return result;
  if (!mask || (mask & ~bus.panel_mask)) return GC9A01_INVALID_ARGUMENT;
  targets = mask;
  return GC9A01_OK;
}
static gc9a01_status_t write_bytes(bool data, const uint8_t *bytes, uint32_t count)
{
  gc9a01_status_t result = GC9A01_Wait();
  if (result != GC9A01_OK) return result;
  if (!bytes || !count || count > 65535U) return GC9A01_INVALID_ARGUMENT;
  bus.data_mode(bus.context,data);
  bus.select(bus.context,targets);
  result = bus.write(bus.context,bytes,count);
  profile.bytes+=count;
  bus.select(bus.context,0);
  return record(result,false);
}
gc9a01_status_t gc9a01_command(uint8_t cmd) { return write_bytes(false,&cmd,1); }
gc9a01_status_t gc9a01_data(const uint8_t *data,uint32_t count) { return write_bytes(true,data,count); }
static void lcd_command(uint8_t cmd) { (void)gc9a01_command(cmd); }
static void lcd_command_data(uint8_t cmd,const uint8_t *data,uint32_t count)
{
  if (gc9a01_command(cmd)==GC9A01_OK && count) (void)gc9a01_data(data,count);
}
gc9a01_status_t GC9A01_SetWindow(uint16_t x0,uint16_t y0,uint16_t x1,uint16_t y1)
{
  if (x0>x1 || y0>y1 || x1>=240 || y1>=240) return GC9A01_INVALID_ARGUMENT;
  uint8_t x[] = {x0>>8,x0,x1>>8,x1};
  uint8_t y[] = {y0>>8,y0,y1>>8,y1};
  gc9a01_status_t result = gc9a01_command(0x2A);
  if (result==GC9A01_OK) result=gc9a01_data(x,4);
  if (result==GC9A01_OK) result=gc9a01_command(0x2B);
  if (result==GC9A01_OK) result=gc9a01_data(y,4);
  if (result==GC9A01_OK) result=gc9a01_command(0x2C);
  return result;
}
gc9a01_status_t GC9A01_WritePixels(const uint8_t *data,uint32_t count,bool async)
{
  if (!data || !count || count>65535U || (count&1U)) return GC9A01_INVALID_ARGUMENT;
  gc9a01_status_t result = GC9A01_Wait();
  if (result != GC9A01_OK) return result;
  if (!async || !bus.start_dma) return gc9a01_data(data,count);
  bus.data_mode(bus.context,true);
  bus.select(bus.context,targets);
  result=bus.start_dma(bus.context,data,count);
  pending=result==GC9A01_OK;
  pending_start=gc9a01_millis();
  if (pending) profile.bytes+=count;
  if (!pending) bus.select(bus.context,0);
  return record(result,true);
}
gc9a01_status_t GC9A01_Fill(uint16_t color)
{
  uint8_t pixels[480];
  for (unsigned i=0;i<sizeof(pixels);i+=2) { pixels[i]=color>>8; pixels[i+1]=color; }
  gc9a01_status_t result=GC9A01_SetWindow(0,0,239,239);
  for (unsigned y=0;y<240 && result==GC9A01_OK;++y) result=GC9A01_WritePixels(pixels,sizeof(pixels),false);
  return result;
}
gc9a01_status_t GC9A01_Init(const gc9a01_bus_t *config)
{
  if (!config || !config->write || !config->select || !config->data_mode ||
      !config->reset || !config->delay_ms || !config->millis ||
      (config->panel_mask!=GC9A01_LEFT && config->panel_mask!=GC9A01_BOTH) ||
      (config->start_dma && (!config->busy || !config->abort || !config->transfer_status)))
    return GC9A01_INVALID_ARGUMENT;
  if (pending) return GC9A01_NOT_READY;
  bus=*config;
  if (!bus.timeout_ms) bus.timeout_ms=100U;
  diagnostics=(gc9a01_diagnostics_t){0};
  profile=(gc9a01_profile_t){0};
  targets=bus.panel_mask;
  ready=true;
  bus.select(bus.context,0);
  bus.reset(bus.context,true); gc9a01_delay(10);
  bus.reset(bus.context,false); gc9a01_delay(20);
  bus.reset(bus.context,true); gc9a01_delay(120);
  /* Common GC9A01 initialization sequence, using RGB565 pixel format. */
  lcd_command(0xEF);
  const uint8_t eb[] = {0x14}; lcd_command_data(0xEB, eb, sizeof(eb));
  lcd_command(0xFE); lcd_command(0xEF);
  lcd_command_data(0xEB, eb, sizeof(eb));
  const uint8_t r84[] = {0x40}, r85[] = {0xFF}, r86[] = {0xFF}, r87[] = {0xFF};
  const uint8_t r88[] = {0x0A}, r89[] = {0x21}, r8a[] = {0x00}, r8b[] = {0x80};
  const uint8_t r8c[] = {0x01}, r8d[] = {0x01}, r8e[] = {0xFF}, r8f[] = {0xFF};
  lcd_command_data(0x84,r84,1); lcd_command_data(0x85,r85,1); lcd_command_data(0x86,r86,1);
  lcd_command_data(0x87,r87,1); lcd_command_data(0x88,r88,1); lcd_command_data(0x89,r89,1);
  lcd_command_data(0x8A,r8a,1); lcd_command_data(0x8B,r8b,1); lcd_command_data(0x8C,r8c,1);
  lcd_command_data(0x8D,r8d,1); lcd_command_data(0x8E,r8e,1); lcd_command_data(0x8F,r8f,1);
  const uint8_t b6[] = {0x00,0x20}, colmod[] = {0x05}, r90[] = {8,8,8,8};
  lcd_command_data(0xB6,b6,2); lcd_command_data(0x3A,colmod,1); lcd_command_data(0x90,r90,4);
  const uint8_t bd[] = {6}, bc[] = {0}, ff[] = {0x60,1,4};
  lcd_command_data(0xBD,bd,1); lcd_command_data(0xBC,bc,1); lcd_command_data(0xFF,ff,3);
  const uint8_t c3[] = {0x13}, c4[] = {0x13}, c9[] = {0x22}, be[] = {0x11};
  lcd_command_data(0xC3,c3,1); lcd_command_data(0xC4,c4,1); lcd_command_data(0xC9,c9,1);
  lcd_command_data(0xBE,be,1);
  const uint8_t e1[] = {0x10,0x0E}, df[] = {0x21,0x0C,0x02};
  lcd_command_data(0xE1,e1,2); lcd_command_data(0xDF,df,3);
  const uint8_t f0[] = {0x45,9,8,8,0x26,0x2A}, f1[] = {0x43,0x70,0x72,0x36,0x37,0x6F};
  lcd_command_data(0xF0,f0,6); lcd_command_data(0xF1,f1,6);
  lcd_command_data(0xF2,f0,6); lcd_command_data(0xF3,f1,6);
  const uint8_t ed[] = {0x1B,0x0B}, ae[] = {0x77}, cd[] = {0x63};
  lcd_command_data(0xED,ed,2); lcd_command_data(0xAE,ae,1); lcd_command_data(0xCD,cd,1);
  const uint8_t r70[] = {7,7,4,0x0E,0x0F,9,7,8,3}; lcd_command_data(0x70,r70,9);
  const uint8_t e8[] = {0x34}; lcd_command_data(0xE8,e8,1);
  const uint8_t r62[] = {0x18,0x0D,0x71,0xED,0x70,0x70,0x18,0x0F,0x71,0xEF,0x70,0x70};
  const uint8_t r63[] = {0x18,0x11,0x71,0xF1,0x70,0x70,0x18,0x13,0x71,0xF3,0x70,0x70};
  const uint8_t r64[] = {0x28,0x29,0xF1,0x01,0xF1,0x00,0x07};
  const uint8_t r66[] = {0x3C,0x00,0xCD,0x67,0x45,0x45,0x10,0x00,0x00,0x00};
  const uint8_t r67[] = {0x00,0x3C,0x00,0x00,0x00,0x01,0x54,0x10,0x32,0x98};
  const uint8_t r74[] = {0x10,0x85,0x80,0x00,0x00,0x4E,0x00};
  const uint8_t r98[] = {0x3E,0x07};
  lcd_command_data(0x62,r62,sizeof(r62)); lcd_command_data(0x63,r63,sizeof(r63));
  lcd_command_data(0x64,r64,sizeof(r64)); lcd_command_data(0x66,r66,sizeof(r66));
  lcd_command_data(0x67,r67,sizeof(r67)); lcd_command_data(0x74,r74,sizeof(r74));
  lcd_command_data(0x98,r98,sizeof(r98));
  lcd_command(0x21); /* Inversion on for common IPS modules. */
  const uint8_t madctl[] = {0x08}; lcd_command_data(0x36,madctl,1);
  lcd_command(0x11); gc9a01_delay(120U);
  lcd_command(0x29); gc9a01_delay(20U);

  return diagnostics.last_error;
}

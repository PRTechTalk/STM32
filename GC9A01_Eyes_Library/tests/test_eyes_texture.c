/* Integration test with simulated GC9A01 RAM and delayed DMA reads. */
#include "eyes.h"
#include "gc9a01_internal.h"
#include "studio_blue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t ram[2][240*240],saved[2][240*240];
static uint32_t clock_us,bytes_sent;
static uint8_t mask,command;
static bool data_mode,inflight,stalled;
static uint16_t x0,x1,y0,y1,x,y;
static const uint8_t *dma_ptr;
static uint32_t dma_count,dma_finish,dma_checksum;
static uint32_t checksum(const uint8_t *p,uint32_t n){uint32_t h=2166136261U;for(unsigned i=0;i<n;i++)h=(h^p[i])*16777619U;return h;}
static void pixels(const uint8_t *p,uint32_t n)
{
  assert(mask && command==0x2C && !(n&1));
  for(unsigned i=0;i<n;i+=2){assert(x<240&&y<240);for(unsigned e=0;e<2;e++)if(mask&(1U<<e))ram[e][y*240+x]=(uint16_t)((p[i]<<8)|p[i+1]);
    if(++x>x1){x=x0;if(++y>y1)y=y0;}}
  bytes_sent+=n;
}
static gc9a01_status_t write_spi(void *ctx,const uint8_t *p,uint32_t n)
{
  (void)ctx;assert(!inflight&&mask);clock_us+=3;
  if(!data_mode){assert(n==1);command=p[0];}
  else if(command==0x2A){assert(n==4);x0=(p[0]<<8)|p[1];x1=(p[2]<<8)|p[3];x=x0;}
  else if(command==0x2B){assert(n==4);y0=(p[0]<<8)|p[1];y1=(p[2]<<8)|p[3];y=y0;}
  else if(command==0x2C)pixels(p,n);
  return GC9A01_OK;
}
static gc9a01_status_t dma(void *ctx,const uint8_t *p,uint32_t n)
{
  (void)ctx;assert(!inflight);inflight=true;dma_ptr=p;dma_count=n;dma_checksum=checksum(p,n);dma_finish=clock_us+n/4+1;return GC9A01_OK;
}
static bool busy(void *ctx)
{
  (void)ctx;
  if(!inflight)return false;
  if(stalled||(int32_t)(clock_us-dma_finish)<0)return true;
  assert(checksum(dma_ptr,dma_count)==dma_checksum);pixels(dma_ptr,dma_count);inflight=false;return false;
}
static gc9a01_status_t status(void *ctx){(void)ctx;return GC9A01_OK;}
static void abort_dma(void *ctx){(void)ctx;inflight=false;}
static void select_panels(void *ctx,uint8_t m){(void)ctx;assert(!inflight);mask=m;}
static void mode(void *ctx,bool d){(void)ctx;assert(!inflight);data_mode=d;}
static void reset(void *ctx,bool h){(void)ctx;(void)h;}
static void delay(void *ctx,uint32_t t){(void)ctx;clock_us+=1000*t;}
static uint32_t ms(void *ctx){(void)ctx;return clock_us/1000;}
static uint32_t us(void *ctx){(void)ctx;return clock_us;}
static void frame(eyes_pose_t p)
{
  assert(Eyes_SetPose(p)==GC9A01_OK);uint32_t before=Eyes_GetStats()->frames;
  for(unsigned i=0;Eyes_GetStats()->frames==before;i++){
    assert(i<20000);clock_us+=100;
    assert(Eyes_Process()==GC9A01_OK);
    // DMA must be live across calls; the renderer never spins here.
  }
  assert(Eyes_IsIdle()&&!inflight);
}
int main(void)
{
  gc9a01_bus_t bus={.write=write_spi,.start_dma=dma,.busy=busy,.transfer_status=status,.abort=abort_dma,
    .select=select_panels,.data_mode=mode,.reset=reset,.delay_ms=delay,.millis=ms,.micros=us,.panel_mask=3};
  assert(GC9A01_Init(&bus)==GC9A01_OK);
  eyes_config_t cfg={&studio_blue,3,25,false};assert(Eyes_Init(&cfg)==GC9A01_OK);
  assert(Eyes_SetPose((eyes_pose_t){0,0,257,256})==GC9A01_INVALID_ARGUMENT);
  frame((eyes_pose_t){0,0,0,256});
  uint32_t first=bytes_sent;
  frame((eyes_pose_t){0,0,0,256});assert(bytes_sent==first);
  const eyes_pose_t poses[]={{8,3,0,256},{-25,-18,0,384},{70,60,0,128},{-70,-60,128,256},{0,0,256,256},{0,0,0,256},{12,-4,0,128}};
  for(unsigned n=0;n<sizeof(poses)/sizeof(poses[0]);n++){
    frame(poses[n]);memcpy(saved,ram,sizeof(ram));
    assert(Eyes_SetAsset(&studio_blue)==GC9A01_OK);frame(poses[n]);
    assert(memcmp(saved,ram,sizeof(ram))==0);
  }
  assert(Eyes_SetAsset(&studio_blue)==GC9A01_OK);frame((eyes_pose_t){0,0,0,256});
  FILE *fp=fopen("/tmp/stm32-studio-preview.ppm","wb");assert(fp);fprintf(fp,"P6\n480 240\n255\n");
  for(unsigned yy=0;yy<240;yy++)for(unsigned xx=0;xx<480;xx++){uint16_t c=ram[xx/240][yy*240+xx%240];uint8_t rgb[]={(uint8_t)((c>>11)*255/31),(uint8_t)(((c>>5)&63)*255/63),(uint8_t)((c&31)*255/31)};fwrite(rgb,1,3,fp);}fclose(fp);
  // Distinct right lid tables force independent panel transfers. Exercise the
  // layered fixed-iris path too, including a pupil larger than its neutral mask.
  eyes_asset_t asymmetric=studio_blue;
  int16_t right_lid[240];
  for(unsigned i=0;i<240;i++)right_lid[i]=studio_blue.panel[1].upper_open[i]+12;
  asymmetric.panel[1].upper_open=right_lid;
  for(unsigned fixed=0;fixed<2;fixed++){
    asymmetric.iris_fixed=fixed;
    assert(Eyes_SetAsset(&asymmetric)==GC9A01_OK);
    for(unsigned n=0;n<sizeof(poses)/sizeof(poses[0]);n++){
      frame(poses[n]);memcpy(saved,ram,sizeof(ram));
      assert(Eyes_SetAsset(&asymmetric)==GC9A01_OK);frame(poses[n]);
      assert(memcmp(saved,ram,sizeof(ram))==0);
    }
  }
  cfg.panel_mask=1;assert(Eyes_Init(&cfg)==GC9A01_OK);frame((eyes_pose_t){0,0,0,256});
  assert(GC9A01_GetDiagnostics()->dma_errors==0);
  // Deliberately stall DMA: Process must return, and later time out without hanging.
  assert(Eyes_SetAsset(&studio_blue)==GC9A01_OK);stalled=true;bool timed_out=false;
  for(unsigned n=0;n<300;n++){clock_us+=1000;gc9a01_status_t s=Eyes_Process();if(s==GC9A01_TIMEOUT){timed_out=true;break;}assert(s==GC9A01_OK);}
  assert(timed_out&&!inflight);
  puts("PASS: delayed DMA ownership, one/two asymmetric panels, fixed iris, unchanged-frame skip, delta/full pixel equality, pose bounds, timeout");
}

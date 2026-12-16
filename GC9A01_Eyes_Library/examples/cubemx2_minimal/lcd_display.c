/* Replace generated names and pins with resources from your CubeMX2 project. */
#include "lcd_display.h"
#include "gc9a01_stm32.h"
#include "eyes.h"
#include "studio_blue.h"
#include "main.h"
#include "mx_spi1.h"
#include "mx_gpio_default.h"

static gc9a01_stm32_t panel = {
  .cs_left={LCD_CS_LEFT_PORT,LCD_CS_LEFT_PIN},
  .cs_right={LCD_CS_RIGHT_PORT,LCD_CS_RIGHT_PIN},
  .dc={LCD_DC_PORT,LCD_DC_PIN},
  .reset={LCD_RST_PORT,LCD_RST_PIN},
  .panel_mask=GC9A01_BOTH,
  .use_dma=true
};

static gc9a01_status_t status;

gc9a01_status_t LCD_DisplayInit(void)
{
  gc9a01_bus_t bus;
  panel.spi=mx_spi1_gethandle();
  status=GC9A01_STM32_CreateBus(&panel,&bus);
  if(status==GC9A01_OK) status=GC9A01_Init(&bus);
  if(status==GC9A01_OK){
    const eyes_config_t config={&studio_blue,GC9A01_BOTH,25,true};
    status=Eyes_Init(&config);
  }
  return status;
}

gc9a01_status_t LCD_DisplayProcess(void)
{
  return Eyes_Process();
}

/* Merge this forwarding call into the application's existing SPI error callback. */
void HAL_SPI_ErrorCallback(hal_spi_handle_t *spi)
{
  if(spi==panel.spi) GC9A01_STM32_NotifyError(&panel);
}

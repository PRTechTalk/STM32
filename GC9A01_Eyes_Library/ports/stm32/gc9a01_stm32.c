#include "gc9a01_stm32.h"
static void pin_write(gc9a01_stm32_pin_t p, bool high)
{
#if GC9A01_STM32_HAL2
  HAL_GPIO_WritePin(p.port,p.pin,high ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
#else
  HAL_GPIO_WritePin(p.port,(uint16_t)p.pin,high ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}
static gc9a01_status_t write_spi(void *context,const uint8_t *data,uint32_t count)
{
  gc9a01_stm32_t *c=context;
#if GC9A01_STM32_HAL2
  return HAL_SPI_Transmit(c->spi,data,count,100U)==HAL_OK ? GC9A01_OK : GC9A01_IO_ERROR;
#else
  return HAL_SPI_Transmit(c->spi,(uint8_t *)data,(uint16_t)count,100U)==HAL_OK ? GC9A01_OK : GC9A01_IO_ERROR;
#endif
}
static gc9a01_status_t start_dma(void *context,const uint8_t *data,uint32_t count)
{
  gc9a01_stm32_t *c=context;
  c->transfer_error=false;
  /* On MCUs with D-cache, clean DMA source range in this adapter before start.
   * STM32C5 reference has instruction cache only. Never reuse this assumption on M7. */
  __DMB();
#if GC9A01_STM32_HAL2
  return HAL_SPI_Transmit_DMA(c->spi,data,count)==HAL_OK ? GC9A01_OK : GC9A01_IO_ERROR;
#else
  return HAL_SPI_Transmit_DMA(c->spi,(uint8_t *)data,(uint16_t)count)==HAL_OK ? GC9A01_OK : GC9A01_IO_ERROR;
#endif
}
static bool busy(void *context)
{
  gc9a01_stm32_t *c=context;
#if GC9A01_STM32_HAL2
  return HAL_SPI_GetState(c->spi)==HAL_SPI_STATE_TX_ACTIVE;
#else
  return HAL_SPI_GetState(c->spi)==HAL_SPI_STATE_BUSY_TX;
#endif
}
static gc9a01_status_t status(void *context)
{
  gc9a01_stm32_t *c=context;
#if !GC9A01_STM32_HAL2
  if (HAL_SPI_GetError(c->spi)!=HAL_SPI_ERROR_NONE) return GC9A01_IO_ERROR;
#endif
  return c->transfer_error ? GC9A01_IO_ERROR : GC9A01_OK;
}
static void abort_spi(void *context) { gc9a01_stm32_t *c=context; (void)HAL_SPI_Abort(c->spi); }
static void select_panels(void *context,uint8_t mask)
{
  gc9a01_stm32_t *c=context;
  pin_write(c->cs_left,!(mask&GC9A01_LEFT));
  if (c->panel_mask&GC9A01_RIGHT) pin_write(c->cs_right,!(mask&GC9A01_RIGHT));
}
static void data_mode(void *context,bool data) { gc9a01_stm32_t *c=context; pin_write(c->dc,data); }
static void reset_panels(void *context,bool high) { gc9a01_stm32_t *c=context; pin_write(c->reset,high); }
static void delay_ms(void *context,uint32_t ms) { (void)context; HAL_Delay(ms); }
static uint32_t millis(void *context) { (void)context; return HAL_GetTick(); }
void GC9A01_STM32_NotifyError(gc9a01_stm32_t *config) { if (config) config->transfer_error=true; }
gc9a01_status_t GC9A01_STM32_CreateBus(gc9a01_stm32_t *c,gc9a01_bus_t *bus)
{
  if (!c || !bus || !c->spi || !c->cs_left.pin || !c->dc.pin || !c->reset.pin ||
      (c->panel_mask!=GC9A01_LEFT && c->panel_mask!=GC9A01_BOTH) ||
      (c->panel_mask==GC9A01_BOTH && !c->cs_right.pin)) return GC9A01_INVALID_ARGUMENT;
#if GC9A01_STM32_HAL2
  if (HAL_SPI_GetState(c->spi)!=HAL_SPI_STATE_IDLE) return GC9A01_NOT_READY;
  hal_spi_config_t spi;
  HAL_SPI_GetConfig(c->spi,&spi);
  if (spi.data_width!=HAL_SPI_DATA_WIDTH_8_BIT || spi.mode!=HAL_SPI_MODE_MASTER ||
      spi.clock_polarity!=HAL_SPI_CLOCK_POLARITY_LOW || spi.clock_phase!=HAL_SPI_CLOCK_PHASE_1_EDGE ||
      spi.first_bit!=HAL_SPI_MSB_FIRST) return GC9A01_INVALID_ARGUMENT;
  if (c->use_dma && !c->spi->hdma_tx) return GC9A01_NOT_READY;
#else
  if (HAL_SPI_GetState(c->spi)!=HAL_SPI_STATE_READY) return GC9A01_NOT_READY;
  if (c->spi->Init.DataSize!=SPI_DATASIZE_8BIT || c->spi->Init.Mode!=SPI_MODE_MASTER ||
      c->spi->Init.CLKPolarity!=SPI_POLARITY_LOW || c->spi->Init.CLKPhase!=SPI_PHASE_1EDGE ||
      c->spi->Init.FirstBit!=SPI_FIRSTBIT_MSB) return GC9A01_INVALID_ARGUMENT;
  if (c->use_dma && !c->spi->hdmatx) return GC9A01_NOT_READY;
#endif
  *bus=(gc9a01_bus_t){
    .context=c,.write=write_spi,.start_dma=c->use_dma?start_dma:NULL,
    .busy=busy,.transfer_status=status,.abort=abort_spi,.select=select_panels,
    .data_mode=data_mode,.reset=reset_panels,.delay_ms=delay_ms,.millis=millis,
    .panel_mask=c->panel_mask,.timeout_ms=100U
  };
  return GC9A01_OK;
}

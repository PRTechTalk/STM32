/** @file STM32 HAL/HAL2 adapter. Does not initialize or reconfigure hardware. */
#ifndef GC9A01_STM32_H
#define GC9A01_STM32_H
#include "gc9a01.h"
/* Set GC9A01_STM32_HAL2=0 and GC9A01_STM32_HAL_HEADER="main.h" for classic HAL.
 * Include the generated family-wide HAL header, not the library compatibility header. */
#ifndef GC9A01_STM32_HAL2
#define GC9A01_STM32_HAL2 1
#endif
#ifndef GC9A01_STM32_HAL_HEADER
#define GC9A01_STM32_HAL_HEADER "stm32_hal.h"
#endif
#include GC9A01_STM32_HAL_HEADER
#ifdef __cplusplus
extern "C" {
#endif
#if GC9A01_STM32_HAL2
typedef hal_spi_handle_t gc9a01_stm32_spi_t;
typedef hal_gpio_t gc9a01_stm32_gpio_t;
#else
typedef SPI_HandleTypeDef gc9a01_stm32_spi_t;
typedef GPIO_TypeDef *gc9a01_stm32_gpio_t;
#endif
typedef struct {
  gc9a01_stm32_gpio_t port;
  uint32_t pin;
} gc9a01_stm32_pin_t;
typedef struct {
  gc9a01_stm32_spi_t *spi; /* CubeMX-initialized SPI and linked TX DMA handle */
  gc9a01_stm32_pin_t cs_left, cs_right, dc, reset;
  uint8_t panel_mask;
  bool use_dma;
  volatile bool transfer_error;
} gc9a01_stm32_t;
/** Build a portable transport configuration; no pin/clock/DMA/NVIC setup.
 * Validates SPI state, 8-bit mode and DMA linkage. Call after CubeMX init.
 * config must remain alive; bus is copied by GC9A01_Init(). */
gc9a01_status_t GC9A01_STM32_CreateBus(gc9a01_stm32_t *config, gc9a01_bus_t *bus);
/** Forward the SPI error callback here (or call it from an existing application
 * callback). Does not replace or own the project's interrupt handlers. */
void GC9A01_STM32_NotifyError(gc9a01_stm32_t *config);
#ifdef __cplusplus
}
#endif
#endif

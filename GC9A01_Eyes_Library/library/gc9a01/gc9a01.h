/** @file gc9a01.h Portable, write-only driver for one or two 240x240 GC9A01 panels. */
#ifndef GC9A01_H
#define GC9A01_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define GC9A01_WIDTH 240U
#define GC9A01_HEIGHT 240U
#define GC9A01_LEFT 1U
#define GC9A01_RIGHT 2U
#define GC9A01_BOTH 3U

typedef enum {
  GC9A01_OK = 0, GC9A01_INVALID_ARGUMENT, GC9A01_NOT_READY,
  GC9A01_IO_ERROR, GC9A01_TIMEOUT
} gc9a01_status_t;

/** Transport callbacks operate on peripherals ALREADY initialized by the application.
 * No callback may alter clock, pin mux, DMA channel allocation or interrupt priorities.
 * write() blocks until SPI has shifted the LAST bit; start_dma() returns immediately.
 * busy() stays true until SPI end-of-transfer, not just DMA memory completion.
 * The driver retains a DMA buffer until GC9A01_Wait() completes. */
typedef struct {
  void *context;
  gc9a01_status_t (*write)(void *, const uint8_t *, uint32_t);
  gc9a01_status_t (*start_dma)(void *, const uint8_t *, uint32_t); /* optional */
  bool (*busy)(void *); /* required if start_dma is set */
  gc9a01_status_t (*transfer_status)(void *); /* required with DMA */
  void (*abort)(void *); /* required with DMA */
  void (*select)(void *, uint8_t targets); /* mask; 0 deasserts ALL CS */
  void (*data_mode)(void *, bool data);
  void (*reset)(void *, bool high); /* both panels, shared reset supported */
  void (*delay_ms)(void *, uint32_t);
  uint32_t (*millis)(void *); /* monotonically increasing, wraps at 32 bits */
  uint32_t (*micros)(void *); /* optional, profiler falls back to millis*1000 */
  uint8_t panel_mask; /* LEFT for one display; BOTH for a pair */
  uint32_t timeout_ms; /* 0 selects 100 ms */
} gc9a01_bus_t;

typedef struct {
  gc9a01_status_t last_error;
  uint32_t transfer_errors;
  uint32_t dma_errors;
} gc9a01_diagnostics_t;

/** Initialize controller(s), not STM32 hardware. Blocking reset/startup ~300 ms.
 * One active bus/pair per library instance. Call only AFTER CubeMX system init.
 * Transport context and handles must live for the lifetime of the library. */
gc9a01_status_t GC9A01_Init(const gc9a01_bus_t *bus);
/** Nonblocking DMA completion check. complete=false leaves CS/buffer owned by DMA.
 * Times out using the bus clock; call regularly while a transfer is pending. */
gc9a01_status_t GC9A01_Poll(bool *complete);
typedef struct { uint64_t wait_us; uint32_t bytes; } gc9a01_profile_t;
/** Cumulative busy-wait time and bytes; snapshot differences per frame/test. */
const gc9a01_profile_t *GC9A01_GetProfile(void);
/** Wait for the current pixel DMA; returns timeout/error, leaves CS inactive. */
gc9a01_status_t GC9A01_Wait(void);
/** Wait before changing targets. Only bits in panel_mask may be selected. */
gc9a01_status_t GC9A01_Select(uint8_t targets);
/** Set inclusive rectangle for following pixel data. Coordinates 0..239. */
gc9a01_status_t GC9A01_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
/** Send RGB565 bytes HIGH byte first; count is BYTES, max 65535, even and nonzero.
 * async=true uses DMA when available. Buffer must remain unchanged until Wait(). */
gc9a01_status_t GC9A01_WritePixels(const uint8_t *bytes, uint32_t count, bool async);
/** Blocking fill of the selected panel(s). Waits for any outstanding DMA. */
gc9a01_status_t GC9A01_Fill(uint16_t rgb565);
/** Snapshot of diagnostics. Errors are sticky until reinitialization. */
const gc9a01_diagnostics_t *GC9A01_GetDiagnostics(void);
#ifdef __cplusplus
}
#endif
#endif

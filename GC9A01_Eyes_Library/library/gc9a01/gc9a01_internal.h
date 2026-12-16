/* Internal shared services. Applications should include the public headers. */
#ifndef GC9A01_INTERNAL_H
#define GC9A01_INTERNAL_H
#include "gc9a01.h"
gc9a01_status_t gc9a01_command(uint8_t command);
gc9a01_status_t gc9a01_data(const uint8_t *data, uint32_t size);
uint32_t gc9a01_millis(void);
uint32_t gc9a01_micros(void);
void gc9a01_delay(uint32_t ms);
#endif

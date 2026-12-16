# GC9A01 Eyes for STM32

Portable texture-based animated eyes for one or two GC9A01 round TFT panels. This repository contains the display transport driver, texture animation engine, STM32 HAL/HAL2 adapter, and a sample flash-resident asset. It is a library integration package, not a complete STM32 firmware project.

## Quick start

Follow [docs/API_QUICKSTART.md](docs/API_QUICKSTART.md) for a complete copyable example, from generated CubeMX2 handles to the main loop and manual eye poses.

## What the library expects

Start with a working CubeMX2 project. Configure the MCU system clock, GPIO, SPI, DMA request/channel, DMA linkage, interrupts and IRQ handlers in CubeMX2. Generate the project and run its initialization before calling this library. The library validates SPI settings and DMA handle at startup. It does not initialize peripherals.

For SPI, use master TX-only/simplex, 8-bit, Motorola mode 0, MSB first, software NSS. Enable SPI TX DMA in normal mode. Generated IRQ handlers must handle both DMA and SPI as required by the target HAL. Begin with a conservative SCK frequency. The reference NUCLEO-C5A3ZG worked at 36 MHz and failed at 72 MHz. Treat this as a reference measurement, not a universal limit.

Two displays share SCK, MOSI, DC and reset. Each display has its own CS. MISO is not used. Confirm power and logic levels for the actual display module.

## Contents

- `library/gc9a01` contains the portable controller driver and CMake target `gc9a01_driver`.
- `library/eyes` contains the texture animation engine and target `eyes_texture`. It has no HAL or RTOS dependency.
- `ports/stm32` adapts already initialized STM32 HAL or HAL2 SPI/GPIO resources.
- `assets/studio_blue.c/.h` is a sample Eye Studio export. JSON preserves its design settings.
- `examples/cubemx2_minimal` shows the small application-side binding and loop.

The procedural eye and instrument renderer is excluded from this package.

## Add to an existing CubeMX2 CMake project

Copy this repository into your project or add it as a Git submodule. After `project(...)` in the application's top-level CMake file:

```cmake
add_subdirectory(external/GC9A01_Eyes_Library/library/gc9a01)
add_subdirectory(external/GC9A01_Eyes_Library/library/eyes)
target_link_libraries(my_firmware PRIVATE eyes_texture)
target_sources(my_firmware PRIVATE
  external/GC9A01_Eyes_Library/ports/stm32/gc9a01_stm32.c
  external/GC9A01_Eyes_Library/assets/studio_blue.c
  lcd_display.c)
target_include_directories(my_firmware PRIVATE
  external/GC9A01_Eyes_Library/ports/stm32
  external/GC9A01_Eyes_Library/assets)
```

Replace paths and target names with those in the generated project. Do not add a separate firmware project from this package. Keep generated CubeMX2 sources in control of hardware initialization.

For HAL2, the adapter defaults to `stm32_hal.h`. For classic HAL, compile adapter users with `GC9A01_STM32_HAL2=0` and define `GC9A01_STM32_HAL_HEADER` as the generated family-wide HAL header.

## Minimal integration

Use `examples/cubemx2_minimal/lcd_display.c` as the starting point. Bind the generated SPI handle and GPIO symbols in `gc9a01_stm32_t`. Set `panel_mask` to `GC9A01_LEFT` for one screen or `GC9A01_BOTH` for a pair. Call in this order:

1. CubeMX2 generated system initialization.
2. `GC9A01_STM32_CreateBus()`.
3. `GC9A01_Init()`.
4. `Eyes_Init()` with the chosen exported asset.
5. Repeated `Eyes_Process()` calls from one task or the main loop.

`Eyes_Process()` does bounded work and does not spin waiting for DMA. Call it regularly. Use `Eyes_NeedsService()` to decide when a bare-metal loop can sleep. Reserve SPI until `Eyes_IsIdle()` reports a frame boundary.

The sample asset uses about 658 KiB of array data. Smaller 128-pixel textures reduce flash use. Generated C assets are immutable flash data and require no heap allocation.

## Eye Studio attribution

Eye Studio drawing code is by MEUWI and licensed under MIT. The complete notice is in `LICENSES/MEUWI-MIT.txt`, in each generated asset C file, and in `tools/eye-studio/UPSTREAM.md`. Keep the notice and attribution with redistributed copies of the tool, upstream-derived source and generated assets.

## Porting and validation

This package has been built and tested with the STM32C5 HAL2 reference project. Other STM32 families and classic HAL versions need compilation and hardware verification against their generated handles, DMA callbacks and IRQ behavior. DMA memory and cache requirements vary by MCU family.

Portable host tests are in `tests`. Run the texture-engine test with a C11 compiler and sanitizers as documented in `docs/TESTING.md`.

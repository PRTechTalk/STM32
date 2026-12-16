# GC9A01 Eyes for STM32

Portable texture-based animated eyes for one or two GC9A01 round TFT panels. This repository contains the display transport driver, texture animation engine, STM32 HAL/HAL2 adapter, and a sample flash-resident asset. It is a library integration package, not a complete STM32 firmware project.

## Quick start

Follow [docs/API_QUICKSTART.md](docs/API_QUICKSTART.md) for a beginner-oriented setup, a copyable example, API explanations and troubleshooting.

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


## Add this library to your CubeMX2 project

These instructions add the eye library to a project that already builds. They do
not create a new STM32 firmware project. First use CubeMX2 to configure and
generate your own project, including its GPIO, SPI, DMA and interrupt setup.
Build and flash that project once before adding the eye library.

### 1. Put the library folder inside your project

Download this repository as a ZIP and extract the folder named
`GC9A01_Eyes_Library` into the folder that contains your project's top-level
`CMakeLists.txt`.

The folders should look similar to this:

```text
MyRobot/
├── CMakeLists.txt                 <- your CubeMX2 project's file
├── Core/
├── Drivers/
├── generated/                     <- names vary by CubeMX2 project
├── GC9A01_Eyes_Library/           <- extracted library folder
│   ├── library/
│   ├── ports/
│   └── assets/
└── ...
```

You can choose another location, but then the paths in the CMake example below
must match that location exactly.

### 2. Find the application target name

Open the top-level `CMakeLists.txt`. Find the line beginning with
`add_executable(`. The word immediately after the opening parenthesis is the
application target name. For example:

```cmake
add_executable(robot_firmware)
```

Here the target name is `robot_firmware`. You will use that exact name in the
next step. Do not copy the example name `my_firmware` unless that is really the
target in your file.

### 3. Add the library to CMake

In the same file, find `project(...)` and `add_executable(...)`. Add this block
after the application target has been created. Replace `robot_firmware` with
your target name if it is different.

```cmake
add_subdirectory(GC9A01_Eyes_Library/library/gc9a01)
add_subdirectory(GC9A01_Eyes_Library/library/eyes)

target_link_libraries(robot_firmware PRIVATE eyes_texture)

target_sources(robot_firmware PRIVATE
  GC9A01_Eyes_Library/ports/stm32/gc9a01_stm32.c
  GC9A01_Eyes_Library/assets/studio_blue.c
  lcd_display.c)

target_include_directories(robot_firmware PRIVATE
  GC9A01_Eyes_Library/ports/stm32
  GC9A01_Eyes_Library/assets)
```

This tells CMake to compile the display driver, texture animation engine, STM32
adapter and sample blue-eye asset, then link them into your firmware. The file
`lcd_display.c` is your small application wrapper, copied from
`GC9A01_Eyes_Library/examples/cubemx2_minimal/lcd_display.c` and adapted to your
CubeMX2-generated handle and pin names. Add the matching
`lcd_display.h` to your application include paths or keep it beside its C file.

Do not add another `project(...)` or `add_executable(...)` for the library. Your
existing CubeMX2 project remains the firmware project. The library only adds
source files and CMake targets to it.

After saving, run the usual CMake configure/build command in your IDE. If CMake
reports that it cannot find `robot_firmware`, check the target name after
`add_executable(...)`. If it cannot find a file under
`GC9A01_Eyes_Library`, check that the folder is beside the top-level
`CMakeLists.txt` or update the paths to its actual location.

### 4. HAL version

This library has been tested with STM32 HAL2. With HAL2, the adapter already
includes `stm32_hal.h`, so no extra HAL setting is needed.

Classic STM32 HAL1 uses family-specific header names. If your project uses HAL1,
add these definitions to the application target in CMake. Replace
`stm32f4xx_hal.h` with the family-wide header actually used by your project.

```cmake
target_compile_definitions(robot_firmware PRIVATE
  GC9A01_STM32_HAL2=0
  GC9A01_STM32_HAL_HEADER=\"stm32f4xx_hal.h\")
```

The example above is only for a project that uses the classic STM32 HAL1 API.
Do not add it to a HAL2 project. HAL1 support must be built and checked with the
specific STM32 family and HAL package used by your project.

### 5. Keep hardware configuration in CubeMX2

Configure clock, pins, SPI, DMA request/channel, DMA linkage and interrupt
handlers in CubeMX2. Keep the generated initialization and IRQ source files in
your application. This library uses the generated handles after initialization
and does not configure or change the hardware.

## Minimal integration

The library setup goes in two places in your firmware. The first file connects
the CubeMX2 handles and starts the display. The second file calls that setup
once and then lets the animation run.

### File 1: `lcd_display.h`

Create this small header in your application. It lets `main.c` call the two
functions implemented in `lcd_display.c`.

```c
#ifndef LCD_DISPLAY_H
#define LCD_DISPLAY_H
#include "gc9a01.h"

gc9a01_status_t LCD_DisplayInit(void);
gc9a01_status_t LCD_DisplayProcess(void);

#endif
```

### File 2: `lcd_display.c`

Copy `examples/cubemx2_minimal/lcd_display.c` into your application and adapt
the generated SPI and GPIO names. The example below is for two displays. For one
display, change both occurrences of `GC9A01_BOTH` to `GC9A01_LEFT` and you can
remove the right CS binding.

```c
#include "main.h"
#include "mx_spi1.h"
#include "mx_gpio_default.h"
#include "gc9a01_stm32.h"
#include "eyes.h"
#include "studio_blue.h"
#include "lcd_display.h"

/* These names must match the handles and pin labels generated by CubeMX2. */
static gc9a01_stm32_t display = {
    .cs_left = {LCD_CS_LEFT_PORT, LCD_CS_LEFT_PIN},
    .cs_right = {LCD_CS_RIGHT_PORT, LCD_CS_RIGHT_PIN},
    .dc = {LCD_DC_PORT, LCD_DC_PIN},
    .reset = {LCD_RST_PORT, LCD_RST_PIN},
    .panel_mask = GC9A01_BOTH,
    .use_dma = true
};

gc9a01_status_t LCD_DisplayInit(void)
{
    gc9a01_bus_t bus;
    display.spi = mx_spi1_gethandle();

    gc9a01_status_t result = GC9A01_STM32_CreateBus(&display, &bus);
    if (result != GC9A01_OK) return result;

    result = GC9A01_Init(&bus);
    if (result != GC9A01_OK) return result;

    const eyes_config_t eyes = {
        .asset = &studio_blue,
        .panel_mask = GC9A01_BOTH,
        .fps = 25,
        .automatic = true
    };
    return Eyes_Init(&eyes);
}

gc9a01_status_t LCD_DisplayProcess(void)
{
    return Eyes_Process();
}
```

If your generated files use different names from `mx_spi1.h`,
`mx_gpio_default.h`, `mx_spi1_gethandle()` or the `LCD_*` pin labels, replace
them with the names shown in your generated project. Do not copy pin numbers
from another board without checking your own CubeMX2 pin assignment.

### File 3: `main.c`

Keep CubeMX2's generated hardware initialization in place. Add the display
initialization after that setup has completed. Call `LCD_DisplayProcess()`
repeatedly from the main loop.

```c
#include "main.h"
#include "lcd_display.h"

int main(void)
{
    /* Keep the system initialization generated by CubeMX2. */
    if (mx_system_init() != SYSTEM_OK) {
        Error_Handler();
    }

    /* Start the GC9A01 driver and the eye animation once. */
    if (LCD_DisplayInit() != GC9A01_OK) {
        Error_Handler();
    }

    while (1) {
        /* Advance one small rendering/DMA step. */
        if (LCD_DisplayProcess() != GC9A01_OK) {
            Error_Handler();
        }

        /* Other application work can run here. */
        Application_Process();
    }
}
```

The names `mx_system_init()`, `SYSTEM_OK`, `Error_Handler()` and
`Application_Process()` are examples. Keep the startup function and error
handler generated by your own CubeMX2 project. If you have no other application
work, remove the `Application_Process()` line.

`LCD_DisplayInit()` calls the library functions in this order:

1. `GC9A01_STM32_CreateBus()` connects the generated SPI and GPIO handles.
2. `GC9A01_Init()` resets and initializes the display controller.
3. `Eyes_Init()` selects the image asset and starts automatic motion.

`LCD_DisplayProcess()` calls `Eyes_Process()`. Keep calling it from the main loop
or one RTOS task. It returns while DMA transfers pixels, so other application
work can run between calls. Do not call it from an interrupt. Avoid using the
same SPI peripheral for another device until `Eyes_IsIdle()` returns true.

## Eye Studio attribution

Eye Studio drawing code is by MEUWI and licensed under MIT. The complete notice is in `LICENSES/MEUWI-MIT.txt`, in each generated asset C file, and in `tools/eye-studio/UPSTREAM.md`. Keep the notice and attribution with redistributed copies of the tool, upstream-derived source and generated assets.

## Porting and validation

This package has been built and tested with the STM32C5 HAL2 reference project. Other STM32 families and classic HAL versions need compilation and hardware verification against their generated handles, DMA callbacks and IRQ behavior. DMA memory and cache requirements vary by MCU family.

Portable host tests are in `tests`. Run the texture-engine test with a C11 compiler and sanitizers as documented in `docs/TESTING.md`.

# Get animated GC9A01 eyes running

This guide is written for makers who want to add animated eyes to an existing
STM32 project. It assumes you can open and build a CubeMX2 project, but it
explains each library step and gives code you can adapt by changing the names
marked for your board.

This repository is a library, not a complete firmware project. It does not
replace CubeMX2 and it does not contain a ready-to-flash project for a particular
STM32 board.

## What you need before starting

- An STM32 project created with CubeMX2 that already builds and flashes.
- One or two GC9A01 round displays connected to the MCU.
- CubeMX2-generated GPIO, SPI, DMA and interrupt setup for those displays.
- A CMake-based project, because the library targets in this guide use CMake.
- Enough flash for the selected image asset. The sample asset uses about 658 KiB.

If the CubeMX2 project does not build on its own yet, get that working first.
The library relies on its generated hardware initialization and IRQ handlers.

## What CubeMX2 does and what this library does

CubeMX2 configures the MCU pins, clocks, SPI peripheral, DMA request/channel,
DMA-to-SPI link and interrupt handlers. Run CubeMX2's generated initialization
before using the display library.

The library sends commands and pixel data to the GC9A01, then animates the
texture asset. It does not change pins or clock settings. The hardware setup
checklist is in the main repository README. In particular, start with a
conservative SPI clock and confirm that the selected DMA request and IRQ handlers
match the MCU and generated HAL.

## Step 1: Copy the library into your project

A simple folder layout is:

```text
MyRobot/
├── CubeMX2-generated project files
├── CMakeLists.txt
├── GC9A01_Eyes_Library/
│   ├── library/
│   ├── ports/
│   └── assets/
└── Core/ ...
```

You can instead add the repository as a Git submodule. If you have not used
submodules before, downloading the repository ZIP and extracting it inside your
project is sufficient to get started.

## Step 2: Tell CMake which library files to build

Open the top-level `CMakeLists.txt`, the one that contains `project(...)` and
`add_executable(...)`. Add the following after the executable target has been
created. Replace `my_firmware` with the target name used by your project. Replace
`GC9A01_Eyes_Library` if you put the files in another folder.

```cmake
add_subdirectory(GC9A01_Eyes_Library/library/gc9a01)
add_subdirectory(GC9A01_Eyes_Library/library/eyes)

target_link_libraries(my_firmware PRIVATE eyes_texture)

target_sources(my_firmware PRIVATE
  GC9A01_Eyes_Library/ports/stm32/gc9a01_stm32.c
  GC9A01_Eyes_Library/assets/studio_blue.c
  lcd_display.c)

target_include_directories(my_firmware PRIVATE
  GC9A01_Eyes_Library/ports/stm32
  GC9A01_Eyes_Library/assets)
```

Do not add `library/gc9a01/gc9a01_eyes.c`. That file belongs to the older
procedural demo and is not needed by this texture engine.

Reconfigure and build the project now. If CMake says it cannot find
`my_firmware`, check the name after `add_executable(...)` in the generated
CMake files. If it cannot find `gc9a01_stm32.h`, check the include directories
above.

## Step 3: Match the example pin names to your CubeMX2 project

The example source file is `examples/cubemx2_minimal/lcd_display.c`. Copy it and
its header into your application. It contains example names for SPI and GPIO.
Your CubeMX2 project may use different names, so compare with the generated
headers and replace these symbols:

- `mx_spi1_gethandle()` with the generated function that returns your SPI handle.
- `LCD_CS_LEFT_*`, `LCD_CS_RIGHT_*`, `LCD_DC_*` and `LCD_RST_*` with your
  generated GPIO port and pin symbols.
- `GC9A01_BOTH` with `GC9A01_LEFT` if only one display is connected.

Do not guess pin assignments. Use the labels and pin mapping shown by your
CubeMX2 project and board wiring.

The reference NUCLEO-C5A3ZG example uses PB3 for SCK, PA7 for MOSI, PA10 for DC,
PA8 for shared reset, PA0 for left CS and PB4 for right CS. Your board can use
other valid pins selected in CubeMX2.

## Step 4: Add the small application wrapper

The example wrapper has two functions. `LCD_DisplayInit()` connects the
CubeMX2-created handles to the library and starts the display. `LCD_DisplayProcess()`
lets the animation make progress. Keep the `gc9a01_stm32_t` object in static or
global storage so it stays alive after initialization.

```c
#include "gc9a01_stm32.h"
#include "eyes.h"
#include "studio_blue.h"

static gc9a01_stm32_t display = {
    .cs_left = {LCD_CS_LEFT_PORT, LCD_CS_LEFT_PIN},
    .cs_right = {LCD_CS_RIGHT_PORT, LCD_CS_RIGHT_PIN},
    .dc = {LCD_DC_PORT, LCD_DC_PIN},
    .reset = {LCD_RST_PORT, LCD_RST_PIN},
    .panel_mask = GC9A01_BOTH,
    .use_dma = true
};

static gc9a01_status_t LCD_DisplayInit(void)
{
    gc9a01_bus_t bus;
    display.spi = mx_spi1_gethandle();

    gc9a01_status_t result = GC9A01_STM32_CreateBus(&display, &bus);
    if (result != GC9A01_OK) return result;

    result = GC9A01_Init(&bus);
    if (result != GC9A01_OK) return result;

    const eyes_config_t config = {
        .asset = &studio_blue,
        .panel_mask = GC9A01_BOTH,
        .fps = 25,
        .automatic = true
    };
    return Eyes_Init(&config);
}
```

For one display, set `.panel_mask = GC9A01_LEFT` in both the `display` and
`eyes_config_t` initializers. The right CS pin is not used.

## Step 5: Call it from the main loop

First let CubeMX2 initialize the hardware. Then call `LCD_DisplayInit()` once.
After that, call `LCD_DisplayProcess()` repeatedly.

```c
int main(void)
{
    if (mx_system_init() != SYSTEM_OK) Error_Handler();
    if (LCD_DisplayInit() != GC9A01_OK) Error_Handler();

    while (1) {
        if (LCD_DisplayProcess() != GC9A01_OK) Error_Handler();
        Application_Process();
    }
}
```

Replace `mx_system_init()`, `SYSTEM_OK` and `Error_Handler()` with the startup
names from your generated CubeMX2 project. Keep the rest of the generated
initialization sequence in its original order.

`Eyes_Process()` performs a small amount of work, then returns while DMA is
working. This lets your application call other functions between display steps.
Call the display process from the main loop or one RTOS task. Never call it from
an interrupt. Keep other users off the same SPI peripheral until
`Eyes_IsIdle()` reports that the current frame is complete.

## Step 6: Try manual eye movement

The default example uses automatic gaze and blinking. To control the pose from
your application, set `.automatic = false` in `eyes_config_t`. Then use
`Eyes_SetPose()` to set the shared gaze, blink and pupil size.

```c
(void)Eyes_SetPose((eyes_pose_t){
    .x = 20,       /* -70 to +70, left/right */
    .y = -5,       /* -60 to +60, up/down */
    .blink = 0,    /* 0 open, 256 closed */
    .pupil = 256   /* Q8 scale: 256 means 1.0x */
});
```

Call `Eyes_SetPose()` before a frame starts. The renderer holds one pose steady
for the whole frame so the two displays stay synchronized. Use
`Eyes_SetAsset(&another_asset)` to change designs when the renderer is idle.

## What the public calls do

| Call | Purpose |
|---|---|
| `GC9A01_STM32_CreateBus()` | Connect generated STM32 SPI/GPIO handles to the portable driver and check basic SPI/DMA setup. |
| `GC9A01_Init()` | Reset and initialize one or two GC9A01 controllers. This takes a short blocking time at startup. |
| `Eyes_Init()` | Select an exported image asset, panel count, frame rate and automatic motion. |
| `Eyes_Process()` | Advance rendering and DMA by one bounded step. Call repeatedly. |
| `Eyes_SetPose()` | Set gaze, blink and pupil scale when automatic movement is off. |
| `Eyes_SetAsset()` | Select a different exported design at an idle frame boundary. |
| `Eyes_NeedsService()` | Check whether the renderer needs immediate attention. Useful before sleeping. |
| `Eyes_IsIdle()` | Check whether the current frame is complete and shared SPI can be used. |
| `Eyes_GetStats()` | Read the frame count and timing statistics. |
| `GC9A01_GetDiagnostics()` | Read sticky SPI/DMA error counters when debugging. |

## If the display does not work

1. Check that the generated CubeMX2 project builds and runs without this library.
2. Check the display power and ground against the module's actual specification.
3. Check that both the MCU and display share ground.
4. Check CS, DC and reset pin labels against the generated GPIO header and wiring.
5. Check that display SCL is connected to SPI SCK and display SDA to SPI MOSI.
6. Check that SPI is master, 8-bit, mode 0, MSB first, with software NSS.
7. Check that SPI TX DMA is linked to the SPI handle and that generated DMA and SPI IRQ handlers are active.
8. Reduce the SPI clock and try again. A clock working on one module and wire length may fail on another.
9. Inspect the returned `gc9a01_status_t` and `GC9A01_GetDiagnostics()` in the debugger.

A successful software build does not prove that the selected MCU pins, module
voltage, SPI timing or DMA routing work on your hardware. Verify those items
against your generated CubeMX2 project and board documentation.

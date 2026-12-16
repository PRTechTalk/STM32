# API Quick Start

This guide starts from an existing CubeMX2-generated STM32 application. It does
not include a generated firmware project. CubeMX2 must already initialize the
system clock, CS/DC/reset GPIO, SPI, SPI TX DMA, DMA linkage and required IRQs.

## 1. Add the source to your application

Add `library/gc9a01` then `library/eyes` with CMake and link `eyes_texture` to
your firmware target. Compile `ports/stm32/gc9a01_stm32.c` and one exported
asset C file into your application. Add include paths for `ports/stm32` and the
asset directory. Do not compile `library/gc9a01/gc9a01_eyes.c` for this engine.
See the CMake example in the repository README.

## 2. Bind generated handles and pins

Replace the illustrative names below with the symbols CubeMX2 generated for your
project. Set `GC9A01_LEFT` for one display. Use `GC9A01_BOTH` when both CS pins
are connected.

```c
#include "main.h"
#include "mx_spi1.h"
#include "mx_gpio_default.h"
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
```

For one display, right CS is unused and `.panel_mask = GC9A01_LEFT`.
The example C5 board uses PB3 for SCK, PA7 for MOSI, PA10 for DC, PA8 for
reset, PA0 for left CS and PB4 for right CS. Other boards use their generated
pins.

## 3. Initialize after CubeMX2

Call the display initialization after CubeMX2 has initialized GPIO, DMA and SPI.
Then initialize the display controller and the texture engine.

```c
static gc9a01_status_t display_status;

static gc9a01_status_t Display_Init(void)
{
    gc9a01_bus_t bus;
    display.spi = mx_spi1_gethandle();

    display_status = GC9A01_STM32_CreateBus(&display, &bus);
    if (display_status != GC9A01_OK) return display_status;

    display_status = GC9A01_Init(&bus);
    if (display_status != GC9A01_OK) return display_status;

    const eyes_config_t config = {
        .asset = &studio_blue,
        .panel_mask = GC9A01_BOTH,
        .fps = 25,
        .automatic = true
    };
    return Eyes_Init(&config);
}
```

For a single display, set `config.panel_mask = GC9A01_LEFT`. Keep the `display`
structure alive after initialization because the STM32 callbacks refer to it.
The asset is constant flash data and must also remain available.

## 4. Service the animation

Call `Eyes_Process()` regularly from the main loop or one RTOS task. It renders
at most one strip or submits/polls a DMA operation per call. It does not busy
wait for pixel DMA. Do not call it from an interrupt handler.

```c
int main(void)
{
    if (mx_system_init() != SYSTEM_OK) Error_Handler();
    if (Display_Init() != GC9A01_OK) Error_Handler();

    while (1) {
        if (Eyes_Process() != GC9A01_OK) Error_Handler();
        Application_Process();
    }
}
```

If no other application work is pending, `Eyes_NeedsService()` can be used to
sleep between frames and DMA completions. The engine does not configure or
enter low power mode itself. Keep this SPI instance reserved until
`Eyes_IsIdle()` returns true at a frame boundary.

## 5. Control gaze, blink and pupil

With automatic animation disabled, provide a synchronized pose. Gaze `x` is
-70..70, `y` is -60..60, blink is 0..256, and pupil scale is Q8 from 128 (0.5x)
to 384 (1.5x). Set poses before a new frame. The pose is frozen during rendering.

```c
const eyes_config_t config = {
    .asset = &studio_blue,
    .panel_mask = GC9A01_BOTH,
    .fps = 30,
    .automatic = false
};
(void)Eyes_Init(&config);
(void)Eyes_SetPose((eyes_pose_t){
    .x = 20,
    .y = -5,
    .blink = 0,
    .pupil = 256
});
```

Use `Eyes_SetAsset()` to switch to a different exported design at an idle frame
boundary. Use `Eyes_GetStats()` to read completed frame count and render timing.

## Common startup errors

- `GC9A01_NOT_READY` from the adapter usually means CubeMX2 initialization has
  not run, SPI is not idle or the TX DMA handle is not linked.
- `GC9A01_INVALID_ARGUMENT` can mean SPI is not master, 8-bit, mode 0, MSB first,
  or the panel mask/pin bindings are invalid.
- A DMA timeout requires checking generated DMA and SPI IRQ handlers, DMA
  request mapping, DMA linkage and SPI end-of-transfer handling.
- A dim white display calls for checking supply, ground, reset, DC, CS and MOSI.

See the CubeMX2 checklist and tested SCK notes in the repository README.

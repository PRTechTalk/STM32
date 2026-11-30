# PN532 HAL2 Driver

Maintained by **PR TechTalk**. Follow the channel on [YouTube](https://www.youtube.com/@prtechtalk416).

Reusable PN532 driver for STM32 projects using the STM32 HAL2 I2C API. This repository contains the PN532 driver, an optional board-level I2C recovery helper, and integration documentation. It does not include a complete STM32 board project, STM32 HAL2, CMSIS, or CubeMX2-generated peripheral files.

## Features

- PN532 firmware and SAM setup
- ISO14443A tag detection with UID, ATQA and SAK information
- A card detector state flag for simple polling loops
- MIFARE Classic authentication and protected data-block access
- Raw NDEF message read and write for MIFARE Classic 1K
- NDEF Text-record decoding into a null-terminated string
- NDEF write readback verification
- Configurable I2C instance, address, timeout and six-byte MIFARE key
- Optional recovery pulses for an I2C bus whose SDA line is held low

Tag type labels inferred from SAK are estimates. NDEF memory operations currently support MIFARE Classic 1K. The driver does not implement DESFire or M24SR / ISO14443-4 Type 4 Tag memory operations.

## Requirements

- STM32 HAL2 with I2C enabled
- CubeMX2-generated I2C handle and initialization functions matching the selected `PN532_I2C_INSTANCE`
- `stm32_hal.h` and the generated I2C header on the include path
- For the optional recovery helper, HAL2 GPIO and matching SCL/SDA pin definitions
- For the optional UART demo, HAL2 UART support

The example configuration defaults to I2C1, PB6/SCL and PB7/SDA, and the PN532 7-bit address `0x24`. The driver shifts the address for HAL2 I2C calls.

## Memory and stack sizing

For the NUCLEO-C562RE example, reserve 2 KiB of stack in the linker script (`STACK_SIZE = 0x800`). During this project's MIFARE Classic NDEF-read integration, a 1 KiB setting (`0x400`) produced the Cortex-M33 `STKOF` stack-overflow fault. The linker script is part of the application project and is not included in this driver-only repository. Treat 2 KiB as the reference setting for this example and size the stack for your own call paths and enabled features.

## Integration

Add the driver to your CMake target:

```cmake
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    pn532/pn532_hal2.c
)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/pn532
)
```

If you want startup recovery for a stuck bus, also add `pn532/i2c_bus_recovery.c` and call `i2c_bus_recover_if_sda_low()` before starting I2C communication. The recovery helper is board-specific: define the bus GPIO pins to match the selected CubeMX2 peripheral. It is optional and is not part of the PN532 protocol driver.

Configure the reader instance in `pn532/pn532_hal2.h`, or use the public defines from project-wide compiler definitions. Initialize the CubeMX2 peripherals before using `PN532_HAL2_DEVICE_INITIALIZER`.

## Documentation

See [`API_GUIDE.md`](API_GUIDE.md) for the public API, result codes, configuration, and example calls.

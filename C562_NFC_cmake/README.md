# STM32C562 PN532 NFC Reader

Maintained by **PR TechTalk**. YouTube: [@prtechtalk416](https://www.youtube.com/@prtechtalk416).

STM32CubeMX2 and STM32CubeIDE CMake example for an Elechouse PN532 V3 NFC module over I2C using STM32 HAL2.

## Hardware

- NUCLEO-C562RE with STM32C562RET6
- Elechouse PN532 V3 set to I2C mode (switch 1 ON, switch 2 OFF)
- I2C1 SCL: PB6 / Arduino D15
- I2C1 SDA: PB7 / Arduino D14
- USART2 terminal through ST-LINK virtual COM port, 115200 baud, 8-N-1
- PN532 7-bit address: `0x24` (shifted to `0x48` by HAL2 calls)

Use a common ground, compatible supply and suitable I2C pull-ups.

## Driver capabilities

- ISO14443A tag detection, UID, ATQA, SAK and a card detector flag
- MIFARE Classic 1K authentication and safe data-block access
- Raw NDEF message read/write for MIFARE Classic 1K
- ISO14443-4 Type 4 NDEF read/write over ISO-DEP APDUs
- NDEF Text and URI record decoding from raw bytes
- Readback verification after NDEF writes
- Configurable I2C instance and MIFARE key, plus optional stuck-bus recovery

The Type 4 path was hardware-verified with the ST M24SR64-Y. SAK-derived type labels remain estimates; ISO14443-4 detection alone does not identify a specific product. DESFire application/file operations are not implemented. The UART demo reads MIFARE Classic and M24SR64-Y NDEF. Classic writes are limited to the configured demo UID; the M24SR counter update requires the configured M24SR UID and a recognized original URI/Text pattern. See the [API guide](pn532/API_GUIDE.md) for details.

## Build

Open the project as a CMake project in STM32CubeIDE or build from its directory:

```sh
cmake --build build/debug_GCC_NUCLEO-C562RE
```

The `build/` directory contains generated output and is excluded from Git.

## Memory notes

A Cortex-M33 HardFault observed during nested Type 4 APDU/I2C write calls had `CFSR.STKOF` set, confirming stack overflow. Large driver workspaces and application NDEF buffers were moved to static storage. The tested project linker script reserves 4 KiB (`STACK_SIZE = 0x1000`), increased from 2 KiB (`0x800`). Its debug ELF reported 37,752 bytes text, 96 bytes data and 25,096 bytes BSS; the device provides 128 KiB RAM. These measurements apply to the tested debug configuration, and application stack use should be rechecked if call paths, interrupts or buffers change.

## Project contents

- `main.c`: board setup and UART demonstration
- `pn532/pn532_hal2.c`, `pn532/pn532_hal2.h`: reusable HAL2 driver
- `pn532/i2c_bus_recovery.c`, `pn532/i2c_bus_recovery.h`: optional board-specific I2C recovery
- `pn532/API_GUIDE.md`: public API, Type 4 path, memory notes and tested M24SR behavior
- `CHAT_HANDOFF.md`: continuation notes

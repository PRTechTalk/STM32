# STM32C562 PN532 NFC Reader

Maintained by **PR TechTalk**. YouTube: [@prtechtalk416](https://www.youtube.com/@prtechtalk416).

STM32CubeMX2 and STM32CubeIDE CMake example for communicating with an Elechouse PN532 V3 NFC module over I2C using the STM32 HAL2 API.

## Hardware

- NUCLEO-C562RE with STM32C562RET6
- Elechouse PN532 V3 set to I2C mode (switch 1 ON, switch 2 OFF)
- I2C1 SCL: PB6 / Arduino D15
- I2C1 SDA: PB7 / Arduino D14
- USART2 terminal through the ST-LINK virtual COM port, 115200 baud, 8-N-1
- PN532 7-bit address: `0x24` (the driver shifts it for HAL2)

Use a common ground, a compatible supply and suitable I2C pull-ups. Configure the peripheral pins and clocks in the CubeMX2-generated project as required by the board.

## Features

- PN532 firmware and SAM initialization
- ISO14443A tag detection, UID, ATQA and SAK reporting
- Card detector state flag
- MIFARE Classic 1K identification and block operations
- Configurable six-byte MIFARE Classic key
- Raw NDEF message read and write for MIFARE Classic 1K
- NDEF Text record decoding to a null-terminated string
- NDEF write verification by reading back the message
- Optional I2C bus recovery helper for the selected CubeMX2 I2C instance
- UART demonstration loop in `main.c`

Tag family names inferred from ATQA/SAK are estimates. The current NDEF memory API supports MIFARE Classic 1K. Detection of other ISO14443A tags does not imply that their memory protocols are supported.

## Build

Open the project as a CMake project in STM32CubeIDE, or build from the project directory with the configured preset:

```sh
cmake --build build/debug_GCC_NUCLEO-C562RE
```

The project includes STM32 device support and driver files with their upstream licenses. The `build/` directory contains generated build output and is excluded from Git.

## UART demo

Start a serial terminal at 115200 baud, reset the board and follow the prompts. The current demonstration reads and displays tag identity and, for supported Classic 1K tags, raw NDEF bytes and decoded Text records. It offers the `PR TechTalk` write operation only for the configured demonstration UID. Keep the tag on the antenna during each read or write.

## API guide

See [`pn532/API_GUIDE.md`](pn532/API_GUIDE.md) for initialization, API signatures, return codes, NDEF buffer handling and integration details. Public configuration is at the top of [`pn532/pn532_hal2.h`](pn532/pn532_hal2.h).

## Planned M24SR evaluation

An M24SR card is the next hardware target for evaluation. M24SR is not yet supported by this project's NDEF memory implementation, which currently accesses MIFARE Classic blocks. The M24SR test will need an appropriate ISO14443-4 / Type 4 Tag command path and should be developed as a separate transport/tag backend while retaining the common high-level NDEF API where practical. No M24SR read or write compatibility is claimed yet.

## Project layout

- `main.c`: board initialization and UART demo
- `pn532/pn532_hal2.h`, `pn532/pn532_hal2.c`: reusable PN532 HAL2 driver and public APIs
- `pn532/i2c_bus_recovery.h`, `pn532/i2c_bus_recovery.c`: board-specific recovery for a held I2C bus
- `pn532/API_GUIDE.md`: API and integration guide
- `CHAT_HANDOFF.md`: project continuation notes


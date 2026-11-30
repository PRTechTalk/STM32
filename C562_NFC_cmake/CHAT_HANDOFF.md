# PN532 / STM32CubeMX2 project handoff

This file is a compact handoff for continuing the project in a new chat.
The user communicates in Swedish, but all source-code comments and API documentation must be written in English.

## Project goal

Create a YouTube demonstration of I2C communication between a NUCLEO-C562RE and an Elechouse PN532 NFC V3 module. The NFC protocol is only the practical payload; the teaching focus is STM32CubeMX2, STM32CubeIDE, I2C and UART.

Do not use Visual Studio Code. The project is generated/imported with STM32CubeMX2 and built in STM32CubeIDE as a CMake project.

## Important paths

- Working project: `/Users/peter/STM32_Workspace/MX2 Example/C562_NFC_cmake`
- CubeMX2 configuration: `/Users/peter/STM32_Workspace/MX2 Example/C562_NFC.ioc2`
- Public driver: `pn532/pn532_hal2.h`
- Driver implementation: `pn532/pn532_hal2.c`
- Integration guide: `pn532/API_GUIDE.md`
- Application/demo: `main.c`
- CMake file: `CMakeLists.txt`
- Reference material: `/Volumes/T7/NFC PN532 V3`

## Current code status

The old copied `pn532.c` and `pn532.h` are no longer project dependencies and were removed from the working project. The reusable driver is now split into one C and one H file:

- `pn532_hal2.h`: public configuration, types and API.
- `pn532_hal2.c`: PN532 I2C framing, ACK/response handling, firmware, SAM, tag detection, MIFARE Classic authentication and block I/O, tag info, raw NDEF TLV read/write and the optional demo.
- `main.c`: generated-board initialization, device setup and the UART demonstration loop.
- `pn532/i2c_bus_recovery.c` and `.h`: selected-bus recovery used at startup if SDA is held low.

The CMake target explicitly adds `pn532/pn532_hal2.c`, the `pn532` include directory and `PN532_HAL2_ENABLE_DEMO=1`.

Therefore the project is functionally at least equivalent to the pre-refactoring version, with improved separation and an added startup recovery for a stuck I2C bus. It is not byte-for-byte the old `main.c`; the large test implementation was moved into the driver/demo module.

## Hardware and CubeMX2 configuration

Board: NUCLEO-C562RE, STM32C562RET6.

| Function | MCU pin | Arduino header / connection |
|---|---|---|
| I2C1 SCL | PB6 | D15 |
| I2C1 SDA | PB7 | D14 |
| USART2 TX | PA2 | ST-LINK virtual COM port |
| USART2 RX | PA3 | ST-LINK virtual COM port |

Use I2C1, 7-bit addressing, normally 100 kHz, open-drain lines and suitable pull-ups. PN532 Elechouse V3 DIP selection is I2C: switch 1 ON, switch 2 OFF. Connect common GND and a compatible supply/logic level.

The PN532 7-bit address is `0x24`; STM32 HAL2 calls use the shifted address `0x48`. Do not change the public configuration to `0x48`; the driver performs the shift.

UART terminal: 115200 baud, 8 data bits, no parity, 1 stop bit, no flow control.

## HAL2 details

This project uses the new STM32 HAL2 API, not the legacy `HAL_I2C_Master_Transmit` API. The driver uses the generated HAL2 I2C handle and functions such as `HAL_I2C_MASTER_Transmit`, `HAL_I2C_MASTER_Receive` and `HAL_I2C_MASTER_PollForSlaveReady`.

On this project, HAL status values are non-standard-looking constants. In particular:

- `0xEAEAEAEA` = `HAL_OK`
- `0x5A5A5A5A` = `HAL_TIMEOUT`
- `0xF5F5F5F5` = `HAL_ERROR`

The latest observed `I2C probe HAL status: 0xEAEAEAEA, address: 0x48` is success, not an error.

## Public API currently available

See `pn532/API_GUIDE.md` for the authoritative API details. The public API includes `pn532_read_uid`, `pn532_read_tag_info`, `pn532_card_detector_update`, `pn532_read_ndef_message`, `pn532_ndef_message_to_text`, and `pn532_write_ndef_message`, plus direct MIFARE Classic block functions. NDEF message APIs currently support Classic 1K. See `pn532/API_GUIDE.md` for signatures and limitations.

The example uses `PN532_HAL2_DEVICE_INITIALIZER` from `pn532_hal2.h` for the selected I2C handle, address, timeout, log callback and configurable six-byte key (default `FF FF FF FF FF FF`). `0x60` selects Key A and `0x61` Key B. Direct Classic authentication supports four-byte UIDs. The general raw NDEF read/write API currently supports Classic 1K.

The six-byte MIFARE key is configurable in `pn532_hal2_t`. Generic raw NDEF TLV read/write is implemented for Classic 1K. DESFire file operations are not implemented.

## Demonstrated tags and results

Two Amazon/YARONGTECH ISO14443A MIFARE Classic 1K keyfobs were read successfully:

- UID `02 34 60 93`, ATQA `0x0004`, SAK `0x08`
- UID `02 0B F8 93`, ATQA `0x0004`, SAK `0x08`

Both accepted the standard key as Key B and all sectors/blocks 0–63 were dumped. One tag contained an NDEF-style text payload; the other contained NFC Task Launcher data including `com.jwsoft.nfcactionlauncher`.

A third tag was identified as MIFARE DESFire EV1:

- UID `04 4E 34 72 97 2B 80`, ATQA `0x0444`, SAK `0x20`

DESFire handling is intentionally postponed.

## Current startup and demo behavior

`i2c_bus_recover_if_sda_low` performs a board-specific recovery if SDA is held LOW at startup: deinitialize the selected I2C peripheral, release its configured SCL/SDA pins as open-drain outputs, pulse SCL up to nine times, generate a STOP condition, then reinitialize that peripheral. This solved the previously observed stuck-bus condition. It cannot fix wrong wiring, missing pull-ups or a short circuit.

The current `main.c` is a compact API test loop: it initializes firmware/SAM, calls `pn532_card_detector_poll` once per loop to obtain tag info while updating `card_detected`, reads raw NDEF for Classic 1K, and displays both raw hex and decoded Text records using `pn532_ndef_message_to_text`. It uses `pn532_result_string` and `pn532_tag_type_string` for reusable result/type labels. Pressing W reapplies the `PR TechTalk` test NDEF only to known UID `02 34 60 93`, then reads it back. `PN532_I2C_INSTANCE` in `pn532_hal2.h` selects the CubeMX2 I2C handle used by the example and the bus recovery helper. `pn532_sam_configuration` also sets finite (five) passive activation retries; this prevents no-tag polls from leaving the PN532 running an infinite activation command. The legacy optional UART demo is disabled in the current CMake target. Large NDEF workspaces are static to avoid stack overflow; the user-modifiable linker script reserves 2 KiB for stack. `pn532_read_uid` maps expiry of the passive target-search response window to `PN532_RESULT_NO_TAG`; missing command ACK remains a timeout. NDEF Classic scan failures log the sector/block step through the configured callback.

## Known limitations / next useful work

1. Keep `API_GUIDE.md` synchronized whenever the header or CMake integration changes.
2. Add more tag-specific examples and hardware verification for raw NDEF API calls.
3. Consider DESFire support separately; it does not use the Classic block API.
4. Rebuild and test after every source change:

```sh
cd "/Users/peter/STM32_Workspace/MX2 Example/C562_NFC_cmake"
cmake --build build/debug_GCC_NUCLEO-C562RE
```

## Recommended continuation

First inspect `pn532_hal2.h`, `pn532_hal2.c`, `main.c`, `CMakeLists.txt` and `pn532/API_GUIDE.md`. Preserve generated CubeMX2 files. Implement future features in the reusable driver, not by expanding `main.c`, unless a change is specifically board/demo-only.


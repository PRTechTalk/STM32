# PN532 HAL2 API and integration guide

Maintained by **PR TechTalk**. YouTube: [@prtechtalk416](https://www.youtube.com/@prtechtalk416).

Updated 2026-11-30. Keep this guide synchronized with changes to the public header, configuration, return values and example application.

This driver communicates with a PN532 over blocking STM32 HAL2 I2C calls. Its application-facing API separates UID detection, tag information, NDEF message read and NDEF message write. The current NDEF memory implementation supports MIFARE Classic 1K. The implementation was developed on NUCLEO-C562RE with STM32CubeMX2 and STM32CubeIDE. Other STM32 families require compatible HAL2 headers and functions.

## Files and build integration

Copy `pn532_hal2.c` and `pn532_hal2.h` into the destination project. Add the source and include directory to its CMake target.

```cmake
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    pn532/pn532_hal2.c
)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/pn532
)
```

The driver includes `stm32_hal.h`. Enable the HAL2 I2C module in CubeMX2. The optional demonstration also requires HAL2 UART. The original soonuse `pn532.c` and `pn532.h` are not dependencies.

The project also has an optional board-specific I2C recovery helper in `pn532/i2c_bus_recovery.c` and `.h`. The selected CubeMX2 I2C instance is controlled by `PN532_I2C_INSTANCE` in `pn532_hal2.h`; the helper obtains the matching generated handle/init/deinit functions and recovers the configured SCL/SDA pins. The recovery implementation is not part of the portable PN532 protocol itself.

## Hardware and CubeMX2 configuration

Select I2C mode on the PN532 module before powering it up. On the Elechouse V3 module, switch 1 is ON and switch 2 is OFF. Connect SDA, SCL, a common ground and the module supply. Confirm pull-ups and signal voltage match the connected boards.

The current NUCLEO-C562RE example uses I2C1 at 100 kHz with 7-bit addressing, open-drain SDA/SCL and external/module pull-ups.

| Signal | MCU pin | Board connection |
|---|---|---|
| I2C1 SDA | PB7 | D14 |
| I2C1 SCL | PB6 | D15 |
| USART2 TX | PA2 | ST-LINK Virtual COM Port |
| USART2 RX | PA3 | ST-LINK Virtual COM Port |

The example terminal uses 115200 baud, 8 data bits, no parity, one stop bit and no flow control. Allow approximately 500 ms after power-up before starting communication.

## Device configuration

Initialize the peripherals before configuring the device.

```c
/* PN532 settings are defined before the device initializer in pn532_hal2.h. */
#include "pn532_hal2.h"

pn532_hal2_t nfc = PN532_HAL2_DEVICE_INITIALIZER;
```

The default defines are `PN532_I2C_INSTANCE` (1), `PN532_HAL2_ADDRESS_7BIT` (`0x24`), `PN532_HAL2_TIMEOUT_MS` (100 ms), `PN532_HAL2_LOG_CALLBACK` (disabled), and `PN532_HAL2_MIFARE_KEY_INITIALIZER` (six `0xFF` bytes). Change these defaults in the header or override them with project-wide compiler definitions. The initializer also sets `card_detected` to zero.

To select another enabled CubeMX2 peripheral, set `PN532_I2C_INSTANCE` project-wide (for example, add `target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PN532_I2C_INSTANCE=2)` in CMake). The selection must be consistent across all source files. I2C2/I2C3 must first be generated and enabled in CubeMX2. For bus recovery, define `PN532_I2C_SCL_PORT`, `PN532_I2C_SCL_PIN`, `PN532_I2C_SDA_PORT`, and `PN532_I2C_SDA_PIN` project-wide to match the selected peripheral's actual pins. I2C1 defaults to PB6/PB7.

`i2c` must point to an initialized HAL2 handle. `address_7bit` is the unshifted address. The driver shifts it to `0x48` for HAL calls. `timeout_ms` is used by command transmission; receive polling currently has additional fixed limits and can take several seconds. `log` is an optional callback accepting a null-terminated diagnostic string. `mifare_key` is the six-byte key used by Classic authentication; initialize it explicitly (the example uses the factory default key). `card_detected` is maintained by `pn532_card_detector_update` and is 1 when the latest successful poll found a tag.

Keep the configuration and handle valid throughout every API call. Calls are blocking and must be serialized for a given reader. Buffers and pointers must be valid; the current implementation does not validate every input.

## Public API

| Function | Arguments and result |
|---|---|
| `pn532_read_firmware(dev, version)` | Supply a four-byte output buffer. Returns `HAL_OK` on success, otherwise a HAL error or timeout. Output contains IC identifier, firmware major version, revision and support flags. |
| `pn532_sam_configuration(dev)` | Sets normal SAM mode and configures five finite retries for passive target activation. The finite retry setting is important: PN532 defaults passive activation retries to infinite, which can leave it busy after the host-side wait expires. Call before tag operations. Returns a `pn532_result_t` value. |
| `pn532_read_uid(dev, uid, uid_length, atqa, sak)` | Supply a ten-byte UID buffer and output pointers. Returns `PN532_RESULT_OK` (0) when a tag is found, `PN532_RESULT_NO_TAG` (1) when no passive target is reported within the target-search window, or a negative `pn532_result_t` error. Failure to receive the PN532 ACK remains `PN532_RESULT_TIMEOUT`. Outputs are valid only on success. Searches ISO14443A at 106 kbit/s. |
| `pn532_read_tag_info(dev, info)` | Reads UID, ATQA and SAK and classifies common tag families from SAK. Classification is indicative; it does not identify a specific product from SAK alone. |
| `pn532_tag_type_string(type)` | Returns an English description of the tag family estimate. |
| `pn532_result_string(result)` | Returns an English description of a driver result code. |
| `pn532_card_detector_poll(dev, info)` | Performs one blocking target search, returns UID/ATQA/SAK/type in `info`, and updates `dev->card_detected` from that same search. Prefer this in a detector loop so it does not issue a second activation to fetch tag information. |
| `pn532_card_detector_update(dev)` | Performs one blocking poll without returning tag details. Updates `dev->card_detected` to 1 when a tag is found or 0 when no tag is present. On transport/ACK errors the previous flag value is retained. |
| `pn532_mifare_authenticate(dev, uid, uid_length, block, key_command)` | Classic authentication requires a four-byte UID and a block in 0–63. `key_command` is `0x60` for Key A or `0x61` for Key B. Uses `dev->mifare_key`. Returns `PN532_RESULT_OK` or a typed error, including `PN532_RESULT_AUTHENTICATION`. |
| `pn532_mifare_read_block(dev, block, data_out)` | Supply a 16-byte output buffer. Authenticate the corresponding sector first. Returns `PN532_RESULT_OK` or a typed error. |
| `pn532_mifare_write_block(dev, block, data)` | Writes one 16-byte data block after sector authentication. Block 0 and all sector trailers (blocks 3, 7, ..., 63) are rejected with `PN532_RESULT_PROTECTED_BLOCK`. Returns `PN532_RESULT_OK` or a typed error. |
| `pn532_mifare_replace_ndef_text(dev, expected_uid, old_text, new_text, key_command)` | Demonstration-specific recovery helper for UID `02 34 60 93`; rejects other UIDs and strings. General applications should use the NDEF message APIs below. |
| `pn532_read_ndef_message(dev, tag, key_command, message, capacity, message_length)` | Reads the complete raw NDEF message from a Classic 1K tag. Supports short and extended NDEF TLV lengths and preserves all NDEF records as bytes. Returns `PN532_RESULT_BUFFER_TOO_SMALL` if the caller buffer is insufficient. |
| `pn532_ndef_message_to_text(message, message_length, text, capacity, text_length)` | Converts a previously read raw NDEF message into text from all well-known Text (`T`) records, joining multiple text records with newline characters. Output is UTF-8/ASCII and NUL-terminated; `capacity` includes the terminator. Non-text records are skipped. UTF-16 Text records return `PN532_RESULT_UNSUPPORTED_ENCODING`. |
| `pn532_write_ndef_message(dev, tag, key_command, message, message_length)` | Replaces the existing NDEF TLV message on a Classic 1K tag, or creates one on an empty Classic 1K data area. It preserves other TLVs, checks capacity, writes only changed data blocks with the NDEF header block last, and verifies each block. Supply the full raw NDEF message, including every record header and payload. |
| `pn532_demo_run(dev, uart)` | Available when `PN532_HAL2_ENABLE_DEMO=1`. Requires initialized UART. Runs a blocking scan/dump loop after successful reader setup. |


## Result codes

Integer-returning APIs use the `pn532_result_t` values declared in the public header:

- `PN532_RESULT_OK` (0): operation completed successfully.
- `PN532_RESULT_NO_TAG` (1): no ISO14443A target was found.
- `PN532_RESULT_TIMEOUT` (-1): PN532 did not become ready before the polling limit, or HAL returned timeout.
- `PN532_RESULT_COMMUNICATION` (-2): HAL/I2C communication failure.
- `PN532_RESULT_PROTOCOL` (-3): unexpected or malformed PN532 frame/status.
- `PN532_RESULT_AUTHENTICATION` (-4): MIFARE authentication was rejected (PN532 status `0x14`).
- `PN532_RESULT_INVALID_ARGUMENT` (-5): invalid pointer, block, UID length or key selector.
- `PN532_RESULT_PROTECTED_BLOCK` (-6): write was requested for manufacturer block 0 or a sector trailer.
- `PN532_RESULT_TAG_MISMATCH` (-7): the currently selected tag UID differs from the expected UID.
- `PN532_RESULT_NDEF_MISMATCH` (-8): NDEF/TLV data does not match the supported layout or is unsafe to replace.
- `PN532_RESULT_WRITE_VERIFY` (-9): a written block did not match when read back.
- `PN532_RESULT_NDEF_NOT_FOUND` (-10): no NDEF TLV exists.
- `PN532_RESULT_BUFFER_TOO_SMALL` (-11): output buffer or available Classic 1K storage is too small.
- `PN532_RESULT_UNSUPPORTED_TAG` (-12): the operation requires a MIFARE Classic 1K tag.
- `PN532_RESULT_NDEF_TEXT_NOT_FOUND` (-13): the raw message has no well-known Text record.
- `PN532_RESULT_UNSUPPORTED_ENCODING` (-14): a Text record uses UTF-16, which the text decoder does not convert.

`pn532_read_firmware` retains its HAL2 `hal_status_t` return type.

## Simple application flow

```c
pn532_tag_info_t tag;
uint8_t ndef[PN532_CLASSIC1K_NDEF_CAPACITY];
uint16_t ndef_length = 0U;

if (pn532_card_detector_update(&nfc) == PN532_RESULT_OK && nfc.card_detected)
{
    if (pn532_read_tag_info(&nfc, &tag) == PN532_RESULT_OK)
    {
        if (tag.type == PN532_TAG_MIFARE_CLASSIC_1K &&
            pn532_read_ndef_message(&nfc, &tag, 0x61U, ndef, sizeof(ndef), &ndef_length) == PN532_RESULT_OK)
        {
            /* Parse all NDEF records in ndef[0..ndef_length-1]. */
        }
    }
}
```

`pn532_read_ndef_message` reads raw NDEF bytes from the tag. Pass those bytes to `pn532_ndef_message_to_text` to extract readable Text records without reading the tag again:

```c
uint8_t raw[PN532_CLASSIC1K_NDEF_CAPACITY];
char text[PN532_CLASSIC1K_NDEF_CAPACITY + 1U];
uint16_t raw_length = 0U;
uint16_t text_length = 0U;

int result = pn532_read_ndef_message(&nfc, &tag, 0x61U,
                                     raw, sizeof(raw), &raw_length);
if (result == PN532_RESULT_OK)
{
    result = pn532_ndef_message_to_text(raw, raw_length,
                                        text, sizeof(text), &text_length);
}
```

To write, prepare a complete raw NDEF message (one or more records), then call:

```c
int result = pn532_write_ndef_message(&nfc, &tag, 0x61U, new_ndef, new_ndef_length);
```

The driver stores NDEF TLV data in MIFARE Classic 1K data blocks 4–6, 8–10, and so on, skipping sector trailers. It authenticates each sector with the configured six-byte key. `key_command` selects Key A (`0x60`) or Key B (`0x61`). Keep the tag on the antenna for the full blocking call. The detector API is also blocking; call it from the main loop at a suitable interval rather than from an interrupt handler.

The older single-block functions remain available for applications that need direct Classic block access. Authenticate the corresponding sector before reading or writing. Block 0 and sector trailers are always rejected by `pn532_mifare_write_block`.

## Optional demonstration

The header defaults the demo to disabled. Enable it consistently for all translation units in the example target.

```cmake
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    PN532_HAL2_ENABLE_DEMO=1
)
```

```c
#if PN532_HAL2_ENABLE_DEMO
pn532_demo_run(&nfc, mx_usart2_uart_gethandle());
#endif
```

The current project `main.c` is a compact API test loop. It initializes the PN532, calls `pn532_card_detector_poll` once per iteration to fetch tag information and update the detector flag from the same activation, and prints UID/tag information. It prints both the complete raw NDEF message and decoded NDEF Text records for Classic 1K. Press `W` after detection to reapply the NDEF Text message `PR TechTalk` using the generic write API. This write test is restricted to UID `02 34 60 93` and performs a separate NDEF readback. The test loop does not write other tags.

Set the definition to 0 or remove it when using individual API calls in your application.

## Diagnostics and current limits

For the NUCLEO-C562RE example, reserve 2 KiB of stack in the linker script (`STACK_SIZE = 0x800`). A 1 KiB setting (`0x400`) produced `CFSR.STKOF` during the MIFARE Classic NDEF-read path in this project. `STKOF` indicates stack overflow on Cortex-M33; increase the application stack reservation if this fault occurs. The linker script is application-specific and is not included in this standalone driver. Other boards and call paths require their own stack sizing.

The demo prints the raw HAL status of the initial I2C probe and the shifted address argument. Use the HAL status definitions supplied with the target project when interpreting this hexadecimal value.

In this C5 HAL2 version, `0x5A5A5A5A` is `HAL_TIMEOUT`. The example application's startup failure path prints PB6/SCL and PB7/SDA levels after the demo returns. These board-specific checks belong to main.c and should be adapted when porting. Idle I2C lines normally read HIGH. A LOW level can indicate a held bus, missing pull-ups or a connection/power problem and needs electrical verification.

- PN532 status `0x14` during AUTH means MIFARE authentication failed. The tested tags accepted the standard key as Key B.
- `pn532_sam_configuration` sets `MxRtyPassiveActivation` to five. PN532 defaults this value to `0xFF` (infinite); finite retries ensure an absent-tag activation finishes and the next poll can start cleanly.
- The demo attempts firmware detection even if its initial address-only probe fails. Two firmware attempts are allowed with a 200 ms interval. If both fail, the demo returns to the application without starting tag scanning.
- Keep the tag on the antenna throughout a memory dump.
- Tag scanning returns distinct no-tag, timeout, communication and protocol results. Hardware behavior should still be checked when diagnosing a bus or tag-removal issue.
- Firmware and SAM operations use their existing dedicated frame handlers. Classic exchange validates response framing and checksum.
- Classic authentication accepts the six-byte key configured in `pn532_hal2_t`. Data-block writing is implemented; block 0 and sector trailers are rejected by the API. General raw-message NDEF read/write APIs support MIFARE Classic 1K. The NDEF Text convenience replacement helper remains limited to the demonstrated UID and message. DESFire file operations are future extensions.
- The optional demo handles Classic 1K dumps. Other tag families may be identified but do not receive an automatic memory dump.
- Porting to another HAL2 family requires checking `stm32_hal.h`, HAL2 I2C/UART availability and the generated peripheral initialization.

## Validation

The NUCLEO example calls `i2c_bus_recover_if_sda_low` at startup. If SDA is LOW, the helper deinitializes the selected I2C peripheral, releases its SCL/SDA pins as open-drain outputs, sends up to nine SCL pulses and generates STOP, then initializes the selected peripheral again. I2C1 uses PB6/PB7 by default. For I2C2 or I2C3, the corresponding `mx_i2cN.h` must be generated and the four `PN532_I2C_*` GPIO macros must identify that bus's actual SCL/SDA pins. The recovery cannot repair a short circuit or incorrect wiring and assumes SCL can rise.

Classic 1K dumps of blocks 0–63 were verified on two physical tags before the driver/demo refactoring. The current refactoring builds successfully in STM32CubeIDE's CMake project. Repeat the firmware and tag-dump checks on hardware after integrating it into another project.

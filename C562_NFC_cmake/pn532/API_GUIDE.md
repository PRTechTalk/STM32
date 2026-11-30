# PN532 HAL2 API and integration guide

Maintained by **PR TechTalk**. YouTube: [@prtechtalk416](https://www.youtube.com/@prtechtalk416).

Updated 2026-11-30. This guide describes the HAL2 driver and the NUCLEO-C562RE example integration.

The driver communicates with a PN532 over blocking STM32 HAL2 I2C calls. Its application-facing API separates UID detection, tag information, raw NDEF message access, and record decoding. NDEF memory operations support MIFARE Classic 1K and ISO14443-4 Type 4 tags. The Type 4 path was validated with an ST M24SR64-Y using ISO-DEP APDUs. DESFire file-system operations are not implemented.

## Build integration

Copy `pn532_hal2.c` and `pn532_hal2.h` into the destination project, add the source and include directory to its CMake target, and enable the HAL2 I2C module in CubeMX2:

```cmake
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    pn532/pn532_hal2.c
)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/pn532
)
```

The optional board-specific recovery helper is `pn532/i2c_bus_recovery.c/.h`. It needs HAL2 GPIO and correct SCL/SDA pin definitions. It is not required for normal PN532 protocol operation.

## Hardware example

The tested board is NUCLEO-C562RE with STM32C562RET6 and an Elechouse PN532 V3 set to I2C mode. I2C1 SCL is PB6/D15 and SDA is PB7/D14. The PN532 7-bit address is `0x24`; HAL2 calls use the shifted value `0x48`. USART2 terminal settings are 115200 baud, 8-N-1, no flow control. For the Elechouse V3 module, select I2C mode before power-up (switch 1 ON, switch 2 OFF). Use common ground, compatible logic levels, and suitable pull-ups.

The M24SR64-Y communicates with the PN532 as an ISO14443-4 Type 4 tag; it is not accessed through MIFARE Classic blocks. SAK-derived type labels are only estimates. The demonstrated M24SR UID was `02 84 00 67 9D E0 09`.

## Configuration and initialization

Initialize CubeMX2 peripherals before creating the reader instance:

```c
#include "pn532_hal2.h"

pn532_hal2_t nfc = PN532_HAL2_DEVICE_INITIALIZER;
```

The defaults in the public header select I2C1, 7-bit address `0x24`, a 100 ms transmit timeout, no log callback, and MIFARE key `FF FF FF FF FF FF`. Change or override these definitions consistently across translation units. `PN532_M24SR64Y_NDEF_CAPACITY` is 8190 bytes; allocate a message buffer large enough for the expected NDEF message. API calls block and must be serialized for one reader.

The optional `i2c_bus_recovery` module deinitializes and reinitializes the selected peripheral only when configured SDA is low. It pulses SCL up to nine times and generates STOP. It cannot resolve incorrect wiring, missing pull-ups or a short circuit.

## Public API

| API | Purpose |
|---|---|
| `pn532_read_firmware(dev, version)` | Reads IC, firmware version and support flags. Supply a four-byte output buffer; returns HAL2 status. |
| `pn532_sam_configuration(dev)` | Configures normal SAM mode and finite passive activation retries. Call before tag operations. |
| `pn532_read_uid(dev, uid, uid_length, atqa, sak)` | Reads ISO14443A UID, ATQA and SAK. |
| `pn532_read_tag_info(dev, info)` | Reads UID and anti-collision data, and estimates a tag family from SAK. |
| `pn532_card_detector_poll(dev, info)` | Polls once, fills tag information and updates `dev->card_detected` from the same activation. |
| `pn532_card_detector_update(dev)` | Polls once and updates the detector flag without returning tag information. |
| `pn532_tag_type_string(type)` / `pn532_result_string(result)` | Returns English descriptions for type estimates and result codes. |
| `pn532_mifare_authenticate(dev, uid, uid_length, block, key_command)` | Authenticates a Classic sector using configured six-byte key; `0x60` is Key A, `0x61` Key B. |
| `pn532_mifare_read_block(dev, block, data_out)` | Reads one 16-byte block after authentication. |
| `pn532_mifare_write_block(dev, block, data)` | Writes one data block after authentication. Manufacturer block 0 and sector trailers are rejected. |
| `pn532_read_ndef_message(dev, tag, key_command, message, capacity, message_length)` | Reads all raw NDEF message bytes from Classic 1K or ISO14443-4 Type 4. |
| `pn532_ndef_message_to_text(message, length, text, capacity, text_length)` | Extracts all well-known Text (`T`) records and joins them with newlines. Output is NUL-terminated UTF-8/ASCII; UTF-16 Text records return unsupported encoding. |
| `pn532_ndef_message_to_uri(message, length, uri, capacity, uri_length)` | Extracts URI (`U`) records, expands NFC URI identifier prefixes, and returns NUL-terminated text. |
| `pn532_write_ndef_message(dev, tag, key_command, message, message_length)` | Writes a complete raw NDEF message to Classic 1K or Type 4 and verifies it by reading back. |
| `pn532_mifare_replace_ndef_text(...)` | Demonstration helper restricted to its configured Classic UID and expected text. |

For Type 4, the driver selects the NDEF application/file, reads the Capability Container and NLEN, and transfers the NDEF file in APDU-sized chunks. A successful write is checked by reading back the file contents. The `key_command` parameter is used by Classic operations and has no authentication role for Type 4 tags.

## Minimal read and decode example

```c
pn532_tag_info_t tag;
static uint8_t raw[PN532_M24SR64Y_NDEF_CAPACITY];
char decoded_text[128];
char decoded_uri[256];
uint16_t raw_length = 0U;
uint16_t text_length = 0U;
uint16_t uri_length = 0U;

int result = pn532_card_detector_poll(&nfc, &tag);
if (result == PN532_RESULT_OK)
{
    result = pn532_read_ndef_message(&nfc, &tag, 0x61U,
                                     raw, sizeof(raw), &raw_length);
    if (result == PN532_RESULT_OK)
    {
        int text_result = pn532_ndef_message_to_text(raw, raw_length,
                                                     decoded_text, sizeof(decoded_text),
                                                     &text_length);
        int uri_result = pn532_ndef_message_to_uri(raw, raw_length,
                                                   decoded_uri, sizeof(decoded_uri),
                                                   &uri_length);
        /* Handle each decoder result and its decoded output independently. */
    }
}
```

The raw buffer contains the complete NDEF message with every record header and payload. The Text and URI functions decode data already in RAM; they do not communicate with the tag. Applications should choose buffers according to the tag's advertised NDEF capacity and available RAM. For large Type 4 files, avoid putting multi-kilobyte arrays on a small MCU stack.

## Result codes

`pn532_result_t` uses `PN532_RESULT_OK` (0) for success, `PN532_RESULT_NO_TAG` (1) when no tag is reported, and negative values for errors:

- `PN532_RESULT_TIMEOUT` (-1): timeout waiting for the PN532 or HAL operation.
- `PN532_RESULT_COMMUNICATION` (-2): I2C/HAL communication error.
- `PN532_RESULT_PROTOCOL` (-3): malformed frame or unexpected protocol status.
- `PN532_RESULT_AUTHENTICATION` (-4): MIFARE Classic authentication rejected.
- `PN532_RESULT_INVALID_ARGUMENT` (-5): invalid pointer, block, UID length or key selector.
- `PN532_RESULT_PROTECTED_BLOCK` (-6): protected Classic block write requested.
- `PN532_RESULT_TAG_MISMATCH` (-7): detected UID differs from expected UID.
- `PN532_RESULT_NDEF_MISMATCH` (-8): NDEF content is unsafe or does not match an expected format.
- `PN532_RESULT_WRITE_VERIFY` (-9): readback differs from requested data.
- `PN532_RESULT_NDEF_NOT_FOUND` (-10): NDEF TLV/file is missing.
- `PN532_RESULT_BUFFER_TOO_SMALL` (-11): caller's output buffer is too small.
- `PN532_RESULT_UNSUPPORTED_TAG` (-12): tag family is unsupported by the requested operation.
- `PN532_RESULT_NDEF_TEXT_NOT_FOUND` (-13): no Text record is present.
- `PN532_RESULT_UNSUPPORTED_ENCODING` (-14): a Text record uses unsupported UTF-16 encoding.
- `PN532_RESULT_NDEF_URI_NOT_FOUND` (-15): no URI record is present.

`pn532_read_firmware` is the exception: it returns a HAL2 `hal_status_t`.

## Demonstrated guarded counter update

The NUCLEO-C562RE test reads the complete M24SR64-Y NDEF file and prints both raw bytes and decoded records. It recognizes the configured seven-byte UID only. The original test content is a URI record `http://www.st.com/st25-demo` plus Text `PR TechTalk`; after the first update the text becomes `PR TechTalk #1`, then the counter advances on subsequent presentations. The demonstration preserves the URI record and refuses automatic writes if the UID, NDEF read, URI or recognized text/counter does not match the test pattern. The driver-level generic write API is not UID-restricted; applications must provide their own authorization checks before calling it.

Hardware validation reached counter `#7`; each successful write reported that the full NDEF readback matched. The initial NDEF length was 39 bytes with both records; after the counter was added it was 42 bytes. An early failed reread after writing was fixed by verifying the NDEF file while it remained selected in the same Type 4 session.

## Memory management and stack fault findings

A Cortex-M33 HardFault captured during a nested Type 4 write had `CFSR = 0x00100000`, setting `STKOF` (stack overflow). `HFSR.FORCED` showed that the configurable fault escalated to HardFault. The call stack passed through `pn532_exchange`, the Type 4 APDU functions and HAL2 I2C transmit. The fault evidence pointed to stack exhaustion, not proof that total SRAM was exhausted; the BFAR/MMFAR values were not valid for this `STKOF` event.

Large PN532 workspaces and the application's 8 KiB NDEF and decoded-text arrays are static, so they use BSS instead of nested function stack frames. The tested application linker script reserves `STACK_SIZE = 0x1000` (4 KiB), increased from `0x800` (2 KiB). The working debug ELF reported 37,752 bytes text, 96 bytes data and 25,096 bytes BSS; the device has 128 KiB RAM. Keep the 4 KiB stack reservation for this tested configuration, and remeasure if buffers, call nesting, compiler options or interrupts change. Static buffers are shared workspaces: these APIs block and are not reentrant or safe for concurrent calls on the same driver instance.

## Build and hardware validation

Build the STM32CubeIDE CMake project with:

```sh
cmake --build build/debug_GCC_NUCLEO-C562RE
```

Observed hardware validation: PN532 firmware 1.6 / IC `0x32`; M24SR64-Y URI and Text records read; URI remained present through counter updates; Type 4 writes passed full NDEF readback verification. These results validate the shown board, reader and tag combination, not every ISO14443-4 product.

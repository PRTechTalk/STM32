# PN532 / STM32CubeMX2 project handoff

The user communicates in Swedish. Keep source-code comments and API documentation in English.

## Project and hardware

The original project is an STM32CubeMX2 / STM32CubeIDE CMake example for the NUCLEO-C562RE (STM32C562RET6) and Elechouse PN532 V3 over I2C. I2C1 uses PB6/SCL (D15), PB7/SDA (D14); the PN532 7-bit address is `0x24` (`0x48` on HAL2 calls). USART2 terminal is 115200 baud, 8-N-1. The HAL is STM32 HAL2, not legacy HAL.

The M24SR work was continued in a separate local project:

- Active test project: `/Users/peter/STM32_Workspace/MX2 Example/C562_PN532_M24SR_cmake`
- Earlier PN532 project: `/Users/peter/STM32_Workspace/MX2 Example/C562_NFC_cmake`
- Driver API: `pn532/pn532_hal2.h`, `pn532/pn532_hal2.c`
- API guide: `pn532/API_GUIDE.md`

Preserve CubeMX2-generated source files where possible. Make application and driver changes in user-modifiable code and the PN532 module.

## Current driver status

The reusable HAL2 driver provides firmware/SAM setup, UID/tag information, detector polling, MIFARE Classic block and NDEF access, and ISO14443-4 Type 4 NDEF access over ISO-DEP APDUs. Raw NDEF bytes are decoded separately into Text and URI records. Type 4 NDEF reading and writing were verified on an ST M24SR64-Y. This does not implement DESFire's application/file protocol; a SAK label is only an estimate of tag family.

The M24SR64-Y test tag UID was `02 84 00 67 9D E0 09`. The test read a URI record decoding to `http://www.st.com/st25-demo` and a Text record beginning `PR TechTalk`. The test application increments a Text counter per tag presentation, retains the URI record, and verifies the full NDEF readback. A write is refused unless the known UID and recognized original URI/text pattern match. Counter `#7` was observed with successful full readback. Generic library writes are not UID-restricted; application code must perform its own authorization checks.

The standalone PN532 repo and this STM32 project now include the Type 4-capable driver and the M24SR test application. `main.c` reads raw NDEF, decodes URI/Text records, and increments the M24SR Text counter only after UID and recognized-content checks. Classic `W` writes remain limited to the configured demo UID.

## Memory and HardFault finding

A HardFault during a Type 4 write showed `CFSR = 0x00100000`, which sets Cortex-M33 `STKOF` (stack overflow). `HFSR.FORCED` showed configurable-fault escalation. The call stack passed through `pn532_exchange`, Type 4 APDU handling and HAL2 I2C transmit. This is evidence of stack exhaustion, not total SRAM exhaustion; BFAR/MMFAR were not valid for that fault event.

Large Classic NDEF, Type 4 APDU and application message buffers now use static storage rather than nested stack arrays. The working M24SR project linker script reserves `STACK_SIZE = 0x1000` (4 KiB), increased from `0x800` (2 KiB). Its debug ELF measured 37,752 bytes text, 96 bytes data and 25,096 bytes BSS, against 128 KiB RAM. Recheck stack and RAM after changing buffer sizes, call nesting, compiler settings or interrupt usage. Static driver workspaces mean calls are blocking, non-reentrant and must be serialized.

## Build command

For the active M24SR project:

```sh
cd "/Users/peter/STM32_Workspace/MX2 Example/C562_PN532_M24SR_cmake"
cmake --build build/debug_GCC_NUCLEO-C562RE
```

For the earlier Classic-focused example, use its corresponding project directory and build tree.

## Hardware and HAL2 details

- PN532 Elechouse V3: select I2C mode before power-up (switch 1 ON, switch 2 OFF).
- HAL2 status `0xEAEAEAEA` is `HAL_OK`; `0x5A5A5A5A` is `HAL_TIMEOUT`; `0xF5F5F5F5` is `HAL_ERROR` in the tested C5 HAL2 package.
- `pn532_sam_configuration` limits passive activation retries so absent-tag scans can complete.
- Optional `i2c_bus_recovery` is board-specific and only attempts GPIO SCL pulses/STOP when the configured SDA is low. It cannot repair bad wiring or a short.
- API details and result values are in `pn532/API_GUIDE.md`.

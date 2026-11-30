/*
 * PN532 HAL2 Driver
 * Maintained by PR TechTalk
 * YouTube: https://www.youtube.com/@prtechtalk416
 */

#ifndef PN532_HAL2_H
#define PN532_HAL2_H

#include "stm32_hal.h"
#include <stdint.h>

/* -------------------------------------------------------------------------- */
/* User configuration                                                         */
/* -------------------------------------------------------------------------- */

/* Select the CubeMX2 I2C peripheral connected to the PN532 (1, 2 or 3). */
#ifndef PN532_I2C_INSTANCE
#define PN532_I2C_INSTANCE 1
#endif

/*
 * For I2C2/I2C3 recovery, set these to the selected bus pins from CubeMX2.
 * Leave them undefined for I2C1, which defaults to PB6/PB7 below.
 * Example only; replace the port and pins with the actual CubeMX2 assignment:
 * #define PN532_I2C_SCL_PORT HAL_GPIOB
 * #define PN532_I2C_SCL_PIN  HAL_GPIO_PIN_10
 * #define PN532_I2C_SDA_PORT HAL_GPIOB
 * #define PN532_I2C_SDA_PIN  HAL_GPIO_PIN_11
 */

/* Default PN532 settings used by PN532_HAL2_DEVICE_INITIALIZER. */
#ifndef PN532_HAL2_ADDRESS_7BIT
#define PN532_HAL2_ADDRESS_7BIT 0x24U
#endif

#ifndef PN532_HAL2_TIMEOUT_MS
#define PN532_HAL2_TIMEOUT_MS 100U
#endif

#ifndef PN532_HAL2_LOG_CALLBACK
#define PN532_HAL2_LOG_CALLBACK 0
#endif

#ifndef PN532_HAL2_MIFARE_KEY_INITIALIZER
#define PN532_HAL2_MIFARE_KEY_INITIALIZER {0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU}
#endif

/* Set to 1 project-wide to compile the optional blocking UART demo. */
#ifndef PN532_HAL2_ENABLE_DEMO
#define PN532_HAL2_ENABLE_DEMO 0
#endif

/* -------------------------------------------------------------------------- */
/* CubeMX2 I2C binding                                                        */
/* -------------------------------------------------------------------------- */

/* Maps the selected instance to the generated handle and peripheral functions. */
#if PN532_I2C_INSTANCE == 1
#include "mx_i2c1.h"
#define PN532_I2C_GET_HANDLE() mx_i2c1_i2c_gethandle()
#define PN532_I2C_INIT() mx_i2c1_i2c_init()
#define PN532_I2C_DEINIT() mx_i2c1_i2c_deinit()
#ifndef PN532_I2C_SCL_PORT
#define PN532_I2C_SCL_PORT PB6_PORT
#endif
#ifndef PN532_I2C_SCL_PIN
#define PN532_I2C_SCL_PIN PB6_PIN
#endif
#ifndef PN532_I2C_SDA_PORT
#define PN532_I2C_SDA_PORT PB7_PORT
#endif
#ifndef PN532_I2C_SDA_PIN
#define PN532_I2C_SDA_PIN PB7_PIN
#endif
#elif PN532_I2C_INSTANCE == 2
#include "mx_i2c2.h"
#define PN532_I2C_GET_HANDLE() mx_i2c2_i2c_gethandle()
#define PN532_I2C_INIT() mx_i2c2_i2c_init()
#define PN532_I2C_DEINIT() mx_i2c2_i2c_deinit()
#if !defined(PN532_I2C_SCL_PORT) || !defined(PN532_I2C_SCL_PIN) || \
    !defined(PN532_I2C_SDA_PORT) || !defined(PN532_I2C_SDA_PIN)
#error Define PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, PN532_I2C_SDA_PORT and PN532_I2C_SDA_PIN for I2C2 recovery
#endif
#elif PN532_I2C_INSTANCE == 3
#include "mx_i2c3.h"
#define PN532_I2C_GET_HANDLE() mx_i2c3_i2c_gethandle()
#define PN532_I2C_INIT() mx_i2c3_i2c_init()
#define PN532_I2C_DEINIT() mx_i2c3_i2c_deinit()
#if !defined(PN532_I2C_SCL_PORT) || !defined(PN532_I2C_SCL_PIN) || \
    !defined(PN532_I2C_SDA_PORT) || !defined(PN532_I2C_SDA_PIN)
#error Define PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, PN532_I2C_SDA_PORT and PN532_I2C_SDA_PIN for I2C3 recovery
#endif
#else
#error PN532_I2C_INSTANCE must be 1, 2 or 3
#endif

/* -------------------------------------------------------------------------- */
/* Buffer sizes                                                               */
/* -------------------------------------------------------------------------- */

#define PN532_UID_MAX_LENGTH 10U
/* Usable data bytes across the 45 data blocks of a MIFARE Classic 1K tag. */
#define PN532_CLASSIC1K_NDEF_CAPACITY 720U
/* Maximum NDEF message size supported for the M24SR64-Y Type 4 Tag file. */
#define PN532_M24SR64Y_NDEF_CAPACITY 8190U

/* -------------------------------------------------------------------------- */
/* Return codes                                                               */
/* -------------------------------------------------------------------------- */

/* Success and card-detection results are non-negative; errors are negative. */
typedef enum {
    PN532_RESULT_OK = 0,
    PN532_RESULT_NO_TAG = 1,
    PN532_RESULT_TIMEOUT = -1,
    PN532_RESULT_COMMUNICATION = -2,
    PN532_RESULT_PROTOCOL = -3,
    PN532_RESULT_AUTHENTICATION = -4,
    PN532_RESULT_INVALID_ARGUMENT = -5,
    PN532_RESULT_PROTECTED_BLOCK = -6,
    PN532_RESULT_TAG_MISMATCH = -7,
    PN532_RESULT_NDEF_MISMATCH = -8,
    PN532_RESULT_WRITE_VERIFY = -9,
    PN532_RESULT_NDEF_NOT_FOUND = -10,
    PN532_RESULT_BUFFER_TOO_SMALL = -11,
    PN532_RESULT_UNSUPPORTED_TAG = -12,
    PN532_RESULT_NDEF_TEXT_NOT_FOUND = -13,
    PN532_RESULT_UNSUPPORTED_ENCODING = -14,
    PN532_RESULT_NDEF_URI_NOT_FOUND = -15
} pn532_result_t;

/* -------------------------------------------------------------------------- */
/* Tag types and data structures                                              */
/* -------------------------------------------------------------------------- */

/* Type is an estimate based on SAK; it is not guaranteed product identification. */
typedef enum {
    PN532_TAG_UNKNOWN = 0,
    PN532_TAG_MIFARE_CLASSIC_MINI,
    PN532_TAG_MIFARE_CLASSIC_1K,
    PN532_TAG_MIFARE_CLASSIC_4K,
    PN532_TAG_MIFARE_ULTRALIGHT,
    PN532_TAG_ISO14443_4
} pn532_tag_type_t;

/* UID and anti-collision information returned by the PN532. */
typedef struct {
    uint8_t uid[PN532_UID_MAX_LENGTH];
    uint8_t uid_length;
    uint16_t atqa;
    uint8_t sak;
    pn532_tag_type_t type;
} pn532_tag_info_t;

/*
 * Runtime state for one PN532 reader.
 * Initialize I2C with CubeMX2 before use. Calls block and must be serialized.
 */
typedef struct {
    hal_i2c_handle_t *i2c;       /* Initialized HAL2 handle selected above. */
    uint8_t address_7bit;        /* Unshifted I2C address, normally 0x24. */
    uint32_t timeout_ms;         /* HAL transmit timeout. */
    void (*log)(const char *text); /* Optional diagnostic callback; may be NULL. */
    uint8_t mifare_key[6];       /* Key used by MIFARE Classic authentication. */
    volatile uint8_t card_detected; /* Updated by pn532_card_detector_update(). */
} pn532_hal2_t;

/* Create a reader instance from the project-wide settings above. */
#define PN532_HAL2_DEVICE_INITIALIZER \
    { \
        .i2c = PN532_I2C_GET_HANDLE(), \
        .address_7bit = PN532_HAL2_ADDRESS_7BIT, \
        .timeout_ms = PN532_HAL2_TIMEOUT_MS, \
        .log = PN532_HAL2_LOG_CALLBACK, \
        .mifare_key = PN532_HAL2_MIFARE_KEY_INITIALIZER, \
        .card_detected = 0U \
    }

/* -------------------------------------------------------------------------- */
/* Reader setup and tag detection                                             */
/* -------------------------------------------------------------------------- */

/* Read IC, firmware version and feature flags. */
hal_status_t pn532_read_firmware(pn532_hal2_t *dev, uint8_t version[4]);

/* Configure normal SAM mode and bounded passive activation retries. */
int pn532_sam_configuration(pn532_hal2_t *dev);

/* Read a tag UID and its ISO14443A ATQA/SAK values. */
int pn532_read_uid(pn532_hal2_t *dev, uint8_t *uid, uint8_t *uid_length,
                   uint16_t *atqa, uint8_t *sak);

/* Read UID and classify common tag families from SAK. */
int pn532_read_tag_info(pn532_hal2_t *dev, pn532_tag_info_t *info);

/* Poll once and return the detected tag information while updating card_detected. */
int pn532_card_detector_poll(pn532_hal2_t *dev, pn532_tag_info_t *info);

/* Poll once without returning tag details; update card_detected on a conclusive result. */
int pn532_card_detector_update(pn532_hal2_t *dev);

/* Convert result codes and SAK-based tag types to English descriptions. */
const char *pn532_result_string(pn532_result_t result);
const char *pn532_tag_type_string(pn532_tag_type_t type);

/* -------------------------------------------------------------------------- */
/* MIFARE Classic block access                                                */
/* -------------------------------------------------------------------------- */

/* Authenticate a sector using Key A (0x60) or Key B (0x61) and dev->mifare_key. */
int pn532_mifare_authenticate(pn532_hal2_t *dev, const uint8_t *uid,
                              uint8_t uid_length, uint8_t block, uint8_t key_command);

/* Read 16 bytes from an already authenticated block. */
int pn532_mifare_read_block(pn532_hal2_t *dev, uint8_t block, uint8_t data_out[16]);

/* Write a data block; block 0 and sector trailers are rejected. */
int pn532_mifare_write_block(pn532_hal2_t *dev, uint8_t block, const uint8_t data[16]);

/* -------------------------------------------------------------------------- */
/* NDEF read, decode and write                                                */
/* -------------------------------------------------------------------------- */

/* Read all raw NDEF message bytes from MIFARE Classic 1K or ISO14443-4 Type 4 tags. */
int pn532_read_ndef_message(pn532_hal2_t *dev, const pn532_tag_info_t *tag,
                            uint8_t key_command, uint8_t *message,
                            uint16_t capacity, uint16_t *message_length);

/* Extract UTF-8/ASCII Text records from raw NDEF bytes, joined with newlines. */
int pn532_ndef_message_to_text(const uint8_t *message, uint16_t message_length,
                               char *text, uint16_t capacity,
                               uint16_t *text_length);

/* Extract URI records from raw NDEF bytes and expand their URI identifier prefixes. */
int pn532_ndef_message_to_uri(const uint8_t *message, uint16_t message_length,
                              char *uri, uint16_t capacity,
                              uint16_t *uri_length);

/* Write a complete raw NDEF message to MIFARE Classic 1K or ISO14443-4 Type 4 tags. */
int pn532_write_ndef_message(pn532_hal2_t *dev, const pn532_tag_info_t *tag,
                             uint8_t key_command, const uint8_t *message,
                             uint16_t message_length);

/* Replace a matching Text record on the demonstrated tag; this is demo-specific. */
int pn532_mifare_replace_ndef_text(pn532_hal2_t *dev, const uint8_t expected_uid[4],
                                   const char *old_text, const char *new_text,
                                   uint8_t key_command);

/* -------------------------------------------------------------------------- */
/* Optional legacy UART demo                                                  */
/* -------------------------------------------------------------------------- */

#if PN532_HAL2_ENABLE_DEMO
/* Blocking demonstration loop; requires an initialized UART. */
void pn532_demo_run(pn532_hal2_t *dev, hal_uart_handle_t *uart);
#endif

#endif /* PN532_HAL2_H */

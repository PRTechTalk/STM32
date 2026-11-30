/*
 * PN532 HAL2 Driver implementation
 * Maintained by PR TechTalk
 * YouTube: https://www.youtube.com/@prtechtalk416
 */

#include "pn532_hal2.h"
#include <stdio.h>
#include <string.h>

/* Shared workspaces keep large Classic 1K buffers off the limited MCU stack. */
static uint8_t pn532_ndef_read_workspace[PN532_CLASSIC1K_NDEF_CAPACITY];
static uint8_t pn532_ndef_original_workspace[PN532_CLASSIC1K_NDEF_CAPACITY];
static uint8_t pn532_ndef_updated_workspace[PN532_CLASSIC1K_NDEF_CAPACITY];
static uint8_t pn532_ndef_block_map[45U];
/* Shared Type 4 workspaces keep nested APDU frames off the MCU stack. */
static uint8_t pn532_exchange_frame[260U];
static uint8_t pn532_type4_command[260U];
static uint8_t pn532_type4_response[264U];
static uint8_t pn532_type4_cc[128U];
static uint8_t pn532_type4_write_apdu[245U];
static uint8_t pn532_type4_verify_buffer[240U];

static int pn532_exchange(pn532_hal2_t *dev, const uint8_t *data, uint8_t data_length,
                          uint8_t *response, uint16_t response_length);

static void pn532_log(pn532_hal2_t *dev, const char *text)
{
    if (dev != NULL && dev->log != NULL) dev->log(text);
}

static int pn532_hal_result(hal_status_t status)
{
    if (status == HAL_OK) return PN532_RESULT_OK;
    if (status == HAL_TIMEOUT) return PN532_RESULT_TIMEOUT;
    return PN532_RESULT_COMMUNICATION;
}

hal_status_t pn532_read_firmware(pn532_hal2_t *dev, uint8_t version[4])
{
    hal_i2c_handle_t *i2c = dev->i2c;

    const uint8_t command[] = {
        0x00, 0x00, 0xFF, 0x02, 0xFE,
        0xD4, 0x02, 0x2A, 0x00
    };

    const uint8_t expected_ack[] = {
        0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00
    };

    uint8_t ack[7];       /* status byte + 6-byte ACK */
    uint8_t response[14]; /* status byte + 13-byte PN532 frame */

    if (HAL_I2C_MASTER_Transmit(i2c, (dev->address_7bit << 1),
                                command, sizeof(command), dev->timeout_ms) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Wait for the PN532 ACK packet. */
    uint8_t ready = 0U;
    for (uint32_t n = 0; n < 100U; n++)
    {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1),
                                   ack, sizeof(ack), 20U) == HAL_OK &&
            (ack[0] & 0x01U) != 0U)
        {
            ready = 1U;
            break;
        }

        HAL_Delay(10);
    }

    if (ready == 0U)
    {
        return HAL_TIMEOUT;
    }


    char debug[120];

    snprintf(debug, sizeof(debug),
             "ACK: %02X %02X %02X %02X %02X %02X %02X\r\n",
             ack[0], ack[1], ack[2], ack[3],
             ack[4], ack[5], ack[6]);

    pn532_log(dev, debug);








    /* The ACK starts after the status byte in ack[0]. */
    if (memcmp(&ack[1], expected_ack, sizeof(expected_ack)) != 0)
    {
        return HAL_ERROR;
    }

    /* Wait for the PN532 response packet. */
    ready = 0U;
    for (uint32_t n = 0; n < 100U; n++)
    {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1),
                                   response, sizeof(response), 20U) == HAL_OK &&
            (response[0] & 0x01U) != 0U)
        {
            ready = 1U;
            break;
        }

        HAL_Delay(10);
    }

    if (ready == 0U)
    {
        return HAL_TIMEOUT;
    }

    snprintf(debug, sizeof(debug),
             "RESP: %02X %02X %02X %02X %02X %02X %02X "
             "%02X %02X %02X %02X %02X %02X %02X\r\n",
             response[0], response[1], response[2], response[3],
             response[4], response[5], response[6], response[7],
             response[8], response[9], response[10], response[11],
             response[12], response[13]);

    pn532_log(dev, debug);

    /*
     * response[0] is the I2C status byte.
     * The PN532 frame starts at response[1]:
     * 00 00 FF 06 FA D5 03 IC VER REV SUPPORT DCS 00
     */
    if (response[1]  != 0x00U ||
        response[2]  != 0x00U ||
        response[3]  != 0xFFU ||
        response[4]  != 0x06U ||
        response[5]  != 0xFAU ||
        response[6]  != 0xD5U ||
        response[7]  != 0x03U ||
        response[13] != 0x00U)
    {
        return HAL_ERROR;
    }

    version[0] = response[8];  /* IC identifier */
    version[1] = response[9];  /* firmware version */
    version[2] = response[10]; /* revision */
    version[3] = response[11]; /* supported features */

    return HAL_OK;
}

int pn532_read_uid(pn532_hal2_t *dev, uint8_t *uid, uint8_t *uid_length,
                          uint16_t *atqa, uint8_t *sak)
{
    if (dev == NULL || dev->i2c == NULL || uid == NULL || uid_length == NULL ||
        atqa == NULL || sak == NULL)
        return PN532_RESULT_INVALID_ARGUMENT;
    hal_i2c_handle_t *i2c = dev->i2c;
    const uint8_t command[] = {
        0x00, 0x00, 0xFF, 0x04, 0xFC,
        0xD4, 0x4A, 0x01, 0x00, 0xE1, 0x00
    };
    const uint8_t expected_ack[] = { 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00 };
    uint8_t ack[7];
    uint8_t response[32];
    uint8_t ready;

    if (HAL_I2C_MASTER_Transmit(i2c, (dev->address_7bit << 1),
                                command, sizeof(command), dev->timeout_ms) != HAL_OK)
        return PN532_RESULT_COMMUNICATION;

    ready = 0U;
    for (uint32_t n = 0; n < 100U; n++) {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1),
                                   ack, sizeof(ack), 20U) == HAL_OK &&
            (ack[0] & 1U) != 0U) {
            ready = 1U;
            break;
        }
        HAL_Delay(10);
    }
    if (ready == 0U)
        return PN532_RESULT_TIMEOUT;
    if (memcmp(&ack[1], expected_ack, 6U) != 0)
        return PN532_RESULT_PROTOCOL;

    ready = 0U;
    for (uint32_t n = 0; n < 200U; n++) {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1),
                                   response, sizeof(response), 20U) == HAL_OK &&
            (response[0] & 1U) != 0U) {
            ready = 1U;
            break;
        }
        HAL_Delay(10);
    }
    if (ready == 0U)
        return PN532_RESULT_NO_TAG;
    if (response[6] != 0xD5U || response[7] != 0x4BU)
        return PN532_RESULT_PROTOCOL;

    if (response[8] == 0U)
        return PN532_RESULT_NO_TAG;

    *uid_length = response[13];
    if (*uid_length > 10U)
        return PN532_RESULT_PROTOCOL;

    memcpy(uid, &response[14], *uid_length);
    *atqa = ((uint16_t)response[10] << 8) | response[11];
    *sak = response[12];
    return PN532_RESULT_OK;
}

static pn532_tag_type_t pn532_classify_tag(uint8_t sak)
{
    switch (sak)
    {
        case 0x09U: return PN532_TAG_MIFARE_CLASSIC_MINI;
        case 0x08U: return PN532_TAG_MIFARE_CLASSIC_1K;
        case 0x18U: return PN532_TAG_MIFARE_CLASSIC_4K;
        case 0x00U: return PN532_TAG_MIFARE_ULTRALIGHT;
        case 0x20U: return PN532_TAG_ISO14443_4;
        default: return PN532_TAG_UNKNOWN;
    }
}

const char *pn532_tag_type_string(pn532_tag_type_t type)
{
    switch (type)
    {
        case PN532_TAG_MIFARE_CLASSIC_MINI: return "MIFARE Classic Mini (SAK estimate)";
        case PN532_TAG_MIFARE_CLASSIC_1K: return "MIFARE Classic 1K (SAK estimate)";
        case PN532_TAG_MIFARE_CLASSIC_4K: return "MIFARE Classic 4K (SAK estimate)";
        case PN532_TAG_MIFARE_ULTRALIGHT: return "MIFARE Ultralight-compatible (SAK estimate)";
        case PN532_TAG_ISO14443_4: return "ISO14443-4 (SAK estimate; may include DESFire)";
        default: return "Unknown ISO14443A tag";
    }
}

const char *pn532_result_string(pn532_result_t result)
{
    switch (result)
    {
        case PN532_RESULT_OK: return "success";
        case PN532_RESULT_NO_TAG: return "no tag";
        case PN532_RESULT_TIMEOUT: return "timeout";
        case PN532_RESULT_COMMUNICATION: return "I2C communication error";
        case PN532_RESULT_PROTOCOL: return "PN532 protocol error";
        case PN532_RESULT_AUTHENTICATION: return "MIFARE authentication failed";
        case PN532_RESULT_INVALID_ARGUMENT: return "invalid argument";
        case PN532_RESULT_PROTECTED_BLOCK: return "protected MIFARE block";
        case PN532_RESULT_TAG_MISMATCH: return "tag UID changed";
        case PN532_RESULT_NDEF_MISMATCH: return "unsafe or unsupported NDEF layout";
        case PN532_RESULT_WRITE_VERIFY: return "write verification failed";
        case PN532_RESULT_NDEF_NOT_FOUND: return "NDEF application or file not found";
        case PN532_RESULT_BUFFER_TOO_SMALL: return "buffer or tag capacity too small";
        case PN532_RESULT_UNSUPPORTED_TAG: return "tag type not supported for NDEF memory access";
        case PN532_RESULT_NDEF_TEXT_NOT_FOUND: return "no NDEF Text record found";
        case PN532_RESULT_UNSUPPORTED_ENCODING: return "UTF-16 NDEF Text is unsupported";
        case PN532_RESULT_NDEF_URI_NOT_FOUND: return "no NDEF URI record found";
        default: return "unknown PN532 result";
    }
}

int pn532_read_tag_info(pn532_hal2_t *dev, pn532_tag_info_t *info)
{
    if (dev == NULL || info == NULL)
        return PN532_RESULT_INVALID_ARGUMENT;
    memset(info, 0, sizeof(*info));
    int result = pn532_read_uid(dev, info->uid, &info->uid_length,
                                &info->atqa, &info->sak);
    if (result != PN532_RESULT_OK)
        return result;
    info->type = pn532_classify_tag(info->sak);
    return PN532_RESULT_OK;
}

int pn532_card_detector_poll(pn532_hal2_t *dev, pn532_tag_info_t *info)
{
    if (dev == NULL || info == NULL)
        return PN532_RESULT_INVALID_ARGUMENT;
    int result = pn532_read_tag_info(dev, info);
    if (result == PN532_RESULT_OK)
        dev->card_detected = 1U;
    else if (result == PN532_RESULT_NO_TAG)
        dev->card_detected = 0U;
    return result;
}

int pn532_card_detector_update(pn532_hal2_t *dev)
{
    if (dev == NULL)
        return PN532_RESULT_INVALID_ARGUMENT;
    pn532_tag_info_t info;
    return pn532_card_detector_poll(dev, &info);
}

int pn532_sam_configuration(pn532_hal2_t *dev)
{
    if (dev == NULL || dev->i2c == NULL)
        return PN532_RESULT_INVALID_ARGUMENT;
    hal_i2c_handle_t *i2c = dev->i2c;
    const uint8_t command[] = {
        0x00, 0x00, 0xFF, 0x05, 0xFB,
        0xD4, 0x14, 0x01, 0x14, 0x01, 0x02, 0x00
    };
    const uint8_t expected_ack[] = { 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00 };
    uint8_t ack[7];
    uint8_t response[12];

    if (HAL_I2C_MASTER_Transmit(i2c, (dev->address_7bit << 1),
                                command, sizeof(command), dev->timeout_ms) != HAL_OK)
        return PN532_RESULT_COMMUNICATION;

    for (uint32_t n = 0; n < 100U; n++) {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1),
                                   ack, sizeof(ack), 20U) == HAL_OK &&
            (ack[0] & 1U) != 0U) {
            if (memcmp(&ack[1], expected_ack, 6U) != 0)
                return PN532_RESULT_PROTOCOL;
            break;
        }
        if (n == 99U)
            return PN532_RESULT_TIMEOUT;
        HAL_Delay(10);
    }

    uint8_t sam_ready = 0U;
    for (uint32_t n = 0; n < 200U; n++) {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1),
                                   response, sizeof(response), 20U) == HAL_OK &&
            (response[0] & 1U) != 0U) {
            if (response[6] != 0xD5U || response[7] != 0x15U)
                return PN532_RESULT_PROTOCOL;
            sam_ready = 1U;
            break;
        }
        HAL_Delay(10);
    }
    if (sam_ready == 0U)
        return PN532_RESULT_TIMEOUT;

    /* Bound passive activation so a no-tag search cannot leave the PN532 busy indefinitely. */
    const uint8_t retry_config[] = {0xD4U, 0x32U, 0x05U, 0x00U, 0x00U, 0x05U};
    uint8_t retry_response[10];
    return pn532_exchange(dev, retry_config, sizeof(retry_config),
                          retry_response, sizeof(retry_response));
}

static int pn532_exchange(pn532_hal2_t *dev, const uint8_t *data, uint8_t data_length,
                          uint8_t *response, uint16_t response_length)
{
    if (dev == NULL || dev->i2c == NULL || data == NULL || response == NULL ||
        data_length < 2U || data_length + 7U > 260U ||
        response_length < 10U)
        return PN532_RESULT_INVALID_ARGUMENT;
    hal_i2c_handle_t *i2c = dev->i2c;
    uint8_t ack[7], ready, sum = 0U;
    uint8_t frame_length = data_length + 7U;

    pn532_exchange_frame[0] = 0x00U; pn532_exchange_frame[1] = 0x00U;
    pn532_exchange_frame[2] = 0xFFU;
    pn532_exchange_frame[3] = data_length;
    pn532_exchange_frame[4] = (uint8_t)(0U - data_length);
    for (uint8_t i = 0; i < data_length; i++)
    {
        pn532_exchange_frame[5U + i] = data[i];
        sum += data[i];
    }
    pn532_exchange_frame[5U + data_length] = (uint8_t)(0U - sum);
    pn532_exchange_frame[6U + data_length] = 0x00U;

    hal_status_t hal_result = HAL_I2C_MASTER_Transmit(i2c, (dev->address_7bit << 1),
                                                       pn532_exchange_frame, frame_length,
                                                       dev->timeout_ms);
    if (hal_result != HAL_OK)
        return pn532_hal_result(hal_result);

    ready = 0U;
    for (uint32_t n = 0; n < 100U; n++) {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1), ack, sizeof(ack), 20U) == HAL_OK &&
            (ack[0] & 1U) != 0U) { ready = 1U; break; }
        HAL_Delay(10);
    }
    if (!ready)
        return PN532_RESULT_TIMEOUT;
    if (memcmp(&ack[1], (uint8_t[]){0,0,0xFF,0,0xFF,0}, 6U) != 0)
        return PN532_RESULT_PROTOCOL;

    ready = 0U;
    for (uint32_t n = 0; n < 300U; n++) {
        if (HAL_I2C_MASTER_Receive(i2c, (dev->address_7bit << 1), response, response_length, 20U) == HAL_OK &&
            (response[0] & 1U) != 0U) { ready = 1U; break; }
        HAL_Delay(10);
    }
    if (!ready)
        return PN532_RESULT_TIMEOUT;
    if (response[1] != 0U ||
        response[2] != 0U || response[3] != 0xFFU ||
        (uint8_t)(response[4] + response[5]) != 0U ||
        response[4] < 2U || response[4] + 8U > response_length)
        return PN532_RESULT_PROTOCOL;

    sum = 0U;
    for (uint8_t i = 0U; i <= response[4]; i++)
        sum += response[6U + i];
    if (sum != 0U || response[7U + response[4]] != 0U ||
        response[6] != 0xD5U || response[7] != (uint8_t)(data[1] + 1U))
        return PN532_RESULT_PROTOCOL;
    return PN532_RESULT_OK;
}

int pn532_mifare_authenticate(pn532_hal2_t *dev, const uint8_t *uid, uint8_t uid_length,
                                    uint8_t block, uint8_t key_command)
{
    if (dev == NULL || uid == NULL || uid_length != 4U || block >= 64U ||
        (key_command != 0x60U && key_command != 0x61U))
        return PN532_RESULT_INVALID_ARGUMENT;
    uint8_t command[20], response[32];
    uint8_t n = 0U;
    command[n++] = 0xD4; command[n++] = 0x40; command[n++] = 0x01;
    command[n++] = key_command; command[n++] = block;
    memcpy(&command[n], dev->mifare_key, 6U); n += 6U;
    memcpy(&command[n], uid, uid_length); n += uid_length;
    char diagnostic[96];
    memset(response, 0, sizeof(response));
    int exchange_result = pn532_exchange(dev, command, n, response, 11U);
    if (exchange_result != PN532_RESULT_OK)
    {
        pn532_log(dev, "AUTH: kommunikationsfel eller ogiltig PN532-ram\r\n");
        return exchange_result;
    }
    if (response[8] != 0U)
    {
        snprintf(diagnostic, sizeof(diagnostic), "AUTH block %u Key %c: PN532 status 0x%02X\r\n", block,
                 key_command == 0x60U ? 'A' : 'B', response[8]);
        pn532_log(dev, diagnostic);
        return response[8] == 0x14U ? PN532_RESULT_AUTHENTICATION : PN532_RESULT_PROTOCOL;
    }

    return PN532_RESULT_OK;
}

int pn532_mifare_read_block(pn532_hal2_t *dev, uint8_t block, uint8_t data_out[16])
{
    if (dev == NULL || data_out == NULL || block >= 64U)
        return PN532_RESULT_INVALID_ARGUMENT;
    uint8_t command[5], response[27];
    char diagnostic[96];
    command[0] = 0xD4; command[1] = 0x40; command[2] = 0x01;
    command[3] = 0x30; command[4] = block;
    int exchange_result = pn532_exchange(dev, command, 5U, response, 27U);
    if (exchange_result != PN532_RESULT_OK)
    {
        pn532_log(dev, "READ: kommunikationsfel eller ogiltig PN532-ram\r\n");
        return exchange_result;
    }
    if (response[8] != 0U)
    {
        snprintf(diagnostic, sizeof(diagnostic), "READ block %u: PN532 status 0x%02X\r\n", block, response[8]);
        pn532_log(dev, diagnostic);
        return PN532_RESULT_PROTOCOL;
    }
    if (response[4] != 19U)
        return PN532_RESULT_PROTOCOL;
    memcpy(data_out, &response[9], 16U);
    return PN532_RESULT_OK;
}

int pn532_mifare_write_block(pn532_hal2_t *dev, uint8_t block, const uint8_t data[16])
{
    if (dev == NULL || data == NULL || block >= 64U)
        return PN532_RESULT_INVALID_ARGUMENT;
    if (block == 0U || (block % 4U) == 3U)
        return PN532_RESULT_PROTECTED_BLOCK;

    uint8_t command[21], response[12];
    command[0] = 0xD4U;
    command[1] = 0x40U;
    command[2] = 0x01U;
    command[3] = 0xA0U;
    command[4] = block;
    memcpy(&command[5], data, 16U);
    int result = pn532_exchange(dev, command, sizeof(command), response, sizeof(response));
    if (result != PN532_RESULT_OK)
        return result;
    if (response[4] != 3U || response[8] != 0U)
        return response[8] == 0x14U ? PN532_RESULT_AUTHENTICATION : PN532_RESULT_PROTOCOL;
    return PN532_RESULT_OK;
}

int pn532_mifare_replace_ndef_text(pn532_hal2_t *dev, const uint8_t expected_uid[4],
                                   const char *old_text, const char *new_text,
                                   uint8_t key_command)
{
    static const char expected_old[] = "Red Tag";
    static const char expected_new[] = "PR TechTalk";
    static const uint8_t uid_target[4] = {0x02U, 0x34U, 0x60U, 0x93U};

    if (dev == NULL || expected_uid == NULL || old_text == NULL || new_text == NULL ||
        key_command != 0x61U || memcmp(expected_uid, uid_target, sizeof(uid_target)) != 0 ||
        strcmp(old_text, expected_old) != 0 || strcmp(new_text, expected_new) != 0)
        return PN532_RESULT_INVALID_ARGUMENT;

    uint8_t uid[10], uid_length = 0U, sak = 0U;
    uint16_t atqa = 0U;
    int result = pn532_read_uid(dev, uid, &uid_length, &atqa, &sak);
    if (result != PN532_RESULT_OK)
        return result;
    if (uid_length != 4U || memcmp(uid, uid_target, sizeof(uid_target)) != 0)
        return PN532_RESULT_TAG_MISMATCH;
    if (atqa != 0x0004U || sak != 0x08U)
        return PN532_RESULT_INVALID_ARGUMENT;

    uint8_t block4[16], block5[16];
    result = pn532_mifare_authenticate(dev, uid, uid_length, 4U, key_command);
    if (result != PN532_RESULT_OK)
        return result;
    result = pn532_mifare_read_block(dev, 4U, block4);
    if (result != PN532_RESULT_OK)
        return result;
    result = pn532_mifare_read_block(dev, 5U, block5);
    if (result != PN532_RESULT_OK)
        return result;

    if (block4[2] != 0x03U || block4[4] != 0xD1U || block4[5] != 0x01U ||
        block4[7] != 0x54U || block4[8] != 0x02U ||
        block4[9] != 0x65U || block4[10] != 0x6EU)
        return PN532_RESULT_NDEF_MISMATCH;

    uint8_t old_header = (block4[3] == 0x0EU && block4[6] == 0x0AU);
    uint8_t new_header = (block4[3] == 0x12U && block4[6] == 0x0EU);
    uint8_t old_prefix = memcmp(&block4[11], "Red T", 5U) == 0;
    uint8_t new_prefix = memcmp(&block4[11], "PR Te", 5U) == 0;
    uint8_t old_suffix = memcmp(block5, "ag", 2U) == 0 && block5[2] == 0xFEU;
    uint8_t new_suffix = memcmp(block5, "chTalk", 6U) == 0 && block5[6] == 0xFEU;
    for (uint8_t i = (old_suffix ? 3U : 7U); i < 16U; i++)
    {
        if (block5[i] != 0U)
            return PN532_RESULT_NDEF_MISMATCH;
    }
    if ((!old_header && !new_header) || (!old_prefix && !new_prefix) ||
        (!old_suffix && !new_suffix))
        return PN532_RESULT_NDEF_MISMATCH;

    if (new_header && new_prefix && new_suffix)
        return PN532_RESULT_OK;

    block4[3] = 0x12U;
    block4[6] = 0x0EU;
    memcpy(&block4[11], "PR Te", 5U);
    memcpy(block5, "chTalk", 6U);
    block5[6] = 0xFEU;

    if (!new_suffix)
    {
        result = pn532_mifare_authenticate(dev, uid, uid_length, 5U, key_command);
        if (result != PN532_RESULT_OK)
            return result;
        result = pn532_mifare_write_block(dev, 5U, block5);
        if (result != PN532_RESULT_OK)
            return result;
    }

    if (!new_header || !new_prefix)
    {
        result = pn532_mifare_authenticate(dev, uid, uid_length, 4U, key_command);
        if (result != PN532_RESULT_OK)
            return result;
        result = pn532_mifare_write_block(dev, 4U, block4);
        if (result != PN532_RESULT_OK)
            return result;
    }

    result = pn532_mifare_authenticate(dev, uid, uid_length, 4U, key_command);
    if (result != PN532_RESULT_OK)
        return result;
    uint8_t verify_data[16];
    result = pn532_mifare_read_block(dev, 4U, verify_data);
    if (result != PN532_RESULT_OK)
        return result;
    if (memcmp(verify_data, block4, 16U) != 0)
        return PN532_RESULT_WRITE_VERIFY;
    result = pn532_mifare_read_block(dev, 5U, verify_data);
    if (result != PN532_RESULT_OK)
        return result;
    return memcmp(verify_data, block5, 16U) == 0 ? PN532_RESULT_OK : PN532_RESULT_WRITE_VERIFY;
}

static int pn532_collect_classic1k_data(pn532_hal2_t *dev,
                                        const pn532_tag_info_t *tag,
                                        uint8_t key_command,
                                        uint8_t data[PN532_CLASSIC1K_NDEF_CAPACITY],
                                        uint8_t block_numbers[45])
{
    if (tag->type != PN532_TAG_MIFARE_CLASSIC_1K || tag->uid_length != 4U)
        return PN532_RESULT_UNSUPPORTED_TAG;
    if (key_command != 0x60U && key_command != 0x61U)
        return PN532_RESULT_INVALID_ARGUMENT;

    uint8_t block_data[16];
    uint8_t block_count = 0U;
    for (uint8_t sector = 1U; sector < 16U; sector++)
    {
        uint8_t first_block = sector * 4U;
        uint8_t uid[PN532_UID_MAX_LENGTH], uid_length = 0U, sak = 0U;
        uint16_t atqa = 0U;
        int result = pn532_read_uid(dev, uid, &uid_length, &atqa, &sak);
        if (result != PN532_RESULT_OK)
        {
            char diagnostic[96];
            snprintf(diagnostic, sizeof(diagnostic),
                     "NDEF scan: tag selection failed before sector %u (%d)\r\n",
                     sector, result);
            pn532_log(dev, diagnostic);
            return result;
        }
        if (uid_length != tag->uid_length || memcmp(uid, tag->uid, tag->uid_length) != 0)
        {
            pn532_log(dev, "NDEF scan: tag UID changed during sector scan\r\n");
            return PN532_RESULT_TAG_MISMATCH;
        }
        result = pn532_mifare_authenticate(dev, uid, uid_length, first_block, key_command);
        if (result != PN532_RESULT_OK)
        {
            char diagnostic[96];
            snprintf(diagnostic, sizeof(diagnostic),
                     "NDEF scan: authentication failed for sector %u (%d)\r\n",
                     sector, result);
            pn532_log(dev, diagnostic);
            return result;
        }

        for (uint8_t offset = 0U; offset < 3U; offset++)
        {
            uint8_t block = first_block + offset;
            result = pn532_mifare_read_block(dev, block, block_data);
            if (result != PN532_RESULT_OK)
            {
                char diagnostic[96];
                snprintf(diagnostic, sizeof(diagnostic),
                         "NDEF scan: read failed at block %u (%d)\r\n",
                         block, result);
                pn532_log(dev, diagnostic);
                return result;
            }
            memcpy(&data[(uint16_t)block_count * 16U], block_data, 16U);
            block_numbers[block_count++] = block;
        }
    }
    return block_count == 45U ? PN532_RESULT_OK : PN532_RESULT_PROTOCOL;
}

static int pn532_find_ndef_tlv(const uint8_t *data, uint16_t capacity,
                               uint16_t *tlv_offset, uint16_t *header_length,
                               uint16_t *message_length)
{
    uint16_t offset = 0U;
    while (offset < capacity)
    {
        uint8_t type = data[offset];
        if (type == 0x00U)
        {
            offset++;
            continue;
        }
        if (type == 0xFEU)
            break;
        if ((uint16_t)(offset + 2U) > capacity)
            return PN532_RESULT_PROTOCOL;

        uint16_t value_length;
        uint16_t tlv_header_length;
        if (data[offset + 1U] == 0xFFU)
        {
            if ((uint16_t)(offset + 4U) > capacity)
                return PN532_RESULT_PROTOCOL;
            tlv_header_length = 4U;
            value_length = ((uint16_t)data[offset + 2U] << 8) | data[offset + 3U];
        }
        else
        {
            tlv_header_length = 2U;
            value_length = data[offset + 1U];
        }
        if ((uint32_t)offset + tlv_header_length + value_length > capacity)
            return PN532_RESULT_PROTOCOL;
        if (type == 0x03U)
        {
            *tlv_offset = offset;
            *header_length = tlv_header_length;
            *message_length = value_length;
            return PN532_RESULT_OK;
        }
        offset += tlv_header_length + value_length;
    }
    return PN532_RESULT_NDEF_NOT_FOUND;
}

/* Send one ISO-DEP APDU through the PN532 and validate the APDU status word. */
static int pn532_type4_apdu(pn532_hal2_t *dev, const uint8_t *apdu,
                            uint8_t apdu_length, uint8_t expected_data_length,
                            uint8_t *data_out)
{
    uint8_t *command = pn532_type4_command;
    uint8_t *response = pn532_type4_response;
    if (apdu == NULL || apdu_length == 0U || expected_data_length < 2U ||
        (expected_data_length > 2U && data_out == NULL) ||
        (uint16_t)apdu_length + 3U > sizeof(pn532_type4_command) ||
        (uint16_t)expected_data_length + 11U > sizeof(pn532_type4_response))
        return PN532_RESULT_INVALID_ARGUMENT;

    command[0] = 0xD4U;
    command[1] = 0x40U;
    command[2] = 0x01U;
    memcpy(&command[3], apdu, apdu_length);
    uint16_t response_length = (uint16_t)expected_data_length + 11U;
    int result = pn532_exchange(dev, command, (uint8_t)(apdu_length + 3U),
                                response, response_length);
    if (result != PN532_RESULT_OK)
        return result;
    if (response[8] != 0U || response[4] != (uint8_t)(expected_data_length + 3U))
        return PN532_RESULT_PROTOCOL;

    const uint8_t *apdu_response = &response[9];
    uint8_t sw1 = apdu_response[expected_data_length - 2U];
    uint8_t sw2 = apdu_response[expected_data_length - 1U];
    if (sw1 != 0x90U || sw2 != 0x00U)
    {
        if (sw1 == 0x69U && (sw2 == 0x82U || sw2 == 0x85U))
            return PN532_RESULT_AUTHENTICATION;
        if (sw1 == 0x6AU && sw2 == 0x82U)
            return PN532_RESULT_NDEF_NOT_FOUND;
        return PN532_RESULT_PROTOCOL;
    }
    if (data_out != NULL && expected_data_length > 2U)
        memcpy(data_out, apdu_response, expected_data_length - 2U);
    return PN532_RESULT_OK;
}

static int pn532_type4_select_application(pn532_hal2_t *dev)
{
    static const uint8_t apdu[] = {
        0x00U, 0xA4U, 0x04U, 0x00U, 0x07U,
        0xD2U, 0x76U, 0x00U, 0x00U, 0x85U, 0x01U, 0x01U, 0x00U
    };
    return pn532_type4_apdu(dev, apdu, sizeof(apdu), 2U, NULL);
}

/* Read the Capability Container and locate the NDEF file and access rights. */
static int pn532_type4_select_ndef_file(pn532_hal2_t *dev, uint16_t *file_id,
                                        uint16_t *file_size, uint16_t *max_read,
                                        uint16_t *max_write, uint8_t *read_access,
                                        uint8_t *write_access)
{
    static const uint8_t select_cc[] = {0x00U, 0xA4U, 0x00U, 0x0CU, 0x02U, 0xE1U, 0x03U};
    uint8_t apdu[5] = {0x00U, 0xB0U, 0x00U, 0x00U, 0x02U};
    uint8_t cc_length_bytes[2];
    int result = pn532_type4_select_application(dev);
    if (result != PN532_RESULT_OK)
        return result;
    result = pn532_type4_apdu(dev, select_cc, sizeof(select_cc), 2U, NULL);
    if (result != PN532_RESULT_OK)
        return result;
    result = pn532_type4_apdu(dev, apdu, sizeof(apdu), 4U, cc_length_bytes);
    if (result != PN532_RESULT_OK)
        return result;

    uint16_t cc_length = ((uint16_t)cc_length_bytes[0] << 8) | cc_length_bytes[1];
    if (cc_length < 15U || cc_length > 128U)
        return PN532_RESULT_PROTOCOL;
    uint8_t *cc = pn532_type4_cc;
    apdu[2] = 0x00U;
    apdu[3] = 0x00U;
    apdu[4] = (uint8_t)cc_length;
    result = pn532_type4_apdu(dev, apdu, sizeof(apdu), (uint8_t)(cc_length + 2U), cc);
    if (result != PN532_RESULT_OK)
        return result;
    if ((((uint16_t)cc[0] << 8) | cc[1]) != cc_length)
        return PN532_RESULT_PROTOCOL;

    *max_read = ((uint16_t)cc[3] << 8) | cc[4];
    *max_write = ((uint16_t)cc[5] << 8) | cc[6];
    for (uint16_t offset = 7U; offset + 2U <= cc_length; )
    {
        uint8_t type = cc[offset++];
        if (type == 0x00U)
            continue;
        if (type == 0xFEU)
            break;
        uint8_t length = cc[offset++];
        if ((uint16_t)(offset + length) > cc_length)
            return PN532_RESULT_PROTOCOL;
        if (type == 0x04U && length == 6U)
        {
            *file_id = ((uint16_t)cc[offset] << 8) | cc[offset + 1U];
            *file_size = ((uint16_t)cc[offset + 2U] << 8) | cc[offset + 3U];
            *read_access = cc[offset + 4U];
            *write_access = cc[offset + 5U];
            uint8_t select_file[7];
            select_file[0] = 0x00U;
            select_file[1] = 0xA4U;
            select_file[2] = 0x00U;
            select_file[3] = 0x0CU;
            select_file[4] = 0x02U;
            select_file[5] = (uint8_t)(*file_id >> 8);
            select_file[6] = (uint8_t)*file_id;
            return pn532_type4_apdu(dev, select_file, sizeof(select_file), 2U, NULL);
        }
        offset = (uint16_t)(offset + length);
    }
    return PN532_RESULT_NDEF_NOT_FOUND;
}

static int pn532_type4_read_binary(pn532_hal2_t *dev, uint16_t offset,
                                   uint8_t length, uint8_t *data_out)
{
    uint8_t apdu[5] = {0x00U, 0xB0U, (uint8_t)(offset >> 8), (uint8_t)offset, length};
    return pn532_type4_apdu(dev, apdu, sizeof(apdu), (uint8_t)(length + 2U), data_out);
}

static int pn532_type4_read_ndef(pn532_hal2_t *dev, uint8_t *message,
                                 uint16_t capacity, uint16_t *message_length)
{
    uint16_t file_id, file_size, max_read, max_write;
    uint8_t read_access, write_access, nlen_bytes[2];
    int result = pn532_type4_select_ndef_file(dev, &file_id, &file_size,
                                              &max_read, &max_write,
                                              &read_access, &write_access);
    (void)file_id;
    (void)max_write;
    (void)write_access;
    if (result != PN532_RESULT_OK)
        return result;
    if (read_access != 0U)
        return PN532_RESULT_AUTHENTICATION;
    if (file_size < 2U)
        return PN532_RESULT_PROTOCOL;
    result = pn532_type4_read_binary(dev, 0U, 2U, nlen_bytes);
    if (result != PN532_RESULT_OK)
        return result;
    uint16_t ndef_length = ((uint16_t)nlen_bytes[0] << 8) | nlen_bytes[1];
    if (ndef_length > file_size - 2U)
        return PN532_RESULT_PROTOCOL;
    if (capacity < ndef_length)
        return PN532_RESULT_BUFFER_TOO_SMALL;

    uint16_t offset = 0U;
    while (offset < ndef_length)
    {
        uint16_t chunk = (uint16_t)(ndef_length - offset);
        if (chunk > max_read)
            chunk = max_read;
        if (chunk > 240U)
            chunk = 240U;
        if (chunk == 0U)
            return PN532_RESULT_PROTOCOL;
        result = pn532_type4_read_binary(dev, (uint16_t)(offset + 2U),
                                         (uint8_t)chunk, &message[offset]);
        if (result != PN532_RESULT_OK)
            return result;
        offset = (uint16_t)(offset + chunk);
    }
    *message_length = ndef_length;
    return PN532_RESULT_OK;
}

int pn532_read_ndef_message(pn532_hal2_t *dev, const pn532_tag_info_t *tag,
                            uint8_t key_command, uint8_t *message,
                            uint16_t capacity, uint16_t *message_length)
{
    if (dev == NULL || tag == NULL || message == NULL || message_length == NULL)
        return PN532_RESULT_INVALID_ARGUMENT;
    *message_length = 0U;
    if (tag->type == PN532_TAG_ISO14443_4)
        return pn532_type4_read_ndef(dev, message, capacity, message_length);
    if (tag->type != PN532_TAG_MIFARE_CLASSIC_1K)
        return PN532_RESULT_UNSUPPORTED_TAG;
    int result = pn532_collect_classic1k_data(dev, tag, key_command,
                                              pn532_ndef_read_workspace,
                                              pn532_ndef_block_map);
    if (result != PN532_RESULT_OK)
        return result;

    uint16_t tlv_offset, tlv_header_length, ndef_length;
    result = pn532_find_ndef_tlv(pn532_ndef_read_workspace,
                                sizeof(pn532_ndef_read_workspace), &tlv_offset,
                                &tlv_header_length, &ndef_length);
    if (result != PN532_RESULT_OK)
    {
        if (result == PN532_RESULT_PROTOCOL)
            pn532_log(dev, "NDEF parser: malformed TLV length or bounds\r\n");
        else if (result == PN532_RESULT_NDEF_NOT_FOUND)
            pn532_log(dev, "NDEF parser: no NDEF TLV found in Classic 1K data sectors\r\n");
        return result;
    }
    if (capacity < ndef_length)
        return PN532_RESULT_BUFFER_TOO_SMALL;
    memcpy(message, &pn532_ndef_read_workspace[tlv_offset + tlv_header_length], ndef_length);
    *message_length = ndef_length;
    return PN532_RESULT_OK;
}

int pn532_ndef_message_to_text(const uint8_t *message, uint16_t message_length,
                               char *text, uint16_t capacity,
                               uint16_t *text_length)
{
    if (message == NULL || text == NULL || text_length == NULL || capacity == 0U)
        return PN532_RESULT_INVALID_ARGUMENT;
    *text_length = 0U;
    text[0] = '\0';
    uint16_t offset = 0U;
    uint8_t found_text = 0U;
    while (offset < message_length)
    {
        if ((uint16_t)(message_length - offset) < 2U)
            return PN532_RESULT_PROTOCOL;
        uint8_t header = message[offset++];
        uint8_t type_length = message[offset++];
        uint32_t payload_length;
        if ((header & 0x10U) != 0U)
        {
            if (offset >= message_length)
                return PN532_RESULT_PROTOCOL;
            payload_length = message[offset++];
        }
        else
        {
            if ((uint16_t)(message_length - offset) < 4U)
                return PN532_RESULT_PROTOCOL;
            payload_length = ((uint32_t)message[offset] << 24) |
                             ((uint32_t)message[offset + 1U] << 16) |
                             ((uint32_t)message[offset + 2U] << 8) |
                             message[offset + 3U];
            offset += 4U;
        }
        uint8_t id_length = 0U;
        if ((header & 0x08U) != 0U)
        {
            if (offset >= message_length)
                return PN532_RESULT_PROTOCOL;
            id_length = message[offset++];
        }
        if ((uint32_t)offset + type_length + id_length + payload_length > message_length)
            return PN532_RESULT_PROTOCOL;

        const uint8_t *type = &message[offset];
        offset = (uint16_t)(offset + type_length + id_length);
        const uint8_t *payload = &message[offset];
        if ((header & 0x20U) != 0U)
            return PN532_RESULT_PROTOCOL;

        if ((header & 0x07U) == 0x01U && type_length == 1U && type[0] == (uint8_t)'T')
        {
            if (payload_length == 0U)
                return PN532_RESULT_PROTOCOL;
            uint8_t status = payload[0];
            if ((status & 0x80U) != 0U)
                return PN532_RESULT_UNSUPPORTED_ENCODING;
            uint8_t language_length = status & 0x3FU;
            if ((uint32_t)language_length + 1U > payload_length)
                return PN532_RESULT_PROTOCOL;
            uint32_t text_bytes = payload_length - language_length - 1U;
            uint32_t needed = text_bytes + (found_text != 0U ? 1U : 0U);
            if (needed > (uint32_t)(capacity - 1U - *text_length))
                return PN532_RESULT_BUFFER_TOO_SMALL;
            if (found_text != 0U)
                text[(*text_length)++] = '\n';
            memcpy(&text[*text_length], &payload[1U + language_length], text_bytes);
            *text_length = (uint16_t)(*text_length + text_bytes);
            found_text = 1U;
        }
        offset = (uint16_t)(offset + payload_length);
        if ((header & 0x40U) != 0U)
            break;
    }

    if (found_text == 0U)
        return PN532_RESULT_NDEF_TEXT_NOT_FOUND;
    text[*text_length] = '\0';
    return PN532_RESULT_OK;
}

int pn532_ndef_message_to_uri(const uint8_t *message, uint16_t message_length,
                              char *uri, uint16_t capacity,
                              uint16_t *uri_length)
{
    static const char *const uri_prefixes[] = {
        "", "http://www.", "https://www.", "http://", "https://", "tel:",
        "mailto:", "ftp://anonymous:anonymous@", "ftp://ftp.", "ftps://",
        "sftp://", "smb://", "nfs://", "ftp://", "dav://", "news:",
        "telnet://", "imap:", "rtsp://", "urn:", "pop:", "sip:",
        "sips:", "tftp:", "btspp://", "btl2cap://", "btgoep://",
        "tcpobex://", "irdaobex://", "file://", "urn:epc:id:",
        "urn:epc:tag:", "urn:epc:pat:", "urn:epc:raw:", "urn:epc:", "urn:nfc:"
    };
    if (message == NULL || uri == NULL || uri_length == NULL || capacity == 0U)
        return PN532_RESULT_INVALID_ARGUMENT;
    *uri_length = 0U;
    uri[0] = '\0';

    uint16_t offset = 0U;
    uint8_t found_uri = 0U;
    while (offset < message_length)
    {
        if ((uint16_t)(message_length - offset) < 2U)
            return PN532_RESULT_PROTOCOL;
        uint8_t header = message[offset++];
        uint8_t type_length = message[offset++];
        if ((header & 0x20U) != 0U)
            return PN532_RESULT_PROTOCOL;

        uint32_t payload_length;
        if ((header & 0x10U) != 0U)
        {
            if (offset >= message_length)
                return PN532_RESULT_PROTOCOL;
            payload_length = message[offset++];
        }
        else
        {
            if ((uint16_t)(message_length - offset) < 4U)
                return PN532_RESULT_PROTOCOL;
            payload_length = ((uint32_t)message[offset] << 24) |
                             ((uint32_t)message[offset + 1U] << 16) |
                             ((uint32_t)message[offset + 2U] << 8) |
                             message[offset + 3U];
            offset += 4U;
        }

        uint8_t id_length = 0U;
        if ((header & 0x08U) != 0U)
        {
            if (offset >= message_length)
                return PN532_RESULT_PROTOCOL;
            id_length = message[offset++];
        }
        if ((uint32_t)offset + type_length + id_length + payload_length > message_length)
            return PN532_RESULT_PROTOCOL;

        const uint8_t *type = &message[offset];
        const uint8_t *payload = &message[offset + type_length + id_length];
        if ((header & 0x07U) == 0x01U && type_length == 1U && type[0] == (uint8_t)'U')
        {
            if (payload_length == 0U)
                return PN532_RESULT_PROTOCOL;
            uint8_t prefix_code = payload[0];
            if (prefix_code >= (sizeof(uri_prefixes) / sizeof(uri_prefixes[0])))
                return PN532_RESULT_UNSUPPORTED_ENCODING;
            const char *prefix = uri_prefixes[prefix_code];
            uint32_t prefix_length = strlen(prefix);
            uint32_t suffix_length = payload_length - 1U;
            uint32_t separator_length = found_uri != 0U ? 1U : 0U;
            uint32_t required = separator_length + prefix_length + suffix_length;
            if (required > (uint32_t)(capacity - 1U - *uri_length))
                return PN532_RESULT_BUFFER_TOO_SMALL;
            if (found_uri != 0U)
                uri[(*uri_length)++] = '\n';
            memcpy(&uri[*uri_length], prefix, prefix_length);
            *uri_length = (uint16_t)(*uri_length + prefix_length);
            memcpy(&uri[*uri_length], &payload[1U], suffix_length);
            *uri_length = (uint16_t)(*uri_length + suffix_length);
            uri[*uri_length] = '\0';
            found_uri = 1U;
        }

        offset = (uint16_t)(offset + type_length + id_length + payload_length);
        if ((header & 0x40U) != 0U)
            break;
    }
    return found_uri != 0U ? PN532_RESULT_OK : PN532_RESULT_NDEF_URI_NOT_FOUND;
}

int pn532_write_ndef_message(pn532_hal2_t *dev, const pn532_tag_info_t *tag,
                             uint8_t key_command, const uint8_t *message,
                             uint16_t message_length)
{
    if (dev == NULL || tag == NULL || message == NULL || message_length == 0U)
        return PN532_RESULT_INVALID_ARGUMENT;
    if (tag->type == PN532_TAG_ISO14443_4)
    {
        uint16_t file_id, file_size, max_read, max_write;
        uint8_t read_access, write_access;
        int type4_result = pn532_type4_select_ndef_file(dev, &file_id, &file_size,
                                                        &max_read, &max_write,
                                                        &read_access, &write_access);
        (void)file_id;
        (void)max_read;
        (void)read_access;
        if (type4_result != PN532_RESULT_OK)
            return type4_result;
        if (write_access != 0U)
            return PN532_RESULT_AUTHENTICATION;
        if (file_size < 2U || message_length > file_size - 2U)
            return PN532_RESULT_BUFFER_TOO_SMALL;

        uint16_t chunk_limit = max_write;
        if (chunk_limit > 240U)
            chunk_limit = 240U;
        if (chunk_limit == 0U)
            return PN532_RESULT_PROTOCOL;

        uint8_t *apdu = pn532_type4_write_apdu;
        apdu[0] = 0x00U;
        apdu[1] = 0xD6U;
        apdu[2] = 0x00U;
        apdu[3] = 0x00U;
        apdu[4] = 0x02U;
        apdu[5] = 0U;
        apdu[6] = 0U;
        type4_result = pn532_type4_apdu(dev, apdu, 7U, 2U, NULL);
        if (type4_result != PN532_RESULT_OK)
            return type4_result;

        uint16_t offset = 0U;
        while (offset < message_length)
        {
            uint16_t chunk = (uint16_t)(message_length - offset);
            if (chunk > chunk_limit)
                chunk = chunk_limit;
            apdu[0] = 0x00U;
            apdu[1] = 0xD6U;
            apdu[2] = (uint8_t)((offset + 2U) >> 8);
            apdu[3] = (uint8_t)(offset + 2U);
            apdu[4] = (uint8_t)chunk;
            memcpy(&apdu[5], &message[offset], chunk);
            type4_result = pn532_type4_apdu(dev, apdu, (uint8_t)(chunk + 5U), 2U, NULL);
            if (type4_result != PN532_RESULT_OK)
                return type4_result;
            offset = (uint16_t)(offset + chunk);
        }

        apdu[0] = 0x00U;
        apdu[1] = 0xD6U;
        apdu[2] = 0x00U;
        apdu[3] = 0x00U;
        apdu[4] = 0x02U;
        apdu[5] = (uint8_t)(message_length >> 8);
        apdu[6] = (uint8_t)message_length;
        type4_result = pn532_type4_apdu(dev, apdu, 7U, 2U, NULL);
        if (type4_result != PN532_RESULT_OK)
            return type4_result;

        uint8_t verify_length_bytes[2];
        type4_result = pn532_type4_read_binary(dev, 0U, 2U, verify_length_bytes);
        if (type4_result != PN532_RESULT_OK)
            return type4_result;
        if ((((uint16_t)verify_length_bytes[0] << 8) | verify_length_bytes[1]) != message_length)
            return PN532_RESULT_WRITE_VERIFY;

        uint16_t verify_offset = 0U;
        while (verify_offset < message_length)
        {
            uint16_t chunk = (uint16_t)(message_length - verify_offset);
            if (chunk > max_read)
                chunk = max_read;
            if (chunk > sizeof(pn532_type4_verify_buffer))
                chunk = sizeof(pn532_type4_verify_buffer);
            if (chunk == 0U)
                return PN532_RESULT_PROTOCOL;
            type4_result = pn532_type4_read_binary(dev, (uint16_t)(verify_offset + 2U),
                                                   (uint8_t)chunk, pn532_type4_verify_buffer);
            if (type4_result != PN532_RESULT_OK)
                return type4_result;
            if (memcmp(pn532_type4_verify_buffer, &message[verify_offset], chunk) != 0)
                return PN532_RESULT_WRITE_VERIFY;
            verify_offset = (uint16_t)(verify_offset + chunk);
        }
        return PN532_RESULT_OK;
    }
    if (tag->type != PN532_TAG_MIFARE_CLASSIC_1K || tag->uid_length != 4U)
        return PN532_RESULT_UNSUPPORTED_TAG;
    if (message_length > PN532_CLASSIC1K_NDEF_CAPACITY)
        return PN532_RESULT_INVALID_ARGUMENT;

    uint8_t *original = pn532_ndef_original_workspace;
    uint8_t *updated = pn532_ndef_updated_workspace;
    uint8_t *block_numbers = pn532_ndef_block_map;
    int result = pn532_collect_classic1k_data(dev, tag, key_command, original, block_numbers);
    if (result != PN532_RESULT_OK)
        return result;
    memcpy(updated, original, PN532_CLASSIC1K_NDEF_CAPACITY);

    uint16_t tlv_offset, old_header_length, old_message_length;
    result = pn532_find_ndef_tlv(original, PN532_CLASSIC1K_NDEF_CAPACITY, &tlv_offset,
                                 &old_header_length, &old_message_length);
    if (result == PN532_RESULT_NDEF_NOT_FOUND)
    {
        for (uint16_t i = 0U; i < PN532_CLASSIC1K_NDEF_CAPACITY; i++)
        {
            if (original[i] != 0U && original[i] != 0xFEU)
                return PN532_RESULT_NDEF_MISMATCH;
        }
        tlv_offset = 0U;
        old_header_length = 0U;
        old_message_length = 0U;
    }
    else if (result != PN532_RESULT_OK)
    {
        return result;
    }

    uint16_t new_header_length = message_length <= 254U ? 2U : 4U;
    uint16_t old_tlv_end = tlv_offset + old_header_length + old_message_length;
    uint16_t used_end = PN532_CLASSIC1K_NDEF_CAPACITY;
    while (used_end > old_tlv_end && original[used_end - 1U] == 0U)
        used_end--;
    uint16_t tail_length = (old_header_length == 0U) ? 0U : used_end - old_tlv_end;
    uint32_t new_tlv_end = (uint32_t)tlv_offset + new_header_length + message_length;
    if (new_tlv_end + tail_length > PN532_CLASSIC1K_NDEF_CAPACITY)
        return PN532_RESULT_BUFFER_TOO_SMALL;

    memmove(&updated[new_tlv_end], &updated[old_tlv_end], tail_length);
    updated[tlv_offset] = 0x03U;
    if (new_header_length == 2U)
    {
        updated[tlv_offset + 1U] = (uint8_t)message_length;
    }
    else
    {
        updated[tlv_offset + 1U] = 0xFFU;
        updated[tlv_offset + 2U] = (uint8_t)(message_length >> 8);
        updated[tlv_offset + 3U] = (uint8_t)message_length;
    }
    memcpy(&updated[tlv_offset + new_header_length], message, message_length);
    uint16_t new_used_end = (uint16_t)(new_tlv_end + tail_length);
    if (tail_length == 0U || updated[new_used_end - 1U] != 0xFEU)
    {
        if (new_used_end >= PN532_CLASSIC1K_NDEF_CAPACITY)
            return PN532_RESULT_BUFFER_TOO_SMALL;
        updated[new_used_end++] = 0xFEU;
    }
    if (new_used_end < PN532_CLASSIC1K_NDEF_CAPACITY)
        memset(&updated[new_used_end], 0, PN532_CLASSIC1K_NDEF_CAPACITY - new_used_end);

    uint8_t header_block_index = (uint8_t)(tlv_offset / 16U);
    for (uint8_t pass = 0U; pass < 2U; pass++)
    {
        for (uint8_t i = 0U; i < 45U; i++)
        {
            uint8_t block = block_numbers[i];
            uint8_t block_index = i;
            uint8_t is_header_block = block_index == header_block_index;
            if ((pass == 0U && is_header_block) || (pass == 1U && !is_header_block))
                continue;
            if (memcmp(&original[block_index * 16U], &updated[block_index * 16U], 16U) == 0)
                continue;

            uint8_t selected_uid[PN532_UID_MAX_LENGTH], selected_length = 0U, selected_sak = 0U;
            uint16_t selected_atqa = 0U;
            result = pn532_read_uid(dev, selected_uid, &selected_length,
                                    &selected_atqa, &selected_sak);
            if (result != PN532_RESULT_OK)
                return result;
            if (selected_length != tag->uid_length ||
                memcmp(selected_uid, tag->uid, tag->uid_length) != 0)
                return PN532_RESULT_TAG_MISMATCH;
            result = pn532_mifare_authenticate(dev, selected_uid, selected_length, block, key_command);
            if (result != PN532_RESULT_OK)
                return result;
            result = pn532_mifare_write_block(dev, block, &updated[block_index * 16U]);
            if (result != PN532_RESULT_OK)
                return result;

            uint8_t verify[16];
            result = pn532_mifare_read_block(dev, block, verify);
            if (result != PN532_RESULT_OK)
                return result;
            if (memcmp(verify, &updated[block_index * 16U], 16U) != 0)
                return PN532_RESULT_WRITE_VERIFY;
        }
    }
    return PN532_RESULT_OK;
}


#if PN532_HAL2_ENABLE_DEMO
/* UART output belongs to the optional demo; the driver uses its log callback. */
static void uart_print(hal_uart_handle_t *uart, const char *text)
{
    (void)HAL_UART_Transmit(uart, text, strlen(text), 1000U);
}

/* Blocking demonstration: initialize the reader and dump detected Classic 1K tags.
 * Keep the tag on the antenna until the dump completes.
 */
void pn532_demo_run(pn532_hal2_t *dev, hal_uart_handle_t *uart)
{
    /* Allow the PN532 to complete power-up. */
    HAL_Delay(500);

    uint8_t version[4];
    char message[96];

    /* Clear the terminal and move the cursor home. */
    uart_print(uart, "\033[2J\033[H");
    uart_print(uart, "Startar PN532 I2C-test...\r\n\r\n");

    hal_status_t probe_status = HAL_I2C_MASTER_PollForSlaveReady(
            dev->i2c, (dev->address_7bit << 1), dev->timeout_ms);
    snprintf(message, sizeof(message), "I2C probe HAL status: 0x%08lX, address: 0x%02X\r\n",
             (unsigned long)probe_status, (unsigned int)(dev->address_7bit << 1));
    uart_print(uart, message);
    if (probe_status != HAL_OK)
    {
        uart_print(uart, "Adressprov misslyckades. Provar firmwarekommandot...\r\n");
    }
    /* A failed address-only probe must not prevent command-based detection. */
    {

        hal_status_t firmware_status = HAL_ERROR;

        for (uint32_t attempt = 0; attempt < 2U; attempt++)
        {
            firmware_status = pn532_read_firmware(dev, version);

            if (firmware_status == HAL_OK)
            {
                break;
            }

            HAL_Delay(200);
        }

        if (firmware_status == HAL_OK)
        {
            snprintf(message, sizeof(message),
                     "Firmware: %u.%u, IC: 0x%02X, support: 0x%02X\r\n",
                     version[1], version[2], version[0], version[3]);
            uart_print(uart, message);
        }
        else
        {
            uart_print(uart, "Firmwarelasning misslyckades efter tva forsok.\r\n");
            return;
        }

        if (pn532_sam_configuration(dev) != 0)
        {
            uart_print(uart, "SAM-konfiguration misslyckades\r\n");
        }
        else
        {
            uart_print(uart, "SAM-konfiguration klar\r\n");
        }

        uart_print(uart, "Soker efter tag...\r\n");
        uint8_t previous_uid[10];
        uint8_t previous_uid_length = 0U;
        uint8_t missed_detections = 0U;
        while (1)
        {
            uint8_t uid[10];
            uint8_t uid_length = 0U;
            uint16_t atqa = 0U;
            uint8_t sak = 0U;
            int tag_status = pn532_read_uid(dev, uid, &uid_length, &atqa, &sak);

            if (tag_status == PN532_RESULT_OK)
            {
                missed_detections = 0U;
                if (previous_uid_length == uid_length &&
                    memcmp(previous_uid, uid, uid_length) == 0)
                {
                    HAL_Delay(1000);
                    continue;
                }
                memcpy(previous_uid, uid, uid_length);
                previous_uid_length = uid_length;
                uart_print(uart, "Tag hittad, UID: ");
                for (uint8_t i = 0; i < uid_length; i++)
                {
                    snprintf(message, sizeof(message), "%02X ", uid[i]);
                    uart_print(uart, message);
                }
                snprintf(message, sizeof(message),
                         "(ATQA: 0x%04X, SAK: 0x%02X)\r\n", atqa, sak);
                uart_print(uart, message);

                static const uint8_t text_tag_uid[4] = {0x02U, 0x34U, 0x60U, 0x93U};
                if (memcmp(uid, text_tag_uid, sizeof(text_tag_uid)) == 0)
                {
                    uart_print(uart, "Bekraftad malbricka. Byter NDEF-text Red Tag till PR TechTalk...\r\n");
                    int write_status = pn532_mifare_replace_ndef_text(
                        dev, text_tag_uid, "Red Tag", "PR TechTalk", 0x61U);
                    if (write_status == PN532_RESULT_OK)
                        uart_print(uart, "Skrivning verifierad.\r\n");
                    else
                    {
                        snprintf(message, sizeof(message), "NDEF-skrivning avbruten/fel: %d (%s)\r\n", write_status,
                                 write_status == PN532_RESULT_NO_TAG ? "ingen tagg" :
                                 write_status == PN532_RESULT_TAG_MISMATCH ? "UID matchar inte" :
                                 write_status == PN532_RESULT_NDEF_MISMATCH ? "NDEF-text matchar inte" :
                                 write_status == PN532_RESULT_WRITE_VERIFY ? "block kunde inte verifieras efter skrivning" :
                                 write_status == PN532_RESULT_AUTHENTICATION ? "autentisering misslyckades" :
                                 write_status == PN532_RESULT_TIMEOUT ? "timeout" :
                                 write_status == PN532_RESULT_PROTOCOL ? "ogiltig NDEF/protokoll" :
                                 write_status == PN532_RESULT_COMMUNICATION ? "I2C-fel" : "annat fel");
                        uart_print(uart, message);
                    }
                }

                if (atqa == 0x0004U && sak == 0x08U && uid_length == 4U)
                {
                    uint8_t block_data[16];
                    uart_print(uart, "Laser Classic 1K med standardnyckel FF FF FF FF FF FF, Key A/B\r\n");
                    for (uint8_t sector = 0U; sector < 16U; sector++)
                    {
                        uint8_t first_block = sector * 4U;
                        int authenticated = 0;
                        for (uint8_t key_command = 0x60U; key_command <= 0x61U; key_command++)
                        {
                            uint8_t selected_uid[10], selected_length, selected_sak;
                            uint16_t selected_atqa;
                            if (pn532_read_uid(dev, selected_uid, &selected_length, &selected_atqa, &selected_sak) != PN532_RESULT_OK ||
                                selected_length != uid_length || memcmp(selected_uid, uid, uid_length) != 0)
                                break;
                            if (pn532_mifare_authenticate(dev, uid, uid_length, first_block, key_command) == 0)
                            {
                                authenticated = 1;
                                snprintf(message, sizeof(message), "Sektor %u: Key %c godkand\r\n", sector,
                                         key_command == 0x60U ? 'A' : 'B');
                                uart_print(uart, message);
                                break;
                            }
                        }
                        if (!authenticated)
                        {
                            snprintf(message, sizeof(message), "Sektor %u: kunde inte autentiseras/valjas\r\n", sector);
                            uart_print(uart, message);
                            continue;
                        }
                        for (uint8_t block = first_block; block < first_block + 4U; block++)
                        {
                        if (pn532_mifare_read_block(dev, block, block_data) != 0)
                            break;
                        snprintf(message, sizeof(message), "Block %u: ", block);
                        uart_print(uart, message);
                        for (uint8_t i = 0; i < 16U; i++)
                        {
                            snprintf(message, sizeof(message), "%02X ", block_data[i]);
                            uart_print(uart, message);
                        }
                        uart_print(uart, "\r\n");
                        }
                    }
                }
                uart_print(uart, "Lasning avslutad. Ta bort taggen innan den lases igen.\r\n");
            }
            else if (tag_status == PN532_RESULT_NO_TAG)
            {
                /* Require three missed detections before reading the same UID again. */
                if (previous_uid_length != 0U)
                {
                    missed_detections++;
                    if (missed_detections >= 3U)
                    {
                        previous_uid_length = 0U;
                        missed_detections = 0U;
                        uart_print(uart, "Taggen har inte detekterats tre ganger. Redo for ny lasning.\r\n");
                    }
                }
            }
            else
            {
                uart_print(uart, "Taglasning misslyckades\r\n");
            }

            HAL_Delay(1000);
        }
    }

}
#endif

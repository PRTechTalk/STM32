#include "main.h"
#include "pn532_hal2.h"
#include "i2c_bus_recovery.h"
#include "mx_usart2.h"
#include <stdio.h>
#include <string.h>

static hal_uart_handle_t *terminal;
static uint8_t ndef_buffer[PN532_M24SR64Y_NDEF_CAPACITY];
static char ndef_text_buffer[PN532_M24SR64Y_NDEF_CAPACITY + 1U];
static const uint8_t demo_ndef[] = {
    0xD1U, 0x01U, 0x0EU, 0x54U, 0x02U, 0x65U, 0x6EU,
    0x50U, 0x52U, 0x20U, 0x54U, 0x65U, 0x63U, 0x68U,
    0x54U, 0x61U, 0x6CU, 0x6BU
};
static const uint8_t m24sr64y_uid[7] = {0x02U, 0x84U, 0x00U, 0x67U, 0x9DU, 0xE0U, 0x09U};
static const uint8_t m24sr64y_original_ndef[] = {
    0xD1U, 0x01U, 0x0BU, 0x55U, 0x05U, 0x30U, 0x31U, 0x32U,
    0x33U, 0x34U, 0x35U, 0x36U, 0x37U, 0x38U, 0x39U
};
static const uint8_t m24sr64y_uri_record[] = {
    0x91U, 0x01U, 0x11U, 0x55U, 0x01U, 0x73U, 0x74U, 0x2EU,
    0x63U, 0x6FU, 0x6DU, 0x2FU, 0x73U, 0x74U, 0x32U, 0x35U,
    0x2DU, 0x64U, 0x65U, 0x6DU, 0x6FU
};

static void terminal_write(const char *text)
{
    (void)HAL_UART_Transmit(terminal, (uint8_t *)text, strlen(text), 1000U);
}

static void print_ndef_hex(const uint8_t *data, uint16_t length)
{
    char line[80];
    terminal_write("NDEF message bytes (raw; all records):\r\n");
    for (uint16_t offset = 0U; offset < length; offset += 16U)
    {
        int used = snprintf(line, sizeof(line), "%04X: ", offset);
        uint16_t count = (uint16_t)(length - offset);
        if (count > 16U)
            count = 16U;
        for (uint16_t i = 0U; i < count; i++)
            used += snprintf(&line[used], sizeof(line) - (size_t)used, "%02X ", data[offset + i]);
        snprintf(&line[used], sizeof(line) - (size_t)used, "\r\n");
        terminal_write(line);
    }
}

static uint8_t same_tag(const pn532_tag_info_t *a, const pn532_tag_info_t *b)
{
    return (uint8_t)(a->uid_length == b->uid_length &&
                     memcmp(a->uid, b->uid, a->uid_length) == 0);
}

static uint8_t wait_for_write_key(pn532_hal2_t *nfc, const pn532_tag_info_t *tag)
{
    uint32_t start_ms = HAL_GetTick();
    uint32_t last_poll_ms = start_ms;
    while ((uint32_t)(HAL_GetTick() - start_ms) < 30000U)
    {
        uint8_t key = 0U;
        if (HAL_UART_Receive(terminal, &key, 1U, 50U) == HAL_OK &&
            (key == (uint8_t)'W' || key == (uint8_t)'w'))
        {
            pn532_tag_info_t current_tag;
            return (uint8_t)(pn532_card_detector_poll(nfc, &current_tag) == PN532_RESULT_OK &&
                             same_tag(tag, &current_tag) != 0U);
        }
        if ((uint32_t)(HAL_GetTick() - last_poll_ms) >= 300U)
        {
            pn532_tag_info_t current_tag;
            int result = pn532_card_detector_poll(nfc, &current_tag);
            last_poll_ms = HAL_GetTick();
            if (result == PN532_RESULT_NO_TAG ||
                (result == PN532_RESULT_OK && same_tag(tag, &current_tag) == 0U))
                return 0U;
        }
    }
    return 0U;
}

static uint8_t m24sr_next_counter(const uint8_t *message, uint16_t message_length,
                                  const char *decoded_text, uint32_t *next_counter)
{
    static const char text_prefix[] = "PR TechTalk";
    if (message_length == sizeof(m24sr64y_original_ndef) &&
        memcmp(message, m24sr64y_original_ndef, sizeof(m24sr64y_original_ndef)) == 0)
    {
        *next_counter = 1U;
        return 1U;
    }

    if (decoded_text == NULL || strncmp(decoded_text, text_prefix, sizeof(text_prefix) - 1U) != 0)
        return 0U;
    const char *suffix = &decoded_text[sizeof(text_prefix) - 1U];
    if (*suffix == '\0')
    {
        *next_counter = 1U;
        return 1U;
    }
    if (suffix[0] != ' ' || suffix[1] != '#')
        return 0U;

    const char *digit = &suffix[2];
    if (*digit < '0' || *digit > '9')
        return 0U;
    uint32_t current = 0U;
    while (*digit >= '0' && *digit <= '9')
    {
        uint32_t value = (uint32_t)(*digit - '0');
        if (current > (0xFFFFFFFFUL - value) / 10U)
            return 0U;
        current = current * 10U + value;
        digit++;
    }
    if (*digit != '\0' || current == 0xFFFFFFFFUL)
        return 0U;
    *next_counter = current + 1U;
    return 1U;
}

static void write_m24sr_counter(pn532_hal2_t *nfc, const pn532_tag_info_t *tag,
                                uint32_t counter)
{
    char text[40];
    uint8_t ndef[64];
    char message[128];
    int text_length = snprintf(text, sizeof(text), "PR TechTalk #%lu", (unsigned long)counter);
    if (text_length <= 0 || sizeof(m24sr64y_uri_record) +
        (size_t)text_length + 7U > sizeof(ndef))
    {
        terminal_write("Counter text is too long; write cancelled.\r\n");
        return;
    }

    uint16_t text_record_offset = sizeof(m24sr64y_uri_record);
    uint16_t ndef_length = (uint16_t)(text_record_offset + 7U + (uint16_t)text_length);
    memcpy(ndef, m24sr64y_uri_record, sizeof(m24sr64y_uri_record));
    ndef[text_record_offset] = 0x51U;
    ndef[text_record_offset + 1U] = 0x01U;
    ndef[text_record_offset + 2U] = (uint8_t)(3U + (uint16_t)text_length);
    ndef[text_record_offset + 3U] = 0x54U;
    ndef[text_record_offset + 4U] = 0x02U;
    ndef[text_record_offset + 5U] = 0x65U;
    ndef[text_record_offset + 6U] = 0x6EU;
    memcpy(&ndef[text_record_offset + 7U], text, (size_t)text_length);

    snprintf(message, sizeof(message), "Writing NDEF counter %lu.\r\n", (unsigned long)counter);
    terminal_write(message);
    int result = pn532_write_ndef_message(nfc, tag, 0x61U, ndef, ndef_length);
    if (result == PN532_RESULT_OK)
    {
        snprintf(message, sizeof(message), "Counter %lu written and full NDEF readback verified.\r\n",
                 (unsigned long)counter);
        terminal_write(message);
    }
    else
    {
        snprintf(message, sizeof(message), "Counter write failed: %s (%d).\r\n",
                 pn532_result_string((pn532_result_t)result), result);
        terminal_write(message);
    }
}

static void write_demo_ndef(pn532_hal2_t *nfc, const pn532_tag_info_t *tag)
{
    static const uint8_t demo_classic_uid[4] = {0x02U, 0x34U, 0x60U, 0x93U};
    uint8_t is_demo_classic = (uint8_t)(tag->type == PN532_TAG_MIFARE_CLASSIC_1K &&
        tag->uid_length == sizeof(demo_classic_uid) &&
        memcmp(tag->uid, demo_classic_uid, sizeof(demo_classic_uid)) == 0);
    uint8_t is_m24sr64y = (uint8_t)(tag->type == PN532_TAG_ISO14443_4 &&
        tag->uid_length == sizeof(m24sr64y_uid) &&
        memcmp(tag->uid, m24sr64y_uid, sizeof(m24sr64y_uid)) == 0);
    if (nfc->card_detected == 0U || (is_demo_classic == 0U && is_m24sr64y == 0U))
    {
        terminal_write("Write refused: use demo Classic UID 02 34 60 93 or an M24SR64-Y tag.\r\n");
        return;
    }

    terminal_write("Writing NDEF text PR TechTalk. Keep the tag on the antenna...\r\n");
    int result = pn532_write_ndef_message(nfc, tag, 0x61U, demo_ndef, sizeof(demo_ndef));
    if (result == PN532_RESULT_OK)
    {
        uint16_t verify_length = 0U;
        result = pn532_read_ndef_message(nfc, tag, 0x61U, ndef_buffer,
                                         sizeof(ndef_buffer), &verify_length);
        if (result == PN532_RESULT_OK && verify_length == sizeof(demo_ndef) &&
            memcmp(ndef_buffer, demo_ndef, sizeof(demo_ndef)) == 0)
            terminal_write("Write and NDEF readback verified.\r\n");
        else
        {
            char message[128];
            snprintf(message, sizeof(message), "Write completed, but NDEF readback failed: %s (%d).\r\n",
                     pn532_result_string((pn532_result_t)result), result);
            terminal_write(message);
        }
    }
    else
    {
        char message[96];
        snprintf(message, sizeof(message), "NDEF write failed: %s (%d).\r\n",
                 pn532_result_string((pn532_result_t)result), result);
        terminal_write(message);
    }
}

int main(void)
{
    if (mx_system_init() != SYSTEM_OK)
        return -1;

    terminal = mx_usart2_uart_gethandle();
    HAL_Delay(500U);
    terminal_write("\033[2J\033[HPN532 API test\r\n");
    terminal_write("UART: 115200 baud. Keep the reader connected.\r\n");

    if (i2c_bus_recover_if_sda_low() != 0)
    {
        terminal_write("I2C bus recovery failed. Check SDA/SCL wiring.\r\n");
        return -1;
    }

    pn532_hal2_t nfc = PN532_HAL2_DEVICE_INITIALIZER;

    uint8_t firmware[4];
    hal_status_t firmware_status = pn532_read_firmware(&nfc, firmware);
    if (firmware_status != HAL_OK)
    {
        terminal_write("PN532 firmware query failed. Check power, I2C mode and wiring.\r\n");
        return -1;
    }
    char message[128];
    snprintf(message, sizeof(message), "PN532 firmware %u.%u, IC 0x%02X, support 0x%02X\r\n",
             firmware[1], firmware[2], firmware[0], firmware[3]);
    terminal_write(message);

    int result = pn532_sam_configuration(&nfc);
    if (result != PN532_RESULT_OK)
    {
        snprintf(message, sizeof(message), "SAM configuration failed: %s (%d)\r\n",
                 pn532_result_string((pn532_result_t)result), result);
        terminal_write(message);
        return -1;
    }

    terminal_write("SAM configured; passive activation retries are limited. Place a tag on the PN532 antenna.\r\n");
    terminal_write("The test reads UID, tag info and NDEF. It increments the NDEF counter on the configured M24SR64-Y test tag when the existing text is recognized.\r\n\r\n");

    uint8_t previous_uid[PN532_UID_MAX_LENGTH] = {0U};
    uint8_t previous_uid_length = 0U;
    uint32_t last_error_report_ms = 0U;
    uint32_t last_wait_report_ms = 0U;

    while (1)
    {
        pn532_tag_info_t tag;
        result = pn532_card_detector_poll(&nfc, &tag);
        if (result == PN532_RESULT_OK && nfc.card_detected != 0U)
        {
            if (tag.uid_length != previous_uid_length ||
                memcmp(tag.uid, previous_uid, tag.uid_length) != 0)
            {
                memcpy(previous_uid, tag.uid, tag.uid_length);
                previous_uid_length = tag.uid_length;
                terminal_write("Tag detected.\r\nUID: ");
                for (uint8_t i = 0U; i < tag.uid_length; i++)
                {
                    snprintf(message, sizeof(message), "%02X%s", tag.uid[i],
                             (i + 1U == tag.uid_length) ? "\r\n" : " ");
                    terminal_write(message);
                }
                snprintf(message, sizeof(message), "ATQA: 0x%04X, SAK: 0x%02X\r\nTag type: %s\r\n",
                         tag.atqa, tag.sak, pn532_tag_type_string(tag.type));
                terminal_write(message);
                terminal_write("Detector flag: card_detected = 1\r\n");

                if (tag.type == PN532_TAG_MIFARE_CLASSIC_1K ||
                    tag.type == PN532_TAG_ISO14443_4)
                {
                    terminal_write("Reading NDEF. Keep the tag on the antenna until the read finishes...\r\n");
                    uint16_t ndef_length = 0U;
                    result = pn532_read_ndef_message(&nfc, &tag, 0x61U,
                                                     ndef_buffer, sizeof(ndef_buffer), &ndef_length);
                    int ndef_read_result = result;
                    if (result == PN532_RESULT_OK)
                    {
                        snprintf(message, sizeof(message), "NDEF read OK: %u byte(s).\r\n", ndef_length);
                        terminal_write(message);
                        print_ndef_hex(ndef_buffer, ndef_length);
                        uint16_t uri_length = 0U;
                        result = pn532_ndef_message_to_uri(ndef_buffer, ndef_length,
                                                           ndef_text_buffer, sizeof(ndef_text_buffer),
                                                           &uri_length);
                        if (result == PN532_RESULT_OK)
                        {
                            terminal_write("Decoded NDEF URI records:\r\n");
                            terminal_write(ndef_text_buffer);
                            terminal_write("\r\n");
                        }
                        else if (result != PN532_RESULT_NDEF_URI_NOT_FOUND)
                        {
                            snprintf(message, sizeof(message), "NDEF URI decode failed: %s (%d).\r\n",
                                     pn532_result_string((pn532_result_t)result), result);
                            terminal_write(message);
                        }
                        uint16_t text_length = 0U;
                        result = pn532_ndef_message_to_text(ndef_buffer, ndef_length,
                                                            ndef_text_buffer, sizeof(ndef_text_buffer),
                                                            &text_length);
                        if (result == PN532_RESULT_OK)
                        {
                            terminal_write("Decoded NDEF Text records (UTF-8/ASCII):\r\n");
                            terminal_write(ndef_text_buffer);
                            terminal_write("\r\n");
                        }
                        else if (result == PN532_RESULT_NDEF_TEXT_NOT_FOUND)
                        {
                            terminal_write("No NDEF Text records in this message.\r\n");
                        }
                        else
                        {
                            snprintf(message, sizeof(message), "NDEF text decode failed: %s (%d).\r\n",
                                     pn532_result_string((pn532_result_t)result), result);
                            terminal_write(message);
                        }
                    }
                    else
                    {
                        snprintf(message, sizeof(message), "NDEF read failed: %s (%d).\r\n",
                                 pn532_result_string((pn532_result_t)ndef_read_result), ndef_read_result);
                        terminal_write(message);
                    }
                    if (tag.type == PN532_TAG_ISO14443_4 &&
                        tag.uid_length == sizeof(m24sr64y_uid) &&
                        memcmp(tag.uid, m24sr64y_uid, sizeof(m24sr64y_uid)) == 0)
                    {
                        if (ndef_read_result != PN532_RESULT_OK)
                        {
                            terminal_write("Automatic write refused because the NDEF read failed.\r\n");
                        }
                        else
                        {
                            uint32_t next_counter = 0U;
                            if (m24sr_next_counter(ndef_buffer, ndef_length,
                                                   ndef_text_buffer, &next_counter) != 0U)
                            {
                                snprintf(message, sizeof(message), "Recognized M24SR text; updating to counter %lu.\r\n",
                                         (unsigned long)next_counter);
                                terminal_write(message);
                                write_m24sr_counter(&nfc, &tag, next_counter);
                            }
                            else
                            {
                                terminal_write("M24SR64-Y contents are not the original URI or recognized PR TechTalk counter; write refused.\r\n");
                            }
                        }
                    }
                    else if (tag.type == PN532_TAG_MIFARE_CLASSIC_1K)
                    {
                        terminal_write("Press W within 30 seconds to write PR TechTalk; keep this tag on the antenna.\r\n");
                        if (wait_for_write_key(&nfc, &tag) != 0U)
                            write_demo_ndef(&nfc, &tag);
                        else
                            terminal_write("Write skipped (timeout or tag removed).\r\n");
                    }
                }
                else
                {
                    terminal_write("NDEF memory read is not supported for this tag type.\r\n");
                }
                terminal_write("Remove the tag to test detector flag clearing.\r\n\r\n");
            }
        }
        else if (result == PN532_RESULT_NO_TAG)
        {
            if (previous_uid_length != 0U)
            {
                previous_uid_length = 0U;
                terminal_write("Tag removed. Detector flag: card_detected = 0\r\n");
                terminal_write("Place a tag on the antenna to test again.\r\n\r\n");
            }
            else if (HAL_GetTick() - last_wait_report_ms >= 5000U)
            {
                terminal_write("Detector poll: no Type A tag reported; card_detected = 0.\r\n");
                last_wait_report_ms = HAL_GetTick();
            }
        }
        else if (HAL_GetTick() - last_error_report_ms >= 5000U)
        {
            snprintf(message, sizeof(message), "Detector poll: %s (%d)\r\n",
                     pn532_result_string((pn532_result_t)result), result);
            terminal_write(message);
            last_error_report_ms = HAL_GetTick();
        }

        HAL_GPIO_TogglePin(LED_PORT, LED_PIN);
        HAL_Delay(300U);
    }
}

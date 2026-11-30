#include "main.h"
#include "pn532_hal2.h"
#include "i2c_bus_recovery.h"
#include "mx_usart2.h"
#include <stdio.h>
#include <string.h>

static hal_uart_handle_t *terminal;
static uint8_t ndef_buffer[PN532_CLASSIC1K_NDEF_CAPACITY];
static char ndef_text_buffer[PN532_CLASSIC1K_NDEF_CAPACITY + 1U];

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
    terminal_write("The test reads UID, tag information and all NDEF bytes; it does not write to the tag.\r\n\r\n");

    uint8_t previous_uid[PN532_UID_MAX_LENGTH] = {0U};
    uint8_t previous_uid_length = 0U;
    pn532_tag_info_t last_tag;
    uint8_t last_tag_info_valid = 0U;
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
                last_tag = tag;
                last_tag_info_valid = 1U;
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

                if (tag.type == PN532_TAG_MIFARE_CLASSIC_1K)
                {
                    terminal_write("Reading NDEF. Keep the tag on the antenna until the read finishes...\r\n");
                    uint16_t ndef_length = 0U;
                    result = pn532_read_ndef_message(&nfc, &tag, 0x61U,
                                                     ndef_buffer, sizeof(ndef_buffer), &ndef_length);
                    if (result == PN532_RESULT_OK)
                    {
                        snprintf(message, sizeof(message), "NDEF read OK: %u byte(s).\r\n", ndef_length);
                        terminal_write(message);
                        print_ndef_hex(ndef_buffer, ndef_length);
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
                                 pn532_result_string((pn532_result_t)result), result);
                        terminal_write(message);
                    }
                    terminal_write("When the read is complete, press W to reapply the NDEF text PR TechTalk to this demo tag.\r\n");
                }
                else
                {
                    terminal_write("NDEF memory read is currently supported only for MIFARE Classic 1K.\r\n");
                }
                terminal_write("Remove the tag to test detector flag clearing.\r\n\r\n");
            }
        }
        else if (result == PN532_RESULT_NO_TAG)
        {
            if (previous_uid_length != 0U)
            {
                previous_uid_length = 0U;
                last_tag_info_valid = 0U;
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

        uint8_t key = 0U;
        if (last_tag_info_valid != 0U &&
            HAL_UART_Receive(terminal, &key, 1U, 1U) == HAL_OK &&
            (key == (uint8_t)'W' || key == (uint8_t)'w'))
        {
            static const uint8_t demo_uid[4] = {0x02U, 0x34U, 0x60U, 0x93U};
            static const uint8_t demo_ndef[] = {
                0xD1U, 0x01U, 0x0EU, 0x54U, 0x02U, 0x65U, 0x6EU,
                0x50U, 0x52U, 0x20U, 0x54U, 0x65U, 0x63U, 0x68U,
                0x54U, 0x61U, 0x6CU, 0x6BU
            };
            if (nfc.card_detected == 0U || last_tag.uid_length != sizeof(demo_uid) ||
                memcmp(last_tag.uid, demo_uid, sizeof(demo_uid)) != 0)
            {
                terminal_write("Write test refused: the demo write is restricted to UID 02 34 60 93.\r\n");
            }
            else
            {
                terminal_write("Writing NDEF text PR TechTalk. Keep the tag on the antenna...\r\n");
                result = pn532_write_ndef_message(&nfc, &last_tag, 0x61U,
                                                  demo_ndef, sizeof(demo_ndef));
                if (result == PN532_RESULT_OK)
                {
                    uint16_t verify_length = 0U;
                    result = pn532_read_ndef_message(&nfc, &last_tag, 0x61U,
                                                     ndef_buffer, sizeof(ndef_buffer), &verify_length);
                    if (result == PN532_RESULT_OK && verify_length == sizeof(demo_ndef) &&
                        memcmp(ndef_buffer, demo_ndef, sizeof(demo_ndef)) == 0)
                        terminal_write("Write and NDEF readback verified.\r\n");
                    else
                    {
                        snprintf(message, sizeof(message), "Write completed, but NDEF readback failed: %s (%d).\r\n",
                                 pn532_result_string((pn532_result_t)result), result);
                        terminal_write(message);
                    }
                }
                else
                {
                    snprintf(message, sizeof(message), "NDEF write failed: %s (%d).\r\n",
                     pn532_result_string((pn532_result_t)result), result);
                    terminal_write(message);
                }
            }
        }

        HAL_GPIO_TogglePin(LED_PORT, LED_PIN);
        HAL_Delay(300U);
    }
}

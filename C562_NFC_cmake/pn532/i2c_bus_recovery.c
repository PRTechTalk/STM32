/*
 * PN532 I2C bus recovery helper
 * Maintained by PR TechTalk
 * YouTube: https://www.youtube.com/@prtechtalk416
 */

#include "i2c_bus_recovery.h"
#include "pn532_hal2.h"

int i2c_bus_recover_if_sda_low(void)
{
    if (HAL_GPIO_ReadPin(PN532_I2C_SDA_PORT, PN532_I2C_SDA_PIN) != HAL_GPIO_PIN_RESET)
        return 0;

    PN532_I2C_DEINIT();

    hal_gpio_config_t config = {0};
    config.mode = HAL_GPIO_MODE_OUTPUT;
    config.output_type = HAL_GPIO_OUTPUT_OPENDRAIN;
    config.pull = HAL_GPIO_PULL_NO;
    config.speed = HAL_GPIO_SPEED_FREQ_LOW;
    config.init_state = HAL_GPIO_PIN_SET;
    HAL_GPIO_Init(PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, &config);
    HAL_GPIO_Init(PN532_I2C_SDA_PORT, PN532_I2C_SDA_PIN, &config);

    for (uint32_t pulse = 0U; pulse < 9U; pulse++)
    {
        if (HAL_GPIO_ReadPin(PN532_I2C_SDA_PORT, PN532_I2C_SDA_PIN) != HAL_GPIO_PIN_RESET)
            break;
        HAL_GPIO_WritePin(PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, HAL_GPIO_PIN_RESET);
        HAL_Delay(1U);
        HAL_GPIO_WritePin(PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, HAL_GPIO_PIN_SET);
        HAL_Delay(1U);
    }

    HAL_GPIO_WritePin(PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, HAL_GPIO_PIN_RESET);
    HAL_GPIO_WritePin(PN532_I2C_SDA_PORT, PN532_I2C_SDA_PIN, HAL_GPIO_PIN_RESET);
    HAL_Delay(1U);
    HAL_GPIO_WritePin(PN532_I2C_SCL_PORT, PN532_I2C_SCL_PIN, HAL_GPIO_PIN_SET);
    HAL_Delay(1U);
    HAL_GPIO_WritePin(PN532_I2C_SDA_PORT, PN532_I2C_SDA_PIN, HAL_GPIO_PIN_SET);
    HAL_Delay(1U);

    return PN532_I2C_INIT() == NULL ? -1 : 0;
}

/*
 * PN532 I2C bus recovery helper
 * Maintained by PR TechTalk
 * YouTube: https://www.youtube.com/@prtechtalk416
 */

#ifndef I2C_BUS_RECOVERY_H
#define I2C_BUS_RECOVERY_H

/* Recover the selected board I2C bus if SDA is held low at startup. */
int i2c_bus_recover_if_sda_low(void);

#endif

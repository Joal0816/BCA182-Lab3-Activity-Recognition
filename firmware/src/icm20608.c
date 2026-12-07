/*
 * InvenSense ICM20608 driver for the RT-Spark board.
 *
 * The board wires the IMU to soft I2C2 (SCL PF1, SDA PF0, address 0x68).
 * Sampling is configured for 10 Hz, +/-4 g and +/-1000 dps so a 10-sample
 * window covers one second and matches the cloud feature contract.
 */

#include "icm20608.h"

#include "soft_i2c.h"

#include "FreeRTOS.h"
#include "task.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>

#define ICM20608_SCL_PIN GPIO_PIN_1
#define ICM20608_SDA_PIN GPIO_PIN_0
#define ICM20608_PORT GPIOF

#define ICM20608_REG_SMPLRT_DIV 0x19U
#define ICM20608_REG_CONFIG 0x1AU
#define ICM20608_REG_GYRO_CONFIG 0x1BU
#define ICM20608_REG_ACCEL_CONFIG 0x1CU
#define ICM20608_REG_ACCEL_CONFIG2 0x1DU
#define ICM20608_REG_ACCEL_XOUT_H 0x3BU
#define ICM20608_REG_PWR1 0x6BU
#define ICM20608_REG_PWR2 0x6CU
#define ICM20608_REG_WHO_AM_I 0x75U

#define ICM20608_WHO_AM_I_DATASHEET 0xAEU
#define ICM20608_WHO_AM_I_SPARK 0xAFU

/* +/-4 g -> 8192 LSB/g; +/-1000 dps -> 32.8 LSB/(deg/s). */
#define ICM20608_ACCEL_LSB_PER_G 8192.0f
#define ICM20608_GYRO_LSB_PER_DPS 32.8f
#define ICM20608_DEG_TO_RAD 0.017453292519943295f

static SoftI2C s_bus;

static bool icm20608_write(uint8_t reg, uint8_t value)
{
    const uint8_t frame[2] = {reg, value};
    return soft_i2c_write(&s_bus, ICM20608_I2C_ADDRESS, frame, sizeof(frame));
}

static bool icm20608_read(uint8_t reg, uint8_t *data, size_t length)
{
    const uint8_t reg_value = reg;
    return soft_i2c_write_read(&s_bus, ICM20608_I2C_ADDRESS,
                               &reg_value, 1U, data, length);
}

static int16_t read_be16(const uint8_t *data)
{
    return (int16_t)(((uint16_t)data[0] << 8) | data[1]);
}

bool icm20608_init(void)
{
    uint8_t identity = 0U;

    soft_i2c_init(&s_bus, ICM20608_PORT, ICM20608_SCL_PIN, ICM20608_SDA_PIN);

    if (!icm20608_read(ICM20608_REG_WHO_AM_I, &identity, 1U)) {
        return false;
    }
    if (identity != ICM20608_WHO_AM_I_DATASHEET &&
        identity != ICM20608_WHO_AM_I_SPARK) {
        printf("[SENSOR] unexpected ICM20608 WHO_AM_I=0x%02X\r\n", identity);
        return false;
    }

    /* Reset, then wake with the gyro PLL as the clock source. */
    if (!icm20608_write(ICM20608_REG_PWR1, 0x80U)) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(100U));
    if (!icm20608_write(ICM20608_REG_PWR1, 0x01U)) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(10U));

    if (!icm20608_write(ICM20608_REG_PWR2, 0x00U) ||
        !icm20608_write(ICM20608_REG_CONFIG, 0x03U) ||
        !icm20608_write(ICM20608_REG_SMPLRT_DIV, 99U) ||
        !icm20608_write(ICM20608_REG_GYRO_CONFIG, 0x10U) ||
        !icm20608_write(ICM20608_REG_ACCEL_CONFIG, 0x08U) ||
        !icm20608_write(ICM20608_REG_ACCEL_CONFIG2, 0x03U)) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(50U));

    uint8_t pwr1 = 0U;
    uint8_t accel_config = 0U;
    uint8_t gyro_config = 0U;
    (void)icm20608_read(ICM20608_REG_PWR1, &pwr1, 1U);
    (void)icm20608_read(ICM20608_REG_ACCEL_CONFIG, &accel_config, 1U);
    (void)icm20608_read(ICM20608_REG_GYRO_CONFIG, &gyro_config, 1U);
    printf("[SENSOR] ICM20608 ready WHO_AM_I=0x%02X PWR1=0x%02X ACCEL=0x%02X GYRO=0x%02X\r\n",
           identity, pwr1, accel_config, gyro_config);
    return true;
}

bool icm20608_read_sample(imu_sample_t *sample)
{
    uint8_t raw[14];

    if (sample == NULL) {
        return false;
    }

    /* 0x3B..0x48: accel (6), temperature (2), gyro (6), big-endian. */
    if (!icm20608_read(ICM20608_REG_ACCEL_XOUT_H, raw, sizeof(raw))) {
        return false;
    }

    static bool first_raw_print = true;
    if (first_raw_print) {
        first_raw_print = false;
        printf("[SENSOR] raw a=%d,%d,%d g=%d,%d,%d\r\n",
               read_be16(&raw[0]), read_be16(&raw[2]), read_be16(&raw[4]),
               read_be16(&raw[8]), read_be16(&raw[10]), read_be16(&raw[12]));
    }

    sample->ax = (float)read_be16(&raw[0]) / ICM20608_ACCEL_LSB_PER_G;
    sample->ay = (float)read_be16(&raw[2]) / ICM20608_ACCEL_LSB_PER_G;
    sample->az = (float)read_be16(&raw[4]) / ICM20608_ACCEL_LSB_PER_G;

    sample->gx = (float)read_be16(&raw[8]) / ICM20608_GYRO_LSB_PER_DPS * ICM20608_DEG_TO_RAD;
    sample->gy = (float)read_be16(&raw[10]) / ICM20608_GYRO_LSB_PER_DPS * ICM20608_DEG_TO_RAD;
    sample->gz = (float)read_be16(&raw[12]) / ICM20608_GYRO_LSB_PER_DPS * ICM20608_DEG_TO_RAD;

    return true;
}

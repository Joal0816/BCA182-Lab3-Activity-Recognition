#ifndef ICM20608_H
#define ICM20608_H

#include <stdbool.h>
#include <stdint.h>

/* RT-Spark onboard IMU: InvenSense ICM20608 on soft I2C2.
 * SCL PF1, SDA PF0, 7-bit address 0x68. The board reports WHO_AM_I 0xAF
 * (datasheet value 0xAE); both are accepted.
 */
#define ICM20608_I2C_ADDRESS 0x68U

typedef struct {
    float ax, ay, az; /* g, including gravity */
    float gx, gy, gz; /* rad/s */
} imu_sample_t;

bool icm20608_init(void);
bool icm20608_read_sample(imu_sample_t *sample);

#endif

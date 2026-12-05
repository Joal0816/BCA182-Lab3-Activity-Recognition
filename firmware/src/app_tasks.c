/*
 * Lab 3 FreeRTOS tasks: sensor window acquisition and MQTT publication.
 *
 * The sensor task never invents samples. If the LSM6DSL read fails, the
 * window is dropped and the failure is logged.
 */

#include "app_tasks.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "json_pub.h"
#include "lsm6dsl.h"
#include "mqtt_client.h"
#include "rw007.h"

#include "stm32f4xx_hal.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

extern I2C_HandleTypeDef hi2c1;
void I2C1_Init(void);

#define WINDOW_SIZE 10
#define PAYLOAD_MAX 1600
#define SENSOR_PERIOD_MS 100

typedef struct {
    char json[PAYLOAD_MAX];
} TelemetryMessage;

static QueueHandle_t s_telemetry_queue;

static void sensor_task(void *argument)
{
    (void)argument;
    imu_sample_t window[WINDOW_SIZE];
    TelemetryMessage message;
    uint32_t sequence = 0;

    I2C1_Init();
    if (!lsm6dsl_init()) {
        printf("[SENSOR] LSM6DSL init failed; waiting for a valid device\r\n");
    }

    for (;;) {
        bool valid = true;
        for (size_t i = 0; i < WINDOW_SIZE; i++) {
            if (!lsm6dsl_read_sample(&window[i])) {
                valid = false;
            }
            vTaskDelay(pdMS_TO_TICKS(SENSOR_PERIOD_MS));
        }

        if (!valid) {
            printf("[SENSOR] read failed; window dropped\r\n");
            continue;
        }

        const int length = format_telemetry_payload(
            message.json, sizeof(message.json), "rt-spark-01", sequence++,
            window, WINDOW_SIZE);
        if (length > 0) {
            (void)xQueueOverwrite(s_telemetry_queue, &message);
        } else {
            printf("[SENSOR] payload formatting failed\r\n");
        }
    }
}

static void telemetry_task(void *argument)
{
    (void)argument;
    TelemetryMessage message;
    bool network_ready = false;
    bool pending = false;

    for (;;) {
        if (!network_ready) {
            network_ready = rw007_init();
            if (network_ready) {
                mqtt_client_init();
            } else {
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
        }

        if (!rw007_connected()) {
            if (!rw007_join()) {
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
        }

        rw007_poll();
        mqtt_client_poll();

        if (xQueueReceive(s_telemetry_queue, &message, 0) == pdPASS) {
            pending = true;
        }

        if (pending && mqtt_client_connected()) {
            if (mqtt_client_publish(message.json, strlen(message.json))) {
                pending = false;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void health_task(void *argument)
{
    (void)argument;
    for (;;) {
        printf("[HEALTH] wifi=%d ip=%s mqtt=%d\r\n",
               rw007_connected() ? 1 : 0, rw007_ip(),
               mqtt_client_connected() ? 1 : 0);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void app_tasks_start(void)
{
    s_telemetry_queue = xQueueCreate(1U, sizeof(TelemetryMessage));
    configASSERT(s_telemetry_queue != NULL);

    configASSERT(xTaskCreate(sensor_task, "Sensor", 512U, NULL, 3U, NULL) == pdPASS);
    configASSERT(xTaskCreate(telemetry_task, "Telemetry", 2048U, NULL, 2U, NULL) == pdPASS);
    configASSERT(xTaskCreate(health_task, "Health", 256U, NULL, 1U, NULL) == pdPASS);

    vTaskStartScheduler();
    for (;;) {
        __NOP();
    }
}

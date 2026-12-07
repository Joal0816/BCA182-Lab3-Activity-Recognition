/*
 * Lab 3 FreeRTOS tasks: sensor window acquisition and MQTT publication.
 *
 * The sensor task never invents samples. If the ICM20608 read fails, the
 * window is dropped, the bus is reinitialized, and the failure is logged.
 */

#include "app_tasks.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "json_pub.h"
#include "icm20608.h"
#include "mqtt_client.h"
#include "rw007.h"

#include "stm32f4xx_hal.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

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
    static TelemetryMessage message;
    imu_sample_t window[WINDOW_SIZE];
    uint32_t sequence = 0;

    bool sensor_ready = icm20608_init();
    if (!sensor_ready) {
        printf("[SENSOR] ICM20608 init failed; retrying\r\n");
    }

    for (;;) {
        if (!sensor_ready) {
            sensor_ready = icm20608_init();
            if (!sensor_ready) {
                vTaskDelay(pdMS_TO_TICKS(5000U));
                continue;
            }
        }

        bool valid = true;
        for (size_t i = 0; i < WINDOW_SIZE; i++) {
            if (!icm20608_read_sample(&window[i])) {
                valid = false;
            }
            vTaskDelay(pdMS_TO_TICKS(SENSOR_PERIOD_MS));
        }

        if (!valid) {
            sensor_ready = false;
            printf("[SENSOR] read failed; window dropped, reinitializing\r\n");
            continue;
        }

        if (sequence == 0U) {
            printf("[SENSOR] window0 last ax=%.3f ay=%.3f az=%.3f gx=%.3f gy=%.3f gz=%.3f\r\n",
                   window[WINDOW_SIZE - 1U].ax, window[WINDOW_SIZE - 1U].ay,
                   window[WINDOW_SIZE - 1U].az, window[WINDOW_SIZE - 1U].gx,
                   window[WINDOW_SIZE - 1U].gy, window[WINDOW_SIZE - 1U].gz);
        }

        const int length = format_telemetry_payload(
            message.json, sizeof(message.json), "rt-spark-01", sequence++,
            window, WINDOW_SIZE);
        if (length > 0) {
            if ((sequence % 10U) == 0U) {
                printf("[SENSOR] window %lu queued\r\n", (unsigned long)(sequence - 1U));
            }
            (void)xQueueOverwrite(s_telemetry_queue, &message);
        } else {
            printf("[SENSOR] payload formatting failed\r\n");
        }
    }
}

static void telemetry_task(void *argument)
{
    (void)argument;
    static TelemetryMessage message;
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

    configASSERT(xTaskCreate(sensor_task, "Sensor", 768U, NULL, 3U, NULL) == pdPASS);
    configASSERT(xTaskCreate(telemetry_task, "Telemetry", 4096U, NULL, 2U, NULL) == pdPASS);
    configASSERT(xTaskCreate(health_task, "Health", 512U, NULL, 1U, NULL) == pdPASS);

    vTaskStartScheduler();
    for (;;) {
        __NOP();
    }
}

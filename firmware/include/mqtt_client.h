#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <stdbool.h>
#include <stddef.h>

void mqtt_client_init(void);
void mqtt_client_poll(void);
bool mqtt_client_connected(void);
bool mqtt_client_publish(const char *payload, size_t length);

#endif

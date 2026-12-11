// Events sent to the main loop (from the button task and from BLE).
// One queue for everything: main waits on it and decides what to do.
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "nfc.h"

typedef enum {
    EV_BUTTON_SHORT,
    EV_BUTTON_LONG,
    EV_BLE_CONNECTED,
    EV_BLE_DISCONNECTED,
    EV_IMAGE_RECEIVED,      // full frame received + CRC OK, waiting in ble_image_buffer()
    EV_URL_RECEIVED,        // new NFC link in .url
} app_event_type_t;

typedef struct {
    app_event_type_t type;
    char url[NFC_URL_MAX + 1];
} app_event_t;

extern QueueHandle_t g_events;   // created in main.c

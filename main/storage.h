// Persistent settings in NVS (flash key-value store, survives reboot and power loss)
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t storage_init(void);

bool      storage_load_image(uint8_t *frame);              // EPD_FRAME_BYTES; false if none saved
esp_err_t storage_save_image(const uint8_t *frame);

bool      storage_load_url(char *url, size_t size);        // false if none saved
esp_err_t storage_save_url(const char *url);

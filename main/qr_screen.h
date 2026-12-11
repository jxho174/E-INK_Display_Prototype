// Draws a QR code, as large as fits, centred in an e-paper framebuffer
#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t qr_screen_draw(uint8_t *fb, const char *text);

// e-paper driver: GDEQ037T31 (UC8253), 240 x 416, black/white, via DESPI-C02
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define EPD_WIDTH       240
#define EPD_HEIGHT      416
#define EPD_FRAME_BYTES (EPD_WIDTH * EPD_HEIGHT / 8)   // 12480

// Frame format: 1 bit per pixel, 1 = white, 0 = black,
// MSB = leftmost pixel of each byte, rows from the top, 30 bytes per row.

esp_err_t epd_hw_init(void);                 // SPI bus + device + GPIOs (call once)
esp_err_t epd_show(const uint8_t *frame, bool fast);  // wake, send frame, refresh, sleep panel

// Framebuffer helpers
void epd_fb_clear(uint8_t *fb, bool black);
void epd_fb_pixel(uint8_t *fb, int x, int y, bool black);
void epd_fb_rect(uint8_t *fb, int x, int y, int w, int h, bool black);

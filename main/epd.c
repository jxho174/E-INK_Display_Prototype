// e-paper driver for GDEQ037T31 (UC8253).
// Command sequence follows the vendor sample assets/.../GDEQ037T31_Arduino.ino:
//   reset -> PON (0x04) -> [fast: 0xE0=0x02, 0xE5=0x5A | normal: 0x50=0x97]
//   -> 0x10 old data -> 0x13 new data -> 0x12 refresh -> POF (0x02) -> deep sleep (0x07, 0xA5)
#include "epd.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "epd";

// Pin map (CLAUDE.md)
#define PIN_MOSI 11
#define PIN_SCLK 12
#define PIN_CS   10
#define PIN_DC    6
#define PIN_RES   5
#define PIN_BUSY  4

#define BUSY_TIMEOUT_MS 10000

static spi_device_handle_t s_spi;
static uint8_t *s_old;   // what the panel shows now, already mirrored (sent as "old data", like the vendor)
static uint8_t *s_tx;    // new frame, mirrored for the panel

// The panel scans each row right-to-left compared to our framebuffer (seen on hardware 2026-12-12:
// a square drawn top-left appeared top-right). Flip every row: reverse byte order + bits in each byte.
static uint8_t reverse_bits(uint8_t b)
{
    b = (b & 0xF0) >> 4 | (b & 0x0F) << 4;
    b = (b & 0xCC) >> 2 | (b & 0x33) << 2;
    b = (b & 0xAA) >> 1 | (b & 0x55) << 1;
    return b;
}

static void mirror_rows(const uint8_t *src, uint8_t *dst)
{
    const int row = EPD_WIDTH / 8;   // 30 bytes
    for (int y = 0; y < EPD_HEIGHT; y++)
        for (int i = 0; i < row; i++)
            dst[y * row + i] = reverse_bits(src[y * row + (row - 1 - i)]);
}

static void send(const uint8_t *buf, size_t len, bool is_data)
{
    gpio_set_level(PIN_DC, is_data ? 1 : 0);   // D/C low = command, high = data
    spi_transaction_t t = {
        .length = len * 8,                     // in bits
        .tx_buffer = buf,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(s_spi, &t));
}

static void cmd(uint8_t c)  { send(&c, 1, false); }
static void data(uint8_t d) { send(&d, 1, true); }

// BUSY is LOW while the panel is working.
static esp_err_t wait_idle(const char *what)
{
    int64_t start = esp_timer_get_time();
    while (gpio_get_level(PIN_BUSY) == 0) {
        if ((esp_timer_get_time() - start) / 1000 > BUSY_TIMEOUT_MS) {
            ESP_LOGE(TAG, "BUSY timeout after %s", what);
            return ESP_ERR_TIMEOUT;
        }
        vTaskDelay(1);   // 10 ms, lets other tasks run
    }
    ESP_LOGD(TAG, "%s took %lld ms", what, (esp_timer_get_time() - start) / 1000);
    return ESP_OK;
}

static esp_err_t panel_init(bool fast)
{
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_RES, 0);           // hardware reset, >= 10 ms low
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_RES, 1);
    vTaskDelay(pdMS_TO_TICKS(20));

    cmd(0x04);                            // power on
    esp_err_t err = wait_idle("power on");
    if (err != ESP_OK) return err;

    if (fast) {                           // vendor EPD_init_Fast (~1.5 s refresh)
        cmd(0xE0); data(0x02);
        cmd(0xE5); data(0x5A);
    } else {                              // vendor EPD_init (full refresh, best quality)
        cmd(0x50); data(0x97);
    }
    return ESP_OK;
}

esp_err_t epd_hw_init(void)
{
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_DC) | (1ULL << PIN_RES),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&out));
    gpio_set_level(PIN_RES, 1);

    gpio_config_t in = {
        .pin_bit_mask = 1ULL << PIN_BUSY,
        .mode = GPIO_MODE_INPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&in));

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = EPD_FRAME_BYTES,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = 4 * 1000 * 1000,   // 4 MHz (panel max 10 MHz)
        .mode = 0,                           // SPI mode 0
        .spics_io_num = PIN_CS,              // driver toggles CS for us
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &s_spi));

    // DMA can only read internal RAM, so keep the "old" frame there.
    s_old = heap_caps_malloc(EPD_FRAME_BYTES, MALLOC_CAP_DMA);
    s_tx  = heap_caps_malloc(EPD_FRAME_BYTES, MALLOC_CAP_DMA);
    if (!s_old || !s_tx) return ESP_ERR_NO_MEM;
    memset(s_old, 0xFF, EPD_FRAME_BYTES);    // assume white at start
    return ESP_OK;
}

esp_err_t epd_show(const uint8_t *frame, bool fast)
{
    int64_t start = esp_timer_get_time();
    esp_err_t err = panel_init(fast);
    if (err != ESP_OK) return err;

    cmd(0x10); send(s_old, EPD_FRAME_BYTES, true);   // old data
    mirror_rows(frame, s_tx);
    cmd(0x13); send(s_tx, EPD_FRAME_BYTES, true);    // new data
    memcpy(s_old, s_tx, EPD_FRAME_BYTES);

    cmd(0x12);                                       // refresh
    vTaskDelay(pdMS_TO_TICKS(10));                   // vendor: >= 200 us before checking BUSY
    err = wait_idle("refresh");

    cmd(0x02);                                       // power off
    wait_idle("power off");
    cmd(0x07); data(0xA5);                           // deep sleep (needs reset to wake)

    ESP_LOGI(TAG, "%s refresh done in %lld ms", fast ? "fast" : "full",
             (esp_timer_get_time() - start) / 1000);
    return err;
}

void epd_fb_clear(uint8_t *fb, bool black)
{
    memset(fb, black ? 0x00 : 0xFF, EPD_FRAME_BYTES);
}

void epd_fb_pixel(uint8_t *fb, int x, int y, bool black)
{
    if (x < 0 || y < 0 || x >= EPD_WIDTH || y >= EPD_HEIGHT) return;
    uint8_t *b = &fb[y * (EPD_WIDTH / 8) + x / 8];
    uint8_t mask = 0x80 >> (x % 8);          // MSB = leftmost pixel
    if (black) *b &= ~mask; else *b |= mask;
}

void epd_fb_rect(uint8_t *fb, int x, int y, int w, int h, bool black)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            epd_fb_pixel(fb, xx, yy, black);
}

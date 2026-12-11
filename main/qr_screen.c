#include "qr_screen.h"

#include "qrcode.h"
#include "esp_log.h"
#include "epd.h"

static const char *TAG = "qr";
static uint8_t *s_fb;   // the library's callback has no user pointer, so pass the buffer here

// Called by esp_qrcode_generate() once the code is encoded.
static void draw(esp_qrcode_handle_t qr)
{
    int n = esp_qrcode_get_size(qr);              // modules per side, e.g. 37
    int quiet = 4;                                // white margin scanners need (in modules)
    int scale = EPD_WIDTH / (n + 2 * quiet);      // biggest whole-pixel size that fits the width
    if (scale < 1) scale = 1;
    int side = n * scale;
    int x0 = (EPD_WIDTH - side) / 2;
    int y0 = (EPD_HEIGHT - side) / 2;

    epd_fb_clear(s_fb, false);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (esp_qrcode_get_module(qr, x, y))
                epd_fb_rect(s_fb, x0 + x * scale, y0 + y * scale, scale, scale, true);

    ESP_LOGI(TAG, "QR %dx%d modules, %d px each", n, n, scale);
}

esp_err_t qr_screen_draw(uint8_t *fb, const char *text)
{
    s_fb = fb;
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = draw;
    cfg.qrcode_ecc_level = ESP_QRCODE_ECC_MED;    // survives a bit of dirt/glare
    return esp_qrcode_generate(&cfg, text);
}

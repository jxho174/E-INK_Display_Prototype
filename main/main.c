#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "app_config.h"
#include "epd.h"
#include "button.h"
#include "nfc.h"
#include "storage.h"
#include "qr_screen.h"
#include "app_events.h"
#include "ble.h"

static const char *TAG = "main";

#define DEFAULT_URL "https://www.example.com/"

static uint8_t *s_fb;                              // one framebuffer, reused for every screen
static char s_token[PAIR_TOKEN_LEN * 2 + 1];       // hex text of the current pairing token
static bool s_home_on_screen;                      // avoids a needless refresh when pairing ends
QueueHandle_t g_events;

// Shown when no photo has been uploaded yet: border + square top-left + bar top-right.
static void draw_test_pattern(uint8_t *fb)
{
    epd_fb_clear(fb, false);
    epd_fb_rect(fb, 0, 0, EPD_WIDTH, 4, true);
    epd_fb_rect(fb, 0, EPD_HEIGHT - 4, EPD_WIDTH, 4, true);
    epd_fb_rect(fb, 0, 0, 4, EPD_HEIGHT, true);
    epd_fb_rect(fb, EPD_WIDTH - 4, 0, 4, EPD_HEIGHT, true);
    epd_fb_rect(fb, 20, 20, 60, 60, true);
    epd_fb_rect(fb, 100, 20, 120, 16, true);
}

// Normal screen: the saved photo, or the test pattern if there is none.
static void show_home(void)
{
    if (storage_load_image(s_fb)) {
        ESP_LOGI(TAG, "showing saved image");
    } else {
        ESP_LOGI(TAG, "no saved image, showing test pattern");
        draw_test_pattern(s_fb);
    }
    epd_show(s_fb, false);
    s_home_on_screen = true;
}

static void start_pairing(void)
{
    uint8_t raw[PAIR_TOKEN_LEN];
    esp_fill_random(raw, sizeof(raw));             // hardware random number generator
    for (int i = 0; i < PAIR_TOKEN_LEN; i++)
        sprintf(&s_token[i * 2], "%02x", raw[i]);

    char url[160];
    snprintf(url, sizeof(url), "%s?t=%s", PAIR_URL_BASE, s_token);
    ESP_LOGI(TAG, "pairing open for %d s: %s", PAIR_WINDOW_MS / 1000, url);

    if (qr_screen_draw(s_fb, url) == ESP_OK) {
        epd_show(s_fb, true);                      // fast refresh (~1.5 s)
        s_home_on_screen = false;
    } else {
        ESP_LOGE(TAG, "QR generation failed");
    }
    ble_pairing_open(s_token);
}

static void stop_pairing(const char *why)
{
    ESP_LOGI(TAG, "pairing closed (%s)", why);
    ble_pairing_close();
    memset(s_token, 0, sizeof(s_token));           // old token can never be used again
    if (!s_home_on_screen) show_home();
}

// A new photo arrived over BLE: save it, then show it.
static void handle_image(void)
{
    memcpy(s_fb, ble_image_buffer(), EPD_FRAME_BYTES);
    esp_err_t err = storage_save_image(s_fb);
    epd_show(s_fb, false);
    s_home_on_screen = true;                       // the new photo IS the home screen now
    ble_image_done(err == ESP_OK ? ST_IMAGE_SHOWN : ST_ERR_SAVE);
}

static void handle_url(const char *url)
{
    ESP_LOGI(TAG, "new NFC link: %s", url);
    if (nfc_write_url(url) != ESP_OK) {
        ble_notify_status(ST_ERR_NFC);
        return;
    }
    storage_save_url(url);
    ble_set_url(url);
    ble_notify_status(ST_URL_SAVED);
}

void app_main(void)
{
    g_events = xQueueCreate(8, sizeof(app_event_t));
    ESP_ERROR_CHECK(storage_init());               // also needed by BLE (PHY calibration data)
    ESP_ERROR_CHECK(epd_hw_init());
    s_fb = heap_caps_malloc(EPD_FRAME_BYTES, MALLOC_CAP_DMA);
    assert(s_fb);

    // NFC: put the saved link (or the default) on the tag.
    char url[NFC_URL_MAX + 1];
    if (!storage_load_url(url, sizeof(url))) strcpy(url, DEFAULT_URL);
    if (nfc_init() == ESP_OK) {
        nfc_write_url(url);
        nfc_dump(32);
    } else {
        ESP_LOGE(TAG, "ST25DV not found at 0x53 - check SDA/SCL/3V3/GND wiring");
    }

    ble_init();
    ble_set_url(url);
    show_home();
    button_start();

    // Main loop: every event (button, BLE) arrives in g_events.
    bool pairing = false;
    int64_t deadline_us = 0;        // when the pairing window closes (can be extended)
    int64_t hard_limit_us = 0;      // never extended past this

    while (1) {
        TickType_t wait = portMAX_DELAY;
        if (pairing) {
            int64_t left_ms = (deadline_us - esp_timer_get_time()) / 1000;
            wait = left_ms > 0 ? pdMS_TO_TICKS(left_ms) : 0;
        }

        app_event_t ev;
        if (!xQueueReceive(g_events, &ev, wait)) {     // deadline reached
            int64_t now = esp_timer_get_time();
            // Only a phone that sent the right token earns more time, and never past the hard limit.
            // A device that connects without the token can't keep the window (and radio) open.
            if (ble_is_authed() && now < hard_limit_us) {
                deadline_us = now + (int64_t)PAIR_EXTEND_MS * 1000;
                if (deadline_us > hard_limit_us) deadline_us = hard_limit_us;
            } else {
                stop_pairing("timeout");
                pairing = false;
            }
            continue;
        }

        switch (ev.type) {
        case EV_BUTTON_LONG:
        case EV_BUTTON_SHORT:
            if (!pairing && ev.type == EV_BUTTON_LONG) {
                start_pairing();
                pairing = true;
                int64_t now = esp_timer_get_time();
                deadline_us   = now + (int64_t)PAIR_WINDOW_MS * 1000;
                hard_limit_us = now + (int64_t)PAIR_MAX_MS * 1000;
            } else if (pairing) {                  // any press while pairing closes it
                stop_pairing("button");
                pairing = false;
            }
            break;
        case EV_BLE_CONNECTED:
            break;                                 // nothing to do until the phone sends the token
        case EV_BLE_DISCONNECTED:
            if (pairing) {                         // one-time token: a finished session closes pairing
                stop_pairing("phone disconnected");
                pairing = false;
            }
            break;
        case EV_IMAGE_RECEIVED:
            handle_image();
            break;
        case EV_URL_RECEIVED:
            handle_url(ev.url);
            break;
        }
    }
}

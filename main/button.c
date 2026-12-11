#include "button.h"
#include "app_events.h"

#include <stdbool.h>
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "button";

#define PIN_BUTTON     13
#define POLL_MS        10      // = 1 tick at CONFIG_FREERTOS_HZ=100
#define DEBOUNCE_MS    30      // level must be stable this long to count
#define LONG_PRESS_MS  2000

// Polling every 10 ms is simple and ignores contact bounce naturally:
// a press only counts after the pin has read the same value for DEBOUNCE_MS.
static void button_task(void *arg)
{
    bool pressed = false;        // debounced state
    int  stable_ms = 0;          // how long the raw level has disagreed with `pressed`
    int  held_ms = 0;            // how long the button has been held
    bool long_sent = false;

    while (1) {
        bool raw = gpio_get_level(PIN_BUTTON) == 0;   // active low

        if (raw != pressed) {
            stable_ms += POLL_MS;
            if (stable_ms >= DEBOUNCE_MS) {           // change accepted
                pressed = raw;
                stable_ms = 0;
                if (pressed) {
                    held_ms = 0;
                    long_sent = false;
                } else if (!long_sent) {
                    app_event_t ev = { .type = EV_BUTTON_SHORT };
                    xQueueSend(g_events, &ev, 0);
                }
            }
        } else {
            stable_ms = 0;
        }

        if (pressed && !long_sent) {
            held_ms += POLL_MS;
            if (held_ms >= LONG_PRESS_MS) {
                app_event_t ev = { .type = EV_BUTTON_LONG };
                xQueueSend(g_events, &ev, 0);
                long_sent = true;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}

void button_start(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << PIN_BUTTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,     // internal ~45 kOhm to 3.3 V
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));

    xTaskCreate(button_task, "button", 2048, NULL, 5, NULL);
    ESP_LOGI(TAG, "watching GPIO%d (long press = %d ms)", PIN_BUTTON, LONG_PRESS_MS);
}

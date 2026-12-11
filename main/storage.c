#include "storage.h"

#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "epd.h"

static const char *TAG = "storage";
static const char *NS = "card";        // NVS namespace (like a folder name, max 15 chars)

esp_err_t storage_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // Partition changed size or holds an old format: wipe it and start fresh.
        ESP_LOGW(TAG, "NVS needs erase (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

bool storage_load_image(uint8_t *frame)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = EPD_FRAME_BYTES;
    esp_err_t err = nvs_get_blob(h, "img", frame, &len);
    nvs_close(h);
    return err == ESP_OK && len == EPD_FRAME_BYTES;
}

esp_err_t storage_save_image(const uint8_t *frame)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "img", frame, EPD_FRAME_BYTES);
    if (err == ESP_OK) err = nvs_commit(h);      // commit = actually write to flash
    nvs_close(h);
    ESP_LOGI(TAG, "save image: %s", esp_err_to_name(err));
    return err;
}

bool storage_load_url(char *url, size_t size)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return false;
    esp_err_t err = nvs_get_str(h, "url", url, &size);
    nvs_close(h);
    return err == ESP_OK;
}

esp_err_t storage_save_url(const char *url)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_str(h, "url", url);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "save url: %s", esp_err_to_name(err));
    return err;
}

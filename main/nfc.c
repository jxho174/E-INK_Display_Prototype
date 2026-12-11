// ST25DV16K: write an NDEF URL record into the user EEPROM, so a phone tap opens the link.
//
// User memory layout we write (NFC Forum Type 5 tag):
//   [0..3]  Capability Container: E1 40 FF 00  (magic, version 1.0 r/w, size 0xFF*8 = 2040 B, no extra features)
//   [4..]   NDEF TLV: 03 <len> <record> FE
//   record: D1 01 <payload len> 55 <prefix code> <rest of URL>
//           D1 = first+last record, short record, TNF 1 (well-known); type "U" (0x55) = URI
// I2C: device 0x53 = user memory, 2-byte memory address (MSB first) before the data.
// EEPROM writes are done 4 bytes at a time (one ST25DV block) and we wait until the chip
// answers again ("ACK polling") because it ignores I2C while it programs (~5 ms).
#include "nfc.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "nfc";

#define PIN_SDA       8
#define PIN_SCL       9
#define ADDR_USER     0x53
#define I2C_HZ        100000
#define TIMEOUT_MS    50

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_user;

static esp_err_t wait_ready(void)
{
    for (int i = 0; i < 20; i++) {                       // up to ~200 ms
        if (i2c_master_probe(s_bus, ADDR_USER, TIMEOUT_MS) == ESP_OK) return ESP_OK;
        vTaskDelay(1);
    }
    return ESP_ERR_TIMEOUT;
}

static esp_err_t mem_read(uint16_t addr, uint8_t *buf, size_t len)
{
    uint8_t a[2] = { addr >> 8, addr & 0xFF };
    return i2c_master_transmit_receive(s_user, a, 2, buf, len, TIMEOUT_MS);
}

static esp_err_t mem_write(uint16_t addr, const uint8_t *data, size_t len)
{
    for (size_t off = 0; off < len; off += 4) {          // one 4-byte block per I2C write
        uint8_t pkt[6] = { (addr + off) >> 8, (addr + off) & 0xFF, 0, 0, 0, 0 };
        size_t n = len - off < 4 ? len - off : 4;
        memcpy(&pkt[2], data + off, n);
        esp_err_t err = i2c_master_transmit(s_user, pkt, 2 + n, TIMEOUT_MS);
        if (err == ESP_OK) err = wait_ready();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "write at 0x%04x failed: %s", (unsigned)(addr + off), esp_err_to_name(err));
            return err;
        }
    }
    return ESP_OK;
}

esp_err_t nfc_init(void)
{
    i2c_master_bus_config_t bus = {
        .i2c_port = -1,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,   // weak backup; the board should have its own pull-ups
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus, &s_bus));

    int found = 0;
    for (uint16_t a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(s_bus, a, TIMEOUT_MS) == ESP_OK) {
            ESP_LOGI(TAG, "I2C device at 0x%02x", a);
            found++;
        }
    }
    ESP_LOGI(TAG, "scan done, %d device(s)", found);

    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = ADDR_USER,
        .scl_speed_hz = I2C_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_bus, &dev, &s_user));
    return i2c_master_probe(s_bus, ADDR_USER, TIMEOUT_MS) == ESP_OK ? ESP_OK : ESP_ERR_NOT_FOUND;
}

// NFC Forum URI prefix codes: the phone puts the prefix back in front of the stored text.
static uint8_t uri_prefix(const char **url)
{
    static const char *prefixes[] = { "", "http://www.", "https://www.", "http://", "https://" };
    static const int order[] = { 2, 1, 4, 3 };  // "https://www." before "https://", or www. is never used
    for (int i = 0; i < 4; i++) {
        int code = order[i];
        size_t n = strlen(prefixes[code]);
        if (strncmp(*url, prefixes[code], n) == 0) { *url += n; return code; }
    }
    return 0;
}

esp_err_t nfc_write_url(const char *url)
{
    if (strlen(url) > NFC_URL_MAX) return ESP_ERR_INVALID_SIZE;

    const char *rest = url;
    uint8_t prefix = uri_prefix(&rest);
    size_t rest_len = strlen(rest);
    uint8_t payload_len = 1 + rest_len;          // prefix byte + text
    uint8_t record_len = 4 + payload_len;        // D1 01 len 55 + payload

    uint8_t buf[4 + 2 + 4 + 1 + NFC_URL_MAX + 1 + 3] = { 0 };
    size_t n = 0;
    buf[n++] = 0xE1; buf[n++] = 0x40; buf[n++] = 0xFF; buf[n++] = 0x00;   // CC
    buf[n++] = 0x03; buf[n++] = record_len;                                // NDEF TLV
    buf[n++] = 0xD1; buf[n++] = 0x01; buf[n++] = payload_len; buf[n++] = 0x55;
    buf[n++] = prefix;
    memcpy(&buf[n], rest, rest_len); n += rest_len;
    buf[n++] = 0xFE;                                                       // terminator TLV
    n = (n + 3) & ~3;                                                      // whole 4-byte blocks

    uint8_t now[sizeof(buf)];
    if (mem_read(0, now, n) == ESP_OK && memcmp(now, buf, n) == 0) {
        ESP_LOGI(TAG, "URL already stored: %s", url);
        return ESP_OK;                                   // saves EEPROM write cycles
    }

    esp_err_t err = mem_write(0, buf, n);
    if (err != ESP_OK) return err;

    if (mem_read(0, now, n) != ESP_OK || memcmp(now, buf, n) != 0) {
        ESP_LOGE(TAG, "read-back mismatch");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "wrote URL (%u bytes): %s", (unsigned)n, url);
    return ESP_OK;
}

void nfc_dump(int bytes)
{
    uint8_t buf[256];
    if (bytes > (int)sizeof(buf)) bytes = sizeof(buf);
    if (mem_read(0, buf, bytes) == ESP_OK) {
        ESP_LOG_BUFFER_HEX(TAG, buf, bytes);
    } else {
        ESP_LOGE(TAG, "read failed");
    }
}

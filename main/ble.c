// BLE peripheral with one custom GATT service. See docs/protocol.md for the byte formats.
//
// NimBLE runs its own "host" task. Every callback below (GAP events, characteristic
// reads/writes) runs in that task, so they must be quick: heavy work (display refresh,
// NFC write, flash save) is handed to the main loop through g_events.
#include "ble.h"

#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "app_config.h"
#include "app_events.h"
#include "epd.h"

static const char *TAG = "ble";

// UUIDs 7a1c00XX-5b3e-4c8e-9f2a-1d6e8b4c3a10 (NimBLE wants the bytes reversed)
#define INKTAP_UUID(xx) BLE_UUID128_INIT(0x10, 0x3a, 0x4c, 0x8b, 0x6e, 0x1d, 0x2a, 0x9f, \
                                         0x8e, 0x4c, 0x3e, 0x5b, xx, 0x00, 0x1c, 0x7a)
static const ble_uuid128_t UUID_SVC    = INKTAP_UUID(0x01);
static const ble_uuid128_t UUID_AUTH   = INKTAP_UUID(0x02);
static const ble_uuid128_t UUID_IMAGE  = INKTAP_UUID(0x03);
static const ble_uuid128_t UUID_URL    = INKTAP_UUID(0x04);
static const ble_uuid128_t UUID_STATUS = INKTAP_UUID(0x05);

enum { OP_START = 0x01, OP_DATA = 0x02, OP_END = 0x03 };

static uint16_t s_status_handle;
static uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static uint8_t  s_own_addr_type;
static bool     s_synced, s_open, s_authed, s_busy;
static char     s_token[PAIR_TOKEN_LEN * 2 + 1];
static char     s_url[NFC_URL_MAX + 1];
static uint8_t  s_status = ST_READY;

static uint8_t *s_img;                 // receive buffer (PSRAM, 12480 bytes)
static uint32_t s_img_crc, s_img_got;
static uint16_t s_img_seq;
static bool     s_img_active;

// Standard CRC-32 (same as zlib / the web page): reflected, poly 0xEDB88320.
static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFF;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320 & -(c & 1));
    }
    return ~c;
}

void ble_notify_status(uint8_t status)
{
    s_status = status;
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gatts_chr_updated(s_status_handle);   // sends a notification if the page subscribed
    }
}

// Returns false if the queue was full and the event was dropped (we never wait in the BLE task).
static bool post(app_event_type_t type)
{
    app_event_t ev = { .type = type };
    return xQueueSend(g_events, &ev, 0) == pdTRUE;
}

// Same length + every byte compared, so timing doesn't reveal how much of the token matched.
static bool token_ok(const uint8_t *buf, uint16_t len)
{
    size_t n = strlen(s_token);
    if (n == 0 || len != n) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < n; i++) diff |= buf[i] ^ (uint8_t)s_token[i];
    return diff == 0;
}

static int write_image(const uint8_t *b, uint16_t len)
{
    if (len < 1) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    switch (b[0]) {
    case OP_START: {
        if (s_busy) { ble_notify_status(ST_ERR_BUSY); return BLE_ATT_ERR_UNLIKELY; }
        if (len != 9) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        uint32_t total = b[1] | b[2] << 8 | b[3] << 16 | (uint32_t)b[4] << 24;
        if (total != EPD_FRAME_BYTES) { ble_notify_status(ST_ERR_LEN); return BLE_ATT_ERR_UNLIKELY; }
        s_img_crc = b[5] | b[6] << 8 | b[7] << 16 | (uint32_t)b[8] << 24;
        s_img_got = 0;
        s_img_seq = 0;
        s_img_active = true;
        ESP_LOGI(TAG, "image start, crc %08lx", (unsigned long)s_img_crc);
        return 0;
    }
    case OP_DATA: {
        if (!s_img_active || len < 4) return BLE_ATT_ERR_UNLIKELY;
        uint16_t seq = b[1] | b[2] << 8;
        uint16_t n = len - 3;
        if (seq != s_img_seq) {
            ESP_LOGW(TAG, "chunk %u, expected %u", seq, s_img_seq);
            s_img_active = false;
            ble_notify_status(ST_ERR_SEQ);
            return BLE_ATT_ERR_UNLIKELY;
        }
        if (s_img_got + n > EPD_FRAME_BYTES) {
            s_img_active = false;
            ble_notify_status(ST_ERR_LEN);
            return BLE_ATT_ERR_UNLIKELY;
        }
        memcpy(s_img + s_img_got, b + 3, n);
        s_img_got += n;
        s_img_seq++;
        return 0;
    }
    case OP_END: {
        if (!s_img_active) return BLE_ATT_ERR_UNLIKELY;
        s_img_active = false;
        if (s_img_got != EPD_FRAME_BYTES) { ble_notify_status(ST_ERR_LEN); return BLE_ATT_ERR_UNLIKELY; }
        uint32_t crc = crc32(s_img, EPD_FRAME_BYTES);
        if (crc != s_img_crc) {
            ESP_LOGW(TAG, "CRC mismatch: got %08lx", (unsigned long)crc);
            ble_notify_status(ST_ERR_CRC);
            return BLE_ATT_ERR_UNLIKELY;
        }
        ESP_LOGI(TAG, "image received OK (%u chunks)", s_img_seq);
        s_busy = true;                       // buffer belongs to main until ble_image_done()
        if (!post(EV_IMAGE_RECEIVED)) {      // main never hears about it -> would stay busy forever
            s_busy = false;
            ble_notify_status(ST_ERR_BUSY);
            return BLE_ATT_ERR_UNLIKELY;
        }
        return 0;
    }
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int access_cb(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    const ble_uuid_t *uuid = ctxt->chr->uuid;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (ble_uuid_cmp(uuid, &UUID_STATUS.u) == 0)
            return os_mbuf_append(ctxt->om, &s_status, 1) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
        if (ble_uuid_cmp(uuid, &UUID_URL.u) == 0) {
            if (!s_authed) return BLE_ATT_ERR_READ_NOT_PERMITTED;
            return os_mbuf_append(ctxt->om, s_url, strlen(s_url)) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
        }
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;

    // Copy the (possibly fragmented) write into a flat buffer.
    static uint8_t buf[260];
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &len) != 0)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;

    if (ble_uuid_cmp(uuid, &UUID_AUTH.u) == 0) {
        s_authed = s_open && token_ok(buf, len);
        ESP_LOGI(TAG, "token %s", s_authed ? "accepted" : "REJECTED");
        ble_notify_status(s_authed ? ST_READY : ST_ERR_AUTH);
        return s_authed ? 0 : BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }

    if (!s_authed) {                                   // everything below needs the token
        ble_notify_status(ST_ERR_AUTH);
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }

    if (ble_uuid_cmp(uuid, &UUID_IMAGE.u) == 0) return write_image(buf, len);

    if (ble_uuid_cmp(uuid, &UUID_URL.u) == 0) {
        if (len < 8 || len > NFC_URL_MAX || memcmp(buf, "http", 4) != 0) {
            ble_notify_status(ST_ERR_LEN);
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        app_event_t ev = { .type = EV_URL_RECEIVED };
        memcpy(ev.url, buf, len);
        ev.url[len] = 0;
        if (xQueueSend(g_events, &ev, 0) != pdTRUE) {
            ble_notify_status(ST_ERR_BUSY);
            return BLE_ATT_ERR_UNLIKELY;
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_SVC.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            { .uuid = &UUID_AUTH.u,   .access_cb = access_cb, .flags = BLE_GATT_CHR_F_WRITE },
            { .uuid = &UUID_IMAGE.u,  .access_cb = access_cb, .flags = BLE_GATT_CHR_F_WRITE },
            { .uuid = &UUID_URL.u,    .access_cb = access_cb, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE },
            { .uuid = &UUID_STATUS.u, .access_cb = access_cb, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
              .val_handle = &s_status_handle },
            { 0 },
        },
    },
    { 0 },
};

static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(void)
{
    if (!s_synced || !s_open || s_conn != BLE_HS_CONN_HANDLE_NONE) return;

    struct ble_hs_adv_fields adv = { 0 };
    adv.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    adv.uuids128 = &UUID_SVC;                 // the page filters on this UUID
    adv.num_uuids128 = 1;
    adv.uuids128_is_complete = 1;
    ble_gap_adv_set_fields(&adv);

    struct ble_hs_adv_fields rsp = { 0 };     // name goes in the scan response (adv packet is full)
    const char *name = ble_svc_gap_device_name();
    rsp.name = (uint8_t *)name;
    rsp.name_len = strlen(name);
    rsp.name_is_complete = 1;
    ble_gap_adv_rsp_set_fields(&rsp);

    struct ble_gap_adv_params p = { 0 };
    p.conn_mode = BLE_GAP_CONN_MODE_UND;
    p.disc_mode = BLE_GAP_DISC_MODE_GEN;
    int rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "adv start failed: %d", rc);
    else ESP_LOGI(TAG, "advertising as \"%s\"", name);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn = event->connect.conn_handle;
            s_authed = false;
            ESP_LOGI(TAG, "connected");
            post(EV_BLE_CONNECTED);
        } else {
            advertise();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected (reason 0x%x)", event->disconnect.reason);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_authed = false;
        s_img_active = false;
        post(EV_BLE_DISCONNECTED);
        advertise();                          // only if pairing is still open
        break;
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU %d", event->mtu.value);
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    }
    return 0;
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    s_synced = true;
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "stack reset, reason %d", reason);
    s_synced = false;
}

static void host_task(void *param)
{
    nimble_port_run();                        // returns only if the stack is stopped
    nimble_port_freertos_deinit();
}

void ble_init(void)
{
    s_img = heap_caps_malloc(EPD_FRAME_BYTES, MALLOC_CAP_SPIRAM);
    assert(s_img);

    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    // NimBLE functions return NimBLE codes (BLE_HS_E...), not esp_err_t, so no ESP_ERROR_CHECK here.
    int rc = ble_gatts_count_cfg(s_services);
    if (rc == 0) rc = ble_gatts_add_svcs(s_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "GATT table rejected, NimBLE rc=%d", rc);
        abort();
    }
    ble_svc_gap_device_name_set("InkTap");

    nimble_port_freertos_init(host_task);
}

void ble_pairing_open(const char *token)
{
    strncpy(s_token, token, sizeof(s_token) - 1);
    s_open = true;
    s_authed = false;
    advertise();
}

void ble_pairing_close(void)
{
    s_open = false;
    s_authed = false;
    memset(s_token, 0, sizeof(s_token));
    ble_gap_adv_stop();
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
    }
}

const uint8_t *ble_image_buffer(void) { return s_img; }

bool ble_is_authed(void) { return s_conn != BLE_HS_CONN_HANDLE_NONE && s_authed; }

void ble_image_done(uint8_t status)
{
    s_busy = false;
    ble_notify_status(status);
}

void ble_set_url(const char *url)
{
    strncpy(s_url, url, sizeof(s_url) - 1);
}

// BLE GATT service (NimBLE) for the web page. Protocol: docs/protocol.md
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Status codes notified on the status characteristic
enum {
    ST_READY        = 0x00,   // token accepted
    ST_IMAGE_SHOWN  = 0x01,
    ST_URL_SAVED    = 0x02,
    ST_ERR_AUTH     = 0x10,   // wrong / expired token, or write before auth
    ST_ERR_SEQ      = 0x11,   // chunk out of order
    ST_ERR_CRC      = 0x12,
    ST_ERR_LEN      = 0x13,
    ST_ERR_BUSY     = 0x14,   // previous image still being shown
    ST_ERR_NFC      = 0x15,
    ST_ERR_SAVE     = 0x16,
};

void ble_init(void);                          // start the stack (no advertising yet)
void ble_pairing_open(const char *token);     // advertise, accept this token
void ble_pairing_close(void);                 // stop advertising, disconnect, forget token

const uint8_t *ble_image_buffer(void);        // valid after EV_IMAGE_RECEIVED
void ble_image_done(uint8_t status);          // main finished with the buffer
void ble_set_url(const char *url);            // what a read of the url characteristic returns
void ble_notify_status(uint8_t status);
bool ble_is_authed(void);                     // a phone is connected AND sent the right token

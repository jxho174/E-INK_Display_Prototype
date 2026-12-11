// ST25DV16K dynamic NFC tag over I2C (SDA GPIO8, SCL GPIO9)
#pragma once

#include "esp_err.h"

#define NFC_URL_MAX 240   // keeps the NDEF record in "short record" format

esp_err_t nfc_init(void);                 // I2C bus + scan (logs every address that answers)
esp_err_t nfc_write_url(const char *url); // writes CC + NDEF URI record, skips if already identical
void      nfc_dump(int bytes);            // logs the first `bytes` of user memory as hex

// Settings that change between setups
#pragma once

// Web page the QR code opens. The pairing token is added as ?t=<token>.
// GitHub Pages of github.com/jxho174/E-INK_Display_Prototype, file web/index.html
#define PAIR_URL_BASE   "https://jxho174.github.io/E-INK_Display_Prototype/web/"

#define PAIR_WINDOW_MS  (2 * 60 * 1000)   // how long the QR / BLE pairing stays open
#define PAIR_TOKEN_LEN  16                // random bytes -> 32 hex characters in the QR

# InkTap BLE protocol (v1, 2026-12-12)

Firmware: `main/ble.c`. Client: `web/index.html` (Web Bluetooth). Don't change without agreement.

## Pairing window
- Long-press the card button (2 s) → firmware makes a 16-byte random token, shows a QR with
  `PAIR_URL_BASE?t=<32 hex chars>` and starts advertising (name "InkTap", service UUID below).
- Window closes after 2 min (extended 30 s at a time only while an *authenticated* phone is connected,
  never beyond 10 min in total), on any button press, or when the phone disconnects. Closing stops advertising, disconnects, and erases the token.
- Security level for now: one-time token only. HMAC-SHA256 challenge-response replaces it in milestone 7.

## GATT
Service `7a1c0001-5b3e-4c8e-9f2a-1d6e8b4c3a10`

| Characteristic | UUID ending | Props | Value |
|---|---|---|---|
| auth   | `0002` | write | token, 32 ASCII hex chars |
| image  | `0003` | write | see below |
| url    | `0004` | read, write | UTF-8 URL, 8–240 bytes, must start with `http` |
| status | `0005` | read, notify | 1 byte status code |

All UUIDs are `7a1c00XX-5b3e-4c8e-9f2a-1d6e8b4c3a10`. Before a correct auth write, every other
write fails with ATT error 0x05 (insufficient authentication) and status `0x10`.

## Image transfer (writes with response = per-chunk ACK)
Frame: 240 × 416, 1 bit/pixel, 1 = white, MSB = leftmost pixel, rows from the top → 12480 bytes.

| Op | Bytes | Meaning |
|---|---|---|
| START | `01` len:u32 LE crc:u32 LE | len must be 12480; crc = CRC-32 of the whole frame |
| DATA  | `02` seq:u16 LE payload (≤ 240 B) | seq starts at 0, +1 per chunk, no gaps |
| END   | `03` | firmware checks length + CRC, then saves and refreshes |

CRC-32 = zlib/IEEE (reflected, poly 0xEDB88320, init and final XOR 0xFFFFFFFF); "123456789" → `cbf43926`.
After END the client waits for status `0x01` (display refresh takes ~3 s).
Any error aborts the transfer; the client restarts with START. The old picture stays on screen.

## Status codes
| Code | Name | When |
|---|---|---|
| 0x00 | READY | token accepted |
| 0x01 | IMAGE_SHOWN | image saved to flash + displayed |
| 0x02 | URL_SAVED | link written to ST25DV + saved in NVS |
| 0x10 | ERR_AUTH | wrong/expired token, or write before auth |
| 0x11 | ERR_SEQ | chunk out of order |
| 0x12 | ERR_CRC | CRC mismatch |
| 0x13 | ERR_LEN | wrong length (image or URL) |
| 0x14 | ERR_BUSY | previous image still being processed |
| 0x15 | ERR_NFC | ST25DV write failed |
| 0x16 | ERR_SAVE | NVS save failed (image still shown) |

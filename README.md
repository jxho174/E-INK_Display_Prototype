# Tickey — NFC E-ink Smart Business Card

## 1. Overview
Tickey is a business card with a 3.7" e-ink screen and an NFC tag.

- The screen shows a picture of your choice. It keeps the picture with no power, like paper.
- Tapping a phone on the card opens your link (landing page, LinkedIn, …).
- Both the picture and the link are changed from a phone over Bluetooth Low Energy (BLE),
  using a web page. No app to install.

This repository holds the ESP32-S3 firmware (ESP-IDF, C) and the web page.
The project is a breadboard prototype and a learning project for ESP-IDF.

## 2. Objective
- Build a working smart card from scratch: own e-paper driver, own NFC record writer, own BLE protocol.
- Keep updates simple and safe: the card only accepts changes during a short, button-started
  pairing window protected by a one-time code.
- Later: battery and deep sleep, then a custom PCB and a 3D-printed case.
- Learn ESP-IDF and FreeRTOS properly along the way (notes in [`debug/note.md`](debug/note.md)).

## 3. Hardware and Software

### Hardware (prototype)
| Part | Details |
|---|---|
| MCU | ESP32-S3 N16R8 dev board (16 MB flash, 8 MB octal PSRAM) |
| Display | Good Display GDEQ037T31, 3.7", 240 × 416, black/white, UC8253 controller, on a DESPI-C02 adapter (SPI) |
| NFC | ST25DV16K dynamic tag board (I2C, NFC Type 5, 2 KB EEPROM) |
| Input | 1 push button (GPIO13 to GND) |
| Power | USB for now |

### Pin map
| Signal | ESP32-S3 | Connects to |
|---|---|---|
| SPI MOSI / SCLK / CS | GPIO11 / 12 / 10 | DESPI SDI / SCK / CS |
| Display D/C / RESET / BUSY | GPIO6 / 5 / 4 | DESPI D/C / RES / BUSY |
| I2C SDA / SCL | GPIO8 / 9 | ST25DV SDA / SCL |
| Button | GPIO13 | push button to GND (internal pull-up) |
| 3V3, GND | 3V3, GND | both boards |

### Software
| Part | Used |
|---|---|
| Firmware framework | ESP-IDF v6.1.1 (C), target `esp32s3` |
| Drivers | ESP-IDF `spi_master`, `i2c_master`, `gpio` |
| Bluetooth | NimBLE (GATT server) |
| Storage | NVS (picture + link survive a restart) |
| QR code | `espressif/qrcode` component |
| Web page | Plain HTML + JavaScript, Web Bluetooth, hosted on GitHub Pages |
| Editor | VS Code + ESP-IDF extension (macOS) |

## 4. Functions and Features

### How to use it
1. Hold the card button for **2 seconds**. The card shows a QR code.
2. Scan it and open the link in **Chrome** (Android or computer; iPhone has no Web Bluetooth).
3. Tap **Connect to card**.
4. Choose a photo (crop, brightness, contrast and dithering preview), then **Send to card**.
   Or type a new link and **Save link**.
5. Tap **Done**. The card goes back to its picture.

Web page: <https://jxho174.github.io/E-INK_Display_Prototype/web/> (only works with a code from the card).

### Features
| Feature | How it works |
|---|---|
| E-ink picture | 1-bit, 240 × 416 frame (12,480 bytes). Full refresh ~3 s, fast refresh for the QR screen |
| Tap-to-open link | NDEF URL record written to the ST25DV over I2C. Rewritten only when it changes (EEPROM wear) |
| Pairing window | Long press → random 128-bit one-time code in the QR, valid 2 minutes |
| Phone upload over BLE | Picture sent in 240-byte chunks with sequence numbers and a CRC-32 check |
| Saved settings | Picture and link stored in flash (NVS) and restored at boot |
| Responsive firmware | FreeRTOS tasks + one event queue: button, BLE and display don't block each other |

The BLE protocol is described in [`docs/protocol.md`](docs/protocol.md).

## 5. Milestones
| # | Milestone | Status |
|---|---|---|
| 1 | Hello world, 16 MB flash + PSRAM verified | ✅ Done |
| 2 | I2C scan finds the ST25DV | ✅ Done |
| 3 | Write an NDEF URL to the NFC tag | ✅ Done |
| 4 | Own e-paper driver from the datasheet | ✅ Done |
| 5 | FreeRTOS task structure | ✅ Done |
| 6 | BLE GATT service + web page for picture and link upload | 🧪 Working, in testing |
| 7 | Stronger pairing security (HMAC-SHA256 challenge-response) | ⏳ Planned |
| 8 | Battery, deep sleep + button wake, current measurement | ⏳ Planned |
| 9 | Custom PCB and 3D-printed case | ⏳ Planned |

## Repository layout
```
main/            firmware (main.c, epd.c display, nfc.c, ble.c, button.c, storage.c, qr_screen.c)
web/index.html   Web Bluetooth page (served by GitHub Pages)
docs/            BLE protocol spec
debug/           learning notes and write-ups of problems solved
scripts/         PC helper: image → C array
assets/          panel datasheet and vendor sample
```

## Build and flash
```bash
source ~/.espressif/tools/activate_idf_v6.1.1.sh
idf.py build
idf.py -p /dev/cu.usbmodem1101 flash monitor   # native USB port; Ctrl+] to exit
```

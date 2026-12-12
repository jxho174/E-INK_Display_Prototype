# NFC E-ink Smart Card "InkTap" — firmware (renamed from Tickey on 2026-12-12: name taken by a real product)

## What this project is
A smart business card:
- E-ink display shows a custom image, updated from a phone over **BLE** (Wi-Fi as fallback).
- An NFC tag holds a URL (landing page / LinkedIn) that opens when someone taps their phone.
- Later: battery (LiPo) + deep sleep, then a custom PCB and 3D-printed shell.

I am learning ESP-IDF with this project. Explain new concepts briefly when you introduce them,
build in small steps, and don't jump ahead of the current milestone.

## Hardware (breadboard prototype)
- MCU: **ESP32-S3 N16R8** dev board (16 MB flash, 8 MB octal PSRAM)
  - Flashed/monitored over the native USB port (USB-Serial/JTAG), `/dev/cu.usbmodem*` on macOS
- Display: e-paper panel on a **Good Display DESPI-C02** adapter (24-pin FPC, 3.3 V, SPI)
  - Panel: **GDEQ037T31** (confirmed 2026-12-05; FPC label P370020-MF1-A), 3.7", 240×416, black/white,
    controller **UC8253**. Datasheet + vendor Arduino sample in `assets/`.
    BUSY is **LOW = busy**. SPI mode 0, MSB first, max 10 MHz (we use 4 MHz). 4-wire SPI needs BS1 = L.
    Frame buffer = 240×416/8 = 12480 bytes. Reference circuit uses RESE = 0.47 Ω.
- NFC: **DIYMORE ST25DV16K** dynamic tag board (I2C, ISO 15693 / NFC Type 5, 2 KB EEPROM)
  - Expected I2C addresses: 0x2D, 0x53 (user memory), 0x57 (system memory)
- Buttons: button 1 on **GPIO13** → GND, internal pull-up, active low (wired 2026-12-12).
  Spare RTC-capable pins for buttons 2/3: GPIO14, GPIO21.
- No battery/charger yet — USB power only.

## Pin map
| Signal          | ESP32-S3 | Peripheral pin        |
|-----------------|----------|-----------------------|
| 3V3             | 3V3      | DESPI 3.3V, ST25DV VIN |
| GND             | GND      | both GND              |
| SPI MOSI        | GPIO11   | DESPI SDI             |
| SPI SCLK        | GPIO12   | DESPI SCK             |
| SPI CS          | GPIO10   | DESPI CS              |
| Display D/C     | GPIO6    | DESPI D/C             |
| Display RESET   | GPIO5    | DESPI RES             |
| Display BUSY    | GPIO4    | DESPI BUSY (input)    |
| I2C SDA         | GPIO8    | ST25DV SDA            |
| I2C SCL         | GPIO9    | ST25DV SCL            |
| NFC GPO (opt.)  | GPIO7    | ST25DV GPO (open-drain, needs pull-up) |
| Button 1        | GPIO13   | push button to GND (internal pull-up) |

Never use: GPIO35–37 (octal PSRAM), strapping pins 0/3/45/46, GPIO19/20 (USB).

## Toolchain
- **ESP-IDF v6.1.1** (C) at `~/.espressif/v6.1.1/esp-idf`, toolchain `xtensa-esp32s3-elf-gcc`
  (esp-15.2.0_20251204). VS Code ESP-IDF extension on macOS (MacBook Air M4). Target: `esp32s3`.
- Board option: "ESP32-S3 chip (via builtin USB-JTAG)".
- Do NOT use the `.devcontainer` — Docker on macOS can't pass USB through for flashing.
- menuconfig: flash size 16 MB, PSRAM enabled (Octal, 80 MHz),
  console output = USB Serial/JTAG Controller.
- Use ESP-IDF native drivers (i2c_master, spi_master, gpio), NimBLE for BLE, mbedtls for crypto.
- Current sdkconfig: `CONFIG_FREERTOS_HZ=100` (1 tick = 10 ms), main task stack 3584 bytes on CPU 0.

## Milestones (do in order)
1. Hello world, menuconfig verified (16 MB flash, ~8 MB PSRAM)
2. I2C scan — see ST25DV addresses
3. ST25DV: write an NDEF URL record over I2C
4. SPI e-paper: write own init/refresh driver from the panel's datasheet
5. FreeRTOS task structure (BLE / display / NFC don't block each other)
6. BLE GATT service (NimBLE) with a write characteristic for chunked image upload
7. NVS + pairing security (see below)
8. Deep sleep + button wake, measure current

### Current status (2026-12-12) — project restarted from scratch, user now "vibe-codes" (Claude writes)
- Old code (epd.c, img_kimono, img2epd.py, code-learn.md) was deleted when the project was recreated.
  New learning notes: `debug/note.md`. Template issues: `debug/set-target-cmake-presets.md`.
- M1 redone: sdkconfig has 16 MB flash, octal PSRAM 80 MHz, USB Serial/JTAG console. ST25DV now soldered.
- Active plan: `~/.claude/plans/i-had-form-the-virtual-kitten-of-e7a4cf3c-9ce5-4f03-b4ac-802400ec0d15.md`
  Long-press GPIO13 -> QR on e-ink -> phone opens Web Bluetooth page (GitHub Pages) -> upload photo /
  edit NFC URL. Security for now = one-time token in QR, 2-min window; HMAC later (milestone 7).
- Plan steps:
  [1] display driver — DONE 2026-12-12 (panel mirrors x, fixed in `epd.c` mirror_rows; framebuffer x=0 = left)
  [2] button — DONE 2026-12-12 (full refresh measured 2938 ms)
  [3] NFC write — DONE 2026-12-12 (scan finds 0x2d/0x53/0x57, URL written + read back; board has 10k pull-ups)
  [4] storage + QR — DONE 2026-12-12 (custom partitions.csv: nvs 64 KB, app 3 MB; fast refresh OK)
  [5]+[6] BLE + web page + image upload — written, firmware builds, NOT yet tested. NimBLE enabled in
      sdkconfig. PAIR_URL_BASE = https://jxho174.github.io/E-INK_Display_Prototype/web/
      (repo github.com/jxho174/E-INK_Display_Prototype, public; Pages from main / root; page = web/index.html).
      Page LIVE since 2026-12-12. Since 2026-12-12 this project folder IS that git repo (public, branch main,
      includes firmware, sdkconfig, assets/). Pushing main also updates the live page. gh is logged in as jxho174.
      Commit/push only when asked. build/, managed_components/, .cache/, sdkconfig.old are gitignored.
- Monitor/flash port = native USB `/dev/cu.usbmodem1101`. The board's COM/UART port
  (`/dev/cu.usbmodem5CF90297571`) only shows the ROM lines, app logs go to native USB. VS Code has two
  settings: `idf.port` AND `idf.monitorPort` in .vscode/settings.json.
- Claude test-builds with `idf.py -B <scratchpad>/build` so VS Code's `build/` isn't touched
  (python vs python3 venv path mismatch, see debug note).

## Design decisions
- NFC is only for the tap-to-open link. Display updates go over BLE, not NFC.
- Image protocol: 1-bit framebuffer sent in chunks (header, sequence number, payload, CRC, ACK).
  Spec lives in `docs/protocol.md` — don't change it without asking me.
- Pairing/security (later): ESP32 shows a QR with a one-time token on the e-ink only during
  pairing (button-triggered, short expiry); app does HMAC-SHA256 challenge-response before any
  write is accepted. Use standard mbedtls primitives only — no homemade crypto.
- Phone app comes later (Android; my test phone is a Redmi Note 12 4G with no NFC).
  Raspberry Pi 4B can act as a BLE test client (Python + bleak).

## Layout
```
main/main.c                 application code (home screen, NFC link from NVS, long press = QR pairing window)
main/app_config.h           PAIR_URL_BASE (placeholder until GitHub Pages exists), pairing window/token size
main/storage.c, storage.h    NVS namespace "card": keys img (12480 B blob), url
main/qr_screen.c, .h        espressif/qrcode (managed component) -> scaled QR in the framebuffer
partitions.csv              nvs 0x9000 64K, phy_init, factory app 3M
main/nfc.c, nfc.h            ST25DV16K over I2C: scan, write NDEF URL (CC E1 40 FF 00), hex dump
main/button.c, button.h      GPIO13 button task: debounce, short / long (2 s) events into a queue
main/epd.c, main/epd.h      e-paper driver (GDEQ037T31 / UC8253)
assets/                     panel datasheet (GDEQ037T31.pdf) + vendor Arduino sample (extracted)
main/CMakeLists.txt         component registration
sdkconfig                   board settings (set via menuconfig after the restart; sdkconfig.defaults not recreated yet)
docs/protocol.md            BLE protocol spec v1 (token auth, image chunks + CRC-32, URL, status codes)
debug/note.md               learning log of C / ESP-IDF concepts
web/index.html              Web Bluetooth page (connect, photo -> dithered 1-bit, upload, edit NFC link)
main/ble.c, ble.h           NimBLE GATT service (see docs/protocol.md)
main/app_events.h           g_events queue: button + BLE events -> main loop
debug/*.md                  write-ups of problems and how they were fixed
debug/code-learn.md         learning notes from the first attempt (copied from old my-tickey folder)
scripts/img2epd.py          PC tool: SVG/PNG -> 12480-byte C array (optional; the web page converts photos now)
assets/images/              source images for the card
.vscode/                    editor + ESP-IDF extension settings
```

## Commands
```bash
source ~/.espressif/tools/activate_idf_v6.1.1.sh   # load ESP-IDF in a plain terminal (EIM install; NOT esp-idf/export.sh)
idf.py build                                   # compile
idf.py -p /dev/cu.usbmodem1101 flash monitor   # flash + serial monitor (Ctrl+] to exit); check port with ls /dev/cu.usbmodem*
idf.py menuconfig                              # change sdkconfig settings
```

## Rules for you (Claude)
- Anything electrical (pins, voltages, power circuits): state assumptions and tell me to verify
  against the datasheet. Don't guess.
- Keep each change small and buildable; tell me how to test it on the hardware.
- I flash and observe the hardware myself — ask me for serial output rather than assuming success.
- Explain *why*, not just *what*.
- **Learning notes:** when explaining a new concept, add a section to `debug/note.md` in its
  existing style (numbered sections, tables, short code examples).
- **Debug notes:** when fixing a tooling or build problem, write a separate `debug/<topic>.md`
  covering symptoms, cause, fix and prevention.
- **IntelliSense:** `.vscode/c_cpp_properties.json` must point `compileCommands` at
  `${workspaceFolder}/build/compile_commands.json`. Don't regenerate it with
  "ESP-IDF: Add .vscode Configuration Folder". See `debug/intellisense-freertos-include-error.md`.

# Notes — ESP-IDF Learning (E-INK_Display_Prototype_1)

**Contents**
1. [Including FreeRTOS and SPI](#1-including-freertos-and-spi)
2. [Headers Come From Components](#2-headers-come-from-components)
3. [Declaring Components in CMakeLists.txt](#3-declaring-components-in-cmakeliststxt)
4. [Starting the SPI Bus](#4-starting-the-spi-bus)
5. [Talking to the E-paper: D/C, CS and BUSY](#5-talking-to-the-e-paper-dc-cs-and-busy)
6. [Button: Debounce, Tasks and Queues](#6-button-debounce-tasks-and-queues)
7. [I2C and the NFC Tag (NDEF)](#7-i2c-and-the-nfc-tag-ndef)
8. [Finding and Reading a Header (the workflow)](#8-finding-and-reading-a-header-the-workflow)

---

## 1. Including FreeRTOS and SPI
ESP-IDF has **no `SPI.h`**. That header is from Arduino. ESP-IDF uses its own driver headers.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"   // always the FIRST freertos header
#include "freertos/task.h"       // vTaskDelay, xTaskCreate
#include "driver/spi_master.h"   // SPI bus + devices (replaces Arduino's SPI.h)
```

| Header | Gives you | Used for |
|---|---|---|
| `<stdio.h>` | `printf` | Printing to the serial monitor |
| `"freertos/FreeRTOS.h"` | `TickType_t`, `pdMS_TO_TICKS` | Core RTOS types and macros |
| `"freertos/task.h"` | `vTaskDelay`, `xTaskCreate` | Creating and pausing tasks |
| `"driver/spi_master.h"` | `spi_bus_initialize`, `spi_bus_add_device` | SPI bus (e-paper, milestone 4) |

Rules to remember:
- `FreeRTOS.h` **before** `task.h`. `task.h` needs the types from `FreeRTOS.h`; wrong order → `#error`.
- `<...>` = standard C library header. `"..."` = ESP-IDF or project header.
- `#include ""` (empty) is an error. Delete unused include lines.

---

## 2. Headers Come From Components
A **component** is a folder of ESP-IDF code (a driver or library). Each header belongs to one.

| Header | Component | File on disk |
|---|---|---|
| `freertos/task.h` | `freertos` | `~/.espressif/v6.1.1/esp-idf/components/freertos/…` |
| `driver/spi_master.h` | `esp_driver_spi` | `~/.espressif/v6.1.1/esp-idf/components/esp_driver_spi/include/driver/spi_master.h` |
| `driver/gpio.h` | `esp_driver_gpio` | `~/.espressif/v6.1.1/esp-idf/components/esp_driver_gpio/include/driver/gpio.h` |

Tip: not sure which function a header has? Open the file on disk and read it.

---

## 3. Declaring Components in CMakeLists.txt
Tell the build that `main` uses the SPI driver, in `main/CMakeLists.txt`:

```cmake
idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_spi)
```

- Builds without it today ("Minimal build - OFF" lets `main` see every component), but declaring it
  keeps the build correct if minimal build is turned on later.
- `PRIV_REQUIRES` = only `main`'s `.c` files use it, not its public headers.
- Add more with spaces: `PRIV_REQUIRES esp_driver_spi esp_driver_gpio`
  (GPIO is needed for the e-paper D/C, RES, BUSY pins).
- `freertos` never needs to be listed — it's always available.

---

## 4. Starting the SPI Bus
Step 1 of the e-paper driver: switch on the SPI hardware and give it pins. (No display involved yet.)

```c
spi_bus_config_t bus = {
    .mosi_io_num = 11,      // data out to display
    .miso_io_num = -1,      // -1 = not used (display never answers)
    .sclk_io_num = 12,      // clock
    .quadwp_io_num = -1,    // quad-SPI only
    .quadhd_io_num = -1,
    .max_transfer_sz = 240 * 416 / 8,   // one frame = 12480 bytes
};
ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
```

| Item | Why |
|---|---|
| `spi_bus_config_t` / `spi_bus_initialize` | Declared in `spi_common.h` (included for you by `spi_master.h`) |
| `.field = value` | "Designated initializer": set fields by name; fields you skip become 0 |
| `-1` for a pin | Tells the driver that line is not connected |
| `max_transfer_sz` | Default is 4092 bytes with DMA; a full frame is bigger, so raise it |
| `SPI2_HOST` | SPI0/1 are busy talking to the flash + PSRAM. SPI2 is the free one |
| `SPI_DMA_CH_AUTO` | DMA = hardware copies the buffer to SPI without the CPU; driver picks the channel |
| `ESP_ERROR_CHECK(...)` | If the call doesn't return `ESP_OK`, print the error and reboot. Good for setup code |
| `&bus` | Pass the struct's address (a pointer), so the function reads it without copying |

- Bus vs device: the **bus** = shared wires (MOSI, SCLK). A **device** = one chip on the bus, with its own
  CS pin and speed. Next step: `spi_bus_add_device()` in `spi_master.h` (CS = GPIO10, 4 MHz, mode 0).
- Expected log: `I (...) main: SPI bus ready (MOSI=11, SCLK=12)`

---

## 5. Talking to the E-paper: D/C, CS and BUSY
Code: `main/epd.c`. The bus setup from section 4 moved into `epd_hw_init()`.

| Pin | Who drives it | Meaning |
|---|---|---|
| CS (10) | SPI driver (`spics_io_num`) | Low = "this message is for you" |
| D/C (6) | Our code, before each send | 0 = the byte is a **command**, 1 = it's **data** |
| RES (5) | Our code | Pulse low 20 ms = reset the panel's chip |
| BUSY (4) | Panel → ESP32 | **Low = still working**. Wait until high before the next command |

```c
cmd(0x50); data(0x97);   // command 0x50 "VCOM/data interval", its parameter 0x97
```

Refresh sequence (from the vendor sample): reset → `0x04` power on → wait BUSY → `0x10` old frame →
`0x13` new frame → `0x12` refresh → wait BUSY (~1.5–3 s) → `0x02` power off → `0x07 0xA5` deep sleep.

- The ESP32 sends `pixel bytes` with **DMA**, which can only read internal RAM → buffers come from
  `heap_caps_malloc(size, MALLOC_CAP_DMA)`, not PSRAM.
- Waiting uses `vTaskDelay(1)` in a loop instead of an empty `while`, so other tasks keep running.

---

## 6. Button: Debounce, Tasks and Queues
Code: `main/button.c`.

| Idea | What it means here |
|---|---|
| Pull-up | `GPIO_PULLUP_ENABLE` holds GPIO13 at 1; pressing connects it to GND → 0 ("active low") |
| Bounce | Metal contacts flicker 0/1 for a few ms. Only accept a change that lasts 30 ms |
| Task | `xTaskCreate(fn, "button", 2048, NULL, 5, NULL)` = a separate loop with its own 2 KB stack, priority 5 |
| Queue | `xQueueSend` (button task) → `xQueueReceive` (main) passes events safely between tasks |
| `portMAX_DELAY` | Wait forever; the task sleeps (uses no CPU) until something arrives |

```c
QueueHandle_t q = button_start();
button_event_t ev;
xQueueReceive(q, &ev, portMAX_DELAY);   // BUTTON_SHORT or BUTTON_LONG
```
Why a queue: later the display task, BLE and NFC also send work around. Each task only waits on its own
queue, so a 2 s display refresh never makes the button miss a press.

---

## 7. I2C and the NFC Tag (NDEF)
Code: `main/nfc.c`. I2C = 2 wires (SDA data, SCL clock), many chips share them, each has an **address**.

| Address | ST25DV part |
|---|---|
| 0x53 | User memory (2 KB EEPROM) — the link goes here |
| 0x57 | System memory (settings, passwords) |
| 0x2D | Dynamic registers (live status) |

```c
uint8_t a[2] = { addr >> 8, addr & 0xFF };            // memory address, high byte first
i2c_master_transmit_receive(dev, a, 2, buf, len, 50); // "go to addr, then read len bytes"
```

What a phone expects in the memory (NDEF = NFC Data Exchange Format):
```
E1 40 FF 00   03 11   D1 01 0D 55 02 "example.com/"   FE
 CC (header)  TLV     record header  ^prefix 02 = "https://www."   end
```
- EEPROM writes take ~5 ms; the chip ignores I2C meanwhile, so we **poll** until it answers (ACK polling).
- We read first and skip the write if nothing changed: EEPROM cells wear out after many writes.

---

## 8. Finding and Reading a Header (the workflow)
Nobody memorises APIs. Every driver in this project was written with the same loop:

```
what I need  →  which component  →  docs page + example  →  header  →  my code
"read a pin"    esp_driver_gpio     generic_gpio example     gpio.h      button.c
```

### Where to look, in this order
| # | Source | Where | Answers |
|---|---|---|---|
| 1 | ESP-IDF Programming Guide → API Reference | docs.espressif.com/projects/esp-idf (pick **v6.1.1** + **ESP32-S3** top-left) | What the driver does, how to use it, in what order |
| 2 | Official examples | `~/.espressif/v6.1.1/esp-idf/examples/` | Working code to copy the pattern from |
| 3 | The header itself | `…/components/<component>/include/…` (Cmd+click the function in VS Code) | Exact function names, arguments, return values |
| 4 | Chip / part datasheets | ESP32-S3 datasheet + Technical Reference Manual; `assets/GDEQ037T31.pdf`; ST25DV datasheet | Pins, timings, register/command bytes (the hardware side) |

Where our files came from:
| File | Built from |
|---|---|
| `button.c` | `examples/peripherals/gpio/generic_gpio` + `driver/gpio.h` |
| `epd.c` | `spi_master.h` + panel datasheet + vendor Arduino sample in `assets/` (command bytes) |
| `nfc.c` | `driver/i2c_master.h` + ST25DV datasheet (addresses, NDEF layout) |
| `ble.c` | `examples/bluetooth/nimble/bleprph` (peripheral = waits for a phone) |

### How to read a header: `gpio_config` from `driver/gpio.h`
```c
typedef struct {
    uint64_t pin_bit_mask;      /*!< each bit maps to a GPIO */
    gpio_mode_t mode;           /*!< input/output mode       */
    gpio_pullup_t pull_up_en;   /*!< GPIO pull-up            */
    ...
} gpio_config_t;

/**
 * @brief  Configure GPIO's Mode, pull-up, PullDown, IntrType
 * @param  pGPIOConfig Pointer to GPIO configure struct
 * @note   This function always overwrite all the current IO configurations
 * @return ESP_OK success / ESP_ERR_INVALID_ARG Parameter error
 */
esp_err_t gpio_config(const gpio_config_t *pGPIOConfig);
```
| Part | Read it as | Became in `button.c` |
|---|---|---|
| `@brief` | what it does | "set up a pin" |
| `const gpio_config_t *` | "give me the address of a filled-in struct" | `gpio_config(&cfg)` |
| struct fields + `/*!< */` | the settings you can choose | `.pin_bit_mask = 1ULL << 13` |
| field type `gpio_mode_t` | an enum: Cmd+click it to see allowed values | `GPIO_MODE_INPUT` |
| `@return` | how to check it worked | `ESP_ERROR_CHECK(...)` |
| `@note` | traps | all settings overwritten, so fill every field you care about |

Rule of thumb: **read the `@brief` + `@param` + `@return` of one function, find the same call in an
example, then write one line.** Repeat. That is what "coding it" actually looks like.


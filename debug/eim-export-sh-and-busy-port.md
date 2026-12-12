# `idf.py: command not found` (EIM install) and "port is busy" when flashing

Date: 2026-12-05

## Problem 1: `export.sh` does not load ESP-IDF

### Symptoms
```
source ~/.espressif/v6.1.1/esp-idf/export.sh
ERROR: ESP-IDF Python virtual environment
"/Users/junxi/.espressif/python_env/idf6.1_py3.15_env/bin/python" not found.
...
command not found: idf.py
```

### Cause
ESP-IDF was installed with **EIM** (ESP-IDF Installation Manager). EIM puts the Python venv in
`~/.espressif/tools/python/v6.1.1/venv`. The classic `export.sh` looks in `~/.espressif/python_env/...`,
which is the place the old `install.sh` used. Nothing is there, so it gives up.

### Fix
Use EIM's activate script:
```bash
source ~/.espressif/tools/activate_idf_v6.1.1.sh
```

### Prevention
- In a new terminal, always use the activate script above. Do not use `export.sh`.
- Do **not** run `install.sh` to "fix" it. That makes a second venv that EIM doesn't know about.
- The VS Code extension already uses the EIM setup, so this only matters in plain terminals and scripts.

## Problem 2: "port is busy" when flashing

### Symptoms
```
A fatal error occurred: Could not open /dev/cu.usbmodem1101, the port is busy or doesn't exist.
([Errno 35] Could not exclusively lock port ...)
```

### Cause
An `idf.py monitor` (`esp_idf_monitor`) was still running in another terminal. A serial port can only
be opened by one program at a time, and esptool needs the port to itself to flash.

### Fix
Close the other monitor with **Ctrl+]**. To find what is holding the port:
```bash
lsof /dev/cu.usbmodem*
```

### Prevention
- Leave the monitor with Ctrl+] before you flash. Or use `idf.py flash monitor`, which runs both in the same window.
- `scripts/milestone1.sh` checks the port before flashing and stops with a clear message if it's busy.

## Problem 3: "No serial data received" after the port was freed

### Symptoms
```
Connecting......................................
A fatal error occurred: Failed to connect to ESP32-S3: No serial data received.
```
The port was free (`lsof` showed nothing) and the USB device was the native port
("USB JTAG_serial debug unit", Espressif). It failed again on retry.

### Cause
Not confirmed. The USB-Serial/JTAG link seemed stuck after the monitor was closed, so esptool's
automatic reset into download mode never reached the chip. Nothing had been written to the chip.

### Fix
**Unplug the USB cable and plug it back in**, then flash again. That fixed it. You don't need the
BOOT/RST buttons.

### Prevention
- If flashing fails with "No serial data received", replug the cable first.
- If replugging doesn't help: hold BOOT, press and release RST, release BOOT, then flash
  (manual download mode).

# "Set Espressif Device Target" fails (both USB-JTAG and ESP-PROG)

## Symptoms
- VS Code: *ESP-IDF: Set Espressif Device Target* → esp32s3 → "ESP32-S3 chip (via builtin USB-JTAG)"
  or "(via ESP-PROG)" → both fail.
- `build/log/idf_py_stderr_output_*`:
  ```
  ERROR: [Errno 2] No such file or directory: '.../build/default/sdkconfig'
  CMake Error ... Failed to run kconfgen
  ```
- The cmake command line ends with `--preset default`.

## Cause
The new-project template created a `CMakePresets.json`. Its `default` preset puts the build in
`build/default/` and the sdkconfig in `build/default/sdkconfig`. The extension also passes `-B build`,
so CMake builds in `build/` while kconfgen tries to write `build/default/sdkconfig`. That folder is never
created → kconfgen crashes → configure fails.

It had nothing to do with USB-JTAG vs ESP-PROG. That choice only picks the **OpenOCD debug config**
(the debugger probe), not the build. ESP-PROG is a separate FTDI debug board we don't own → always pick
"via builtin USB-JTAG".

The second attempt also fell back to target `esp32`, because the template's root `sdkconfig` said `esp32`.

## Fix
```bash
mv CMakePresets.json CMakePresets.json.disabled   # project uses the classic sdkconfig in the project root
mv sdkconfig sdkconfig.template-esp32             # template default (esp32, 2 MB) - not needed
rm -rf build
idf.py set-target esp32s3                          # → CONFIG_IDF_TARGET="esp32s3"
```
Also changed `.vscode/settings.json` port from `/dev/tty.usbmodem…` to `/dev/cu.usbmodem…`
(on macOS `tty.*` waits for a carrier-detect signal and can hang; `cu.*` is the right one for flashing).

## Prevention
- After creating a project from a template, delete/rename `CMakePresets.json` unless you want presets.
- If set-target fails, read `build/log/idf_py_stderr_output_*`: the real error is there, not in the popup.
- Set target **before** changing menuconfig: set-target throws away the sdkconfig.

## Follow-up: SDK Configuration editor fails after the fix
Extension log (`~/.vscode/extensions/espressif.esp-idf-extension-*/esp_idf_vsc_ext.log`):
```
'.../venv/bin/python3' is currently active in the environment while the project was configured
with '.../venv/bin/python'. Run 'idf.py fullclean' to start again.
```
**Cause:** `build/` was configured from a plain terminal (`activate_idf_v6.1.1.sh` → `python`), but VS Code
uses `python3`. Both are the same venv, but idf.py compares the path text and refuses.
**Fix:** delete `build/` (= `idf.py fullclean`) and configure again from the same place you'll keep using.
`sdkconfig` stays, so the target stays esp32s3.
**Prevention:** don't mix terminal and VS Code builds in one `build/` folder. If you must, run
`idf.py fullclean` when switching.

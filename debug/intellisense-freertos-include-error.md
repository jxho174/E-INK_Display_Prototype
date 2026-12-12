# IntelliSense error: `cannot open source file "mach-o/getsect.h"`

## Symptoms

In VS Code, `main/main.c` shows a red squiggle on:

```c
#include "freertos/FreeRTOS.h"
```

with these IntelliSense errors:

- `#include errors detected. Consider updating your compile_commands.json or includePath.`
- `cannot open source file "mach-o/getsect.h" (dependency of "freertos/FreeRTOS.h")`

`idf.py build` still works. Only the editor is affected.

## Cause

IntelliSense was using the Mac's compiler instead of the ESP32-S3 toolchain. In `.vscode/c_cpp_properties.json`:

1. `"compileCommands": "${config:idf.buildPath}/compile_commands.json"`: `idf.buildPath` is not set in `.vscode/settings.json`, so the path pointed at nothing and IntelliSense never read `build/compile_commands.json`.
2. `"compilerPath": ""` with `"intelliSenseMode": "gcc-x86"`: with no compiler named, IntelliSense used the Mac's compiler, which defines `__APPLE__`. Some ESP-IDF headers then take their Mac-host branch, which includes `mach-o/getsect.h`. That header isn't available to IntelliSense here, so the include chain breaks.

## Fix

Change three lines in `.vscode/c_cpp_properties.json`:

| Line | Before | After |
|---|---|---|
| 5 | `"compilerPath": "",` | `"compilerPath": "/Users/junxi/.espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc",` |
| 6 | `"compileCommands": "${config:idf.buildPath}/compile_commands.json",` | `"compileCommands": "${workspaceFolder}/build/compile_commands.json",` |
| 7 | `"intelliSenseMode": "gcc-x86",` | *(delete this line)* |

The working file:

```json
{
  "configurations": [
    {
      "name": "ESP-IDF",
      "compilerPath": "/Users/junxi/.espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc",
      "compileCommands": "${workspaceFolder}/build/compile_commands.json",
      "includePath": [
        "${workspaceFolder}/**"
      ],
      "browse": {
        "path": [
          "${workspaceFolder}"
        ],
        "limitSymbolsToIncludedHeaders": true
      }
    }
  ],
  "version": 4
}
```

Then open the Command Palette (Cmd+Shift+P) and run **C/C++: Reset IntelliSense Database**, or reload the window.

## Keeping the error from coming back

- **Build at least once.** `idf.py build` creates `build/compile_commands.json`. On a fresh clone or after deleting `build/`, the error returns until you build again.
- **Don't regenerate the config.** The ESP-IDF command **"ESP-IDF: Add .vscode Configuration Folder"** rewrites `c_cpp_properties.json` with the broken template. If you run it, apply the fix again.
- **New projects:** the ESP-IDF template probably writes the same broken settings. After creating a project, change the `compileCommands` line to `${workspaceFolder}/build/compile_commands.json`, or copy this project's `c_cpp_properties.json` into it. This is the line that matters most: once it's correct, IntelliSense reads the compiler for each file from `compile_commands.json`.
- **Toolchain updates:** `compilerPath` contains the version folder `esp-15.2.0_20251204`. If an ESP-IDF update changes that folder, update the path or delete the `compilerPath` line. With `compileCommands` correct, it should still work after a rebuild.

## Quick check

1. Does `build/compile_commands.json` exist? If not, run `idf.py build`.
2. Does `compileCommands` point to `${workspaceFolder}/build/compile_commands.json`?
3. Does `compilerPath` point to a file that exists (or has the line been removed)?
4. Reset the IntelliSense database or reload the window.

# Monitor shows only the ROM lines, then nothing

## Symptoms
- Monitor log stops at `entry 0x403c88f4`: no `I (..) boot:` lines, no app logs.
- The program still runs (e-paper refreshes), button "doesn't work" because no log is visible.
- Port in the monitor command: `/dev/cu.usbmodem5CF90297571`.

## Cause
The dev board has two USB-C connectors. The long serial-number port is the **USB-to-UART chip (COM)**.
The console is set to **USB Serial/JTAG** (native USB), so only the boot ROM prints on the COM port;
the bootloader and app print on the native port `/dev/cu.usbmodem1101`.
VS Code kept the old port in `idf.monitorPort` (separate from `idf.port`).

## Fix
- Cable in the native USB connector; `ls /dev/cu.usbmodem*` shows `/dev/cu.usbmodem1101`.
- `.vscode/settings.json`: both `idf.port` and `idf.monitorPort` = `/dev/cu.usbmodem1101`.

## Prevention
- If logs stop after `entry 0x...`, check the port name first.
- Use `cu.*` not `tty.*` on macOS.

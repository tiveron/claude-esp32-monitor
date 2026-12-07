# Troubleshooting

[← Back to README](../../README.md) · [Português](../pt-BR/troubleshooting.md)

Open the Serial Monitor at **115200** baud for most problems: the firmware logs Wi-Fi, flash writes, OTA and RAM in Portuguese.

## Building and flashing

| Symptom | What to check |
| --- | --- |
| Screen stays black | **PSRAM** must be **OPI PSRAM** |
| Compile errors in LVGL | Use lvgl **8.4.0**, not 9.x |
| "Sketch too big" | Partition Scheme **16M Flash (3MB APP/9.9MB FATFS)** |
| No COM port appears | Use a data cable; on Windows install the CH340 driver; unplug and replug to see which port appears |
| Files changed back after you edited or pulled them | Close the Arduino IDE before replacing sketch files: the IDE saves open tabs and can overwrite them |

## Wi-Fi

| Symptom | What to check |
| --- | --- |
| Board shows "Configurar o Wi-Fi" | No saved network, or the saved one did not answer. See [Wi-Fi](wifi.md) |
| Setup network `Claude-Monitor-0000` is invisible, or Wi-Fi never starts | Not enough internal RAM for the Wi-Fi driver. Look for `FALHA ao iniciar o Wi-Fi` and `RAM interna livre` in the serial log. Do not enlarge LVGL buffers. See [Display diagnostics](display-diagnostics.md#internal-ram-and-wi-fi) |
| Phone does not open the setup page, not even `192.168.4.1` | Turn off mobile data, accept "use this network anyway", open `http://192.168.4.1` in Chrome with `http://`. Brave and HTTPS-only modes do not work (Brave also needs the local network permission). Set Private DNS to Automatic. See [Wi-Fi](wifi.md#if-the-page-does-not-open-on-android) |
| My network is not listed | The board only sees 2.4 GHz networks |

## Screen

| Symptom | What to check |
| --- | --- |
| Snow / noise on the screen | Test `http://claude-monitor.local/tela?pclk=12`. If a value fixes it, set `LCD_PCLK_HZ`. If noise lines up with `Estado gravado na flash` in the log, it is a flash write. See [Display diagnostics](display-diagnostics.md) |
| Animations feel slow | Check `/tela` for frames per second. Full-screen redraws are limited by PSRAM bandwidth on this board |
| Screen is dark | It may be in screensaver or off: touch it. Check brightness in Settings |

## Data on the board

| Symptom | What to check |
| --- | --- |
| Board never updates | Open `http://claude-monitor.local/usage` (or the IP) **from the machine where Claude Code runs**. Check the address used by the installer, `~/.claude-monitor/board.json` and the firewall |
| Installer says it did not find `claude-monitor.local` | Is the board on the same network? If the name never works, use `--board http://<board-ip>` (the IP is in Settings) |
| New collector features do not show up (WSL) | Run `git pull` **in the clone inside WSL** that the settings point to, not in a Windows copy. See [Collector](collector.md#claude-code-in-wsl-the-authors-setup-verified) |
| Percentages do not show | Needs a Pro/Max subscription and at least one response in the session. The unofficial usage endpoint may have changed |
| Usage tab says "Coletando dados" | History builds up over time while sessions run. Wait, or check `~/.claude-monitor/history.json` |
| Two PCs appear as one | They have the same name. Use `--name` with different names |
| Board answers 401 | `MONITOR_TOKEN` differs between `secrets.h` and the environment where Claude Code runs |
| Corner badge is yellow | No reading for 15 minutes. Normal if Claude Code is closed |

## OTA

| Symptom | What to check |
| --- | --- |
| Network port does not appear in the IDE | Same network? Wait a minute after boot and reopen the Port menu. You can use the browser at `http://<board-ip>/update` instead |
| "No response from device" or "Authentication Failed" | Windows Firewall blocking `espota.exe` (allow on private networks) or wrong password (see Settings) |
| Browser upload rejected | Use `claude_monitor.ino.bin`, not `.bootloader`, `.partitions` or `.merged` |
| Settings shows "A última atualização não iniciou" | The new version failed and the board rolled back. Check the serial log, fix, flash again |

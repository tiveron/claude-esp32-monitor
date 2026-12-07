# Display diagnostics

[← Back to README](../../README.md) · [Português](../pt-BR/display-diagnostics.md)

## Why the screen can show "snow"

The ESP32-4848S040 uses an RGB panel with no memory of its own: the ESP32-S3 streams every frame from **PSRAM** to the panel continuously, through a small "bounce buffer" in internal RAM. Two things can starve that stream and show up as noise or "snow" on the screen:

1. **PSRAM bandwidth.** Panel refresh, LVGL drawing and Wi-Fi all share the PSRAM bus. A higher pixel clock (PCLK) means more bandwidth for the panel and less for everything else.
2. **Flash writes.** Writing to flash disables PSRAM access for a few milliseconds. See [Espressif's LCD FAQ](https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/lcd.html).

## What the firmware does

- **PCLK at 12 MHz** (`LCD_PCLK_HZ` in `claude_monitor.ino`), with a 20-line bounce buffer. At 16 MHz the snow still appeared; at 12 MHz it disappeared in testing with `/tela?pclk=12` (December 7, 2026). That gives about **45 frames per second** on the panel.
- LVGL refreshes every 22 ms, matching the panel. Drawing faster would only waste PSRAM bandwidth.
- The board only saves its state to flash when the limits change (at most every 10 minutes, and at most once per hour without changes).
- During every flash write (state, settings, Wi-Fi, OTA), PCLK drops to **6 MHz** (`LCD_PCLK_SAVE_HZ`) to give the bounce buffer slack. Each save prints `Estado gravado na flash (N ms)` on the Serial Monitor.
- Tab slides use snapshots: the outgoing tab is copied from the screen, the incoming tab is drawn once into an image, and only the two images move (`TAB_SNAPSHOT` in `ui.cpp`).

Full-screen animation at 60 fps is not realistic on this board: redrawing the whole 480x480 panel from PSRAM took 80 to 90 ms per frame in measurements. Small animations (mascot, pulsing dots) run at close to the panel rate.

## The `/tela` page

Open **`http://claude-monitor.local/tela`** (or `http://<board-ip>/tela`). It is plain text, in Portuguese, with:

- firmware version, current and default pixel clock, approximate panel frame rate;
- bounce buffer lines, LVGL buffer size and LVGL refresh period;
- free internal RAM (now, minimum since boot, largest block) and free PSRAM;
- Wi-Fi signal and uptime;
- frames per second and milliseconds per frame over the last 30 seconds.

After each animation the Serial Monitor also prints `Tela: N quadros/s, M ms por quadro`.

### Testing a different pixel clock without flashing

`http://claude-monitor.local/tela?pclk=14` changes the pixel clock live (8 to 26 MHz) until the next restart.

- If the snow disappears at 12 or 14 MHz, the cause is PSRAM bandwidth: set that value in `LCD_PCLK_HZ` and flash.
- If it stays the same, the cause is something else: flash writes (they appear on the Serial Monitor) or the panel signal.
- Below about 12 MHz the panel refreshes fewer than 45 times per second and may flicker.

## Internal RAM and Wi-Fi

Internal RAM is tight: the Wi-Fi driver, the bounce buffer and the LVGL draw buffer all need it. Lessons from development:

- With two 40-line LVGL buffers, Wi-Fi failed to start: the board opened setup as `Claude-Monitor-0000` and the network was invisible. The firmware now uses **one 40-line buffer** and starts Wi-Fi **before** the display.
- LVGL objects use internal RAM only while at least 80 KB stays free; after that they go to PSRAM (`lv_mem_split.c`, `LVM_KEEP_INTERNAL`).
- The Serial Monitor prints free internal RAM at each boot step (`RAM interna livre ...`) and `FALHA ao iniciar o Wi-Fi` if there was not enough.

If you change buffer sizes in `lvgl_v8_port.h` or `lv_conf.h`, check `/tela` and the serial log for free internal RAM.

# Firmware: build, flash and OTA

[← Back to README](../../README.md) · [Português](../pt-BR/firmware.md)

You flash over USB once. After that, updates go over Wi-Fi (OTA).

## 1. Install the Arduino IDE and the ESP32 core

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) (the steps below follow IDE 2.x menus).
2. Install the **esp32 by Espressif Systems** core from *Tools > Board > Boards Manager*. Tested with **3.3.13**.

## 2. Install the libraries

In *Tools > Manage Libraries*, install exactly these versions:

| Library | Version |
| --- | --- |
| ESP32_Display_Panel | 2.0.0 |
| ESP32_IO_Expander | 2.0.0 (dependency) |
| esp-lib-utils | 0.2.3 (dependency; 0.3.x was not tested) |
| lvgl | **8.4.0** (do not use 9.x) |
| ArduinoJson | 7.4.3 |

The sketch folder already contains the `lv_conf.h` and `esp_panel_*_conf.h` files it needs, so you do not have to edit anything inside the libraries.

## 3. Open the sketch

Open `firmware/claude_monitor/claude_monitor.ino`.

### `secrets.h` (optional)

Wi-Fi is configured from your phone, so you do **not** need `secrets.h` to get started. Create it only if you want one of these options: copy `secrets.example.h` to `secrets.h` in the same folder and uncomment what you need.

| Define | What it does |
| --- | --- |
| `WIFI_SSID` / `WIFI_PASSWORD` | Fallback network, used only while no network has been saved from the screen |
| `MONITOR_TOKEN` | Board only accepts `POST /usage` with the `X-Monitor-Token` header set to this value (set the same `MONITOR_TOKEN` environment variable where Claude Code runs) |
| `BUZZER_PIN` | GPIO of an optional passive buzzer |
| `OTA_PASSWORD` | Your own OTA password. Without it the board creates a random one on first boot |

`secrets.h` is in `.gitignore`.

## 4. Board options

In *Tools*:

| Option | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| Flash Mode | QIO 80MHz |
| PSRAM | **OPI PSRAM** (without it there is no frame buffer and the screen stays black) |
| Partition Scheme | **16M Flash (3MB APP/9.9MB FATFS)** (the firmware is about 1.6 MB; this scheme has two app slots, needed for OTA) |
| USB CDC On Boot | Disabled |

Do not choose a "Huge APP" scheme: it has no second app slot, so OTA stops working.

## 5. First flash over USB

1. Pick the board's COM port in *Tools > Port*. To find it, unplug and replug the board and see which port appears.
2. Click **Upload**. Compiling takes a while the first time.
3. Open the Serial Monitor at **115200** baud to follow the boot. The first line is `Claude Monitor <version> (compilado em <date>)`.
4. With no saved network, the screen shows **"Configurar o Wi-Fi"** with a QR code. Continue in [Wi-Fi and settings](wifi.md).

Once connected, the board shows its IP and answers as **`claude-monitor.local`** (mDNS). Open `http://claude-monitor.local/` to see the firmware version, or `/usage` for the last JSON received.

## Updating over the network (OTA)

After the first USB flash, new versions can go over Wi-Fi. The partition scheme has two 3 MB app slots: the new version is written to the free slot while the current one keeps running, and only takes over after a restart.

### Password

On first boot the board creates an update password and stores it. See it in gear > **"Sobre e atualização"** > password ("toque para ver", tap to reveal). To use your own, set `OTA_PASSWORD` in `secrets.h`. Without the right password the board refuses the update.

![Update in progress on the board](../img/ota-tela.png)

### From the Arduino IDE (simplest)

1. With the board on Wi-Fi, open *Tools > Port*. Under "Network ports" you will see **`claude-monitor at 192.168.x.x`**. If it does not appear, wait a minute or reopen the IDE.
2. Select it and click **Upload** as usual. The IDE asks for the password once.
3. The board shows "Atualizando o firmware" with a percentage, then "Atualizado!", and restarts. It takes less than a minute.
4. The first time, Windows may ask whether `espota.exe` can use the network: allow it on **private networks** (the board connects back to the PC to fetch the file).

### From the browser

1. In the IDE: *Sketch > Export Compiled Binary*. Files go to `build/esp32.esp32.esp32s3/` inside the sketch folder. Use **`claude_monitor.ino.bin`**, not `.bootloader.bin`, `.partitions.bin` or `.merged.bin` (the board rejects those).
2. Open `http://claude-monitor.local/update` (or `http://<board-ip>/update`), choose the file, type the password and click **"Atualizar"**.
3. The page and the screen show progress. After the restart, the page shows the version and build date that came back, so you can confirm the new one is running.

![Update page](../img/ota-pagina.png)

### If something goes wrong

- If the transfer drops halfway, nothing changes: the current version keeps running.
- If the new version crashes, restarts on its own or cannot connect to Wi-Fi within **3 minutes**, the board rolls back to the previous one and Settings shows "A última atualização não iniciou" (the last update did not start).
- The new version is only confirmed after it connects to Wi-Fi and stays up for **30 seconds**.
- USB flashing always works as a fallback.

### Checking the version

Settings shows the version (`FW_VERSION` at the top of the `.ino`) and the build date and time, which change on every build.

## Next step

[Connect the board to Wi-Fi →](wifi.md)

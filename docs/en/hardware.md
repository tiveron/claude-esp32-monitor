# Hardware and assembly

[← Back to README](../../README.md) · [Português](../pt-BR/hardware.md)

## What you need

| Item | Notes |
| --- | --- |
| **ESP32-4848S040** board | Sold as "ESP32-4848S040", "4-inch 480x480 ESP32-S3 smart display" and similar names. Get the variant with **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM) and capacitive touch. |
| USB cable | A **data** cable, not a charge-only one. Check which connector your unit has (not verified for every revision). |
| A computer | Windows, macOS or Linux with the Arduino IDE for the first flash. |
| 2.4 GHz Wi-Fi | The ESP32-S3 does not support 5 GHz. |
| Optional: passive buzzer | The board has no buzzer. See [Optional buzzer](#optional-buzzer). |
| Optional: stand or case | Anything that holds a 4" square panel. Not covered by this project. |

## Board specifications

| Item | Detail |
| --- | --- |
| Module | ESP32-S3-N16R8: 16 MB flash, 8 MB PSRAM (OPI) |
| Display | 4" 480x480 IPS, ST7701 controller, 16-bit RGB interface |
| Touch | GT911 capacitive, I2C (SDA 19 / SCL 45) |
| Backlight | GPIO 38 (PWM, LEDC channel 0) |
| USB | CH340 USB-to-serial converter (shows up as a COM port) |
| Button used | **BOOT** (GPIO 0): hold 5 s while running to forget the saved Wi-Fi |
| Library profile | `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3` from ESP32_Display_Panel |

The profile is for the same family of boards in Espressif's library. The unit used during development had no label on the back, so the exact revision is unknown. If yours is a different revision, run the hardware test first (below).

## Assembly

There is nothing to solder or wire: display, touch and ESP32-S3 are on the same board.

1. Take the board out of the packaging and remove the protective film from the screen if you want.
2. Connect it to your computer with the USB cable. The board is powered by USB.
3. On Windows, if no new COM port appears, install the CH340 driver from the chip maker (WCH). Unplug and plug the board again and see which port appears.
4. Place the board on a stand or in a case. Keep the USB cable connected: the board needs constant power. Any 5 V USB charger works after the first flash, since later updates go over Wi-Fi. (Power draw was not measured.)

## Checking the board (hardware test)

`firmware/hardware_test/` is a small sketch from the ESP32_Display_Panel examples, with no LVGL. It is the quickest way to confirm the profile matches your board.

1. Set up the Arduino IDE as in [Firmware](firmware.md#1-install-the-arduino-ide-and-the-esp32-core) (same core, libraries and board options).
2. Open `firmware/hardware_test/hardware_test.ino` and upload it.
3. The screen should show color bars, and the Serial Monitor (115200 baud) prints touch coordinates when you touch the screen.

If the screen stays black, check that **PSRAM** is set to **OPI PSRAM**. If colors or touch are wrong, your board may need a different profile in `esp_panel_board_supported_conf.h` (not tested by the author).

## Optional buzzer

The board does not come with a buzzer. If you connect a **passive** buzzer to a free GPIO, the board beeps when Claude asks for permission or a long task finishes:

1. Wire the buzzer between the GPIO and GND.
2. In `firmware/claude_monitor/secrets.h` (copy of `secrets.example.h`), set `#define BUZZER_PIN <gpio>`.

The example value `40` in `secrets.example.h` has **not been verified** as free on every revision; check your board's pinout before using it. This option was not tested on hardware by the author.

## Next step

[Flash the firmware →](firmware.md)

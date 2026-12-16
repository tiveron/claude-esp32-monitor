# Claude Monitor for ESP32

**English** · [Português (Brasil)](README.pt-BR.md)

A desk display that shows your **Claude Code** usage in real time: how much of the 5-hour and weekly limits you have used, when each limit resets, which sessions are running, how many subagents they have, and whether any session is waiting for your approval.

It runs on an **ESP32-4848S040** board (ESP32-S3 with a 4" 480x480 touch screen) and needs no service running on your PC: Claude Code itself pushes the data to the board over your local network.

> Personal, unofficial project. Not affiliated with or endorsed by Anthropic.
> The on-screen interface is in Brazilian Portuguese.

<p align="center">
  <img src="docs/img/painel-visao-geral.png" alt="Overview tab" width="300">
  <img src="docs/img/detalhes-execucao.png" alt="Session details screen" width="300">
</p>
<p align="center">
  <img src="docs/img/consumo-semana.png" alt="Usage tab, week view" width="300">
  <img src="docs/img/maquinas-execucoes.png" alt="Runs tab grouped by machine" width="300">
</p>

## Features

- **Overview**: 5-hour and weekly limit bars with countdown to reset, totals (runs, machines, pending approvals) and cards for active sessions.
- **Runs**: every session grouped by machine, with project, model, subagents and elapsed time. Tap a card for a detailed view (context window, tokens, cache, estimated cost, last tool, repo/PR and more).
- **Usage ("Consumo")**: estimated cost for today and the last 7 days, plus charts of the 5-hour limit peak per day and per hour.
- **Alerts**: blinking frame when Claude asks for permission or a long task finishes; context and limit warnings at 85% (orange) and 95% (red).
- **Animated robot mascot** that reflects what Claude is doing (idle, working, waiting for you, worried).
- **Screensaver** with a sleeping robot and a clock, then backlight off.
- **Several machines** (up to 6 slots) reporting to the same board.
- **GPT (OpenAI Codex CLI)** sessions and ChatGPT subscription limits next to Claude.
- **Settings screen**: brightness, screensaver timing, Wi-Fi, firmware version and update password.
- **Wi-Fi setup from your phone** (the board opens its own network with a QR code), no credentials in the firmware.
- **Over-the-air updates** from the Arduino IDE or the browser, with automatic rollback.

See [Features](docs/en/features.md) for screenshots and details.

## How it works

```
Claude Code ── statusLine ─────────────────┐
            ── hooks (session events) ─────┼──> collector/relay.mjs ──POST /usage──> ESP32 (port 80)
                                           │         │
                                           │         └─ state in ~/.claude-monitor/state.json (+ history.json)
                                           └─ account usage: api.anthropic.com/api/oauth/usage (every 5 min)
```

Claude Code runs `collector/relay.mjs` from its **statusLine** and **hooks**. The relay keeps a small state file, builds the screen data as JSON and sends it to the board. The board stores the last JSON in flash, gets the time via NTP and runs the countdowns on its own. More in [Architecture and protocol](docs/en/architecture.md).

## Quick start

1. **Get the hardware**: an ESP32-4848S040 board and a USB data cable. No wiring needed. → [Hardware and assembly](docs/en/hardware.md)
2. **Flash the firmware** with the Arduino IDE (esp32 core 3.3.13, lvgl **8.4.0**, PSRAM **OPI**, 16 MB flash, partition *16M Flash (3MB APP)*). → [Firmware: build, flash and OTA](docs/en/firmware.md)
3. **Connect the board to Wi-Fi** by scanning the QR code it shows with your phone. → [Wi-Fi and settings](docs/en/wifi.md)
4. **Hook up Claude Code** on each computer where it runs (Node.js 18+, nothing to `npm install`):
   ```bash
   node <repo>/collector/install-claude-settings.mjs
   ```
   → [Connecting Claude Code (collector)](docs/en/collector.md)
5. Open a Claude Code session and send a message. The board updates within seconds.

## Documentation

| Page | What it covers |
| --- | --- |
| [Features](docs/en/features.md) | Every screen and what it shows |
| [Hardware and assembly](docs/en/hardware.md) | Board, specs, what to buy, first power-on, optional buzzer |
| [Firmware: build, flash and OTA](docs/en/firmware.md) | Arduino IDE setup, first flash over USB, updates over the network |
| [Wi-Fi and settings](docs/en/wifi.md) | Captive portal setup, changing networks, the settings screen |
| [Connecting Claude Code (collector)](docs/en/collector.md) | Installer, WSL vs Windows, multiple machines, account usage |
| [GPT (OpenAI Codex CLI)](docs/en/codex.md) | Codex sessions and ChatGPT subscription limits on the same board |
| [Display diagnostics](docs/en/display-diagnostics.md) | The `/tela` page, pixel clock and screen "snow" |
| [Troubleshooting](docs/en/troubleshooting.md) | Common problems and fixes |
| [Architecture and protocol](docs/en/architecture.md) | Components, data flow, the `/usage` JSON, HTTP endpoints |
| [Contributing](docs/en/contributing.md) | Repo layout, tests, simulator, conventions |
| [Limitations](docs/en/limitations.md) | What the monitor cannot know or do |

Security model and what is exposed on your network: [SECURITY.md](SECURITY.md).

Component READMEs (Portuguese, more technical): [firmware](firmware/claude_monitor/README.md) · [collector](collector/README.md).

## Repository layout

| Folder | Contents |
| --- | --- |
| `firmware/claude_monitor/` | The display sketch (Arduino + LVGL 8.4) |
| `firmware/hardware_test/` | Screen and touch test without LVGL |
| `firmware/tools/` | Font generators and a desktop simulator of the UI |
| `collector/` | Node.js scripts that connect Claude Code to the board |
| `docs/` | This documentation and images |

## License

To be decided (MIT is being considered). There is no `LICENSE` file yet. Third-party parts keep their own licenses, see [Credits](#credits).

## Credits

- `lvgl_v8_port.*`, `lv_conf.h`, `esp_panel_*_conf.h` and the hardware test come from the [ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel) examples (Espressif, Apache 2.0; see `firmware/hardware_test/LICENSE-Espressif.txt`).
- [Inter](https://rsms.me/inter/) font, SIL Open Font License.
- [Lucide](https://lucide.dev) icons, ISC license.

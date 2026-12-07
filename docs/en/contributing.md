# Contributing

[← Back to README](../../README.md) · [Português](../pt-BR/contributing.md)

This is a personal project, but issues and pull requests are welcome. The code, comments and on-screen text are in Brazilian Portuguese; documentation is in English and Portuguese.

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/claude_monitor/` | The display sketch. See its [README](../../firmware/claude_monitor/README.md) for internals |
| `firmware/hardware_test/` | Screen and touch test without LVGL |
| `firmware/tools/gen_font.py` | Generates the Inter fonts with accents (`font_ui_*.c`) |
| `firmware/tools/gen_icon_font.py` | Generates the Lucide icon fonts (`font_icon_*.c`) from `lucide.ttf` in the `lucide-static` npm package |
| `firmware/tools/sim/` | Desktop simulator of the UI and tests for machine merging |
| `collector/` | Node.js collector. See its [README](../../collector/README.md) |
| `docs/` | Documentation (`en/`, `pt-BR/`) and images (`img/`) |

## Testing without the board

### Collector tests

```bash
cd collector
node --test test/*.test.mjs
```

### Browser preview

```bash
cd collector
node server.mjs            # legacy service on port 8787
node test/simulate.mjs     # in another terminal: sample data
```

Open `http://localhost:8787/` for the preview, or `http://localhost:8787/?demo` for sample data without the service.

### UI simulator (Linux or WSL)

```bash
sh firmware/tools/sim/build.sh         # builds ui.cpp with LVGL 8.4 and writes screenshots to out/*.ppm
sh firmware/tools/sim/build.sh bench   # measures the cost of each animation with 20- and 40-line buffers
```

The first run clones LVGL v8.4.0 into `firmware/tools/sim/lvgl`. It also builds and runs `merge_test.cpp` (machine merging). If you change `lv_conf.h`, delete `firmware/tools/sim/build/liblvgl.a` to rebuild LVGL. Needs `gcc`, `g++` and `git`.

## Checklist for firmware changes

- Compile in the Arduino IDE with the exact versions in [Firmware](firmware.md). The IDE generates prototypes for the `.ino`, which can break code that compiles elsewhere (for example, template parameters named like Arduino macros).
- Bump `FW_VERSION` at the top of `claude_monitor.ino` (format `YYYY.MM.DD.N`).
- Watch internal RAM: check `/tela` or the serial log after the change. See [Display diagnostics](display-diagnostics.md#internal-ram-and-wi-fi).
- Any flash write must go through `flash_write` (it lowers the pixel clock during the write).
- Keep the JSON under 8 KB and add new fields only when present, so older boards and collectors keep working.
- If the screen changes, update the screenshots in `docs/img/` (the simulator can produce them).

## Checklist for collector changes

- Node.js 18+ only, no dependencies.
- The relay must never block or break Claude Code: network errors are ignored and timeouts stay short.
- Never send tokens or conversation text to the board.
- Run `node --test test/*.test.mjs`.

## Documentation

When you change behavior, update both `docs/en/` and `docs/pt-BR/` (same file names in each folder) and the two READMEs.

## License

To be decided (MIT is being considered). There is no `LICENSE` file yet.

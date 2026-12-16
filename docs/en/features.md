# Features

[← Back to README](../../README.md) · [Português](../pt-BR/features.md)

The interface on the board is in Brazilian Portuguese. Names in quotes below are the labels you see on screen.

Navigate between the three tabs ("Visão geral", "Execuções", "Consumo") by tapping the bottom menu or swiping left and right. The gear icon in the top-right corner opens the settings.

## Overview ("Visão geral")

![Overview tab](../img/painel-visao-geral.png)

- **5-hour and weekly limit bars** with the percentage used and a countdown to each reset. The countdown runs on the board using NTP time, so it keeps ticking between updates.
- **Counters**: runs ("Execuções"), active machines ("Máquinas") and pending approvals ("Pendente").
- **Session cards** for active sessions. A working session has a pulsing dot; when it stops, the card glows green (red if it ended with an error).
- **Approval banner** when a session is asking for permission.
- **Freshness badge** in the corner with the time of the last reading. It turns yellow after 15 minutes without news.

Limits are account-wide, so they include usage from the Claude app and claude.ai (see [account usage](collector.md#account-usage-unofficial-endpoint)). The 5-hour and weekly limits only show for Pro/Max subscriptions, and only after the first response in a session.

## Runs ("Execuções")

![Runs tab grouped by machine](../img/maquinas-execucoes.png)

- Sessions grouped by machine. Each group has a colored header with the machine name and session count.
- Each card shows project, model, number of subagents and elapsed time. The list scrolls with your finger.
- A session that already answered but still has background shells or subagents running shows as **"Em 2º plano"** (in background), not idle.
- A machine that stops sending data for 5 minutes is shown as **offline** (its sessions leave the screen) and disappears after 30 minutes.

![Runs tab with an offline machine](../img/maquinas-offline.png)

## Session details

![Session details](../img/detalhes-execucao.png)

Tap a session card (in Overview or Runs) to open its details:

- context window: percentage, tokens in use and window size;
- pending approval message;
- model with effort level and extended thinking;
- active subagents by type, last tool used and how long ago;
- tokens of the last response, cache reads and hit rate;
- estimated cost, session time and API time;
- lines added and removed, number of prompts and tool calls;
- permission mode, repository and PR, worktree, Claude Code version.

The screen scrolls; the **‹** button or a swipe to the right goes back. Fields without data are hidden. If the session leaves the list while open, the screen keeps the last data and shows "Saiu da lista" (left the list).

## Usage ("Consumo")

<p>
  <img src="../img/consumo-semana.png" alt="Usage, week" width="300">
  <img src="../img/consumo-hoje.png" alt="Usage, today" width="300">
</p>

- Estimated cost for today and for the last 7 days.
- **"Semana"** (week): the daily peak of the 5-hour limit over the last 7 days. The dashed line is the 85% warning threshold; bars above it are red; today is highlighted.
- **"Hoje"** (today): the 5-hour limit hour by hour.
- The current weekly limit is shown at the bottom.

History is kept on the PC in `~/.claude-monitor/history.json` (8 days). Until there is data, the tab shows "Coletando dados" (collecting data).

![Usage tab while collecting data](../img/consumo-coletando.png)

The cost comes from Claude Code at API list prices. With a subscription it is only an **estimate**, not your bill.

## Alerts and warnings

<p>
  <img src="../img/aviso-limite-5h.png" alt="5-hour limit warning" width="300">
  <img src="../img/aviso-urgente.png" alt="Urgent warning" width="300">
</p>

- **Permission request**: the screen border blinks yellow and stays lit until the approval is gone.
- **Long task finished** (more than 2 minutes): the border blinks green.
- **Context and limit warnings**: when a session's context or the 5-hour/weekly limit passes **85%**, the bar turns orange, the border blinks twice and a banner appears on the Overview for 60 seconds (tap to dismiss). Above **95%** everything turns red. After that only discreet indicators remain: colored bar and percentage, a "contexto NN%" chip on the session card and the worried mascot. It only warns again if the level goes up.
- Optional beep if you add a buzzer (see [Hardware](hardware.md#optional-buzzer)).

![Context warning in session details](../img/aviso-contexto-detalhe.png)

Thresholds are constants at the top of `firmware/claude_monitor/ui.cpp`: `WARN_CTX_PCT`, `CRIT_CTX_PCT`, `WARN_LIMIT_PCT`, `CRIT_LIMIT_PCT`, `WARN_BANNER_S`.

## Mascot

![Mascot states](../img/mascote-estados.gif)

An animated robot drawn with LVGL objects only. It reflects the overall state, with priority waiting > working > idle:

| Idle | Working | Waiting for you | Worried |
| --- | --- | --- | --- |
| ![](../img/mascote-ocioso.png) | ![](../img/mascote-trabalhando.png) | ![](../img/mascote-esperando.png) | ![](../img/mascote-preocupado.png) |

"Worried" (eyebrows, sweat drop, colored eyes and antenna) appears together with context and limit warnings. When there are no sessions, a big version of the robot fills the Overview.

## Screensaver

![Screensaver](../img/protetor-de-tela.png)

After 5 minutes (adjustable) with no touch and nothing happening, the screen dims to 12% and shows the robot sleeping with a clock that moves every minute. After 30 more minutes the backlight turns off.

"Nothing happening" means: no session working, in background or waiting for you, no pending approval, no warning banner or alert frame on screen.

- Touch wakes the screen. That first touch does not press anything underneath.
- A session starting to work, an approval request, a long task finishing or a limit/context warning wake it automatically.
- Entering and leaving the screensaver does not write to flash.

## Several machines

<p>
  <img src="../img/maquinas-visao-geral.png" alt="Overview with two machines" width="300">
</p>

Each computer running Claude Code sends its state with a name. Each card on the Overview shows a colored tag with the machine name at the right end of its second line, even when there is only one (long names end in "..."). Runs and Pending add up all machines; limits are account-wide (newest reading wins) and the Usage tab adds costs across machines.

The board keeps up to **6 slots** (each computer takes one for Claude and another for GPT if it uses Codex) and shows up to **10 sessions**. One more machine takes the slot of the one that has been silent the longest. Setup in [Connecting Claude Code](collector.md#several-machines).

## GPT (Codex)

OpenAI Codex CLI sessions can show up too, with a **GPT** tag and the ChatGPT subscription limits in place of the counters row. See [GPT](codex.md).

## Settings

![Settings](../img/configuracoes.png)

Tap the gear in the top-right corner: brightness, screensaver time, screen-off time, turn off the screen now, current Wi-Fi (network, signal, IP), change network, firmware version, uptime and the OTA update password. Details in [Wi-Fi and settings](wifi.md#settings-screen).

## Over-the-air updates

![Update in progress on the board](../img/ota-tela.png)

After the first USB flash, new versions go over the network, from the Arduino IDE or the browser. If a new version fails to start or cannot connect to Wi-Fi, the board rolls back to the previous one. See [Firmware](firmware.md#updating-over-the-network-ota).

## Browser preview

![Browser preview](../img/preview-navegador.png)

`collector/public/preview.html` renders an approximation of the screen in a browser, useful for testing without the board. See [Contributing](contributing.md#testing-without-the-board).

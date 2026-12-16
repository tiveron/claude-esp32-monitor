# Limitations

[← Back to README](../../README.md) · [Português](../pt-BR/limitations.md)

## What the monitor can see

- **Only Claude Code sessions** on machines where the collector is installed. Usage in the Claude app, claude.ai or other tools only shows up in the limit percentages, and only through the unofficial endpoint.
- **GPT** shows only OpenAI Codex CLI sessions and Codex limits, not ChatGPT's own message limits (see [GPT](codex.md)). The idle-time limit reading uses an undocumented ChatGPT endpoint.
- **Limits require Pro or Max** and arrive after the first response in a session.
- **Cost is an estimate** at API list prices (`cost.total_cost_usd` from Claude Code). With a subscription it is not your bill.
- Claude Code does not report the git branch outside worktrees, the conversation text, or per-subagent token usage, so the board cannot show them.
- Without news from Claude Code for 30 minutes, sessions are considered ended and disappear.

## Unofficial account usage

The account-wide usage comes from `api.anthropic.com/api/oauth/usage`, an **undocumented endpoint** used by Claude Code's `/usage` command. It can change or stop working at any time without notice. This project is not affiliated with Anthropic.

## Board and display

- Full-screen animations cannot reach 60 fps: the panel runs at about 45 fps at 12 MHz, and full redraws from PSRAM take 80 to 90 ms. Tab slides use snapshots to stay smooth.
- Internal RAM is tight; larger LVGL buffers can keep Wi-Fi from starting.
- A little noise can appear during an OTA transfer; it goes away after the restart.
- Wi-Fi is 2.4 GHz only.
- The interface is in Brazilian Portuguese only.

## Several machines

- Up to **6 slots** (machine + Claude or GPT) and **10 sessions** on screen.
- Two machines with the same name are merged into one.
- Only the last JSON is saved in flash: after a power cycle, other machines reappear on their next send.

## Setup

- Android often does not open the captive portal by itself; you may need to open `http://192.168.4.1` manually (see [Wi-Fi](wifi.md#if-the-page-does-not-open-on-android)).
- If you already have a custom statusLine, the installer keeps yours, so the monitor only gets data from hooks (no context percentage, no limits from the statusLine, and no account usage query, since that runs from the statusLine).
- Claude Code settings point at the collector folder by path: moving it requires running the installer again.
- Tested by the author on Windows with Claude Code in WSL. Native Windows, macOS and Linux are expected to work but are not verified.

## Not done

- **Automatic updates from GitHub releases**: the board could check for new versions by itself, but with a private repository this would need a GitHub token on the board or public binaries.
- **License**: to be decided.

# Connecting Claude Code (collector)

[← Back to README](../../README.md) · [Português](../pt-BR/collector.md)

The "collector" is a set of Node.js scripts in `collector/`. Claude Code runs `relay.mjs` from its statusLine and hooks; the relay sends the screen data to the board. There is **no service to keep running** on your PC.

## Requirements

- **Claude Code** installed and logged in, on the machine (or WSL distro) where you use it.
- **Node.js 18 or newer** available in that same environment. No `npm install` is needed.
- The board reachable on port 80 from that machine (same local network).
- For the 5-hour and weekly limits: a **Pro or Max** subscription.

## Install

Clone the repository (or copy the `collector/` folder) **in the same environment where Claude Code runs**, then:

```bash
node <repo>/collector/install-claude-settings.mjs
```

The installer:

- adds a statusLine and hooks to `~/.claude/settings.json` without removing what is already there;
- backs the file up first (`settings.json.bak-<date>`);
- can be run again without duplicating anything;
- keeps your existing statusLine if you already have one, and warns you (the hooks are still added; see [Limitations](limitations.md));
- checks whether the board answers right now (it still installs if not).

Then open a Claude Code session and send a message. The limits only arrive after the first response.

### Options

| Command | What it does |
| --- | --- |
| `install-claude-settings.mjs` | Sends to `http://claude-monitor.local` (default) |
| `--board http://<board-ip>` | Uses the IP directly, if the `.local` name does not work on your network. The IP is shown in the board's settings |
| `--name "Home PC"` | Name of this computer on the board (see [Several machines](#several-machines)) |
| `--name ""` | Goes back to the computer's hostname |
| `--remove` | Removes the monitor's statusLine and hooks |
| `--url http://<pc>:8787` | Legacy mode with `server.mjs` (not used by the current firmware) |

### What gets installed

- **statusLine**: `node <repo>/collector/relay.mjs statusline <board>`, with `refreshInterval: 60` (runs at least every 60 s while a session is open). It prints a short line in your terminal, such as `Opus · ctx 8% · 5h 24% (reset 18:47) · sem 41%`.
- **Hooks** (`async: true`, 10 s timeout) for `SessionStart`, `SessionEnd`, `UserPromptSubmit`, `PostToolUse`, `PostToolUseFailure`, `PermissionRequest`, `PermissionDenied`, `Notification`, `SubagentStart`, `SubagentStop`, `Stop`, `StopFailure`: `node <repo>/collector/relay.mjs hook <board>`.

The hooks are asynchronous and the statusLine has a short timeout, so if the board is off Claude Code keeps working normally. The hooks never approve or deny anything.

Because the settings point at the scripts **by path**, do not move or delete the folder you installed from. If you move it, run the installer again from the new place.

## WSL vs Windows

### Claude Code in WSL (the author's setup, verified)

- Run the installer **inside WSL**, with the Node.js installed in WSL.
- Linux in WSL usually does not resolve `.local` names. The relay asks Windows (`powershell.exe`) for the board's IP and caches it in `~/.claude-monitor/board.json`. If the board stops answering, it looks the name up again (at most every 2 minutes).
- Keep a **git clone inside WSL** (for example `~/workspace/claude-esp32-monitor`) and install from it. When the collector changes in the repository, run `git pull` **in that clone**: the settings point to it, not to any copy on the Windows side. The relay is started fresh on each call, so the new code is used from the next statusLine or hook call; if something looks stale, restart the Claude Code session.

### Claude Code on Windows (native)

- Run the installer from PowerShell or cmd with Node.js for Windows in `PATH`.
- Windows resolves `claude-monitor.local` natively.
- If the account usage token is not found on Windows, the relay also tries to read it from the default WSL distro.
- **Not verified** end to end by the author.

### macOS and Linux

Should work the same way (Node.js 18+, `.local` resolved by the system). **Not verified.**

## Several machines

Nothing is tied to one PC. On every machine on the same network that runs Claude Code, clone the repository and run the same installer. Each machine sends its own state with a name, and the board merges them (up to 6 slots; each machine's GPT uses a separate one).

The name is, in order of priority:

1. the `CLAUDE_MONITOR_NAME` environment variable;
2. the name saved by `--name` in `~/.claude-monitor/config.json`;
3. the computer's hostname without the domain (in WSL, that is the Windows name).

Names are cut to 20 characters. A new `--name` applies from the next send; no need to restart Claude Code. **Use a different name on each machine**: two computers with the same name become one machine on the board.

```bash
node <repo>/collector/install-claude-settings.mjs --name "Home PC"
```

## Account usage (unofficial endpoint)

Besides the `rate_limits` that the statusLine receives, the relay queries **`https://api.anthropic.com/api/oauth/usage`** at most every 5 minutes while a session is open. It is the endpoint the `/usage` command in Claude Code uses, and it makes the percentages include usage in the Claude app and on claude.ai.

> **Warning: this endpoint is not documented or supported by Anthropic.** It can change or stop working at any time. If it fails, the board still gets the limits from the statusLine (Claude Code usage only).

The token is read from Claude Code's local login (`~/.claude/.credentials.json`, or the `CLAUDE_CODE_OAUTH_TOKEN` variable) on every query, used only for that request, and never saved or sent to the board. If the login has expired, open `claude` once to refresh it.

## GPT (Codex CLI)

To show OpenAI Codex CLI sessions too, run `install-codex-hooks.mjs`. See [GPT](codex.md).

## Files on your PC

| File | Contents |
| --- | --- |
| `~/.claude-monitor/state.json` | Current state of sessions and limits |
| `~/.claude-monitor/history.json` | Hourly history for the Usage tab (8 days). Delete it to restart the charts |
| `~/.claude-monitor/board.json` | Cached board IP |
| `~/.claude-monitor/config.json` | Machine name set by `--name` |
| `~/.claude-monitor/codex-state.json` | Codex (GPT) sessions and limits |

## Environment variables

| Variable | Default | Use |
| --- | --- | --- |
| `CLAUDE_MONITOR_BOARD` | `http://claude-monitor.local` | Board address when not given on the command line. `off` disables sending |
| `CLAUDE_MONITOR_NAME` | hostname | Machine name shown on the board |
| `CLAUDE_MONITOR_DIR` | `~/.claude-monitor` | Where state and history are kept |
| `USAGE_EVERY_S` | `300` | Seconds between account usage queries |
| `CODEX_USAGE_EVERY_S` | `300` | Seconds between ChatGPT usage queries in Codex mode. `0` turns the unofficial endpoint off |
| `CODEX_HOME` | `~/.codex` | Codex folder (login and `hooks.json`) |
| `MONITOR_TOKEN` | empty | Sent as `X-Monitor-Token`; must match `MONITOR_TOKEN` in the board's `secrets.h` |
| `CLAUDE_CODE_OAUTH_TOKEN` | empty | Token for the usage endpoint instead of the credentials file |
| `CLAUDE_CREDENTIALS` | `~/.claude/.credentials.json` | Alternative path to the credentials file |

## Uninstall

```bash
node <repo>/collector/install-claude-settings.mjs --remove
```

Then delete `~/.claude-monitor/` if you want to remove the local state too.

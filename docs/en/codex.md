# GPT (OpenAI Codex CLI)

[← Back to README](../../README.md) · [Português](../pt-BR/codex.md)

The board can also show **OpenAI Codex CLI** sessions and the usage of your ChatGPT subscription (Plus, Pro, Business) next to Claude.

![Overview with GPT](../img/gpt-visao-geral.png)

- **Overview:** once any machine sends GPT data, the counters row gives way to a **GPT** row with the 5-hour and weekly limits, each with a bar and when it resets. Over 85% the bar turns orange, over 95% red. If the reading is older than 15 minutes, it shows its age instead of the reset time.
- **Session cards:** Codex sessions use the same cards, with the model (for example "GPT-5.2 Codex") and a **GPT** tag. With more than one computer, the tag reads "PC name · GPT".
- **Runs tab:** the GPT of each computer gets its own header, like another machine.
- The Claude limits, the "Usage" tab and the cost stay Claude-only. Codex on a subscription has no per-session cost.

## Install

Codex CLI needs hooks support (any 2026 version). In the environment where Codex runs (WSL, Windows or both), from the repository folder:

```sh
node collector/install-codex-hooks.mjs                              # board at http://claude-monitor.local
node collector/install-codex-hooks.mjs --board http://BOARD-IP      # if the name does not resolve
```

Then open Codex and **approve the new hooks in `/hooks`**. Codex only runs hooks you reviewed, and asks again if the hook definition changes.

The installer merges into `~/.codex/hooks.json` (or `$CODEX_HOME/hooks.json`), keeps a backup and does not duplicate entries. `--remove` takes them out. Windows needs Node.js installed on Windows itself.

**Codex in WSL and on Windows at the same time:** both usually have the same computer name. Without a nickname, the Windows side adds " Win" to the name so the two do not overwrite each other on the board. A nickname from `install-claude-settings.mjs --name` (or `CLAUDE_MONITOR_NAME`) is used as is, so give each side a different one.

## Where the data comes from

| Data | Source | Official? |
| --- | --- | --- |
| Working / waiting for you / idle | Codex hooks (`SessionStart`, `UserPromptSubmit`, `PostToolUse`, `PermissionRequest`, `Stop`, `SessionEnd`...) | Yes, [documented](https://developers.openai.com/codex/hooks) |
| Tokens, context, model | The session file `~/.codex/sessions/YYYY/MM/DD/rollout-*.jsonl` (`token_count` events) | Local file, format not guaranteed stable |
| 5-hour and weekly limits | Same session file (`rate_limits`), updated on every response | Local file, format not guaranteed stable |
| Limits while Codex is idle | `https://chatgpt.com/backend-api/wham/usage`, the endpoint Codex's `/status` uses, at most every 5 minutes when a hook runs | **No, undocumented** |

The endpoint uses the login in `~/.codex/auth.json` (only ChatGPT sign-in; an API key has no subscription limits). The token is read for each request, used only in that request and never stored or sent anywhere else. To turn it off, set `CODEX_USAGE_EVERY_S=0` in Codex's environment; the limits then update only when Codex answers something.

Not available anywhere: the message limits of ChatGPT itself (web and app). The percentages are Codex's.

The relay prints nothing in Codex mode, because Codex adds a `SessionStart` hook's output to the model context. Codex sessions are kept in `~/.claude-monitor/codex-state.json`, apart from Claude's.

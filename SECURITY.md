# Security / Segurança

[English](#english) · [Português](#português)

## English

Claude Monitor is a hobby project meant for a **trusted home network**. The board speaks plain HTTP on the LAN; there is no TLS.

**What is protected**

- **Firmware updates** (`/update` and ArduinoOTA on port 3232) need the update password. It is random per board, generated on first boot, stored in flash and shown only on the board's screen (*Settings > Update*), unless you set `OTA_PASSWORD` in `secrets.h`. Wrong passwords wait 1.5 s.
- **Wi-Fi setup** (`/`, `/scan`, `/save`) only works while the board is in setup mode, on its own access point, whose password is random every time and shown only on the screen.
- **`POST /usage`** only accepts `Content-Type: application/json`, so a web page opened in a browser on your network cannot change what the screen shows. For a stronger lock, set `MONITOR_TOKEN` in `secrets.h` and the same `MONITOR_TOKEN` environment variable where Claude Code runs.
- **Your Claude login**: `collector/lib/oauth-usage.mjs` reads the Claude Code OAuth token from `~/.claude/.credentials.json` only to call `https://api.anthropic.com/api/oauth/usage`. The token is never logged, saved, or sent to the board.
- **Your ChatGPT login (optional, GPT)**: `collector/lib/codex.mjs` reads the Codex CLI token from `~/.codex/auth.json` only to call `https://chatgpt.com/backend-api/wham/usage`. Same rules: never logged, saved, or sent to the board. `CODEX_USAGE_EVERY_S=0` turns it off.
- Collector files in `~/.claude-monitor/` are created readable by your user only.

**What anyone on your network can do**

- Read `GET /usage` (last view sent: session names, project, repo and branch names, the pending permission message, background command names), `GET /tela` (display diagnostics) and `GET /update/info` (firmware version).
- Temporarily change the display clock with `/tela?pclk=N` (back to normal after a reboot).
- Without `MONITOR_TOKEN`, send fake data to `POST /usage` with a script.

If that is not acceptable on your network, set `MONITOR_TOKEN`, put the board on an isolated IoT network, or do not expose it beyond your LAN. **Never forward the board's ports to the internet.**

**Reporting a problem**: please open a GitHub issue without exploit details, or use GitHub's private vulnerability reporting if enabled on the repository.

## Português

O Claude Monitor é um projeto pessoal feito para uma **rede doméstica confiável**. A placa usa HTTP simples na rede local, sem TLS.

**O que é protegido**

- **Atualização do firmware** (`/update` e ArduinoOTA na porta 3232) exige a senha de atualização. Ela é aleatória por placa, criada no primeiro boot, guardada na flash e mostrada só na tela da placa (*Configurações > Atualização*), a não ser que você defina `OTA_PASSWORD` no `secrets.h`. Senha errada espera 1,5 s.
- **Configuração do Wi-Fi** (`/`, `/scan`, `/save`) só funciona com a placa no modo de configuração, na rede própria dela, cuja senha é aleatória a cada vez e aparece só na tela.
- **`POST /usage`** só aceita `Content-Type: application/json`, então uma página aberta num navegador da sua rede não consegue trocar o que a tela mostra. Para travar de vez, defina `MONITOR_TOKEN` no `secrets.h` e a variável de ambiente `MONITOR_TOKEN` igual onde o Claude Code roda.
- **Seu login do Claude**: `collector/lib/oauth-usage.mjs` lê o token OAuth do Claude Code em `~/.claude/.credentials.json` só para consultar `https://api.anthropic.com/api/oauth/usage`. O token nunca é registrado em log, gravado ou enviado à placa.
- **Seu login do ChatGPT (opcional, GPT)**: `collector/lib/codex.mjs` lê o token do Codex CLI em `~/.codex/auth.json` só para consultar `https://chatgpt.com/backend-api/wham/usage`. Mesmas regras: nunca vai para log, flash ou placa. `CODEX_USAGE_EVERY_S=0` desliga.
- Os arquivos do coletor em `~/.claude-monitor/` são criados com leitura só para o seu usuário.

**O que qualquer aparelho da sua rede consegue fazer**

- Ler `GET /usage` (a última visão enviada: nomes das sessões, projeto, repositório e branch, a mensagem de permissão pendente, nomes dos comandos em segundo plano), `GET /tela` (diagnóstico da tela) e `GET /update/info` (versão do firmware).
- Trocar o clock da tela temporariamente com `/tela?pclk=N` (volta ao normal ao reiniciar).
- Sem `MONITOR_TOKEN`, mandar dados falsos para `POST /usage` com um script.

Se isso não for aceitável na sua rede, defina `MONITOR_TOKEN`, coloque a placa numa rede separada para IoT, ou não a exponha fora da rede local. **Nunca redirecione portas da placa para a internet.**

**Como relatar um problema**: abra uma issue no GitHub sem detalhes de exploração, ou use o relato privado de vulnerabilidades do GitHub, se estiver ativado no repositório.

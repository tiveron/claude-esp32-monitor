# Arquitetura e protocolo

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/architecture.md)

## Visão geral

```
┌──────────────────────── PC (Windows, WSL, macOS, Linux) ────────────────────────┐
│                                                                                  │
│  Claude Code ── statusLine (a cada resposta e a cada 60 s) ───┐                  │
│              ── hooks (SessionStart, Stop, PermissionRequest…) ┤                  │
│                                                                ▼                  │
│                                              collector/relay.mjs (roda e sai)    │
│                     ~/.claude-monitor/state.json  ◄──┤                           │
│                     ~/.claude-monitor/history.json ◄─┤                           │
│   api.anthropic.com/api/oauth/usage ◄── a cada 5 min ┘ (não oficial)             │
└──────────────────────────────────────────────┬───────────────────────────────────┘
                                               │ POST http://claude-monitor.local/usage (JSON ≤ 8 KB)
                                               ▼
┌──────────────────────────── ESP32-4848S040 ──────────────────────────────────────┐
│  WebServer :80 ─► monitor_parse.h ─► monitor_merge.h (até 6 vagas, PSRAM)         │
│                                          │                                       │
│  NVS: último JSON, ajustes, Wi-Fi, OTA   ▼                                       │
│  Relógio NTP ───────────────────────► ui.cpp (LVGL 8.4, núcleo 0) ─► painel RGB   │
│  ArduinoOTA :3232, /update, mDNS claude-monitor.local                            │
└──────────────────────────────────────────────────────────────────────────────────┘
```

**Escolha de projeto:** não há serviço rodando no PC. Cada chamada da statusLine ou de um hook inicia o `relay.mjs`, que lê o arquivo de estado (com uma trava simples, porque hooks podem rodar ao mesmo tempo), atualiza, grava de volta e envia a tela inteira para a placa. A placa faz o resto sozinha (contagens, animações, junção das máquinas). O modo antigo, em que a placa buscava `GET /usage` num serviço do PC (`server.mjs`), continua no repositório para testes, mas o firmware atual não usa.

## Coletor (`collector/`)

| Arquivo | Função |
| --- | --- |
| `relay.mjs` | Ponto de entrada da statusLine e dos hooks. Atualiza estado e histórico e envia para a placa |
| `install-claude-settings.mjs` | Adiciona/remove a statusLine e os hooks em `~/.claude/settings.json` |
| `lib/state.mjs` | Regras: limites, sessões, subagentes, aprovações pendentes, dados velhos; monta a visão de `/usage` |
| `lib/history.mjs` | Histórico por hora da aba Consumo e o resumo (`hist`) |
| `lib/oauth-usage.mjs` | Lê o uso da conta pelo endpoint não oficial |
| `lib/transcript.mjs` | Lê tokens e modelo do fim do transcript da sessão |
| `lib/board.mjs` | Resolve `claude-monitor.local` (pelo `powershell.exe` no WSL) e guarda o IP |
| `lib/codex.mjs` | GPT: lê o arquivo da sessão do Codex e o endpoint não oficial de uso do ChatGPT |
| `lib/machine.mjs` | Nome da máquina (`CLAUDE_MONITOR_NAME`, arquivo de config, hostname) |
| `server.mjs`, `statusline.mjs`, `public/preview.html` | Modo antigo com serviço e prévia no navegador, para testes |

## Firmware (`firmware/claude_monitor/`)

| Arquivo | Função |
| --- | --- |
| `claude_monitor.ino` | Placa, Wi-Fi (rede salva, rede de configuração, botão BOOT), servidor HTTP, mDNS, flash e NTP |
| `ui.cpp` / `ui.h` | Todas as telas em LVGL |
| `mascot.cpp` / `mascot.h` | Robô animado |
| `monitor_data.h`, `monitor_parse.h` | Estrutura de dados e leitura do JSON (ArduinoJson) |
| `monitor_merge.h` | Junta as máquinas: vagas, sessões, limites, consumo, máquina offline |
| `ota.cpp` / `ota.h` / `ota_page.h` | ArduinoOTA, página `/update`, senha, tela de progresso, volta automática |
| `wifi_page.h` | Página do portal de configuração |
| `tela_diag.h` | Medição de quadros por segundo para a `/tela` |
| `lv_mem_split.*` | Memória da LVGL: RAM interna enquanto sobra, depois PSRAM |
| `lvgl_v8_port.*`, `lv_conf.h`, `esp_panel_*_conf.h` | Porta LVGL e configuração da placa dos exemplos da ESP32_Display_Panel |
| `font_ui_*.c`, `font_icon_*.c`, `icons.h` | Fonte Inter com acentos e ícones Lucide, gerados por `firmware/tools/` |

Em execução: a LVGL roda no **núcleo 0** e a interrupção do painel RGB no **núcleo 1**. Os dados das máquinas ficam na PSRAM. O último JSON do Claude e o último do GPT ficam na flash (NVS), então os dois limites voltam depois de religar; as outras máquinas reaparecem no próximo envio delas.

Namespaces da NVS: `cfg` (ajustes), `wifi` (rede), `ota` (senha), além do estado salvo.

Detalhes internos (fluidez, buffers, rollback, conferência do arquivo na OTA) estão no [README do firmware](../../firmware/claude_monitor/README.md).

## Endpoints HTTP da placa

| Método e caminho | Descrição |
| --- | --- |
| `POST /usage` | Recebe a visão do `relay.mjs`. `204` se deu certo, `400` para corpo vazio, maior que 8 KB ou JSON inválido, `415` se o `Content-Type` não for `application/json`, `401` se `MONITOR_TOKEN` estiver definido e o cabeçalho `X-Monitor-Token` não bater |
| `GET /usage` | Último JSON recebido (de qualquer máquina) |
| `GET /` | Versão do firmware e uma ajuda curta (texto). No modo de configuração, a página do Wi-Fi |
| `GET /tela` | Diagnóstico da tela; `?pclk=N` troca o clock até reiniciar. Veja [Diagnóstico da tela](display-diagnostics.md) |
| `GET /update` | Página de envio da OTA |
| `POST /update` | Envio do firmware; senha no cabeçalho `X-OTA-Password` |
| `GET /update/info` | Versão e data de compilação (usado pela página de atualização) |
| `GET /scan`, `POST /save`, `GET /status` | Só no modo de configuração: procurar redes, salvar a rede, estado da conexão |
| Testes do portal cativo | `/generate_204`, `/hotspot-detect.html`, `/connecttest.txt` e outros desviam para `http://192.168.4.1/` no modo de configuração |

Outros serviços de rede: **ArduinoOTA** na porta 3232 (porta de rede da Arduino IDE), mDNS `claude-monitor.local` com `_arduino._tcp`, rede de configuração em `192.168.4.1` com DNS e opção 114 do DHCP.

## O JSON de `/usage`

O relay manda a visão pronta para mostrar. Exemplo (valores inventados):

```json
{
  "machine": "PC casa", "now": 1796492841, "tz_offset_s": -10800,
  "limits": {
    "observed_at": 1796492841, "age_s": 0, "stale": false,
    "five_hour": { "pct": 68, "resets_at": 1796500881, "resets_in_s": 8040, "expired": false },
    "seven_day": { "pct": 42, "resets_at": 1796752041, "resets_in_s": 259200, "expired": false }
  },
  "totals": { "runs": 2, "agents": 3, "pending": 1 },
  "runs": [ { "name": "Implementando inventário", "project": "vespera", "status": "waiting",
              "agents": 2, "model": "Opus", "ctx_pct": 34, "elapsed_s": 272, "idle_s": 3,
              "id": "1f3a9c2e", "ctx_size": 1000000, "in_tok": 68000, "out_tok": 2100,
              "cost": 1.37, "tool": "Bash", "msg": "Claude needs your permission to use Bash" } ],
  "pending": [ { "name": "Implementando inventário", "message": "Permitir Bash?", "since": 1796492841 } ],
  "hist": { "has": true, "d": [54, 91, 72, -1, 38, 88, 63], "dc": [6.1, 14.85, 9.4, 0, 3.2, 12.75, 4.82],
            "h": [-1, -1, -1, -1, -1, -1, 4, 11, 19, 27, 33, 41, 46, 52, 57, 63, -1, -1, -1, -1, -1, -1, -1, -1],
            "today": 4.82, "week": 51.12, "wd": 1, "hr": 15 }
}
```

| Campo | Significado |
| --- | --- |
| `machine` | Nome de quem enviou. Sem o campo, vale `PC` (coletores antigos) |
| `provider` | `gpt` para o Codex CLI (modo `codex` do relay). Sem o campo, Claude. Cada máquina e provedor tem a sua vaga, e os limites do GPT ficam separados dos do Claude |
| `now`, `tz_offset_s` | Relógio de quem enviou (segundos epoch) e fuso horário |
| `limits.five_hour`, `limits.seven_day` | `pct` usado, `resets_at` (epoch), `expired` quando a janela já passou (mostra 0 até a próxima leitura) |
| `limits.stale` | `true` quando a última leitura dos limites tem mais de 15 min |
| `totals` | Execuções, subagentes e aprovações pendentes desta máquina |
| `runs[]` | Sessões. `status` é `working`, `waiting` (aprovação pendente), `background`, `idle`, `error` ou `ended`. Os campos de detalhe só vão quando existem |
| `pending[]` | Aprovações pendentes |
| `hist` | Aba Consumo: `d` pico diário do limite de 5 horas em 7 dias (o último é hoje), `h` pico por hora de hoje, `dc` custo por dia, `today`/`week` custo, `wd` dia da semana (0 = domingo), `hr` hora local. `-1` = sem leitura |

A lista completa dos campos de detalhe de cada sessão (`cache_read`, `cache_hit`, `dur_s`, `api_s`, `add`, `del`, `effort`, `think`, `mode`, `repo`, `pr`, `branch`, `ver`, `types`, `tool_ago_s`, `prompts`, `tools`, `bg_n`, `crons` e outros) e de onde cada um vem está no [README do coletor](../../collector/README.md#campos-de-detalhe-de-cada-execução). Quatro sessões com tudo preenchido dão uns 3,5 KB; a placa aceita até 8 KB.

### Junção das máquinas na placa

Cada `POST /usage` vai para a vaga da sua `machine` (máquina + provedor, até `MON_MAX_MACHINES` = 6, cada uma com cor própria). A placa então junta:

- sessões ordenadas como no coletor (aguardando, rodando, 2º plano…), até `MON_MAX_RUNS` = 10;
- totais somados;
- limites da leitura mais nova;
- Consumo: o maior pico de 5 horas e a soma dos custos por dia.

Uma máquina calada por `MON_OFFLINE_S` (5 min) fica offline e as sessões dela saem da tela; depois de `MON_HIDE_S` (30 min) o cabeçalho dela some, mas o custo continua no Consumo até a vaga ser usada por outra máquina. Uma 5ª máquina ocupa a vaga da que está calada há mais tempo.

# Coletor (PC)

> Guia completo: [Português](../docs/pt-BR/collector.md) · [English](../docs/en/collector.md).

## Modo recomendado: sem serviço

O Claude Code chama `relay.mjs` (statusLine e hooks), que guarda o estado em `~/.claude-monitor/state.json` e envia a tela pronta direto para a placa (`POST http://IP-DA-PLACA/usage`). Com uma sessão aberta, a statusLine também lê o uso da conta a cada 5 min (inclui o uso no app), pelo endpoint não documentado que o `/usage` do Claude Code usa.

O histórico da aba **Consumo** fica em `~/.claude-monitor/history.json` (`lib/history.mjs`): por hora local, o pico do limite de 5 horas e quanto o custo das sessões subiu. Dados com mais de 8 dias são apagados sozinhos. A placa recebe só o resumo em `hist` (abaixo), uns 200 bytes. Para recomeçar o gráfico, apague o arquivo.

Instalar, onde o Claude Code roda (no WSL, se for o caso):

```
node <pasta-do-repo>/collector/install-claude-settings.mjs
```

Cada envio leva `"machine"` com o nome deste computador, para a placa separar as máquinas (`lib/machine.mjs`): a variável `CLAUDE_MONITOR_NAME`, senão o `name` de `~/.claude-monitor/config.json` (gravado por `install-claude-settings.mjs --name "PC casa"`), senão o `hostname` sem o domínio. O nome é cortado em 20 caracteres.

Sem `--board`, o endereço é `http://claude-monitor.local` (a placa se anuncia por mDNS). `lib/board.mjs` troca o nome pelo IP: primeiro pelo sistema; no WSL, se o Linux não resolver, pelo Windows (`powershell.exe`). O IP fica em `~/.claude-monitor/board.json`; se a placa parar de responder, o nome é procurado de novo (no máximo a cada 2 min). Com `--board http://IP-DA-PLACA` usa o IP direto. `CLAUDE_MONITOR_BOARD=off` desliga o envio.

O resto deste arquivo descreve o modo com serviço (`server.mjs`), que continua funcionando.

Recebe os dados do Claude Code e entrega um JSON pequeno para a placa. Só usa Node.js 18+ (sem `npm install`).

| Arquivo | Função |
| --- | --- |
| `statusline.mjs` | statusLine do Claude Code. Mostra `Opus · ctx 8% · 5h 24% (reset 18:47) · sem 41%` no terminal e envia o JSON ao serviço (timeout 0,8 s; se o serviço estiver fora, nada quebra). |
| `server.mjs` | Serviço HTTP na porta 8787. Guarda a última leitura em `data/state.json`. |
| `lib/state.mjs` | Regras: limites, sessões, agentes, aprovações pendentes, dados velhos. |
| `public/preview.html` | Prévia da tela 480x480 no navegador, lendo `/usage` como a placa fará. |
| `examples/settings.windows.json` | Trecho para `~/.claude/settings.json`. |

## GPT (Codex CLI)

`node install-codex-hooks.mjs [--board http://IP]` põe os hooks do Codex chamando `relay.mjs codex`, que manda à placa um envio à parte com `"provider": "gpt"` (limites separados dos do Claude). Leitura em `lib/codex.mjs`; detalhes em [docs/pt-BR/codex.md](../docs/pt-BR/codex.md).

## Testar sem a placa

```powershell
cd <pasta-do-repo>\collector
node --test test/*.test.mjs            # testes da lógica
node server.mjs                         # deixe rodando
node test/simulate.mjs                  # em outro terminal: dados falsos
```

Abra http://localhost:8787/ (prévia) e http://localhost:8787/usage (JSON). `http://localhost:8787/?demo` mostra dados de exemplo sem o serviço.

## Ligar no Claude Code

1. Copie o conteúdo de `examples/settings.windows.json` para `C:\Users\<você>\.claude\settings.json`, juntando com o que já existir lá (se já houver `hooks`, mescle os eventos). Use barras `/` no caminho do `command`.
2. Abra uma sessão do Claude Code e mande uma mensagem. Os limites (`rate_limits`) só chegam depois da primeira resposta da API e só para assinaturas Pro/Max.
3. Confira http://localhost:8787/usage e http://localhost:8787/debug/hooks (últimos eventos de hook, só em localhost, sem o texto da conversa).

Os hooks são do tipo `http` com timeout de 2 s: se o serviço estiver desligado, o Claude Code segue normalmente. O serviço responde 204 sem corpo, então nunca aprova nem nega nada.

## `GET /usage`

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
              "cache_read": 61000, "cache_hit": 91, "cost": 1.37, "dur_s": 2722, "api_s": 840,
              "add": 156, "del": 23, "effort": "high", "think": true, "mode": "acceptEdits",
              "repo": "tiveron/vespera", "pr": 12, "ver": "2.1.340", "types": "Explore ×2",
              "tool": "Bash", "tool_ago_s": 4, "prompts": 3, "tools": 41, "age_s": 2700,
              "msg": "Claude needs your permission to use Bash" } ],
  "pending": [ { "name": "Implementando inventário", "message": "Permitir Bash?", "since": 1796492841 } ],
  "last": { "name": "...", "model": "Opus", "ctx_pct": 34, "in_tokens": 68000, "out_tokens": 2100, "cost_usd": 1.37 },
  "hist": { "has": true, "d": [54, 91, 72, -1, 38, 88, 63], "dc": [6.1, 14.85, 9.4, 0, 3.2, 12.75, 4.82],
            "h": [-1, -1, -1, -1, -1, -1, 4, 11, 19, 27, 33, 41, 46, 52, 57, 63, -1, -1, -1, -1, -1, -1, -1, -1],
            "today": 4.82, "week": 51.12, "wd": 1, "hr": 15 }
}
```

- `machine` (só no modo `relay.mjs`): nome do computador que mandou. A placa junta as máquinas; sem o campo, trata como `PC`.
- `now` é o relógio do serviço: a placa calcula a contagem regressiva com `resets_at - now` mais o tempo local desde a consulta, sem precisar de NTP.
- `stale` fica `true` quando a última leitura de limite tem mais de 15 min. A placa mantém o valor e mostra o aviso.
- `expired`: a janela passou do `resets_at`. O percentual vira 0 até a próxima leitura confirmar.
- `hist` (só no modo `relay.mjs`): aba Consumo. `d` = pico diário do limite de 5 horas nos últimos 7 dias (o último é hoje), `h` = pico por hora de hoje (0h a 23h), `dc` = custo por dia, `today`/`week` = custo de hoje e dos 7 dias, `wd` = dia da semana de hoje (0 = domingo), `hr` = hora local. `-1` = sem leitura. O custo é o `cost.total_cost_usd` do Claude Code (preço de lista da API): com assinatura é uma estimativa, não a fatura.
- `status` de cada execução: `working`, `waiting` (aprovação pendente), `background` (o Claude terminou de responder, mas ainda há shells, subagentes ou outras tarefas rodando), `idle`, `error`, `ended`.

### Campos de detalhe de cada execução

Usados pela tela que abre ao tocar numa sessão. Só vão no JSON quando existem, para o corpo continuar pequeno (4 sessões com tudo preenchido dão uns 3,5 KB; a placa aceita até 8 KB).

| Campo | Origem | Significado |
| --- | --- | --- |
| `id` | `session_id` | 8 primeiros caracteres, para a placa achar a mesma sessão a cada atualização |
| `ctx_pct` | statusLine `context_window.used_percentage` | % de contexto usado (o mesmo número do Claude Code, relativo ao limite de compactação automática) |
| `ctx_size` | `context_window.context_window_size` | tamanho da janela de contexto do modelo, em tokens |
| `in_tok`, `out_tok` | `context_window.total_input_tokens` / `total_output_tokens` | tokens no contexto agora / tokens da última resposta |
| `cache_read`, `cache_hit` | `context_window.current_usage.cache_read_input_tokens`, `prompt_cache.hit_ratio` | tokens lidos do cache na última chamada; % de acerto do cache na sessão |
| `cost` | `cost.total_cost_usd` | custo estimado em US$ (preço de lista, não é a fatura) |
| `dur_s`, `api_s` | `cost.total_duration_ms`, `cost.total_api_duration_ms` | tempo de sessão e tempo esperando a API |
| `add`, `del` | `cost.total_lines_added` / `removed` | linhas alteradas |
| `effort`, `think`, `fast` | `effort.level`, `thinking.enabled`, `fast_mode` | configuração do modelo |
| `mode` | hooks `permission_mode` | modo de permissão quando não é o padrão |
| `repo`, `pr`, `branch` | `workspace.repo`, `pr.number`, `worktree` | repositório, PR aberto do branch e worktree |
| `ver`, `agent` | `version`, `agent.name` | versão do Claude Code e agente do `--agent` |
| `types` | hooks `SubagentStart`/`SubagentStop` | tipos dos subagentes ativos |
| `tool`, `tool_ago_s`, `tools` | hook `PostToolUse` | última ferramenta, há quanto tempo, total de usos |
| `prompts` | hook `UserPromptSubmit` | pedidos enviados na sessão |
| `age_s` | monitor | desde quando o monitor viu a sessão |
| `msg` | hooks `PermissionRequest`/`Notification` | aprovação pendente desta sessão |
| `bg_n`, `bg`, `crons` | hooks `Stop`/`SubagentStop` (`background_tasks`, `session_crons`) | tarefas em segundo plano ainda rodando (quantidade e resumo) e agendamentos da sessão |

Os tokens (`in_tok`, `out_tok`, `cache_read`) e o modelo também são lidos do fim do transcript da sessão (`transcript_path`) a cada hook, então aparecem mesmo quando a statusLine ainda não rodou para aquela sessão. O tamanho da janela (`ctx_size`) e o `ctx_pct` só vêm da statusLine, que roda a cada resposta e, com a sessão parada, a cada `refreshInterval` (60 s a partir desta versão do instalador).

O que o Claude Code **não** informa: o branch git fora de worktrees, o texto da conversa e o uso de tokens de cada subagente.

## Variáveis

| Variável | Padrão | Uso |
| --- | --- | --- |
| `PORT` / `HOST` | `8787` / `0.0.0.0` | Onde o serviço escuta (0.0.0.0 para a placa alcançar pela rede). |
| `MONITOR_TOKEN` | vazio | Se definido, os POST exigem o cabeçalho `X-Monitor-Token`. |
| `STATE_FILE` | `data/state.json` | Onde salvar a última leitura. |
| `CLAUDE_MONITOR_URL` | `http://127.0.0.1:8787` | Para a statusLine, quando o serviço estiver em outra máquina (Proxmox). |

No Windows, libere a porta 8787 no firewall para a rede privada quando a placa for consultar.

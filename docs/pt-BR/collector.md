# Ligar o Claude Code (coletor)

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/collector.md)

O "coletor" é um conjunto de scripts Node.js em `collector/`. O Claude Code roda o `relay.mjs` pela statusLine e pelos hooks; o relay envia os dados da tela para a placa. **Não há serviço para deixar rodando** no PC.

## Requisitos

- **Claude Code** instalado e logado, na máquina (ou distro WSL) onde você usa.
- **Node.js 18 ou mais novo** nesse mesmo ambiente. Não precisa de `npm install`.
- A placa acessível pela porta 80 a partir dessa máquina (mesma rede local).
- Para os limites de 5 horas e da semana: assinatura **Pro ou Max**.

## Instalar

Clone o repositório (ou copie a pasta `collector/`) **no mesmo ambiente onde o Claude Code roda** e rode:

```bash
node <pasta-do-repo>/collector/install-claude-settings.mjs
```

O instalador:

- adiciona a statusLine e os hooks em `~/.claude/settings.json` sem apagar o que já existe;
- faz um backup do arquivo antes (`settings.json.bak-<data>`);
- pode ser rodado de novo sem duplicar nada;
- mantém a sua statusLine se você já tiver uma, e avisa (os hooks são adicionados mesmo assim; veja [Limitações](limitations.md));
- confere se a placa responde agora (instala mesmo se não responder).

Depois, abra uma sessão do Claude Code e mande uma mensagem. Os limites só chegam depois da primeira resposta.

### Opções

| Comando | O que faz |
| --- | --- |
| `install-claude-settings.mjs` | Envia para `http://claude-monitor.local` (padrão) |
| `--board http://<ip-da-placa>` | Usa o IP direto, se o nome `.local` não funcionar na sua rede. O IP aparece nas configurações da placa |
| `--name "PC casa"` | Nome deste computador na placa (veja [Várias máquinas](#várias-máquinas)) |
| `--name ""` | Volta ao nome do computador (hostname) |
| `--remove` | Tira a statusLine e os hooks do monitor |
| `--url http://<pc>:8787` | Modo antigo com o `server.mjs` (não usado pelo firmware atual) |

### O que é instalado

- **statusLine**: `node <pasta-do-repo>/collector/relay.mjs statusline <placa>`, com `refreshInterval: 60` (roda pelo menos a cada 60 s com uma sessão aberta). Ela mostra uma linha curta no terminal, como `Opus · ctx 8% · 5h 24% (reset 18:47) · sem 41%`.
- **Hooks** (`async: true`, timeout de 10 s) para `SessionStart`, `SessionEnd`, `UserPromptSubmit`, `PostToolUse`, `PostToolUseFailure`, `PermissionRequest`, `PermissionDenied`, `Notification`, `SubagentStart`, `SubagentStop`, `Stop`, `StopFailure`: `node <pasta-do-repo>/collector/relay.mjs hook <placa>`.

Os hooks são assíncronos e a statusLine tem timeout curto: se a placa estiver desligada, o Claude Code continua normalmente. Os hooks nunca aprovam nem negam nada.

Como as configurações apontam para os scripts **pelo caminho**, não mova nem apague a pasta de onde instalou. Se mover, rode o instalador de novo a partir do novo lugar.

## WSL ou Windows

### Claude Code no WSL (configuração do autor, verificada)

- Rode o instalador **dentro do WSL**, com o Node.js instalado no WSL.
- O Linux do WSL normalmente não resolve nomes `.local`. O relay pergunta ao Windows (`powershell.exe`) o IP da placa e guarda em `~/.claude-monitor/board.json`. Se a placa parar de responder, ele procura o nome de novo (no máximo a cada 2 min).
- Mantenha um **clone git dentro do WSL** (por exemplo `~/workspace/claude-esp32-monitor`) e instale a partir dele. Quando o coletor mudar no repositório, rode `git pull` **nesse clone**: as configurações apontam para ele, não para uma cópia do lado do Windows. O relay é iniciado de novo a cada chamada, então o código novo vale a partir da próxima statusLine ou hook; se algo parecer desatualizado, reinicie a sessão do Claude Code.

### Claude Code no Windows (nativo)

- Rode o instalador no PowerShell ou no cmd, com o Node.js para Windows no `PATH`.
- O Windows resolve `claude-monitor.local` sozinho.
- Se o token do uso da conta não for encontrado no Windows, o relay também tenta ler da distro WSL padrão.
- **Não verificado** de ponta a ponta pelo autor.

### macOS e Linux

Deve funcionar do mesmo jeito (Node.js 18+, `.local` resolvido pelo sistema). **Não verificado.**

## Várias máquinas

Nada fica preso a um PC. Em cada máquina da mesma rede que tenha o Claude Code, clone o repositório e rode o mesmo instalador. Cada máquina envia o próprio estado com um nome, e a placa junta tudo (até 6 vagas; o GPT de cada máquina usa uma à parte).

O nome é, em ordem de prioridade:

1. a variável de ambiente `CLAUDE_MONITOR_NAME`;
2. o nome gravado por `--name` em `~/.claude-monitor/config.json`;
3. o hostname do computador sem o domínio (no WSL, é o nome do Windows).

O nome é cortado em 20 caracteres. Um `--name` novo vale a partir do próximo envio; não precisa reiniciar o Claude Code. **Use um nome diferente em cada máquina**: dois computadores com o mesmo nome viram uma máquina só na placa.

```bash
node <pasta-do-repo>/collector/install-claude-settings.mjs --name "PC casa"
```

## Uso da conta (endpoint não oficial)

Além dos `rate_limits` que a statusLine recebe, o relay consulta **`https://api.anthropic.com/api/oauth/usage`** no máximo a cada 5 min com uma sessão aberta. É o endpoint que o comando `/usage` do Claude Code usa, e faz os percentuais incluírem o uso no app do Claude e no claude.ai.

> **Atenção: esse endpoint não é documentado nem suportado pela Anthropic.** Pode mudar ou parar de funcionar a qualquer momento. Se falhar, a placa continua recebendo os limites pela statusLine (só o uso do Claude Code).

O token é lido do login local do Claude Code (`~/.claude/.credentials.json`, ou a variável `CLAUDE_CODE_OAUTH_TOKEN`) a cada consulta, usado só nessa chamada e nunca gravado nem enviado para a placa. Se o login tiver expirado, abra o `claude` uma vez para renovar.

## GPT (Codex CLI)

Para mostrar também as sessões do Codex CLI da OpenAI, rode o `install-codex-hooks.mjs`. Ver [GPT](codex.md).

## Arquivos no PC

| Arquivo | Conteúdo |
| --- | --- |
| `~/.claude-monitor/state.json` | Estado atual das sessões e dos limites |
| `~/.claude-monitor/history.json` | Histórico por hora da aba Consumo (8 dias). Apague para recomeçar os gráficos |
| `~/.claude-monitor/board.json` | IP da placa guardado |
| `~/.claude-monitor/config.json` | Nome da máquina gravado por `--name` |
| `~/.claude-monitor/codex-state.json` | Sessões e limites do Codex (GPT) |

## Variáveis de ambiente

| Variável | Padrão | Uso |
| --- | --- | --- |
| `CLAUDE_MONITOR_BOARD` | `http://claude-monitor.local` | Endereço da placa quando não vem na linha de comando. `off` desliga o envio |
| `CLAUDE_MONITOR_NAME` | hostname | Nome da máquina na placa |
| `CLAUDE_MONITOR_DIR` | `~/.claude-monitor` | Onde ficam o estado e o histórico |
| `USAGE_EVERY_S` | `300` | Segundos entre as consultas do uso da conta |
| `CODEX_USAGE_EVERY_S` | `300` | Segundos entre consultas do uso no ChatGPT no modo codex. `0` desliga o endpoint não oficial |
| `CODEX_HOME` | `~/.codex` | Pasta do Codex (login e `hooks.json`) |
| `MONITOR_TOKEN` | vazio | Enviado como `X-Monitor-Token`; precisa ser igual ao `MONITOR_TOKEN` do `secrets.h` da placa |
| `CLAUDE_CODE_OAUTH_TOKEN` | vazio | Token para o endpoint de uso no lugar do arquivo de login |
| `CLAUDE_CREDENTIALS` | `~/.claude/.credentials.json` | Outro caminho para o arquivo de login |

## Desinstalar

```bash
node <pasta-do-repo>/collector/install-claude-settings.mjs --remove
```

Depois apague `~/.claude-monitor/` se quiser remover também o estado local.

# GPT (Codex CLI da OpenAI)

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/codex.md)

A placa também mostra sessões do **Codex CLI da OpenAI** e o uso da assinatura do ChatGPT (Plus, Pro, Business) junto do Claude.

![Visão geral com GPT](../img/gpt-visao-geral.png)

- **Visão geral:** quando alguma máquina manda dados do GPT, a linha dos contadores dá lugar a uma linha **GPT** com os limites de 5 horas e da semana, cada um com barra e quando reinicia. Acima de 85% a barra fica laranja, acima de 95% vermelha. Se a leitura tem mais de 15 minutos, aparece a idade dela no lugar do reinício.
- **Cartões:** as sessões do Codex usam os mesmos cartões, com o modelo (por exemplo "GPT-5.2 Codex") e a etiqueta **GPT**. Com mais de um computador, a etiqueta fica "Nome do PC · GPT".
- **Aba Execuções:** o GPT de cada computador ganha um cabeçalho próprio, como outra máquina.
- Os limites do Claude, a aba Consumo e o custo continuam só do Claude. O Codex na assinatura não tem custo por sessão.

## Instalar

O Codex CLI precisa ter hooks (qualquer versão de 2026). No ambiente onde o Codex roda (WSL, Windows ou os dois), na pasta do repositório:

```sh
node collector/install-codex-hooks.mjs                              # placa em http://claude-monitor.local
node collector/install-codex-hooks.mjs --board http://IP-DA-PLACA   # se o nome não funcionar
```

Depois abra o Codex e **aprove os hooks novos em `/hooks`**. O Codex só roda hooks revisados, e pede de novo se a definição mudar.

O instalador junta no `~/.codex/hooks.json` (ou `$CODEX_HOME/hooks.json`), faz backup e não duplica nada. `--remove` tira. No Windows é preciso ter o Node.js instalado no próprio Windows.

**Codex no WSL e no Windows ao mesmo tempo:** os dois costumam ter o mesmo nome de computador. Sem apelido, o lado do Windows ganha " Win" no nome, para um não apagar o outro na placa. Um apelido do `install-claude-settings.mjs --name` (ou `CLAUDE_MONITOR_NAME`) é usado como está; então dê um diferente para cada lado.

## De onde vêm os dados

| Dado | Fonte | Oficial? |
| --- | --- | --- |
| Trabalhando / esperando você / ocioso | Hooks do Codex (`SessionStart`, `UserPromptSubmit`, `PostToolUse`, `PermissionRequest`, `Stop`, `SessionEnd`...) | Sim, [documentado](https://developers.openai.com/codex/hooks) |
| Tokens, contexto, modelo | Arquivo da sessão `~/.codex/sessions/AAAA/MM/DD/rollout-*.jsonl` (eventos `token_count`) | Arquivo local, formato sem garantia de estabilidade |
| Limites de 5 horas e da semana | O mesmo arquivo (`rate_limits`), atualizado a cada resposta | Arquivo local, formato sem garantia de estabilidade |
| Limites com o Codex parado | `https://chatgpt.com/backend-api/wham/usage`, o endpoint que o `/status` do Codex usa, no máximo a cada 5 min quando um hook roda | **Não, sem documentação** |

O endpoint usa o login do `~/.codex/auth.json` (só login com a conta do ChatGPT; chave de API não tem limite de assinatura). O token é lido a cada consulta, usado só nela e nunca gravado nem mandado para outro lugar. Para desligar, ponha `CODEX_USAGE_EVERY_S=0` no ambiente do Codex; aí os limites só atualizam quando o Codex responde algo.

Não existe em lugar nenhum: os limites de mensagens do próprio ChatGPT (site e app). Os percentuais são os do Codex.

O relay não imprime nada no modo codex, porque o Codex põe a saída de um hook `SessionStart` no contexto do modelo. As sessões do Codex ficam em `~/.claude-monitor/codex-state.json`, à parte das do Claude.

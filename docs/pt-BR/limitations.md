# Limitações

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/limitations.md)

## O que o monitor enxerga

- **Só sessões do Claude Code** nas máquinas com o coletor instalado. O uso no app do Claude, no claude.ai ou em outras ferramentas só aparece nos percentuais dos limites, e só pelo endpoint não oficial.
- **GPT** mostra só sessões do Codex CLI da OpenAI e os limites do Codex, não os limites de mensagens do próprio ChatGPT (ver [GPT](codex.md)). A leitura dos limites com o Codex parado usa um endpoint não documentado do ChatGPT.
- **Os limites exigem Pro ou Max** e chegam depois da primeira resposta numa sessão.
- **O custo é uma estimativa** pelo preço de lista da API (`cost.total_cost_usd` do Claude Code). Com assinatura não é a sua fatura.
- O Claude Code não informa o branch git fora de worktrees, o texto da conversa nem os tokens de cada subagente, então a placa não tem como mostrar.
- Sem notícias do Claude Code por 30 min, as sessões são consideradas encerradas e somem.

## Uso da conta não oficial

O uso da conta vem de `api.anthropic.com/api/oauth/usage`, um **endpoint não documentado** usado pelo comando `/usage` do Claude Code. Pode mudar ou parar de funcionar a qualquer momento, sem aviso. Este projeto não tem vínculo com a Anthropic.

## Placa e tela

- Animações de tela inteira não chegam a 60 quadros/s: o painel roda a ~45 quadros/s com 12 MHz, e redesenhar tudo a partir da PSRAM leva de 80 a 90 ms. A troca de aba usa "fotos" para continuar suave.
- A RAM interna é apertada; buffers maiores da LVGL podem impedir o Wi-Fi de iniciar.
- Pode aparecer um pouco de chuvisco durante a transferência da OTA; some depois de reiniciar.
- Wi-Fi só em 2,4 GHz.
- A interface é só em português.

## Várias máquinas

- Até **6 vagas** (máquina + Claude ou GPT) e **10 sessões** na tela.
- Duas máquinas com o mesmo nome viram uma só.
- Só o último JSON fica na flash: depois de religar, as outras máquinas reaparecem no próximo envio delas.

## Instalação

- O Android muitas vezes não abre o portal cativo sozinho; pode ser preciso abrir `http://192.168.4.1` à mão (veja [Wi-Fi](wifi.md#se-a-página-não-abrir-no-android)).
- Se você já tem uma statusLine própria, o instalador mantém a sua, e o monitor fica só com os dados dos hooks (sem percentual de contexto, sem limites pela statusLine e sem a consulta do uso da conta, que roda pela statusLine).
- As configurações do Claude Code apontam para a pasta do coletor pelo caminho: se mover a pasta, rode o instalador de novo.
- Testado pelo autor no Windows com o Claude Code no WSL. Windows nativo, macOS e Linux devem funcionar, mas não foram verificados.

## Não feito

- **Atualização automática pelas releases do GitHub**: a placa poderia procurar versões novas sozinha, mas com o repositório privado isso exigiria um token do GitHub na placa ou binários públicos.
- **Licença**: a definir.

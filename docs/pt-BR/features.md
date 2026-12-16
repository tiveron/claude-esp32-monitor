# Recursos

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/features.md)

Troque entre as três abas (Visão geral, Execuções, Consumo) tocando no menu inferior ou arrastando o dedo para os lados. A engrenagem no canto superior direito abre as configurações.

## Visão geral

![Aba Visão geral](../img/painel-visao-geral.png)

- **Barras dos limites de 5 horas e da semana** com o percentual usado e a contagem até cada reset. A contagem roda na placa com a hora da internet (NTP), então continua andando entre as atualizações.
- **Contadores**: Execuções, Máquinas (ativas) e Pendente (aprovações).
- **Cartões das sessões ativas**. Sessão trabalhando tem um ponto pulsando; quando ela para, o cartão dá um brilho verde (vermelho se terminou com erro).
- **Faixa de aprovação** quando uma sessão pede permissão.
- **Selo de leitura** no canto com a hora da última leitura. Fica amarelo depois de 15 min sem novidades.

Os limites são da conta, então incluem o uso no app do Claude e no claude.ai (veja [uso da conta](collector.md#uso-da-conta-endpoint-não-oficial)). Os limites de 5 horas e da semana só aparecem em assinaturas Pro/Max e só depois da primeira resposta numa sessão.

## Execuções

![Aba Execuções agrupada por máquina](../img/maquinas-execucoes.png)

- Sessões agrupadas por máquina. Cada grupo tem um cabeçalho colorido com o nome da máquina e o número de sessões.
- Cada cartão mostra projeto, modelo, número de subagentes e tempo. A lista rola com o dedo.
- Uma sessão que já respondeu mas ainda tem shells ou subagentes rodando aparece como **Em 2º plano**, não como ociosa.
- Uma máquina que para de mandar dados por 5 min aparece como **offline** (as sessões dela saem da tela) e some depois de 30 min.

![Aba Execuções com uma máquina offline](../img/maquinas-offline.png)

## Detalhes da sessão

![Detalhes da sessão](../img/detalhes-execucao.png)

Toque num cartão de sessão (em Visão geral ou Execuções) para abrir os detalhes:

- janela de contexto: percentual, tokens em uso e tamanho da janela;
- mensagem de aprovação pendente;
- modelo com nível de esforço e raciocínio;
- subagentes ativos por tipo, última ferramenta usada e há quanto tempo;
- tokens da última resposta, leitura do cache e taxa de acerto;
- custo estimado, tempo de sessão e tempo de API;
- linhas adicionadas e removidas, número de pedidos e de usos de ferramenta;
- modo de permissão, repositório e PR, worktree, versão do Claude Code.

A tela rola; o botão **‹** ou arrastar para a direita volta. Os itens sem dado não aparecem. Se a sessão sair da lista com a tela aberta, ela continua com os últimos dados e o aviso "Saiu da lista".

## Consumo

<p>
  <img src="../img/consumo-semana.png" alt="Consumo, semana" width="300">
  <img src="../img/consumo-hoje.png" alt="Consumo, hoje" width="300">
</p>

- Custo estimado de hoje e dos últimos 7 dias.
- **Semana**: o pico diário do limite de 5 horas nos últimos 7 dias. A linha tracejada é o aviso de 85%; barras acima dela ficam vermelhas; hoje fica em destaque.
- **Hoje**: o limite de 5 horas hora a hora.
- Embaixo, o limite semanal atual.

O histórico fica no PC, em `~/.claude-monitor/history.json` (8 dias). Enquanto não houver dados, a aba mostra "Coletando dados".

![Aba Consumo coletando dados](../img/consumo-coletando.png)

O custo vem do Claude Code pelo preço de lista da API. Com assinatura é só uma **estimativa**, não a fatura.

## Alertas e avisos

<p>
  <img src="../img/aviso-limite-5h.png" alt="Aviso do limite de 5 horas" width="300">
  <img src="../img/aviso-urgente.png" alt="Aviso urgente" width="300">
</p>

- **Pedido de permissão**: a borda da tela pisca em amarelo e fica acesa até a aprovação sair.
- **Tarefa longa terminou** (mais de 2 min): a borda pisca em verde.
- **Avisos de contexto e de limite**: quando o contexto de uma sessão ou o limite de 5 horas/semana passa de **85%**, a barra fica laranja, a borda pisca duas vezes e aparece uma faixa na Visão geral por 60 s (toque fecha). Acima de **95%** tudo fica vermelho. Depois disso fica só o indicador discreto: barra e porcentagem coloridas, selo "contexto NN%" no cartão da sessão e o mascote preocupado. Só avisa de novo se o nível subir.
- Bipe opcional se você ligar um buzzer (veja [Hardware](hardware.md#buzzer-opcional)).

![Aviso de contexto nos detalhes da sessão](../img/aviso-contexto-detalhe.png)

Os limiares são constantes no começo de `firmware/claude_monitor/ui.cpp`: `WARN_CTX_PCT`, `CRIT_CTX_PCT`, `WARN_LIMIT_PCT`, `CRIT_LIMIT_PCT`, `WARN_BANNER_S`.

## Mascote

![Estados do mascote](../img/mascote-estados.gif)

Um robô animado feito só com objetos LVGL. Ele mostra o estado geral, com prioridade esperando > trabalhando > ocioso:

| Ocioso | Trabalhando | Esperando você | Preocupado |
| --- | --- | --- | --- |
| ![](../img/mascote-ocioso.png) | ![](../img/mascote-trabalhando.png) | ![](../img/mascote-esperando.png) | ![](../img/mascote-preocupado.png) |

"Preocupado" (sobrancelhas, gota de suor, olhos e antena na cor do aviso) aparece junto com os avisos de contexto e de limite. Sem sessões, uma versão grande do robô ocupa a Visão geral.

## Protetor de tela

![Protetor de tela](../img/protetor-de-tela.png)

Depois de 5 min (ajustável) sem toque e sem nada acontecendo, a tela escurece para 12% e mostra o robô dormindo com um relógio que muda de lugar a cada minuto. Mais 30 min assim e o backlight apaga.

"Nada acontecendo" quer dizer: nenhuma sessão trabalhando, em 2º plano ou esperando você, nenhuma aprovação pendente, nenhuma faixa de aviso ou moldura de alerta na tela.

- Tocar na tela acorda. Esse primeiro toque não aperta nada por baixo.
- Uma sessão começando a trabalhar, um pedido de aprovação, uma tarefa longa terminando ou um aviso de limite/contexto acordam sozinhos.
- Entrar e sair do protetor não grava na flash.

## Várias máquinas

<p>
  <img src="../img/maquinas-visao-geral.png" alt="Visão geral com duas máquinas" width="300">
</p>

Cada computador com o Claude Code manda o próprio estado com um nome. Cada cartão da Visão geral mostra, na ponta direita da segunda linha, uma etiqueta colorida com o nome da máquina, mesmo quando há uma só (nomes longos terminam em "..."). Execuções e Pendente somam todas; os limites são da conta (vale a leitura mais nova) e a aba Consumo soma os custos das máquinas.

A placa guarda até **6 vagas** (cada computador ocupa uma para o Claude e outra para o GPT, se usar o Codex) e mostra até **10 sessões**. Uma máquina a mais ocupa a vaga da que está calada há mais tempo. Como configurar em [Ligar o Claude Code](collector.md#várias-máquinas).

## GPT (Codex)

Sessões do Codex CLI da OpenAI também podem aparecer, com a etiqueta **GPT** e os limites da assinatura do ChatGPT no lugar da linha de contadores. Ver [GPT](codex.md).

## Configurações

![Configurações](../img/configuracoes.png)

Toque na engrenagem do canto superior direito: brilho, tempo para o protetor de tela, tempo para apagar, apagar a tela agora, Wi-Fi atual (rede, sinal, IP), trocar de rede, versão do firmware, tempo ligada e a senha de atualização (OTA). Detalhes em [Wi-Fi e configurações](wifi.md#tela-de-configurações).

## Atualização sem cabo

![Atualização na tela da placa](../img/ota-tela.png)

Depois da primeira gravação por cabo, as versões novas vão pela rede, pela Arduino IDE ou pelo navegador. Se a versão nova não iniciar ou não conectar ao Wi-Fi, a placa volta para a anterior. Veja [Firmware](firmware.md#atualizar-pela-rede-ota).

## Prévia no navegador

![Prévia no navegador](../img/preview-navegador.png)

`collector/public/preview.html` mostra uma aproximação da tela no navegador, útil para testar sem a placa. Veja [Como contribuir](contributing.md#testar-sem-a-placa).

#pragma once
// Dados recebidos de GET /usage (ver collector/README.md). Sem dependência de Arduino, para testar no PC.
#include <stdint.h>
#include <stdbool.h>

#define MON_MAX_RUNS 10      // execuções mostradas, somando todas as máquinas (cada coletor manda até 4)
#define MON_MAX_MACHINES 6   // vagas: uma por computador e por provedor (Claude e GPT contam separado)
#define MON_MACHINE_LEN 24

#define MON_PROV_CLAUDE 0    // Claude Code (o padrão; coletor antigo não manda "provider")
#define MON_PROV_GPT    1    // Codex CLI da OpenAI ("provider": "gpt")

typedef struct {
    bool present;
    float pct;
    bool expired;
    int64_t resets_at;      // epoch s; 0 = desconhecido
} MonWindow;

typedef struct {
    char name[48];
    char project[32];
    char model[20];
    char status[12];        // working | waiting | background | idle | error | ended
    int agents;
    int32_t elapsed_s;      // -1 = não está trabalhando
    int32_t idle_s;

    // Tela de detalhes (toque no card). Números: -1 = desconhecido.
    char id[12];            // começo do session_id, para achar a mesma sessão a cada atualização
    float ctx_pct;          // % da janela de contexto (o mesmo número que o Claude Code mostra)
    int32_t ctx_size;       // tamanho da janela de contexto em tokens
    int32_t in_tok;         // tokens no contexto agora
    int32_t out_tok;        // tokens da última resposta
    int32_t cache_read;     // tokens lidos do cache na última chamada
    int cache_hit;          // % de acerto do cache na sessão
    float cost;             // US$
    int32_t dur_s, api_s;   // tempo de sessão e tempo esperando a API
    int32_t add, del;       // linhas adicionadas/removidas
    char effort[8];
    int8_t think;           // -1 desconhecido, 0 não, 1 sim
    bool fast;
    char mode[20];          // modo de permissão (acceptEdits, plan...)
    char repo[44];
    char branch[44];
    int pr;
    char ver[14];
    char agent[32];         // --agent
    char types[64];         // tipos dos subagentes ativos
    char tool[32];          // última ferramenta usada
    int32_t tool_ago_s;
    int prompts, tools;
    int32_t age_s;          // desde quando o monitor viu a sessão pela primeira vez
    char msg[124];          // aprovação pendente desta sessão
    int bg_n;               // tarefas em segundo plano (shells, subagentes, monitores...)
    char bg[124];           // resumo delas, ex.: "2 shells: npm run dev, tail -f app.log"
    int crons;              // agendamentos da sessão
    int8_t machine;         // índice em MonitorData.machines (-1 = desconhecida)
} MonRun;

// Um computador que manda dados para a placa (campo "machine" do JSON).
typedef struct {
    char name[MON_MACHINE_LEN];
    uint8_t color;          // índice na paleta de cores das máquinas (ui.cpp)
    bool online;            // mandou dados há pouco (MON_OFFLINE_S em monitor_merge.h)
    int64_t last_s;         // quando mandou pela última vez (mesmo relógio de server_now)
    int run_count;          // execuções desta máquina em runs[]
    uint8_t provider;       // MON_PROV_*: o GPT de um computador aparece como "máquina" à parte
} MonMachine;

// Aba Consumo: resumo do histórico guardado pelo coletor ("hist" no JSON). -1 = sem dado.
typedef struct {
    bool has;               // o coletor já tem algum histórico
    int8_t day[7];          // pico diário do limite de 5 horas (%), do mais antigo ao de hoje
    int8_t hour[24];        // pico do limite de 5 horas por hora de hoje (%), 0h..23h
    float day_cost[7];      // custo por dia (US$), mesma ordem de day
    float today, week;      // custo de hoje e dos últimos 7 dias (US$)
    int8_t wd;              // dia da semana de hoje (0 = domingo)
    int8_t hr;              // hora local quando o coletor enviou
} MonHist;

typedef struct {
    bool valid;             // já recebeu ao menos uma resposta
    bool net_ok;            // a última consulta deu certo
    uint32_t net_fail_s;    // há quanto tempo as consultas falham (0 se ok)
    uint32_t fetched_ms;    // millis() quando a resposta chegou
    int64_t server_now;     // relógio do serviço (epoch s)
    int32_t tz_offset_s;    // fuso do PC, para mostrar horas locais

    bool has_obs;
    int64_t observed_at;
    bool stale;
    MonWindow five, week;

    char machine[MON_MACHINE_LEN];   // quem mandou (só nos dados de uma máquina, antes de juntar)
    uint8_t provider;       // MON_PROV_* de quem mandou (só antes de juntar)

    // Limites da assinatura do GPT (Codex), à parte dos do Claude (has_obs/five/week acima).
    bool gpt_seen;          // algum computador já mandou dados do GPT
    bool gpt_has_obs;
    int64_t gpt_observed_at;
    MonWindow gpt_five, gpt_week;
    int runs_total, agents_total, pending_total;
    int machines_total;     // máquinas online com alguma sessão
    int machine_count;      // máquinas na lista (online e offline recentes)
    MonMachine machines[MON_MAX_MACHINES];
    int run_count;
    MonRun runs[MON_MAX_RUNS];

    char pending_name[48];
    char pending_msg[96];

    bool has_last;
    char last_name[48];
    char last_model[20];
    float last_ctx_pct;     // < 0 = desconhecido
    long last_in_tokens, last_out_tokens;
    float last_cost;

    MonHist hist;

    char net_info[64];      // IP da placa / endereço do serviço
} MonitorData;

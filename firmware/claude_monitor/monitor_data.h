#pragma once
// Dados recebidos de GET /usage (ver collector/README.md). Sem dependência de Arduino, para testar no PC.
#include <stdint.h>
#include <stdbool.h>

#define MON_MAX_RUNS 4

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
    char status[10];        // working | waiting | idle | error | ended
    int agents;
    int32_t elapsed_s;      // -1 = não está trabalhando
    int32_t idle_s;
} MonRun;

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

    int runs_total, agents_total, pending_total;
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

    char net_info[64];      // IP da placa / endereço do serviço
} MonitorData;

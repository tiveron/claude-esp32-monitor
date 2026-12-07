#pragma once
// Leitura de um item de "runs" do JSON (ArduinoJson 7). Separado do .ino para testar no PC.
#include <ArduinoJson.h>
#include <string.h>
#include "monitor_data.h"

static inline void mon_copy_str(char *dst, size_t n, JsonVariantConst v) {
    const char *s = v.is<const char *>() ? v.as<const char *>() : "";
    strncpy(dst, s, n - 1);
    dst[n - 1] = 0;
}

static inline int32_t mon_int(JsonVariantConst v) {
    return v.isNull() ? -1 : v.as<int32_t>();
}

static inline void mon_parse_run(MonRun &m, JsonVariantConst r) {
    memset(&m, 0, sizeof(m));
    mon_copy_str(m.name, sizeof(m.name), r["name"]);
    mon_copy_str(m.project, sizeof(m.project), r["project"]);
    mon_copy_str(m.model, sizeof(m.model), r["model"]);
    mon_copy_str(m.status, sizeof(m.status), r["status"]);
    m.agents = r["agents"] | 0;
    m.elapsed_s = mon_int(r["elapsed_s"]);
    m.idle_s = mon_int(r["idle_s"]);

    mon_copy_str(m.id, sizeof(m.id), r["id"]);
    m.ctx_pct = r["ctx_pct"].isNull() ? -1.0f : r["ctx_pct"].as<float>();
    m.ctx_size = mon_int(r["ctx_size"]);
    m.in_tok = mon_int(r["in_tok"]);
    m.out_tok = mon_int(r["out_tok"]);
    m.cache_read = mon_int(r["cache_read"]);
    m.cache_hit = mon_int(r["cache_hit"]);
    m.cost = r["cost"].isNull() ? -1.0f : r["cost"].as<float>();
    m.dur_s = mon_int(r["dur_s"]);
    m.api_s = mon_int(r["api_s"]);
    m.add = mon_int(r["add"]);
    m.del = mon_int(r["del"]);
    mon_copy_str(m.effort, sizeof(m.effort), r["effort"]);
    m.think = r["think"].isNull() ? -1 : (r["think"].as<bool>() ? 1 : 0);
    m.fast = r["fast"] | false;
    mon_copy_str(m.mode, sizeof(m.mode), r["mode"]);
    mon_copy_str(m.repo, sizeof(m.repo), r["repo"]);
    mon_copy_str(m.branch, sizeof(m.branch), r["branch"]);
    m.pr = mon_int(r["pr"]);
    mon_copy_str(m.ver, sizeof(m.ver), r["ver"]);
    mon_copy_str(m.agent, sizeof(m.agent), r["agent"]);
    mon_copy_str(m.types, sizeof(m.types), r["types"]);
    mon_copy_str(m.tool, sizeof(m.tool), r["tool"]);
    m.tool_ago_s = mon_int(r["tool_ago_s"]);
    m.prompts = r["prompts"] | 0;
    m.tools = r["tools"] | 0;
    m.age_s = mon_int(r["age_s"]);
    mon_copy_str(m.msg, sizeof(m.msg), r["msg"]);
    m.bg_n = r["bg_n"] | 0;
    mon_copy_str(m.bg, sizeof(m.bg), r["bg"]);
    m.crons = r["crons"] | 0;
    m.machine = -1;
}

// Resumo do histórico ("hist"). Sem o campo (coletor antigo), has = false.
static inline void mon_parse_hist(MonHist &h, JsonVariantConst j) {
    memset(&h, 0, sizeof(h));
    for (int i = 0; i < 7; i++) h.day[i] = -1;
    for (int i = 0; i < 24; i++) h.hour[i] = -1;
    h.wd = -1;
    h.hr = -1;
    if (j.isNull()) return;
    h.has = j["has"] | false;
    auto pct = [](JsonVariantConst v) -> int8_t {
        if (v.isNull()) return -1;
        int p = v.as<int>();
        return (int8_t)(p < 0 ? -1 : p > 100 ? 100 : p);
    };
    JsonArrayConst d = j["d"], hr = j["h"], dc = j["dc"];
    for (int i = 0; i < 7 && i < (int)d.size(); i++) h.day[i] = pct(d[i]);
    for (int i = 0; i < 24 && i < (int)hr.size(); i++) h.hour[i] = pct(hr[i]);
    for (int i = 0; i < 7 && i < (int)dc.size(); i++) h.day_cost[i] = dc[i] | 0.0f;
    h.today = j["today"] | 0.0f;
    h.week = j["week"] | 0.0f;
    h.wd = j["wd"].isNull() ? -1 : (int8_t)(j["wd"].as<int>() % 7);
    h.hr = j["hr"].isNull() ? -1 : (int8_t)(j["hr"].as<int>() % 24);
}

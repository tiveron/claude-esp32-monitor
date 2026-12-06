#!/usr/bin/env node
// Teste avulso da leitura direta da conta (o server.mjs já faz isso sozinho a cada 5 min).
// Uso: node usage-poller.mjs   -> mostra os percentuais lidos, sem enviar nada.
import { fetchUsage } from './lib/oauth-usage.mjs';
try {
  const u = await fetchUsage();
  console.log(`5h ${Math.round(u.five_hour?.pct ?? 0)}% · semana ${Math.round(u.seven_day?.pct ?? 0)}%`);
} catch (e) {
  console.log('erro:', e.message);
  process.exitCode = 1;
}

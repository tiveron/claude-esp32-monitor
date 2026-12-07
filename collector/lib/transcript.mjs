// Leitura do transcript do Claude Code (JSONL) para os hooks do relay.mjs.
import fs from 'node:fs';

// Último uso de tokens da conversa principal, lido do fim do transcript (JSONL).
// Só o final do arquivo (até 256 KB): rápido mesmo em sessões longas.
export function lastUsage(file, maxBytes = 256 * 1024) {
  let fd;
  try {
    fd = fs.openSync(file, 'r');
    const size = fs.fstatSync(fd).size;
    const len = Math.min(size, maxBytes);
    const buf = Buffer.alloc(len);
    fs.readSync(fd, buf, 0, len, size - len);
    const lines = buf.toString('utf8').split('\n');
    for (let i = lines.length - 1; i >= 0; i--) {
      const line = lines[i];
      if (!line.includes('"usage"')) continue;
      let e;
      try { e = JSON.parse(line); } catch { continue; } // primeira linha pode estar cortada
      const m = e.message;
      if (e.type !== 'assistant' || e.isSidechain || !m?.usage || m.model === '<synthetic>') continue;
      const u = m.usage;
      const cacheRead = u.cache_read_input_tokens ?? 0;
      return {
        model_id: m.model ?? null,
        in_tok: (u.input_tokens ?? 0) + (u.cache_creation_input_tokens ?? 0) + cacheRead,
        out_tok: u.output_tokens ?? 0,
        cache_read: cacheRead,
      };
    }
  } catch {
    // sem transcript ou sem permissão: segue sem esses dados
  } finally {
    if (fd !== undefined) try { fs.closeSync(fd); } catch {}
  }
  return null;
}

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { resolveBoard } from '../lib/board.mjs';

const tmp = () => fs.mkdtempSync(path.join(os.tmpdir(), 'board-'));
const counter = (answers) => { const f = async () => { f.n++; return answers.shift() ?? null; }; f.n = 0; return f; };

test('IP e nomes comuns passam direto', async () => {
  const r = await resolveBoard('http://192.168.31.156/', { dir: tmp() });
  assert.equal(r.url, 'http://192.168.31.156');
  assert.equal((await resolveBoard('http://placa.lan', { dir: tmp() })).url, 'http://placa.lan');
});

test('.local resolvido uma vez e guardado', async () => {
  const dir = tmp();
  const lookup = counter(['192.168.31.156']);
  const a = await resolveBoard('http://claude-monitor.local', { dir, lookup, wsl: false, now: 1000 });
  assert.deepEqual(a, { url: 'http://192.168.31.156', ip: '192.168.31.156', cached: false });
  const b = await resolveBoard('http://claude-monitor.local', { dir, lookup, wsl: false, now: 1001 });
  assert.equal(b.cached, true);
  assert.equal(lookup.n, 1);
});

test('no WSL pergunta ao Windows quando o Linux não resolve', async () => {
  const dir = tmp();
  const lookup = counter([null]);
  const winLookup = counter(['192.168.31.200']);
  const r = await resolveBoard('http://claude-monitor.local:80', { dir, lookup, winLookup, wsl: true, now: 1 });
  assert.equal(r.ip, '192.168.31.200');
  assert.equal(winLookup.n, 1);
  // fora do WSL não chama o Windows
  const w2 = counter(['x']);
  assert.equal(await resolveBoard('http://outra.local', { dir: tmp(), lookup: counter([null]), winLookup: w2, wsl: false, now: 1 }), null);
  assert.equal(w2.n, 0);
});

test('nome não achado espera antes de tentar de novo', async () => {
  const dir = tmp();
  const lookup = counter([null, null, '10.0.0.9']);
  const o = { dir, lookup, wsl: false };
  assert.equal(await resolveBoard('http://claude-monitor.local', { ...o, now: 100 }), null);
  assert.equal(await resolveBoard('http://claude-monitor.local', { ...o, now: 130 }), null);
  assert.equal(lookup.n, 1);
  assert.equal(await resolveBoard('http://claude-monitor.local', { ...o, now: 170 }), null);
  assert.equal((await resolveBoard('http://claude-monitor.local', { ...o, now: 240 })).ip, '10.0.0.9');
});

test('busca forçada acha o IP novo e respeita o intervalo', async () => {
  const dir = tmp();
  const lookup = counter(['10.0.0.1', '10.0.0.2', '10.0.0.3']);
  const o = { dir, lookup, wsl: false };
  await resolveBoard('http://claude-monitor.local', { ...o, now: 0 });
  const early = await resolveBoard('http://claude-monitor.local', { ...o, now: 30, force: true });
  assert.equal(early.ip, '10.0.0.1');   // ainda dentro do intervalo
  const later = await resolveBoard('http://claude-monitor.local', { ...o, now: 500, force: true });
  assert.equal(later.ip, '10.0.0.2');
  // placa sumiu: mantém o último IP
  const gone = await resolveBoard('http://claude-monitor.local', { dir, lookup: counter([null]), wsl: false, now: 1000, force: true });
  assert.equal(gone.ip, '10.0.0.2');
});

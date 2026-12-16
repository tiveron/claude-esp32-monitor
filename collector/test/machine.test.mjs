import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { cleanName, hostName, machineName, saveMachineName } from '../lib/machine.mjs';

const tmp = () => fs.mkdtempSync(path.join(os.tmpdir(), 'machine-'));

test('sem configuração, usa o nome do computador sem o domínio', () => {
  assert.equal(machineName({ dir: tmp(), env: {}, host: 'DESKTOP-ABC123.lan' }), 'DESKTOP-ABC123');
  assert.equal(hostName(''), 'PC');
});

test('apelido do config.json e da variável de ambiente', () => {
  const dir = tmp();
  assert.equal(saveMachineName(dir, '  PC   casa '), 'PC casa');
  assert.equal(machineName({ dir, env: {}, host: 'x' }), 'PC casa');
  assert.equal(machineName({ dir, env: { CLAUDE_MONITOR_NAME: 'Notebook' }, host: 'x' }), 'Notebook');
  saveMachineName(dir, '');   // volta ao hostname
  assert.equal(machineName({ dir, env: {}, host: 'meu-pc' }), 'meu-pc');
});

test('nome longo é cortado sem quebrar acentos (cabe nos 23 bytes da placa)', () => {
  const n = cleanName('Computador do escritório principal');
  assert.ok([...n].length <= 20);
  assert.ok(Buffer.byteLength(n) <= 23);
  assert.equal(cleanName('ãããããããããããããããããããã').length, 11);
  assert.equal(cleanName('   '), null);
});

test('no Windows, sem apelido, o hostname ganha " Win" (o WSL tem o mesmo nome)', () => {
  const dir = tmp();
  assert.equal(machineName({ dir, env: {}, host: 'DESKTOP-ABC', platform: 'win32' }), 'DESKTOP-ABC Win');
  assert.equal(machineName({ dir, env: {}, host: 'DESKTOP-ABC', platform: 'linux' }), 'DESKTOP-ABC');
  saveMachineName(dir, 'PC casa');
  assert.equal(machineName({ dir, env: {}, host: 'DESKTOP-ABC', platform: 'win32' }), 'PC casa');
});

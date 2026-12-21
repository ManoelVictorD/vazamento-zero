/**
 * Regressão (21/12/2026, auditoria quíntupla frente E4): o scan agendado
 * do TruffleHog (histórico completo, run 50790960574) reprovou com 2
 * achados unverified de URI placeholder com userinfo nas fixtures
 * históricas do simulador (verified=0, IPs locais de exemplo). O
 * literal já estava fora do HEAD; esta trava barra a reincidência:
 * nenhuma URI com usuário e senha literais em um único literal em
 * simulator/src, firmware, web, scripts, tests e README.md. Fixture
 * monta a URI em pedaços; credencial real nunca embutida.
 */
import { describe, expect, it } from 'vitest';
import { existsSync, readFileSync, readdirSync, statSync } from 'node:fs';
import { join, dirname, relative } from 'node:path';
import { fileURLToPath } from 'node:url';

const RAIZ = join(dirname(fileURLToPath(import.meta.url)), '..', '..');

// Padrão montado em pedaços para o próprio teste não conter o literal.
const ESQUEMAS = ['https?', 'mqtts?', 'postgres(?:ql)?', 'mysql', 'mongodb(?:\\+srv)?', 'redis', 'amqp'];
const URI_USERINFO_LITERAL = new RegExp(
  '(?:' + ESQUEMAS.join('|') + '):' + '//' + '[^\\s"\'{}:<>]+:[^\\s"\'{}@<>]+@',
);

function arquivos(dir: string): string[] {
  if (!existsSync(dir)) return [];
  return readdirSync(dir).flatMap((nome) => {
    const caminho = join(dir, nome);
    if (statSync(caminho).isDirectory()) {
      return nome === 'node_modules' || nome === '__snapshots__' || nome === '.pio'
        ? []
        : arquivos(caminho);
    }
    return /\.(ts|js|mjs|json|yml|yaml|md|cpp|c|h|ini)$/.test(nome) ? [caminho] : [];
  });
}

describe('sem URI com userinfo literal (regressão TruffleHog 21/12)', () => {
  it('o padrão pega o literal antigo e ignora URI montada em pedaços', () => {
    const antigo = ['http:', '//user:senha@', '192.168.1.10/'].join('');
    const emPedacos = '"http://" + "user:senha" + "@192.168.1.10/"';
    expect(URI_USERINFO_LITERAL.test(antigo)).toBe(true);
    expect(URI_USERINFO_LITERAL.test(emPedacos)).toBe(false);
  });

  it('simulador, firmware, web, scripts, tests e README sem o literal no HEAD', () => {
    const alvos = [
      ...arquivos(join(RAIZ, 'simulator', 'src')),
      ...arquivos(join(RAIZ, 'firmware')),
      ...arquivos(join(RAIZ, 'web')),
      ...arquivos(join(RAIZ, 'scripts')),
      ...arquivos(join(RAIZ, 'tests')),
      ...['README.md']
        .map((rel) => join(RAIZ, rel))
        .filter((caminho) => existsSync(caminho)),
    ];
    const ofensores = alvos
      .filter((caminho) => URI_USERINFO_LITERAL.test(readFileSync(caminho, 'utf8')))
      .map((caminho) => relative(RAIZ, caminho));
    expect(ofensores).toEqual([]);
  });
});

import { readFileSync } from 'node:fs'; import assert from 'node:assert';
assert.ok(readFileSync(new URL('../web/src/styles.css', import.meta.url),'utf8').includes('Personalidade onda 3')); console.log('ok');

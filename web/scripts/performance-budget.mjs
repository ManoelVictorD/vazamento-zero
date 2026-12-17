// performance-budget.mjs — orcamento de performance medido (A86,
// auditoria quintupla 17/12/2026). Mede o tamanho gzip real dos
// artefatos de web/dist (build de producao) e reprova acima do
// budget. Ratchet: budgets fixados sobre a medicao de 17/12/2026
// (JS gzip 9.25 kB, CSS gzip 1.53 kB, HTML gzip 1.04 kB, total
// ~11.8 kB) com margem de ~35%; so sobem com justificativa no PR,
// nunca automaticamente. Meta registrada: total gzip <= 12 kB.
import { readdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { gzipSync } from "node:zlib";

export const PERFORMANCE_BUDGET = {
  // bytes gzip por tipo de artefato e total (budget que reprova)
  js: 12 * 1024,
  css: 3 * 1024,
  html: 2 * 1024,
  total: 16 * 1024,
};

const dist = join(dirname(fileURLToPath(import.meta.url)), "..", "dist");

// Sem check-then-use (js/file-system-race): o tipo vem do Dirent da
// propria listagem e a leitura abre o arquivo direto; dist ausente
// falha na listagem, sem existsSync/statSync antes de operar.
function arquivos(dir) {
  let entradas;
  try {
    entradas = readdirSync(dir, { withFileTypes: true });
  } catch {
    console.error("ERRO: web/dist nao existe — rode `npm run build` antes do budget.");
    process.exit(2);
  }
  return entradas.flatMap((e) => {
    const p = join(dir, e.name);
    return e.isDirectory() ? arquivos(p) : e.isFile() ? [p] : [];
  });
}

const medido = { js: 0, css: 0, html: 0, outros: 0 };
for (const arquivo of arquivos(dist)) {
  const gzip = gzipSync(readFileSync(arquivo), { level: 9 }).length;
  const tipo = arquivo.endsWith(".js") ? "js"
    : arquivo.endsWith(".css") ? "css"
    : arquivo.endsWith(".html") ? "html" : "outros";
  medido[tipo] += gzip;
  console.log(`${arquivo.slice(dist.length + 1)}: gzip ${gzip} bytes`);
}
const total = medido.js + medido.css + medido.html + medido.outros;
console.log(`performance budget medido (gzip): js=${medido.js} css=${medido.css} ` +
  `html=${medido.html} outros=${medido.outros} total=${total}`);
console.log(`performance budget limite (gzip): js=${PERFORMANCE_BUDGET.js} ` +
  `css=${PERFORMANCE_BUDGET.css} html=${PERFORMANCE_BUDGET.html} total=${PERFORMANCE_BUDGET.total}`);

let falhas = 0;
for (const tipo of ["js", "css", "html"]) {
  if (medido[tipo] > PERFORMANCE_BUDGET[tipo]) {
    console.error(`BUDGET ESTOURADO: ${tipo} ${medido[tipo]} > ${PERFORMANCE_BUDGET[tipo]} bytes gzip`);
    falhas += 1;
  }
}
if (total > PERFORMANCE_BUDGET.total) {
  console.error(`BUDGET ESTOURADO: total ${total} > ${PERFORMANCE_BUDGET.total} bytes gzip`);
  falhas += 1;
}
if (falhas > 0) process.exit(1);
console.log("OK: performance dentro do budget medido.");

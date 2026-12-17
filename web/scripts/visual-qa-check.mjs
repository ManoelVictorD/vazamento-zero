// visual-qa-check.mjs — QA visual em 3 viewports (A94/A95/A96,
// auditoria quintupla 17/12/2026): desktop 1440, tablet 768 e
// mobile 390. Em cada viewport: screenshot (gravado em --out para
// leitura humana), zero overflow horizontal, console/pageerror
// silenciosos e estados da UI exercitados de verdade:
//   carregando (loading skeleton no HTML inicial, some apos render)
//   vazio (empty: "Nenhum evento ainda" antes de avancar o tempo)
//   erro (error: bypass recusado com a valvula fechada manualmente)
// Falha (exit 1) em qualquer violacao; exit 2 sem navegador.
import { execSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, writeFileSync } from "node:fs";
import { homedir, tmpdir } from "node:os";
import { join } from "node:path";
import { chromium } from "playwright-core";

const arg = (name, fallback) =>
  process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : fallback;
const url = arg("--url", "http://127.0.0.1:4173/");
// Diretorio temporario seguro (mkdtemp: nome aleatorio, modo 0700) —
// caminho previsivel em tmpdir e o achado js/insecure-temporary-file.
const outArg = arg("--out", null);
const outDir = outArg ?? mkdtempSync(join(tmpdir(), "vazamento-zero-visual-qa-"));
if (outArg) mkdirSync(outDir, { recursive: true });

function findChrome() {
  if (process.env.CHROME_PATH && existsSync(process.env.CHROME_PATH)) return process.env.CHROME_PATH;
  const cache = join(homedir(), ".cache", "ms-playwright");
  try {
    for (const entry of readdirSync(cache)) {
      if (entry.startsWith("chromium_headless_shell-")) {
        const p = join(cache, entry, "chrome-headless-shell-linux64", "chrome-headless-shell");
        if (existsSync(p)) return p;
      }
      if (entry.startsWith("chromium-")) {
        const p = join(cache, entry, "chrome-linux", "chrome");
        if (existsSync(p)) return p;
      }
    }
  } catch { /* cache ausente */ }
  for (const name of ["google-chrome-stable", "google-chrome", "chromium", "chromium-browser"]) {
    try {
      const found = execSync(`command -v ${name}`, { encoding: "utf8", stdio: ["ignore", "pipe", "ignore"] }).trim();
      if (found) return found;
    } catch { /* proximo */ }
  }
  return null;
}

const executablePath = findChrome();
if (!executablePath) {
  console.error("ERRO: nenhum Chrome/Chromium encontrado (CHROME_PATH, cache Playwright ou PATH).");
  process.exit(2);
}

// Estado carregando: o HTML servido traz o skeleton antes do JS rodar.
const htmlInicial = await (await fetch(url)).text();
let falhas = 0;
const checa = (nome, ok, detalhe = "") => {
  console.log(`${ok ? "OK  " : "FALHA"} ${nome}${detalhe ? ` — ${detalhe}` : ""}`);
  if (!ok) falhas += 1;
};
checa("estado carregando (loading skeleton no HTML inicial)",
  htmlInicial.includes("loading-skeleton") && htmlInicial.includes("Carregando o simulador"));

const VIEWPORTS = [
  { rotulo: "desktop", width: 1440, height: 900 },
  { rotulo: "tablet", width: 768, height: 1024 },
  { rotulo: "mobile", width: 390, height: 844 },
];

const browser = await chromium.launch({
  executablePath,
  args: ["--no-sandbox", "--disable-gpu", "--disable-dev-shm-usage", "--no-first-run"],
});
try {
  for (const vp of VIEWPORTS) {
    const page = await browser.newPage({ viewport: { width: vp.width, height: vp.height } });
    const mensagens = [];
    page.on("console", (msg) => mensagens.push(`console ${msg.type()}: ${msg.text()}`));
    page.on("pageerror", (err) => mensagens.push(`pageerror: ${err.message}`));
    page.on("requestfailed", (req) => mensagens.push(`requestfailed: ${req.url()}`));
    await page.goto(url, { waitUntil: "load", timeout: 30000 });
    await page.waitForFunction(
      () => document.body.textContent.includes("Vazamento Zero") &&
        document.body.textContent.includes("Simulador"),
      { timeout: 15000 },
    );
    // Carregando some depois do render (sem skeleton preso).
    const skeletonRestante = await page.evaluate(
      () => document.querySelectorAll(".loading-skeleton").length,
    );
    checa(`${vp.rotulo} ${vp.width}px: skeleton removido apos render`, skeletonRestante === 0);
    // Estado vazio: nenhum evento antes de avancar o tempo.
    const vazio = await page.evaluate(
      () => document.body.textContent.includes("Nenhum evento ainda"),
    );
    checa(`${vp.rotulo}: estado vazio (empty) dos eventos`, vazio);
    // Estado de erro: fechar manualmente e pedir bypass = recusado.
    await page.evaluate(() => {
      const btn = [...document.querySelectorAll("button")]
        .find((b) => b.textContent.trim() === "Fechar agora (manual)");
      btn?.click();
    });
    await page.evaluate(() => {
      const btn = [...document.querySelectorAll("button")]
        .find((b) => b.textContent.trim() === "Bypass 60 min (irrigação)");
      btn?.click();
    });
    const erro = await page.evaluate(
      () => /Bypass recusado|Não reabriu/.test(document.body.textContent),
    );
    checa(`${vp.rotulo}: estado erro (error) com recuperacao visivel`, erro);
    // Overflow horizontal zero + elementos fora da viewport nomeados.
    const overflow = await page.evaluate(() => {
      const largura = document.documentElement.clientWidth;
      const fora = [...document.querySelectorAll("*")]
        .map((e) => ({ tag: e.tagName, cls: String(e.className).slice(0, 40),
          right: Math.round(e.getBoundingClientRect().right) }))
        .filter((e) => e.right > largura + 1)
        .slice(0, 5);
      return { px: document.documentElement.scrollWidth - largura, fora };
    });
    checa(`${vp.rotulo}: zero overflow horizontal`, overflow.px <= 1,
      `overflow=${overflow.px}px fora=${JSON.stringify(overflow.fora)}`);
    const shot = await page.screenshot({ type: "png", fullPage: false });
    const arquivo = join(outDir, `vazamento-zero-${vp.rotulo}-${vp.width}.png`);
    writeFileSync(arquivo, shot);
    checa(`${vp.rotulo}: screenshot gravado e nao-branco`, shot.length > 5000,
      `${arquivo} (${shot.length} bytes)`);
    checa(`${vp.rotulo}: console/pageerror silenciosos`, mensagens.length === 0,
      mensagens.join(" | "));
    await page.close();
  }
} finally {
  await browser.close();
}
if (falhas > 0) {
  console.error(`VISUAL-QA NAO PASSA: ${falhas} falha(s).`);
  process.exit(1);
}
console.log("OK: visual-qa desktop+tablet+mobile, estados carregando/vazio/erro, console zero.");

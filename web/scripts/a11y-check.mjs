// a11y-check.mjs — elevação 16/12/2026: axe-core (acessibilidade),
// responsivo (sem overflow horizontal) e visual smoke (screenshot
// não-branco) sobre o site construído, no Chromium do ambiente
// (mesma descoberta de navegador do console-check.mjs, A39).
// Falha com qualquer violação axe serious/critical.
import { execSync } from "node:child_process";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { homedir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const url = process.argv.includes("--url")
  ? process.argv[process.argv.indexOf("--url") + 1]
  : "http://127.0.0.1:4173/";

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
    } catch { /* próximo */ }
  }
  return null;
}

const executablePath = findChrome();
if (!executablePath) {
  console.error("ERRO: nenhum Chrome/Chromium encontrado (CHROME_PATH, cache Playwright ou PATH).");
  process.exit(2);
}
const axeSource = readFileSync(
  join(dirname(fileURLToPath(import.meta.url)), "..", "node_modules", "axe-core", "axe.min.js"),
  "utf8",
);
const browser = await chromium.launch({
  executablePath,
  args: ["--no-sandbox", "--disable-gpu", "--disable-dev-shm-usage", "--no-first-run"],
});
let falhas = 0;
try {
  for (const viewport of [{ width: 1280, height: 800 }, { width: 390, height: 844 }]) {
    const page = await browser.newPage({ viewport });
    await page.goto(url, { waitUntil: "load", timeout: 30000 });
    await page.waitForFunction(
      () => document.body.textContent.includes("Vazamento Zero"),
      { timeout: 15000 },
    );
    await page.evaluate(axeSource);
    const resultado = await page.evaluate(async () => {
      const r = await window.axe.run(document, {
        runOnly: { type: "tag", values: ["wcag2a", "wcag2aa", "wcag21a", "wcag21aa"] },
      });
      return r.violations.map((v) => ({ id: v.id, impact: v.impact, nodes: v.nodes.length }));
    });
    const graves = resultado.filter((v) => v.impact === "serious" || v.impact === "critical");
    console.log(`viewport ${viewport.width}x${viewport.height}: axe violações=${resultado.length} graves=${graves.length}`);
    for (const v of resultado) console.log(`  [${v.impact}] ${v.id} (${v.nodes} nós)`);
    if (graves.length > 0) falhas += graves.length;
    const overflow = await page.evaluate(
      () => document.documentElement.scrollWidth - document.documentElement.clientWidth,
    );
    console.log(`  overflow horizontal: ${overflow}px`);
    if (overflow > 1) {
      const culpados = await page.evaluate(() =>
        [...document.querySelectorAll("*")]
          .map((e) => ({ tag: e.tagName, cls: e.className?.toString().slice(0, 40), right: Math.round(e.getBoundingClientRect().right), w: Math.round(e.getBoundingClientRect().width) }))
          .filter((e) => e.right > document.documentElement.clientWidth + 1)
          .slice(0, 10),
      );
      console.log(`  elementos além da viewport: ${JSON.stringify(culpados)}`);
    }
    if (overflow > 1) falhas += 1;
    const shot = await page.screenshot({ type: "png" });
    console.log(`  screenshot: ${shot.length} bytes`);
    if (shot.length < 5000) falhas += 1; // página em branco não passa
    await page.close();
  }
} finally {
  await browser.close();
}
if (falhas > 0) {
  console.error(`A11Y/VISUAL NÃO PASSA: ${falhas} falha(s).`);
  process.exit(1);
}
console.log("OK: axe sem violação grave, responsivo sem overflow, visual não-branco.");

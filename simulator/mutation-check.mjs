// mutation-check.mjs — elevação 16/12/2026: mutação dirigida.
// Aplica mutantes nomeados em cópias temporárias de src/ e exige que a
// suíte mate cada um. Mutante vivo = teste fraco = exit 1.
import { cpSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";

const raiz = dirname(fileURLToPath(import.meta.url));
const MUTANTES = [
  ["src/telemetry.ts",
   'if (url.username !== "" || url.password !== "") return false;',
   "if (false) return false;",
   "webhook com userinfo aceito (contorno SSRF)"],
  ["src/telemetry.ts",
   "if (a === 172 && b >= 16 && b <= 31) return true;",
   "if (a === 172) return true;",
   "172/8 inteiro aceito (IP público entra)"],
  ["src/telemetry.ts",
   'if (autoridade.includes("%")) return false;',
   "if (false) return false;",
   "percent-encoding na autoridade aceito"],
  ["src/telemetry.ts",
   "return obj.confirm === true ? { action: \"abrir\", confirm: true } : null;",
   "return { action: \"abrir\", confirm: true };",
   "reabrir válvula sem confirmação"],
];

let vivos = 0;
for (const [arquivo, original, mutado, descricao] of MUTANTES) {
  const tmp = mkdtempSync(join(tmpdir(), "vz-mut-"));
  try {
    cpSync(join(raiz, "src"), join(tmp, "src"), { recursive: true });
    cpSync(join(raiz, "vitest.config.ts"), join(tmp, "vitest.config.ts"));
    cpSync(join(raiz, "tsconfig.json"), join(tmp, "tsconfig.json"));
    cpSync(join(raiz, "package.json"), join(tmp, "package.json"));
    // node_modules por symlink: vitest roda sem reinstalar
    spawnSync("ln", ["-s", join(raiz, "node_modules"), join(tmp, "node_modules")]);
    const alvo = join(tmp, arquivo);
    const fonte = readFileSync(alvo, "utf8");
    if (!fonte.includes(original)) {
      console.error(`ERRO: trecho do mutante não encontrado: ${original}`);
      process.exit(2);
    }
    writeFileSync(alvo, fonte.replace(original, mutado));
    const proc = spawnSync(
      join(raiz, "node_modules", ".bin", "vitest"),
      ["run", "src/telemetry.test.ts", "src/elevacao.test.ts"],
      { cwd: tmp, encoding: "utf8", timeout: 180000 },
    );
    const morto = proc.status !== 0;
    console.log(`${morto ? "MORTO" : "VIVO "} — ${descricao}`);
    if (!morto) vivos += 1;
  } finally {
    rmSync(tmp, { recursive: true, force: true });
  }
}
if (vivos > 0) {
  console.error(`FALHA: ${vivos} mutante(s) vivo(s).`);
  process.exit(1);
}
console.log(`OK: ${MUTANTES.length}/${MUTANTES.length} mutantes mortos.`);

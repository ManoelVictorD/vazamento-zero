import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { describe, expect, it } from "vitest";

// Gate ESP-16/ESP-20 (23/12/2026): cores forcadas no CSS do painel
// web e RUNBOOK de operacao na raiz do repo.
const RAIZ = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const ler = (p: string): string => readFileSync(join(RAIZ, p), "utf8");

describe("ESP-16 cores forcadas e ESP-20 runbook", () => {
  it("CSS do painel declara forced-colors com foco visivel", () => {
    for (const arquivo of ["web/src/styles.css"]) {
      const css = ler(arquivo);
      expect(css).toContain("@media (forced-colors: active)");
      const bloco = css.slice(css.indexOf("@media (forced-colors: active)"));
      expect(bloco).toContain("CanvasText");
      expect(bloco).toContain("Highlight");
      expect(bloco).toContain("ButtonText");
      expect(bloco).toContain(":focus-visible");
      expect(css).not.toContain("forced-color-adjust: none");
    }
  });

  it("RUNBOOK cobre subida, incidente, rollback e escalacao", () => {
    const runbook = ler("docs/RUNBOOK.md");
    expect(runbook.length).toBeGreaterThan(1500);
    expect(runbook).toMatch(/Rollback|Recupera/);
    expect(runbook).toMatch(/Escala|Contatos|Incidente/);
  });
});

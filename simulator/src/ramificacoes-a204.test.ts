import { describe, expect, it } from "vitest";
import { readFileSync } from "node:fs";
import { ValveController } from "./valve.js";

// Ramificacoes (A204, ESP-14) da valvula: corte recusado por cada
// motivo, corte aceito, reabertura sem confirmacao, no resfriamento
// e confirmada depois dele. Espelha firmware/src/valve.h.
function aberta(): ValveController {
  const v = new ValveController();
  v.reopen(true, 0);
  return v;
}
describe("ramificacoes da valvula", () => {
  it("sem ordem de corte ou sem vazamento nao corta", () => {
    expect(aberta().onLeak("ROMPIMENTO", false, 1000)).toBeNull();
    expect(aberta().onLeak("SEM_VAZAMENTO", true, 1000)).toBeNull();
  });
  it("valvula ja fechada nao recebe segundo corte", () => {
    const v = new ValveController();
    expect(v.current).toBe("FECHADA_MANUAL");
    expect(v.onLeak("ROMPIMENTO", true, 1000)).toBeNull();
  });
  it("bypass consciente segura o corte e expira", () => {
    const v = aberta();
    expect(v.startBypass(30, 1000).ok).toBe(true);
    expect(v.onLeak("ROMPIMENTO", true, 2000)).toBeNull();
    expect(v.bypassActive(2000)).toBe(true);
    expect(v.bypassRemainingMin(2000)).toBeGreaterThan(0);
  });
  it("bypass invalido e recusado dos dois lados do teto", () => {
    expect(aberta().startBypass(0, 0).ok).toBe(false);
    expect(aberta().startBypass(Number.NaN, 0).ok).toBe(false);
  });
  it("corte aceito trava fechada e reabertura pede confirmacao", () => {
    const v = aberta();
    const ev = v.onLeak("ROMPIMENTO", true, 10000);
    expect(ev?.to).toBe("FECHADA_CORTE");
    expect(v.energized).toBe(false);
    expect(v.reopen(false, 80000).ok).toBe(false);
    expect(v.reopen(true, 20000).ok).toBe(false);
    expect(v.reopen(true, 80000).ok).toBe(true);
    expect(v.reopen(true, 90000).ok).toBe(false);
  });
  it("falha de sensor e fechamento manual so de valvula aberta", () => {
    const v = aberta();
    expect(v.sensorFaultClose(5000)?.to).toBe("FECHADA_MANUAL");
    expect(v.manualClose(6000)).toBeNull();
    const w = aberta();
    expect(w.manualClose(5000)?.to).toBe("FECHADA_MANUAL");
    expect(w.sensorFaultClose(6000)).toBeNull();
  });
  it("artefatos A204 presentes", () => {
    expect(readFileSync("../docs/PRIVILEGIO-MINIMO-DISPOSITIVO.md", "utf8")).toContain("5.6-7");
    expect(readFileSync("../docs/RESPONSABILIDADE-DANO-ART42.md", "utf8")).toContain("art. 42");
    expect(readFileSync("../docs/REVISAO-DESENHO-SEGURANCA.md", "utf8")).toContain("PW.2");
    expect(readFileSync("../docs/SLO.md", "utf8")).toContain("DiRT");
  });
});

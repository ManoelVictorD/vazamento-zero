import { describe, expect, it } from "vitest";
import { CasaEngine, SCENARIOS, scenarioByKey } from "./engine.js";
import { wasteLiters } from "./history.js";

function runDay(key: Parameters<typeof scenarioByKey>[0], bypass = false) {
  const scenario = scenarioByKey(key);
  const engine = new CasaEngine();
  engine.detector.setAbsenceMode(scenario.absenceMode);
  if (bypass) {
    engine.stepMinutes((m) => scenario.flowAt(m), 350);
    engine.startBypass(90);
    engine.stepMinutes((m) => scenario.flowAt(m), 1440 - 350);
  } else {
    engine.stepMinutes((m) => scenario.flowAt(m), 1440);
  }
  return engine;
}

describe("cenários de 1 dia", () => {
  it("casa normal: sem alerta, sem corte, consumo plausível", () => {
    const e = runDay("normal");
    expect(e.detector.current).toBe("SEM_VAZAMENTO");
    expect(e.valve.isOpen).toBe(true);
    expect(e.history.totalLiters).toBeGreaterThan(100);
    expect(e.history.totalLiters).toBeLessThan(600);
  });

  it("descarga vazando: corta em ~30 min e limita o desperdício do dia", () => {
    const e = runDay("descarga");
    expect(e.valve.current).toBe("FECHADA_CORTE");
    // Sem corte seriam 1,8 L/min × 1440 = 2.592 L só do vazamento.
    expect(e.history.totalLiters).toBeLessThan(wasteLiters(1.8, 1) / 4);
    expect(e.events.some((ev) => ev.kind === "cut")).toBe(true);
  });

  it("microvazamento noturno: alerta, válvula continua aberta", () => {
    const e = runDay("micro-noturno");
    expect(e.events.some((ev) => ev.text.includes("MICROVAZAMENTO_NOTURNO"))).toBe(true);
    expect(e.valve.isOpen).toBe(true);
    expect(e.history.nightLitersTotal).toBeGreaterThan(0);
  });

  it("rompimento: corte rápido, desperdício contido", () => {
    const e = runDay("rompimento");
    expect(e.valve.current).toBe("FECHADA_CORTE");
    const cut = e.events.find((ev) => ev.kind === "cut");
    expect(cut).toBeDefined();
    // Rompe às 10:00 (minuto 600); corte até ~10:05.
    expect(cut?.minuteOfDay).toBeLessThanOrEqual(610);
  });

  it("irrigação sem bypass corta (fluxo contínuo); com bypass, não", () => {
    const semBypass = runDay("irrigacao");
    expect(semBypass.valve.current).toBe("FECHADA_CORTE");
    const comBypass = runDay("irrigacao", true);
    expect(comBypass.valve.isOpen).toBe(true);
  });

  it("ausência: corta poucos minutos após o fluxo começar", () => {
    const e = runDay("ausencia");
    expect(e.valve.current).toBe("FECHADA_CORTE");
    const cut = e.events.find((ev) => ev.kind === "cut");
    expect(cut?.minuteOfDay).toBeLessThanOrEqual(855); // começa 14:00 = 840
  });

  it("após o corte, o consumo para de somar", () => {
    const e = runDay("descarga");
    const before = e.history.totalLiters;
    e.stepMinutes(() => 1.8, 120);
    expect(e.history.totalLiters).toBe(before);
  });

  it("reabertura confirmada volta a passar água", () => {
    const e = runDay("descarga");
    expect(e.reopen(false).ok).toBe(false);
    expect(e.reopen(true).ok).toBe(true);
    const before = e.history.totalLiters;
    e.stepMinutes(() => 2, 5);
    expect(e.history.totalLiters).toBeGreaterThan(before);
  });

  it("todos os cenários têm descrição e vazão dentro do físico", () => {
    for (const s of SCENARIOS) {
      expect(s.description.length).toBeGreaterThan(10);
      for (let m = 0; m < 1440; m += 37) {
        expect(s.flowAt(m)).toBeGreaterThanOrEqual(0);
        expect(s.flowAt(m)).toBeLessThanOrEqual(30);
      }
    }
  });
});

describe("auditoria 13/12 — bypass, reabertura e calendário", () => {
  it("bypass que expira com vazamento em curso corta na expiração", () => {
    const e = new CasaEngine();
    expect(e.startBypass(60).ok).toBe(true);
    // 1,8 L/min: transição FLUXO_CONTINUO aos 30 min, dentro do bypass.
    e.stepMinutes(() => 1.8, 45);
    expect(e.detector.current).toBe("FLUXO_CONTINUO");
    expect(e.valve.isOpen).toBe(true); // bypass consciente ainda vale
    e.stepMinutes(() => 1.8, 20); // bypass expira aos 60 min
    expect(e.valve.current).toBe("FECHADA_CORTE");
    expect(e.events.some((ev) => ev.kind === "cut")).toBe(true);
  });

  it("reabrir com vazamento ainda ativo fecha de novo na hora", () => {
    const e = new CasaEngine();
    e.startBypass(120);
    e.stepMinutes(() => 1.8, 35);
    expect(e.detector.current).toBe("FLUXO_CONTINUO");
    e.manualClose();
    const r = e.reopen(true);
    expect(r.ok).toBe(false);
    expect(e.valve.isOpen).toBe(false);
  });

  it("dateKey avança o calendário real, sem travar no dia 28", () => {
    const e = new CasaEngine();
    e.day = 28;
    expect(e.dateKey).toBe("2026-12-28");
    e.day = 31;
    expect(e.dateKey).toBe("2026-12-31");
    e.day = 32;
    expect(e.dateKey).toBe("2027-01-01");
    e.day = 62;
    expect(e.dateKey).toBe("2027-01-31");
  });
});

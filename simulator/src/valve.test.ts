import { describe, expect, it } from "vitest";
import { MAX_BYPASS_MINUTES, ValveController, valveLabel } from "./valve.js";

function openValve(): ValveController {
  const v = new ValveController();
  v.reopen(true, 0); // confirmação humana após o boot
  return v;
}

describe("ValveController (normalmente fechada, fail-safe)", () => {
  it("nasce FECHADA: reboot nunca reabre sem confirmação (auditoria 13/12)", () => {
    const v = new ValveController();
    expect(v.current).toBe("FECHADA_MANUAL");
    expect(v.energized).toBe(false);
    expect(v.isOpen).toBe(false);
    expect(v.reopen(false, 1000).ok).toBe(false);
    expect(v.reopen(true, 1000).ok).toBe(true);
    expect(v.isOpen).toBe(true);
  });

  it("falha persistente do sensor fecha e exige confirmação", () => {
    const v = openValve();
    const ev = v.sensorFaultClose(5000);
    expect(ev?.type).toBe("sensor-fault-close");
    expect(v.isOpen).toBe(false);
    expect(v.reopen(false, 6000).ok).toBe(false);
    expect(v.reopen(true, 6000).ok).toBe(true);
  });

  it("corte por vazamento fecha e desenergiza", () => {
    const v = openValve();
    const ev = v.onLeak("ROMPIMENTO", true, 1000);
    expect(ev?.type).toBe("cut");
    expect(v.current).toBe("FECHADA_CORTE");
    expect(v.energized).toBe(false);
  });

  it("alerta sem corte não fecha a válvula", () => {
    const v = openValve();
    expect(v.onLeak("GOTEJAMENTO", false, 1000)).toBeNull();
    expect(v.isOpen).toBe(true);
  });

  it("reabertura sem confirmação é recusada", () => {
    const v = openValve();
    v.onLeak("FLUXO_CONTINUO", true, 0);
    const r = v.reopen(false, 10 * 60000);
    expect(r.ok).toBe(false);
    expect(v.current).toBe("FECHADA_CORTE");
  });

  it("reabertura dentro do resfriamento é recusada; depois, com confirmação, abre", () => {
    const v = openValve();
    v.onLeak("FLUXO_CONTINUO", true, 0);
    expect(v.reopen(true, 30_000).ok).toBe(false);
    expect(v.reopen(true, 61_000).ok).toBe(true);
    expect(v.isOpen).toBe(true);
  });

  it("bypass suspende o corte e expira sozinho", () => {
    const v = openValve();
    expect(v.startBypass(60, 0).ok).toBe(true);
    expect(v.onLeak("FLUXO_CONTINUO", true, 10 * 60000)).toBeNull();
    expect(v.bypassRemainingMin(10 * 60000)).toBe(50);
    const expired = v.tick(61 * 60000);
    expect(expired?.type).toBe("bypass-expired");
    expect(v.onLeak("FLUXO_CONTINUO", true, 62 * 60000)?.type).toBe("cut");
  });

  it("bypass acima do teto ou inválido é recusado", () => {
    const v = openValve();
    expect(v.startBypass(MAX_BYPASS_MINUTES + 1, 0).ok).toBe(false);
    expect(v.startBypass(Number.NaN, 0).ok).toBe(false);
    expect(v.startBypass(0, 0).ok).toBe(false);
  });

  it("fechamento manual exige confirmação para reabrir", () => {
    const v = openValve();
    v.manualClose(0);
    expect(v.current).toBe("FECHADA_MANUAL");
    expect(v.reopen(false, 1000).ok).toBe(false);
    expect(v.reopen(true, 1000).ok).toBe(true);
  });

  it("perda de energia fecha (fail-safe) e a volta não reabre sozinha", () => {
    const v = openValve();
    v.powerLoss(0);
    expect(v.current).toBe("SEM_ENERGIA");
    expect(v.energized).toBe(false);
    v.powerRestored(60000);
    expect(v.current).toBe("FECHADA_MANUAL");
    expect(v.isOpen).toBe(false);
    expect(v.reopen(true, 61000).ok).toBe(true);
  });

  it("reabrir já aberta é erro, não exceção", () => {
    const v = openValve();
    expect(v.reopen(true, 0).ok).toBe(false);
  });

  it("rótulos em pt-BR", () => {
    expect(valveLabel("ABERTA")).toContain("Aberta");
    expect(valveLabel("SEM_ENERGIA")).toContain("fail-safe");
  });
});

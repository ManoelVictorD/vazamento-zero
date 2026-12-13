import { describe, expect, it } from "vitest";
import {
  FlowMeter,
  MAX_FLOW_L_MIN,
  PULSES_PER_LITER,
  flowRateLMin,
  isValidPulseCount,
  litersToPulses,
  pulsesToLiters,
} from "./flow.js";

describe("conversões YF-S201", () => {
  it("450 pulsos = 1 litro", () => {
    expect(PULSES_PER_LITER).toBe(450);
    expect(pulsesToLiters(450)).toBe(1);
    expect(litersToPulses(1)).toBe(450);
    expect(pulsesToLiters(0)).toBe(0);
  });
  it("entrada inválida retorna 0", () => {
    expect(pulsesToLiters(Number.NaN)).toBe(0);
    expect(pulsesToLiters(-10)).toBe(0);
    expect(litersToPulses(Number.POSITIVE_INFINITY)).toBe(0);
    expect(flowRateLMin(450, 0)).toBe(0);
  });
  it("vazão: 450 pulsos em 60 s = 1 L/min", () => {
    expect(flowRateLMin(450, 60)).toBeCloseTo(1);
    expect(flowRateLMin(4500, 60)).toBeCloseTo(10);
  });
  it("isValidPulseCount", () => {
    expect(isValidPulseCount(10)).toBe(true);
    expect(isValidPulseCount(1.5)).toBe(false);
    expect(isValidPulseCount("10")).toBe(false);
    expect(isValidPulseCount(-1)).toBe(false);
  });
});

describe("FlowMeter", () => {
  it("acumula litros e m³", () => {
    const m = new FlowMeter();
    expect(m.addPulses(4500, 1000, 60000)).toBe(true);
    expect(m.totalLiters).toBeCloseTo(10);
    expect(m.totalM3).toBeCloseTo(0.01);
  });
  it("vazão acima do físico entra em FALHA sem acumular", () => {
    const m = new FlowMeter();
    const pulses = litersToPulses(MAX_FLOW_L_MIN + 5); // em 60 s
    expect(m.addPulses(pulses, 1000, 60000)).toBe(false);
    expect(m.currentState).toBe("FALHA");
    expect(m.totalLiters).toBe(0);
  });
  it("leitura plausível sai da FALHA", () => {
    const m = new FlowMeter();
    m.addPulses(litersToPulses(100), 1000, 60000);
    expect(m.currentState).toBe("FALHA");
    expect(m.addPulses(450, 2000, 60000)).toBe(true);
    expect(m.currentState).toBe("NORMAL");
  });
  it("pulsos inválidos são rejeitados sem quebrar", () => {
    const m = new FlowMeter();
    expect(m.addPulses(-1, 0)).toBe(false);
    expect(m.addPulses(Number.NaN, 0)).toBe(false);
    expect(m.totalLiters).toBe(0);
  });
  it("reset zera", () => {
    const m = new FlowMeter();
    m.addPulses(450, 1000, 60000);
    m.reset();
    expect(m.totalLiters).toBe(0);
    expect(m.currentState).toBe("NORMAL");
  });
});

describe("auditoria 13/12 — janela por tempo real coberto", () => {
  it("primeiro segundo após o boot já lê a vazão certa (sem underflow)", () => {
    const m = new FlowMeter();
    m.addPulses(45, 1000, 1000); // 6 L/min por 1 s
    expect(m.flowRateLMin(1000)).toBeCloseTo(6, 1);
  });

  it("rompimento de 12 L/min aparece em 1 s", () => {
    const m = new FlowMeter();
    m.addPulses(90, 1000, 1000);
    expect(m.flowRateLMin(1000)).toBeCloseTo(12, 1);
  });

  it("silêncio faz a vazão decair até zero", () => {
    const m = new FlowMeter();
    m.addPulses(45, 1000, 1000);
    for (let s = 2; s <= 12; s++) m.addPulses(0, s * 1000, 1000);
    expect(m.flowRateLMin(12000)).toBeCloseTo(0, 2);
  });

  it("lote longo (60 s do simulador) lê a vazão do lote, sem multiplicar", () => {
    const m = new FlowMeter();
    m.addPulses(810, 60000, 60000); // 1,8 L/min por 1 min
    expect(m.flowRateLMin(60000)).toBeCloseTo(1.8, 1);
  });
});

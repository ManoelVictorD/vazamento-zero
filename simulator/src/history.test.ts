import { describe, expect, it } from "vitest";
import {
  ConsumptionHistory,
  formatBRL,
  formatLiters,
  wasteCostBRL,
  wasteLiters,
} from "./history.js";

describe("ConsumptionHistory", () => {
  it("agrega por hora, dia e total", () => {
    const h = new ConsumptionHistory();
    h.record("2026-12-13", 390, 60);
    h.record("2026-12-13", 1140, 72);
    h.record("2026-12-14", 390, 50);
    expect(h.totalLiters).toBe(182);
    expect(h.dayLiters("2026-12-13")).toBe(132);
    expect(h.hourlyLiters()[6]).toBe(110);
    expect(h.peakHour()).toBe(6);
    expect(h.averageDailyLiters()).toBeCloseTo(91);
  });

  it("janela noturna soma só 02:00–05:00", () => {
    const h = new ConsumptionHistory();
    h.record("2026-12-13", 180, 7.2);
    h.record("2026-12-13", 600, 100);
    expect(h.nightLitersTotal).toBeCloseTo(7.2);
  });

  it("entrada inválida é ignorada", () => {
    const h = new ConsumptionHistory();
    expect(h.record("13/12/2026", 100, 10)).toBe(false);
    expect(h.record("2026-12-13", 2000, 10)).toBe(false);
    expect(h.record("2026-12-13", 100, Number.NaN)).toBe(false);
    expect(h.record("2026-12-13", 100, -5)).toBe(false);
    expect(h.totalLiters).toBe(0);
    expect(h.peakHour()).toBe(-1);
  });

  it("custo usa tarifa configurável", () => {
    const h = new ConsumptionHistory();
    h.record("2026-12-13", 600, 1000);
    expect(h.costBRL(12)).toBeCloseTo(12);
    expect(h.costBRL(Number.NaN)).toBe(0);
  });

  it("histórico limita a 90 dias", () => {
    const h = new ConsumptionHistory();
    for (let d = 1; d <= 100; d++) {
      const month = String(Math.ceil(d / 28)).padStart(2, "0");
      const day = String(((d - 1) % 28) + 1).padStart(2, "0");
      h.record(`2026-${month}-${day}`, 600, 10);
    }
    expect(h.dailyTotals().length).toBeLessThanOrEqual(90);
  });
});

describe("desperdício projetado", () => {
  it("1,8 L/min por 30 dias = 77.760 L", () => {
    expect(wasteLiters(1.8, 30)).toBeCloseTo(77760);
  });
  it("custo do desperdício em R$", () => {
    expect(wasteCostBRL(1.8, 30, 12)).toBeCloseTo(933.12);
    expect(wasteCostBRL(Number.NaN, 30)).toBe(0);
    expect(wasteLiters(-1, 30)).toBe(0);
  });
  it("formatos pt-BR", () => {
    expect(formatLiters(500)).toContain("500 L");
    expect(formatLiters(2500)).toContain("m³");
    expect(formatBRL(10)).toContain("R$");
    expect(formatBRL(Number.NaN)).toContain("0");
  });
});

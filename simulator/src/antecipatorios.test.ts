// Testes antecipatórios (A109): metamórfico + combinatorial de vazão.
import { describe, expect, it } from "vitest";
import { flowRateLMin, litersToPulses, pulsesToLiters } from "./flow.js";

describe("antecipatorios: metamorfico pulsos/litros", () => {
  it("roundtrip pulsos->litros->pulsos é estável (metamorfico)", () => {
    for (const pulsos of [0, 450, 900, 4500]) {
      expect(litersToPulses(pulsesToLiters(pulsos))).toBe(pulsos);
    }
  });
  it("vazão cresce com pulsos na mesma janela (combinatorial)", () => {
    let anterior = -1;
    for (const pulsos of [0, 100, 500, 1000, 5000]) {
      const vazao = flowRateLMin(pulsos, 10);
      expect(vazao).toBeGreaterThanOrEqual(anterior);
      anterior = vazao;
    }
  });
});

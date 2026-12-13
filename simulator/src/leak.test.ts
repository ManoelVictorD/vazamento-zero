import { describe, expect, it } from "vitest";
import {
  DEFAULT_LEAK_CONFIG,
  LeakDetector,
  leakAction,
  leakLabel,
  validateLeakConfig,
} from "./leak.js";

/** Alimenta `minutes` leituras de 1 em 1 min a partir de startMinute. */
function feedMinutes(
  d: LeakDetector,
  flow: number,
  startMinuteOfDay: number,
  minutes: number,
  startMs = 0,
) {
  const events = [];
  for (let i = 0; i <= minutes; i++) {
    events.push(
      ...d.feed(flow, (startMinuteOfDay + i) % 1440, startMs + i * 60000),
    );
  }
  return events;
}

describe("LeakDetector", () => {
  it("uso intermitente normal nunca dispara", () => {
    const d = new LeakDetector();
    for (let m = 0; m < 1440; m++) {
      const flow = m % 60 < 10 ? 6 : 0;
      expect(d.feed(flow, m, m * 60000)).toEqual([]);
    }
    expect(d.current).toBe("SEM_VAZAMENTO");
  });

  it("fluxo contínuo de 1,8 L/min dispara FLUXO_CONTINUO em 30 min e corta", () => {
    const d = new LeakDetector();
    const events = feedMinutes(d, 1.8, 600, 31);
    expect(d.current).toBe("FLUXO_CONTINUO");
    expect(events).toHaveLength(1);
    expect(events[0]?.shouldCut).toBe(true);
  });

  it("29 min contínuos ainda não disparam", () => {
    const d = new LeakDetector();
    feedMinutes(d, 1.8, 600, 29);
    expect(d.current).toBe("SEM_VAZAMENTO");
  });

  it("pausa zera o contador de fluxo contínuo", () => {
    const d = new LeakDetector();
    feedMinutes(d, 1.8, 600, 25);
    d.feed(0, 626, 26 * 60000);
    feedMinutes(d, 1.8, 627, 25, 27 * 60000);
    expect(d.current).toBe("SEM_VAZAMENTO");
  });

  it("rompimento de 18 L/min dispara em 3 min, antes do contínuo", () => {
    const d = new LeakDetector();
    const events = feedMinutes(d, 18, 600, 4);
    expect(d.current).toBe("ROMPIMENTO");
    expect(events[0]?.shouldCut).toBe(true);
  });

  it("microvazamento noturno alerta sem corte", () => {
    const d = new LeakDetector();
    const events = feedMinutes(d, 0.12, 150, 25); // 02:30
    expect(d.current).toBe("MICROVAZAMENTO_NOTURNO");
    expect(events[0]?.shouldCut).toBe(false);
  });

  it("mesmo fluxo miúdo de dia vira gotejamento só após 2 h", () => {
    const d = new LeakDetector();
    feedMinutes(d, 0.12, 600, 60);
    expect(d.current).toBe("SEM_VAZAMENTO");
    feedMinutes(d, 0.12, 661, 65, 61 * 60000);
    expect(d.current).toBe("GOTEJAMENTO");
    expect(d.shouldCut()).toBe(false);
  });

  it("modo ausência corta qualquer fluxo em 5 min", () => {
    const d = new LeakDetector({ ...DEFAULT_LEAK_CONFIG, absenceMode: true });
    const events = feedMinutes(d, 0.8, 840, 6);
    expect(d.current).toBe("AUSENCIA");
    expect(events[0]?.shouldCut).toBe(true);
  });

  it("sem modo ausência, 0,8 L/min por 6 min não dispara", () => {
    const d = new LeakDetector();
    feedMinutes(d, 0.8, 840, 6);
    expect(d.current).toBe("SEM_VAZAMENTO");
  });

  it("setAbsenceMode liga e desliga em tempo de execução", () => {
    const d = new LeakDetector();
    d.setAbsenceMode(true);
    expect(d.absenceMode).toBe(true);
    feedMinutes(d, 0.8, 840, 6);
    expect(d.current).toBe("AUSENCIA");
    d.setAbsenceMode(false);
    d.feed(0, 900, 100 * 60000);
    expect(d.current).toBe("SEM_VAZAMENTO");
  });

  it("fluxo que para limpa o estado com evento cleared", () => {
    const d = new LeakDetector();
    feedMinutes(d, 1.8, 600, 31);
    const events = d.feed(0, 632, 32 * 60000);
    expect(d.current).toBe("SEM_VAZAMENTO");
    expect(events[0]?.type).toBe("cleared");
  });

  it("vazão inválida é tratada como zero, nunca quebra", () => {
    const d = new LeakDetector();
    for (const bad of [Number.NaN, -5, Number.POSITIVE_INFINITY]) {
      expect(d.feed(bad, 600, 0)).toEqual([]);
    }
    expect(d.current).toBe("SEM_VAZAMENTO");
  });

  it("cutOn configurável pode incluir microvazamento noturno", () => {
    const d = new LeakDetector({
      ...DEFAULT_LEAK_CONFIG,
      cutOn: ["MICROVAZAMENTO_NOTURNO"],
    });
    const events = feedMinutes(d, 0.12, 150, 25);
    expect(events[0]?.shouldCut).toBe(true);
  });

  it("rótulos e ações em pt-BR para todos os estados", () => {
    for (const s of [
      "SEM_VAZAMENTO",
      "ROMPIMENTO",
      "FLUXO_CONTINUO",
      "AUSENCIA",
      "MICROVAZAMENTO_NOTURNO",
      "GOTEJAMENTO",
    ] as const) {
      expect(leakLabel(s).length).toBeGreaterThan(3);
      expect(leakAction(s).length).toBeGreaterThan(10);
    }
  });
});

describe("validateLeakConfig", () => {
  it("padrão é válido", () => {
    expect(validateLeakConfig(DEFAULT_LEAK_CONFIG)).toEqual([]);
  });
  it("recusa janela noturna invertida e cutOn com SEM_VAZAMENTO", () => {
    const problems = validateLeakConfig({
      ...DEFAULT_LEAK_CONFIG,
      nightStartMin: 300,
      nightEndMin: 120,
      cutOn: ["SEM_VAZAMENTO"],
    });
    expect(problems.length).toBeGreaterThanOrEqual(2);
  });
  it("construtor recusa configuração inválida", () => {
    expect(
      () => new LeakDetector({ ...DEFAULT_LEAK_CONFIG, minFlowLMin: Number.NaN }),
    ).toThrow();
  });
});

describe("auditoria 13/12 — acumuladores e quantização", () => {
  it("gotejo por 31 min + 1 min forte NÃO vira fluxo contínuo", () => {
    const d = new LeakDetector();
    feedMinutes(d, 0.06, 600, 31);
    feedMinutes(d, 0.6, 632, 1, 32 * 60000);
    expect(d.current).toBe("SEM_VAZAMENTO");
    // E o contínuo de verdade ainda dispara nos seus 30 min.
    feedMinutes(d, 0.6, 634, 31, 34 * 60000);
    expect(d.current).toBe("FLUXO_CONTINUO");
  });

  it("gotejo oscilando na quantização (0,040–0,053) acumula até alertar", () => {
    const d = new LeakDetector();
    // Feed de 1 s como o firmware, vazão da janela oscilando no limiar.
    for (let s = 0; s <= 121 * 60; s++) {
      const flow = s % 4 === 0 ? 0.04 : 0.053;
      d.feed(flow, 600 + Math.floor(s / 60), s * 1000);
    }
    expect(d.current).toBe("GOTEJAMENTO");
  });

  it("ausência oscilando 0,093–0,107 acumula e corta", () => {
    const d = new LeakDetector({ ...DEFAULT_LEAK_CONFIG, absenceMode: true });
    for (let s = 0; s <= 6 * 60; s++) {
      d.feed(s % 2 === 0 ? 0.093 : 0.107, 840, s * 1000);
    }
    expect(d.current).toBe("AUSENCIA");
  });

  it("mergulho curto (<30 s) não zera; pausa de verdade zera", () => {
    const d = new LeakDetector();
    for (let s = 0; s <= 20 * 60; s++) d.feed(1.8, 600, s * 1000);
    for (let s = 1; s <= 10; s++) d.feed(0, 620, (20 * 60 + s) * 1000);
    for (let s = 11; s <= 11 + 11 * 60; s++) d.feed(1.8, 620, (20 * 60 + s) * 1000);
    expect(d.current).toBe("FLUXO_CONTINUO");
  });
});

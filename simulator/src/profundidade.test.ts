// Profundidade (auditoria frente 4/4): fronteiras exatas de telemetria/
// comandos/webhook, histórico, medidor, válvula, detector e motor que a
// suíte original só tocava de passagem. Firmware não é tocado aqui.
import { describe, expect, it } from "vitest";

import { CasaEngine, scenarioByKey } from "./engine.js";
import {
  FlowMeter,
  flowRateLMin,
  isValidPulseCount,
  litersToPulses,
  pulsesToLiters,
} from "./flow.js";
import {
  ConsumptionHistory,
  formatBRL,
  formatLiters,
  wasteCostBRL,
  wasteLiters,
} from "./history.js";
import {
  DEFAULT_LEAK_CONFIG,
  LeakDetector,
  validateLeakConfig,
  type LeakConfig,
} from "./leak.js";
import {
  buildAlertPayload,
  isLocalWebhookUrl,
  parseCommand,
  parseTelemetry,
  type Telemetry,
} from "./telemetry.js";
import { ValveController } from "./valve.js";

const TELEMETRIA: Telemetry = {
  deviceId: "casa-1",
  flowLMin: 1.8,
  totalLiters: 1234,
  leak: "FLUXO_CONTINUO",
  valve: "FECHADA_CORTE",
  ts: 1797000000000,
};

describe("parseTelemetry — fronteiras", () => {
  it("aceita os tetos físicos exatos e recusa logo acima", () => {
    expect(parseTelemetry({ ...TELEMETRIA, flowLMin: 30 })).not.toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, flowLMin: 30.01 })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, flowLMin: -0.1 })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, totalLiters: 1e9 })).not.toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, totalLiters: 1e9 + 1 })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, ts: 4102444800000 })).not.toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, ts: 4102444800001 })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, ts: -1 })).toBeNull();
  });

  it("deviceId: 64 caracteres ok, 65 e caracteres hostis recusados", () => {
    expect(parseTelemetry({ ...TELEMETRIA, deviceId: "a".repeat(64) })).not.toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, deviceId: "a".repeat(65) })).toBeNull();
    for (const deviceId of ["", "-casa", "casa 1", "casa/1", "../etc", "casa<script>"]) {
      expect(parseTelemetry({ ...TELEMETRIA, deviceId }), deviceId).toBeNull();
    }
  });

  it("campo faltante, NaN e estado desconhecido são recusados", () => {
    const { ts: _ts, ...semTs } = TELEMETRIA;
    expect(parseTelemetry(semTs)).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, flowLMin: NaN })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, flowLMin: Infinity })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, leak: "VAZANDO" })).toBeNull();
    expect(parseTelemetry({ ...TELEMETRIA, valve: "MEIO_ABERTA" })).toBeNull();
    expect(parseTelemetry(null)).toBeNull();
    expect(parseTelemetry([TELEMETRIA])).toBeNull();
    expect(parseTelemetry("")).toBeNull();
  });
});

describe("parseCommand — fronteiras", () => {
  it("bypass fracionário é truncado; fora de 1–240 é recusado", () => {
    expect(parseCommand({ action: "bypass", minutes: 90.9 })).toEqual({
      action: "bypass",
      minutes: 90,
    });
    expect(parseCommand({ action: "bypass", minutes: 240 })).not.toBeNull();
    expect(parseCommand({ action: "bypass", minutes: 240.1 })).toBeNull();
    expect(parseCommand({ action: "bypass", minutes: 0.9 })).toBeNull();
    expect(parseCommand({ action: "bypass", minutes: "90" })).toBeNull();
  });

  it("ausência exige booleano; abrir exige confirm === true", () => {
    expect(parseCommand({ action: "ausencia", on: false })).toEqual({
      action: "ausencia",
      on: false,
    });
    expect(parseCommand({ action: "ausencia", on: "true" })).toBeNull();
    expect(parseCommand({ action: "ausencia" })).toBeNull();
    expect(parseCommand({ action: "abrir", confirm: "true" })).toBeNull();
    expect(parseCommand({ action: "abrir", confirm: 1 })).toBeNull();
    expect(parseCommand({ action: "fechar", confirm: true })).toEqual({ action: "fechar" });
    expect(parseCommand({ action: "FECHAR" })).toBeNull();
  });
});

describe("isLocalWebhookUrl — faixas privadas exatas", () => {
  it("172.16/12: 172.15 e 172.32 são públicos, 172.16 e 172.31 são locais", () => {
    expect(isLocalWebhookUrl("http://172.15.0.1/hook")).toBe(false);
    expect(isLocalWebhookUrl("http://172.16.0.1/hook")).toBe(true);
    expect(isLocalWebhookUrl("http://172.31.255.1/hook")).toBe(true);
    expect(isLocalWebhookUrl("http://172.32.0.1/hook")).toBe(false);
  });

  it("localhost, .local, 10/8, 192.168/16 e 127/8; resto recusado", () => {
    for (const url of [
      "http://localhost:8123/hook",
      "https://casa.local/hook",
      "http://10.0.0.5/hook",
      "http://192.168.1.10:9000/hook",
      "http://127.0.0.1/hook",
    ]) {
      expect(isLocalWebhookUrl(url), url).toBe(true);
    }
    for (const url of [
      "http://casa.local.evil.com/hook",
      "http://fakelocal/hook",
      "http://192.169.1.1/hook",
      "http://169.254.169.254/latest/meta-data",
      "http://8.8.8.8/hook",
      "ftp://192.168.1.10/hook",
      "http://" + "user" + ":" + "pass" + "@192.168.1.10/hook",
      "não é url",
      "",
    ]) {
      expect(isLocalWebhookUrl(url), url).toBe(false);
    }
    expect(isLocalWebhookUrl(null)).toBe(false);
    expect(isLocalWebhookUrl(42)).toBe(false);
  });
});

describe("buildAlertPayload", () => {
  it("trunca a mensagem em 500 e neutraliza controles", () => {
    const payload = JSON.parse(
      buildAlertPayload(TELEMETRIA, "a".repeat(600) + "\u0000\u001f fim"),
    ) as { message: string; deviceId: string };
    expect(payload.message.length).toBe(500);
    expect(payload.deviceId).toBe("casa-1");
    const curto = JSON.parse(buildAlertPayload(TELEMETRIA, "oi\u0007tudo")) as {
      message: string;
    };
    expect(curto.message).toBe("oi tudo");
  });
});

describe("histórico — bordas de registro e janela noturna", () => {
  it("minuto 0 e 1439 entram; 1440 e negativos não", () => {
    const h = new ConsumptionHistory();
    expect(h.record("2026-12-01", 0, 10)).toBe(true);
    expect(h.record("2026-12-01", 1439, 10)).toBe(true);
    expect(h.record("2026-12-01", 1440, 10)).toBe(false);
    expect(h.record("2026-12-01", -1, 10)).toBe(false);
    expect(h.record("01/12/2026", 60, 10)).toBe(false);
    expect(h.record("2026-12-01", 60, 0)).toBe(false);
    expect(h.record("2026-12-01", 60, 100_001)).toBe(false);
    expect(h.totalLiters).toBe(20);
  });

  it("janela noturna é [02:00, 05:00)", () => {
    const h = new ConsumptionHistory();
    h.record("2026-12-01", 119, 1);
    h.record("2026-12-01", 120, 2);
    h.record("2026-12-01", 299, 4);
    h.record("2026-12-01", 300, 8);
    expect(h.nightLitersTotal).toBe(6);
  });

  it("peakHour vazio é -1, empate fica com a primeira hora", () => {
    const h = new ConsumptionHistory();
    expect(h.peakHour()).toBe(-1);
    expect(h.averageDailyLiters()).toBe(0);
    h.record("2026-12-01", 600, 50);
    h.record("2026-12-01", 60, 50);
    expect(h.peakHour()).toBe(1);
    expect(h.dayLiters("2026-12-02")).toBe(0);
  });

  it("custo com tarifa zero/inválida e formatos na fronteira de 1 m³", () => {
    const h = new ConsumptionHistory();
    h.record("2026-12-01", 600, 2000);
    expect(h.costBRL(0)).toBe(0);
    expect(h.costBRL(-5)).toBe(0);
    expect(h.costBRL(NaN)).toBe(0);
    expect(h.costBRL(10)).toBe(20);
    expect(formatLiters(999)).toBe("999 L");
    expect(formatLiters(1000)).toContain("m³");
    expect(formatLiters(-5)).toBe("0 L");
    expect(formatBRL(NaN)).toContain("0,00");
    expect(wasteLiters(0, 30)).toBe(0);
    expect(wasteLiters(1, 0)).toBe(0);
    expect(wasteCostBRL(1, 30, -1)).toBe(0);
  });
});

describe("medidor — fronteira física e entradas inválidas", () => {
  it("conversões arredondam e rejeitam inválidos", () => {
    expect(litersToPulses(1)).toBe(450);
    expect(litersToPulses(0.001)).toBe(0);
    expect(litersToPulses(-1)).toBe(0);
    expect(pulsesToLiters(225)).toBe(0.5);
    expect(flowRateLMin(450, 0)).toBe(0);
    expect(flowRateLMin(450, NaN)).toBe(0);
    expect(isValidPulseCount(0)).toBe(true);
    expect(isValidPulseCount(1.5)).toBe(false);
    expect(isValidPulseCount("450")).toBe(false);
  });

  it("exatamente 30 L/min é plausível; acima entra em FALHA sem acumular", () => {
    const meter = new FlowMeter();
    // 30 L/min por 1 s = 225 pulsos.
    expect(meter.addPulses(225, 1000, 1000)).toBe(true);
    expect(meter.currentState).toBe("NORMAL");
    const antes = meter.totalLiters;
    expect(meter.addPulses(226, 2000, 1000)).toBe(false);
    expect(meter.currentState).toBe("FALHA");
    expect(meter.totalLiters).toBe(antes);
    // Leitura plausível sai da FALHA e volta a acumular.
    expect(meter.addPulses(45, 3000, 1000)).toBe(true);
    expect(meter.currentState).toBe("NORMAL");
    expect(meter.totalLiters).toBeGreaterThan(antes);
  });

  it("relógio/elapsed inválidos são rejeitados sem quebrar", () => {
    const meter = new FlowMeter();
    expect(meter.addPulses(45, -1, 1000)).toBe(false);
    expect(meter.addPulses(45, NaN, 1000)).toBe(false);
    expect(meter.addPulses(45, 1000, 0)).toBe(false);
    expect(meter.addPulses(45, 1000, -1000)).toBe(false);
    expect(meter.flowRateLMin(NaN)).toBe(0);
    expect(meter.flowRateLMin(-5)).toBe(0);
    expect(meter.totalLiters).toBe(0);
  });
});

describe("válvula — bypass, energia e eventos nulos", () => {
  function aberta(): ValveController {
    const valve = new ValveController();
    valve.reopen(true, 0);
    return valve;
  }

  it("bypassRemainingMin arredonda para cima e zera ao expirar", () => {
    const valve = aberta();
    expect(valve.startBypass(90, 0).ok).toBe(true);
    expect(valve.bypassRemainingMin(0)).toBe(90);
    expect(valve.bypassRemainingMin(30_000)).toBe(90);
    expect(valve.bypassRemainingMin(61_000)).toBe(89);
    expect(valve.tick(89 * 60_000)).toBeNull();
    expect(valve.tick(90 * 60_000)?.type).toBe("bypass-expired");
    expect(valve.bypassRemainingMin(90 * 60_000)).toBe(0);
    expect(valve.tick(91 * 60_000)).toBeNull();
  });

  it("fechamento manual e falha de sensor cancelam o bypass", () => {
    const valve = aberta();
    valve.startBypass(60, 0);
    valve.manualClose(1000);
    expect(valve.bypassActive(2000)).toBe(false);
    expect(valve.manualClose(3000)).toBeNull(); // já fechada

    const outra = aberta();
    outra.startBypass(60, 0);
    expect(outra.sensorFaultClose(1000)?.type).toBe("sensor-fault-close");
    expect(outra.bypassActive(2000)).toBe(false);
    expect(outra.sensorFaultClose(3000)).toBeNull();
  });

  it("perda de energia repetida e volta sem perda são nulas", () => {
    const valve = aberta();
    expect(valve.powerRestored(0)).toBeNull();
    expect(valve.powerLoss(1000)?.type).toBe("power-loss");
    expect(valve.powerLoss(2000)).toBeNull();
    expect(valve.energized).toBe(false);
    expect(valve.powerRestored(3000)?.to).toBe("FECHADA_MANUAL");
    expect(valve.isOpen).toBe(false);
  });

  it("onLeak sem corte ou sem vazamento não fecha", () => {
    const valve = aberta();
    expect(valve.onLeak("GOTEJAMENTO", false, 0)).toBeNull();
    expect(valve.onLeak("SEM_VAZAMENTO", true, 0)).toBeNull();
    expect(valve.isOpen).toBe(true);
  });
});

describe("detector — validação de configuração e relógio", () => {
  const config = (mudanca: Partial<LeakConfig>): LeakConfig => ({
    ...DEFAULT_LEAK_CONFIG,
    cutOn: [...DEFAULT_LEAK_CONFIG.cutOn],
    ...mudanca,
  });

  it("cada campo fora da faixa é apontado", () => {
    expect(validateLeakConfig(config({ minFlowLMin: 0 }))).not.toEqual([]);
    expect(validateLeakConfig(config({ continuousMinutes: 0 }))).not.toEqual([]);
    expect(validateLeakConfig(config({ burstMinutes: 61 }))).not.toEqual([]);
    expect(validateLeakConfig(config({ nightStartMin: 1440 }))).not.toEqual([]);
    expect(validateLeakConfig(config({ absenceMode: "sim" as never }))).not.toEqual([]);
    expect(validateLeakConfig(config({ dripMinFlowLMin: 0.5 }))).not.toEqual([]);
    expect(validateLeakConfig(config({ burstFlowLMin: 0.5 }))).not.toEqual([]);
    expect(validateLeakConfig(config({ cutOn: ["INVENTADO" as never] }))).not.toEqual([]);
    expect(validateLeakConfig(null as never)).toEqual(["configuração ausente"]);
    expect(() => new LeakDetector(config({ minFlowLMin: NaN }))).toThrow();
  });

  it("relógio andando para trás não acumula tempo negativo", () => {
    const detector = new LeakDetector();
    detector.feed(1.8, 600, 60_000);
    detector.feed(1.8, 600, 0); // volta no tempo
    expect(detector.continuousMinutes).toBe(0);
    expect(detector.current).toBe("SEM_VAZAMENTO");
  });

  it("rompimento tem prioridade sobre ausência", () => {
    const detector = new LeakDetector(config({ absenceMode: true }));
    let eventos = detector.feed(18, 600, 0);
    for (let min = 1; min <= 5; min += 1) {
      eventos = detector.feed(18, 600 + min, min * 60_000);
    }
    expect(detector.current).toBe("ROMPIMENTO");
    expect(eventos.length).toBeLessThanOrEqual(1);
  });
});

describe("motor — manual, passos e cenário", () => {
  it("vazão manual é limitada a [0, 30] e null volta ao cenário", () => {
    const engine = new CasaEngine();
    engine.setManualFlow(999);
    expect(engine.stepMinute(0)).toBe(30);
    engine.setManualFlow(-5);
    expect(engine.stepMinute(10)).toBe(0);
    engine.setManualFlow(null);
    expect(engine.stepMinute(2)).toBe(2);
    engine.setManualFlow(NaN);
    expect(engine.stepMinute(3)).toBe(3);
  });

  it("stepMinutes ignora minutos inválidos e avança o calendário", () => {
    const engine = new CasaEngine();
    engine.stepMinutes(() => 0, NaN);
    engine.stepMinutes(() => 0, -10);
    expect(engine.day).toBe(1);
    expect(engine.minuteOfDay).toBe(0);
    engine.stepMinutes(() => 0, 1440);
    expect(engine.day).toBe(2);
    expect(engine.dateKey).toBe("2026-12-02");
  });

  it("cenário desconhecido cai no normal; conhecidos são estáveis", () => {
    expect(scenarioByKey("inexistente" as never).key).toBe("normal");
    expect(scenarioByKey("rompimento").absenceMode).toBe(false);
    expect(scenarioByKey("ausencia").absenceMode).toBe(true);
    expect(scenarioByKey("ausencia").flowAt(0)).toBe(0);
    expect(scenarioByKey("ausencia").flowAt(840)).toBe(0.8);
  });

  it("manualClose e bypass registram evento uma única vez", () => {
    const engine = new CasaEngine();
    expect(engine.startBypass(999).ok).toBe(false);
    expect(engine.startBypass(60).ok).toBe(true);
    expect(engine.bypassRemainingMin()).toBe(60);
    engine.manualClose();
    engine.manualClose();
    const fechamentos = engine.events.filter((e) => e.text.includes("manualmente"));
    expect(fechamentos.length).toBe(1);
    expect(engine.stepMinute(5)).toBe(0); // fechada: água não passa
  });
});

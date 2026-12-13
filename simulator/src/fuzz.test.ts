// Fuzz (baseline A46): entradas hostis geradas em tempo de execução —
// nenhum fixture com segredo é commitado. Determinístico (PRNG com
// semente) para o CI ser reproduzível.
import { describe, expect, it } from "vitest";
import { CasaEngine } from "./engine.js";
import { LeakDetector } from "./leak.js";
import { parseCommand, parseTelemetry, isLocalWebhookUrl } from "./telemetry.js";
import { ValveController } from "./valve.js";

function prng(seed: number) {
  let s = seed >>> 0;
  return () => {
    s = (s * 1664525 + 1013904223) >>> 0;
    return s / 4294967296;
  };
}

const HOSTILE: unknown[] = [
  null,
  undefined,
  Number.NaN,
  Number.POSITIVE_INFINITY,
  -1e308,
  1e308,
  "",
  "💧".repeat(2000),
  "{",
  '{"action":"abrir"}',
  [],
  [null, null],
  { action: "abrir", confirm: "true" },
  { deviceId: "x".repeat(10000) },
  "__proto__",
  { flowLMin: { valueOf: () => 1 } },
];

describe("fuzz — telemetria e comandos", () => {
  it("parseTelemetry/parseCommand nunca quebram nem aceitam lixo", () => {
    const rand = prng(42);
    for (let i = 0; i < 2000; i++) {
      const pick = HOSTILE[Math.floor(rand() * HOSTILE.length)];
      expect(() => parseTelemetry(pick)).not.toThrow();
      expect(() => parseCommand(pick)).not.toThrow();
      expect(() => isLocalWebhookUrl(pick)).not.toThrow();
    }
    // Nenhum payload hostil da lista é telemetria/comando válido de abrir.
    for (const h of HOSTILE) {
      const cmd = parseCommand(h);
      if (cmd !== null) expect(cmd.action).not.toBe("abrir");
    }
  });

  it("JSON aleatório nunca quebra o parser", () => {
    const rand = prng(7);
    const chars = '{}[]",:0123456789truefalsenullabrirconfirm ';
    for (let i = 0; i < 2000; i++) {
      let s = "";
      const len = Math.floor(rand() * 200);
      for (let j = 0; j < len; j++) s += chars[Math.floor(rand() * chars.length)];
      expect(() => parseTelemetry(s)).not.toThrow();
      expect(() => parseCommand(s)).not.toThrow();
    }
  });
});

describe("fuzz — detector, válvula e motor", () => {
  it("leituras aleatórias extremas nunca quebram o detector", () => {
    const rand = prng(99);
    const d = new LeakDetector();
    for (let i = 0; i < 5000; i++) {
      const flow = (rand() - 0.2) * 100;
      const minute = Math.floor(rand() * 3000) - 500;
      expect(() => d.feed(flow, minute, i * 60000)).not.toThrow();
    }
  });

  it("operações aleatórias na válvula mantêm invariante fail-safe", () => {
    const rand = prng(123);
    const v = new ValveController();
    for (let i = 0; i < 2000; i++) {
      const now = i * 60000;
      const op = Math.floor(rand() * 6);
      if (op === 0) v.onLeak("ROMPIMENTO", true, now);
      else if (op === 1) v.reopen(rand() > 0.5, now);
      else if (op === 2) v.manualClose(now);
      else if (op === 3) v.startBypass(rand() * 500, now);
      else if (op === 4) v.powerLoss(now);
      else v.powerRestored(now);
      // Invariante: energizada <=> aberta (normalmente fechada).
      expect(v.energized).toBe(v.current === "ABERTA");
      v.tick(now);
    }
  });

  it("motor com vazões aleatórias: consumo nunca negativo nem infinito", () => {
    const rand = prng(2026);
    const e = new CasaEngine();
    for (let i = 0; i < 3000; i++) {
      e.stepMinute((rand() - 0.1) * 40);
      expect(Number.isFinite(e.history.totalLiters)).toBe(true);
      expect(e.history.totalLiters).toBeGreaterThanOrEqual(0);
    }
  });
});

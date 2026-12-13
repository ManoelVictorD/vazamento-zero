// vazamento-zero — motor da casa simulada + cenários.
//
// Junta medidor (pulsos), detector, válvula e histórico num passo de
// 1 minuto: a vazão do cenário entra, o detector decide, a válvula
// corta se for o caso e o consumo só soma com a válvula aberta (água
// cortada não passa — é exatamente o ponto do projeto). O mesmo motor
// roda nos testes e no painel web (demo sem hardware).

import { FlowMeter, litersToPulses } from "./flow.js";
import { ConsumptionHistory } from "./history.js";
import { LeakDetector, type LeakConfig, type LeakEvent } from "./leak.js";
import { ValveController, type ValveEvent } from "./valve.js";

export interface EngineEvent {
  minuteOfDay: number;
  day: number;
  text: string;
  kind: "leak" | "cut" | "info";
}

export class CasaEngine {
  readonly meter = new FlowMeter();
  readonly detector: LeakDetector;
  readonly valve = new ValveController();
  readonly history = new ConsumptionHistory();
  readonly events: EngineEvent[] = [];
  minuteOfDay = 0;
  day = 1;
  private nowMs = 0;
  private manualFlowLMin: number | null = null;

  constructor(config?: LeakConfig) {
    this.detector = new LeakDetector(config);
    // A válvula nasce fechada (boot do hardware exige confirmação);
    // o simulador representa a casa já conferida e abre explicitamente.
    this.valve.reopen(true, 0);
  }

  /** Data real do dia simulado (dia 1 = 2026-12-01), sem travar no 28. */
  get dateKey(): string {
    const date = new Date(Date.UTC(2026, 11, 1) + (this.day - 1) * 86400000);
    return date.toISOString().slice(0, 10);
  }

  /** Vazão manual do painel (slider); null = usa o cenário. */
  setManualFlow(flowLMin: number | null): void {
    this.manualFlowLMin =
      flowLMin === null || !Number.isFinite(flowLMin)
        ? null
        : Math.min(Math.max(flowLMin, 0), 30);
  }

  /**
   * Avança 1 minuto com a vazão pedida (L/min). Se a válvula estiver
   * fechada, a vazão real é zero. Retorna a vazão real do minuto.
   */
  stepMinute(requestedFlowLMin: number): number {
    const requested = this.manualFlowLMin ?? requestedFlowLMin;
    const flow =
      this.valve.isOpen && Number.isFinite(requested) && requested > 0
        ? Math.min(requested, 30)
        : 0;
    this.nowMs += 60000;
    // Medidor: pulsos do minuto (1 lote de 60 s).
    this.meter.addPulses(litersToPulses(flow), this.nowMs, 60000);
    if (flow > 0) this.history.record(this.dateKey, this.minuteOfDay, flow);
    const leakEvents: LeakEvent[] = this.detector.feed(flow, this.minuteOfDay, this.nowMs);
    for (const ev of leakEvents) {
      this.events.push({
        minuteOfDay: this.minuteOfDay,
        day: this.day,
        kind: ev.type === "leak" ? "leak" : "info",
        text: `${ev.from} → ${ev.to} a ${flow.toFixed(2)} L/min`,
      });
      const cut: ValveEvent | null = this.valve.onLeak(ev.to, ev.shouldCut, this.nowMs);
      if (cut !== null) {
        this.events.push({
          minuteOfDay: this.minuteOfDay,
          day: this.day,
          kind: "cut",
          text: `Válvula fechada (${cut.reason})`,
        });
      }
    }
    const expired = this.valve.tick(this.nowMs);
    if (expired !== null) {
      this.events.push({
        minuteOfDay: this.minuteOfDay,
        day: this.day,
        kind: "info",
        text: expired.reason,
      });
    }
    // Reavalia o estado ATUAL a cada minuto (auditoria 13/12): bypass
    // que expira com vazamento em curso corta na expiração — o evento
    // de transição já passou e não se repete.
    this.cutIfLeaking();
    this.minuteOfDay += 1;
    if (this.minuteOfDay >= 1440) {
      this.minuteOfDay = 0;
      this.day += 1;
    }
    return flow;
  }

  stepMinutes(requestedFlowAt: (minuteOfDay: number, day: number) => number, minutes: number): void {
    const total = Number.isFinite(minutes) ? Math.min(Math.max(Math.floor(minutes), 0), 60 * 24 * 31) : 0;
    for (let i = 0; i < total; i++) {
      this.stepMinute(requestedFlowAt(this.minuteOfDay, this.day));
    }
  }

  reopen(confirm: boolean): { ok: boolean; error?: string } {
    const r = this.valve.reopen(confirm, this.nowMs);
    if (r.ok) {
      this.events.push({
        minuteOfDay: this.minuteOfDay,
        day: this.day,
        kind: "info",
        text: "Válvula reaberta com confirmação manual",
      });
      // Reabrir com vazamento ainda ativo (detector em estado de
      // corte) fecha de novo na hora — confirmação não apaga o fato.
      if (this.cutIfLeaking()) {
        return { ok: false, error: "vazamento ainda ativo: a válvula fechou de novo" };
      }
    }
    return r;
  }

  /** Corta se o detector está em estado de corte agora. true se cortou. */
  private cutIfLeaking(): boolean {
    const cut = this.valve.onLeak(this.detector.current, this.detector.shouldCut(), this.nowMs);
    if (cut === null) return false;
    this.events.push({
      minuteOfDay: this.minuteOfDay,
      day: this.day,
      kind: "cut",
      text: `Válvula fechada (${cut.reason})`,
    });
    return true;
  }

  manualClose(): void {
    if (this.valve.manualClose(this.nowMs) !== null) {
      this.events.push({
        minuteOfDay: this.minuteOfDay,
        day: this.day,
        kind: "info",
        text: "Válvula fechada manualmente",
      });
    }
  }

  startBypass(minutes: number): { ok: boolean; error?: string } {
    const r = this.valve.startBypass(minutes, this.nowMs);
    if (r.ok) {
      this.events.push({
        minuteOfDay: this.minuteOfDay,
        day: this.day,
        kind: "info",
        text: `Bypass de ${Math.round(minutes)} min (irrigação/uso longo consciente)`,
      });
    }
    return r;
  }

  bypassRemainingMin(): number {
    return this.valve.bypassRemainingMin(this.nowMs);
  }
}

// ---------------------------------------------------------------------------
// Cenários (vazão pedida por minuto do dia)
// ---------------------------------------------------------------------------

export type ScenarioKey =
  | "normal"
  | "descarga"
  | "micro-noturno"
  | "rompimento"
  | "irrigacao"
  | "ausencia";

export interface Scenario {
  key: ScenarioKey;
  label: string;
  description: string;
  absenceMode: boolean;
  flowAt: (minuteOfDay: number) => number;
}

function normalFlow(m: number): number {
  // Uso intermitente típico: manhã, almoço, noite — sempre com pausas.
  if (m >= 390 && m < 400) return 6; // banho 06:30
  if (m >= 405 && m < 407) return 5; // descarga
  if (m >= 450 && m < 455) return 4; // café/louça
  if (m >= 720 && m < 730) return 5; // almoço
  if (m >= 1140 && m < 1152) return 6; // banho 19:00
  if (m >= 1200 && m < 1245 && m % 9 < 4) return 7; // máquina (intermitente)
  if (m >= 1320 && m < 1322) return 5;
  return 0;
}

export const SCENARIOS: Scenario[] = [
  {
    key: "normal",
    label: "Casa normal",
    description: "Banhos, descarga, louça e máquina — uso intermitente, nunca dispara.",
    absenceMode: false,
    flowAt: normalFlow,
  },
  {
    key: "descarga",
    label: "Descarga vazando",
    description: "1,8 L/min sem parar, dia e noite. Corte em ~30 min.",
    absenceMode: false,
    flowAt: (m) => normalFlow(m) + 1.8,
  },
  {
    key: "micro-noturno",
    label: "Microvazamento noturno",
    description: "0,12 L/min só de madrugada. Alerta sem corte — confira a descarga.",
    absenceMode: false,
    flowAt: (m) => normalFlow(m) + (m >= 60 && m < 360 ? 0.12 : 0),
  },
  {
    key: "rompimento",
    label: "Flexível rompido",
    description: "18 L/min a partir das 10:00. Corte em ~3 min, antes de alagar.",
    absenceMode: false,
    flowAt: (m) => normalFlow(m) + (m >= 600 ? 18 : 0),
  },
  {
    key: "irrigacao",
    label: "Irrigação longa",
    description: "6 L/min por 45 min às 06:00 — uso legítimo: ative o bypass antes.",
    absenceMode: false,
    flowAt: (m) => normalFlow(m) + (m >= 360 && m < 405 ? 6 : 0),
  },
  {
    key: "ausencia",
    label: "Viagem (modo ausência)",
    description: "Casa vazia e 0,8 L/min a partir das 14:00. Corte em ~5 min.",
    absenceMode: true,
    flowAt: (m) => (m >= 840 ? 0.8 : 0),
  },
];

export function scenarioByKey(key: ScenarioKey): Scenario {
  return SCENARIOS.find((s) => s.key === key) ?? (SCENARIOS[0] as Scenario);
}

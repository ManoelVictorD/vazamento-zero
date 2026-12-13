// vazamento-zero — detecção de vazamento por comportamento do fluxo.
//
// Nenhum uso normal de água é contínuo: descarga, banho, máquina e
// irrigação param. Vazamento, não. As regras (todas configuráveis):
//
// - ROMPIMENTO: vazão altíssima (>= 12 L/min) por 3 min — flexível
//   estourado, cano rompido. Corte imediato: é o cenário que alaga.
// - FLUXO_CONTINUO: >= 0,5 L/min sem pausa por 30 min — descarga
//   vazando, torneira esquecida. Corte automático.
// - AUSENCIA: modo viagem ligado e qualquer fluxo >= 0,1 L/min por
//   5 min — ninguém em casa, água correndo é vazamento. Corte.
// - MICROVAZAMENTO_NOTURNO: >= 0,08 L/min entre 02:00 e 05:00 por
//   20 min — a casa dorme e o hidrômetro gira. Alerta (sem corte por
//   padrão: não deixar a casa sem água de madrugada por gotejo).
// - GOTEJAMENTO: vazão miúda (0,05–0,5 L/min) contínua por 2 h.
//   Alerta, sem corte por padrão.
//
// Cada limiar tem acumulador PRÓPRIO (auditoria 13/12): gotejo por
// 31 min não vira "fluxo contínuo" quando a vazão sobe por 1 min, e
// microvazamento noturno não alimenta o gotejamento nem vice-versa.
// Tolerância de quantização: a janela de 10 s do YF-S201 oscila em
// torno do limiar miúdo (gotejo de 0,05 lê 0,040–0,053); leituras até
// 25% abaixo do limiar miúdo ainda contam, e um mergulho curto
// (< 30 s) abaixo disso segura o acumulador em vez de zerá-lo. Pausa
// de verdade (>= 30 s sem fluxo) zera — uso normal continua livre.
//
// O relógio é injetado (nowMs + minuto do dia) para ser testável sem
// timers. Um evento por transição — nunca alerta repetido a cada leitura.
// Espelha firmware/src/leak.h: se um mudar, o outro muda junto.

export type LeakState =
  | "SEM_VAZAMENTO"
  | "ROMPIMENTO"
  | "FLUXO_CONTINUO"
  | "AUSENCIA"
  | "MICROVAZAMENTO_NOTURNO"
  | "GOTEJAMENTO";

export interface LeakConfig {
  minFlowLMin: number;
  continuousMinutes: number;
  dripMinFlowLMin: number;
  dripMinutes: number;
  nightStartMin: number;
  nightEndMin: number;
  nightMinFlowLMin: number;
  nightMinutes: number;
  burstFlowLMin: number;
  burstMinutes: number;
  absenceMode: boolean;
  absenceMinFlowLMin: number;
  absenceMinutes: number;
  /** Estados que fecham a válvula automaticamente. */
  cutOn: LeakState[];
}

export const DEFAULT_LEAK_CONFIG: LeakConfig = Object.freeze({
  minFlowLMin: 0.5,
  continuousMinutes: 30,
  dripMinFlowLMin: 0.05,
  dripMinutes: 120,
  nightStartMin: 120,
  nightEndMin: 300,
  nightMinFlowLMin: 0.08,
  nightMinutes: 20,
  burstFlowLMin: 12,
  burstMinutes: 3,
  absenceMode: false,
  absenceMinFlowLMin: 0.1,
  absenceMinutes: 5,
  cutOn: ["ROMPIMENTO", "FLUXO_CONTINUO", "AUSENCIA"] as LeakState[],
}) as LeakConfig;

const ALL_STATES: LeakState[] = [
  "SEM_VAZAMENTO",
  "ROMPIMENTO",
  "FLUXO_CONTINUO",
  "AUSENCIA",
  "MICROVAZAMENTO_NOTURNO",
  "GOTEJAMENTO",
];

/** Valida uma configuração. Lista vazia = válida. */
export function validateLeakConfig(c: LeakConfig): string[] {
  const problems: string[] = [];
  if (c === null || typeof c !== "object") return ["configuração ausente"];
  const num = (name: string, v: number, min: number, max: number) => {
    if (!Number.isFinite(v)) problems.push(`${name} não é um número finito`);
    else if (v < min || v > max) problems.push(`${name} tem que estar entre ${min} e ${max}`);
  };
  num("minFlowLMin", c.minFlowLMin, 0.01, 30);
  num("continuousMinutes", c.continuousMinutes, 1, 24 * 60);
  num("dripMinFlowLMin", c.dripMinFlowLMin, 0.001, 30);
  num("dripMinutes", c.dripMinutes, 1, 24 * 60);
  num("nightStartMin", c.nightStartMin, 0, 24 * 60 - 1);
  num("nightEndMin", c.nightEndMin, 0, 24 * 60);
  num("nightMinFlowLMin", c.nightMinFlowLMin, 0.001, 30);
  num("nightMinutes", c.nightMinutes, 1, 24 * 60);
  num("burstFlowLMin", c.burstFlowLMin, 0.5, 30);
  num("burstMinutes", c.burstMinutes, 1, 60);
  num("absenceMinFlowLMin", c.absenceMinFlowLMin, 0.001, 30);
  num("absenceMinutes", c.absenceMinutes, 1, 24 * 60);
  if (typeof c.absenceMode !== "boolean") problems.push("absenceMode tem que ser booleano");
  if (c.nightEndMin <= c.nightStartMin)
    problems.push("nightEndMin tem que ser maior que nightStartMin");
  if (c.dripMinFlowLMin >= c.minFlowLMin)
    problems.push("dripMinFlowLMin tem que ser menor que minFlowLMin");
  if (c.burstFlowLMin <= c.minFlowLMin)
    problems.push("burstFlowLMin tem que ser maior que minFlowLMin");
  if (!Array.isArray(c.cutOn) || c.cutOn.some((s) => !ALL_STATES.includes(s)))
    problems.push("cutOn só aceita estados de vazamento conhecidos");
  if (Array.isArray(c.cutOn) && c.cutOn.includes("SEM_VAZAMENTO"))
    problems.push("cutOn não pode conter SEM_VAZAMENTO");
  return problems;
}

export interface LeakEvent {
  type: "leak" | "cleared";
  from: LeakState;
  to: LeakState;
  continuousMin: number;
  flowLMin: number;
  /** true quando o novo estado deve fechar a válvula. */
  shouldCut: boolean;
  at: number;
}

export function leakLabel(state: LeakState): string {
  switch (state) {
    case "SEM_VAZAMENTO":
      return "Sem vazamento";
    case "ROMPIMENTO":
      return "Rompimento provável";
    case "FLUXO_CONTINUO":
      return "Fluxo contínuo anômalo";
    case "AUSENCIA":
      return "Fluxo com a casa vazia";
    case "MICROVAZAMENTO_NOTURNO":
      return "Microvazamento noturno";
    case "GOTEJAMENTO":
      return "Gotejamento contínuo";
  }
}

export function leakAction(state: LeakState): string {
  switch (state) {
    case "SEM_VAZAMENTO":
      return "Fluxo normal. Nenhuma ação necessária.";
    case "ROMPIMENTO":
      return "Vazão altíssima sem parar: a válvula foi fechada. Confira flexíveis, caixa d'água e tubulação antes de reabrir — e chame o encanador.";
    case "FLUXO_CONTINUO":
      return "Água correndo sem parar há 30 min: a válvula foi fechada. Confira descarga, torneiras e o hidrômetro (se gira com tudo fechado, o vazamento é depois dele).";
    case "AUSENCIA":
      return "Água correndo com o modo ausência ligado: a válvula foi fechada. Peça a alguém de confiança para olhar a casa.";
    case "MICROVAZAMENTO_NOTURNO":
      return "Fluxo miúdo de madrugada, quando ninguém usa água. Confira descarga (corante no vaso revela), torneiras e flexíveis. Sem corte automático neste nível.";
    case "GOTEJAMENTO":
      return "Vazão miúda e contínua há 2 h. Confira torneiras, descarga e o flexível da máquina de lavar. Sem corte automático neste nível.";
  }
}

/** Um acumulador por limiar, com graça para mergulho curto. */
interface TrackState {
  has: boolean;
  accMin: number;
  belowMin: number;
}

/** Mergulho abaixo do limiar por menos que isto não zera o acumulador. */
const DIP_GRACE_MIN = 0.5;
/** Fração do limiar miúdo que ainda conta (quantização do sensor). */
const LOW_FLOW_TOLERANCE = 0.75;

export class LeakDetector {
  private config: LeakConfig;
  private state: LeakState = "SEM_VAZAMENTO";
  private continuous: TrackState = { has: false, accMin: 0, belowMin: 0 };
  private drip: TrackState = { has: false, accMin: 0, belowMin: 0 };
  private night: TrackState = { has: false, accMin: 0, belowMin: 0 };
  private burst: TrackState = { has: false, accMin: 0, belowMin: 0 };
  private absence: TrackState = { has: false, accMin: 0, belowMin: 0 };
  private lastFeedMs: number | null = null;

  constructor(config: LeakConfig = DEFAULT_LEAK_CONFIG) {
    const problems = validateLeakConfig(config);
    if (problems.length > 0)
      throw new Error(`configuração de vazamento inválida: ${problems.join("; ")}`);
    this.config = { ...config, cutOn: [...config.cutOn] };
  }

  get current(): LeakState {
    return this.state;
  }

  get continuousMinutes(): number {
    return this.continuous.accMin;
  }

  get absenceMode(): boolean {
    return this.config.absenceMode;
  }

  setAbsenceMode(on: boolean): void {
    this.config.absenceMode = on === true;
    if (!this.config.absenceMode) {
      this.absence = { has: false, accMin: 0, belowMin: 0 };
    }
  }

  shouldCut(state: LeakState = this.state): boolean {
    return this.config.cutOn.includes(state);
  }

  /**
   * Alimenta uma leitura. Vazão inválida (NaN, negativa, infinita) é
   * tratada como zero (fail-closed, A10): nunca vira vazamento nem
   * "tudo bem" forçado — o estado só muda com leitura válida.
   */
  feed(flowLMin: number, minuteOfDay: number, nowMs: number): LeakEvent[] {
    const events: LeakEvent[] = [];
    const flow = Number.isFinite(flowLMin) && flowLMin > 0 ? Math.min(flowLMin, 1000) : 0;
    const minute = Number.isFinite(minuteOfDay)
      ? Math.min(Math.max(Math.floor(minuteOfDay), 0), 1439)
      : 0;
    const now = Number.isFinite(nowMs) && nowMs >= 0 ? nowMs : (this.lastFeedMs ?? 0);
    const dtMin =
      this.lastFeedMs === null ? 0 : Math.min(Math.max(0, (now - this.lastFeedMs) / 60000), 24 * 60);
    this.lastFeedMs = now;
    const c = this.config;

    // `weak` = dentro da tolerância de quantização: conta igual.
    // Abaixo disso, a graça segura o acumulador por DIP_GRACE_MIN.
    const track = (t: TrackState, strong: boolean, weak: boolean): void => {
      if (strong || weak) {
        t.accMin = t.has ? t.accMin + dtMin : 0;
        t.has = true;
        t.belowMin = 0;
      } else if (t.has) {
        t.belowMin += dtMin;
        if (t.belowMin > DIP_GRACE_MIN) {
          t.has = false;
          t.accMin = 0;
          t.belowMin = 0;
        }
      }
    };
    const low = (threshold: number) => flow >= threshold * LOW_FLOW_TOLERANCE;

    track(this.continuous, flow >= c.minFlowLMin, flow >= c.minFlowLMin * 0.9);
    track(this.drip, flow >= c.dripMinFlowLMin, low(c.dripMinFlowLMin));
    const inNight = minute >= c.nightStartMin && minute < c.nightEndMin;
    track(this.night, inNight && flow >= c.nightMinFlowLMin, inNight && low(c.nightMinFlowLMin));
    track(this.burst, flow >= c.burstFlowLMin, false);
    track(
      this.absence,
      c.absenceMode && flow >= c.absenceMinFlowLMin,
      c.absenceMode && low(c.absenceMinFlowLMin),
    );

    let next: LeakState = "SEM_VAZAMENTO";
    if (this.burst.has && this.burst.accMin >= c.burstMinutes) next = "ROMPIMENTO";
    else if (this.absence.has && this.absence.accMin >= c.absenceMinutes) next = "AUSENCIA";
    else if (this.continuous.has && this.continuous.accMin >= c.continuousMinutes)
      next = "FLUXO_CONTINUO";
    else if (this.night.has && this.night.accMin >= c.nightMinutes)
      next = "MICROVAZAMENTO_NOTURNO";
    else if (this.drip.has && this.drip.accMin >= c.dripMinutes) next = "GOTEJAMENTO";

    if (next !== this.state) {
      const from = this.state;
      this.state = next;
      events.push({
        type: next === "SEM_VAZAMENTO" ? "cleared" : "leak",
        from,
        to: next,
        continuousMin: this.continuous.accMin,
        flowLMin: flow,
        shouldCut: this.shouldCut(next),
        at: now,
      });
    }
    return events;
  }
}

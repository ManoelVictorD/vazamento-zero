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

export class LeakDetector {
  private config: LeakConfig;
  private state: LeakState = "SEM_VAZAMENTO";
  private continuousMin = 0;
  private hasContinuous = false;
  private nightMin = 0;
  private hasNight = false;
  private burstMin = 0;
  private hasBurst = false;
  private absenceMin = 0;
  private hasAbsence = false;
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
    return this.continuousMin;
  }

  get absenceMode(): boolean {
    return this.config.absenceMode;
  }

  setAbsenceMode(on: boolean): void {
    this.config.absenceMode = on === true;
    if (!this.config.absenceMode) {
      this.hasAbsence = false;
      this.absenceMin = 0;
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

    const track = (active: boolean, has: boolean, acc: number): [boolean, number] =>
      active ? [true, has ? acc + dtMin : 0] : [false, 0];

    [this.hasContinuous, this.continuousMin] = track(
      flow >= c.dripMinFlowLMin,
      this.hasContinuous,
      this.continuousMin,
    );
    const inNight = minute >= c.nightStartMin && minute < c.nightEndMin;
    [this.hasNight, this.nightMin] = track(
      inNight && flow >= c.nightMinFlowLMin,
      this.hasNight,
      this.nightMin,
    );
    [this.hasBurst, this.burstMin] = track(flow >= c.burstFlowLMin, this.hasBurst, this.burstMin);
    [this.hasAbsence, this.absenceMin] = track(
      c.absenceMode && flow >= c.absenceMinFlowLMin,
      this.hasAbsence,
      this.absenceMin,
    );

    let next: LeakState = "SEM_VAZAMENTO";
    if (this.hasBurst && this.burstMin >= c.burstMinutes) next = "ROMPIMENTO";
    else if (this.hasAbsence && this.absenceMin >= c.absenceMinutes) next = "AUSENCIA";
    else if (this.continuousMin >= c.continuousMinutes && flow >= c.minFlowLMin)
      next = "FLUXO_CONTINUO";
    else if (this.hasNight && this.nightMin >= c.nightMinutes) next = "MICROVAZAMENTO_NOTURNO";
    else if (this.continuousMin >= c.dripMinutes && flow >= c.dripMinFlowLMin)
      next = "GOTEJAMENTO";

    if (next !== this.state) {
      const from = this.state;
      this.state = next;
      events.push({
        type: next === "SEM_VAZAMENTO" ? "cleared" : "leak",
        from,
        to: next,
        continuousMin: this.continuousMin,
        flowLMin: flow,
        shouldCut: this.shouldCut(next),
        at: now,
      });
    }
    return events;
  }
}

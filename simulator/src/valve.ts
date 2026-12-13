// vazamento-zero — válvula solenoide normalmente fechada (fail-safe).
//
// A válvula é NORMALMENTE FECHADA: energizada = aberta, sem energia =
// fechada por mola. Falta de luz, ESP32 travado ou fio cortado fecham a
// água — o erro seguro é ficar sem água, nunca alagar a casa.
//
// Regras da máquina de estados:
// - Corte por vazamento trava FECHADA_CORTE: só reabre com confirmação
//   manual explícita (confirm=true) depois do resfriamento — nunca
//   reabre sozinha porque "o fluxo parou" (parou porque fechou!).
// - Bypass temporário (irrigação, encher caixa, visita) suspende o
//   corte por tempo limitado (máx. 4 h) e expira sozinho.
// - Fechamento manual (viagem) também exige confirmação para reabrir.
// - Perda de energia: estado SEM_ENERGIA, válvula fechada; ao voltar,
//   exige confirmação manual (não reabre no escuro).
// - Boot/reboot: NASCE FECHADA_MANUAL (auditoria 13/12). Corte por
//   vazamento seguido de oscilação de energia nunca reabre a água
//   sobre o vazamento: quem volta confirma (botão 3 s / confirm).
//   O simulador abre explicitamente na construção do motor — ele
//   representa a casa já conferida, não o boot do hardware.
// - Falha persistente do sensor fecha (fail-closed): sensor em curto
//   não pode virar "fluxo zero, tudo bem" com a válvula aberta.
// Espelha firmware/src/valve.h.

import type { LeakState } from "./leak.js";

export type ValveState =
  | "ABERTA"
  | "FECHADA_CORTE"
  | "FECHADA_MANUAL"
  | "SEM_ENERGIA";

export interface ValveEvent {
  type:
    | "cut"
    | "manual-close"
    | "reopened"
    | "bypass-start"
    | "bypass-expired"
    | "power-loss"
    | "power-restored"
    | "sensor-fault-close";
  from: ValveState;
  to: ValveState;
  reason: string;
  at: number;
}

export const MAX_BYPASS_MINUTES = 240;
export const REOPEN_COOLDOWN_MS = 60_000;

export class ValveController {
  private state: ValveState = "FECHADA_MANUAL";
  private cutAtMs: number | null = null;
  private bypassUntilMs: number | null = null;
  private lastReason = "";

  get current(): ValveState {
    return this.state;
  }

  /** Válvula normalmente fechada: energizada somente quando aberta. */
  get energized(): boolean {
    return this.state === "ABERTA";
  }

  get isOpen(): boolean {
    return this.state === "ABERTA";
  }

  get reason(): string {
    return this.lastReason;
  }

  bypassActive(nowMs: number): boolean {
    return this.bypassUntilMs !== null && nowMs < this.bypassUntilMs;
  }

  bypassRemainingMin(nowMs: number): number {
    if (!this.bypassActive(nowMs)) return 0;
    return Math.ceil(((this.bypassUntilMs as number) - nowMs) / 60000);
  }

  /** Corte automático por vazamento. Retorna o evento ou null. */
  onLeak(leak: LeakState, shouldCut: boolean, nowMs: number): ValveEvent | null {
    if (!shouldCut || leak === "SEM_VAZAMENTO") return null;
    if (this.state !== "ABERTA") return null;
    if (this.bypassActive(nowMs)) return null; // bypass consciente do morador
    return this.transition("FECHADA_CORTE", "cut", `corte automático: ${leak}`, nowMs);
  }

  /** Falha persistente do sensor: fecha e exige confirmação p/ reabrir. */
  sensorFaultClose(nowMs: number): ValveEvent | null {
    if (this.state !== "ABERTA") return null;
    this.bypassUntilMs = null;
    return this.transition(
      "FECHADA_MANUAL",
      "sensor-fault-close",
      "falha persistente do sensor de fluxo: fechada por segurança",
      nowMs,
    );
  }

  manualClose(nowMs: number): ValveEvent | null {
    if (this.state !== "ABERTA") return null;
    this.bypassUntilMs = null;
    return this.transition("FECHADA_MANUAL", "manual-close", "fechamento manual", nowMs);
  }

  /**
   * Reabertura: exige confirm=true (o morador conferiu a casa) e, após
   * corte automático, o resfriamento de 60 s. Sem confirmação, recusa.
   */
  reopen(confirm: boolean, nowMs: number): { ok: boolean; error?: string; event?: ValveEvent } {
    if (this.state === "ABERTA") return { ok: false, error: "a válvula já está aberta" };
    if (confirm !== true)
      return {
        ok: false,
        error: "reabertura exige confirmação: confira a casa antes de liberar a água",
      };
    if (
      this.state === "FECHADA_CORTE" &&
      this.cutAtMs !== null &&
      nowMs - this.cutAtMs < REOPEN_COOLDOWN_MS
    )
      return { ok: false, error: "aguarde o resfriamento de 60 s após o corte" };
    const event = this.transition("ABERTA", "reopened", "reabertura confirmada", nowMs);
    this.cutAtMs = null;
    return { ok: true, event };
  }

  /** Bypass temporário do corte (irrigação etc.), com teto de 4 h. */
  startBypass(minutes: number, nowMs: number): { ok: boolean; error?: string; event?: ValveEvent } {
    if (!Number.isFinite(minutes) || minutes <= 0)
      return { ok: false, error: "duração do bypass inválida" };
    if (minutes > MAX_BYPASS_MINUTES)
      return { ok: false, error: `bypass máximo de ${MAX_BYPASS_MINUTES} min` };
    if (this.state !== "ABERTA")
      return { ok: false, error: "bypass só com a válvula aberta" };
    this.bypassUntilMs = nowMs + minutes * 60000;
    return {
      ok: true,
      event: {
        type: "bypass-start",
        from: this.state,
        to: this.state,
        reason: `bypass de ${Math.round(minutes)} min`,
        at: nowMs,
      },
    };
  }

  /** Avança o relógio: expira bypass vencido. */
  tick(nowMs: number): ValveEvent | null {
    if (this.bypassUntilMs !== null && nowMs >= this.bypassUntilMs) {
      this.bypassUntilMs = null;
      return {
        type: "bypass-expired",
        from: this.state,
        to: this.state,
        reason: "bypass expirou; corte automático reativado",
        at: nowMs,
      };
    }
    return null;
  }

  powerLoss(nowMs: number): ValveEvent | null {
    if (this.state === "SEM_ENERGIA") return null;
    this.bypassUntilMs = null;
    return this.transition(
      "SEM_ENERGIA",
      "power-loss",
      "sem energia: válvula normalmente fechada fecha por mola",
      nowMs,
    );
  }

  powerRestored(nowMs: number): ValveEvent | null {
    if (this.state !== "SEM_ENERGIA") return null;
    // Não reabre sozinha: fica fechada até confirmação manual.
    return this.transition(
      "FECHADA_MANUAL",
      "power-restored",
      "energia voltou; reabertura exige confirmação",
      nowMs,
    );
  }

  private transition(
    to: ValveState,
    type: ValveEvent["type"],
    reason: string,
    nowMs: number,
  ): ValveEvent {
    const from = this.state;
    this.state = to;
    this.lastReason = reason;
    if (to === "FECHADA_CORTE") this.cutAtMs = nowMs;
    return { type, from, to, reason, at: nowMs };
  }
}

export function valveLabel(state: ValveState): string {
  switch (state) {
    case "ABERTA":
      return "Aberta";
    case "FECHADA_CORTE":
      return "Fechada — corte por vazamento";
    case "FECHADA_MANUAL":
      return "Fechada manualmente";
    case "SEM_ENERGIA":
      return "Fechada — sem energia (fail-safe)";
  }
}

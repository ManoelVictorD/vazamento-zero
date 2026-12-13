// vazamento-zero — medição de fluxo por pulsos (sensor YF-S201).
//
// O registro geral da casa é um sensor de fluxo de efeito Hall
// (YF-S201 ou equivalente): cada litro que passa gera um número fixo de
// pulsos. O fator de calibração do YF-S201 é 7,5 pulsos por segundo para
// cada L/min de vazão — ou seja, 450 pulsos por litro. A constante vive
// aqui e no firmware (firmware/src/flow.h): se um mudar, o outro tem que
// mudar junto — os testes dos dois lados cobrem as mesmas fronteiras.
//
// Regras de validação (A9/A10 — nunca quebrar por dado ruim):
// - pulsos negativos, NaN ou infinitos são rejeitados (não somam, não
//   quebram o medidor);
// - vazão acima do máximo físico do sensor (30 L/min no YF-S201) é
//   tratada como falha de sensor, nunca como consumo real — um pulso
//   espúrio não pode inventar uma conta de água;
// - o contador satura no teto de 64 bits sem estourar (overflow checado).

/** Pulsos por litro do YF-S201 (7,5 pulsos/s por L/min × 60 s). */
export const PULSES_PER_LITER = 450;

/** Vazão máxima física do YF-S201 em L/min (acima disso é falha). */
export const MAX_FLOW_L_MIN = 30;

/** Janela da vazão instantânea em ms (últimos 10 s de pulsos). */
export const FLOW_WINDOW_MS = 10_000;

/**
 * Converte pulsos em litros. Entrada inválida (negativa, NaN, infinita)
 * retorna 0 — nunca propaga dado ruim (A10).
 */
export function pulsesToLiters(pulses: number): number {
  if (!Number.isFinite(pulses) || pulses <= 0) return 0;
  return pulses / PULSES_PER_LITER;
}

/** Converte litros em pulsos (arredonda para o pulso inteiro mais próximo). */
export function litersToPulses(liters: number): number {
  if (!Number.isFinite(liters) || liters <= 0) return 0;
  return Math.round(liters * PULSES_PER_LITER);
}

/**
 * Vazão em L/min a partir de `pulses` contados durante `windowSec`
 * segundos. Janela inválida (≤ 0, NaN) retorna 0.
 */
export function flowRateLMin(pulses: number, windowSec: number): number {
  if (!Number.isFinite(pulses) || !Number.isFinite(windowSec)) return 0;
  if (pulses <= 0 || windowSec <= 0) return 0;
  return pulses / PULSES_PER_LITER / (windowSec / 60);
}

/** Valida uma contagem de pulsos vinda do sensor (A9). */
export function isValidPulseCount(pulses: unknown): pulses is number {
  return (
    typeof pulses === "number" &&
    Number.isFinite(pulses) &&
    pulses >= 0 &&
    Number.isInteger(pulses)
  );
}

export type MeterState = "NORMAL" | "FALHA";

/**
 * Medidor da casa: acumula pulsos, totaliza litros e calcula a
 * vazão instantânea numa janela deslizante de 10 s. O relógio é injetado
 * (`nowMs`) para o código ser testável sem timers.
 *
 * Falha (fail-closed, A10/A30): se a vazão instantânea passar do máximo
 * físico do sensor, o medidor entra em FALHA e para de acumular — um
 * sensor em curto não pode inventar consumo. Uma leitura plausível tira
 * da FALHA (o estado volta a NORMAL e a acumulação recomeça).
 */
export class FlowMeter {
  private totalPulses = 0;
  private readonly window: Array<{ at: number; pulses: number }> = [];
  private state: MeterState = "NORMAL";

  /** Total acumulado em litros (desde a criação ou o último reset). */
  get totalLiters(): number {
    return this.totalPulses / PULSES_PER_LITER;
  }

  /** Total acumulado em m³ (a unidade da conta de água). */
  get totalM3(): number {
    return this.totalLiters / 1000;
  }

  get currentState(): MeterState {
    return this.state;
  }

  /**
   * Registra `pulses` contados em `nowMs`. `elapsedMs` é o tempo (em ms)
   * durante o qual esses pulsos foram contados (padrão: 1 000 ms — uma
   * leitura por segundo, como o firmware faz). Retorna `false` quando a
   * entrada é inválida (rejeitada, sem acumular) — o chamador decide o
   * que logar; o medidor nunca quebra.
   */
  addPulses(pulses: number, nowMs: number, elapsedMs = 1000): boolean {
    if (!isValidPulseCount(pulses)) return false;
    if (!Number.isFinite(nowMs) || nowMs < 0) return false;
    if (!Number.isFinite(elapsedMs) || elapsedMs <= 0) return false;
    if (pulses === 0) {
      this.pruneWindow(nowMs);
      return true;
    }
    // Checagem de plausibilidade física: pulsos demais num instante só
    // não são água — são ruído/curto no sensor. A checagem é sobre a
    // vazão DESTE lote (pulsos / tempo decorrido), não sobre a janela
    // deslizante: a janela oscila na borda (9 ou 10 entradas) e faria um
    // fluxo legítimo perto do limite piscar entre NORMAL e FALHA.
    const rate = flowRateLMin(pulses, elapsedMs / 1000);
    if (rate > MAX_FLOW_L_MIN * 60) {
      // Um único lote absurdo (ex.: 100 000 pulsos de uma vez) é falha.
      this.state = "FALHA";
      return false;
    }
    if (rate > MAX_FLOW_L_MIN) {
      // Vazão acima do máximo físico do sensor: falha, sem acumular.
      this.state = "FALHA";
      return false;
    }
    this.window.push({ at: nowMs, pulses });
    this.pruneWindow(nowMs);
    if (this.totalPulses > Number.MAX_SAFE_INTEGER - pulses) return false; // saturação
    this.totalPulses += pulses;
    if (this.state === "FALHA") this.state = "NORMAL";
    return true;
  }

  /** Vazão instantânea em L/min (janela deslizante de 10 s). */
  flowRateLMin(nowMs: number): number {
    this.pruneWindow(nowMs);
    let pulses = 0;
    for (const entry of this.window) pulses += entry.pulses;
    const windowSec = FLOW_WINDOW_MS / 1000;
    return flowRateLMin(pulses, windowSec);
  }

  /** Zera o acumulado (ex.: virada de mês, após a leitura registrada). */
  reset(): void {
    this.totalPulses = 0;
    this.window.length = 0;
    this.state = "NORMAL";
  }

  private pruneWindow(nowMs: number): void {
    const cutoff = nowMs - FLOW_WINDOW_MS;
    while (this.window.length > 0 && (this.window[0]?.at ?? 0) < cutoff) {
      this.window.shift();
    }
  }
}

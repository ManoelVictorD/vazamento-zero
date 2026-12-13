// vazamento-zero — histórico de consumo e custo do desperdício.
//
// Agrega litros por hora do dia (24 baldes) e por dia (até 90 dias),
// estima o custo com tarifa configurável (R$/m³ — cada cidade tem a
// sua; o padrão é só um exemplo rotulado) e projeta quanto um
// vazamento custaria se ninguém percebesse.

export const MAX_HISTORY_DAYS = 90;
/** Tarifa de EXEMPLO (R$/m³) — ajuste para a sua concessionária. */
export const EXAMPLE_TARIFF_BRL_M3 = 12;

export interface DayTotal {
  dateKey: string;
  liters: number;
}

export class ConsumptionHistory {
  private readonly hourly = new Array<number>(24).fill(0);
  private readonly days = new Map<string, number>();
  private total = 0;
  private nightLiters = 0;

  /** Registra litros consumidos. Entrada inválida é ignorada (A10). */
  record(dateKey: string, minuteOfDay: number, liters: number): boolean {
    if (typeof dateKey !== "string" || !/^\d{4}-\d{2}-\d{2}$/.test(dateKey)) return false;
    if (!Number.isFinite(minuteOfDay) || minuteOfDay < 0 || minuteOfDay > 1439) return false;
    if (!Number.isFinite(liters) || liters <= 0 || liters > 100_000) return false;
    const hour = Math.floor(minuteOfDay / 60);
    this.hourly[hour] = (this.hourly[hour] ?? 0) + liters;
    this.days.set(dateKey, (this.days.get(dateKey) ?? 0) + liters);
    if (this.days.size > MAX_HISTORY_DAYS) {
      const oldest = [...this.days.keys()].sort()[0];
      if (oldest !== undefined) this.days.delete(oldest);
    }
    this.total += liters;
    if (minuteOfDay >= 120 && minuteOfDay < 300) this.nightLiters += liters;
    return true;
  }

  get totalLiters(): number {
    return this.total;
  }

  get totalM3(): number {
    return this.total / 1000;
  }

  /** Litros consumidos entre 02:00 e 05:00 (janela do microvazamento). */
  get nightLitersTotal(): number {
    return this.nightLiters;
  }

  hourlyLiters(): number[] {
    return [...this.hourly];
  }

  dailyTotals(): DayTotal[] {
    return [...this.days.entries()]
      .sort(([a], [b]) => a.localeCompare(b))
      .map(([dateKey, liters]) => ({ dateKey, liters }));
  }

  dayLiters(dateKey: string): number {
    return this.days.get(dateKey) ?? 0;
  }

  averageDailyLiters(): number {
    if (this.days.size === 0) return 0;
    let sum = 0;
    for (const v of this.days.values()) sum += v;
    return sum / this.days.size;
  }

  /** Hora de maior consumo (0–23) ou -1 sem dados. */
  peakHour(): number {
    let best = -1;
    let bestValue = 0;
    this.hourly.forEach((v, h) => {
      if (v > bestValue) {
        bestValue = v;
        best = h;
      }
    });
    return best;
  }

  costBRL(tariffBRLPerM3: number = EXAMPLE_TARIFF_BRL_M3): number {
    if (!Number.isFinite(tariffBRLPerM3) || tariffBRLPerM3 < 0) return 0;
    return this.totalM3 * tariffBRLPerM3;
  }
}

/** Litros que um fluxo contínuo desperdiça em N dias. */
export function wasteLiters(flowLMin: number, days: number): number {
  if (!Number.isFinite(flowLMin) || !Number.isFinite(days)) return 0;
  if (flowLMin <= 0 || days <= 0) return 0;
  return flowLMin * 60 * 24 * days;
}

/** Custo (R$) do desperdício projetado, com tarifa configurável. */
export function wasteCostBRL(
  flowLMin: number,
  days: number,
  tariffBRLPerM3: number = EXAMPLE_TARIFF_BRL_M3,
): number {
  if (!Number.isFinite(tariffBRLPerM3) || tariffBRLPerM3 < 0) return 0;
  return (wasteLiters(flowLMin, days) / 1000) * tariffBRLPerM3;
}

export function formatBRL(value: number): string {
  const safe = Number.isFinite(value) ? value : 0;
  return safe.toLocaleString("pt-BR", { style: "currency", currency: "BRL" });
}

export function formatLiters(liters: number): string {
  const safe = Number.isFinite(liters) && liters > 0 ? liters : 0;
  if (safe >= 1000)
    return `${(safe / 1000).toLocaleString("pt-BR", { maximumFractionDigits: 2 })} m³`;
  return `${Math.round(safe).toLocaleString("pt-BR")} L`;
}

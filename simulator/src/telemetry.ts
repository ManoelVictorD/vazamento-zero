// vazamento-zero — telemetria e comandos (MQTT / webhook local).
//
// Toda entrada externa é validada antes de usar (A9): tamanho máximo,
// campos conhecidos apenas, tipos e faixas. Comando de reabrir a
// válvula SEM confirmação é recusado aqui e na ValveController —
// defesa em profundidade: uma mensagem MQTT forjada não reabre a água.
// O webhook é LOCAL por desenho: só endereços da rede da casa
// (privados, localhost, .local) — nunca URL pública nem metadados de
// nuvem (169.254.169.254), que é o vetor clássico de SSRF.

import type { LeakState } from "./leak.js";
import type { ValveState } from "./valve.js";

export const MAX_PAYLOAD_BYTES = 4096;

export interface Telemetry {
  deviceId: string;
  flowLMin: number;
  totalLiters: number;
  leak: LeakState;
  valve: ValveState;
  ts: number;
}

const LEAK_STATES = new Set([
  "SEM_VAZAMENTO",
  "ROMPIMENTO",
  "FLUXO_CONTINUO",
  "AUSENCIA",
  "MICROVAZAMENTO_NOTURNO",
  "GOTEJAMENTO",
]);
const VALVE_STATES = new Set(["ABERTA", "FECHADA_CORTE", "FECHADA_MANUAL", "SEM_ENERGIA"]);
const DEVICE_ID_RE = /^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$/;

function parseJsonObject(input: unknown): Record<string, unknown> | null {
  let value: unknown = input;
  if (typeof input === "string") {
    if (input.length === 0 || input.length > MAX_PAYLOAD_BYTES) return null;
    try {
      value = JSON.parse(input) as unknown;
    } catch {
      return null;
    }
  }
  if (value === null || typeof value !== "object" || Array.isArray(value)) return null;
  return value as Record<string, unknown>;
}

function onlyKnownKeys(obj: Record<string, unknown>, allowed: string[]): boolean {
  return Object.keys(obj).every((k) => allowed.includes(k));
}

function finiteIn(v: unknown, min: number, max: number): v is number {
  return typeof v === "number" && Number.isFinite(v) && v >= min && v <= max;
}

/** Valida uma telemetria recebida. null = recusada (nunca quebra). */
export function parseTelemetry(input: unknown): Telemetry | null {
  const obj = parseJsonObject(input);
  if (obj === null) return null;
  if (!onlyKnownKeys(obj, ["deviceId", "flowLMin", "totalLiters", "leak", "valve", "ts"]))
    return null;
  if (typeof obj.deviceId !== "string" || !DEVICE_ID_RE.test(obj.deviceId)) return null;
  if (!finiteIn(obj.flowLMin, 0, 30)) return null; // teto físico do YF-S201
  if (!finiteIn(obj.totalLiters, 0, 1e9)) return null;
  if (typeof obj.leak !== "string" || !LEAK_STATES.has(obj.leak)) return null;
  if (typeof obj.valve !== "string" || !VALVE_STATES.has(obj.valve)) return null;
  if (!finiteIn(obj.ts, 0, 4102444800000)) return null; // até 2100-01-01
  return {
    deviceId: obj.deviceId,
    flowLMin: obj.flowLMin,
    totalLiters: obj.totalLiters,
    leak: obj.leak as LeakState,
    valve: obj.valve as ValveState,
    ts: obj.ts,
  };
}

export type Command =
  | { action: "fechar" }
  | { action: "abrir"; confirm: true }
  | { action: "bypass"; minutes: number }
  | { action: "ausencia"; on: boolean };

/** Valida um comando remoto. Reabrir sem confirm=true é recusado. */
export function parseCommand(input: unknown): Command | null {
  const obj = parseJsonObject(input);
  if (obj === null) return null;
  if (!onlyKnownKeys(obj, ["action", "confirm", "minutes", "on"])) return null;
  switch (obj.action) {
    case "fechar":
      return { action: "fechar" };
    case "abrir":
      return obj.confirm === true ? { action: "abrir", confirm: true } : null;
    case "bypass":
      return finiteIn(obj.minutes, 1, 240)
        ? { action: "bypass", minutes: Math.floor(obj.minutes) }
        : null;
    case "ausencia":
      return typeof obj.on === "boolean" ? { action: "ausencia", on: obj.on } : null;
    default:
      return null;
  }
}

/** Payload de alerta para MQTT/webhook (só dados do dispositivo). */
export function buildAlertPayload(t: Telemetry, message: string): string {
  const safeMessage = String(message ?? "")
    .replace(/[\u0000-\u001f\u007f]/g, " ")
    .slice(0, 500);
  return JSON.stringify({
    deviceId: t.deviceId,
    leak: t.leak,
    valve: t.valve,
    flowLMin: t.flowLMin,
    totalLiters: t.totalLiters,
    ts: t.ts,
    message: safeMessage,
  });
}

/**
 * Webhook só local: http/https para localhost, .local ou IP privado
 * (10/8, 172.16/12, 192.168/16). Recusa credenciais na URL, IP público
 * e link-local (169.254/16 — metadados de nuvem).
 */
export function isLocalWebhookUrl(raw: unknown): boolean {
  if (typeof raw !== "string" || raw.length === 0 || raw.length > 2048) return false;
  let url: URL;
  try {
    url = new URL(raw);
  } catch {
    return false;
  }
  if (url.protocol !== "http:" && url.protocol !== "https:") return false;
  if (url.username !== "" || url.password !== "") return false;
  // Percent-encoding na autoridade é contorno clássico de parser
  // diferencial (elevação 16/12, espelha o firmware): recusa sempre.
  const autoridade = raw.slice(raw.indexOf("://") + 3).split(/[/?#]/, 1)[0] ?? "";
  if (autoridade.includes("%")) return false;
  const host = url.hostname.toLowerCase();
  if (host === "localhost") return true;
  // *.local só com rótulos DNS válidos: ".local" puro e "foo_bar.local"
  // eram aceitos aqui e recusados no firmware (divergência = bypass).
  if (host.endsWith(".local")) {
    return host
      .split(".")
      .every((rotulo) => /^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/.test(rotulo));
  }
  const m = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(host);
  if (m === null) return false;
  const parts = m.slice(1).map(Number);
  if (parts.some((p) => p > 255)) return false;
  const [a, b] = parts as [number, number, number, number];
  if (a === 10) return true;
  if (a === 172 && b >= 16 && b <= 31) return true;
  if (a === 192 && b === 168) return true;
  if (a === 127) return true;
  return false;
}

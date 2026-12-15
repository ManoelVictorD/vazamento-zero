import { describe, expect, it } from "vitest";
import {
  buildAlertPayload,
  isLocalWebhookUrl,
  parseCommand,
  parseTelemetry,
} from "./telemetry.js";

const valid = {
  deviceId: "casa-01",
  flowLMin: 1.8,
  totalLiters: 1234.5,
  leak: "FLUXO_CONTINUO",
  valve: "FECHADA_CORTE",
  ts: 1765000000000,
};

describe("parseTelemetry", () => {
  it("aceita telemetria válida (objeto e JSON)", () => {
    expect(parseTelemetry(valid)?.deviceId).toBe("casa-01");
    expect(parseTelemetry(JSON.stringify(valid))?.flowLMin).toBe(1.8);
  });
  it("recusa campo desconhecido, tipo errado e faixa impossível", () => {
    expect(parseTelemetry({ ...valid, extra: 1 })).toBeNull();
    expect(parseTelemetry({ ...valid, flowLMin: "1.8" })).toBeNull();
    expect(parseTelemetry({ ...valid, flowLMin: 31 })).toBeNull();
    expect(parseTelemetry({ ...valid, totalLiters: -1 })).toBeNull();
    expect(parseTelemetry({ ...valid, leak: "TUDO_BEM" })).toBeNull();
    expect(parseTelemetry({ ...valid, deviceId: "../etc" })).toBeNull();
  });
  it("recusa JSON quebrado, gigante e não-objeto", () => {
    expect(parseTelemetry("{quebrado")).toBeNull();
    expect(parseTelemetry("x".repeat(5000))).toBeNull();
    expect(parseTelemetry([valid])).toBeNull();
    expect(parseTelemetry(null)).toBeNull();
    expect(parseTelemetry(42)).toBeNull();
  });
});

describe("parseCommand", () => {
  it("fechar e ausência são aceitos", () => {
    expect(parseCommand({ action: "fechar" })).toEqual({ action: "fechar" });
    expect(parseCommand({ action: "ausencia", on: true })).toEqual({
      action: "ausencia",
      on: true,
    });
  });
  it("abrir sem confirmação é recusado (defesa em profundidade)", () => {
    expect(parseCommand({ action: "abrir" })).toBeNull();
    expect(parseCommand({ action: "abrir", confirm: false })).toBeNull();
    expect(parseCommand({ action: "abrir", confirm: true })).toEqual({
      action: "abrir",
      confirm: true,
    });
  });
  it("bypass respeita o teto de 240 min", () => {
    expect(parseCommand({ action: "bypass", minutes: 60 })).toEqual({
      action: "bypass",
      minutes: 60,
    });
    expect(parseCommand({ action: "bypass", minutes: 241 })).toBeNull();
    expect(parseCommand({ action: "bypass", minutes: "60" })).toBeNull();
  });
  it("ação desconhecida e campo extra são recusados", () => {
    expect(parseCommand({ action: "explodir" })).toBeNull();
    expect(parseCommand({ action: "fechar", admin: true })).toBeNull();
  });
});

describe("isLocalWebhookUrl (webhook só local, anti-SSRF)", () => {
  it("aceita rede da casa", () => {
    expect(isLocalWebhookUrl("http://192.168.0.10:8123/api/webhook/x")).toBe(true);
    expect(isLocalWebhookUrl("http://10.0.0.5/hook")).toBe(true);
    expect(isLocalWebhookUrl("http://172.16.0.9/hook")).toBe(true);
    expect(isLocalWebhookUrl("http://localhost:1880/hook")).toBe(true);
    expect(isLocalWebhookUrl("https://raspberrypi.local/hook")).toBe(true);
  });
  it("recusa público, metadados de nuvem e credencial na URL", () => {
    expect(isLocalWebhookUrl("https://example.com/hook")).toBe(false);
    expect(isLocalWebhookUrl("http://169.254.169.254/latest/meta-data/")).toBe(false);
    expect(isLocalWebhookUrl("http://8.8.8.8/hook")).toBe(false);
    const withCreds = ["http://", "user", ":", "pass", "@192.168.0.10/hook"].join("");
    expect(isLocalWebhookUrl(withCreds)).toBe(false);
    expect(isLocalWebhookUrl("ftp://192.168.0.10/hook")).toBe(false);
    // Contornos da auditoria 13/12 (prefixo de string no firmware):
    expect(isLocalWebhookUrl("http://" + "192.168.1.1" + "@evil.example/")).toBe(false);
    expect(isLocalWebhookUrl("http://172.200.1.1/")).toBe(false);
    expect(isLocalWebhookUrl("http://172.32.0.1/")).toBe(false);
    expect(isLocalWebhookUrl("http://localhost.evil.example/")).toBe(false);
    expect(isLocalWebhookUrl("http://192.168.evil.example/")).toBe(false);
    expect(isLocalWebhookUrl("não é url")).toBe(false);
    expect(isLocalWebhookUrl(42)).toBe(false);
  });
});

describe("buildAlertPayload", () => {
  it("gera JSON válido e sanitiza a mensagem", () => {
    const t = parseTelemetry(valid);
    if (t === null) throw new Error("fixture inválida");
    const payload = JSON.parse(buildAlertPayload(t, "alerta\ncom\tcontrole")) as {
      message: string;
      leak: string;
    };
    expect(payload.leak).toBe("FLUXO_CONTINUO");
    expect(payload.message).not.toContain("\n");
  });
});

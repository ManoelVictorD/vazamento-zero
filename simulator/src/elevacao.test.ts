// Elevação 16/12/2026 — anti-SSRF espelhado firmware×simulador,
// performance do motor e property-based com semente fixa.
import { describe, expect, it } from "vitest";
import { isLocalWebhookUrl } from "./telemetry.js";
import { CasaEngine } from "./engine.js";

describe("anti-SSRF isLocalWebhookUrl (elevação 16/12)", () => {
  it("aceita rede da casa", () => {
    for (const u of [
      "http://192.168.0.10:8123/hook", "http://10.0.0.5/hook",
      "http://172.31.255.1/hook", "http://127.0.0.1/hook",
      "http://localhost:1880/hook", "https://raspberrypi.local/hook",
    ]) expect(isLocalWebhookUrl(u), u).toBe(true);
  });
  it("recusa contornos (mesma família do firmware)", () => {
    for (const u of [
      "http://192.168.1.1@evil.example/", "http://172.200.1.1/",
      "http://localhost.evil.example/", "http://192.168.evil.example/",
      "http://169.254.169.254/latest/meta-data/", "http://8.8.8.8/",
      "https://example.com/", "ftp://192.168.0.10/",
      "http://.local/hook", "http://foo_bar.local/hook",
      "http://%31%32%37.0.0.1/hook", "http://0.0.0.0/hook",
      "http://100.64.0.1/hook", "http://[::1]/hook",
      "", null, undefined, 42, {},
    ]) expect(isLocalWebhookUrl(u), String(u)).toBe(false);
  });
});

describe("performance + property (elevação 16/12)", () => {
  it("motor avança 30 dias de minutos dentro do orçamento", () => {
    const engine = new CasaEngine();
    const inicio = performance.now();
    for (let i = 0; i < 30 * 24 * 60; i++) engine.stepMinute(0.5);
    expect(performance.now() - inicio).toBeLessThan(5000);
  });
  it("URL aleatória nunca é aceita fora da allowlist", () => {
    let seed = 20261216;
    const rnd = () => (seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648;
    for (let i = 0; i < 500; i++) {
      const host = Array.from({ length: 12 }, () =>
        "abcxyz019.-_@%".charAt(Math.floor(rnd() * 14))).join("");
      if (isLocalWebhookUrl(`http://${host}/hook`)) {
        expect(host === "localhost" || host.endsWith(".local")).toBe(true);
      }
    }
  });
});

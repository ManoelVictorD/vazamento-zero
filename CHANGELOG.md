# Changelog — Vazamento Zero

## 1.0.0 — 2026-12-13

Primeira versão pública (lote 13/12/2026 do programa de projetos
diários, ideia aprovada em 11/12/2026).

- Detector de vazamento por comportamento: rompimento, fluxo contínuo,
  modo ausência, microvazamento noturno e gotejamento, com limiares
  configuráveis e corte automático nos casos graves.
- Válvula solenoide normalmente fechada (fail-safe): sem energia
  fecha; reabertura só com confirmação manual e resfriamento;
  bypass temporário com expiração automática.
- Firmware ESP32 (PlatformIO): YF-S201 por interrupção, buzzer/LED,
  botão físico de confirmação, MQTT local, webhook só local, NTP.
- Simulador TypeScript com o mesmo motor (69 testes, incluindo fuzz
  em telemetria/comandos) e painel web sem hardware (cenários,
  vazão manual, histórico por hora, custo estimado).
- 22 testes Unity do firmware (fluxo, detector, válvula) e build
  ESP32 no CI.
- CI completo: testes, lint, build web + ESP32, audit, Gitleaks (A51),
  TruffleHog `--verify`, Semgrep, Trivy, Scorecard, Socket, ZAP,
  uptime, console silencioso (A39), ações por SHA + `actions.lock`.
- Lista de materiais com estimativa datada (~R$ 84, pesquisa de
  11/12/2026), esquema de ligação e limites honestos no README.

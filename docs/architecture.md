# Arquitetura — Vazamento Zero

## Princípio

A decisão que importa (fechar a água) é **local, determinística e
fail-safe**: roda no ESP32, sem rede, sem nuvem, sem conta. Rede é só
alerta e telemetria opcionais. O mesmo motor de decisão existe em três
lugares que se espelham e são testados nas mesmas fronteiras:

| Camada | Onde | Papel |
|---|---|---|
| Firmware | `firmware/src` (C++17, PlatformIO) | pulsos, detector, válvula, buzzer/LED, MQTT/webhook locais |
| Simulador | `simulator/src` (TypeScript, vitest) | o mesmo motor no host: testes, fuzz, cenários |
| Painel | `web/src` (Vite + TS, zero runtime deps) | demo sem hardware no GitHub Pages |

## Módulos do motor (espelhados TS ⇄ C++)

- `flow` — YF-S201: 450 pulsos/L, teto físico 30 L/min, estado FALHA
  para leitura impossível (nunca inventa consumo).
- `leak` — detector por comportamento: rompimento, fluxo contínuo,
  ausência, microvazamento noturno, gotejamento. Relógio injetado,
  um evento por transição, acumulação em ms (feed de 1 s no firmware,
  1 min no simulador).
- `valve` — máquina de estados da válvula normalmente fechada:
  corte travado, reabertura com confirmação + resfriamento, bypass
  temporário com expiração, perda de energia = fechada.
- `history` (só TS/painel) — consumo por hora/dia, janela noturna,
  custo e projeção de desperdício.
- `telemetry` (só TS; firmware valida equivalente) — parsers estritos
  de telemetria/comando e webhook só local (anti-SSRF).
- `engine` (só TS) — casa simulada minuto a minuto ligando medidor,
  detector, válvula e histórico; cenários do painel e dos testes.

## Fluxo de dados

```
YF-S201 ─pulsos─► ISR ─► FlowMeter ─► LeakDetector ─► ValveController ─► MOSFET ─► válvula NC
                              │              │                 │
                              └──── telemetria MQTT local / webhook local / buzzer+LED
Comando MQTT local ─► validação estrita ─► fechar / abrir(confirm) / bypass / ausência
Botão físico 3 s ─► confirmação de reabertura
```

## Decisões

- **Corte só nos casos graves.** Microvazamento/gotejamento alertam
  sem cortar: deixar a casa sem água por gotejo gera mais dano (e o
  usuário desliga o sistema). Configurável em `cutOn`.
- **Reabertura nunca automática.** Fluxo zero após o corte é efeito
  do corte, não prova de conserto.
- **Bypass com expiração.** Uso longo legítimo é consciente e
  temporário (máx. 4 h); esquecer o bypass ligado não desarma a casa.
- **Sem nuvem por desenho.** Privacidade de rotina e independência de
  serviço externo; integração é com a rede da casa (Home Assistant).
- **Identidade visual própria** do painel: azul-royal + ciano +
  grafite claro.

## Limites

Ver "Limites honestos" no README e `THREAT-MODEL.md`. Em resumo: não
substitui encanador/seguro, não vê vazamento antes do registro, sensor
não é hidrômetro certificado e sem energia a casa fica sem água.

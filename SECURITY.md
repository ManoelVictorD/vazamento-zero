# Segurança — Vazamento Zero

## Reportar uma vulnerabilidade

Use o **Private Vulnerability Reporting** do GitHub (aba Security →
Report a vulnerability) ou escreva para victorduarterabelo@gmail.com.
Não abra issue pública com detalhe explorável antes da correção.
Resposta alvo: confirmação em até 7 dias.

## Escopo e desenho

- **Decisão local:** detecção e corte rodam no ESP32. Sem Wi-Fi, sem
  MQTT e sem nuvem, a proteção continua (buzzer, LED e válvula).
- **Fail-safe físico:** válvula solenoide normalmente fechada —
  energizada abre, sem energia fecha por mola. O pino do MOSFET nasce
  em LOW e a válvula nasce fechada a cada boot/reboot, só abrindo com
  confirmação humana — oscilação de energia após um corte nunca
  reabre a água sobre o vazamento. Falha persistente do sensor
  também alerta e fecha.
- **Reabertura exige confirmação:** botão físico por 3 s ou comando
  MQTT `{"action":"abrir","confirm":true}`. Comando sem confirmação é
  recusado no parser (simulador) e no firmware — defesa em profundidade.
- **MQTT no padrão seguro (ESP-09):** TLS 8883 com CA + usuário/senha
  por dispositivo (`MQTT_USE_TLS` + `MQTT_CA_CERT`; sem CA ou sem
  credencial, recusa — fail-closed). Texto claro 1883 só na bancada
  local explícita, sem credencial e sem subscribe de comando.
  Webhook só aceita endereço local validado por parse de host
  (192.168/16, 10/8, 172.16/12, localhost, .local) — URL pública,
  userinfo e link-local (169.254/16, metadados de nuvem) são
  recusados (anti-SSRF), sem seguir redirect.
- **Nenhuma credencial no código:** Wi-Fi/MQTT vivem em
  `firmware/src/secrets.h`, fora do Git (`.gitignore`), gerado do
  `secrets.h.example`. Sem ele, o firmware funciona só localmente.
- **Entrada validada (A9/A10):** telemetria e comandos têm tamanho
  máximo, campos conhecidos apenas, tipos e faixas — fuzz em CI cobre
  os parsers. Vazão fisicamente impossível (> 30 L/min no YF-S201) é
  falha de sensor, nunca consumo.
- **Site estático:** painel no GitHub Pages com CSP via meta, zero
  requisições externas, zero dependências de runtime, frame-buster e
  console totalmente silencioso (A39). `security.txt` publicado (A50).
- **Cadeia de suprimentos:** ações do CI fixadas por SHA com
  `actions.lock` (transitivas incluídas), permissões mínimas,
  `persist-credentials: false`, Gitleaks com `[extend] useDefault=true`
  (A51), TruffleHog `--verify`, Semgrep/Trivy com SARIF, Dependabot,
  secret scanning + push protection, Socket e ZAP contra o site.

## Segurança elétrica e da água (instalação)

- Válvula **12 V DC normalmente fechada, uso contínuo** — nunca
  127/220 V na tubulação. Fonte isolada, diodo de flyback no MOSFET,
  caixa IP65, eletrônica longe de respingo.
- Instalação hidráulica por encanador, com bypass manual em paralelo.
- Este projeto **não substitui** encanador, registro manual nem seguro
  residencial. Sem energia a casa fica sem água (fail-safe) — avalie
  esse risco antes de instalar onde água contínua é crítica.

## Versões suportadas

A versão no branch `main` é a suportada. Correções de segurança entram
no `main` e são registradas no `CHANGELOG.md`.

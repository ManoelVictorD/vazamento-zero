# Vazamento Zero

![Captura do simulador do Vazamento Zero: estado sem vazamento, válvula aberta, indicadores de vazão e consumo e escolha de cenário.](docs/captura-interface.png)

Captura real da interface, gerada localmente em 20/12/2026 a partir do código deste repositório.


> **A água corta sozinha antes de alagar.** Sensor de fluxo no registro
> geral, detector que entende o comportamento do consumo e válvula
> normalmente fechada que fecha no vazamento — mesmo sem internet.

Um flexível estoura de madrugada, a descarga vaza por meses, a torneira
fica aberta na viagem. O hidrômetro gira, ninguém olha — e a conta (ou o
vizinho de baixo) avisa tarde demais. Uma descarga vazando a 1,8 L/min
desperdiça **~78 m³ por mês**; um flexível rompido a 18 L/min alaga a
casa em minutos.

O **Vazamento Zero** fecha esse ciclo com hardware barato e decisão
local: ESP32 + sensor de fluxo YF-S201 + válvula solenoide normalmente
fechada, instalados depois do registro geral. Nenhum uso normal de água
é contínuo — vazamento é. É esse comportamento que o detector lê.

**Demonstração (sem hardware):** https://manoelvictord.github.io/vazamento-zero/

## O que ele faz

- **Detecta pelo comportamento** (limiares configuráveis):
  - **Rompimento** — ≥ 12 L/min por 3 min (flexível estourado, cano
    rompido): **corte automático**.
  - **Fluxo contínuo** — ≥ 0,5 L/min sem pausa por 30 min (descarga
    vazando, torneira esquecida): **corte automático**.
  - **Modo ausência** — casa vazia e qualquer fluxo ≥ 0,1 L/min por
    5 min: **corte automático**.
  - **Microvazamento noturno** — ≥ 0,08 L/min entre 02:00 e 05:00 por
    20 min: alerta, **sem corte** (não deixar a casa sem água por gotejo).
  - **Gotejamento** — vazão miúda contínua por 2 h: alerta, sem corte.
- **Corta com fail-safe** — a válvula é **normalmente fechada**:
  energizada = aberta; sem energia, a mola fecha. Falta de luz, ESP32
  travado ou fio cortado fecham a água. O erro seguro é ficar sem água,
  nunca alagar. Reabertura após corte exige confirmação manual (botão
  físico por 3 s ou comando com `confirm:true`) — nunca reabre sozinha
  porque "o fluxo parou" (parou porque fechou). **A cada boot/reboot
  ela nasce fechada** e espera essa confirmação: corte por vazamento
  seguido de oscilação de energia nunca reabre a água sobre o
  vazamento. Falha persistente do sensor também alerta e fecha.
- **Uso legítimo longo** — bypass temporário (irrigação, encher caixa)
  suspende o corte por até 4 h e expira sozinho; se expirar com
  vazamento em curso, corta na expiração.
- **Alerta local** — buzzer + LED na hora; MQTT e webhook **locais**
  (Home Assistant, Mosquitto, ntfy self-hosted) quando configurados. A
  detecção e o corte **não dependem de rede nem de nuvem**.
- **Histórico de consumo** — litros por hora/dia, janela da madrugada e
  custo estimado com tarifa configurável (o padrão é exemplo rotulado).
- **Simula sem hardware** — o mesmo motor roda no navegador: cenários
  (normal, descarga, microvazamento noturno, rompimento, irrigação,
  viagem), vazão manual, válvula, bypass e gráfico por hora.

## Lista de materiais

> **Custo estimado: ~R$ 84 no total** — estimativa de pesquisa feita em
> **11/12/2026** (componentes avulsos em lojas de eletrônica/maker no
> Brasil). É estimativa com data, **não preço garantido**: confira os
> preços atuais antes de comprar; frete e conexões hidráulicas variam.

| Item | Especificação | Estimativa (11/12/2026) |
|---|---|---|
| ESP32 DevKit | ESP32-WROOM-32, Wi-Fi 2,4 GHz | ~R$ 32 |
| Sensor de fluxo | YF-S201 (1–30 L/min, 450 pulsos/L, rosca 1/2") | ~R$ 18 |
| Válvula solenoide | 1/2", **normalmente fechada**, 12 V DC, uso contínuo | ~R$ 22 |
| MOSFET + diodo | IRLZ44N (ou módulo relé 5 V) + 1N4007 (flyback) | ~R$ 5 |
| Fonte 12 V DC | 1 A, isolada (alimenta válvula; ESP32 via regulador/USB) | ~R$ 7 |
| Buzzer + LEDs + botão | buzzer ativo 5 V, 2 LEDs, botão momentâneo | incluído |
| **Total estimado** | | **~R$ 84** |

Fora da estimativa: conexões/adaptadores hidráulicos (dependem da sua
tubulação), caixa IP65, fios e o trabalho do encanador.

> **Atenção à válvula:** tem que ser **normalmente fechada** e adequada
> a **uso contínuo** (ela fica energizada o tempo todo com a casa em
> uso normal). Válvula de máquina de lavar comum esquenta e não serve
> para ficar ligada 24 h — confira a especificação do fabricante.

## Montagem

Esquema de ligação completo, pinos e cuidados elétricos/hidráulicos em
[`docs/fiacao.md`](docs/fiacao.md). Resumo:

```
Registro geral ──► YF-S201 ──► Válvula solenoide NC ──► casa
                      │                    ▲
                   GPIO 34           MOSFET (GPIO 26)
                      └── ESP32 ── buzzer/LEDs/botão ── Wi-Fi local (MQTT/webhook)
```

1. **Hidráulica (encanador):** depois do registro geral, na ordem
   sensor → válvula, respeitando a seta de fluxo do YF-S201. Mantenha
   um bypass manual (registro) em paralelo para manutenção.
2. **Eletrônica:** sensor em 5 V (sinal em GPIO 34), MOSFET chaveando
   os 12 V da válvula com diodo de flyback, fonte isolada, tudo em
   caixa IP65 longe de respingo. **Nunca 127/220 V na tubulação.**
3. **Firmware:** copie `firmware/src/secrets.h.example` para
   `secrets.h`, preencha Wi-Fi/MQTT locais e grave com PlatformIO.
4. **Teste antes de confiar:** simule os cenários no painel web, depois
   abra uma torneira por 35 min e confirme o corte; desligue a energia
   e confirme que a válvula fecha.

## Como usar

### Painel (sem hardware, agora)

1. Abra https://manoelvictord.github.io/vazamento-zero/
2. O cenário "Descarga vazando" já começa selecionado: clique em
   **+24 h** e veja o corte em ~30 min e o desperdício contido.
3. Troque para "Flexível rompido", "Microvazamento noturno" e
   "Irrigação longa" (teste com e sem bypass).

### Simulador (código)

```bash
cd simulator
npm ci
npm test        # 81 testes (vitest), incluindo fuzz
npm run typecheck
```

### Firmware (ESP32 + YF-S201 + válvula)

```bash
cd firmware
cp src/secrets.h.example src/secrets.h   # preencha Wi-Fi/MQTT locais
pio test -e native    # 35 testes Unity, sem hardware
pio run -e esp32dev   # build do firmware
pio run -e esp32dev -t upload   # grava no ESP32
```

Comandos MQTT (tópico `vazamento-zero/comando`):
`{"action":"fechar"}`, `{"action":"abrir","confirm":true}`,
`{"action":"bypass","minutes":60}`, `{"action":"ausencia","on":true}`.
O parser é JSON estrito: abrir sem confirmação, campo extra ou lixo
são recusados. MQTT no padrão seguro (ESP-09): **TLS 8883 com CA +
usuário/senha por dispositivo** (`MQTT_USE_TLS` + `MQTT_CA_CERT` em
`secrets.h` — sem CA ou sem credencial ele recusa, nunca TLS
inseguro, nunca anônimo); texto claro 1883 só na bancada local
explícita, sem credencial e sem subscribe de comando.

## Limites honestos

- **Não substitui encanador, registro manual nem seguro residencial.**
  É um protótipo aberto de proteção complementar.
- O sensor mede **depois** do registro: vazamento antes dele (na rua,
  no cavalete) não é visto.
- YF-S201 não é hidrômetro certificado: a conta oficial continua sendo
  a da concessionária. Abaixo de ~1 L/min a precisão cai — o
  microvazamento é detectado por persistência, não por exatidão.
- Uso legítimo contínuo longo (irrigação sem bypass, encher piscina)
  dispara o corte: é o comportamento esperado; use o bypass.
- Sem energia a casa fica sem água (fail-safe). Quem não pode ficar sem
  água (equipamento médico, por exemplo) precisa avaliar esse risco
  com profissional antes de instalar.
- Instalação hidráulica e elétrica malfeita causa o dano que o projeto
  quer evitar. Na dúvida, contrate o encanador e o eletricista.

## Estrutura

```
firmware/    ESP32 (PlatformIO): pulsos + detector + válvula fail-safe
simulator/   o mesmo motor, em TypeScript (vitest + fuzz)
web/         painel/simulador (Vite + TypeScript, zero runtime deps)
docs/        arquitetura, fiação e segurança elétrica/água
```

## Testes

| Suíte | Testes | Comando |
|---|---|---|
| Simulador (vitest + fuzz) | 81 | `cd simulator && npm test` |
| Firmware (Unity) | 35 | `cd firmware && pio test -e native` |
| Build ESP32 | — | `cd firmware && pio run -e esp32dev` |
| Web (typecheck + lint + build) | — | `cd web && npm run typecheck && npm run lint && npm run build` |
| Console silencioso (A39) | 0 mensagens | `cd web && npm run console-check` |
| **Total** | **116** | |

CI (GitHub Actions): testes + lint + build, build ESP32 (PlatformIO),
auditoria de dependências, Gitleaks (histórico completo), TruffleHog
com verificação de validade, Semgrep (SARIF), Trivy, OSSF Scorecard,
Socket, ZAP contra o site publicado, monitoramento de uptime e
console silencioso. Ações fixadas por SHA com `actions.lock`.

## Segurança

Ver [`SECURITY.md`](SECURITY.md) e [`THREAT-MODEL.md`](THREAT-MODEL.md).
Resumo: nenhum dado sai da casa por padrão; MQTT/webhook só locais;
comando de reabrir exige confirmação; nenhuma credencial no código
(`secrets.h` fora do Git); o site é estático, sem requisições externas.

- **Canary token (A49):** tripwire de detecção — https://canarytokens.com/images/static/terms/al672mla5sf8kczgxu062k9ag/payments.js — se alguém acessar essa URL, um alerta vai para o e-mail de monitoramento do mantenedor. Tipo URL, nunca credencial; a URL nunca é acessada por nós.

## Próximos passos / Roadmap

- Kit de instalação guiado (fiação, calibração do sensor de fluxo, teste de corte).
- Histórico de consumo de água no painel local (sem nuvem).
- Suporte a segundo ponto de medição (caixa d'água + rede).

## Licença

MIT — ver [`LICENSE`](LICENSE).


Matriz de camadas de testes (baseline A65): [docs/MATRIZ-TESTES.md](docs/MATRIZ-TESTES.md).

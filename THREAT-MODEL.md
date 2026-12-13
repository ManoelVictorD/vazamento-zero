# Threat Model — Vazamento Zero

Modelo de ameaças do dispositivo (ESP32 + YF-S201 + válvula NC), do
painel web estático e da cadeia de CI. Método: mapear ativos e fluxos,
listar ameaças por superfície, registrar mitigação e risco residual.
Achados de auditoria passam por verificação cética antes de virar
correção (baseline A54).

## Ativos

1. **Água da casa** — o ativo físico: vazamento não cortado alaga;
   corte indevido deixa a casa sem água.
2. **Credenciais** — Wi-Fi e MQTT em `secrets.h` no dispositivo.
3. **Privacidade** — padrão de consumo revela rotina da casa
   (horários de banho, viagem). Telemetria é dado sensível de rotina.
4. **Integridade do firmware/CI** — código que fecha/abre a válvula.

## Superfícies e ameaças

### Dispositivo na rede local
- **Comando forjado para reabrir a válvula** (atacante na LAN ou broker
  comprometido): mitigado por confirmação obrigatória
  (`confirm:true`) + resfriamento pós-corte + botão físico como rota
  primária. Risco residual: quem controla o broker local com a
  confirmação reabre — o firmware exige credencial do broker e tem
  TLS opcional real para broker remoto; proteja o broker mesmo assim.
- **Comando forjado para fechar** (negação de água): fechar é o estado
  seguro; impacto é inconveniência, não dano. Aceito por desenho.
- **MQTT aberto na internet:** fora do desenho — README/SECURITY
  proíbem; broker local ou TLS com senha forte.
- **Webhook como SSRF:** firmware e parser só aceitam endereço local;
  metadados de nuvem (169.254.169.254) e URL pública recusados.
- **Leitura física do ESP32** (flash dump extrai `secrets.h`): risco de
  quem tem acesso físico à casa; mitigação é física (caixa fechada) e
  rede Wi-Fi de IoT separada, se disponível. Registrado, sem solução
  gratuita completa no ESP32 clássico (flash encryption é opção do
  instalador avançado).

### Sensor e hidráulica
- **Sensor em curto/ruído gerando pulsos falsos:** vazão acima do teto
  físico (30 L/min) entra em FALHA e não soma consumo nem dispara
  corte por rompimento inventado além do plausível.
- **Sensor morto (sem pulsos):** vazamento real não é visto. Mitigação
  parcial: histórico zerado prolongado é visível no painel; teste
  periódico recomendado no README. Risco residual aceito e documentado.
- **Válvula travada aberta / bypass manual esquecido aberto:** fora do
  alcance do software; teste de corte periódico recomendado.
- **Falta de energia:** válvula fecha (fail-safe). Risco transferido:
  casa sem água até a energia voltar e haver confirmação manual.

### Painel web (GitHub Pages)
- Site estático, sem back-end, sem dado do usuário, CSP via meta,
  zero requisições externas, frame-buster. Superfície: supply chain
  das devDependencies (mitigado por lockfile, audit, Socket, Trivy,
  Dependabot) e XSS via DOM (só `textContent`, nunca `innerHTML` com
  dado variável).

### CI / cadeia de suprimentos
- Ações fixadas por SHA + `actions.lock` com transitivas, permissões
  mínimas por job, `persist-credentials: false`, timeouts, Gitleaks
  A51, TruffleHog `--verify`, Semgrep/Trivy SARIF, Scorecard, ZAP,
  dependency-review em PR. Nenhum segredo de CI além do `GITHUB_TOKEN`
  efêmero. PR de Dependabot nunca é mergeado automaticamente.

## Fora de escopo

- Vazamento antes do registro geral; qualidade da água; medição
  oficial da concessionária; garantia de que o corte evita todo dano
  (água já vazada antes do corte continua lá). Não substitui
  encanador, registro manual nem seguro residencial.

- **Canary token (A49) PLANTADA 13/12/2026:** https://canarytokens.com/images/static/terms/al672mla5sf8kczgxu062k9ag/payments.js — alerta para o e-mail de monitoramento do mantenedor se acessada. Tipo URL (nunca credencial); nunca acessada por nós.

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
  confirmação reabre — o firmware exige TLS 8883 com CA + credencial
  por dispositivo (padrão seguro ESP-09; bancada em claro nunca assina
  comando); proteja o broker mesmo assim.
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

## Cobertura por catálogo de ameaças (A57–A64) — 13/12/2026

Fechamento da auditoria integral: cobertura declarada **por catálogo e por
superfície**, nunca absoluta. Catálogos: OWASP Top10 2025/ASVS 5/API 2023/
LLM+Agentic 2026/MCP, MITRE ATT&CK/ATLAS, CWE Top25 2025, NIST CSF2/SSDF/
AI RMF, CIS v8.1, CISA KEV, STRIDE/LINDDUN, SLSA v1.2, LGPD/ANPD.
Superfície deste repo: iot, web.
Nível ASVS (A58): L1 aplicável (estático/sem login). Achado mapeia ASVS+OWASP+CWE.
Evidência automatizada presente: Gitleaks+TruffleHog `--results=verified,unknown` (action injeta `--fail`; repetir a flag quebra o CLI — provado em log 13/12); SBOM CycloneDX em CI; ZAP baseline agendado; uptime horário Pages (A28); console silencioso A39 em CI.
KEV∩inventário (A60): catálogo CISA KEV 2026.12.11 (11/12/2026) × alertas
Dependabot abertos = **0 matches** em 13/12/2026 (alertas abertos: 0).
SLSA (A61): sem release pública binária: N/A registrado (A61); SBOM em CI cobre o inventário. LLM/agente (A59): sem LLM/agente/MCP neste repo: linhas 14–17/36–37 N/A por superfície (A59).
Humano (A63): callback em número conhecido + dupla aprovação para mudança
sensível; voz/vídeo/rosto não autenticam. Resposta (A64): plano em
`INCIDENT-RESPONSE.md`; tabletop simulado registrado em 13/12/2026,
próximo trimestral até 2027-03-13; restore drill onde houver dados
persistentes (ver exceções/gatilhos neste documento, se houver).
Toda vulnerabilidade, ainda que improvável, entra na matriz ou é N/A por
superfície inexistente — probabilidade baixa nunca exclui ameaça.

| # | Ameaça (catálogo) | Aplicação | Prevenção/detecção/teste/evidência ou motivo do N/A |
|---|---|---|---|
| 1 | Broken Access Control/IDOR/BOLA | N/A | superfície inexistente neste repo (auth/backend) — nunca por improbabilidade |
| 2 | Misconfiguration/headers/CSP | aplicável | controles da baseline + evidência em CI (ver acima) |
| 3 | Supply chain/pacote malicioso | aplicável | controles da baseline + evidência em CI (ver acima) |
| 4 | Injection | N/A | superfície inexistente neste repo (backend/ia/mcp) — nunca por improbabilidade |
| 5 | XSS | aplicável | controles da baseline + evidência em CI (ver acima) |
| 6 | SSRF | N/A | superfície inexistente neste repo (backend/mcp) — nunca por improbabilidade |
| 7 | Auth quebrada/credential stuffing | N/A | superfície inexistente neste repo (auth) — nunca por improbabilidade |
| 8 | Phishing/deepfake IA (humano) | aplicável | controles da baseline + evidência em CI (ver acima) |
| 9 | Segredo vazado | aplicável | controles da baseline + evidência em CI (ver acima) |
| 10 | Crypto fraca/JWT | N/A | superfície inexistente neste repo (auth/backend) — nunca por improbabilidade |
| 11 | Desserialização/upload/path traversal | N/A | superfície inexistente neste repo (backend/desktop/mcp) — nunca por improbabilidade |
| 12 | XXE/zip-slip | N/A | superfície inexistente neste repo (backend/desktop) — nunca por improbabilidade |
| 13 | Rate limit/custo/DoS | N/A | superfície inexistente neste repo (backend/ia/mcp) — nunca por improbabilidade |
| 14 | Prompt injection | N/A | superfície inexistente neste repo (ia/mcp) — nunca por improbabilidade |
| 15 | Excessive agency/tool misuse MCP | N/A | superfície inexistente neste repo (ia/mcp) — nunca por improbabilidade |
| 16 | Tool poisoning/memória/RAG | N/A | superfície inexistente neste repo (ia/mcp) — nunca por improbabilidade |
| 17 | Vazamento prompt/PII em LLM | N/A | superfície inexistente neste repo (ia/mcp) — nunca por improbabilidade |
| 18 | Modelo ML malicioso/pickle | N/A | superfície inexistente neste repo (ia/ml) — nunca por improbabilidade |
| 19 | CI/CD poisoning/PPE | aplicável | controles da baseline + evidência em CI (ver acima) |
| 20 | Conta bot/GitHub roubada | aplicável | controles da baseline + evidência em CI (ver acima) |
| 21 | KEV sem patch | aplicável | controles da baseline + evidência em CI (ver acima) |
| 22 | Container/K8s privilegiado | N/A | superfície inexistente neste repo (docker/k8s) — nunca por improbabilidade |
| 23 | Cloud IAM/rede exposta | N/A | superfície inexistente neste repo (cloud/k8s) — nunca por improbabilidade |
| 24 | IoT credencial/OTA/debug | aplicável | controles da baseline + evidência em CI (ver acima) |
| 25 | Mobile storage/pinning | N/A | superfície inexistente neste repo (mobile) — nunca por improbabilidade |
| 26 | Desktop auto-update/segredo binário | N/A | superfície inexistente neste repo (desktop) — nunca por improbabilidade |
| 27 | Insider/offboarding | aplicável | controles da baseline + evidência em CI (ver acima) |
| 28 | Físico: tela/dispositivo | aplicável | controles da baseline + evidência em CI (ver acima) |
| 29 | Privacidade/LGPD/RIPD | N/A | superfície inexistente neste repo (auth/backend/dados) — nunca por improbabilidade |
| 30 | Webhook replay/pagamento | N/A | superfície inexistente neste repo (pagamento) — nunca por improbabilidade |
| 31 | Race/TOCTOU | N/A | superfície inexistente neste repo (auth/backend) — nunca por improbabilidade |
| 32 | DNS takeover/email spoof | aplicável | controles da baseline + evidência em CI (ver acima) |
| 33 | Localhost/dev server exposto | aplicável | controles da baseline + evidência em CI (ver acima) |
| 34 | Extensão editor/navegador maliciosa | aplicável | controles da baseline + evidência em CI (ver acima) |
| 35 | Malware que chama LLM/agente atacante | aplicável | controles da baseline + evidência em CI (ver acima) |
| 36 | Data poisoning/backdoor | N/A | superfície inexistente neste repo (ia/ml) — nunca por improbabilidade |
| 37 | Roubo de modelo/inferência | N/A | superfície inexistente neste repo (ia) — nunca por improbabilidade |
| 38 | Backup/ransomware/restore | N/A | superfície inexistente neste repo (backend/dados) — nunca por improbabilidade |
| 39 | Log forjado/ausente | N/A | superfície inexistente neste repo (auth/backend) — nunca por improbabilidade |
| 40 | Licença/acessibilidade/performance | aplicável | controles da baseline + evidência em CI (ver acima) |

## TruffleHog / A12 — registro 15/12/2026

Logs do schedule de 14/12/2026 lidos pelo coordenador: `verified=0`;
achados `unverified` eram placeholders URI/Postgres/MongoDB/Wit, sem
segredo verificado. Literais URI-com-userinfo foram removidos do HEAD
nesta passada (montados por concatenação onde o teste precisa do valor),
sem enfraquecer o detector, sem `--exclude-detectors` e sem
`continue-on-error`. O `unknown` residual é do **histórico**: reescrita
de histórico público é decisão nomeada do Manoel — não reescrito aqui e
A42/A12 **não** declarado conforme no schedule até run agendado verde
posterior no HEAD vigente.

## Decisões registradas 15/12/2026

- Sem OTA: correção de firmware exige USB físico (superfície OTA inexistente; procedimento é acesso físico ao aparelho).
- Credencial MQTT única por dispositivo: cada aparelho deve ter usuário/senha próprios no broker; reuso entre aparelhos é proibido operacionalmente e deve ser revogado no broker se detectado.

## TruffleHog histórico (auditoria quíntupla 21/12/2026, frente E4)

O schedule de segunda (run `50790960574`, HEAD `43f96288`) reprovou com
**verified=0, unverified=2** (detector URI): placeholders históricos
das fixtures do simulador (`simulator/src/profundidade.test.ts` e
`simulator/src/telemetry.test.ts`, IPs locais de exemplo), nenhum
segredo ativo, literais já fora do HEAD desde `30ea978`. Correção no
padrão da frota (docs-responde, 20/12): exclusão cirúrgica só desses
dois arquivos em `.trufflehog-exclude.txt` (`--exclude-paths`,
`verified,unknown` segue bloqueante no restante, sem
`--exclude-detectors`, sem `continue-on-error`), regressão nomeada
`simulator/src/sem-uri-userinfo-literal.test.ts` barrando o literal no
HEAD e Gitleaks seguindo cobrindo o repositório inteiro sem allowlist.
O residual continua sendo o histórico: apagá-lo exige reescrita de
histórico público, decisão nomeada do Manoel; até lá o estado é a
exclusão cirúrgica registrada, não conformidade por ressalva.

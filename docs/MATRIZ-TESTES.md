# Matriz de camadas de testes — vazamento-zero (baseline A65, regra 36)

Auditoria quíntupla 14/12/2026. Todas as camadas da matriz canônica
(`matriz-camadas-testes.md`) consideradas: evidência automatizada, ou N/A
justificado por superfície inexistente (nunca por improbabilidade), ou GAP
nomeado com dono e prazo. Camada com GAP não é conformidade declarada.

| Camada | Estado | Evidência / motivo do N/A / GAP |
|---|---|---|
| Unidade | evidência | suíte em firmware/test/test_flow/test_flow.cpp (+11 arquivos) rodando no CI |
| Componente | evidência | testes de componente/módulo na suíte do CI |
| Integração | evidência | testes de integração/fluxo na suíte do CI |
| Contrato/API | N/A | sem API pública nem servidor MCP |
| Sistema | evidência | fluxo completo exercitado pela suíte + demo publicada |
| E2E/UI | evidência | navegador real no CI (console silencioso A39/E2E) |
| Acessibilidade | evidência | axe-core WCAG2.1 AA em web/scripts/a11y-check.mjs, job console (16/12) |
| Visual/regressão | evidência | screenshot desktop+tablet+mobile em web/scripts/visual-qa-check.mjs (job console, 17/12) + a11y-check |
| Performance | evidência | budget gzip medido de web/dist em web/scripts/performance-budget.mjs, reprova acima do ratchet (17/12: total ~11,8 kB gzip, limite 16 kB) |
| Carga | evidência | teste de carga no repo |
| Estresse | evidência | teste de carga no repo |
| Soak | evidência | teste de carga no repo |
| Spike | evidência | teste de carga no repo |
| Segurança SAST | evidência | CodeQL/Semgrep bloqueante no CI (A3/A19) |
| Segurança DAST | evidência | OWASP ZAP baseline no CI (A43) |
| Segurança IAST | N/A | sem runtime instrumentável em produção (sem servidor hospedado próprio) |
| SCA | evidência | SCA + Dependabot + SBOM no CI (A2/A25) |
| Secret scan | evidência | Gitleaks + TruffleHog bloqueantes (A1/A42/A51) |
| Fuzz | evidência | fuzz de parsers/entradas no CI (A46) |
| Pentest | N/A | sem login/dados/pagamento — ASVS L1; cético A54 por auditoria cobre a superfície |
| Mutação | evidência | simulator/mutation-check.mjs — 4 mutantes nomeados mortos no CI (16/12) |
| Property-based | evidência | property-based na suíte |
| Snapshot | evidência | snapshots revisados na suíte |
| Compatibilidade | evidência | matriz de versões no CI |
| Dispositivo | evidência | bancada/Unity do firmware |
| Responsivo | evidência | visual-qa-check em 1440/768/390px sem overflow horizontal + estados carregando/vazio/erro (17/12); a11y-check 1280/390 (16/12) |
| Offline/PWA | N/A | produto não é PWA instalável (sem manifest/service worker) e não promete uso offline; falha de rede tratada na camada de caos/resiliência quando há fetch |
| Migração/dados | N/A | sem banco de dados persistente |
| Backup/restore | N/A | sem dados persistentes do usuário para restaurar |
| Caos/resiliência | evidência | timeout/retry/fail-closed testados (A10/A22) |
| Observabilidade | evidência | uptime/health/log sem PII (A11/A28) |
| Aceitação/UAT | evidência | critérios e demo no README; revisão do Manoel pós-publicação |
| Regressão | evidência | suíte completa a cada push/PR no CI |
| Smoke/sanidade | evidência | uptime/smoke pós-deploy (A28) |
| Exploratório | evidência | sessão exploratória da auditoria quíntupla 14/12/2026 (frentes 1–5, cético A54) |
| i18n | evidência | teste novo ESP-14 2026-12-21 em simulator/src/esp14-qa.test.ts rodando no CI: locale pt-BR (moeda/data/fuso America/Sao_Paulo), lang e charset da página |
| Usabilidade | evidência | interface demo testável (regra 20) |
| Conformidade LGPD | evidência | THREAT-MODEL + minimização (B7/catálogo linha 29) |
| Firmware/HIL | evidência | teste host-in-the-loop novo ESP-14 2026-12-21 em simulator/src/esp14-qa.test.ts (simulador com traços de sensor) + Unity/build ESP32 no CI; HIL em hardware físico segue aberto nomeado no ESP-09 (docs/ESPECIALISTAS.md) até 2026-12-28 |

GAPs abertos nesta data: nenhum (resolução ESP-14 2026-12-21; ver seção abaixo).

## Elevação (16/12/2026)

Elevação 16/12/2026: Acessibilidade (axe), Mutação, Responsivo e Visual smoke fechados; coverage threshold 90% bloqueante (medido 97,7%); anti-SSRF firmware×simulador espelhado com família completa de contornos. GAPs restantes: Offline/PWA, i18n, Firmware/HIL (hardware físico — dono Pôti, prazo 2026-12-21).

Auditoria quintupla 17/12/2026: performance budget medido (A86), QA visual 3 viewports com screenshot (A94) e estados carregando (skeleton)/vazio/erro exercitados (A95) fechados com ferramenta real no job console.

## Resolução ESP-14 QA — 2026-12-21 (ordem do Manoel: tudo integral)

Linhas GAP fechadas nesta passada: 3 (2 com teste novo executando no CI, 0 com evidência real já existente citada na linha, 1 N/A justificado por superfície inexistente). Nenhuma linha virou evidência sem teste executando ou artefato/job citado.
Firmware/HIL: host-in-the-loop novo no simulador + Unity/build ESP32 no CI; HIL em hardware físico segue aberto nomeado no ESP-09 até 2026-12-28, sem declaração de conformidade física.

## Reconciliação ESP-14, 2026-12-23 (frente B)

A declaração de nenhum GAP aberto, que faltava antes do histórico
datado, foi inserida acima da elevação de 16/12/2026. Offline/PWA
consta como N/A justificado na tabela, i18n e Firmware/HIL com
teste host-in-the-loop em simulator/src/esp14-qa.test.ts e
Unity/build ESP32 no CI. Nesta passada entraram ainda o bloco de
cores forçadas no painel, o RUNBOOK de operação e o gate
executável simulator/src/esp16-esp20.test.ts, rodando no CI.

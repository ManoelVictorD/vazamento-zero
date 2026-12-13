# Plano de resposta a incidente — vazamento-zero

> Documento curto (baseline A26/A64): quem age, como conter, prazo, como
> comunicar e como registrar. Vale para vulnerabilidade no código, segredo
> vazado, dependência comprometida ou site fora do ar. Exercício tabletop
> simulado registrado em 13/12/2026 (fechamento da auditoria integral);
> próximo exercício trimestral até 2027-03-13.

## 1. Quem age

- **Responsável:** Manoel Victor Duarte (mantenedor do repositório).
- **Canal de reporte:** ver `SECURITY.md` (reporte privado; nunca issue
  pública para vulnerabilidade). Voz/vídeo/rosto não autenticam pedido
  sensível (deepfake — baseline A63): confirmar por canal conhecido.

## 2. Como conter (por tipo)

| Cenário | Contenção imediata |
|---|---|
| Segredo commitado | Revogar/rotacionar **antes** de apagar do histórico; verificar secret scanning + Gitleaks + TruffleHog |
| Dependência vulnerável/maliciosa | Fixar versão corrigida ou remover; match no CISA KEV = correção imediata (A60) |
| Action de CI comprometida | Voltar ao SHA anterior no `actions.lock`; revisar runs afetados; rotacionar segredos se houve exfiltração |
| Site/Pages comprometido ou fora do ar | Reverter o deploy (commit anterior), conferir CSP/security.txt e o console silencioso (A39) |
| Conta GitHub suspeita | Revogar tokens/sessões, revisar acessos e commits recentes, ativar passkey |

## 3. Prazos

- **Crítico (exploração ativa ou segredo vazado):** contenção em até 24 h.
- **Alto:** correção em até 7 dias. **Médio/baixo:** próximo ciclo, com
  registro no THREAT-MODEL.

## 4. Como comunicar

- Usuários: issue/Release notes no GitHub com o que houve, o que foi feito
  e o que cada um deve fazer. Se houver dado pessoal envolvido, avaliar
  comunicação à ANPD e aos titulares conforme a LGPD (ver THREAT-MODEL).

## 5. Como registrar

- Post-mortem curto (o que houve, causa raiz, correção, teste de regressão
  que impede a volta — A69, lição para a baseline) e THREAT-MODEL atualizado
  na mesma passada (baseline viva). MTTD/MTTR registrados quando houver
  incidente real ou simulado (A64).

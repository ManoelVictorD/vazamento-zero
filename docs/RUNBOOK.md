# Runbook de operação: Vazamento Zero

Superfície: painel web estático em web/ publicado no GitHub Pages, simulador em simulator/ e firmware ESP32 com sensor de vazão e válvula em firmware/.

Este runbook é o procedimento de incidente deste projeto (ESP-20,
observabilidade e incidente), derivado do README, dos workflows, de
`docs/SLO.md`, de `docs/ROLLBACK.md` e da resposta a incidente do
próprio repo. Nada aqui promete o que a ferramenta não entrega.

## Subida e saúde

Comandos reais do repo, na ordem:

- `cd simulator && npm ci && npm test`
- `cd web && npm ci && npm run build`

Saúde confirmada quando: a suíte passa, o build termina sem erro e a
superfície abre como o usuário vê, com console limpo. Publicação, quando
ha, sai pelo workflow de Pages do repo; serviço local sobe pelo comando
de início acima e responde no painel.

## Sintomas e primeiros sinais

- Painel publicado fora do ar ou simulador que não detecta o vazamento do cenário.
- Válvula que não fecha no cenário de vazamento, ou fecha sem vazamento: sintoma mais grave, porque o corte é a proteção.
- Firmware que não compila ou telemetria fora do formato validado.
- Workflow vermelho no HEAD publicado ou alerta de uptime aberto.

## Onde olhar: logs, métricas e health

- Actions do repo: `canary-trava.yml`, `ci.yml`, `elevacao-esp.yml`, `pages.yml`, `pre-commit.yml`, `release.yml`, `scorecard.yml`, `secret-scan.yml`, `socket.yml`, `uptime.yml`, `zap.yml`.
- Console e aba de rede do navegador na superfície publicada ou local,
  em janela anônima para não mascarar cache.
- Suite e build locais pelos comandos acima, antes de qualquer correção.
- Alerta nunca fecha por silêncio: so fecha com a recuperação
  verificada ao vivo, do mêsmo jeito que um usuário vêria.

## Diagnóstico passo a passo

1. Reproduza no simulador com o cenário relatado e confira detecção, corte da válvula e histórico de consumo contra os testes do simulator/.
2. Confira se o defeito está na regra, no dado versionado ou na
   publicação, comparando o HEAD publicado com o último HEAD verde.
3. Dado velho com superfície no ar e falha silênciosa: confira o
   frescor e a última publicação antes de mexer na regra.
4. Registre HEAD publicado, horário, sintoma reproduzido e o que ja
   foi tentado, sem expor dado pessoal de quem relatou.

## Mitigação

- Publicação ou serviço quebrado: rollback para a última versão boa e
  investigação com a superfície de pé.
- Resultado errado no ar: corrija e republique na mêsma passada,
  registre no CHANGELOG o período afetado e traté como incidente de
  segurança quando o erro puder induzir golpe, pagamento ou decisão
  errada.
- Contenha antes de corrigir a causa: superfície de pé com a última
  versão boa vale mais que diagnóstico rápido com tudo fora do ar.

## Rollback

O procedimento completo está em `docs/ROLLBACK.md`. Resumo de
incidente: identifique a última versão boa pelo histórico de
publicações e Releases, volte para ela sem apagar dado local do
usuário, confirme ao vivo como espectador e so então investigue a
versão quebrada fora do ar. Rollback não e correção: a causa volta
como item rastreado com teste de regressão antes de republicar.

## Alerta por taxa de queima do orçamento de erro

SLO vigente em `docs/SLO.md`: orçamento de erro mensal de 1% das
verificações, quando há uptime. A taxa de queima é a taxa de erro
observada dividida por 1%: queima de 1x consome o orçamento
exatamente no ritmo do mês; acima disso, o orçamento acaba antes do
fim da janela.

SLI medido: verificações do workflow de uptime sobre https://manoelvictord.github.io/vazamento-zero/.

| Severidade | Queima | Janela longa | Janela curta | Orcamento consumido | Ação |
|---|---|---|---|---|---|
| Página imediata | 14,4x | 1 h | 5 min | 2% em 1 h | acordar o dono e mitigar agora |
| Página | 6x | 6 h | 30 min | 5% em 6 h | mitigar no mêsmo turno |
| Ticket | 3x | 24 h | 2 h | 10% em 24 h | corrigir com prazo no dia seguinte |
| Ticket | 1x | 3 dias | 6 h | 10% em 3 dias | planejar a correção na semana |

A janela curta confirma que a queima continua agora e evita alerta
por um pico já resolvido: as duas janelas precisam estár acima do
limiar ao mêsmo tempo. Resultado errado exibido ao usuário não espera
taxa de queima: é incidente imediato.

Orçamento estourado no mês congela funcionalidade nova até a
confiabilidade voltar: só entra correção de incidente, segurança e
dado errado, registrada no CHANGELOG.

## Escalação e contatos

- Dono do projeto: Manoel Victor Duarte. Incidente de página
  imediata, resultado ou dado errado no ar e suspeita de segurança
  sobem para ele na hora, com sintoma, horário da primeira falha,
  HEAD publicado e o que já foi tentado.
- Quem detectar abre issue no repositório com esses quatro dados e
  mantém a issue como registro único do incidente até o fechamento.
- Suspeita de segurança segue também `SECURITY.md` e a resposta a
  incidente do repo, sem esperar o fim do diagnóstico.

## Pós-incidente

Sem culpa e na mêsma passada do fechamento: causa, impacto com
horário de início e fim, orçamento de erro consumido, correção
aplicada, teste de regressão que reprova o defeito antigo e trava
nova no checklist ou no CI quando o defeito puder voltar. O resumo
vai para a issue do incidente e para o CHANGELOG quando o usuário
foi afetado. Se o runbook não cobriu o caso, ele e atualizado no
mêsmo commit da correção.

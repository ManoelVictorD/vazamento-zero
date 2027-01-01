# SLO e recuperação — Vazamento Zero

- **Objetivo:** demonstração/serviço disponível e íntegro; orçamento
  de erro mensal de 1% das verificações de uptime (quando há uptime).
- **Detecção:** workflow de uptime/console do CI; falha abre alerta e
  só fecha com recuperação verificada, nunca por silêncio.
- **Recuperação:** rollback pela release anterior (docs/ROLLBACK.md);
  dado local do usuário não é tocado pela recuperação.
- **Revisão:** SLO e orçamento revistos a cada rotação de especialistas.

## Ensaio de recuperação de desastre (DiRT), 2027-01-01

ESP-10 da A204, aplicada porque o aparelho em produção guarda a casa:
interrupção errada alaga ou deixa sem água. Ensaio periódico
planejado, trimestral na bancada e semestral na casa instalada, com
interrupção real controlada: cortar Wi-Fi e broker e provar que
detecção e corte seguem locais; derrubar a energia no meio de um
corte e provar que a válvula nasce fechada na volta, sem reabrir
sozinha; simular sensor em curto e conferir fechamento por falha
persistente; expirar bypass com vazamento em curso e ver o corte na
expiração.

Regras de engajamento escritas antes: vazamento real durante o ensaio
encerra o ensaio e manda no procedimento, emergência prevalece;
parada imediata se a válvula abrir sem confirmação ou se o corte
depender de rede. Janela de menor demanda combinada com o morador,
balde e registro manual acessíveis, papéis nomeados: quem comanda o
ensaio, quem observa o hidrômetro, quem comunica e registra.
Comportamento observado comparado ao esperado para achar ponto único
de falha; cada achado vira correção com dono e prazo e novo ensaio
prova a correção, com registro datado neste arquivo.

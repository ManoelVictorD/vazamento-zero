# Mapa de responsabilidade por dano, LGPD art. 42, Vazamento Zero

Registrado em 2027-01-01 (A204, ESP-13). A telemetria de vazão e os
alertas da casa podem revelar rotina de quem mora, então são dado
pessoal quando ligados a uma casa identificável. Este mapa declara
quem responde por dano patrimonial, moral, individual ou coletivo
causado em violação à legislação de proteção de dados, por operação.

| Operação | Controlador | Operador | Responsabilidade |
| --- | --- | --- | --- |
| Medição e decisão local no aparelho | morador da casa | nenhum, dado não sai do aparelho nesta etapa | morador responde pelo uso que faz do próprio dado |
| Publicação de telemetria e alerta no broker MQTT | morador, que escolhe broker e tópicos | quem opera o broker, só sob instrução do morador | operador responde solidariamente se descumprir a legislação ou ignorar instrução lícita, equiparando-se a controlador nessa hipótese |
| Webhook local de alerta | morador | quem opera o destino local escolhido | mesma regra: fora da instrução, responde como controlador |
| Instalação e provisionamento | morador | instalador, ao configurar credencial e tópicos | instalador responde pelo que fizer fora da instrução registrada |
| Atualização OTA | morador, que aceita a atualização | quem assina e publica a imagem | quem publicar imagem que trate dado fora do declarado responde solidariamente |

Controladores diretamente envolvidos respondem solidariamente entre
si. Quem reparar o dano tem direito de regresso contra os demais na
medida da participação de cada um. Prova do tratamento preservada:
registro de alertas e de comandos com data e hora no aparelho e no
broker escolhido, sabendo que o ônus da prova pode ser invertido a
favor do titular. Canal de atendimento a dano: o mesmo canal de
suporte do SUPPORT.md, com resposta registrada e prazo de 15 dias para
primeira manifestação fundamentada; reparação feita fica registrada
com data, valor ou medida e quem pagou. Ação coletiva considerada no
dimensionamento: vazamento de telemetria de muitas casas pelo mesmo
broker é o cenário que justifica credencial por dispositivo e tópico
por aparelho, nunca credencial compartilhada.

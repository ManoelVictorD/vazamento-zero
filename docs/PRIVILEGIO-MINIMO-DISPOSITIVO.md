# Privilégio mínimo do software do dispositivo, Vazamento Zero

Prática ETSI EN 303 645, cláusula 5.6, provisão 5.6-7 (A204, ESP-09),
registrada em 2027-01-01. O ESP32 roda um único firmware sem sistema
multiusuário, então privilégio mínimo aqui é separação por componente
e por credencial, não usuário de sistema operacional. Cada componente
só alcança o que a função exige, e comprometer um não entrega os
demais nem o material criptográfico deles.

| Componente | Privilégio concedido | O que nunca alcança |
| --- | --- | --- |
| Leitura do sensor YF-S201 (GPIO 34, interrupção) | contar pulso e publicar vazão calculada | válvula, credencial MQTT, NVS de provisionamento |
| Detector de vazamento | decidir estado e pedir corte ao controlador da válvula | rede, OTA, escrita em flash |
| Controlador da válvula (GPIO 26) | energizar o MOSFET só no estado aberta confirmado | credencial, tópico de comando, atualização |
| Cliente MQTT com TLS 8883 | publicar telemetria, alerta e status nos tópicos próprios e assinar só o tópico de comando do próprio aparelho | tópico de outro aparelho, comando sem confirm, broker em texto claro com credencial |
| Webhook local | POST para endereço local validado, sem seguir redirect | endereço público, leitura de resposta como comando |
| OTA assinado A/B | gravar a partição inativa após conferir assinatura, com rollback | chave privada de assinatura, que vive só em secret fora do aparelho |
| Botão físico (GPIO 0) | confirmar reabertura com pressão de 3 segundos | provisionar credencial ou trocar broker |

Credencial MQTT é por dispositivo, nunca compartilhada entre casas;
quem vaza a de um aparelho não publica comando em outro. Segredo fica
em secrets.h fora do repositório e, no aparelho, fora de qualquer
tópico de telemetria. Processo privilegiado nomeado: só o OTA escreve
flash, e só depois da assinatura conferida, caindo de volta ao
funcionamento comum ao reiniciar na partição nova. Bancada em texto
claro 1883 é modo explícito local, sem credencial e sem subscribe de
comando: a válvula nunca abre por bancada. Verificação: teste de
ramificações da válvula no simulador, guard de comando MQTT e CI de
firmware; bancada HIL física segue nomeada em docs/FIRMWARE.md, sem
aparelho nesta máquina.

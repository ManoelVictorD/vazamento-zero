# Revisão de desenho contra requisitos de segurança, Vazamento Zero

PW.2 do SSDF 1.1 (A204, ESP-12), 2027-01-01, HEAD base conferido por
revisor fora do desenho do firmware, com a cadeia automatizada do CI
ao lado (testes do simulador, PlatformIO, CodeQL e secret-scan).

Desenho conferido: decisão de corte é local e não depende de Wi-Fi
nem de broker; válvula normalmente fechada nasce fechada a cada boot
e só reabre com botão físico de 3 segundos ou comando MQTT com
confirm, depois do resfriamento. MQTT exige TLS 8883 com CA e
credencial por dispositivo, fail-closed sem CA; texto claro só em
bancada local explícita, sem credencial e sem subscribe de comando.
Webhook só para endereço local validado, sem seguir redirect. OTA
assinado com rollback A/B e chaves privadas fora do repositório.

Risco do modelo: comando forjado reabrindo a água sobre vazamento, ou
sensor em curto lido como fluxo zero. Respostas: confirmação
obrigatória, credencial por aparelho e falha persistente do sensor
fechando a válvula. Achado: nenhum requisito descumprido; máquina de
estados da válvula provada por ramificação nesta passada.

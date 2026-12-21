# Provisionamento ESP-09 — vazamento-zero

Resolução integral de 2026-12-21. Tudo que depende só de software está
implementado, testado em host e provado no CI. O que exige o aparelho
físico (gravar eFuse, elemento seguro, bancada HIL) está nomeado aqui
com o limite provado e o procedimento pronto para um comando quando
houver hardware: nenhum eFuse pode ser gravado sem o chip conectado,
eFuse é irreversível e esta máquina não tem nenhum ESP32 ligado (sem
`/dev/ttyUSB*`/`/dev/ttyACM*`). Nada aqui promete bancada inexistente.

## 1. OTA assinado A/B (implementado)

- Tabela `firmware/partitions_ota_ab.csv`: `otadata` + `ota_0`/`ota_1`
  de 0x1D0000 cada em flash de 4 MB, ligada no `platformio.ini`
  (`board_build.partitions`).
- Pacote: cabeçalho de 112 bytes (magic, sequência monotônica,
  tamanho, SHA-256 da imagem, assinatura ECDSA P-256 r||s sobre os 48
  primeiros bytes) + imagem. Formato e decisão em
  `firmware/src/esp09_ota_logic.h`; fiação no aparelho em
  `firmware/src/esp09_ota.h` (`InstaladorOtaAssinado`).
- O aparelho verifica assinatura e sequência **antes de escrever**
  qualquer byte na partição inativa: downgrade (sequência menor que a
  persistida em NVS) é recusado na instalação, não só detectado na
  partida. A partição nova só vira partida se o SHA-256 do fluxo
  recebido conferir com o assinado.
- Saúde: a imagem nova parte pendente de verificação;
  `Esp09OtaSaudeTick()` no loop confirma após 10 s de loop vivo e só
  então avança a sequência persistida. Travamento/watchdog antes da
  confirmação faz o bootloader retornar à partição anterior
  (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).
- Chave pública embutida em `firmware/src/esp09_ota_pubkey.h`. A
  privada vive só no secret `ESP09_OTA_ECDSA_KEY` do GitHub Actions,
  nunca no repositório. Assinar: `tools/assinar_ota.py assinar
  --chave <fora-do-repo.pem> --imagem firmware.bin --sequencia N
  --saida pacote.ota`. O CI assina o `firmware.bin` do build e
  verifica contra a chave embutida a cada push.
- Rotação de chave: gerar par novo fora do repo
  (`tools/assinar_ota.py gerar-chave`), atualizar o secret e a chave
  pública embutida no mesmo commit; aparelhos antigos só aceitam
  pacote da chave que eles têm embutida, então a rotação entra por
  uma versão assinada com a chave anterior contendo a nova pública.

## 2. Secure boot, flash encryption e depuração travada

- Configuração completa em `firmware/sdkconfig.secureboot.defaults`:
  Secure Boot V2 RSA-3072, rollback e anti-rollback do bootloader,
  flash encryption em modo release e console/download ROM desligados
  (ETSI EN 303 645, 5.6-4: interface de depuração não acessível).
  O env Arduino do PlatformIO usa bibliotecas pré-compiladas e não
  aceita essas opções; a configuração vale para o build ESP-IDF de
  produção e o CI prova a assinatura sobre o `firmware.bin` real.
- Prova no CI (`tools/ci_secureboot.sh`): `espsecure.py sign_data
  --version 2` assina, `verify_signature` verifica, imagem
  adulterada é recusada e o digest da chave pública é gerado. Chave
  de produção só no secret `ESP09_SECURE_BOOT_RSA_KEY`.
- Provisionamento no aparelho (um comando, irreversível, só com o
  chip na mão): `tools/provisionar_hardware.sh /dev/ttyUSB0
  --confirmo-irreversivel`. O script confere o chip, lista os eFuses
  antes, grava o digest da chave de secure boot, ativa secure boot e
  flash encryption, trava JTAG/download e lista os eFuses depois.
  Sem o aparelho conectado ele recusa e não grava nada — esse é o
  limite físico provado, não uma pendência de software.
- Depois de provisionado, conferir: imagem não assinada não parte,
  `espefuse.py summary` mostra secure boot e flash encryption ativos
  e JTAG travado, e a leitura da flash pela UART não devolve texto
  claro. Registrar a saída no relatório da bancada.

## 3. Atestação remota e raiz de confiança

- Verificador em produção: `tools/verificador_atestacao.py` só libera
  comando ou segredo após atestação válida (nonce único e crescente
  persistido e consumido mesmo na recusa, medição conforme, HMAC-
  SHA256 com a chave do aparelho), com testes em
  `tools/test_verificador_atestacao.py` rodando no CI. Sem atestação
  válida, nada é liberado e nenhum arquivo de saída é criado.
- Medição completa: repo, sequência, configuração, **partição ativa**
  (`ota_0`/`ota_1`) e **SHA-256 da imagem ativa**
  (`MedirFirmwareCompleta` no firmware, `medir_firmware` no
  verificador, mesmo formato byte a byte). Trocar de partição ou de
  imagem muda a medição e exige nova atestação.
- Chave do aparelho, provisionamento: gerar 32 bytes por aparelho na
  bancada de fábrica (ou na primeira partida, do gerador de números
  aleatórios do chip), gravar no aparelho em NVS dentro da partição
  cifrada pela flash encryption (namespace `esp09`) e registrar no
  verificador fora do repositório (`ESP09_DEVICE_KEY_HEX` ou arquivo
  `--chave-arquivo` com permissão 0600), em cerimônia local por cabo,
  nunca pela rede e nunca commitada. Rotação: nova chave, novo
  registro, nonce recomeça acima do último usado.
- Limite físico provado: elemento seguro ou eFuse com chave não
  extraível exige o aparelho (e, no caso do elemento, a peça). Sem
  hardware nesta máquina, a chave fica em NVS cifrada pela flash
  encryption do provisionamento da seção 2; com o aparelho, o passo
  seguinte é gravar a chave em bloco eFuse HMAC e trocar o HMAC de
  software pela periferia HMAC do chip, sem mudar o protocolo.

## 4. HIL e simulação

- Simulação completa em host, executável no CI
  (`firmware/test/test_esp09_ota`): partida, watchdog expirando,
  instalação assinada válida/inválida, downgrade recusado, hash
  divergente, troca A/B, confirmação de saúde, falha de saúde com
  retorno e watchdog sem confirmação com retorno — com as mesmas
  funções de decisão que rodam no aparelho.
- QEMU da Espressif: o fork com suporte a ESP32 não está nos
  repositórios da distribuição desta máquina
  (`apt-cache policy qemu-system-xtensa` sem candidato) e baixar o
  binário solto no CI de 15 repositórios custaria mais que a
  simulação de host que já exercita a lógica de decisão inteira. A
  emulação do chip (periféricos, eFuse, bootloader) e a bancada
  física continuam exigindo o aparelho; quando houver, rodar o
  roteiro da seção 2 e os cenários do teste de host no hardware,
  registrando serial e resultado por cenário.

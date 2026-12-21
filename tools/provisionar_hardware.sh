#!/usr/bin/env bash
# ESP-09: provisionamento de hardware de vazamento-zero em um comando.
# Grava eFuses de secure boot, flash encryption e trava de JTAG/
# download. IRREVERSIVEL: so rode com o aparelho fisico na mao, a
# chave de secure boot fora do repositorio e o firmware assinado.
# Sem aparelho conectado, recusa e nao grava nada.
#
# Uso: ESP09_SECURE_BOOT_KEY=/fora/do/repo/secure_boot.pem \
#        tools/provisionar_hardware.sh /dev/ttyUSB0 \
#        --confirmo-irreversivel
set -euo pipefail

PORTA="${1:-}"
CONFIRMACAO="${2:-}"
if [ -z "$PORTA" ] || [ "$CONFIRMACAO" != "--confirmo-irreversivel" ]; then
  echo "uso: $0 /dev/ttyUSB0 --confirmo-irreversivel" >&2
  echo "gravar eFuse e irreversivel; nada foi feito" >&2
  exit 2
fi
if [ ! -e "$PORTA" ]; then
  echo "aparelho nao encontrado em $PORTA: sem hardware nao ha" \
    "eFuse para gravar; nada foi feito" >&2
  exit 2
fi
: "${ESP09_SECURE_BOOT_KEY:?defina ESP09_SECURE_BOOT_KEY com o caminho da chave RSA-3072 fora do repositorio}"
command -v espefuse.py >/dev/null || {
  echo "instale esptool (pipx install esptool==4.8.1)" >&2; exit 2; }
command -v espsecure.py >/dev/null || {
  echo "instale esptool (pipx install esptool==4.8.1)" >&2; exit 2; }

echo "== chip e eFuses antes =="
espefuse.py --port "$PORTA" summary

# Confere que os campos esperados existem neste chip antes de gravar
# qualquer coisa; nome divergente aborta sem tocar no aparelho.
RESUMO="$(espefuse.py --port "$PORTA" summary)"
for campo in ABS_DONE_1 FLASH_CRYPT_CNT JTAG_DISABLE; do
  if ! printf '%s' "$RESUMO" | grep -q "$campo"; then
    echo "campo $campo nao encontrado neste chip; abortando sem" \
      "gravar nada, confira a revisao do ESP32" >&2
    exit 1
  fi
done

TRABALHO="$(mktemp -d)"
trap 'rm -rf "$TRABALHO"' EXIT
espsecure.py extract_public_key --version 2 \
  --keyfile "$ESP09_SECURE_BOOT_KEY" "$TRABALHO/publica.pem"
espsecure.py digest_sbv2_public_key --keyfile "$TRABALHO/publica.pem" \
  --output "$TRABALHO/digest.bin"

echo "== gravando digest da chave de secure boot (BLOCK_KEY0) =="
espefuse.py --port "$PORTA" burn_key BLOCK_KEY0 "$TRABALHO/digest.bin" \
  SECURE_BOOT_DIGEST0
echo "== ativando secure boot e flash encryption =="
espefuse.py --port "$PORTA" burn_efuse ABS_DONE_1 1
espefuse.py --port "$PORTA" burn_efuse FLASH_CRYPT_CNT 1
echo "== travando JTAG e download (ETSI EN 303 645, 5.6-4) =="
espefuse.py --port "$PORTA" burn_efuse JTAG_DISABLE 1
espefuse.py --port "$PORTA" burn_efuse DISABLE_DL_ENCRYPT 1
espefuse.py --port "$PORTA" burn_efuse DISABLE_DL_DECRYPT 1
espefuse.py --port "$PORTA" burn_efuse DISABLE_DL_CACHE 1

echo "== eFuses depois =="
espefuse.py --port "$PORTA" summary
echo "provisionado: grave agora o bootloader e a imagem assinados" \
  "(espsecure sign_data --version 2) e confira que imagem nao" \
  "assinada nao parte; registre a saida no relatorio da bancada"

#!/usr/bin/env bash
# ESP-09: prova de build assinado de secure boot no CI.
# Assina o firmware.bin com Secure Boot V2 (RSA-3072) via espsecure
# e verifica a assinatura. Com o secret ESP09_SECURE_BOOT_RSA_KEY, a
# chave e a de producao (nunca commitada); sem ele, gera um par
# efemero so para provar o fluxo e avisa. Gravar eFuse exige o
# aparelho fisico: docs/PROVISIONAMENTO-ESP09.md.
set -euo pipefail

IMAGEM="${1:?uso: ci_secureboot.sh firmware.bin}"
TRABALHO="$(mktemp -d)"
trap 'rm -rf "$TRABALHO"' EXIT

if [ -n "${ESP09_SECURE_BOOT_RSA_KEY:-}" ]; then
  printf '%s' "$ESP09_SECURE_BOOT_RSA_KEY" > "$TRABALHO/chave.pem"
  ORIGEM="secret ESP09_SECURE_BOOT_RSA_KEY"
else
  espsecure.py generate_signing_key --version 2 "$TRABALHO/chave.pem" >/dev/null
  ORIGEM="par efemero (secret ausente; prova de fluxo, nao producao)"
fi

espsecure.py sign_data --version 2 --keyfile "$TRABALHO/chave.pem" \
  --output "$TRABALHO/firmware-assinado.bin" "$IMAGEM" >/dev/null
espsecure.py extract_public_key --version 2 --keyfile "$TRABALHO/chave.pem" \
  "$TRABALHO/chave-publica.pem" >/dev/null
espsecure.py verify_signature --version 2 \
  --keyfile "$TRABALHO/chave-publica.pem" \
  "$TRABALHO/firmware-assinado.bin" >/dev/null
espsecure.py digest_sbv2_public_key --keyfile "$TRABALHO/chave-publica.pem" \
  --output "$TRABALHO/digest.bin" >/dev/null
# Imagem adulterada tem que ser recusada pela verificacao.
cp "$TRABALHO/firmware-assinado.bin" "$TRABALHO/adulterado.bin"
printf '\xff' | dd of="$TRABALHO/adulterado.bin" bs=1 seek=4096 \
  count=1 conv=notrunc status=none
if espsecure.py verify_signature --version 2 \
    --keyfile "$TRABALHO/chave-publica.pem" \
    "$TRABALHO/adulterado.bin" >/dev/null 2>&1; then
  echo "FALHA: imagem adulterada passou na verificacao de secure boot"
  exit 1
fi
echo "Secure Boot V2: imagem assinada e verificada com espsecure" \
  "($ORIGEM); adulterada recusada; digest da chave publica gerado"

#!/usr/bin/env python3
"""Verificador de atestacao em producao de vazamento-zero (ESP-09, RFC 9334).

So libera comando ou segredo depois de atestacao valida do aparelho:
nonce unico e crescente (consumido mesmo na recusa, estado persistido
em arquivo), medicao conforme a esperada (repo, sequencia,
configuracao, particao ativa e SHA-256 da imagem ativa) e HMAC-
SHA256 com a chave do aparelho. Qualquer divergencia: nada e
liberado, saida diferente de zero, nenhum arquivo de saida criado.

A chave do aparelho nunca vive no repositorio: vem da variavel de
ambiente ESP09_DEVICE_KEY_HEX ou de arquivo fora da arvore
(--chave-arquivo), provisionada conforme docs/PROVISIONAMENTO-ESP09.md.

Uso:
  verificador_atestacao.py --evidencia evidencia.json \
      --sequencia 2 --particao ota_0 --hash-imagem-hex <64 hex> \
      --comando-texto "abrir" --saida /run/vazamento-zero/comando
  verificador_atestacao.py --evidencia evidencia.json \
      --medicao-esperada-hex <64 hex> \
      --segredo-env ESP09_SEGREDO_LIBERADO --saida /run/segredo

evidencia.json: {"nonce": 123, "medicao_hex": "...",
                 "assinatura_hex": "..."}
"""

import argparse
import hashlib
import hmac
import json
import os
import struct
import sys

REPO = "vazamento-zero"
CONFIGURACAO = "producao"


def medir_firmware(repo, sequencia, configuracao, particao, hash_imagem):
    """Mesma medicao do aparelho (MedirFirmwareCompleta no firmware)."""
    sha = hashlib.sha256()
    sha.update(repo.encode())
    sha.update(b"|")
    sha.update(struct.pack(">I", sequencia))
    sha.update(b"|")
    sha.update(configuracao.encode())
    sha.update(b"|")
    sha.update(particao.encode())
    sha.update(b"|")
    sha.update(hash_imagem)
    return sha.digest()


def assinar_atestacao(chave, nonce, medicao):
    return hmac.new(chave, struct.pack(">Q", nonce) + medicao,
                    hashlib.sha256).digest()


class Verificador:
    """Nonce monotonico persistido; apresentacao consome o nonce."""

    def __init__(self, caminho_estado):
        self.caminho_estado = caminho_estado
        self.ultimo_nonce = 0
        if os.path.exists(caminho_estado):
            with open(caminho_estado, encoding="utf-8") as arq:
                self.ultimo_nonce = int(json.load(arq)["ultimo_nonce"])

    def _persistir(self):
        temporario = self.caminho_estado + ".tmp"
        with open(temporario, "w", encoding="utf-8") as arq:
            json.dump({"ultimo_nonce": self.ultimo_nonce}, arq)
        os.replace(temporario, self.caminho_estado)

    def verificar(self, chave, nonce, medicao_apresentada,
                  medicao_esperada, assinatura):
        if nonce == 0 or nonce <= self.ultimo_nonce:
            return False, "nonce repetido ou nao crescente (replay)"
        self.ultimo_nonce = nonce
        self._persistir()  # consumido mesmo se o resto recusar
        if not hmac.compare_digest(medicao_apresentada, medicao_esperada):
            return False, "medicao divergente da esperada"
        esperada = assinar_atestacao(chave, nonce, medicao_apresentada)
        if not hmac.compare_digest(assinatura, esperada):
            return False, "assinatura HMAC invalida"
        return True, "atestacao valida"


def _chave_do_aparelho(args):
    if args.chave_arquivo:
        texto = open(args.chave_arquivo, encoding="utf-8").read().strip()
        return bytes.fromhex(texto)
    texto = os.environ.get("ESP09_DEVICE_KEY_HEX", "").strip()
    if not texto:
        raise SystemExit("chave do aparelho ausente: defina "
                         "ESP09_DEVICE_KEY_HEX ou --chave-arquivo "
                         "(nunca no repositorio)")
    return bytes.fromhex(texto)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidencia", required=True)
    parser.add_argument("--estado",
                        default=".esp09-verificador-estado.json")
    parser.add_argument("--chave-arquivo")
    parser.add_argument("--medicao-esperada-hex")
    parser.add_argument("--sequencia", type=int)
    parser.add_argument("--particao")
    parser.add_argument("--hash-imagem-hex")
    parser.add_argument("--comando-texto")
    parser.add_argument("--segredo-env")
    parser.add_argument("--saida", required=True)
    args = parser.parse_args()

    if bool(args.comando_texto) == bool(args.segredo_env):
        parser.error("informe exatamente um de --comando-texto ou "
                     "--segredo-env")
    if args.medicao_esperada_hex:
        medicao_esperada = bytes.fromhex(args.medicao_esperada_hex)
    elif args.sequencia is not None and args.particao \
            and args.hash_imagem_hex:
        medicao_esperada = medir_firmware(
            REPO, args.sequencia, CONFIGURACAO, args.particao,
            bytes.fromhex(args.hash_imagem_hex))
    else:
        parser.error("informe --medicao-esperada-hex ou o trio "
                     "--sequencia/--particao/--hash-imagem-hex")

    with open(args.evidencia, encoding="utf-8") as arq:
        evidencia = json.load(arq)
    verificador = Verificador(args.estado)
    ok, motivo = verificador.verificar(
        _chave_do_aparelho(args), int(evidencia["nonce"]),
        bytes.fromhex(evidencia["medicao_hex"]), medicao_esperada,
        bytes.fromhex(evidencia["assinatura_hex"]))
    if not ok:
        print(f"RECUSADO, nada liberado: {motivo}", file=sys.stderr)
        return 1
    conteudo = args.comando_texto if args.comando_texto \
        else os.environ.get(args.segredo_env, "")
    if not conteudo:
        print("atestacao valida, mas segredo ausente no ambiente; "
              "nada liberado", file=sys.stderr)
        return 1
    # Arquivo de saida restrito (0600), escrito de forma atomica.
    temporario = args.saida + ".tmp"
    descritor = os.open(temporario, os.O_WRONLY | os.O_CREAT | os.O_TRUNC,
                        0o600)
    with os.fdopen(descritor, "w", encoding="utf-8") as arq:
        arq.write(conteudo)
    os.replace(temporario, args.saida)
    print(f"liberado apos {motivo}: {args.saida}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

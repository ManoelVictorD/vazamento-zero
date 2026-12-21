#!/usr/bin/env python3
"""OTA assinado ESP-09 de vazamento-zero: assina e verifica o pacote.

Pacote = cabecalho de 112 bytes + imagem. Cabecalho: magic ESP9,
versao 1, sequencia monotonica, tamanho, SHA-256 da imagem e
assinatura ECDSA P-256 (r||s) sobre os 48 primeiros bytes. O
aparelho verifica com a chave publica embutida em
firmware/src/esp09_ota_pubkey.h antes de escrever na particao
inativa (firmware/src/esp09_ota_logic.h).

A chave privada NUNCA entra no repositorio: em producao vive so no
secret ESP09_OTA_ECDSA_KEY do GitHub Actions (ou fora da arvore, na
maquina de quem assina). Sem o secret, o modo `ci` gera um par
efemero, assina e verifica como prova do fluxo, e avisa que aquele
pacote nao e instalavel no aparelho (chave diferente da embutida).

Uso:
  assinar_ota.py assinar --chave PRIV.pem --imagem firmware.bin \
      --sequencia 2 --saida pacote.ota
  assinar_ota.py verificar --pacote pacote.ota \
      [--chave-publica PUB.pem] [--sequencia-minima 1]
  assinar_ota.py gerar-chave --saida-privada /fora/do/repo/ota.pem
  assinar_ota.py ci --imagem firmware.bin --sequencia 2
"""

import argparse
import hashlib
import os
import re
import struct
import subprocess
import sys
import tempfile

# Parametros NIST P-256 (FIPS 186-4).
P = 0xFFFFFFFF00000001000000000000000000000000FFFFFFFFFFFFFFFFFFFFFFFF
A = P - 3
N = 0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551
GX = 0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296
GY = 0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5
CABECALHO = 112
ASSINADO = 48


def _somar(ponto, outro):
    if ponto is None:
        return outro
    if outro is None:
        return ponto
    x1, y1 = ponto
    x2, y2 = outro
    if x1 == x2 and (y1 + y2) % P == 0:
        return None
    if ponto == outro:
        declive = (3 * x1 * x1 + A) * pow(2 * y1, -1, P) % P
    else:
        declive = (y2 - y1) * pow(x2 - x1, -1, P) % P
    x3 = (declive * declive - x1 - x2) % P
    return x3, (declive * (x1 - x3) - y1) % P


def _multiplicar(k, ponto):
    resultado = None
    base = ponto
    while k:
        if k & 1:
            resultado = _somar(resultado, base)
        base = _somar(base, base)
        k >>= 1
    return resultado


def verificar_ecdsa(chave_publica_xy, dados, assinatura_rs):
    """ECDSA P-256 com SHA-256; chave X||Y e assinatura r||s (64B)."""
    qx = int.from_bytes(chave_publica_xy[:32], "big")
    qy = int.from_bytes(chave_publica_xy[32:], "big")
    r = int.from_bytes(assinatura_rs[:32], "big")
    s = int.from_bytes(assinatura_rs[32:], "big")
    if not (1 <= r < N and 1 <= s < N and qx < P and qy < P):
        return False
    b = 0x5AC635D8AA3A93E7B3EBBD55769886BC651D06B0CC53B0F63BCE3C3E27D2604B
    if (qy * qy - (qx * qx * qx + A * qx + b)) % P != 0:
        return False
    e = int.from_bytes(hashlib.sha256(dados).digest(), "big") % N
    w = pow(s, -1, N)
    ponto = _somar(_multiplicar(e * w % N, (GX, GY)),
                   _multiplicar(r * w % N, (qx, qy)))
    return ponto is not None and ponto[0] % N == r


def _openssl(args, entrada=None):
    return subprocess.run(["openssl"] + args, input=entrada,
                          capture_output=True, check=True).stdout


def chave_publica_xy(chave_pem_bytes):
    """Extrai X||Y de uma chave EC P-256 (privada ou publica) em PEM."""
    with tempfile.NamedTemporaryFile(suffix=".pem", delete=False) as arq:
        arq.write(chave_pem_bytes)
        caminho = arq.name
    try:
        der = _openssl(["ec", "-in", caminho, "-pubout", "-outform", "DER"])
    except subprocess.CalledProcessError:
        der = _openssl(["pkey", "-pubin", "-in", caminho, "-outform", "DER"])
    finally:
        os.unlink(caminho)
    if len(der) < 65 or der[-65] != 0x04:
        raise ValueError("chave nao e EC P-256 com ponto nao comprimido")
    return der[-64:]


def chave_publica_embutida(raiz_repo):
    """Le X||Y do cabecalho gerado firmware/src/esp09_ota_pubkey.h."""
    caminho = os.path.join(raiz_repo, "firmware", "src",
                           "esp09_ota_pubkey.h")
    texto = open(caminho, encoding="utf-8").read()
    corpo = texto.split("kChavePublicaOta[64] = {", 1)[1].split("}", 1)[0]
    valores = [int(t, 16) for t in re.findall(r"0x[0-9a-fA-F]+", corpo)]
    if len(valores) != 64:
        raise ValueError("chave publica embutida com tamanho invalido")
    return bytes(valores)


def montar_cabecalho(imagem, sequencia):
    return (b"ESP9" + bytes([1, 0, 0, 0])
            + struct.pack(">II", sequencia, len(imagem))
            + hashlib.sha256(imagem).digest())


def _der_para_rs(der):
    if der[0] != 0x30:
        raise ValueError("assinatura DER invalida")
    pos = 2
    valores = []
    for _ in range(2):
        if der[pos] != 0x02:
            raise ValueError("assinatura DER invalida")
        tam = der[pos + 1]
        valores.append(int.from_bytes(der[pos + 2:pos + 2 + tam], "big"))
        pos += 2 + tam
    return valores[0].to_bytes(32, "big") + valores[1].to_bytes(32, "big")


def assinar(imagem, sequencia, chave_privada_pem):
    cabecalho = montar_cabecalho(imagem, sequencia)
    with tempfile.NamedTemporaryFile(suffix=".pem", delete=False) as arq:
        arq.write(chave_privada_pem)
        caminho = arq.name
    try:
        der = _openssl(["dgst", "-sha256", "-sign", caminho],
                       entrada=cabecalho)
    finally:
        os.unlink(caminho)
    return cabecalho + _der_para_rs(der) + imagem


def verificar(pacote, chave_publica, sequencia_minima=0,
              capacidade=0x1D0000):
    """Mesma decisao do aparelho; devolve (ok, motivo)."""
    if len(pacote) < CABECALHO or pacote[:4] != b"ESP9" or pacote[4] != 1:
        return False, "formato invalido"
    sequencia, tamanho = struct.unpack(">II", pacote[8:16])
    if not verificar_ecdsa(chave_publica, pacote[:ASSINADO],
                           pacote[48:CABECALHO]):
        return False, "assinatura invalida"
    if sequencia < sequencia_minima:
        return False, "downgrade recusado (sequencia menor que a persistida)"
    if tamanho == 0 or tamanho > capacidade:
        return False, "tamanho fora da particao"
    imagem = pacote[CABECALHO:]
    if len(imagem) != tamanho:
        return False, "tamanho divergente do manifesto"
    if hashlib.sha256(imagem).digest() != pacote[16:48]:
        return False, "SHA-256 da imagem divergente do assinado"
    return True, f"sequencia {sequencia}, {tamanho} bytes"


def gerar_chave():
    return _openssl(["ecparam", "-genkey", "-name", "prime256v1", "-noout"])


def cmd_ci(args):
    imagem = open(args.imagem, "rb").read()
    raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    segredo = os.environ.get("ESP09_OTA_ECDSA_KEY", "").strip()
    if segredo:
        chave = segredo.encode()
        pacote = assinar(imagem, args.sequencia, chave)
        publica = chave_publica_embutida(raiz)
        if chave_publica_xy(chave) != publica:
            print("FALHA: secret ESP09_OTA_ECDSA_KEY nao corresponde a "
                  "chave publica embutida no firmware")
            return 1
        ok, motivo = verificar(pacote, publica,
                               sequencia_minima=args.sequencia)
        print(f"OTA assinado com o secret e verificado contra a chave "
              f"embutida: {motivo}" if ok else f"FALHA: {motivo}")
        return 0 if ok else 1
    chave = gerar_chave()
    pacote = assinar(imagem, args.sequencia, chave)
    ok, motivo = verificar(pacote, chave_publica_xy(chave),
                           sequencia_minima=args.sequencia)
    print("AVISO: secret ESP09_OTA_ECDSA_KEY ausente; prova com par "
          "efemero (pacote nao instalavel no aparelho). "
          f"Verificacao do fluxo: {motivo}")
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="comando", required=True)
    p = sub.add_parser("assinar")
    p.add_argument("--chave", required=True)
    p.add_argument("--imagem", required=True)
    p.add_argument("--sequencia", type=int, required=True)
    p.add_argument("--saida", required=True)
    p = sub.add_parser("verificar")
    p.add_argument("--pacote", required=True)
    p.add_argument("--chave-publica")
    p.add_argument("--sequencia-minima", type=int, default=0)
    p = sub.add_parser("gerar-chave")
    p.add_argument("--saida-privada", required=True)
    p = sub.add_parser("ci")
    p.add_argument("--imagem", required=True)
    p.add_argument("--sequencia", type=int, required=True)
    args = parser.parse_args()

    if args.comando == "gerar-chave":
        if os.path.exists(args.saida_privada):
            print("recusado: arquivo ja existe, nao sobrescrevo chave")
            return 1
        if os.path.abspath(args.saida_privada).startswith(
                os.path.dirname(os.path.dirname(os.path.abspath(__file__)))):
            print("recusado: chave privada nunca dentro do repositorio")
            return 1
        with open(args.saida_privada, "wb") as arq:
            arq.write(gerar_chave())
        os.chmod(args.saida_privada, 0o600)
        print("chave gerada fora do repositorio; guarde tambem como "
              "secret ESP09_OTA_ECDSA_KEY e atualize a chave publica "
              "embutida antes de assinar para producao")
        return 0
    if args.comando == "assinar":
        chave = open(args.chave, "rb").read()
        imagem = open(args.imagem, "rb").read()
        with open(args.saida, "wb") as arq:
            arq.write(assinar(imagem, args.sequencia, chave))
        print(f"pacote assinado: sequencia {args.sequencia}, "
              f"{len(imagem)} bytes de imagem")
        return 0
    if args.comando == "verificar":
        pacote = open(args.pacote, "rb").read()
        if args.chave_publica:
            publica = chave_publica_xy(open(args.chave_publica, "rb").read())
        else:
            raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
            publica = chave_publica_embutida(raiz)
        ok, motivo = verificar(pacote, publica, args.sequencia_minima)
        print(("OK: " if ok else "RECUSADO: ") + motivo)
        return 0 if ok else 1
    if args.comando == "ci":
        return cmd_ci(args)
    return 1


if __name__ == "__main__":
    sys.exit(main())

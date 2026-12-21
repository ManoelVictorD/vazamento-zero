#!/usr/bin/env python3
"""Testes do verificador de atestacao em producao (ESP-09)."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verificador_atestacao as va  # noqa: E402

CHAVE = bytes.fromhex("11" * 32)
HASH_IMAGEM = bytes.fromhex("ab" * 32)


def evidencia(nonce, medicao, chave=CHAVE):
    return {"nonce": nonce, "medicao_hex": medicao.hex(),
            "assinatura_hex": va.assinar_atestacao(
                chave, nonce, medicao).hex()}


class TestVerificador(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.estado = os.path.join(self.tmp.name, "estado.json")
        self.medicao = va.medir_firmware(va.REPO, 2, "producao",
                                         "ota_1", HASH_IMAGEM)

    def tearDown(self):
        self.tmp.cleanup()

    def verificar(self, ev, esperada=None):
        v = va.Verificador(self.estado)
        return v.verificar(CHAVE, ev["nonce"],
                           bytes.fromhex(ev["medicao_hex"]),
                           esperada or self.medicao,
                           bytes.fromhex(ev["assinatura_hex"]))

    def test_medicao_inclui_particao_e_imagem(self):
        outra_particao = va.medir_firmware(va.REPO, 2, "producao",
                                           "ota_0", HASH_IMAGEM)
        outra_imagem = va.medir_firmware(va.REPO, 2, "producao", "ota_1",
                                         bytes.fromhex("cd" * 32))
        self.assertNotEqual(self.medicao, outra_particao)
        self.assertNotEqual(self.medicao, outra_imagem)

    def test_valida_libera_e_replay_recusa(self):
        ev = evidencia(1001, self.medicao)
        ok, _ = self.verificar(ev)
        self.assertTrue(ok)
        ok, motivo = self.verificar(ev)  # mesmo nonce, estado persistido
        self.assertFalse(ok)
        self.assertIn("nonce", motivo)

    def test_medicao_divergente_recusa_e_consome_nonce(self):
        divergente = va.medir_firmware(va.REPO, 2, "producao", "ota_0",
                                       HASH_IMAGEM)
        ok, _ = self.verificar(evidencia(55, divergente))
        self.assertFalse(ok)
        # Nonce consumido na recusa: nem a evidencia certa o reusa.
        ok, _ = self.verificar(evidencia(55, self.medicao))
        self.assertFalse(ok)

    def test_assinatura_invalida_recusa(self):
        ev = evidencia(9, self.medicao, chave=bytes.fromhex("22" * 32))
        ok, _ = self.verificar(ev)
        self.assertFalse(ok)

    def test_cli_so_libera_com_atestacao_valida(self):
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                              "verificador_atestacao.py")
        saida = os.path.join(self.tmp.name, "comando")
        ambiente = dict(os.environ, ESP09_DEVICE_KEY_HEX=CHAVE.hex())
        for nonce, medicao, esperado in (
                (2001, bytes(32), 1), (2002, self.medicao, 0)):
            caminho = os.path.join(self.tmp.name, "evidencia.json")
            with open(caminho, "w", encoding="utf-8") as arq:
                json.dump(evidencia(nonce, medicao), arq)
            resultado = subprocess.run(
                [sys.executable, script, "--evidencia", caminho,
                 "--estado", self.estado, "--sequencia", "2",
                 "--particao", "ota_1",
                 "--hash-imagem-hex", HASH_IMAGEM.hex(),
                 "--comando-texto", "comando-liberado",
                 "--saida", saida],
                capture_output=True, text=True, env=ambiente)
            self.assertEqual(resultado.returncode, esperado,
                             resultado.stderr)
            if esperado:
                self.assertFalse(os.path.exists(saida))
            else:
                with open(saida, encoding="utf-8") as arq:
                    self.assertEqual(arq.read(), "comando-liberado")
                self.assertEqual(os.stat(saida).st_mode & 0o777, 0o600)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Testes da ferramenta de assinatura OTA ESP-09 (stdlib + openssl)."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import assinar_ota as ota  # noqa: E402


class TestAssinarOta(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.chave = ota.gerar_chave()
        cls.publica = ota.chave_publica_xy(cls.chave)
        cls.imagem = b"firmware-de-teste" * 200
        cls.pacote = ota.assinar(cls.imagem, 2, cls.chave)

    def test_pacote_valido_verifica(self):
        ok, _ = ota.verificar(self.pacote, self.publica, sequencia_minima=1)
        self.assertTrue(ok)

    def test_imagem_adulterada_recusada(self):
        adulterado = bytearray(self.pacote)
        adulterado[-1] ^= 0x01
        ok, motivo = ota.verificar(bytes(adulterado), self.publica)
        self.assertFalse(ok)
        self.assertIn("SHA-256", motivo)

    def test_cabecalho_adulterado_recusado(self):
        adulterado = bytearray(self.pacote)
        adulterado[11] = 9  # sequencia forjada quebra a assinatura
        ok, motivo = ota.verificar(bytes(adulterado), self.publica)
        self.assertFalse(ok)
        self.assertIn("assinatura", motivo)

    def test_downgrade_recusado_na_instalacao(self):
        ok, motivo = ota.verificar(self.pacote, self.publica,
                                   sequencia_minima=3)
        self.assertFalse(ok)
        self.assertIn("downgrade", motivo)

    def test_chave_errada_recusada(self):
        outra = ota.chave_publica_xy(ota.gerar_chave())
        ok, _ = ota.verificar(self.pacote, outra)
        self.assertFalse(ok)

    def test_truncado_recusado(self):
        ok, _ = ota.verificar(self.pacote[:-10], self.publica)
        self.assertFalse(ok)


if __name__ == "__main__":
    unittest.main()

// ESP-09 resolucao integral (2026-12-21): OTA assinado A/B,
// anti-rollback na instalacao, saude com retorno automatico e
// simulacao completa de bancada em host (partida, watchdog, troca
// A/B, retorno). Vetor de assinatura ECDSA P-256 gerado com openssl
// sobre o cabecalho abaixo; a chave privada do vetor nao existe no
// repositorio, so a publica de teste e a assinatura.
#include <cstdint>
#include <cstring>
#include <unity.h>

#include "esp09_ota_logic.h"

using namespace vazamentozero::ota;

void setUp() {}
void tearDown() {}

static int HexValor(char c) {
  return c <= '9' ? c - '0' : c <= 'f' ? c - 'a' + 10 : c - 'A' + 10;
}
static void DeHex(const char* s, uint8_t* saida, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i)
    saida[i] = static_cast<uint8_t>(HexValor(s[2*i]) * 16 + HexValor(s[2*i+1]));
}

// Pacote de teste: sequencia 2, imagem "firmware-de-teste-esp09" x100.
static std::size_t MontarPacote(uint8_t* pacote) {
  DeHex("455350390100000000000002000008fc"
        "92b37f20aaf7b71b8496b80eb4e990a7c4b69d3e8c1f8b2588e149657ee2046f",
        pacote, 48);
  DeHex("dfee1889554812138c419203226fc4c9a920528ed02dcaa30a939703dc04833"
        "2faa8951c7e75edb5f6b4a60366970fb3d79f036c74a8c8e810ca86cbb7b04bde",
        pacote + 48, 64);
  const char* trecho = "firmware-de-teste-esp09";
  for (int i = 0; i < 100; ++i)
    std::memcpy(pacote + 112 + i * 23, trecho, 23);
  return 112 + 2300;
}
static void ChaveTeste(uint8_t chave[64]) {
  DeHex("0768c434e6405fc3f91f7d7b50931c98580229ba4214abd94e345193666e89f"
        "b2140a360a1c3b648bd0e1d55182efa9e3e1c5d54be7e79913b36cd827e526a8c",
        chave, 64);
}

static void test_assinatura_valida_e_invalida() {
  uint8_t pacote[112 + 2300];
  const std::size_t len = MontarPacote(pacote);
  uint8_t chave[64];
  ChaveTeste(chave);
  ManifestoOta manifesto;
  TEST_ASSERT_EQUAL(ResultadoOta::kOk,
                    VerificarManifesto(pacote, chave, 1, 0x1D0000, &manifesto));
  TEST_ASSERT_EQUAL_UINT32(2, manifesto.sequencia);
  TEST_ASSERT_EQUAL_UINT32(2300, manifesto.tamanho_imagem);
  // Cabecalho adulterado (sequencia forjada) quebra a assinatura.
  pacote[11] = 9;
  TEST_ASSERT_EQUAL(ResultadoOta::kAssinaturaInvalida,
                    VerificarManifesto(pacote, chave, 1, 0x1D0000, &manifesto));
  MontarPacote(pacote);
  // Assinatura adulterada tambem recusa.
  pacote[60] ^= 0x01;
  TEST_ASSERT_EQUAL(ResultadoOta::kAssinaturaInvalida,
                    VerificarManifesto(pacote, chave, 1, 0x1D0000, &manifesto));
  (void)len;
}

static void test_downgrade_recusado_na_instalacao() {
  uint8_t pacote[112 + 2300];
  const std::size_t len = MontarPacote(pacote);
  uint8_t chave[64];
  ChaveTeste(chave);
  ManifestoOta manifesto;
  // Sequencia persistida 3 > candidata 2: recusa na instalacao,
  // antes de escrever, nao so deteccao na partida.
  TEST_ASSERT_EQUAL(ResultadoOta::kDowngradeRecusado,
                    VerificarManifesto(pacote, chave, 3, 0x1D0000, &manifesto));
  MaquinaOta maquina(0x1D0000);
  TEST_ASSERT_EQUAL(ResultadoOta::kOk, maquina.Instalar(pacote, len, chave));
  maquina.Partir();
  TEST_ASSERT_EQUAL(DecisaoSaude::kConfirmar,
                    maquina.AvaliarSaude(true, 10000, 10000));
  TEST_ASSERT_EQUAL_UINT32(2, maquina.SequenciaPersistida());
  // Reinstalar a mesma sequencia e aceito; menor, recusado.
  TEST_ASSERT_EQUAL(ResultadoOta::kOk, maquina.Instalar(pacote, len, chave));
}

static void test_hash_divergente_e_tamanho_recusados() {
  uint8_t pacote[112 + 2300];
  const std::size_t len = MontarPacote(pacote);
  uint8_t chave[64];
  ChaveTeste(chave);
  pacote[len - 1] ^= 0x01;  // imagem adulterada, manifesto integro
  MaquinaOta maquina(0x1D0000);
  TEST_ASSERT_EQUAL(ResultadoOta::kHashDivergente,
                    maquina.Instalar(pacote, len, chave));
  TEST_ASSERT_EQUAL_INT(0, maquina.ParticaoAtiva());
  TEST_ASSERT_EQUAL_INT(-1, maquina.ParticaoPendente());
  MontarPacote(pacote);
  MaquinaOta pequena(1024);  // imagem maior que a particao
  TEST_ASSERT_EQUAL(ResultadoOta::kTamanhoInvalido,
                    pequena.Instalar(pacote, len, chave));
  TEST_ASSERT_EQUAL(ResultadoOta::kFormatoInvalido,
                    maquina.Instalar(pacote, 50, chave));
}

static void test_troca_ab_e_confirmacao_de_saude() {
  uint8_t pacote[112 + 2300];
  const std::size_t len = MontarPacote(pacote);
  uint8_t chave[64];
  ChaveTeste(chave);
  MaquinaOta maquina(0x1D0000);
  TEST_ASSERT_EQUAL_INT(0, maquina.ParticaoAtiva());  // ota_0
  TEST_ASSERT_EQUAL(ResultadoOta::kOk, maquina.Instalar(pacote, len, chave));
  TEST_ASSERT_EQUAL_INT(1, maquina.ParticaoPendente());  // ota_1
  TEST_ASSERT_EQUAL_INT(1, maquina.Partir());
  // Dentro da janela ainda aguarda; sequencia nao avanca antes.
  TEST_ASSERT_EQUAL(DecisaoSaude::kAguardar,
                    maquina.AvaliarSaude(true, 5000, 10000));
  TEST_ASSERT_EQUAL_UINT32(1, maquina.SequenciaPersistida());
  TEST_ASSERT_EQUAL(DecisaoSaude::kConfirmar,
                    maquina.AvaliarSaude(true, 10000, 10000));
  TEST_ASSERT_EQUAL_INT(1, maquina.ParticaoAtiva());
  TEST_ASSERT_EQUAL_UINT32(2, maquina.SequenciaPersistida());
  TEST_ASSERT_EQUAL_UINT32(2, maquina.SequenciaAtiva());
}

static void test_falha_de_saude_retorna_anterior() {
  uint8_t pacote[112 + 2300];
  const std::size_t len = MontarPacote(pacote);
  uint8_t chave[64];
  ChaveTeste(chave);
  MaquinaOta maquina(0x1D0000);
  TEST_ASSERT_EQUAL(ResultadoOta::kOk, maquina.Instalar(pacote, len, chave));
  TEST_ASSERT_EQUAL_INT(1, maquina.Partir());
  TEST_ASSERT_EQUAL(DecisaoSaude::kRetornarAnterior,
                    maquina.AvaliarSaude(false, 1000, 10000));
  TEST_ASSERT_EQUAL_INT(0, maquina.ParticaoAtiva());  // voltou a ota_0
  TEST_ASSERT_EQUAL_UINT32(1, maquina.SequenciaPersistida());
  TEST_ASSERT_EQUAL_UINT32(1, maquina.SequenciaAtiva());
}

static void test_watchdog_sem_confirmacao_retorna() {
  uint8_t pacote[112 + 2300];
  const std::size_t len = MontarPacote(pacote);
  uint8_t chave[64];
  ChaveTeste(chave);
  MaquinaOta maquina(0x1D0000);
  maquina.AlimentarWatchdog(0);
  TEST_ASSERT_FALSE(maquina.WatchdogExpirou(30000));
  TEST_ASSERT_TRUE(maquina.WatchdogExpirou(30001));
  // Nova imagem trava antes de confirmar: watchdog reinicia e a
  // partida seguinte e a particao anterior.
  TEST_ASSERT_EQUAL(ResultadoOta::kOk, maquina.Instalar(pacote, len, chave));
  TEST_ASSERT_EQUAL_INT(1, maquina.Partir());
  TEST_ASSERT_EQUAL_INT(0, maquina.ReiniciarPorWatchdog());
  TEST_ASSERT_EQUAL_UINT32(1, maquina.SequenciaPersistida());
  // Imagem confirmada nao retorna por watchdog depois.
  TEST_ASSERT_EQUAL(ResultadoOta::kOk, maquina.Instalar(pacote, len, chave));
  TEST_ASSERT_EQUAL_INT(1, maquina.Partir());
  TEST_ASSERT_EQUAL(DecisaoSaude::kConfirmar,
                    maquina.AvaliarSaude(true, 10000, 10000));
  TEST_ASSERT_EQUAL_INT(1, maquina.ReiniciarPorWatchdog());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_assinatura_valida_e_invalida);
  RUN_TEST(test_downgrade_recusado_na_instalacao);
  RUN_TEST(test_hash_divergente_e_tamanho_recusados);
  RUN_TEST(test_troca_ab_e_confirmacao_de_saude);
  RUN_TEST(test_falha_de_saude_retorna_anterior);
  RUN_TEST(test_watchdog_sem_confirmacao_retorna);
  return UNITY_END();
}

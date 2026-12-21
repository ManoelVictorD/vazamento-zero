// ESP-09 (2026-12-21): anti-rollback e atestacao remota (RFC 9334)
// na camada pura do firmware, sem hardware e sem rede.
#include <cstdint>
#include <cstring>
#include <unity.h>

#include "esp09_guard.h"

using namespace vazamentozero;

void setUp() {}
void tearDown() {}

static void test_downgrade_recusado_upgrade_aceito() {
  TEST_ASSERT_EQUAL(DecisaoVersao::kDowngradeRecusado, DecidirVersao(2, 3));
  TEST_ASSERT_EQUAL(DecisaoVersao::kDowngradeRecusado, DecidirVersao(0, 1));
  TEST_ASSERT_EQUAL(DecisaoVersao::kAceita, DecidirVersao(4, 3));
  TEST_ASSERT_EQUAL(DecisaoVersao::kAceita, DecidirVersao(3, 3));
  TEST_ASSERT_EQUAL(DecisaoVersao::kAceita, DecidirVersao(1, 0));
  // A sequencia persistida so avanca, nunca recua.
  TEST_ASSERT_EQUAL_UINT32(4, SequenciaPersistidaApos(4, 3));
  TEST_ASSERT_EQUAL_UINT32(3, SequenciaPersistidaApos(2, 3));
  TEST_ASSERT_EQUAL_UINT32(3, SequenciaPersistidaApos(3, 3));
}

static const uint8_t kChave[] = "chave-de-teste-do-aparelho";

static void test_medicao_conforme_libera() {
  uint8_t medicao[32];
  MedirFirmware("vazamento-zero", 1, "config-de-teste", medicao);
  uint8_t assinatura[32];
  AssinarAtestacao(kChave, sizeof(kChave) - 1, 1001, medicao, assinatura);
  VerificadorAtestacao verificador;
  TEST_ASSERT_TRUE(verificador.Verificar(kChave, sizeof(kChave) - 1, 1001,
                                         medicao, medicao, assinatura));
}

static void test_nonce_repetido_recusado() {
  uint8_t medicao[32];
  MedirFirmware("vazamento-zero", 1, "config-de-teste", medicao);
  uint8_t assinatura[32];
  AssinarAtestacao(kChave, sizeof(kChave) - 1, 7, medicao, assinatura);
  VerificadorAtestacao verificador;
  TEST_ASSERT_TRUE(verificador.Verificar(kChave, sizeof(kChave) - 1, 7,
                                         medicao, medicao, assinatura));
  // Replay da mesma resposta: recusado mesmo com assinatura valida.
  TEST_ASSERT_FALSE(verificador.Verificar(kChave, sizeof(kChave) - 1, 7,
                                          medicao, medicao, assinatura));
  // Nonce que recua tambem e recusado; nonce zero nunca vale.
  TEST_ASSERT_FALSE(verificador.Verificar(kChave, sizeof(kChave) - 1, 6,
                                          medicao, medicao, assinatura));
  VerificadorAtestacao novo;
  TEST_ASSERT_FALSE(novo.Verificar(kChave, sizeof(kChave) - 1, 0, medicao,
                                   medicao, assinatura));
}

static void test_medicao_divergente_recusada() {
  uint8_t esperada[32], divergente[32];
  MedirFirmware("vazamento-zero", 1, "config-de-teste", esperada);
  MedirFirmware("vazamento-zero", 1, "config-adulterada", divergente);
  uint8_t assinatura[32];
  // Assinatura valida sobre a medicao divergente nao libera nada.
  AssinarAtestacao(kChave, sizeof(kChave) - 1, 55, divergente, assinatura);
  VerificadorAtestacao verificador;
  TEST_ASSERT_FALSE(verificador.Verificar(kChave, sizeof(kChave) - 1, 55,
                                          divergente, esperada, assinatura));
  // O nonce apresentado foi consumido mesmo na recusa.
  AssinarAtestacao(kChave, sizeof(kChave) - 1, 55, esperada, assinatura);
  TEST_ASSERT_FALSE(verificador.Verificar(kChave, sizeof(kChave) - 1, 55,
                                          esperada, esperada, assinatura));
}

static void test_assinatura_invalida_recusada() {
  uint8_t medicao[32];
  MedirFirmware("vazamento-zero", 1, "config-de-teste", medicao);
  uint8_t assinatura[32];
  AssinarAtestacao(kChave, sizeof(kChave) - 1, 9, medicao, assinatura);
  assinatura[0] ^= 0x01;
  VerificadorAtestacao verificador;
  TEST_ASSERT_FALSE(verificador.Verificar(kChave, sizeof(kChave) - 1, 9,
                                          medicao, medicao, assinatura));
  // Chave errada tambem nao verifica.
  const uint8_t outra[] = "outra-chave";
  AssinarAtestacao(outra, sizeof(outra) - 1, 10, medicao, assinatura);
  TEST_ASSERT_FALSE(verificador.Verificar(kChave, sizeof(kChave) - 1, 10,
                                          medicao, medicao, assinatura));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_downgrade_recusado_upgrade_aceito);
  RUN_TEST(test_medicao_conforme_libera);
  RUN_TEST(test_nonce_repetido_recusado);
  RUN_TEST(test_medicao_divergente_recusada);
  RUN_TEST(test_assinatura_invalida_recusada);
  return UNITY_END();
}

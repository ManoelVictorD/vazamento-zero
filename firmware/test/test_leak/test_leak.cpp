// Testes Unity do detector de vazamento (espelha simulator/src/leak.test.ts).
#include <unity.h>

#include "leak.h"

using namespace vazamentozero;

void setUp() {}
void tearDown() {}

static void FeedMinutes(LeakDetector& d, float flow, uint16_t start_minute, int minutes,
                        uint32_t start_ms = 0) {
  for (int i = 0; i <= minutes; i++) {
    d.Feed(flow, static_cast<uint16_t>((start_minute + i) % 1440),
           start_ms + static_cast<uint32_t>(i) * 60000U);
  }
}

void test_normal_intermitente_nao_dispara() {
  LeakDetector d;
  for (int m = 0; m < 1440; m++) {
    const float flow = (m % 60 < 10) ? 6.0f : 0.0f;
    TEST_ASSERT_FALSE(d.Feed(flow, static_cast<uint16_t>(m),
                             static_cast<uint32_t>(m) * 60000U));
  }
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kOk), static_cast<int>(d.state()));
}

void test_fluxo_continuo_corta_em_30_min() {
  LeakDetector d;
  FeedMinutes(d, 1.8f, 600, 31);
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kContinuous), static_cast<int>(d.state()));
  TEST_ASSERT_TRUE(ShouldCut(d.state()));
}

void test_rompimento_em_3_min() {
  LeakDetector d;
  FeedMinutes(d, 18.0f, 600, 4);
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kBurst), static_cast<int>(d.state()));
  TEST_ASSERT_TRUE(ShouldCut(d.state()));
}

void test_micro_noturno_alerta_sem_corte() {
  LeakDetector d;
  FeedMinutes(d, 0.12f, 150, 25);
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kNightMicro), static_cast<int>(d.state()));
  TEST_ASSERT_FALSE(ShouldCut(d.state()));
}

void test_ausencia_corta_em_5_min() {
  LeakConfig cfg;
  cfg.absence_mode = true;
  LeakDetector d(cfg);
  FeedMinutes(d, 0.8f, 840, 6);
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kAbsence), static_cast<int>(d.state()));
  TEST_ASSERT_TRUE(ShouldCut(d.state()));
}

void test_feed_de_1s_acumula() {
  // O firmware alimenta a cada 1 s: 31 min de 1,8 L/min têm que disparar.
  LeakDetector d;
  for (uint32_t s = 0; s <= 31U * 60U; s++) {
    d.Feed(1.8f, static_cast<uint16_t>(600 + s / 60), s * 1000U);
  }
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kContinuous), static_cast<int>(d.state()));
}

void test_config_invalida() {
  LeakConfig cfg;
  cfg.night_start_min = 300;
  cfg.night_end_min = 120;
  TEST_ASSERT_FALSE(ValidateLeakConfig(cfg));
  TEST_ASSERT_TRUE(ValidateLeakConfig(LeakConfig()));
}

void test_gotejo_nao_alimenta_fluxo_continuo() {
  LeakDetector d;
  FeedMinutes(d, 0.06f, 600, 31);
  FeedMinutes(d, 0.6f, 632, 1, 32U * 60000U);
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kOk), static_cast<int>(d.state()));
  FeedMinutes(d, 0.6f, 634, 31, 34U * 60000U);
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kContinuous), static_cast<int>(d.state()));
}

void test_gotejo_oscilando_acumula() {
  LeakDetector d;
  for (uint32_t s = 0; s <= 121U * 60U; s++) {
    const float flow = (s % 4 == 0) ? 0.040f : 0.053f;
    d.Feed(flow, static_cast<uint16_t>(600 + s / 60), s * 1000U);
  }
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kDrip), static_cast<int>(d.state()));
}

void test_ausencia_oscilando_acumula() {
  LeakConfig cfg;
  cfg.absence_mode = true;
  LeakDetector d(cfg);
  for (uint32_t s = 0; s <= 6U * 60U; s++) {
    d.Feed((s % 2 == 0) ? 0.093f : 0.107f, 840, s * 1000U);
  }
  TEST_ASSERT_EQUAL(static_cast<int>(LeakState::kAbsence), static_cast<int>(d.state()));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_normal_intermitente_nao_dispara);
  RUN_TEST(test_fluxo_continuo_corta_em_30_min);
  RUN_TEST(test_rompimento_em_3_min);
  RUN_TEST(test_micro_noturno_alerta_sem_corte);
  RUN_TEST(test_ausencia_corta_em_5_min);
  RUN_TEST(test_feed_de_1s_acumula);
  RUN_TEST(test_config_invalida);
  RUN_TEST(test_gotejo_nao_alimenta_fluxo_continuo);
  RUN_TEST(test_gotejo_oscilando_acumula);
  RUN_TEST(test_ausencia_oscilando_acumula);
  return UNITY_END();
}

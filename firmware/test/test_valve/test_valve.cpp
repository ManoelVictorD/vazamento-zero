// Testes Unity da válvula normalmente fechada (espelha valve.test.ts).
#include <unity.h>

#include "valve.h"

using namespace vazamentozero;

void setUp() {}
void tearDown() {}

static ValveController OpenValve() {
  ValveController v;
  v.Reopen(true, 0);  // confirmacao humana apos o boot
  return v;
}

void test_nasce_fechada_reboot_exige_confirmacao() {
  ValveController v;
  TEST_ASSERT_FALSE(v.is_open());
  TEST_ASSERT_FALSE(v.energized());
  TEST_ASSERT_FALSE(v.Reopen(false, 1000));
  TEST_ASSERT_TRUE(v.Reopen(true, 1000));
  TEST_ASSERT_TRUE(v.is_open());
}

void test_falha_sensor_fecha_e_exige_confirmacao() {
  ValveController v = OpenValve();
  TEST_ASSERT_TRUE(v.SensorFaultClose(5000));
  TEST_ASSERT_FALSE(v.is_open());
  TEST_ASSERT_FALSE(v.Reopen(false, 6000));
  TEST_ASSERT_TRUE(v.Reopen(true, 6000));
}

void test_corte_fecha_e_desenergiza() {
  ValveController v = OpenValve();
  TEST_ASSERT_TRUE(v.OnLeak(LeakState::kBurst, 1000));
  TEST_ASSERT_EQUAL(static_cast<int>(ValveState::kClosedCut), static_cast<int>(v.state()));
  TEST_ASSERT_FALSE(v.energized());
}

void test_alerta_sem_corte_nao_fecha() {
  ValveController v = OpenValve();
  TEST_ASSERT_FALSE(v.OnLeak(LeakState::kDrip, 1000));
  TEST_ASSERT_TRUE(v.is_open());
}

void test_reabertura_exige_confirmacao_e_resfriamento() {
  ValveController v = OpenValve();
  v.OnLeak(LeakState::kContinuous, 0);
  TEST_ASSERT_FALSE(v.Reopen(false, 10 * 60000));
  TEST_ASSERT_FALSE(v.Reopen(true, 30000));
  TEST_ASSERT_TRUE(v.Reopen(true, 61000));
  TEST_ASSERT_TRUE(v.is_open());
}

void test_bypass_suspende_e_expira() {
  ValveController v = OpenValve();
  TEST_ASSERT_TRUE(v.StartBypass(60, 0));
  TEST_ASSERT_FALSE(v.OnLeak(LeakState::kContinuous, 10 * 60000));
  TEST_ASSERT_TRUE(v.Tick(61 * 60000));
  TEST_ASSERT_TRUE(v.OnLeak(LeakState::kContinuous, 62 * 60000));
}

void test_bypass_acima_do_teto_recusado() {
  ValveController v = OpenValve();
  TEST_ASSERT_FALSE(v.StartBypass(kMaxBypassMinutes + 1, 0));
  TEST_ASSERT_FALSE(v.StartBypass(0, 0));
}

void test_sem_energia_fecha_e_volta_nao_reabre() {
  ValveController v = OpenValve();
  TEST_ASSERT_TRUE(v.PowerLoss(0));
  TEST_ASSERT_FALSE(v.energized());
  TEST_ASSERT_TRUE(v.PowerRestored(60000));
  TEST_ASSERT_FALSE(v.is_open());
  TEST_ASSERT_TRUE(v.Reopen(true, 61000));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_nasce_fechada_reboot_exige_confirmacao);
  RUN_TEST(test_falha_sensor_fecha_e_exige_confirmacao);
  RUN_TEST(test_corte_fecha_e_desenergiza);
  RUN_TEST(test_alerta_sem_corte_nao_fecha);
  RUN_TEST(test_reabertura_exige_confirmacao_e_resfriamento);
  RUN_TEST(test_bypass_suspende_e_expira);
  RUN_TEST(test_bypass_acima_do_teto_recusado);
  RUN_TEST(test_sem_energia_fecha_e_volta_nao_reabre);
  return UNITY_END();
}

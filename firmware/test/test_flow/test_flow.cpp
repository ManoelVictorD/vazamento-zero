// Testes Unity do medidor de fluxo (firmware/src/flow.h/.cpp).
// Espelham simulator/src/flow.test.ts — as mesmas fronteiras.
#include <unity.h>

#include "flow.h"

using namespace vazamentozero;

void setUp() {}
void tearDown() {}

void test_pulses_to_liters() {
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, PulsesToLiters(450));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, PulsesToLiters(4500));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, PulsesToLiters(0));
}

void test_flow_rate() {
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, FlowRateLMin(450, 60.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, FlowRateLMin(225, 30.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, FlowRateLMin(450, 0.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, FlowRateLMin(450, -5.0f));
}

void test_meter_accumulates() {
  FlowMeter meter;
  // 8 L/min por 60 s = 8 L — 60 pulsos por segundo.
  for (uint32_t s = 0; s < 60; s++) TEST_ASSERT_TRUE(meter.AddPulses(60, s * 1000));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 8.0f, meter.total_liters());
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.008f, meter.total_m3());
  TEST_ASSERT_EQUAL(MeterState::kNormal, meter.state());
}

void test_meter_instant_flow_window() {
  FlowMeter meter;
  for (uint32_t s = 0; s < 20; s++) TEST_ASSERT_TRUE(meter.AddPulses(45, s * 1000));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.0f, meter.FlowRateLMin(19500));
  // Sem fluxo por 11 s, a janela esvazia.
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, meter.FlowRateLMin(31000));
}

void test_meter_absurd_batch_is_fault() {
  FlowMeter meter;
  // 100 000 pulsos num segundo = 13 333 L/min — impossível no YF-S201.
  TEST_ASSERT_FALSE(meter.AddPulses(100000, 1000));
  TEST_ASSERT_EQUAL(MeterState::kFault, meter.state());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, meter.total_liters());
}

void test_meter_sustained_over_max_is_fault() {
  FlowMeter meter;
  // 35 L/min = 263 pulsos/s — acima dos 30 L/min do sensor.
  for (uint32_t s = 0; s < 12; s++) TEST_ASSERT_FALSE(meter.AddPulses(263, s * 1000));
  TEST_ASSERT_EQUAL(MeterState::kFault, meter.state());
}

void test_meter_recovers_on_plausible_reading() {
  FlowMeter meter;
  TEST_ASSERT_FALSE(meter.AddPulses(100000, 1000));
  TEST_ASSERT_EQUAL(MeterState::kFault, meter.state());
  TEST_ASSERT_TRUE(meter.AddPulses(0, 12000));
  TEST_ASSERT_TRUE(meter.AddPulses(45, 13000));
  TEST_ASSERT_EQUAL(MeterState::kNormal, meter.state());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.1f, meter.total_liters());
}

void test_meter_reset() {
  FlowMeter meter;
  TEST_ASSERT_TRUE(meter.AddPulses(450, 60000, 60000));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, meter.total_liters());
  meter.Reset();
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, meter.total_liters());
  TEST_ASSERT_EQUAL(MeterState::kNormal, meter.state());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_pulses_to_liters);
  RUN_TEST(test_flow_rate);
  RUN_TEST(test_meter_accumulates);
  RUN_TEST(test_meter_instant_flow_window);
  RUN_TEST(test_meter_absurd_batch_is_fault);
  RUN_TEST(test_meter_sustained_over_max_is_fault);
  RUN_TEST(test_meter_recovers_on_plausible_reading);
  RUN_TEST(test_meter_reset);
  return UNITY_END();
}

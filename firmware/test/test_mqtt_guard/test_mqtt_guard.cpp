// Testes Unity do transporte MQTT seguro (firmware/src/mqtt_guard.h) —
// padrão ESP-09 (18/12/2026): TLS 8883 + CA + credencial, fail-closed;
// bancada 1883 explícita sem credencial e sem comando.
#include <unity.h>

#include "mqtt_guard.h"

using namespace vazamentozero;

void setUp() {}
void tearDown() {}

void test_mqtt_transporte_padrao_seguro() {
  // Padrão seguro: TLS 8883 + CA + credencial por dispositivo.
  TEST_ASSERT_TRUE(MqttTransportDecision(true, false, true, true, true, true, 8883) ==
                   MqttTransport::kTls);
  TEST_ASSERT_TRUE(MqttCommandAllowed(MqttTransport::kTls));
  // Fail-closed: sem CA, sem usuário, sem senha ou porta errada recusa.
  TEST_ASSERT_TRUE(MqttTransportDecision(true, false, false, true, true, true, 8883) ==
                   MqttTransport::kRefused);
  TEST_ASSERT_TRUE(MqttTransportDecision(true, false, true, false, true, true, 8883) ==
                   MqttTransport::kRefused);
  TEST_ASSERT_TRUE(MqttTransportDecision(true, false, true, true, false, true, 8883) ==
                   MqttTransport::kRefused);
  TEST_ASSERT_TRUE(MqttTransportDecision(true, false, true, true, true, true, 1883) ==
                   MqttTransport::kRefused);
  // Texto claro sem flag de bancada: recusado mesmo na LAN (era o padrão
  // antigo 1883 — falha ESP-09 de 18/12/2026).
  TEST_ASSERT_TRUE(MqttTransportDecision(false, false, false, true, true, true, 1883) ==
                   MqttTransport::kRefused);
  // Bancada explícita: só LAN, 1883, sem credencial — e nunca comando.
  TEST_ASSERT_TRUE(MqttTransportDecision(false, true, false, false, false, true, 1883) ==
                   MqttTransport::kBenchPlaintext);
  TEST_ASSERT_FALSE(MqttCommandAllowed(MqttTransport::kBenchPlaintext));
  TEST_ASSERT_FALSE(MqttCommandAllowed(MqttTransport::kRefused));
  // Bancada com credencial real, fora da LAN ou em outra porta: recusado.
  TEST_ASSERT_TRUE(MqttTransportDecision(false, true, false, true, true, true, 1883) ==
                   MqttTransport::kRefused);
  TEST_ASSERT_TRUE(MqttTransportDecision(false, true, false, false, false, false, 1883) ==
                   MqttTransport::kRefused);
  TEST_ASSERT_TRUE(MqttTransportDecision(false, true, false, false, false, true, 8883) ==
                   MqttTransport::kRefused);
  // TLS + bancada ao mesmo tempo é contradição: recusado.
  TEST_ASSERT_TRUE(MqttTransportDecision(true, true, true, true, true, true, 8883) ==
                   MqttTransport::kRefused);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_mqtt_transporte_padrao_seguro);
  return UNITY_END();
}

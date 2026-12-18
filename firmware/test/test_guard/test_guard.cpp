// Testes Unity das guardas (firmware/src/guard.h/.cpp) — auditoria
// 13/12: IsLocalUrl por parse de host e comando MQTT JSON estrito,
// espelhando simulator/src/telemetry.ts.
#include <unity.h>

#include <cstring>

#include "guard.h"

using namespace vazamentozero;

void setUp() {}
void tearDown() {}

void test_url_local_aceita_rede_da_casa() {
  TEST_ASSERT_TRUE(IsLocalUrl("http://192.168.0.10:8123/api/webhook/x"));
  TEST_ASSERT_TRUE(IsLocalUrl("http://10.0.0.5/hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("http://172.16.0.9/hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("http://172.31.255.1/hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("http://127.0.0.1:1880/hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("http://localhost:1880/hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("https://raspberrypi.local/hook"));
}

void test_url_local_recusa_contornos() {
  // Os contornos executados na auditoria (prefixo de string):
  TEST_ASSERT_FALSE(IsLocalUrl("http://" "192.168.1.1" "@evil.example/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://172.200.1.1/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://localhost.evil.example/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.evil.example/"));
  // E o resto da família:
  TEST_ASSERT_FALSE(IsLocalUrl("http://172.32.0.1/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://172.15.0.1/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://169.254.169.254/latest/meta-data/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://8.8.8.8/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("https://example.com/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("ftp://192.168.0.10/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.0.256/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.00.1/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.0.1:99999/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.0.1:0/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://.local/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("192.168.0.10/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl(""));
  TEST_ASSERT_FALSE(IsLocalUrl(nullptr));
  // Elevação 16/12 — família anti-SSRF completa (parser diferencial):
  TEST_ASSERT_FALSE(IsLocalUrl("http://%31%32%37.0.0.1/hook"));  // percent
  TEST_ASSERT_FALSE(IsLocalUrl("http://0x7f.0.0.1/hook"));       // hex
  TEST_ASSERT_FALSE(IsLocalUrl("http://2130706433/hook"));       // inteiro
  TEST_ASSERT_FALSE(IsLocalUrl("http://0177.0.0.1/hook"));       // octal
  TEST_ASSERT_FALSE(IsLocalUrl("http://[::1]/hook"));            // IPv6: fail-closed
  TEST_ASSERT_FALSE(IsLocalUrl("http://localhost./hook"));       // ponto final
  TEST_ASSERT_FALSE(IsLocalUrl("http://foo_bar.local/hook"));    // underscore
  TEST_ASSERT_FALSE(IsLocalUrl("http://0.0.0.0/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://100.64.0.1/hook"));       // CGNAT
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.0.1:80:80/hook"));
  TEST_ASSERT_FALSE(IsLocalUrl("http://192.168.0.1%09@evil.example/"));
  TEST_ASSERT_FALSE(IsLocalUrl("http:\\192.168.0.1\\hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("http://LOCALHOST:1880/hook"));
  TEST_ASSERT_TRUE(IsLocalUrl("https://Casa.Local/hook"));
}

static bool Parse(const char* payload, MqttCommand* cmd) {
  return ParseMqttCommand(payload, std::strlen(payload), cmd);
}

void test_mqtt_comandos_validos() {
  MqttCommand cmd;
  TEST_ASSERT_TRUE(Parse("{\"action\":\"fechar\"}", &cmd));
  TEST_ASSERT_EQUAL(static_cast<int>(MqttAction::kClose), static_cast<int>(cmd.action));
  TEST_ASSERT_TRUE(Parse("{\"action\":\"abrir\",\"confirm\":true}", &cmd));
  TEST_ASSERT_EQUAL(static_cast<int>(MqttAction::kOpen), static_cast<int>(cmd.action));
  TEST_ASSERT_TRUE(cmd.confirm);
  // Bypass funciona (antes: strtol sobre ":60}" dava 0).
  TEST_ASSERT_TRUE(Parse("{\"action\":\"bypass\",\"minutes\":60}", &cmd));
  TEST_ASSERT_EQUAL(static_cast<int>(MqttAction::kBypass), static_cast<int>(cmd.action));
  TEST_ASSERT_EQUAL(60, cmd.minutes);
  TEST_ASSERT_TRUE(Parse("{ \"action\" : \"ausencia\" , \"on\" : true }", &cmd));
  TEST_ASSERT_EQUAL(static_cast<int>(MqttAction::kAbsence), static_cast<int>(cmd.action));
  TEST_ASSERT_TRUE(cmd.on);
  TEST_ASSERT_TRUE(Parse("{\"minutes\":240,\"action\":\"bypass\"}", &cmd));
  TEST_ASSERT_EQUAL(240, cmd.minutes);
}

void test_mqtt_recusa_substring_e_forjado() {
  MqttCommand cmd;
  // "abrir"/"confirm" em campo qualquer não reabre:
  TEST_ASSERT_FALSE(Parse("{\"nota\":\"abrir\",\"confirm\":true}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"fechar\",\"nota\":\"abrir\",\"confirm\":true}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"abrir\"}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"abrir\",\"confirm\":false}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"abrir\",\"confirm\":\"true\"}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"abrir\",\"confirm\":true,\"confirm\":true}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"explodir\"}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"fechar\"}lixo", &cmd));
  TEST_ASSERT_FALSE(Parse("abrir confirm true", &cmd));
  TEST_ASSERT_FALSE(Parse("{}", &cmd));
  TEST_ASSERT_FALSE(Parse("", &cmd));
}

void test_mqtt_bypass_e_ausencia_estritos() {
  MqttCommand cmd;
  TEST_ASSERT_FALSE(Parse("{\"action\":\"bypass\",\"minutes\":0}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"bypass\",\"minutes\":241}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"bypass\",\"minutes\":60.5}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"bypass\",\"minutes\":\"60\"}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"bypass\"}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"ausencia\",\"on\":\"true\"}", &cmd));
  TEST_ASSERT_FALSE(Parse("{\"action\":\"ausencia\"}", &cmd));
}

void test_host_local_broker_bancada() {
  // Broker da bancada MQTT: só host local estrito (ESP-09).
  TEST_ASSERT_TRUE(IsLocalHost("192.168.0.100"));
  TEST_ASSERT_TRUE(IsLocalHost("10.0.0.5"));
  TEST_ASSERT_TRUE(IsLocalHost("172.16.0.1"));
  TEST_ASSERT_TRUE(IsLocalHost("127.0.0.1"));
  TEST_ASSERT_TRUE(IsLocalHost("localhost"));
  TEST_ASSERT_TRUE(IsLocalHost("broker.local"));
  TEST_ASSERT_FALSE(IsLocalHost("8.8.8.8"));
  TEST_ASSERT_FALSE(IsLocalHost("172.32.0.1"));
  TEST_ASSERT_FALSE(IsLocalHost("192.168.evil.example"));
  TEST_ASSERT_FALSE(IsLocalHost("localhost.evil.example"));
  TEST_ASSERT_FALSE(IsLocalHost("broker.example.com"));
  TEST_ASSERT_FALSE(IsLocalHost(""));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_url_local_aceita_rede_da_casa);
  RUN_TEST(test_url_local_recusa_contornos);
  RUN_TEST(test_mqtt_comandos_validos);
  RUN_TEST(test_mqtt_recusa_substring_e_forjado);
  RUN_TEST(test_mqtt_bypass_e_ausencia_estritos);
  RUN_TEST(test_host_local_broker_bancada);
  return UNITY_END();
}

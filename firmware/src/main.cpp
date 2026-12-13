// vazamento-zero — firmware ESP32.
//
// Sensor de fluxo YF-S201 no registro geral + válvula solenoide
// NORMALMENTE FECHADA: detecta vazamento pelo comportamento do fluxo
// (rompimento, fluxo contínuo, ausência, microvazamento noturno,
// gotejamento), fecha a água automaticamente nos casos graves e alerta
// por buzzer/LED local + MQTT + webhook local.
//
// SEGURANÇA (ler antes de ligar — docs/fiacao.md):
// - A decisão é LOCAL: sem Wi-Fi/MQTT a detecção e o corte funcionam.
// - Fail-safe: válvula normalmente fechada — sem energia, fecha por
//   mola. O pino do MOSFET nasce em LOW (fechada) e só abre após o
//   autoteste do boot. Reabertura após corte exige botão físico
//   pressionado por 3 s (confirmação) ou comando MQTT com confirm.
// - Água e eletricidade: válvula 12 V DC (nunca 127/220 V na tubulação),
//   fonte isolada, ESP32 longe de respingo, caixa IP65. Instalação
//   hidráulica é trabalho de encanador — isto não o substitui, nem
//   substitui seguro residencial.
// - Nenhuma credencial no código: secrets.h (nunca commitado).
// - Comando MQTT de abrir sem "confirm":true é recusado.
// - Webhook só para endereço local (192.168/10/172.16-31/localhost).
//
// Pinos (docs/fiacao.md):
//   YF-S201 sinal -> GPIO 34 | MOSFET da válvula -> GPIO 26
//   Buzzer -> GPIO 25 | LED verde -> GPIO 2 | LED vermelho -> GPIO 4
//   Botão reabrir/confirmar -> GPIO 0 (pressionar 3 s)
#include <Arduino.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClient.h>

#include <cstdio>
#include <cstring>

#include "flow.h"
#include "leak.h"
#include "valve.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define MQTT_BROKER "192.168.0.100"
#define MQTT_PORT 1883
#define MQTT_USER ""
#define MQTT_PASSWORD ""
#define ALERT_WEBHOOK_URL ""
#define DEVICE_NAME "casa"
#endif

using namespace vazamentozero;

static constexpr uint8_t kPinFlow = 34;
static constexpr uint8_t kPinValveMosfet = 26;
static constexpr uint8_t kPinBuzzer = 25;
static constexpr uint8_t kPinLedGreen = 2;
static constexpr uint8_t kPinLedRed = 4;
static constexpr uint8_t kPinButton = 0;

static constexpr const char* kTopicTelemetry = "vazamento-zero/telemetria";
static constexpr const char* kTopicAlert = "vazamento-zero/alerta";
static constexpr const char* kTopicCommand = "vazamento-zero/comando";
static constexpr unsigned long kTelemetryIntervalMs = 60UL * 1000UL;
static constexpr unsigned long kBuzzerRepeatMs = 30000UL;
static constexpr unsigned long kButtonConfirmMs = 3000UL;

static WiFiClient wifi_client;
static PubSubClient mqtt_client(wifi_client);
static FlowMeter meter;
static LeakDetector detector;
static ValveController valve;
static volatile uint32_t pulse_count_isr = 0;
static unsigned long last_telemetry_ms = 0;
static unsigned long last_buzzer_ms = 0;
static unsigned long last_second_ms = 0;
static unsigned long button_since_ms = 0;
static bool button_was_down = false;

static void IRAM_ATTR OnFlowPulse() { pulse_count_isr++; }

static const char* LeakName(LeakState s) {
  switch (s) {
    case LeakState::kBurst: return "rompimento";
    case LeakState::kContinuous: return "fluxo_continuo";
    case LeakState::kAbsence: return "ausencia";
    case LeakState::kNightMicro: return "microvazamento_noturno";
    case LeakState::kDrip: return "gotejamento";
    default: return "ok";
  }
}

static const char* ValveName(ValveState s) {
  switch (s) {
    case ValveState::kOpen: return "aberta";
    case ValveState::kClosedCut: return "fechada_corte";
    case ValveState::kClosedManual: return "fechada_manual";
    default: return "sem_energia";
  }
}

// Aplica o estado da válvula no MOSFET. Normalmente fechada:
// energizar (HIGH) abre; qualquer outro estado mantém LOW (fechada).
static void ApplyValve() {
  digitalWrite(kPinValveMosfet, valve.energized() ? HIGH : LOW);
  const bool ok = valve.is_open() && detector.state() == LeakState::kOk;
  digitalWrite(kPinLedGreen, ok ? HIGH : LOW);
  digitalWrite(kPinLedRed, ok ? LOW : HIGH);
}

static void Beep(uint16_t freq_hz, uint16_t ms) {
  tone(kPinBuzzer, freq_hz, ms);
  delay(ms + 80);
}

static void BuzzerPattern(LeakState state) {
  switch (state) {
    case LeakState::kBurst:
    case LeakState::kContinuous:
    case LeakState::kAbsence:
      Beep(660, 180);
      Beep(660, 180);
      Beep(660, 180);
      break;
    case LeakState::kNightMicro:
    case LeakState::kDrip:
      Beep(520, 180);
      Beep(520, 180);
      break;
    default:
      break;
  }
}

// Webhook só local: recusa URL pública (anti-SSRF / vazamento de dado).
static bool IsLocalUrl(const char* url) {
  const char* host = std::strstr(url, "://");
  if (host == nullptr) return false;
  host += 3;
  return std::strncmp(host, "192.168.", 8) == 0 || std::strncmp(host, "10.", 3) == 0 ||
         std::strncmp(host, "172.16.", 7) == 0 || std::strncmp(host, "172.17.", 7) == 0 ||
         std::strncmp(host, "172.18.", 7) == 0 || std::strncmp(host, "172.19.", 7) == 0 ||
         std::strncmp(host, "172.2", 5) == 0 || std::strncmp(host, "172.30.", 7) == 0 ||
         std::strncmp(host, "172.31.", 7) == 0 || std::strncmp(host, "localhost", 9) == 0 ||
         std::strncmp(host, "127.", 4) == 0;
}

static void PublishTelemetry() {
  if (!mqtt_client.connected()) return;
  char payload[224];
  std::snprintf(payload, sizeof(payload),
                "{\"deviceId\":\"%s\",\"flowLMin\":%.2f,\"totalLiters\":%.1f,"
                "\"leak\":\"%s\",\"valve\":\"%s\",\"ts\":%lu}",
                DEVICE_NAME, meter.FlowRateLMin(millis()), meter.total_liters(),
                LeakName(detector.state()), ValveName(valve.state()),
                static_cast<unsigned long>(millis()));
  mqtt_client.publish(kTopicTelemetry, payload, true);
}

static void SendAlert(LeakState state, bool cut) {
  char message[256];
  std::snprintf(message, sizeof(message),
                "VAZAMENTO ZERO: %s (%.2f L/min, %.0f L acumulados). Valvula: %s.",
                LeakName(state), meter.FlowRateLMin(millis()), meter.total_liters(),
                ValveName(valve.state()));
  if (mqtt_client.connected()) {
    char payload[320];
    std::snprintf(payload, sizeof(payload),
                  "{\"evento\":\"vazamento\",\"estado\":\"%s\",\"corte\":%s,"
                  "\"mensagem\":\"%s\"}",
                  LeakName(state), cut ? "true" : "false", message);
    mqtt_client.publish(kTopicAlert, payload, true);
  }
  if (ALERT_WEBHOOK_URL[0] != '\0' && IsLocalUrl(ALERT_WEBHOOK_URL) &&
      WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.setTimeout(3000);
    if (http.begin(ALERT_WEBHOOK_URL)) {
      http.addHeader("Content-Type", "application/json");
      char body[320];
      std::snprintf(body, sizeof(body), "{\"text\":\"%s\"}", message);
      (void)http.POST(reinterpret_cast<uint8_t*>(body), std::strlen(body));
      http.end();
    }
  }
}

// Comandos MQTT (validação estrita — ver simulator/src/telemetry.ts):
// {"action":"fechar"} | {"action":"abrir","confirm":true} |
// {"action":"bypass","minutes":60} | {"action":"ausencia","on":true}
static void OnMqttMessage(char* /*topic*/, uint8_t* payload, unsigned int length) {
  if (length == 0 || length > 512) return;
  char buf[513];
  std::memcpy(buf, payload, length);
  buf[length] = '\0';
  const unsigned long now = millis();
  if (std::strstr(buf, "\"fechar\"") != nullptr) {
    if (valve.ManualClose(now)) ApplyValve();
  } else if (std::strstr(buf, "\"abrir\"") != nullptr) {
    // Sem confirmação explícita, recusa — mensagem forjada não reabre.
    const bool confirm = std::strstr(buf, "\"confirm\":true") != nullptr ||
                         std::strstr(buf, "\"confirm\": true") != nullptr;
    if (valve.Reopen(confirm, now)) ApplyValve();
  } else if (std::strstr(buf, "\"bypass\"") != nullptr) {
    const char* m = std::strstr(buf, "\"minutes\"");
    if (m != nullptr) {
      const long minutes = std::strtol(m + 9, nullptr, 10);
      if (minutes > 0 && minutes <= kMaxBypassMinutes) {
        valve.StartBypass(static_cast<uint16_t>(minutes), now);
      }
    }
  } else if (std::strstr(buf, "\"ausencia\"") != nullptr) {
    detector.SetAbsenceMode(std::strstr(buf, "\"on\":true") != nullptr ||
                            std::strstr(buf, "\"on\": true") != nullptr);
  }
}

static void ConnectWifi() {
  if (WIFI_SSID[0] == '\0' || WiFi.status() == WL_CONNECTED) return;
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  const unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(500);
  if (WiFi.status() == WL_CONNECTED) {
    // Hora real para a janela noturna (UTC-3, sem horário de verão).
    configTime(-3 * 3600, 0, "pool.ntp.org");
  }
}

static void ConnectMqtt() {
  if (MQTT_BROKER[0] == '\0' || mqtt_client.connected()) return;
  if (WiFi.status() != WL_CONNECTED) return;
  mqtt_client.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt_client.setCallback(OnMqttMessage);
  char client_id[32];
  std::snprintf(client_id, sizeof(client_id), "vazamento-zero-%06X",
                static_cast<unsigned int>(ESP.getEfuseMac() & 0xFFFFFF));
  if (mqtt_client.connect(client_id, MQTT_USER, MQTT_PASSWORD)) {
    mqtt_client.subscribe(kTopicCommand);
  }
}

static uint16_t MinuteOfDay() {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 0)) {
    return static_cast<uint16_t>(timeinfo.tm_hour * 60 + timeinfo.tm_min);
  }
  // Sem NTP: uptime (00:00 = boot) — a janela noturna fica aproximada.
  return static_cast<uint16_t>((millis() / 60000UL) % (24UL * 60UL));
}

void setup() {
  Serial.begin(115200);
  // Fail-safe no boot: válvula fechada até o autoteste passar.
  pinMode(kPinValveMosfet, OUTPUT);
  digitalWrite(kPinValveMosfet, LOW);
  pinMode(kPinFlow, INPUT_PULLUP);
  pinMode(kPinBuzzer, OUTPUT);
  pinMode(kPinLedGreen, OUTPUT);
  pinMode(kPinLedRed, OUTPUT);
  pinMode(kPinButton, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(kPinFlow), OnFlowPulse, RISING);
  ConnectWifi();
  ConnectMqtt();
  // Autoteste simples: configuração válida -> abre a válvula.
  if (ValidateLeakConfig(LeakConfig())) {
    ApplyValve();  // estado inicial ABERTA energiza a válvula
  } else {
    valve.ManualClose(millis());
    ApplyValve();
  }
}

void loop() {
  const unsigned long now = millis();

  // Botão físico: pressionar 3 s = confirmação para reabrir.
  const bool button_down = digitalRead(kPinButton) == LOW;
  if (button_down && !button_was_down) button_since_ms = now;
  if (button_down && now - button_since_ms >= kButtonConfirmMs) {
    if (valve.Reopen(true, now)) ApplyValve();
    button_since_ms = now;  // evita repetição enquanto segurado
  }
  button_was_down = button_down;

  if (now - last_second_ms >= 1000) {
    last_second_ms = now;
    uint32_t pulses;
    noInterrupts();
    pulses = pulse_count_isr;
    pulse_count_isr = 0;
    interrupts();
    meter.AddPulses(pulses, now, 1000);
    const float flow = meter.FlowRateLMin(now);
    if (detector.Feed(flow, MinuteOfDay(), now)) {
      const LeakState state = detector.state();
      const bool cut = valve.OnLeak(state, now);
      ApplyValve();
      if (state != LeakState::kOk) {
        BuzzerPattern(state);
        last_buzzer_ms = now;
        SendAlert(state, cut);
      }
    }
    if (valve.Tick(now)) ApplyValve();
    if (detector.state() != LeakState::kOk && now - last_buzzer_ms >= kBuzzerRepeatMs) {
      BuzzerPattern(detector.state());
      last_buzzer_ms = now;
    }
  }

  if (now - last_telemetry_ms >= kTelemetryIntervalMs) {
    last_telemetry_ms = now;
    ConnectWifi();
    ConnectMqtt();
    PublishTelemetry();
  }
  if (mqtt_client.connected()) mqtt_client.loop();
  delay(50);
}

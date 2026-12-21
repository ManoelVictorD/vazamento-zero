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
//   mola. O pino do MOSFET nasce em LOW (fechada) e a válvula NASCE
//   FECHADA a cada boot/reboot: corte por vazamento seguido de
//   oscilação de energia nunca reabre a água sobre o vazamento.
//   Reabrir exige botão físico por 3 s ou comando MQTT com confirm
//   (decisão da auditoria 13/12, sem persistência em NVS: na dúvida,
//   fechada até um humano conferir a casa).
// - Bypass que expira com vazamento em curso corta na expiração, e
//   reabrir com vazamento ainda ativo fecha de novo na hora: o estado
//   do detector é reavaliado a cada segundo, não só na transição.
// - Falha persistente do sensor alerta (buzzer/LED/log/MQTT) e fecha
//   a válvula: sensor em curto não vira "fluxo zero, tudo bem".
// - Água e eletricidade: válvula 12 V DC (nunca 127/220 V na tubulação),
//   fonte isolada, ESP32 longe de respingo, caixa IP65. Instalação
//   hidráulica é trabalho de encanador — isto não o substitui, nem
//   substitui seguro residencial.
// - Nenhuma credencial no código: secrets.h (nunca commitado).
// - MQTT no padrão seguro (ESP-09): TLS 8883 com CA + usuário/senha
//   por dispositivo, fail-closed sem CA/credencial — quem está na LAN
//   não fareja credencial nem publica comando de reabrir. Texto claro
//   1883 só na bancada local explícita, sem credencial e sem subscribe
//   de comando (a válvula nunca abre por bancada).
// - Comando MQTT é JSON estrito (guard.cpp); abrir sem
//   "confirm":true é recusado. Webhook só para endereço local
//   validado por parse de host (guard.cpp), sem seguir redirect.
// - Wi-Fi e buzzer não bloqueiam o loop; o elapsed de cada leitura é
//   o tempo real decorrido, então bloqueio de rede não vira pico
//   falso de vazão nem atrasa a detecção.
//
// Pinos (docs/fiacao.md):
//   YF-S201 sinal -> GPIO 34 | MOSFET da válvula -> GPIO 26
//   Buzzer -> GPIO 25 | LED verde -> GPIO 2 | LED vermelho -> GPIO 4
//   Botão reabrir/confirmar -> GPIO 0 (pressionar 3 s)
#include <Arduino.h>
#include <esp_task_wdt.h>
#include <Preferences.h>
#include "esp09_guard.h"
#include "esp09_ota.h"
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

#include <cstdio>
#include <cstring>

#include "flow.h"
#include "guard.h"
#include "leak.h"
#include "mqtt_guard.h"
#include "valve.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define MQTT_BROKER "192.168.0.100"
#define MQTT_PORT 8883
#define MQTT_USER ""
#define MQTT_PASSWORD ""
#define MQTT_USE_TLS 1
#define MQTT_CA_CERT ""
#define MQTT_BENCH_PLAINTEXT_LOCAL 0
#define ALERT_WEBHOOK_URL ""
#define WEBHOOK_CA_CERT ""
#define DEVICE_NAME "casa"
#endif
// secrets.h antigo: padrão SEGURO (TLS ligado); sem CA/credencial o
// MQTT é recusado e a proteção local continua.
#ifndef MQTT_USE_TLS
#define MQTT_USE_TLS 1
#endif
#ifndef MQTT_CA_CERT
#define MQTT_CA_CERT ""
#endif
#ifndef MQTT_BENCH_PLAINTEXT_LOCAL
#define MQTT_BENCH_PLAINTEXT_LOCAL 0
#endif
#ifndef WEBHOOK_CA_CERT
#define WEBHOOK_CA_CERT ""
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
static constexpr const char* kTopicStatus = "vazamento-zero/status";
// QoS declarado (A127, ESP-09): will e subscribe de comando em QoS 1
// (pelo menos uma vez); publish do PubSubClient é QoS 0 por limite da
// biblioteca, compensado pela telemetria periódica retida.
static constexpr uint8_t kMqttQosWill = 1;
static constexpr uint8_t kMqttQosSubscribe = 1;
static constexpr unsigned long kTelemetryIntervalMs = 60UL * 1000UL;
static constexpr unsigned long kBuzzerRepeatMs = 30000UL;
static constexpr unsigned long kButtonConfirmMs = 3000UL;
static constexpr unsigned long kWifiRetryMs = 60000UL;
static constexpr unsigned long kMqttRetryMs = 30000UL;
// Segundos seguidos de leitura impossível até fechar por falha do sensor.
static constexpr uint8_t kSensorFaultCloseStreak = 5;

static WiFiClient wifi_client;
static WiFiClientSecure wifi_client_secure;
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
static bool wifi_started = false;
static bool ntp_configured = false;
static unsigned long last_wifi_begin_ms = 0;
static unsigned long last_mqtt_attempt_ms = 0;
static bool mqtt_config_warned = false;
static uint8_t sensor_fault_streak = 0;
static bool sensor_fault_alerted = false;

// Buzzer não-bloqueante: padrão agendado, loop continua detectando.
static uint16_t buzzer_freq_hz = 0;
static uint8_t buzzer_beeps_left = 0;
static unsigned long buzzer_next_ms = 0;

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
  const bool ok = valve.is_open() && detector.state() == LeakState::kOk &&
                  meter.state() == MeterState::kNormal;
  digitalWrite(kPinLedGreen, ok ? HIGH : LOW);
  digitalWrite(kPinLedRed, ok ? LOW : HIGH);
}

static void StartBuzzer(uint16_t freq_hz, uint8_t beeps, unsigned long now) {
  buzzer_freq_hz = freq_hz;
  buzzer_beeps_left = beeps;
  buzzer_next_ms = now;
}

static void ProcessBuzzer(unsigned long now) {
  if (buzzer_beeps_left == 0 || now < buzzer_next_ms) return;
  tone(kPinBuzzer, buzzer_freq_hz, 180);
  buzzer_beeps_left--;
  buzzer_next_ms = now + 260;
}

static void BuzzerPattern(LeakState state, unsigned long now) {
  switch (state) {
    case LeakState::kBurst:
    case LeakState::kContinuous:
    case LeakState::kAbsence:
      StartBuzzer(660, 3, now);
      break;
    case LeakState::kNightMicro:
    case LeakState::kDrip:
      StartBuzzer(520, 2, now);
      break;
    default:
      break;
  }
}

static void PublishTelemetry() {
  if (!mqtt_client.connected()) return;
  char payload[256];
  std::snprintf(payload, sizeof(payload),
                "{\"deviceId\":\"%s\",\"flowLMin\":%.2f,\"totalLiters\":%.1f,"
                "\"leak\":\"%s\",\"valve\":\"%s\",\"sensor\":\"%s\",\"ts\":%lu}",
                DEVICE_NAME, meter.FlowRateLMin(millis()), meter.total_liters(),
                LeakName(detector.state()), ValveName(valve.state()),
                meter.state() == MeterState::kFault ? "falha" : "ok",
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
    http.setTimeout(1000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    bool begun = false;
    WiFiClientSecure secure;
    if (std::strncmp(ALERT_WEBHOOK_URL, "https://", 8) == 0) {
      // HTTPS local só com CA configurada — nunca setInsecure().
      if (WEBHOOK_CA_CERT[0] == '\0') {
        Serial.println("webhook https sem WEBHOOK_CA_CERT: recusado");
        return;
      }
      secure.setCACert(WEBHOOK_CA_CERT);
      begun = http.begin(secure, ALERT_WEBHOOK_URL);
    } else {
      begun = http.begin(ALERT_WEBHOOK_URL);
    }
    if (begun) {
      http.addHeader("Content-Type", "application/json");
      char body[320];
      std::snprintf(body, sizeof(body), "{\"text\":\"%s\"}", message);
      (void)http.POST(reinterpret_cast<uint8_t*>(body), std::strlen(body));
      http.end();
    }
  }
}

static void SendSensorFaultAlert() {
  Serial.println("FALHA DO SENSOR DE FLUXO: leitura impossivel; confira fiacao/sensor");
  if (mqtt_client.connected()) {
    mqtt_client.publish(
        kTopicAlert,
        "{\"evento\":\"falha_sensor\",\"mensagem\":\"Sensor de fluxo em falha: "
        "leitura impossivel. Valvula fechada por seguranca se persistir.\"}",
        true);
  }
}

// Reavalia o estado atual do detector (não só transições): bypass que
// expira com vazamento em curso e reabertura com vazamento ativo
// cortam aqui. true se fechou agora (já alertou).
static bool EvaluateLeak(unsigned long now) {
  if (!valve.OnLeak(detector.state(), now)) return false;
  ApplyValve();
  BuzzerPattern(detector.state(), now);
  last_buzzer_ms = now;
  SendAlert(detector.state(), true);
  return true;
}

static void ReopenConfirmed(unsigned long now) {
  if (valve.Reopen(true, now)) {
    ApplyValve();
    Serial.println("valvula reaberta com confirmacao");
    EvaluateLeak(now);  // vazamento ainda ativo fecha de novo na hora
  }
}

// Comandos MQTT: JSON estrito (guard.cpp, espelha telemetry.ts).
// {"action":"fechar"} | {"action":"abrir","confirm":true} |
// {"action":"bypass","minutes":60} | {"action":"ausencia","on":true}
static void OnMqttMessage(char* /*topic*/, uint8_t* payload, unsigned int length) {
  MqttCommand cmd;
  if (!ParseMqttCommand(reinterpret_cast<const char*>(payload), length, &cmd)) {
    Serial.println("comando MQTT recusado (formato invalido)");
    return;
  }
  const unsigned long now = millis();
  switch (cmd.action) {
    case MqttAction::kClose:
      if (valve.ManualClose(now)) ApplyValve();
      break;
    case MqttAction::kOpen:
      ReopenConfirmed(now);
      break;
    case MqttAction::kBypass:
      if (valve.StartBypass(cmd.minutes, now)) {
        Serial.println("bypass temporario iniciado via MQTT");
      }
      break;
    case MqttAction::kAbsence:
      detector.SetAbsenceMode(cmd.on);
      break;
    default:
      break;
  }
}

// Wi-Fi não-bloqueante: begin uma vez, reconecta a cada 60 s se cair.
// A detecção local nunca espera a rede.
static void PollWifi(unsigned long now) {
  if (WIFI_SSID[0] == '\0') return;
  if (WiFi.status() == WL_CONNECTED) {
    if (!ntp_configured) {
      // Hora real para a janela noturna (UTC-3, sem horário de verão).
      configTime(-3 * 3600, 0, "pool.ntp.org");
      ntp_configured = true;
    }
    return;
  }
  ntp_configured = false;
  if (!wifi_started || now - last_wifi_begin_ms >= kWifiRetryMs) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    wifi_started = true;
    last_wifi_begin_ms = now;
  }
}

static void PollMqtt(unsigned long now) {
  if (MQTT_BROKER[0] == '\0' || mqtt_client.connected()) return;
  if (WiFi.status() != WL_CONNECTED) return;
  if (now - last_mqtt_attempt_ms < kMqttRetryMs && last_mqtt_attempt_ms != 0) return;
  last_mqtt_attempt_ms = now;
  // Padrão seguro (ESP-09): TLS 8883 com CA + credencial, fail-closed.
  // Bancada em claro explícita: broker local, sem credencial e SEM
  // subscribe de comando — reabrir a válvula exige TLS autenticado.
  const MqttTransport transport = MqttTransportDecision(
      MQTT_USE_TLS != 0, MQTT_BENCH_PLAINTEXT_LOCAL != 0,
      MQTT_CA_CERT[0] != '\0', MQTT_USER[0] != '\0',
      MQTT_PASSWORD[0] != '\0', IsLocalHost(MQTT_BROKER), MQTT_PORT);
  if (transport == MqttTransport::kRefused) {
    if (!mqtt_config_warned) {
      Serial.println("MQTT recusado: padrao seguro e TLS 8883 com MQTT_CA_CERT e usuario/senha (protecao local segue)");
      mqtt_config_warned = true;
    }
    return;
  }
  mqtt_client.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt_client.setCallback(OnMqttMessage);
  mqtt_client.setSocketTimeout(2);
  char client_id[32];
  std::snprintf(client_id, sizeof(client_id), "vazamento-zero-%06X",
                static_cast<unsigned int>(ESP.getEfuseMac() & 0xFFFFFF));
  // LWT (A127, ESP-09): queda do aparelho vira "offline" retido no
  // broker; ao conectar, "online" retido substitui.
  const bool connected =
      transport == MqttTransport::kTls
          ? mqtt_client.connect(client_id, MQTT_USER, MQTT_PASSWORD,
                                kTopicStatus, kMqttQosWill, true, "offline")
          : mqtt_client.connect(client_id, kTopicStatus, kMqttQosWill,
                                true, "offline");  // bancada: sem credencial
  if (connected) {
    mqtt_client.publish(kTopicStatus, "online", true);
    if (MqttCommandAllowed(transport)) {
      mqtt_client.subscribe(kTopicCommand, kMqttQosSubscribe);
    } else {
      Serial.println("BANCADA MQTT em texto claro: sem comando (valvula nao abre por bancada)");
    }
    Serial.println("MQTT conectado");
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

// ESP-09 (2026-12-21): sequencia monotonica de versao persistida em
// NVS (anti-rollback). Downgrade detectado na partida fica registrado
// e sinalizado; a recusa na instalacao exige OTA assinado A/B e
// secure boot em hardware, aberto nomeado em docs/ESPECIALISTAS.md.
// O alerta local nunca e desligado por isto: aparelho de seguranca
// mudo e pior que aparelho em versao antiga sinalizada.
static constexpr uint32_t kFirmwareSeqEsp09 = 2;
static bool g_downgrade_detectado_esp09 = false;
static uint8_t g_medicao_esp09[32] = {};
static void VerificarAntiRollbackEsp09() {
  Preferences prefs_esp09;
  prefs_esp09.begin("esp09", false);
  const uint32_t persistida = prefs_esp09.getUInt("fw_seq", 0);
  if (vazamentozero::DecidirVersao(kFirmwareSeqEsp09, persistida) ==
      vazamentozero::DecisaoVersao::kDowngradeRecusado) {
    g_downgrade_detectado_esp09 = true;
    Serial.println("ESP-09: downgrade recusado, sequencia persistida maior");
  }
  // A sequencia persistida so avanca na confirmacao de saude da
  // imagem (Esp09OtaSaudeTick no loop): imagem nova que nao
  // confirma retorna a anterior sem virar downgrade.
  prefs_esp09.end();
  Serial.printf("ESP-09: sequencia %u, downgrade detectado: %s\n",
                static_cast<unsigned>(kFirmwareSeqEsp09),
                g_downgrade_detectado_esp09 ? "sim" : "nao");
  char particao_esp09[17] = "desconhecida";
  uint8_t hash_imagem_esp09[32] = {};
  vazamentozero::ota_aparelho::ParticaoAtiva(particao_esp09, sizeof(particao_esp09));
  vazamentozero::ota_aparelho::HashImagemAtiva(hash_imagem_esp09);
  vazamentozero::MedirFirmwareCompleta("vazamento-zero", kFirmwareSeqEsp09, "producao",
                              particao_esp09, hash_imagem_esp09,
                              g_medicao_esp09);
  Serial.printf("ESP-09: medicao %02x%02x%02x%02x\n", g_medicao_esp09[0],
                g_medicao_esp09[1], g_medicao_esp09[2], g_medicao_esp09[3]);
}

void setup() {
  // Watchdog de tarefa (ESP-09): loop travado por mais de 30 s
  // reinicia o aparelho em vez de congelar o alerta local.
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t wdt_cfg_esp09 = {.timeout_ms = 30000,
                                         .idle_core_mask = 0,
                                         .trigger_panic = true};
  esp_task_wdt_init(&wdt_cfg_esp09);
#else
  esp_task_wdt_init(30, true);
#endif
  esp_task_wdt_add(nullptr);
  VerificarAntiRollbackEsp09();
  Serial.begin(115200);
  // Fail-safe no boot: válvula fechada até confirmação humana.
  pinMode(kPinValveMosfet, OUTPUT);
  digitalWrite(kPinValveMosfet, LOW);
  pinMode(kPinFlow, INPUT_PULLUP);
  pinMode(kPinBuzzer, OUTPUT);
  pinMode(kPinLedGreen, OUTPUT);
  pinMode(kPinLedRed, OUTPUT);
  pinMode(kPinButton, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(kPinFlow), OnFlowPulse, RISING);
  if (MQTT_USE_TLS && !MQTT_BENCH_PLAINTEXT_LOCAL) {
    wifi_client_secure.setCACert(MQTT_CA_CERT);
    wifi_client_secure.setHandshakeTimeout(5);
    mqtt_client.setClient(wifi_client_secure);
  }
  last_second_ms = millis();
  PollWifi(millis());
  // Nasce FECHADA_MANUAL (valve.h): reboot nunca reabre sozinho,
  // mesmo com a configuração válida. Botão 3 s ou MQTT confirm abre.
  ApplyValve();
  if (!ValidateLeakConfig(LeakConfig())) {
    Serial.println("configuracao do detector invalida: valvula permanece fechada");
  }
  Serial.println("boot: valvula FECHADA; confira a casa e confirme (botao 3 s) para abrir");
  StartBuzzer(520, 2, millis());
}

void loop() {
  vazamentozero::ota_aparelho::Esp09OtaSaudeTick(kFirmwareSeqEsp09);
  esp_task_wdt_reset();
  const unsigned long now = millis();
  ProcessBuzzer(now);

  // Botão físico: pressionar 3 s = confirmação para reabrir.
  const bool button_down = digitalRead(kPinButton) == LOW;
  if (button_down && !button_was_down) button_since_ms = now;
  if (button_down && now - button_since_ms >= kButtonConfirmMs) {
    ReopenConfirmed(now);
    button_since_ms = now;  // evita repetição enquanto segurado
  }
  button_was_down = button_down;

  if (now - last_second_ms >= 1000) {
    // Elapsed REAL: pulsos contados durante bloqueio de rede/buzzer
    // são divididos pelo tempo de verdade, sem pico falso.
    const unsigned long elapsed_ms = now - last_second_ms;
    last_second_ms = now;
    uint32_t pulses;
    noInterrupts();
    pulses = pulse_count_isr;
    pulse_count_isr = 0;
    interrupts();
    const bool accepted = meter.AddPulses(
        pulses, now, static_cast<uint32_t>(elapsed_ms > 60000 ? 60000 : elapsed_ms));
    if (!accepted && meter.state() == MeterState::kFault) {
      // Falha de sensor nunca é silenciosa nem fail-open.
      if (sensor_fault_streak < 255) sensor_fault_streak++;
      if (!sensor_fault_alerted) {
        sensor_fault_alerted = true;
        StartBuzzer(440, 3, now);
        last_buzzer_ms = now;
        SendSensorFaultAlert();
      }
      if (sensor_fault_streak >= kSensorFaultCloseStreak && valve.SensorFaultClose(now)) {
        Serial.println("falha persistente do sensor: valvula fechada por seguranca");
        ApplyValve();
      }
    } else {
      sensor_fault_streak = 0;
      if (meter.state() == MeterState::kNormal) sensor_fault_alerted = false;
    }
    const float flow = meter.FlowRateLMin(now);
    const bool changed = detector.Feed(flow, MinuteOfDay(), now);
    if (valve.Tick(now)) {
      Serial.println("bypass expirou; corte automatico reativado");
      ApplyValve();
    }
    const bool cut = EvaluateLeak(now);
    if (changed && detector.state() != LeakState::kOk && !cut) {
      ApplyValve();
      BuzzerPattern(detector.state(), now);
      last_buzzer_ms = now;
      SendAlert(detector.state(), false);
    }
    if (detector.state() != LeakState::kOk && now - last_buzzer_ms >= kBuzzerRepeatMs) {
      BuzzerPattern(detector.state(), now);
      last_buzzer_ms = now;
    }
    if (meter.state() == MeterState::kFault && now - last_buzzer_ms >= kBuzzerRepeatMs) {
      StartBuzzer(440, 3, now);
      last_buzzer_ms = now;
      ApplyValve();
    }
  }

  PollWifi(now);
  PollMqtt(now);
  if (now - last_telemetry_ms >= kTelemetryIntervalMs) {
    last_telemetry_ms = now;
    PublishTelemetry();
  }
  if (mqtt_client.connected()) mqtt_client.loop();
  delay(50);
}

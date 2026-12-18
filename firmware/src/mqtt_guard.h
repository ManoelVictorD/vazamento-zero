// vazamento-zero — transporte MQTT seguro do firmware (lógica pura, sem Arduino.h).
//
// Padrão seguro (ESP-09, 18/12/2026): MQTT só com TLS na porta 8883, CA
// fixada e credencial por dispositivo — fail-closed sem CA ou sem
// credencial (nunca setInsecure, nunca anônimo). Texto claro na 1883 só
// na bancada local explícita (MQTT_BENCH_PLAINTEXT_LOCAL=1), broker na
// LAN, sem credencial real e sem comando: modo de teste inseguro, nunca
// instalação. Decisão pura testada no alvo native (Unity).
#pragma once

namespace vazamentozero {

enum class MqttTransport { kRefused, kTls, kBenchPlaintext };

inline MqttTransport MqttTransportDecision(bool use_tls,
                                           bool bench_plaintext_local,
                                           bool ca_configured, bool has_user,
                                           bool has_password,
                                           bool broker_is_local, int port) {
  if (use_tls && bench_plaintext_local) return MqttTransport::kRefused;
  if (use_tls) {
    return (ca_configured && has_user && has_password && port == 8883)
               ? MqttTransport::kTls
               : MqttTransport::kRefused;
  }
  if (bench_plaintext_local) {
    return (broker_is_local && port == 1883 && !has_user && !has_password)
               ? MqttTransport::kBenchPlaintext
               : MqttTransport::kRefused;
  }
  return MqttTransport::kRefused;
}

// Comando MQTT só sobre TLS autenticado; na bancada em claro, nunca.
inline bool MqttCommandAllowed(MqttTransport transport) {
  return transport == MqttTransport::kTls;
}

}  // namespace vazamentozero

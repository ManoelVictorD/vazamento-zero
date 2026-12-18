// vazamento-zero — guardas de entrada externa (lógica pura, sem Arduino.h).
//
// Espelha simulator/src/telemetry.ts (auditoria 13/12: o firmware
// divergia do simulador validado):
// - IsLocalUrl faz parse de verdade do host (octetos validados,
//   userinfo recusado) — prefixo de string aceitava
//   URL-com-userinfo e http://172.200.1.1/.
// - ParseMqttCommand é JSON estrito: objeto único, só chaves
//   conhecidas sem duplicar, tipos exatos por ação — substring em
//   qualquer campo não reabre a válvula, e bypass funciona.
#pragma once

#include <cstddef>
#include <cstdint>

namespace vazamentozero {

// Webhook só local: http/https para localhost, *.local ou IP privado
// (10/8, 172.16/12, 192.168/16, 127/8). Recusa userinfo, host público,
// link-local (169.254/16 — metadados de nuvem) e porta inválida.
bool IsLocalUrl(const char* url);

// Host local (broker da bancada MQTT): localhost, *.local com rótulos
// válidos ou IPv4 privado/loopback estrito — mesmo critério do
// IsLocalUrl, sem esquema/porta. Nome público ou disfarçado reprova.
bool IsLocalHost(const char* host);

enum class MqttAction : uint8_t { kNone, kClose, kOpen, kBypass, kAbsence };

struct MqttCommand {
  MqttAction action = MqttAction::kNone;
  bool confirm = false;     // só kOpen, e só true é aceito
  uint16_t minutes = 0;     // só kBypass (1–240)
  bool on = false;          // só kAbsence
};

// {"action":"fechar"} | {"action":"abrir","confirm":true} |
// {"action":"bypass","minutes":60} | {"action":"ausencia","on":true}
// Qualquer desvio (chave extra/duplicada, tipo errado, lixo no fim,
// abrir sem confirm:true) retorna false sem tocar em `out`.
bool ParseMqttCommand(const char* payload, size_t length, MqttCommand* out);

}  // namespace vazamentozero

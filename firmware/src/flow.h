// vazamento-zero — medição de fluxo por pulsos (lógica pura, sem Arduino.h).
//
// Espelha o simulador TypeScript (simulator/src/flow.ts): os mesmos
// 450 pulsos/L do YF-S201, o mesmo teto físico de 30 L/min e a mesma
// regra de falha. Se um mudar, o outro tem que mudar junto — os testes
// dos dois lados cobrem as mesmas fronteiras.
#pragma once

#include <cstddef>
#include <cstdint>

namespace vazamentozero {

// Pulsos por litro do YF-S201 (7,5 pulsos/s por L/min × 60 s).
inline constexpr uint16_t kPulsesPerLiter = 450;
// Vazão máxima física do YF-S201 em L/min (acima disso é falha).
inline constexpr float kMaxFlowLMin = 30.0f;
// Janela da vazão instantânea em ms (últimos 10 s de pulsos).
inline constexpr uint32_t kFlowWindowMs = 10000;

// Converte pulsos em litros. Entrada inválida retorna 0.
float PulsesToLiters(uint32_t pulses);
// Vazão em L/min a partir de `pulses` contados durante `window_sec`.
float FlowRateLMin(uint32_t pulses, float window_sec);

enum class MeterState : uint8_t { kNormal, kFault };

// Medidor de uma unidade: acumula pulsos, totaliza litros e calcula a
// vazão instantânea numa janela deslizante de 10 s. `AddPulses` recebe a
// contagem do período (`elapsed_ms`, padrão 1 s, como a interrupção do
// firmware entrega) e devolve false quando a entrada é inválida ou
// fisicamente impossível — sem acumular e sem quebrar (fail-closed).
class FlowMeter {
 public:
  FlowMeter() = default;

  bool AddPulses(uint32_t pulses, uint32_t now_ms, uint32_t elapsed_ms = 1000);
  float total_liters() const { return static_cast<float>(total_pulses_) / kPulsesPerLiter; }
  float total_m3() const { return total_liters() / 1000.0f; }
  float FlowRateLMin(uint32_t now_ms);
  MeterState state() const { return state_; }
  void Reset();

 private:
  void PruneWindow(uint32_t now_ms);
  uint64_t total_pulses_ = 0;
  // Janela deslizante: até 16 lotes (16 s a 1 lote/s cobrem os 10 s).
  // Cada lote guarda o intervalo coberto ([at-elapsed, at]): a vazão
  // divide pelo tempo REAL coberto, sem underflow nos 10 s do boot
  // (auditoria 13/12) e com prorrateio do lote que cruza a borda.
  static constexpr size_t kWindowMax = 16;
  uint32_t window_at_[kWindowMax] = {};
  uint32_t window_pulses_[kWindowMax] = {};
  uint32_t window_elapsed_[kWindowMax] = {};
  size_t window_len_ = 0;
  MeterState state_ = MeterState::kNormal;
};

}  // namespace vazamentozero

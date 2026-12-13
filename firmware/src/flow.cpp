// vazamento-zero — medição de fluxo por pulsos (implementação).
#include "flow.h"

namespace vazamentozero {

float PulsesToLiters(uint32_t pulses) {
  return static_cast<float>(pulses) / static_cast<float>(kPulsesPerLiter);
}

float FlowRateLMin(uint32_t pulses, float window_sec) {
  if (window_sec <= 0.0f) return 0.0f;
  return PulsesToLiters(pulses) / (window_sec / 60.0f);
}

bool FlowMeter::AddPulses(uint32_t pulses, uint32_t now_ms, uint32_t elapsed_ms) {
  if (elapsed_ms == 0) return false;
  if (pulses == 0) {
    PruneWindow(now_ms);
    return true;
  }
  // Plausibilidade física sobre ESTE lote (ver simulator/src/flow.ts):
  // a janela deslizante oscila na borda e não serve para decidir falha.
  const float rate = vazamentozero::FlowRateLMin(pulses, static_cast<float>(elapsed_ms) / 1000.0f);
  if (rate > kMaxFlowLMin * 60.0f) {
    state_ = MeterState::kFault;
    return false;
  }
  if (rate > kMaxFlowLMin) {
    state_ = MeterState::kFault;
    return false;
  }
  if (window_len_ < kWindowMax) {
    window_at_[window_len_] = now_ms;
    window_pulses_[window_len_] = pulses;
    window_len_++;
  } else {
    // Janela cheia: descarta o lote mais antigo (nunca cresce sem teto).
    for (size_t i = 1; i < kWindowMax; i++) {
      window_at_[i - 1] = window_at_[i];
      window_pulses_[i - 1] = window_pulses_[i];
    }
    window_at_[kWindowMax - 1] = now_ms;
    window_pulses_[kWindowMax - 1] = pulses;
  }
  PruneWindow(now_ms);
  // Saturação: sem espaço no contador, não acumula (nunca estoura).
  if (total_pulses_ > UINT64_MAX - pulses) return false;
  total_pulses_ += pulses;
  if (state_ == MeterState::kFault) state_ = MeterState::kNormal;
  return true;
}

float FlowMeter::FlowRateLMin(uint32_t now_ms) {
  PruneWindow(now_ms);
  uint32_t pulses = 0;
  for (size_t i = 0; i < window_len_; i++) pulses += window_pulses_[i];
  return vazamentozero::FlowRateLMin(pulses, static_cast<float>(kFlowWindowMs) / 1000.0f);
}

void FlowMeter::Reset() {
  total_pulses_ = 0;
  window_len_ = 0;
  state_ = MeterState::kNormal;
}

void FlowMeter::PruneWindow(uint32_t now_ms) {
  const uint32_t cutoff = now_ms - kFlowWindowMs;
  size_t keep = 0;
  for (size_t i = 0; i < window_len_; i++) {
    if (window_at_[i] >= cutoff) {
      window_at_[keep] = window_at_[i];
      window_pulses_[keep] = window_pulses_[i];
      keep++;
    }
  }
  window_len_ = keep;
}

}  // namespace vazamentozero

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
  if (pulses > 0) {
    // Plausibilidade física sobre ESTE lote (ver simulator/src/flow.ts):
    // a janela deslizante oscila na borda e não serve para decidir falha.
    const float rate =
        vazamentozero::FlowRateLMin(pulses, static_cast<float>(elapsed_ms) / 1000.0f);
    if (rate > kMaxFlowLMin) {
      state_ = MeterState::kFault;
      return false;
    }
  }
  // Lote zero também entra: cobre tempo de silêncio e faz a vazão
  // antiga decair em vez de ficar congelada na janela.
  if (window_len_ < kWindowMax) {
    window_at_[window_len_] = now_ms;
    window_pulses_[window_len_] = pulses;
    window_elapsed_[window_len_] = elapsed_ms;
    window_len_++;
  } else {
    // Janela cheia: descarta o lote mais antigo (nunca cresce sem teto).
    for (size_t i = 1; i < kWindowMax; i++) {
      window_at_[i - 1] = window_at_[i];
      window_pulses_[i - 1] = window_pulses_[i];
      window_elapsed_[i - 1] = window_elapsed_[i];
    }
    window_at_[kWindowMax - 1] = now_ms;
    window_pulses_[kWindowMax - 1] = pulses;
    window_elapsed_[kWindowMax - 1] = elapsed_ms;
  }
  PruneWindow(now_ms);
  // Saturação: sem espaço no contador, não acumula (nunca estoura).
  if (total_pulses_ > UINT64_MAX - pulses) return false;
  total_pulses_ += pulses;
  if (pulses > 0 && state_ == MeterState::kFault) state_ = MeterState::kNormal;
  return true;
}

float FlowMeter::FlowRateLMin(uint32_t now_ms) {
  PruneWindow(now_ms);
  if (window_len_ == 0) return 0.0f;
  // Diferenças com sinal: seguras no boot (now < janela) e no wrap
  // do millis() de 32 bits (~49 dias).
  float pulses = 0.0f;
  int32_t covered_from_age = 0;  // idade (ms) do início coberto
  int32_t covered_to_age = static_cast<int32_t>(kFlowWindowMs);
  for (size_t i = 0; i < window_len_; i++) {
    const int32_t end_age = static_cast<int32_t>(now_ms - window_at_[i]);
    const int32_t start_age = end_age + static_cast<int32_t>(window_elapsed_[i]);
    // Sobreposição do lote [start_age, end_age] (idades) com a janela
    // [kFlowWindowMs, 0]: lote que cruza a borda entra prorrateado.
    const int32_t overlap_from = start_age < static_cast<int32_t>(kFlowWindowMs)
                                     ? start_age
                                     : static_cast<int32_t>(kFlowWindowMs);
    const int32_t overlap_to = end_age > 0 ? end_age : 0;
    if (overlap_from <= overlap_to) continue;
    pulses += static_cast<float>(window_pulses_[i]) *
              static_cast<float>(overlap_from - overlap_to) /
              static_cast<float>(window_elapsed_[i]);
    if (overlap_from > covered_from_age) covered_from_age = overlap_from;
    // Denominador até o fim do último lote: consultar no meio do
    // intervalo seguinte não derruba a vazão (o lote ainda não veio).
    if (overlap_to < covered_to_age) covered_to_age = overlap_to;
  }
  const int32_t covered_ms = covered_from_age - covered_to_age;
  if (covered_ms <= 0) return 0.0f;
  // Divide pelo tempo real coberto: 1 s após o boot já lê certo.
  return (pulses / static_cast<float>(kPulsesPerLiter)) /
         (static_cast<float>(covered_ms) / 60000.0f);
}

void FlowMeter::Reset() {
  total_pulses_ = 0;
  window_len_ = 0;
  state_ = MeterState::kNormal;
}

void FlowMeter::PruneWindow(uint32_t now_ms) {
  size_t keep = 0;
  for (size_t i = 0; i < window_len_; i++) {
    // Mantém o lote que ainda cruza a borda; idade com sinal evita o
    // underflow de `now_ms - kFlowWindowMs` nos primeiros 10 s.
    const int32_t age = static_cast<int32_t>(now_ms - window_at_[i]);
    if (age < static_cast<int32_t>(kFlowWindowMs)) {
      window_at_[keep] = window_at_[i];
      window_pulses_[keep] = window_pulses_[i];
      window_elapsed_[keep] = window_elapsed_[i];
      keep++;
    }
  }
  window_len_ = keep;
}

}  // namespace vazamentozero

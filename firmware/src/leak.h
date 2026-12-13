// vazamento-zero — detecção de vazamento (lógica pura, sem Arduino.h).
//
// Espelha o simulador TypeScript (simulator/src/leak.ts): rompimento
// (>= 12 L/min por 3 min), fluxo contínuo (>= 0,5 L/min por 30 min),
// ausência (qualquer fluxo >= 0,1 L/min por 5 min com modo viagem),
// microvazamento noturno (>= 0,08 L/min 02:00–05:00 por 20 min) e
// gotejamento (0,05 L/min por 2 h). Corte automático nos três
// primeiros; alerta nos dois últimos. Se um lado mudar, o outro muda.
#pragma once

#include <cstdint>

namespace vazamentozero {

enum class LeakState : uint8_t {
  kOk = 0,
  kBurst = 1,
  kContinuous = 2,
  kAbsence = 3,
  kNightMicro = 4,
  kDrip = 5,
};

struct LeakConfig {
  float min_flow_l_min = 0.5f;
  uint16_t continuous_minutes = 30;
  float drip_min_flow_l_min = 0.05f;
  uint16_t drip_minutes = 120;
  uint16_t night_start_min = 120;  // 02:00
  uint16_t night_end_min = 300;    // 05:00
  float night_min_flow_l_min = 0.08f;
  uint16_t night_minutes = 20;
  float burst_flow_l_min = 12.0f;
  uint16_t burst_minutes = 3;
  bool absence_mode = false;
  float absence_min_flow_l_min = 0.1f;
  uint16_t absence_minutes = 5;
};

bool ValidateLeakConfig(const LeakConfig& c);

// true quando o estado deve fechar a válvula (corte automático).
bool ShouldCut(LeakState state);

class LeakDetector {
 public:
  explicit LeakDetector(LeakConfig config = LeakConfig());

  // Retorna true se o estado mudou nesta chamada. Acumula em ms para
  // funcionar com feed de 1 s (firmware) ou de 1 min (testes).
  bool Feed(float flow_l_min, uint16_t minute_of_day, uint32_t now_ms);
  LeakState state() const { return state_; }
  uint32_t continuous_minutes() const { return continuous_ms_ / 60000; }
  void SetAbsenceMode(bool on);

 private:
  LeakConfig config_;
  LeakState state_ = LeakState::kOk;
  bool has_continuous_ = false;
  uint32_t continuous_ms_ = 0;
  bool has_night_ = false;
  uint32_t night_ms_ = 0;
  bool has_burst_ = false;
  uint32_t burst_ms_ = 0;
  bool has_absence_ = false;
  uint32_t absence_ms_ = 0;
  uint32_t last_feed_ms_ = 0;
  bool has_last_feed_ = false;
};

}  // namespace vazamentozero

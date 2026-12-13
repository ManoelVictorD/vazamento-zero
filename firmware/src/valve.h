// vazamento-zero — válvula solenoide normalmente fechada (fail-safe).
//
// Energizada = aberta; sem energia = fechada por mola. Corte por
// vazamento trava fechada: só reabre com confirmação manual após o
// resfriamento. Bypass temporário (máx. 4 h) suspende o corte e expira
// sozinho. NASCE FECHADA (boot/reboot exige confirmação — corte +
// oscilação de energia nunca reabre sobre o vazamento). Falha
// persistente do sensor também fecha (fail-closed).
// Espelha simulator/src/valve.ts.
#pragma once

#include <cstdint>

#include "leak.h"

namespace vazamentozero {

enum class ValveState : uint8_t {
  kOpen = 0,
  kClosedCut = 1,
  kClosedManual = 2,
  kNoPower = 3,
};

inline constexpr uint16_t kMaxBypassMinutes = 240;
inline constexpr uint32_t kReopenCooldownMs = 60000;

class ValveController {
 public:
  ValveController() = default;

  ValveState state() const { return state_; }
  bool is_open() const { return state_ == ValveState::kOpen; }
  // Normalmente fechada: energizada somente quando aberta.
  bool energized() const { return state_ == ValveState::kOpen; }
  bool BypassActive(uint32_t now_ms) const {
    return has_bypass_ && now_ms < bypass_until_ms_;
  }

  // Corte automático. true se fechou agora.
  bool OnLeak(LeakState leak, uint32_t now_ms);
  bool ManualClose(uint32_t now_ms);
  // Falha persistente do sensor: fecha, exige confirmação p/ reabrir.
  bool SensorFaultClose(uint32_t now_ms);
  // Reabertura exige confirmação manual + resfriamento após corte.
  bool Reopen(bool confirm, uint32_t now_ms);
  bool StartBypass(uint16_t minutes, uint32_t now_ms);
  // true quando um bypass expirou nesta chamada.
  bool Tick(uint32_t now_ms);
  bool PowerLoss(uint32_t now_ms);
  bool PowerRestored(uint32_t now_ms);

 private:
  ValveState state_ = ValveState::kClosedManual;  // boot exige confirmação
  uint32_t cut_at_ms_ = 0;
  bool has_bypass_ = false;
  uint32_t bypass_until_ms_ = 0;
};

}  // namespace vazamentozero

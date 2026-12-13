// vazamento-zero — válvula normalmente fechada (implementação).
#include "valve.h"

namespace vazamentozero {

bool ValveController::OnLeak(LeakState leak, uint32_t now_ms) {
  if (!ShouldCut(leak)) return false;
  if (state_ != ValveState::kOpen) return false;
  if (BypassActive(now_ms)) return false;
  state_ = ValveState::kClosedCut;
  cut_at_ms_ = now_ms;
  return true;
}

bool ValveController::ManualClose(uint32_t /*now_ms*/) {
  if (state_ != ValveState::kOpen) return false;
  has_bypass_ = false;
  state_ = ValveState::kClosedManual;
  return true;
}

bool ValveController::SensorFaultClose(uint32_t /*now_ms*/) {
  if (state_ != ValveState::kOpen) return false;
  has_bypass_ = false;
  state_ = ValveState::kClosedManual;
  return true;
}

bool ValveController::Reopen(bool confirm, uint32_t now_ms) {
  if (state_ == ValveState::kOpen) return false;
  if (!confirm) return false;
  if (state_ == ValveState::kClosedCut && now_ms - cut_at_ms_ < kReopenCooldownMs)
    return false;
  state_ = ValveState::kOpen;
  return true;
}

bool ValveController::StartBypass(uint16_t minutes, uint32_t now_ms) {
  if (minutes == 0 || minutes > kMaxBypassMinutes) return false;
  if (state_ != ValveState::kOpen) return false;
  has_bypass_ = true;
  bypass_until_ms_ = now_ms + static_cast<uint32_t>(minutes) * 60000U;
  return true;
}

bool ValveController::Tick(uint32_t now_ms) {
  if (has_bypass_ && now_ms >= bypass_until_ms_) {
    has_bypass_ = false;
    return true;
  }
  return false;
}

bool ValveController::PowerLoss(uint32_t /*now_ms*/) {
  if (state_ == ValveState::kNoPower) return false;
  has_bypass_ = false;
  state_ = ValveState::kNoPower;
  return true;
}

bool ValveController::PowerRestored(uint32_t /*now_ms*/) {
  if (state_ != ValveState::kNoPower) return false;
  // Não reabre sozinha: fechada até confirmação manual.
  state_ = ValveState::kClosedManual;
  return true;
}

}  // namespace vazamentozero

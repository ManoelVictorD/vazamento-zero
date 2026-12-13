// vazamento-zero — detecção de vazamento (implementação).
#include "leak.h"

namespace vazamentozero {

bool ValidateLeakConfig(const LeakConfig& c) {
  if (!(c.min_flow_l_min >= 0.01f && c.min_flow_l_min <= 30.0f)) return false;
  if (c.continuous_minutes < 1) return false;
  if (!(c.drip_min_flow_l_min >= 0.001f && c.drip_min_flow_l_min < c.min_flow_l_min))
    return false;
  if (c.drip_minutes < 1) return false;
  if (c.night_start_min >= 24 * 60) return false;
  if (c.night_end_min > 24 * 60 || c.night_end_min <= c.night_start_min) return false;
  if (!(c.night_min_flow_l_min >= 0.001f && c.night_min_flow_l_min <= 30.0f)) return false;
  if (c.night_minutes < 1) return false;
  if (!(c.burst_flow_l_min > c.min_flow_l_min && c.burst_flow_l_min <= 30.0f)) return false;
  if (c.burst_minutes < 1 || c.burst_minutes > 60) return false;
  if (!(c.absence_min_flow_l_min >= 0.001f && c.absence_min_flow_l_min <= 30.0f)) return false;
  if (c.absence_minutes < 1) return false;
  return true;
}

bool ShouldCut(LeakState state) {
  return state == LeakState::kBurst || state == LeakState::kContinuous ||
         state == LeakState::kAbsence;
}

LeakDetector::LeakDetector(LeakConfig config) : config_(config) {}

void LeakDetector::SetAbsenceMode(bool on) {
  config_.absence_mode = on;
  if (!on) {
    has_absence_ = false;
    absence_ms_ = 0;
  }
}

static void Track(bool active, uint32_t dt_ms, bool* has, uint32_t* acc_ms) {
  if (!active) {
    *has = false;
    *acc_ms = 0;
    return;
  }
  if (!*has) {
    *has = true;
    *acc_ms = 0;
  } else {
    const uint64_t next = static_cast<uint64_t>(*acc_ms) + dt_ms;
    *acc_ms = next > 10000ULL * 60000ULL ? 10000U * 60000U : static_cast<uint32_t>(next);
  }
}

bool LeakDetector::Feed(float flow_l_min, uint16_t minute_of_day, uint32_t now_ms) {
  // Fail-closed: vazão inválida é zero (NaN falha nas comparações).
  const float flow = (flow_l_min > 0.0f && flow_l_min < 1e6f) ? flow_l_min : 0.0f;
  const uint16_t minute = minute_of_day > 1439 ? 1439 : minute_of_day;
  uint32_t dt_ms = 0;
  if (has_last_feed_ && now_ms >= last_feed_ms_) dt_ms = now_ms - last_feed_ms_;
  if (dt_ms > 24U * 60U * 60000U) dt_ms = 24U * 60U * 60000U;
  last_feed_ms_ = now_ms;
  has_last_feed_ = true;

  Track(flow >= config_.drip_min_flow_l_min, dt_ms, &has_continuous_, &continuous_ms_);
  const bool in_night = minute >= config_.night_start_min && minute < config_.night_end_min;
  Track(in_night && flow >= config_.night_min_flow_l_min, dt_ms, &has_night_, &night_ms_);
  Track(flow >= config_.burst_flow_l_min, dt_ms, &has_burst_, &burst_ms_);
  Track(config_.absence_mode && flow >= config_.absence_min_flow_l_min, dt_ms, &has_absence_,
        &absence_ms_);

  LeakState next = LeakState::kOk;
  if (has_burst_ && burst_ms_ >= static_cast<uint32_t>(config_.burst_minutes) * 60000U) {
    next = LeakState::kBurst;
  } else if (has_absence_ &&
             absence_ms_ >= static_cast<uint32_t>(config_.absence_minutes) * 60000U) {
    next = LeakState::kAbsence;
  } else if (continuous_ms_ >= static_cast<uint32_t>(config_.continuous_minutes) * 60000U &&
             flow >= config_.min_flow_l_min) {
    next = LeakState::kContinuous;
  } else if (has_night_ && night_ms_ >= static_cast<uint32_t>(config_.night_minutes) * 60000U) {
    next = LeakState::kNightMicro;
  } else if (continuous_ms_ >= static_cast<uint32_t>(config_.drip_minutes) * 60000U &&
             flow >= config_.drip_min_flow_l_min) {
    next = LeakState::kDrip;
  }

  if (next != state_) {
    state_ = next;
    return true;
  }
  return false;
}

}  // namespace vazamentozero

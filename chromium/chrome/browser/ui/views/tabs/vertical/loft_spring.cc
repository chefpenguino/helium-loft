// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_spring.h"

#include <algorithm>
#include <cmath>

namespace loft {

namespace {

// What nobody can see anymore, if a value of 1 is a whole page or a layer that
// is opaque.
constexpr float kMinDistance = 0.0005f;

}  // namespace

void Spring::Stop(float value) {
  value_ = value;
  target_ = value;
  speed_ = 0.0f;
}

void Spring::MoveTo(float target, float rate) {
  target_ = target;
  rate_ = rate;
}

void Spring::SettleAt(float target, float rate) {
  MoveTo(target, rate);
  const float max_speed = rate * std::abs(target - value_);
  if (speed_ * (target - value_) > 0.0f) {
    speed_ = std::clamp(speed_, -max_speed, max_speed);
  }
}

void Spring::Step(base::TimeDelta time) {
  if (!is_moving()) {
    return;
  }

  // This is exact, so the movement is the same at any frame rate.
  const float seconds = time.InSecondsF();
  const float distance = value_ - target_;
  const float pull = speed_ + rate_ * distance;
  const float decay = std::exp(-rate_ * seconds);
  value_ = target_ + (distance + pull * seconds) * decay;
  speed_ = (speed_ - rate_ * pull * seconds) * decay;
  if (std::abs(value_ - target_) < kMinDistance &&
      std::abs(speed_) < kMinDistance * rate_) {
    Stop(target_);
  }
}

}  // namespace loft

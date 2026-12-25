// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SPRING_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SPRING_H_

#include "base/time/time.h"

namespace loft {

// Moves a value to a target like a spring that is damped just enough not to
// swing back. The speed never jumps, no matter when the target changes, so one
// movement can flow into the next.
class Spring {
 public:
  explicit Spring(float value) : value_(value), target_(value) {}

  float value() const { return value_; }
  float target() const { return target_; }
  bool is_moving() const { return value_ != target_; }

  // Goes to `value` right away and stays there.
  void Stop(float value);

  // Goes to `target`. After 4 / `rate` seconds, a tenth of the way is left.
  void MoveTo(float target, float rate);

  // Like above, for a target that is where the movement ends. It's never
  // passed, even if the value is going there faster than the spring would.
  void SettleAt(float target, float rate);

  void Step(base::TimeDelta time);

 private:
  float value_;
  float target_;
  // Per second.
  float speed_ = 0.0f;
  float rate_ = 1.0f;
};

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SPRING_H_

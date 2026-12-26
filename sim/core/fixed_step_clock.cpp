#include "sim/core/fixed_step_clock.hpp"

namespace sim {

FixedStepClock::FixedStepClock(double tick_seconds, int max_ticks_per_frame)
    : tick_seconds_(tick_seconds), max_ticks_per_frame_(max_ticks_per_frame) {}

int FixedStepClock::advance(double frame_seconds) {
  unused_seconds_ += frame_seconds;
  int ticks = 0;
  while (unused_seconds_ >= tick_seconds_) {
    if (ticks == max_ticks_per_frame_) {
      unused_seconds_ = 0.0;
      break;
    }
    unused_seconds_ -= tick_seconds_;
    ++ticks;
  }
  return ticks;
}

}  // namespace sim

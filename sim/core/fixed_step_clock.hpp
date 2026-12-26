#pragma once

namespace sim {

// Converts uneven frame times into a whole number of fixed simulation ticks.
class FixedStepClock {
 public:
  // Both arguments must be positive.
  FixedStepClock(double tick_seconds, int max_ticks_per_frame);

  // Returns how many ticks to run now. Leftover time carries over to the next call.
  //
  // After a long stall the backlog beyond `max_ticks_per_frame` is dropped, so the game slows down
  // briefly instead of falling further behind on every frame.
  int advance(double frame_seconds);

 private:
  double tick_seconds_;
  int max_ticks_per_frame_;
  double unused_seconds_ = 0.0;
};

}  // namespace sim

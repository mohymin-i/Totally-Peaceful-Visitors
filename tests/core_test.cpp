#include <catch2/catch_test_macros.hpp>

#include "sim/core/fixed_step_clock.hpp"
#include "sim/core/random.hpp"

TEST_CASE("random numbers match the published SplitMix64 sequence") {
  // Guards against accidental changes, which would silently alter every seeded battle.
  sim::Random random(1234567);
  CHECK(random.next() == 6457827717110365317ULL);
  CHECK(random.next() == 3203168211198807973ULL);
  CHECK(random.next() == 9817491932198370423ULL);
}

TEST_CASE("uniform values stay in range and spread evenly") {
  sim::Random random(1);
  constexpr int kSamples = 100000;
  double sum = 0.0;
  bool in_range = true;
  for (int i = 0; i < kSamples; ++i) {
    const double value = random.uniform(-2.0, 4.0);
    in_range = in_range && value >= -2.0 && value < 4.0;
    sum += value;
  }
  CHECK(in_range);
  const double mean = sum / kSamples;
  CHECK(mean > 0.95);
  CHECK(mean < 1.05);
}

TEST_CASE("the clock carries leftover time between frames") {
  sim::FixedStepClock clock(0.25, 10);
  CHECK(clock.advance(0.125) == 0);
  CHECK(clock.advance(0.125) == 1);
  CHECK(clock.advance(0.625) == 2);
  CHECK(clock.advance(0.125) == 1);
}

TEST_CASE("the clock drops the backlog after a long stall") {
  sim::FixedStepClock clock(0.25, 4);
  CHECK(clock.advance(100.0) == 4);
  CHECK(clock.advance(0.0) == 0);
  CHECK(clock.advance(0.25) == 1);
}

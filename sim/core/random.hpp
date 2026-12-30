#pragma once

#include <cstdint>

namespace sim {

// Seeded random generator (SplitMix64). Pass it in explicitly; never create a global one.
//
// The standard library's distributions may give different results on each platform, so this class
// provides its own. SplitMix64 is preferred over std::mt19937_64 because its whole state is one
// number, which makes it trivial to save.
class Random {
 public:
  explicit Random(std::uint64_t seed) : state_(seed) {}

  std::uint64_t next();

  // Continues the same sequence when passed to the constructor.
  std::uint64_t state() const { return state_; }

  // Uniform in [low, high).
  double uniform(double low, double high);

 private:
  std::uint64_t state_;
};

}  // namespace sim

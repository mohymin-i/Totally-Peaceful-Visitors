#pragma once

#include <array>
#include <cstddef>

namespace sim {

// What can wear down and fail on a ship besides its hull. Add new kinds at the end of both lists;
// damage, repairs, loading and the interface go through every one of them.
enum class Gauge { kEngines, kGuns, kReactor, kAir };
constexpr std::array kGauges{Gauge::kEngines, Gauge::kGuns, Gauge::kReactor, Gauge::kAir};

// One value for each gauge.
template <typename T>
struct PerGauge {
  std::array<T, kGauges.size()> values{};

  T& operator[](Gauge gauge) { return values[static_cast<std::size_t>(gauge)]; }
  const T& operator[](Gauge gauge) const { return values[static_cast<std::size_t>(gauge)]; }
};

// The name used in data files and shown to players.
const char* name(Gauge gauge);

}  // namespace sim

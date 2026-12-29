#pragma once

#include <array>
#include <cstddef>

namespace sim {

// What can wear down and fail on a ship besides its hull: first its machinery, then the people
// aboard. Damage, loading and the interface go through every one of them.
enum class Gauge { kEngines, kGuns, kReactor, kAir, kCrew, kDefenders, kMorale };
constexpr std::array kGauges{Gauge::kEngines, Gauge::kGuns,      Gauge::kReactor, Gauge::kAir,
                             Gauge::kCrew,    Gauge::kDefenders, Gauge::kMorale};
// What repair crews can work on. People recover in ways of their own.
constexpr std::array kMachinery{Gauge::kEngines, Gauge::kGuns, Gauge::kReactor, Gauge::kAir};
// What a hit can harm directly. Morale only suffers from the consequences.
constexpr std::array kHittable{Gauge::kEngines, Gauge::kGuns, Gauge::kReactor,
                               Gauge::kAir,     Gauge::kCrew, Gauge::kDefenders};

constexpr bool is_machinery(Gauge gauge) { return gauge <= Gauge::kAir; }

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

#pragma once

#include <cmath>

namespace sim {

struct Vec2 {
  double x = 0.0;
  double y = 0.0;
};

constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec2 operator*(Vec2 a, double scale) { return {a.x * scale, a.y * scale}; }

constexpr double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
// Positive when `b` lies counterclockwise from `a`.
constexpr double cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
constexpr Vec2 left_of(Vec2 a) { return {-a.y, a.x}; }

inline double length(Vec2 a) { return std::hypot(a.x, a.y); }

// Returns `fallback` for a zero vector, which has no direction.
inline Vec2 direction(Vec2 a, Vec2 fallback = {1.0, 0.0}) {
  const double size = length(a);
  return size > 0.0 ? a * (1.0 / size) : fallback;
}

inline Vec2 limited(Vec2 a, double max_length) {
  const double size = length(a);
  return size > max_length ? a * (max_length / size) : a;
}

inline double angle_of(Vec2 a) { return std::atan2(a.y, a.x); }

// Smallest signed turn from angle `from` to angle `to`, in radians.
inline double angle_difference(double from, double to) {
  constexpr double kTwoPi = 6.283185307179586;
  return std::remainder(to - from, kTwoPi);
}

}  // namespace sim

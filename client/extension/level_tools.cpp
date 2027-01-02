#include "client/extension/level_tools.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include "sim/fleet/flight.hpp"
#include "sim/fleet/points.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace client {
namespace {

using godot::Array;
using godot::D_METHOD;
using godot::Dictionary;
using godot::String;
using godot::Vector2;

constexpr int kOutlinePoints = 180;
// Ships that start closer to the boundary than this would soon be asked to turn back.
constexpr double kInsideShare = 0.9;
// In radii of a body. A comfortable height for a ship that has just been added.
constexpr double kRoomyOrbit = 3.0;

sim::Vec2 to_sim(Vector2 value) { return {value.x, value.y}; }
Vector2 to_godot(sim::Vec2 value) {
  return {static_cast<real_t>(value.x), static_cast<real_t>(value.y)};
}

std::vector<sim::Body> read_bodies(const Array& bodies) {
  std::vector<sim::Body> result;
  for (int64_t i = 0; i < bodies.size(); ++i) {
    const Dictionary body = bodies[i];
    const Array position = body["position"];
    result.push_back({{position[0], position[1]}, body["mu"], body["radius"],
                      body["jump_radius"]});
  }
  return result;
}

}  // namespace

String LevelTools::load(const String& data_dir) {
  try {
    data_dir_ = data_dir.utf8().get_data();
    rules_ = sim::load_rules(data_dir_);
    classes_ = sim::load_ship_classes(data_dir_);
  } catch (const std::exception& error) {
    return String::utf8(error.what());
  }
  return "";
}

Array LevelTools::list_classes() const {
  Array result;
  for (const sim::ShipClass& type : classes_) {
    Dictionary entry;
    entry["id"] = String::utf8(type.id.c_str());
    entry["length"] = type.length;
    entry["can_maneuver"] = type.max_acceleration > 0.0;
    entry["cruise_speed"] = type.cruise_speed;
    entry["points"] = sim::full_points(type, rules_.points);
    double reach = 0.0;
    for (const sim::Battery& battery : type.batteries) {
      reach = std::max(reach, battery.weapon.range);
    }
    entry["reach"] = reach;
    result.push_back(entry);
  }
  return result;
}

String LevelTools::check(const String& level) const {
  try {
    sim::read_level(data_dir_, level.utf8().get_data());
  } catch (const std::exception& error) {
    return String::utf8(error.what());
  }
  return "";
}

Dictionary LevelTools::describe_space(const Array& bodies) const {
  const auto known = read_bodies(bodies);
  godot::PackedVector2Array outline;
  godot::PackedFloat64Array safe_radii;
  if (!known.empty()) {
    for (const sim::Vec2 point : sim::boundary_outline(known, kOutlinePoints)) {
      outline.push_back(to_godot(point));
    }
  }
  for (const sim::Body& body : known) {
    safe_radii.push_back(body.radius * rules_.flight.safe_altitude);
  }
  Dictionary result;
  result["outline"] = outline;
  result["safe_radii"] = safe_radii;
  return result;
}

Vector2 LevelTools::find_place(const Array& bodies, Vector2 wanted) const {
  const auto known = read_bodies(bodies);
  if (known.empty()) return wanted;
  sim::Vec2 at = sim::pull_inside(known, to_sim(wanted), kInsideShare);
  for (const sim::Body& body : known) {
    const sim::Vec2 offset = at - body.position;
    const double distance = length(offset);
    // The middle of a body is as far from every side of it.
    const sim::Vec2 out = distance > 0.0 ? offset * (1.0 / distance) : sim::Vec2{-1.0, 0.0};
    if (distance < kRoomyOrbit * body.radius) at = body.position + out * (kRoomyOrbit * body.radius);
  }
  return to_godot(sim::safe_goal(at, known, rules_.flight));
}

int64_t LevelTools::strongest_body(const Array& bodies, Vector2 position) const {
  const auto known = read_bodies(bodies);
  return known.empty() ? -1
                       : static_cast<int64_t>(sim::strongest_body(known, to_sim(position)));
}

Vector2 LevelTools::orbit_velocity(const Array& bodies, Vector2 position, double turn) const {
  const auto known = read_bodies(bodies);
  if (known.empty()) return {};
  const sim::Vec2 at = to_sim(position);
  const sim::Body& body = known[sim::strongest_body(known, at)];
  const sim::Vec2 out = at - body.position;
  const double distance = length(out);
  if (distance <= 0.0) return {};
  return to_godot(sim::left_of(out) *
                  (turn * sim::circular_orbit_speed(body.mu, distance) / distance));
}

Dictionary LevelTools::fight(const String& level, int64_t seed, const String& difficulty) const {
  Dictionary result;
  try {
    const auto levels = sim::load_difficulties(data_dir_);
    const auto chosen =
        std::ranges::find(levels, std::string(difficulty.utf8().get_data()), &sim::Difficulty::id);
    if (chosen == levels.end()) return result;
    sim::ScenarioRunner runner(sim::read_level(data_dir_, level.utf8().get_data()),
                               sim::Random(static_cast<std::uint64_t>(seed)),
                               sim::PlayerControl::kAutomatic, sim::Tactic::kStandard,
                               chosen->commander);
    while (!runner.finished()) runner.step();
    result["score"] = runner.battle().score();
    result["seconds"] = runner.battle().seconds();
  } catch (const std::exception&) {
    return {};
  }
  return result;
}

void LevelTools::_bind_methods() {
  using godot::ClassDB;
  ClassDB::bind_method(D_METHOD("load", "data_dir"), &LevelTools::load);
  ClassDB::bind_method(D_METHOD("list_classes"), &LevelTools::list_classes);
  ClassDB::bind_method(D_METHOD("check", "level"), &LevelTools::check);
  ClassDB::bind_method(D_METHOD("describe_space", "bodies"), &LevelTools::describe_space);
  ClassDB::bind_method(D_METHOD("find_place", "bodies", "wanted"), &LevelTools::find_place);
  ClassDB::bind_method(D_METHOD("orbit_velocity", "bodies", "position", "turn"),
                       &LevelTools::orbit_velocity);
  ClassDB::bind_method(D_METHOD("strongest_body", "bodies", "position"),
                       &LevelTools::strongest_body);
  ClassDB::bind_method(D_METHOD("fight", "level", "seed", "difficulty"), &LevelTools::fight);
}

}  // namespace client

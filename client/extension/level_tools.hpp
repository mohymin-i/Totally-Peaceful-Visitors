#pragma once

#include <cstdint>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <string>
#include <vector>

#include "sim/fleet/scenario.hpp"

namespace client {

// What the level creator has to ask the simulation, so that levels are judged by the same rules as
// battles. Bodies are passed as in the scenario files.
class LevelTools : public godot::RefCounted {
  GDCLASS(LevelTools, godot::RefCounted)

 public:
  // Returns an empty string or an error message. Everything else requires it to have succeeded.
  godot::String load(const godot::String& data_dir);

  // Every class of ship, with its id, length, points, reach and whether it can maneuver.
  godot::Array list_classes() const;

  // Returns why a level cannot be played, or an empty string.
  godot::String check(const godot::String& level) const;

  // The boundary around some bodies, and the height above each that ships keep to.
  godot::Dictionary describe_space(const godot::Array& bodies) const;

  // The nearest place that is inside the boundary and well clear of every body, as far as there is
  // one.
  godot::Vector2 find_place(const godot::Array& bodies, godot::Vector2 wanted) const;

  // The velocity that circles the body with the strongest gravity. `turn` is 1 for
  // counterclockwise and -1 for clockwise.
  godot::Vector2 orbit_velocity(const godot::Array& bodies, godot::Vector2 position,
                                double turn) const;
  // The number of that body, or -1 if there is none.
  int64_t strongest_body(const godot::Array& bodies, godot::Vector2 position) const;

  // Lets automatic commanders fight a level for both sides. Returns the score of the player's side
  // and how long it took, or nothing if the level cannot be played.
  godot::Dictionary fight(const godot::String& level, int64_t seed,
                          const godot::String& difficulty) const;

 protected:
  static void _bind_methods();

 private:
  std::string data_dir_;
  sim::Rules rules_;
  std::vector<sim::ShipClass> classes_;
};

}  // namespace client

#pragma once

#include <cstdint>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <optional>

#include "sim/fleet/battle.hpp"
#include "sim/survival/survival.hpp"

namespace client {

// Lets Godot scripts play a run of survival. It only translates: every rule lives in the
// simulation. Ships are numbered as in survival::State, with the station first. Orders return an
// empty string, or why they were refused.
class SurvivalSim : public godot::RefCounted {
  GDCLASS(SurvivalSim, godot::RefCounted)

 public:
  // Every place to choose from, or nothing if the data could not be loaded, which start() then
  // explains.
  godot::Array list_places(const godot::String& data_dir) const;

  // Both return an empty string or an error message. Every other method requires one of them to
  // have succeeded.
  godot::String start(const godot::String& data_dir, const godot::String& place, int64_t seed,
                      const godot::String& difficulty);
  godot::String load(const godot::String& data_dir, const godot::String& text);
  godot::String save() const;

  godot::Dictionary get_state() const;

  godot::String repair(int64_t ship);
  godot::String hire();
  godot::String fit(int64_t offer, int64_t ship);
  godot::String keep_prize(int64_t prize);
  godot::String sell_prize(int64_t prize);
  godot::String sell_ship(int64_t ship);
  godot::String receive(int64_t party);

  // For BattleSim, not for scripts.
  sim::Scenario scenario() const { return run_->scenario(); }
  std::uint64_t battle_seed() const { return run_->state().battle_seed; }
  double visiting_seconds() const { return run_->content().tuning.visiting_seconds; }
  bool is_waiting() const {
    return run_ && run_->state().phase == sim::survival::Phase::kVisit;
  }
  // Returns what became of everyone.
  godot::Dictionary conclude(const sim::Battle& battle);

 protected:
  static void _bind_methods();

 private:
  godot::String submit(const sim::survival::Command& command);
  godot::Dictionary describe_ship(const sim::survival::HostShip& ship) const;
  godot::Dictionary describe_party(const sim::survival::Party& party) const;
  godot::Array fitting_names(const std::vector<std::string>& fittings) const;

  std::optional<sim::survival::Survival> run_;
};

}  // namespace client

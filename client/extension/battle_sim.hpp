#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <optional>

#include "client/extension/campaign_sim.hpp"
#include "client/extension/survival_sim.hpp"
#include "sim/survival/endless.hpp"
#include "sim/core/fixed_step_clock.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace client {

// Lets Godot scripts run a battle. It only translates: every rule lives in the simulation.
// Ships are numbered as in sim::Battle. Orders return an empty string, or why they were refused.
class BattleSim : public godot::RefCounted {
  GDCLASS(BattleSim, godot::RefCounted)

 public:
  // Returns an empty string, or an error message if the data could not be loaded. Every other
  // method requires a successful start.
  godot::String start(const godot::String& data_dir, const godot::String& scenario, int64_t seed,
                      const godot::String& difficulty);

  // The same for a level as text, in the format of the scenario files.
  godot::String start_level(const godot::String& data_dir, const godot::String& level,
                            int64_t seed, const godot::String& difficulty);

  // The same for the battle that a campaign is waiting for.
  godot::String start_campaign_battle(const godot::String& data_dir,
                                      const godot::Ref<CampaignSim>& campaign,
                                      const godot::String& difficulty);
  // Tells the campaign how that battle ended.
  void conclude(const godot::Ref<CampaignSim>& campaign) const;

  // The same for the visitors that a run of survival is waiting for. Concluding returns what
  // became of everyone, or nothing while the visitors are still at it.
  godot::String start_survival_battle(const godot::String& data_dir,
                                      const godot::Ref<SurvivalSim>& run,
                                      const godot::String& difficulty);
  godot::Dictionary conclude_survival(const godot::Ref<SurvivalSim>& run) const;

  // The same for the wave that never ends, at a place from the survival data.
  godot::String start_endless(const godot::String& data_dir, const godot::String& place,
                              int64_t seed, const godot::String& difficulty);

  // Every difficulty from easiest to hardest, or nothing if the data could not be loaded, which
  // start() then explains.
  godot::Array list_difficulties(const godot::String& data_dir) const;

  // Runs the ticks due after `seconds` of play and returns what happened.
  godot::Array advance(double seconds);

  godot::Dictionary get_setup() const;
  godot::Dictionary get_state() const;
  godot::Array get_ships() const;
  // One predicted path per ship.
  godot::Array predict_paths(double seconds) const;
  // Whether a point is inside the boundary, so a course ending there does not leave the battle.
  bool is_inside(godot::Vector2 point) const;
  godot::String check_boarding(int64_t ship, int64_t target) const;
  double boarding_odds(int64_t target) const;

  godot::String set_course(int64_t ship, const godot::PackedVector2Array& waypoints,
                           const godot::Variant& final_heading);
  godot::String hold_range(int64_t ship, int64_t target, double range);
  // Circles the strongest nearby body at the ship's current height.
  godot::String hold_orbit(int64_t ship);
  godot::String leave(int64_t ship);
  // Ends a decided battle that needs no withdrawal.
  godot::String end_battle();
  godot::String pull_back(int64_t ship);
  godot::String clear_order(int64_t ship);
  godot::String crash_into_planet(int64_t ship);
  godot::String set_facing(int64_t ship, const godot::Variant& heading);
  // A negative target lets the crew choose.
  godot::String set_target(int64_t ship, int64_t target);
  godot::String set_shield_share(int64_t ship, double share);
  godot::String set_stance(int64_t ship, int64_t stance);
  godot::String send_boarding_party(int64_t ship, int64_t target);
  godot::String launch_fighters(int64_t ship, int64_t target, double share);
  godot::String recall_fighters(int64_t ship);
  // Repairs one gauge, by name. Without a name the crew chooses.
  godot::String set_repairs(int64_t ship, const godot::String& gauge);
  // Turns part of the crew into defenders.
  godot::String arm_crew(int64_t ship);
  // Gives up for good. There is no way back.
  godot::String surrender(int64_t ship);
  // Sends the defenders against a mutiny.
  godot::String quell_mutiny(int64_t ship);
  // Whether the ship spares enemies that have surrendered.
  godot::String set_quarter(int64_t ship, bool give);

 protected:
  static void _bind_methods();

 private:
  godot::String begin(const godot::String& data_dir, std::uint64_t seed,
                      const godot::String& difficulty);
  godot::String submit(const sim::Command& command);
  bool finished() const;
  // Makes the next battle an ordinary one, unless told otherwise.
  void forget_visitors();
  godot::Dictionary describe_endless() const;

  std::optional<sim::Scenario> scenario_;
  // How long visitors stay, during survival only.
  std::optional<double> visiting_seconds_;
  // Who comes next, during an endless visit only.
  std::optional<sim::survival::Endless> endless_;
  std::optional<sim::ScenarioRunner> runner_;
  std::optional<sim::FixedStepClock> clock_;
};

}  // namespace client

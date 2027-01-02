#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "sim/core/random.hpp"
#include "sim/fleet/command.hpp"
#include "sim/fleet/flight.hpp"
#include "sim/fleet/scenario.hpp"
#include "sim/fleet/ship.hpp"

namespace sim {

struct BoardingParty {
  ShipId from;
  ShipId target;
  double seconds_remaining = 0.0;
  // Fixed when the party is sent, so the odds shown are the odds used.
  double odds = 0.0;
  Random random;
};

// Fighters that launched together and act as one.
struct Swarm {
  ShipId home;
  ShipId target;
  double fighters = 0.0;
  Motion motion;
  double endurance_seconds = 0.0;
  bool returning = false;
  // Whether it attacked a ship or other fighters on the last tick.
  bool fighting = false;
};

enum class EventKind {
  kArrived,
  kSalvo,
  kDisabled,
  kDestroyed,
  kDeparted,
  kBoardingStarted,
  kBoardingWon,
  kBoardingLost,
  kFightersLaunched,
  kFightersLanded,
  kFightersLost,
  kShieldsDown,
  kShieldsRestored,
  kGaugeFailed,
  kGaugeRestored,
  kAirLost,
  kWavering,  // Morale is broken, and the crew will soon give up.
  kSteadied,
  kSurrendered,
  kMutiny,
  kMutinyQuelled,
  kMutinyLost,      // The status of the ship tells how it ended.
  kQuarterRefused,  // A ship attacked one that had surrendered.
  kScuttled,        // Boarders won, but the crew destroyed its own ship.
  kRested,          // A ship that was told to pull back has its power again.
};

struct Event {
  EventKind kind;
  ShipId ship;    // The ship acting, or the one the event happened to.
  ShipId target;  // Same as `ship` when no second ship is involved.
  // For salvos only.
  bool powered = false;
  int hits = 0;
  // The gauge that failed or works again, or the machine that a failed party wrecked.
  std::optional<Gauge> gauge = std::nullopt;
};

class Battle {
 public:
  // Takes its own copy of the generator, so the battle can be copied to look ahead.
  Battle(const Scenario& scenario, Random random);

  // The only way to act on the battle. A rejected command changes nothing. The next step reports
  // what an accepted one caused.
  CommandResult submit(const Command& command);

  // Announces a ship that the scenario did not know about. It arrives at its time, or with the next
  // step if that has passed. Not a command, because nobody in the battle decides it: like the
  // scenario, it says who takes part. Earlier ships keep their numbers.
  void expect(const ShipSetup& setup);

  // Advances the battle by one fixed timestep.
  void step();

  // True once no player ship is left in action, or the player has ended a decided battle.
  bool finished() const;

  // From -100 (total defeat) to 100 (total victory), as if the battle ended now.
  double score() const;

  // Always pending without an objective.
  ObjectiveStatus objective_status() const;
  bool objective_met() const { return objective_status() == ObjectiveStatus::kMet; }

  // For objectives that must be taken: whether the target is out of action, how long it has been
  // held, and whether an enemy nearby is stopping the clock.
  bool target_taken() const;
  // Whether the objective is met or lost and nobody has to withdraw first.
  bool can_end() const {
    return objective_ && !objective_->must_withdraw &&
           objective_status() != ObjectiveStatus::kPending;
  }
  double held_seconds() const { return held_seconds_; }
  bool hold_contested() const;

  // Worth of a ship in its present condition.
  double points(ShipId id) const;
  // Share of a side's points at the start that it has lost, counting ships still to arrive.
  double points_lost(Side side) const;

  // Whether no player ship is working or got away. Stations do not count, and neither do ships that
  // have lost their air.
  bool fleet_lost() const;
  // Whether a target was taken and held, but at the cost of the whole fleet. It is then only worth
  // something if the enemy is too weak to take it back.
  bool held_without_survivors() const;
  // How far the enemy fleet has been worn down, from 0 (unhurt) to 1 (nothing left working).
  double enemy_weakness() const;

  // Whether `ship` could send a party to `target` right now.
  CommandResult check_boarding(ShipId ship, ShipId target) const;

  // Path each ship would fly under its current orders, one point per `interval_seconds`, in the
  // order of ships(). Ignores damage still to come, because that depends on chance. Uses longer
  // timesteps than the battle, so paths are close estimates. All ships are predicted together
  // because they react to each other, and doing it once is much faster.
  std::vector<std::vector<Vec2>> predict_paths(double seconds, double interval_seconds) const;

  double seconds() const { return static_cast<double>(tick_) * rules_.tick_seconds; }
  std::int64_t tick() const { return tick_; }
  const Rules& rules() const { return rules_; }
  std::span<const Body> bodies() const { return bodies_; }
  std::span<const Vec2> outline() const { return outline_; }
  // A point just outside the boundary, by the shortest way out.
  Vec2 nearest_exit(Vec2 position) const;
  const std::optional<Objective>& objective() const { return objective_; }
  // The ship or station the objective is about, if any.
  std::optional<ShipId> objective_target() const {
    return objective_ ? objective_->target : std::nullopt;
  }
  // What the enemy thinks of the player can change during the battle.
  const Standing& standing() const { return standing_; }
  double start_opinion() const { return start_opinion_; }
  std::span<const Ship> ships() const { return ships_; }
  const Ship& ship(ShipId id) const { return ships_[id.index]; }
  std::span<const BoardingParty> boarding_parties() const { return parties_; }
  std::span<const Swarm> swarms() const { return swarms_; }
  // What happened during the last step, starting with the orders given just before it.
  std::span<const Event> events() const { return events_; }

  bool in_line_of_sight(const Ship& a, const Ship& b) const;
  std::optional<ShipId> nearest_active_enemy(const Ship& ship) const;

  // Fingerprint of the full state. Two runs match if their fingerprints match on every tick.
  std::uint64_t state_hash() const;

 private:
  void add(const ShipSetup& setup);
  CommandResult apply(const SetCourse& command);
  CommandResult apply(const HoldRange& command);
  CommandResult apply(const HoldOrbit& command);
  CommandResult apply(const ClearOrder& command);
  CommandResult apply(const CrashIntoPlanet& command);
  CommandResult apply(const SetFacing& command);
  CommandResult apply(const SetTarget& command);
  CommandResult apply(const SetShieldShare& command);
  CommandResult apply(const SetStance& command);
  CommandResult apply(const SendBoardingParty& command);
  CommandResult apply(const LaunchFighters& command);
  CommandResult apply(const RecallFighters& command);
  CommandResult apply(const SetRepairs& command);
  CommandResult apply(const ArmCrew& command);
  CommandResult apply(const Surrender& command);
  CommandResult apply(const QuellMutiny& command);
  CommandResult apply(const SetQuarter& command);
  CommandResult apply(const EndBattle& command);
  CommandResult apply(const PullBack& command);
  CommandResult check_ship(ShipId ship) const;
  CommandResult check_maneuver(ShipId ship) const;

  void bring_in_arrivals();
  void move_ships();
  Flyer flyer_of(const Ship& ship) const;
  OrbitOrder orbit_here(const Ship& ship, double radius) const;
  Vec2 engine_acceleration(Ship& ship) const;
  Vec2 fly_by_stance(Ship& ship) const;
  Vec2 fly_to_safety(Ship& ship) const;
  Vec2 stay(const Ship& ship) const;
  // Where to go to get out of reach of every working enemy, or nothing if none can reach the ship.
  std::optional<Vec2> way_out(const Ship& ship) const;
  Vec2 hold_range_from(const Ship& ship, const Ship& target, double range) const;
  void turn(Ship& ship) const;
  double wanted_heading(const Ship& ship) const;
  void update_power();
  void fire_guns();
  std::optional<ShipId> pick_target(const Ship& shooter, const Battery& battery) const;
  // `weights` say what a hit tends to damage besides the hull. See hit_weights().
  void damage(ShipId id, double amount, const PerGauge<double>& weights);
  void drain(Ship& ship, Gauge gauge, double amount);
  // Refills a gauge up to a share of its total, and gets it working again if that is enough.
  void restore(Ship& ship, Gauge gauge, double amount, double limit);
  void disable(Ship& ship);
  // Notes how a ship was lost, and tells everyone nearby. Call it once for each ship.
  void mark_lost(Ship& lost);
  void update_condition();
  void recruit(Ship& ship);
  void update_morale(Ship& ship);
  // What a party from `attacker` does before it is beaten.
  void take_losses(const Ship& attacker, Ship& target, std::optional<Gauge> sabotaged);
  void update_unrest(Ship& ship);
  void calm(Ship& ship);
  void yield(Ship& ship);
  void end_mutiny(Ship& ship);
  // Takes a ship out of the fight, with someone still at the helm unless it is destroyed.
  void stand_down(Ship& ship, ShipStatus status);
  // Whether a crew would aim at the target. Helpless ships are only attacked on orders.
  bool may_fire_on(const Ship& shooter, const Ship& target) const;
  // Records an attack on a ship that had surrendered.
  void betray(const Ship& captor, Ship& victim);
  void change_opinion(double amount);
  void repair(Ship& ship);
  void use_up_air(Ship& ship);
  // Makes every crew stop aiming at a ship.
  void release_target(ShipId id);
  void seize(const Ship& captor, Ship& ship);
  void update_boarding();
  void update_fighters();
  bool can_continue(const Swarm& swarm) const;
  std::optional<ShipId> find_carrier(const Swarm& swarm) const;
  void steer_swarm(Swarm& swarm) const;
  void fight_with_swarms();
  void update_objective();
  // Whether the target has lost its air, so that it cannot be saved.
  bool target_doomed() const;
  bool any_near_target(Side side) const;
  double value_lost(Side side) const;
  ShipId id_of(const Ship& ship) const;

  Rules rules_;
  std::vector<Body> bodies_;
  std::vector<Vec2> outline_;
  std::optional<Objective> objective_;
  Standing standing_;
  double start_opinion_ = 0.0;
  double held_seconds_ = 0.0;
  // Set once a target was held or protected for long enough.
  bool secured_ = false;
  bool ended_ = false;
  Random random_;
  std::uint64_t boarding_seed_;
  std::uint64_t parties_sent_ = 0;
  std::int64_t tick_ = 0;
  std::vector<Ship> ships_;
  // What each ship was worth when the battle began. Old damage is not lost in this battle.
  std::vector<double> start_points_;
  std::vector<BoardingParty> parties_;
  std::vector<Swarm> swarms_;
  std::vector<Event> events_;
  // Events caused by commands, held until the next step reports them.
  std::vector<Event> pending_events_;
};

}  // namespace sim

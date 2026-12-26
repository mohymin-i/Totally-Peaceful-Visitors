// Plays whole battles and checks that nothing impossible ever happens. Split into several cases so
// that they can run in parallel.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "sim/fleet/scenario_runner.hpp"

namespace {

using sim::ShipId;
using sim::ShipStatus;

// Which status may follow which. A ship never comes back once it is out of action.
bool can_follow(ShipStatus from, ShipStatus to) {
  if (from == to) return true;
  switch (from) {
    case ShipStatus::kNotArrived:
      return to == ShipStatus::kActive;
    case ShipStatus::kActive:
      // One tick can disable and destroy a ship.
      return to != ShipStatus::kNotArrived;
    case ShipStatus::kDisabled:
      return to == ShipStatus::kDestroyed || to == ShipStatus::kSeized;
    case ShipStatus::kSeized:
      return to == ShipStatus::kDestroyed;  // By drifting into a planet or moon.
    case ShipStatus::kDestroyed:
    case ShipStatus::kDeparted:
      return false;
  }
  return false;
}

// Checks the rules that must hold on every tick. Returns the first problem, or an empty string.
class Inspector {
 public:
  explicit Inspector(const sim::Battle& battle) {
    for (const sim::Ship& ship : battle.ships()) {
      statuses_.push_back(ship.status);
      total_fighters_ += ship.fighters;
    }
  }

  std::string find_problem(const sim::Battle& battle) {
    double fighters = 0.0;
    for (std::size_t i = 0; i < battle.ships().size(); ++i) {
      const sim::Ship& ship = battle.ships()[i];
      const auto problem = [&](const char* what) { return ship.name + ": " + what; };
      if (!can_follow(statuses_[i], ship.status)) return problem("impossible status change");
      statuses_[i] = ship.status;
      fighters += ship.fighters;
      if (!std::isfinite(length(ship.motion.position) + length(ship.motion.velocity))) {
        return problem("position or velocity is not a number");
      }
      if (ship.hull > ship.ship_class.hull) return problem("too much hull");
      if (ship.active() && ship.hull <= 0.0) return problem("active without hull");
      if (ship.power < 0.0 || ship.power > ship.ship_class.power_capacity) {
        return problem("power out of range");
      }
      if (ship.shields_down && ship.power_fraction() > battle.rules().power.shield_restart_power) {
        return problem("shields stay down with enough power");
      }
      if (ship.fighters < 0.0 || ship.boarding_craft < 0) return problem("negative craft");
      if (std::abs(ship.heading) > 3.1416) return problem("heading out of range");
      if (ship.thrust_used > 1.0 + 1e-9) return problem("more thrust than its engines have");
    }
    for (const sim::Swarm& swarm : battle.swarms()) {
      if (swarm.fighters < 1.0) return "an empty swarm is still flying";
      if (!std::isfinite(length(swarm.motion.position))) return "a swarm is nowhere";
      fighters += swarm.fighters;
    }
    if (fighters > total_fighters_ + 1e-6) return "fighters appeared from nowhere";
    total_fighters_ = fighters;
    for (const sim::Side side : {sim::Side::kPlayer, sim::Side::kEnemy}) {
      const auto parties = std::ranges::count_if(
          battle.boarding_parties(),
          [&](const sim::BoardingParty& party) { return battle.ship(party.from).side == side; });
      if (parties > battle.rules().boarding.max_active_parties) return "too many parties";
    }
    if (!(std::abs(battle.score()) <= 100.0)) return "score out of range";
    return "";
  }

 private:
  std::vector<ShipStatus> statuses_;
  double total_fighters_ = 0.0;
};

// One random order of any kind, sensible or not.
sim::Command random_command(sim::Random& random) {
  const auto pick = [&](double count) {
    return static_cast<std::size_t>(random.uniform(0.0, count));
  };
  const ShipId ship{pick(9.0)};  // One past the last ship, so some orders are invalid.
  const ShipId target{pick(9.0)};
  const auto point = [&] {
    return sim::Vec2{random.uniform(-300.0, 300.0), random.uniform(-300.0, 300.0)};
  };
  switch (pick(12.0)) {
    case 0:
      return sim::SetCourse{ship, {point(), point()}, random.uniform(-4.0, 4.0)};
    case 1:
      return sim::HoldOrbit{ship, random.uniform(-10.0, 300.0)};
    case 2:
      return sim::ClearOrder{ship};
    case 3:
      return sim::SetFacing{ship, random.uniform(-10.0, 10.0)};
    case 4:
      return sim::SetTarget{ship, target};
    case 5:
      return sim::SetShieldShare{ship, random.uniform(-0.2, 1.2)};
    case 6:
      return sim::SetStance{ship, static_cast<sim::Stance>(pick(3.0))};
    case 7:
      return sim::SendBoardingParty{ship, target};
    case 8:
      return sim::LaunchFighters{ship, target, random.uniform(-0.1, 1.1)};
    case 9:
      return sim::RecallFighters{ship};
    default:
      return sim::HoldRange{ship, target, random.uniform(-5.0, 120.0)};
  }
}

}  // namespace

TEST_CASE("automated battles never reach an impossible state") {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  for (std::uint64_t seed = 1000; seed < 1020; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(seed));
    Inspector inspector(runner.battle());
    std::string problem;
    while (!runner.finished() && problem.empty()) {
      runner.step();
      problem = inspector.find_problem(runner.battle());
    }
    CAPTURE(seed, runner.battle().seconds());
    CHECK(problem == "");
  }
}

TEST_CASE("random orders never reach an impossible state") {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  // Easy boarding, so that seizing ships is exercised too.
  scenario.rules.boarding.range = 60.0;
  scenario.rules.boarding.leash = 90.0;
  scenario.rules.boarding.max_relative_speed = 2.0;
  scenario.rules.boarding.max_target_power = 0.8;
  int seized = 0;
  int launched = 0;
  for (std::uint64_t seed = 1; seed <= 20; ++seed) {
    sim::Random orders(seed);
    sim::Battle battle(scenario, sim::Random(seed));
    Inspector inspector(battle);
    std::string problem;
    while (battle.seconds() < 1200.0 && problem.empty()) {
      if (battle.tick() % 40 == 0) battle.submit(random_command(orders));
      battle.step();
      problem = inspector.find_problem(battle);
      for (const sim::Event& event : battle.events()) {
        seized += event.kind == sim::EventKind::kBoardingWon ? 1 : 0;
        launched += event.kind == sim::EventKind::kFightersLaunched ? 1 : 0;
      }
    }
    CAPTURE(seed, battle.seconds());
    CHECK(problem == "");
  }
  // Otherwise the test would pass without testing much.
  CHECK(seized > 0);
  CHECK(launched > 20);
}

TEST_CASE("a fleet that rests worn ships beats an equal fleet that does not") {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  sim::ShipSetup cruiser = scenario.ships[0];
  cruiser.ship_class.boarding_craft = 0;
  scenario.objective.reset();
  scenario.ships.clear();
  for (const double x : {-50.0, 50.0}) {
    cruiser.side = x < 0.0 ? sim::Side::kPlayer : sim::Side::kEnemy;
    for (const double y : {95.0, 120.0, 145.0}) {
      cruiser.motion = {{x, y}, {}};
      scenario.ships.push_back(cruiser);
    }
  }
  sim::CommanderRules resting = scenario.rules.commander;
  resting.guard_radius = 1e6;  // Hunt everywhere.
  sim::CommanderRules stubborn = resting;
  stubborn.withdraw_power = 0.0;

  constexpr int kBattles = 100;
  int wins = 0;
  for (int i = 0; i < kBattles; ++i) {
    // Swap sides every time, so that neither position has an advantage.
    const sim::Side rester = i % 2 == 0 ? sim::Side::kPlayer : sim::Side::kEnemy;
    const auto rules_of = [&](sim::Side side) { return side == rester ? resting : stubborn; };
    sim::Battle battle(scenario, sim::Random(static_cast<std::uint64_t>(i) + 1));
    sim::Commander left(sim::Side::kPlayer, sim::Plan::kGuard, rules_of(sim::Side::kPlayer));
    sim::Commander right(sim::Side::kEnemy, sim::Plan::kGuard, rules_of(sim::Side::kEnemy));
    const auto fighting = [&](sim::Side side) {
      return std::ranges::any_of(battle.ships(), [&](const sim::Ship& ship) {
        return ship.side == side && ship.active();
      });
    };
    while (fighting(sim::Side::kPlayer) && fighting(sim::Side::kEnemy) &&
           battle.seconds() < 2400.0) {
      left.update(battle);
      right.update(battle);
      battle.step();
    }
    if (fighting(rester)) ++wins;
  }
  CHECK(wins >= 58);
}

TEST_CASE("getting behind the enemy beats meeting it head-on") {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  const auto victories = [&](bool flank) {
    int count = 0;
    for (std::uint64_t seed = 1; seed <= 40; ++seed) {
      sim::Battle battle(scenario, sim::Random(seed));
      const sim::CommanderRules& rules = scenario.rules.commander;
      sim::Commander raiders(sim::Side::kPlayer, sim::Plan::kRaid, rules);
      sim::Commander guards(sim::Side::kEnemy, sim::Plan::kGuard, rules);
      while (!battle.finished()) {
        raiders.update(battle);
        guards.update(battle);
        // The frigates circle behind whatever they were told to fight, at the same range.
        for (const ShipId id : {ShipId{1}, ShipId{2}}) {
          const sim::Ship& ship = battle.ship(id);
          if (!flank || battle.tick() % 40 != 0 || !ship.active() || !ship.target) continue;
          const sim::Ship& prey = battle.ship(*ship.target);
          if (!prey.can_maneuver() || !std::holds_alternative<sim::RangeOrder>(ship.order)) {
            continue;
          }
          const double range = ship.ship_class.longest_range() * rules.engage_range_share;
          const sim::Vec2 behind{-std::cos(prey.heading), -std::sin(prey.heading)};
          battle.submit(sim::SetCourse{id, {prey.motion.position + behind * range}, {}});
        }
        battle.step();
      }
      if (battle.score() > 0.0) ++count;
    }
    return count;
  };
  const int head_on = victories(false);
  const int flanking = victories(true);
  CAPTURE(head_on, flanking);
  CHECK(flanking >= head_on + 6);
}

TEST_CASE("the first scenario stays winnable but not certain") {
  // Wide limits: this catches tuning accidents, and is no substitute for playtesting.
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  constexpr int kBattles = 100;
  int victories = 0;
  for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(seed));
    while (!runner.finished()) runner.step();
    if (runner.battle().score() > 0.0) ++victories;
  }
  CHECK(victories > 40);
  CHECK(victories < 90);
}

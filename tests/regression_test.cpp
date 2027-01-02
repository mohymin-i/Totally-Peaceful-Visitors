// Bugs found in review or play. Each test failed before its fix.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>
#include <vector>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/commander.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/flight.hpp"
#include "sim/fleet/scenario_runner.hpp"

namespace {

using sim::CommandResult;
using sim::EventKind;
using sim::ShipId;
using sim::ShipStatus;

constexpr ShipId kCruiser{0};
constexpr ShipId kStation{3};
constexpr ShipId kEnemyFrigate{5};

sim::Scenario scenario_without_scatter() {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  scenario.start_scatter = 0.0;
  return scenario;
}

bool happened(const sim::Battle& battle, EventKind kind) {
  return std::ranges::any_of(battle.events(),
                             [&](const sim::Event& event) { return event.kind == kind; });
}

}  // namespace

TEST_CASE("events caused by a command are reported on the next step, once") {
  sim::Battle battle(scenario_without_scatter(), sim::Random(1));
  REQUIRE(battle.submit(sim::LaunchFighters{kCruiser, kCruiser, 0.5}) == CommandResult::kAccepted);
  battle.step();
  CHECK(happened(battle, EventKind::kFightersLaunched));
  battle.step();
  CHECK_FALSE(happened(battle, EventKind::kFightersLaunched));
}

TEST_CASE("crews stop firing when their target is disabled, unless ordered again") {
  sim::Scenario scenario = scenario_without_scatter();
  // A nearly dead frigate alone beside the cruiser.
  sim::ShipSetup frigate = scenario.ships[kEnemyFrigate.index];
  frigate.motion = scenario.ships[kCruiser.index].motion;
  frigate.motion.position.y += 20.0;
  frigate.ship_class.hull = 60.0;
  frigate.ship_class.batteries.clear();
  scenario.ships = {scenario.ships[kCruiser.index], frigate};
  scenario.objective.reset();
  constexpr ShipId kTarget{1};

  sim::Battle battle(scenario, sim::Random(1));
  battle.submit(sim::HoldRange{kCruiser, kTarget, 20.0});
  battle.submit(sim::SetTarget{kCruiser, kTarget});
  while (battle.ship(kTarget).active() && battle.seconds() < 300.0) battle.step();
  REQUIRE(battle.ship(kTarget).status == ShipStatus::kDisabled);
  for (int i = 0; i < 2000; ++i) battle.step();
  CHECK(battle.ship(kTarget).status == ShipStatus::kDisabled);

  REQUIRE(battle.submit(sim::SetTarget{kCruiser, kTarget}) == CommandResult::kAccepted);
  for (int i = 0; i < 2000; ++i) battle.step();
  CHECK(battle.ship(kTarget).status == ShipStatus::kDestroyed);
}

TEST_CASE("a new movement order releases the facing left by a drawn course") {
  sim::Battle battle(scenario_without_scatter(), sim::Random(1));
  const sim::Vec2 start = battle.ship(kCruiser).motion.position;
  battle.submit(sim::SetCourse{kCruiser, {start + sim::Vec2{10.0, 0.0}}, 1.0});
  while (!battle.ship(kCruiser).ordered_heading && battle.seconds() < 200.0) battle.step();
  REQUIRE(battle.ship(kCruiser).ordered_heading);
  battle.submit(sim::HoldRange{kCruiser, kStation, 50.0});
  CHECK_FALSE(battle.ship(kCruiser).ordered_heading);
}

TEST_CASE("guards return to the station from a distant moon") {
  sim::Scenario scenario = scenario_without_scatter();
  const sim::Vec2 moon = scenario.bodies[1].position;
  scenario.ships[kEnemyFrigate.index].motion = {{moon.x + 15.0, moon.y}, {}};
  // No intruders, so the guard has nothing to chase.
  for (std::size_t i = 0; i < 3; ++i) scenario.ships[i].arrives_at_seconds = 1e6;
  sim::Battle battle(scenario, sim::Random(1));
  sim::Commander commander(sim::Side::kEnemy, sim::Plan::kGuard, scenario.rules.commander);
  while (battle.seconds() < 800.0) {
    commander.update(battle);
    battle.step();
  }
  CHECK(length(battle.ship(kEnemyFrigate).motion.position - battle.ship(kStation).motion.position) <
        60.0);
}

TEST_CASE("ships follow tightly drawn paths without looping back") {
  for (const double spacing : {2.0, 6.0, 20.0}) {
    for (const std::size_t ship : {std::size_t{0}, std::size_t{1}}) {
      CAPTURE(spacing, ship);
      sim::Scenario scenario = scenario_without_scatter();
      for (sim::ShipSetup& setup : scenario.ships) setup.ship_class.batteries.clear();
      sim::Battle battle(scenario, sim::Random(1));
      // A half circle of radius 30, starting beside the ship.
      const sim::Vec2 start = battle.ships()[ship].motion.position;
      sim::SetCourse course{{ship}, {}, {}};
      double path_length = 0.0;
      for (double along = 0.0; along <= 30.0 * std::numbers::pi; along += spacing) {
        const double angle = std::numbers::pi / 2.0 - along / 30.0;
        course.waypoints.push_back(
            start + sim::Vec2{20.0 + 30.0 * std::cos(angle), 30.0 * std::sin(angle) - 30.0});
        path_length += spacing;
      }
      REQUIRE(battle.submit(course) == CommandResult::kAccepted);
      const double fair_time =
          1.6 * (path_length + 30.0) / battle.ships()[ship].ship_class.cruise_speed;
      while (battle.ships()[ship].order.index() != 0 && battle.seconds() < fair_time) battle.step();
      CHECK(battle.ships()[ship].order.index() == 0);
    }
  }
}

TEST_CASE("ships never fly loops on a drawn course, and end where it ends") {
  sim::Scenario scenario = scenario_without_scatter();
  scenario.objective.reset();
  scenario.script.clear();
  for (sim::ShipSetup& setup : scenario.ships) setup.ship_class.batteries.clear();
  const std::vector<sim::ShipSetup> ships = scenario.ships;
  const auto crosses = [](sim::Vec2 a, sim::Vec2 b, sim::Vec2 c, sim::Vec2 d) {
    const auto side = [](sim::Vec2 from, sim::Vec2 to, sim::Vec2 point) {
      return cross(to - from, point - from);
    };
    return side(a, b, c) * side(a, b, d) < 0.0 && side(c, d, a) * side(c, d, b) < 0.0;
  };
  const auto count_loops = [&](const std::vector<sim::Vec2>& path) {
    int loops = 0;
    for (std::size_t a = 0; a + 1 < path.size(); ++a) {
      for (std::size_t b = a + 2; b + 1 < path.size(); ++b) {
        loops += crosses(path[a], path[a + 1], path[b], path[b + 1]) ? 1 : 0;
      }
    }
    return loops;
  };
  const auto is_free = [&](sim::Vec2 point) {
    return sim::boundary_share(scenario.bodies, point) < 0.9 &&
           length(sim::safe_goal(point, scenario.bodies, scenario.rules.flight) - point) < 1e-9;
  };
  for (int i = 0; i < 150; ++i) {
    // Mostly strokes with bends as tight as people draw them. Every third course is a row of
    // waypoints far apart, with sharp corners.
    sim::Random random(static_cast<std::uint64_t>(i));
    const bool has_corners = i % 3 == 0;
    std::vector<sim::Vec2> course;
    do {
      course = {{random.uniform(-150.0, 150.0), random.uniform(-150.0, 150.0)}};
      double heading = random.uniform(-3.0, 3.0);
      double turn = 0.0;
      for (int point = 0; point < (has_corners ? 4 : 12); ++point) {
        course.push_back(course.back() + sim::Vec2{std::cos(heading), std::sin(heading)} *
                                             (has_corners ? 70.0 : 20.0));
        if (has_corners || point % 4 == 0) turn = random.uniform(-1.0, 1.0);
        heading += has_corners ? 2.0 * turn : turn;
      }
    } while (!std::ranges::all_of(course, is_free) || count_loops(course) > 0);
    const sim::Vec2 start = course.front();
    const std::vector<sim::Vec2> waypoints(course.begin() + 1, course.end());
    scenario.ships = {ships[static_cast<std::size_t>(i % 2)]};
    scenario.ships[0].motion = {start, {random.uniform(-0.3, 0.3), random.uniform(-0.3, 0.3)}};

    sim::Battle battle(scenario, sim::Random(1));
    REQUIRE(battle.submit(sim::SetCourse{{0}, waypoints, {}}) == CommandResult::kAccepted);
    std::vector<sim::Vec2> flown{start};
    while (battle.ship({0}).order.index() != 0 && battle.seconds() < 1500.0) {
      battle.step();
      if (battle.tick() % 40 == 0) flown.push_back(battle.ship({0}).motion.position);
    }
    CAPTURE(i, start.x, start.y);
    CHECK(count_loops(flown) == 0);
    CHECK(battle.ship({0}).order.index() == 0);
    const double end = battle.seconds() + 60.0;
    while (battle.seconds() < end) battle.step();
    CHECK(length(battle.ship({0}).motion.position - waypoints.back()) < 1.0);
  }
}

TEST_CASE("crews point the bow at a target that only the bow guns can reach") {
  // Between the reach of a frigate's autocannons (broadside) and its railgun (bow).
  for (const double gap : {80.0, 40.0}) {
    CAPTURE(gap);
    sim::Scenario scenario = scenario_without_scatter();
    sim::ShipSetup frigate = scenario.ships[1];
    sim::ShipSetup target = scenario.ships[kEnemyFrigate.index];
    // Well inside the boundary, so neither ship leaves.
    frigate.motion = {{-120.0, -50.0}, {}};
    target.motion = {{-120.0, -50.0 + gap}, {}};
    target.ship_class.batteries.clear();
    scenario.ships = {frigate, target};
    scenario.objective.reset();
    sim::Battle battle(scenario, sim::Random(1));
    battle.submit(sim::HoldRange{{0}, {1}, gap});
    bool powered = false;
    bool projectile = false;
    while (battle.seconds() < 60.0) {
      battle.step();
      for (const sim::Event& event : battle.events()) {
        if (event.kind != EventKind::kSalvo) continue;
        (event.powered ? powered : projectile) = true;
      }
    }
    CHECK(powered == (gap > 60.0));
    CHECK(projectile == (gap < 60.0));
  }
}

// Every new course clears the ordered facing, which once undid the order to guard the stern.
TEST_CASE("the hardest enemies keep their bow toward danger while pulling back") {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "stern_letter");
  const auto bow_first_share = [&](bool guard_stern) {
    sim::CommanderRules rules = sim::load_difficulties(TPV_DATA_DIR).back().commander;
    rules.guard_stern = guard_stern;
    // Pull back whenever a ship is not fully charged, so that it happens often.
    rules.withdraw_power = 0.99;
    rules.return_power = 1.0;
    sim::ScenarioRunner runner(scenario, sim::Random(1), sim::PlayerControl::kAutomatic,
                               sim::Tactic::kStandard, rules);
    int withdrawing = 0;
    int bow_first = 0;
    while (!runner.finished()) {
      runner.step();
      const sim::Battle& battle = runner.battle();
      for (const sim::Ship& ship : battle.ships()) {
        // Only ships that pull back put all their power into shields.
        const auto enemy = battle.nearest_active_enemy(ship);
        if (ship.side != sim::Side::kEnemy || !ship.active() || ship.shield_share < 1.0 || !enemy) {
          continue;
        }
        const sim::Vec2 to_enemy = battle.ship(*enemy).motion.position - ship.motion.position;
        ++withdrawing;
        bow_first += std::abs(sim::angle_difference(ship.heading, sim::angle_of(to_enemy))) < 0.7;
      }
    }
    REQUIRE(withdrawing > 100);
    return static_cast<double>(bow_first) / withdrawing;
  };
  CHECK(bow_first_share(true) > 0.8);
  CHECK(bow_first_share(false) < 0.5);
}

TEST_CASE("ships that hold their range from each other never speed up without end or leave") {
  // As a person might play: every ship is told to engage the same enemy, and left to it.
  for (const char* name : {"supply_station", "scheduling_conflict", "stern_letter"}) {
    const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, name);
    for (std::uint64_t seed = 1; seed <= 15; ++seed) {
      for (const double range : {30.0, 50.0, 80.0}) {
        CAPTURE(name, seed, range);
        sim::ScenarioRunner runner(scenario, sim::Random(seed), sim::PlayerControl::kHuman);
        sim::Battle& battle = runner.battle();
        ShipId prey{0};
        while (battle.ship(prey).side == sim::Side::kPlayer || !battle.ship(prey).can_maneuver()) {
          ++prey.index;
        }
        for (const ShipId id : {ShipId{0}, ShipId{1}, ShipId{2}}) {
          REQUIRE(battle.submit(sim::HoldRange{id, prey, range}) == CommandResult::kAccepted);
        }
        double fastest = 0.0;  // At multiples of the ship's cruise speed.
        bool left = false;
        while (!runner.finished() && battle.seconds() < 800.0) {
          runner.step();
          // Ships without engines may drift out, but nobody who can steer should leave.
          left = left || std::ranges::any_of(battle.events(), [&](const sim::Event& event) {
                   return event.kind == EventKind::kDeparted &&
                          !battle.ship(event.ship).failed[sim::Gauge::kEngines];
                 });
          for (const sim::Ship& ship : battle.ships()) {
            if (!ship.active() || !ship.can_maneuver()) continue;
            fastest =
                std::max(fastest, length(ship.motion.velocity) / ship.ship_class.cruise_speed);
          }
        }
        CHECK_FALSE(left);
        // Gravity adds a little, and catching a drifting wreck takes some of its speed as well.
        CHECK(fastest < 2.0);
      }
    }
  }
}

TEST_CASE("crews stop aiming at a ship once their own side has seized it") {
  sim::Scenario scenario = scenario_without_scatter();
  sim::BoardingRules& boarding = scenario.rules.boarding;
  boarding.range = boarding.leash = boarding.max_relative_speed = 1000.0;
  boarding.max_target_power = boarding.base_odds = boarding.min_odds = boarding.max_odds = 1.0;
  // Without guns the target is still working when it is seized, so it is never disabled first.
  for (sim::ShipSetup& ship : scenario.ships) ship.ship_class.batteries.clear();

  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::SetTarget{kCruiser, kEnemyFrigate}) == CommandResult::kAccepted);
  REQUIRE(battle.submit(sim::SendBoardingParty{kCruiser, kEnemyFrigate}) ==
          CommandResult::kAccepted);
  while (battle.ship(kEnemyFrigate).active() && battle.seconds() < 120.0) battle.step();
  REQUIRE(battle.ship(kEnemyFrigate).status == ShipStatus::kSeized);
  CHECK_FALSE(battle.ship(kCruiser).target);
}

TEST_CASE("a wavering ship that leaves or crashes stops wavering") {
  sim::Scenario scenario = scenario_without_scatter();
  scenario.ships.resize(3);
  scenario.objective.reset();
  scenario.standing.opinion = 100.0;  // Enemies who like the player waver early.
  for (std::size_t i = 0; i < 2; ++i) {
    sim::ShipSetup& ship = scenario.ships[i];
    ship.side = sim::Side::kEnemy;
    ship.condition = sim::new_condition(ship.ship_class);
    ship.condition->gauges[sim::Gauge::kMorale] = 0.0;
  }
  // One is about to cross the boundary, and the other to fall into the planet.
  const sim::Body& planet = scenario.bodies.front();
  const sim::Vec2 edge = sim::boundary_outline(scenario.bodies, 4).front();
  scenario.ships[0].motion = {edge * 0.99, direction(edge) * 2.0};
  scenario.ships[1].motion = {planet.position + sim::Vec2{0.0, planet.radius + 3.0}, {0.0, -2.0}};

  sim::Battle battle(scenario, sim::Random(1));
  battle.step();
  REQUIRE(battle.ship({0}).unrest == sim::Unrest::kWavering);
  REQUIRE(battle.ship({1}).unrest == sim::Unrest::kWavering);
  while ((battle.ship({0}).active() || battle.ship({1}).active()) && battle.seconds() < 20.0) {
    battle.step();
  }
  REQUIRE(battle.ship({0}).status == ShipStatus::kDeparted);
  REQUIRE(battle.ship({1}).status == ShipStatus::kDestroyed);
  CHECK(battle.ship({0}).unrest == sim::Unrest::kNone);
  CHECK(battle.ship({1}).unrest == sim::Unrest::kNone);
}

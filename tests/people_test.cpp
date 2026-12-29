// The crew, defenders and morale of a ship: what costs them, what follows, and how they recover.

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "sim/fleet/battle.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/gunnery.hpp"
#include "tests/duel.hpp"

namespace {

using Catch::Approx;
using duel::kFlankOn;
using duel::kShooter;
using duel::kTarget;
using duel::run_seconds;
using duel::run_until;
using sim::CommandResult;
using sim::EventKind;
using sim::Gauge;
using sim::ShipId;
using sim::ShipStatus;

// Two ships that leave each other alone, close enough to board. The target cannot resist.
sim::Scenario truce() {
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  scenario.ships[kShooter.index].ship_class.batteries.clear();
  scenario.ships[kTarget.index].motion.position = {-120.0, 5.0};
  scenario.rules.boarding.max_target_power = 1.0;
  scenario.rules.boarding.duration_seconds = 1.0;
  return scenario;
}

// Adds a ship like the target, at a distance from it.
ShipId add_ship(sim::Scenario& scenario, sim::Side side, double distance) {
  sim::ShipSetup other = scenario.ships[kTarget.index];
  other.name = "Other " + std::to_string(scenario.ships.size());
  other.side = side;
  other.motion.position.x -= distance;
  scenario.ships.push_back(other);
  return {scenario.ships.size() - 1};
}

}  // namespace

TEST_CASE("gunfire kills crew, and defenders only down to a floor while the ship holds together") {
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  sim::ShipClass& target_class = scenario.ships[kTarget.index].ship_class;
  target_class.hull = 1e6;
  for (const Gauge gauge : sim::kMachinery) target_class.gauges[gauge] = 1e9;
  target_class.gauges[Gauge::kCrew] = 1e4;
  sim::Battle battle(scenario, sim::Random(1));
  run_seconds(battle, 600.0);
  const sim::Ship& target = battle.ship(kTarget);
  REQUIRE(target.active());
  CHECK(target.gauge_fraction(Gauge::kCrew) < 1.0);
  CHECK(target.gauge_fraction(Gauge::kDefenders) == Approx(scenario.rules.people.defender_floor));

  // Once it is a wreck, nothing shelters them.
  sim::Ship wreck = target;
  wreck.status = ShipStatus::kDisabled;
  const double few = wreck.gauges[Gauge::kDefenders];
  CHECK(exposed(wreck, Gauge::kDefenders, few, scenario.rules.people) == few);
  CHECK(exposed(target, Gauge::kDefenders, few, scenario.rules.people) == Approx(0.0).margin(1e-9));
}

TEST_CASE("a ship without crew stops working") {
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  duel::make_fragile(scenario, Gauge::kCrew);
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 300.0, [&] { return !battle.ship(kTarget).active(); });
  CHECK(battle.ship(kTarget).status == ShipStatus::kDisabled);
  CHECK(battle.ship(kTarget).hull > 0.0);
}

TEST_CASE("a short-handed or shaken ship fights worse, but never uselessly") {
  const sim::Scenario scenario = truce();
  const sim::PeopleRules& rules = scenario.rules.people;
  const sim::Ship fresh = sim::Battle(scenario, sim::Random(1)).ship(kTarget);
  sim::Ship worn = fresh;
  worn.gauges[Gauge::kCrew] *= 0.01;
  CHECK(reload_factor(worn, scenario.rules) > 1.0);
  CHECK(reload_factor(worn, scenario.rules) <= 1.0 + rules.short_handed_reload);
  CHECK(repair_rate(worn, scenario.rules) < repair_rate(fresh, scenario.rules));
  CHECK(aim_left(fresh, rules) == 1.0);
  worn.gauges[Gauge::kMorale] = 0.0;
  CHECK(aim_left(worn, rules) == Approx(rules.weak_aim));
}

TEST_CASE("a crew grows again from the population, but only at rest") {
  sim::Scenario scenario = truce();
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::ArmCrew{kTarget}) == CommandResult::kDefendersComplete);
  REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
  // Losing a party costs crew, unless it wins.
  scenario.rules.boarding.max_odds = 0.05;
  scenario.rules.boarding.crew_killed = 0.5;
  sim::Battle fight(scenario, sim::Random(1));
  REQUIRE(fight.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
  run_seconds(fight, 2.0);
  const sim::Ship& target = fight.ship(kTarget);
  REQUIRE(target.active());
  const double before = target.gauge_fraction(Gauge::kCrew);
  CHECK(before == Approx(0.5).margin(0.01));
  const double aboard = target.population;
  const double recruiting = 0.25 * scenario.rules.people.recruit_seconds;
  run_seconds(fight, recruiting);
  CHECK(target.gauge_fraction(Gauge::kCrew) == Approx(before + 0.25).margin(0.01));
  CHECK(aboard - target.population == Approx(0.25 * target.ship_class.crew).epsilon(0.05));
}

TEST_CASE("an empty ship has nobody to recruit") {
  sim::Scenario scenario = truce();
  scenario.ships[kTarget.index].ship_class.population = 0.0;
  scenario.rules.boarding.max_odds = 0.05;
  scenario.rules.boarding.crew_killed = 0.5;
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
  run_seconds(battle, 600.0);
  REQUIRE(battle.ship(kTarget).active());
  CHECK(battle.ship(kTarget).gauge_fraction(Gauge::kCrew) == Approx(0.5).margin(0.001));
}

TEST_CASE("a party that fails still kills people and wrecks a machine") {
  sim::Scenario scenario = truce();
  scenario.rules.boarding.max_odds = 0.05;
  scenario.rules.condition.repair_seconds = 1e9;
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
  std::optional<Gauge> wrecked;
  for (int i = 0; i < 40; ++i) {
    battle.step();
    for (const sim::Event& event : battle.events()) {
      if (event.kind == EventKind::kBoardingLost) wrecked = event.gauge;
    }
  }
  const sim::Ship& target = battle.ship(kTarget);
  const sim::BoardingRules& rules = scenario.rules.boarding;
  REQUIRE(wrecked);
  CHECK(is_machinery(*wrecked));
  CHECK(target.gauge_fraction(*wrecked) == Approx(1.0 - rules.sabotage).margin(0.001));
  CHECK(target.gauge_fraction(Gauge::kDefenders) == Approx(1.0 - rules.defenders_killed));
  CHECK(target.gauge_fraction(Gauge::kCrew) == Approx(1.0 - rules.crew_killed).margin(0.002));
}

TEST_CASE("losing defenders makes a ship easier to board, and losing all of them leaves it open") {
  const sim::Scenario scenario = truce();
  sim::Ship ship = sim::Battle(scenario, sim::Random(1)).ship(kTarget);
  const double full = boarding_odds(ship, scenario.rules);
  // As hard as it was before defenders were counted.
  CHECK(full ==
        Approx(scenario.rules.boarding.base_odds - ship.ship_class.boarding_defense));
  ship.gauges[Gauge::kDefenders] *= 0.5;
  const double half = boarding_odds(ship, scenario.rules);
  CHECK(half > full);
  ship.gauges[Gauge::kDefenders] = 0.0;
  ship.failed[Gauge::kDefenders] = true;
  CHECK(boarding_odds(ship, scenario.rules) > half);
  CHECK(boarding_odds(ship, scenario.rules) == scenario.rules.boarding.max_odds);
}

TEST_CASE("arming crew trades hands for defenders, until too few are left") {
  sim::Scenario scenario = truce();
  scenario.rules.boarding.max_odds = 0.05;
  scenario.rules.boarding.defenders_killed = 1.0;
  scenario.rules.boarding.crew_killed = 0.0;
  scenario.rules.people.recruit_seconds = 1e9;
  scenario.rules.people.arm_worth = 0.33;  // Too little to complete the defenders.
  sim::Battle battle(scenario, sim::Random(1));
  REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
  run_seconds(battle, 2.0);
  const sim::Ship& target = battle.ship(kTarget);
  REQUIRE(target.failed[Gauge::kDefenders]);
  const double morale = target.gauges[Gauge::kMorale];

  const sim::PeopleRules& rules = scenario.rules.people;
  REQUIRE(battle.submit(sim::ArmCrew{kTarget}) == CommandResult::kAccepted);
  CHECK(target.gauge_fraction(Gauge::kCrew) == Approx(1.0 - rules.arm_share).margin(0.001));
  const double armed = rules.arm_share * rules.arm_worth * target.ship_class.crew;
  CHECK(target.gauge_fraction(Gauge::kDefenders) == Approx(armed / target.ship_class.defenders));
  CHECK_FALSE(target.failed[Gauge::kDefenders]);
  CHECK(target.gauges[Gauge::kMorale] == morale);  // Nobody died.
  sim::Battle next = battle;
  next.step();
  CHECK(std::ranges::any_of(next.events(), [](const sim::Event& event) {
    return event.kind == EventKind::kGaugeRestored && event.gauge == Gauge::kDefenders;
  }));

  CommandResult result = CommandResult::kAccepted;
  while (result == CommandResult::kAccepted) result = battle.submit(sim::ArmCrew{kTarget});
  CHECK(result == CommandResult::kNoCrewToSpare);
  CHECK(target.gauge_fraction(Gauge::kCrew) >= rules.arm_crew_left - 0.001);
  CHECK(battle.submit(sim::ArmCrew{{99}}) == CommandResult::kUnknownShip);
}

TEST_CASE("morale falls with casualties, collapsed shields and lost friends") {
  const auto morale_after = [](auto change) {
    sim::Scenario scenario = duel::side_by_side(kFlankOn);
    sim::ShipClass& target = scenario.ships[kTarget.index].ship_class;
    target.hull = 1e9;
    for (const Gauge gauge : sim::kGauges) {
      if (gauge != Gauge::kMorale) target.gauges[gauge] = 1e9;
    }
    change(scenario);
    sim::Battle battle(scenario, sim::Random(1));
    run_seconds(battle, 120.0);
    return battle.ship(kTarget).gauges[Gauge::kMorale];
  };
  const sim::Scenario plain = duel::side_by_side(kFlankOn);
  const double full = plain.ships[kTarget.index].ship_class.gauges[Gauge::kMorale];
  CHECK(morale_after([](sim::Scenario&) {}) == Approx(full).margin(0.01));
  CHECK(morale_after([](sim::Scenario& s) {
          s.ships[kTarget.index].ship_class.gauges[Gauge::kCrew] = 200.0;
        }) < full);
  CHECK(morale_after([](sim::Scenario& s) {
          s.ships[kTarget.index].ship_class.shield_rating = 0.9;
          s.ships[kTarget.index].ship_class.power_capacity = 10.0;
          s.ships[kTarget.index].ship_class.reactor_output = 0.0;
        }) == Approx(full - plain.rules.people.shields_down).margin(0.01));
  // A friend falls into the planet nearby. Another is too far away to matter.
  const auto lose_friend = [](double news_distance) {
    return [news_distance](sim::Scenario& s) {
      s.rules.people.news_distance = news_distance;
      const ShipId other = add_ship(s, sim::Side::kEnemy, 0.0);
      s.ships[other.index].motion = {{-15.0, 0.0}, {5.0, 0.0}};
      s.ships[other.index].ship_class.max_acceleration *= 0.01;
    };
  };
  CHECK(morale_after(lose_friend(150.0)) ==
        Approx(full - plain.rules.people.friend_lost).margin(0.01));
  CHECK(morale_after(lose_friend(20.0)) == Approx(full).margin(0.01));
}

TEST_CASE("rest restores morale, faster beside a friendly ship, and so do beaten enemies") {
  const auto recovered = [](double friend_distance) {
    sim::Scenario scenario = truce();
    scenario.rules.boarding.max_odds = 0.05;
    scenario.rules.boarding.crew_killed = 0.5;
    if (friend_distance > 0.0) add_ship(scenario, sim::Side::kEnemy, friend_distance);
    sim::Battle battle(scenario, sim::Random(1));
    REQUIRE(battle.submit(sim::SendBoardingParty{kShooter, kTarget}) == CommandResult::kAccepted);
    run_seconds(battle, 1.5);
    const double before = battle.ship(kTarget).gauges[Gauge::kMorale];
    run_seconds(battle, 50.0);
    return battle.ship(kTarget).gauges[Gauge::kMorale] - before;
  };
  const sim::PeopleRules rules = truce().rules.people;
  CHECK(recovered(0.0) == Approx(50.0 * rules.rest_per_second).margin(0.1));
  CHECK(recovered(40.0) ==
        Approx(50.0 * rules.rest_per_second * rules.company_bonus).margin(0.1));
  CHECK(recovered(200.0) == Approx(50.0 * rules.rest_per_second).margin(0.1));

  // The shooter is shaken at first, and takes heart when the target gives out.
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  duel::make_fragile(scenario, Gauge::kCrew);
  scenario.rules.people.rest_per_second = 0.0;
  scenario.rules.people.casualties = 0.0;
  scenario.rules.people.enemy_beaten = 10.0;
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 300.0, [&] { return !battle.ship(kTarget).active(); });
  CHECK(battle.ship(kShooter).gauge_fraction(Gauge::kMorale) == 1.0);  // Never above full.
}

TEST_CASE("wounding the enemy stays done after repairs") {
  sim::Scenario scenario = duel::side_by_side(kFlankOn);
  scenario.objective = sim::Objective{};
  scenario.objective->kind = sim::ObjectiveKind::kWound;
  scenario.objective->share = 0.15;
  const sim::ShipClass armed = scenario.ships[kShooter.index].ship_class;
  duel::make_fragile(scenario, Gauge::kGuns);
  // Its guns fail at the first touch, which leaves the rest of the ship almost unhurt.
  sim::ShipClass& target = scenario.ships[kTarget.index].ship_class;
  target.hull = armed.hull;
  target.batteries = armed.batteries;
  sim::ShipClass& shooter = scenario.ships[kShooter.index].ship_class;
  for (sim::Battery& battery : shooter.batteries) battery.weapon.damage = 2.0;
  shooter.hull = 1e9;
  shooter.gauges[Gauge::kCrew] = 1e9;
  sim::Battle battle(scenario, sim::Random(1));
  run_until(battle, 300.0, [&] { return battle.objective_met(); });
  REQUIRE(battle.objective_met());
  battle.submit(sim::HoldRange{kShooter, kTarget, 400.0});
  run_seconds(battle, 300.0);
  CHECK(battle.points_lost(sim::Side::kEnemy) < scenario.objective->share);
  CHECK(battle.objective_met());
}

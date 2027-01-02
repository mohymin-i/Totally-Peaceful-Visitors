// Plays whole battles and checks that nothing impossible ever happens. Split into several cases so
// that they can run in parallel.

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sim/fleet/scenario_runner.hpp"
#include "sim/survival/endless.hpp"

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
    case ShipStatus::kSurrendered:
    case ShipStatus::kMutinied:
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
    // Ships that were announced since the last tick. They bring their own fighters.
    for (std::size_t i = statuses_.size(); i < battle.ships().size(); ++i) {
      statuses_.push_back(ShipStatus::kNotArrived);
      total_fighters_ += battle.ships()[i].fighters;
    }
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
      for (const sim::Gauge gauge : sim::kGauges) {
        const double left = ship.gauges[gauge];
        if (!(left >= 0.0 && left <= ship.ship_class.gauges[gauge])) {
          return problem("gauge out of range");
        }
        const double enough = gauge == sim::Gauge::kMorale ? battle.rules().people.rally_share
                                                           : battle.rules().condition.restart_share;
        if (ship.failed[gauge] && ship.gauge_fraction(gauge) >= enough) {
          return problem("a repaired gauge does not work");
        }
      }
      if (ship.active() && ship.gauges[sim::Gauge::kCrew] <= 0.0) {
        return problem("works without a crew");
      }
      if (ship.population < 0.0) return problem("fewer than no people");
      if (!ship.active() && ship.unrest != sim::Unrest::kNone) {
        return problem("unrest on a ship that no longer fights");
      }
      if (ship.captives > ship.ship_class.crew + 1e-6) return problem("too many captives");
      if (ship.active() && ship.air_lost &&
          ship.airless_seconds > battle.rules().condition.vital_crew_seconds) {
        return problem("fights on without anyone alive");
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
  // Rare, or there would soon be nobody left to give orders to.
  if (random.uniform(0.0, 1.0) < 0.0007) return sim::Surrender{ship};
  switch (pick(17.0)) {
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
    case 10:
      return sim::SetRepairs{ship, sim::kGauges[pick(sim::kGauges.size())]};
    case 11:
      return sim::ArmCrew{ship};
    case 12:
      return sim::QuellMutiny{ship};
    case 13:
      return sim::SetQuarter{ship, pick(2.0) == 0};
    case 14:
      return sim::PullBack{ship};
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

TEST_CASE("endless visits never reach an impossible state") {
  namespace survival = sim::survival;
  const survival::Content content = survival::load_content(TPV_DATA_DIR);
  for (std::uint64_t seed = 1; seed <= 9; ++seed) {
    survival::Endless endless(content, content.places[seed % content.places.size()],
                              sim::Random(seed));
    sim::ScenarioRunner runner(endless.scenario(), sim::Random(seed));
    Inspector inspector(runner.battle());
    std::string problem;
    while (!survival::has_fallen(runner.battle()) && runner.battle().seconds() < 3600.0 &&
           problem.empty()) {
      endless.update(runner);
      runner.step();
      problem = inspector.find_problem(runner.battle());
    }
    CAPTURE(seed, runner.battle().seconds(), endless.groups());
    CHECK(problem == "");
    CHECK(survival::has_fallen(runner.battle()));
  }
}

TEST_CASE("random orders never reach an impossible state") {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  // Easy boarding, so that seizing ships is exercised too.
  scenario.rules.boarding.range = 60.0;
  scenario.rules.boarding.leash = 90.0;
  scenario.rules.boarding.max_relative_speed = 2.0;
  scenario.rules.boarding.max_target_power = 1.0;
  scenario.rules.boarding.duration_seconds = 10.0;
  scenario.rules.boarding.min_odds = 0.8;
  // Fragile morale, and every kind of reputation in turn.
  scenario.rules.people.casualties *= 4.0;
  scenario.rules.surrender.warning_seconds = 10.0;
  int seized = 0;
  int launched = 0;
  int surrendered = 0;
  int mutinies = 0;
  int quelled = 0;
  int scuttled = 0;
  const auto has_seen_everything = [&] {
    return seized > 0 && launched > 20 && surrendered > 0 && mutinies > 0 && quelled > 0 &&
           scuttled > 0;
  };
  // Some of these are rare, and rounding differs between processors. So 20 battles are always
  // checked, and more only until everything has happened at least once.
  for (std::uint64_t seed = 1; seed <= 20 || (seed <= 80 && !has_seen_everything()); ++seed) {
    const double standing = std::array{0.0, 100.0, -100.0}[seed % 3];
    scenario.standing.opinion = standing;
    scenario.standing.reputation = standing;
    sim::Random orders(seed);
    sim::Battle battle(scenario, sim::Random(seed));
    Inspector inspector(battle);
    std::string problem;
    while (battle.seconds() < 1200.0 && problem.empty()) {
      if (battle.tick() % 10 == 0) battle.submit(random_command(orders));
      battle.step();
      problem = inspector.find_problem(battle);
      for (const sim::Event& event : battle.events()) {
        seized += event.kind == sim::EventKind::kBoardingWon ? 1 : 0;
        launched += event.kind == sim::EventKind::kFightersLaunched ? 1 : 0;
        surrendered += event.kind == sim::EventKind::kSurrendered ? 1 : 0;
        mutinies += event.kind == sim::EventKind::kMutiny ? 1 : 0;
        quelled += event.kind == sim::EventKind::kMutinyQuelled ? 1 : 0;
        scuttled += event.kind == sim::EventKind::kScuttled ? 1 : 0;
      }
      // Random orders rarely name the right ship in time, so half of the mutinies are fought here.
      for (std::size_t i = 0; i < battle.ships().size(); ++i) {
        if (battle.ships()[i].unrest == sim::Unrest::kMutiny && orders.uniform(0.0, 1.0) < 0.001) {
          battle.submit(sim::QuellMutiny{{i}});
        }
      }
    }
    CAPTURE(seed, battle.seconds());
    CHECK(problem == "");
  }
  // Otherwise the test would pass without testing much.
  CAPTURE(seized, launched, surrendered, mutinies, quelled, scuttled);
  CHECK(seized > 0);
  CHECK(launched > 20);
  CHECK(surrendered > 0);
  CHECK(mutinies > 0);
  CHECK(quelled > 0);
  CHECK(scuttled > 0);
}

namespace {

// Three cruisers on each side, facing each other in open space without an objective.
sim::Scenario even_fight() {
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
  return scenario;
}

bool fighting(const sim::Battle& battle, sim::Side side) {
  return std::ranges::any_of(battle.ships(), [&](const sim::Ship& ship) {
    return ship.side == side && ship.active();
  });
}

}  // namespace

TEST_CASE("the side that first loses a gauge can still win") {
  // Otherwise the first good hit would decide every battle. The side that is losing already tends
  // to be hurt first: it wins about 30% of these fights even if failures have no effect at all.
  const sim::Scenario scenario = even_fight();
  sim::CommanderRules rules = scenario.rules.commander;
  rules.guard_radius = 1e6;  // Hunt everywhere.
  constexpr int kBattles = 400;  // Fewer vary by several points from one set of seeds to another.
  int decided = 0;
  int comebacks = 0;
  for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
    sim::Battle battle(scenario, sim::Random(seed));
    sim::Commander left(sim::Side::kPlayer, sim::Plan::kGuard, rules);
    sim::Commander right(sim::Side::kEnemy, sim::Plan::kGuard, rules);
    std::optional<sim::Side> first_hurt;
    while (fighting(battle, sim::Side::kPlayer) && fighting(battle, sim::Side::kEnemy) &&
           battle.seconds() < 2400.0) {
      left.update(battle);
      right.update(battle);
      battle.step();
      for (const sim::Event& event : battle.events()) {
        if (event.kind == sim::EventKind::kGaugeFailed && !first_hurt) {
          first_hurt = battle.ship(event.ship).side;
        }
      }
    }
    const bool player_left = fighting(battle, sim::Side::kPlayer);
    if (!first_hurt || player_left == fighting(battle, sim::Side::kEnemy)) continue;
    ++decided;
    comebacks += (*first_hurt == sim::Side::kPlayer) == player_left ? 1 : 0;
  }
  CAPTURE(decided, comebacks);
  CHECK(decided > kBattles / 2);
  CHECK(comebacks >= decided * 20 / 100);
}

TEST_CASE("a fleet that rests worn ships beats an equal fleet that does not") {
  const sim::Scenario scenario = even_fight();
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
    while (fighting(battle, sim::Side::kPlayer) && fighting(battle, sim::Side::kEnemy) &&
           battle.seconds() < 2400.0) {
      left.update(battle);
      right.update(battle);
      battle.step();
    }
    if (fighting(battle, rester)) ++wins;
  }
  CHECK(wins >= 58);
}

TEST_CASE("catching a stronger fleet in crossfire beats meeting it head-on") {
  // Positioning must matter. It pays most when outgunned: with more ships, head-on works as well.
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "stern_letter");
  constexpr int kBattles = 100;
  constexpr double kSwingRange = 110.0;
  const auto victories = [&](bool pincer) {
    int count = 0;
    for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
      sim::ScenarioRunner runner(scenario, sim::Random(seed));
      sim::Battle& battle = runner.battle();
      while (!runner.finished()) {
        runner.step();
        const sim::Ship& cruiser = battle.ship({0});
        if (!pincer || battle.tick() % 40 != 1 || !cruiser.active()) continue;
        // The frigates keep to their own side of whatever they fight, far enough around it from
        // the cruiser for crossfire. They stay wide until they are nearly there.
        for (const ShipId id : {ShipId{1}, ShipId{2}}) {
          const sim::Ship& ship = battle.ship(id);
          if (!ship.active() || !ship.target) continue;
          const sim::Ship& prey = battle.ship(*ship.target);
          const auto* order = std::get_if<sim::RangeOrder>(&ship.order);
          if (!prey.active() || !prey.can_maneuver() || prey.target == id || !order ||
              order->target != *ship.target) {
            continue;
          }
          const sim::Vec2 offset = ship.motion.position - prey.motion.position;
          const double bearing = sim::angle_of(offset);
          const double cruiser_bearing =
              sim::angle_of(cruiser.motion.position - prey.motion.position);
          const double apart = sim::angle_difference(cruiser_bearing, bearing);
          const double wanted =
              std::max(std::abs(apart), battle.rules().power.crossfire_angle + 0.25);
          const double left = std::copysign(wanted, apart) - apart;
          const double range = std::abs(left) > 1.0
                                   ? std::max(order->range, std::min(length(offset), kSwingRange))
                                   : order->range;
          const double next = bearing + std::clamp(left, -0.6, 0.6);
          const sim::Vec2 direction{std::cos(next), std::sin(next)};
          battle.submit(sim::SetCourse{id, {prey.motion.position + direction * range}, {}});
        }
      }
      if (battle.score() > 0.0) ++count;
    }
    return count;
  };
  const int head_on = victories(false);
  const int surrounding = victories(true);
  CAPTURE(head_on, surrounding);
  CHECK(surrounding >= head_on + 10);
}

namespace {

// Average score of automated battles in which the player's side uses `tactic`.
double mean_score(sim::Tactic tactic) {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "supply_station");
  constexpr int kBattles = 100;
  double total = 0.0;
  for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(seed), sim::PlayerControl::kAutomatic, tactic);
    while (!runner.finished()) runner.step();
    total += runner.battle().score();
  }
  return total / kBattles;
}

}  // namespace

// Milestone 1 asks that winning takes positioning and rotation. These guard the tuning.
TEST_CASE("luring guards away beats fighting under the station's guns") {
  CHECK(mean_score(sim::Tactic::kStandard) > mean_score(sim::Tactic::kBrawl) + 15.0);
}

TEST_CASE("rushing a station that must be held does not pay") {
  CHECK(mean_score(sim::Tactic::kRush) < 0.0);
}

TEST_CASE("rotating worn ships beats fighting on") {
  CHECK(mean_score(sim::Tactic::kStandard) > mean_score(sim::Tactic::kNoRotation));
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

namespace {

// The enemy keeps its ships and rules at every level, so only better play can make it harder.
void check_difficulties(const char* scenario_name) {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, scenario_name);
  constexpr int kBattles = 80;
  // More, because a limit on rare wins needs a larger sample than an average score.
  constexpr int kHardestBattles = 100;
  std::vector<double> scores;
  int victories = 0;  // At the last level.
  const auto levels = sim::load_difficulties(TPV_DATA_DIR);
  for (const sim::Difficulty& level : levels) {
    const int battles = &level == &levels.back() ? kHardestBattles : kBattles;
    double total = 0.0;
    victories = 0;
    for (std::uint64_t seed = 1; seed <= static_cast<std::uint64_t>(battles); ++seed) {
      sim::ScenarioRunner runner(scenario, sim::Random(seed), sim::PlayerControl::kAutomatic,
                                 sim::Tactic::kStandard, level.commander);
      while (!runner.finished()) runner.step();
      total += runner.battle().score();
      victories += runner.battle().score() > 0.0 ? 1 : 0;
    }
    scores.push_back(total / battles);
  }
  CAPTURE(scores, victories);
  REQUIRE(scores.size() == 5);
  // Neighboring levels may be close in some battles. Chance decides the rest of this margin.
  constexpr double kMargin = 8.0;
  for (std::size_t i = 1; i < scores.size(); ++i) CHECK(scores[i] < scores[i - 1] + kMargin);
  CHECK(scores.front() > scores[2]);
  CHECK(scores[2] > scores.back());
  CHECK(scores.front() > scores.back() + 40.0);
  CHECK(victories <= kHardestBattles / 5);
}

}  // namespace

// Separate cases, so that they run in parallel.
TEST_CASE("difficulties are in order in supply_station") { check_difficulties("supply_station"); }
TEST_CASE("difficulties are in order in demolition") { check_difficulties("demolition"); }
TEST_CASE("difficulties are in order in house_guests") { check_difficulties("house_guests"); }
TEST_CASE("difficulties are in order in scheduling_conflict") {
  check_difficulties("scheduling_conflict");
}
TEST_CASE("difficulties are in order in stern_letter") { check_difficulties("stern_letter"); }

namespace {

// The automatic player must win some battles at Normal, and nearly all of the first steps.
void check_winnable(const char* scenario_name, int least, int most) {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, scenario_name);
  constexpr int kBattles = 60;
  int victories = 0;
  double longest = 0.0;
  for (std::uint64_t seed = 1; seed <= kBattles; ++seed) {
    sim::ScenarioRunner runner(scenario, sim::Random(seed));
    while (!runner.finished()) runner.step();
    victories += runner.battle().score() > 0.0 ? 1 : 0;
    longest = std::max(longest, runner.battle().seconds());
  }
  CAPTURE(scenario_name, victories, longest);
  CHECK(victories >= least);
  CHECK(victories <= most);
  CHECK(longest <= 1500.0);
}

}  // namespace

TEST_CASE("the first steps are easy") {
  for (const char* name : {"opening_remarks", "parking_violation", "lost_property"}) {
    check_winnable(name, 57, 60);
  }
}
TEST_CASE("skirmishes can be won and lost") {
  for (const char* name : {"small_print", "light_touch", "double_booking", "grand_opening"}) {
    check_winnable(name, 6, 57);
  }
}
TEST_CASE("missions can be won and lost") {
  for (const char* name : {"debt_collection", "safe_conduct", "open_house"}) {
    check_winnable(name, 6, 58);
  }
}
TEST_CASE("large missions can be won and lost") {
  for (const char* name : {"hostile_takeover", "parting_words"}) check_winnable(name, 6, 57);
}

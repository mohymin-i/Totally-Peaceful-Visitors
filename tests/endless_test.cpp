// The wave of survival that never ends, and what it needs from battles: ships that join late.

#include "sim/survival/endless.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

#include "sim/fleet/points.hpp"
#include "tools/automatic_host.hpp"

namespace {

namespace survival = sim::survival;
using sim::Side;
using sim::ShipStatus;

const survival::Content& content() {
  static const survival::Content loaded = survival::load_content(TPV_DATA_DIR);
  return loaded;
}

survival::Endless start(std::uint64_t seed = 1, const survival::Content& data = content()) {
  return {data, data.places.front(), sim::Random(seed)};
}

// A battle in which nobody gives the player's ships any orders.
sim::ScenarioRunner battle_of(const survival::Endless& endless) {
  return {endless.scenario(), sim::Random(1), sim::PlayerControl::kHuman};
}

void run(survival::Endless& endless, sim::ScenarioRunner& runner, double seconds) {
  const double end = runner.battle().seconds() + seconds;
  while (runner.battle().seconds() < end) {
    endless.update(runner);
    runner.step();
  }
}

void surrender_visitors(sim::Battle& battle) {
  for (std::size_t i = 0; i < battle.ships().size(); ++i) {
    if (battle.ships()[i].side == Side::kEnemy && battle.ships()[i].active()) {
      REQUIRE(battle.submit(sim::Surrender{{i}}) == sim::CommandResult::kAccepted);
    }
  }
}

double worth(const survival::Party& party) {
  double total = 0.0;
  for (const survival::Visitor& ship : party.ships) {
    total += sim::full_points(survival::outfitted(content(), ship.ship_class, ship.fittings),
                              content().rules.points);
  }
  return total;
}

// The first `count` groups, as fast as they can be called.
std::vector<survival::Party> first_groups(std::uint64_t seed, int count) {
  survival::Content data = content();
  data.endless.gap_seconds = 0.1;
  data.endless.least_gap_seconds = 0.1;
  data.endless.most_present = 10000;
  survival::Endless endless = start(seed, data);
  sim::ScenarioRunner runner = battle_of(endless);
  std::vector<survival::Party> groups;
  while (static_cast<int>(groups.size()) < count) {
    endless.update(runner);
    if (endless.groups() > static_cast<int>(groups.size())) groups.push_back(endless.last_group());
    runner.step();
  }
  return groups;
}

}  // namespace

TEST_CASE("a ship can be announced while a battle is going on") {
  const survival::Endless endless = start();
  const sim::Scenario scenario = endless.scenario();
  sim::Battle battle(scenario, sim::Random(1));
  battle.step();
  const std::size_t before = battle.ships().size();
  sim::ShipSetup guest = scenario.ships[1];
  guest.name = "Plus One";
  guest.side = Side::kEnemy;
  // Out of reach, so that nobody fires.
  guest.motion.position = scenario.ships[0].motion.position + sim::Vec2{0.0, 150.0};
  guest.arrives_at_seconds = 5.0;
  battle.expect(guest);
  guest.name = "Fashionably Late";
  guest.arrives_at_seconds = 0.0;
  battle.expect(guest);

  REQUIRE(battle.ships().size() == before + 2);
  CHECK(battle.ships()[1].name == scenario.ships[1].name);
  CHECK(battle.ships()[before].status == ShipStatus::kNotArrived);
  battle.step();
  CHECK(battle.ships()[before].status == ShipStatus::kNotArrived);
  CHECK(battle.ships()[before + 1].active());
  REQUIRE(battle.events().size() == 1);
  CHECK(battle.events()[0].kind == sim::EventKind::kArrived);
  while (battle.seconds() < 5.2) battle.step();
  CHECK(battle.ships()[before].active());
  // Whoever is new can be dealt with like anybody else.
  CHECK(battle.submit(sim::SetTarget{{1}, sim::ShipId{before}}) == sim::CommandResult::kAccepted);
  CHECK(battle.predict_paths(5.0, 1.0).size() == before + 2);
}

TEST_CASE("announced ships follow a plan of their own") {
  sim::Scenario scenario = start().scenario();
  scenario.ships.resize(2);  // The station and one cruiser, far away from it.
  const sim::Vec2 station = scenario.ships[0].motion.position;
  scenario.ships[1].motion.position = station + sim::Vec2{-140.0, 0.0};
  scenario.ships[1].motion.velocity = {};
  sim::ShipSetup guest = scenario.ships[1];
  guest.side = Side::kEnemy;
  guest.motion.position = station + sim::Vec2{0.0, 90.0};
  sim::ScenarioRunner runner(scenario, sim::Random(1), sim::PlayerControl::kHuman);
  guest.name = "Bailiff";
  runner.send_enemy(guest, sim::Plan::kRaid);
  guest.name = "Relative";
  runner.send_enemy(guest, sim::Plan::kHunt);
  while (runner.battle().seconds() < 4.0) runner.step();
  const auto prey = [&](std::size_t ship) {
    const auto* order = std::get_if<sim::RangeOrder>(&runner.battle().ships()[ship].order);
    REQUIRE(order != nullptr);
    return order->target;
  };
  CHECK(prey(2) == survival::kStation);
  CHECK(prey(3) == sim::ShipId{1});
}

TEST_CASE("an endless visit starts with one visitor, who is announced first") {
  survival::Endless endless = start();
  sim::ScenarioRunner runner = battle_of(endless);
  const std::size_t own = runner.battle().ships().size();
  CHECK(own == content().first_ships.size() + 1);
  CHECK(endless.groups() == 0);
  run(endless, runner, 1.0);
  CHECK(endless.groups() == 1);
  REQUIRE(runner.battle().ships().size() == own + 1);
  CHECK(runner.battle().ships()[own].status == ShipStatus::kNotArrived);
  CHECK(survival::tally(runner.battle()).present == 0);
  run(endless, runner, content().endless.warning_seconds);
  CHECK(runner.battle().ships()[own].active());
  CHECK(survival::tally(runner.battle()).present == 1);
}

TEST_CASE("groups get larger, stronger and more frequent") {
  const survival::Endless endless = start();
  for (int group = 1; group < 60; ++group) {
    CHECK(endless.limits(group + 1).points > endless.limits(group).points);
    CHECK(endless.limits(group + 1).most_ships >= endless.limits(group).most_ships);
    CHECK(endless.gap_seconds(group + 1) <= endless.gap_seconds(group));
  }
  CHECK(endless.limits(60).most_ships == content().endless.most_ships);
  CHECK(endless.gap_seconds(60) == content().endless.least_gap_seconds);

  const auto sum = [](const std::vector<survival::Party>& groups, std::size_t from, auto count) {
    double total = 0.0;
    for (std::size_t i = from; i < from + 5; ++i) total += count(groups[i]);
    return total;
  };
  const auto ships = [](const survival::Party& party) {
    return static_cast<double>(party.ships.size());
  };
  for (std::uint64_t seed = 1; seed <= 10; ++seed) {
    CAPTURE(seed);
    const auto groups = first_groups(seed, 15);
    for (std::size_t i = 0; i < 3; ++i) {
      REQUIRE(groups[i].ships.size() == 1);
      CHECK(groups[i].ships[0].ship_class == "light_frigate");
    }
    CHECK(sum(groups, 5, ships) > sum(groups, 0, ships));
    CHECK(sum(groups, 10, ships) > sum(groups, 5, ships));
    CHECK(sum(groups, 5, worth) > 1.5 * sum(groups, 0, worth));
    CHECK(sum(groups, 10, worth) > 1.5 * sum(groups, 5, worth));
  }
}

TEST_CASE("the ships of a group arrive one by one") {
  survival::Content data = content();
  data.endless.more_ships = 5.0;
  data.endless.first_points = 1000.0;
  data.endless.visitors = {"bailiffs"};
  survival::Endless endless = start(1, data);
  sim::ScenarioRunner runner = battle_of(endless);
  run(endless, runner, data.endless.gap_seconds + 5.0);  // Just after the second group is called.
  REQUIRE(endless.groups() == 2);
  std::vector<double> times;
  for (const sim::Ship& ship : runner.battle().ships()) {
    if (ship.status == ShipStatus::kNotArrived) times.push_back(ship.arrives_at_seconds);
  }
  REQUIRE(times.size() > 2);
  for (std::size_t i = 1; i < times.size(); ++i) {
    CHECK(times[i] - times[i - 1] == data.endless.stagger_seconds);
  }
}

TEST_CASE("visitors appear at safe places, and no two share a name") {
  for (const survival::Place& place : content().places) {
    survival::Content data = content();
    data.endless.gap_seconds = 0.1;
    data.endless.least_gap_seconds = 0.1;
    data.endless.most_present = 10000;
    survival::Endless endless(data, place, sim::Random(3));
    sim::ScenarioRunner runner = battle_of(endless);
    while (endless.groups() < 40) {
      endless.update(runner);
      runner.step();
    }
    CAPTURE(place.id);
    std::set<std::string> names;
    for (const sim::Ship& ship : runner.battle().ships()) {
      CAPTURE(ship.name);
      CHECK(names.insert(ship.name).second);
      if (ship.side == Side::kPlayer) continue;
      CHECK(sim::boundary_share(place.bodies, ship.motion.position) < 0.95);
      for (const sim::Body& body : place.bodies) {
        CHECK(length(ship.motion.position - body.position) > 1.2 * body.radius);
      }
    }
    // More than there are names in the data, so some have been used again with a number.
    CHECK(names.size() > content().visitor_names.size() + 10);
  }
}

TEST_CASE("the next group comes at once when everybody is beaten") {
  survival::Endless endless = start();
  sim::ScenarioRunner runner = battle_of(endless);
  run(endless, runner, content().endless.warning_seconds + 1.0);
  REQUIRE(endless.groups() == 1);
  surrender_visitors(runner.battle());
  run(endless, runner, 0.1);
  CHECK(endless.groups() == 2);
  const survival::EndlessTally tally = survival::tally(runner.battle());
  CHECK(tally.beaten == 1);
  CHECK(tally.present == 0);
}

TEST_CASE("groups wait while too many visitors are here") {
  survival::Content data = content();
  data.endless.most_present = data.endless.most_ships = 1;
  survival::Endless endless = start(1, data);
  sim::ScenarioRunner runner = battle_of(endless);
  run(endless, runner, content().endless.warning_seconds + 1.0);
  // Long after the second group would be due, unless the first has been beaten by then.
  while (runner.battle().seconds() < 200.0 && survival::tally(runner.battle()).present == 1) {
    CHECK(endless.groups() == 1);
    run(endless, runner, 5.0);
  }
}

TEST_CASE("an endless visit ends when the station falls or nobody is left") {
  const sim::Scenario scenario = start().scenario();
  sim::Battle battle(scenario, sim::Random(1));
  battle.step();
  CHECK_FALSE(survival::has_fallen(battle));  // Nobody has come yet, which is no reason to stop.
  sim::Battle alone = battle;
  REQUIRE(battle.submit(sim::Surrender{survival::kStation}) == sim::CommandResult::kAccepted);
  CHECK(survival::has_fallen(battle));
  for (std::size_t i = 1; i < alone.ships().size(); ++i) {
    CHECK_FALSE(survival::has_fallen(alone));
    REQUIRE(alone.submit(sim::Surrender{{i}}) == sim::CommandResult::kAccepted);
  }
  CHECK(survival::has_fallen(alone));
}

TEST_CASE("the same seed brings the same endless visit") {
  const auto play = [](std::uint64_t seed) {
    survival::Endless endless = start(seed);
    sim::ScenarioRunner runner(endless.scenario(), sim::Random(seed));
    run(endless, runner, 400.0);
    return runner.battle().state_hash();
  };
  CHECK(play(4) == play(4));
  CHECK(play(4) != play(5));
}

TEST_CASE("an endless visit presses hard, but not from the start") {
  const auto levels = sim::load_difficulties(TPV_DATA_DIR);
  const auto normal = std::ranges::find(levels, "normal", &sim::Difficulty::id);
  std::vector<double> minutes;
  for (std::uint64_t seed = 1; seed <= 15; ++seed) {
    const auto& place = content().places[seed % content().places.size()];
    const EndlessVisit visit = play_endless(content(), place, normal->commander, seed, 3600.0);
    minutes.push_back(visit.seconds / 60.0);
    CHECK(visit.most_present >= 3);
    CHECK(visit.most_present <= content().endless.most_present);
  }
  std::ranges::sort(minutes);
  CHECK(minutes.front() > 6.0);
  CHECK(minutes[minutes.size() / 2] > 8.0);
  CHECK(minutes[minutes.size() / 2] < 15.0);
  CHECK(minutes.back() < 30.0);
}

TEST_CASE("endless tuning that makes no sense is refused") {
  namespace fs = std::filesystem;
  const fs::path folder = fs::temp_directory_path() / "tpv_endless_test";
  fs::remove_all(folder);
  fs::copy(TPV_DATA_DIR, folder, fs::copy_options::recursive);
  std::stringstream original;
  original << std::ifstream(folder / "survival.json").rdbuf();
  // Puts another value for a key into the part about endless visits.
  const auto load_with = [&](const std::string& key, const std::string& value) {
    std::string text = original.str();
    const std::size_t name = text.find('"' + key + '"', text.find("\"endless\""));
    REQUIRE(name != std::string::npos);
    const std::size_t from = text.find(':', name) + 1;
    const std::size_t to = text[text.find_first_not_of(' ', from)] == '[' ? text.find(']', from) + 1
                                                                          : text.find(',', from);
    std::ofstream(folder / "survival.json") << text.replace(from, to - from, value);
    return survival::load_content(folder);
  };
  CHECK(load_with("growth", "1.3").endless.growth == 1.3);
  CHECK_THROWS(load_with("growth", "0.9"));
  CHECK_THROWS(load_with("first_points", "-5"));
  CHECK_THROWS(load_with("gap_shrink", "1.5"));
  CHECK_THROWS(load_with("most_ships", "0"));
  CHECK_THROWS(load_with("most_present", "2"));  // Fewer than one group can have.
  CHECK_THROWS(load_with("warning_seconds", "-1"));
  CHECK_THROWS(load_with("visitors", "[]"));
  CHECK_THROWS(load_with("visitors", "[\"salesmen\", \"nobody\"]"));
  CHECK_THROWS(load_with("visitors", "[\"landlord\"]"));  // Nobody could come first.
  fs::remove_all(folder);
}

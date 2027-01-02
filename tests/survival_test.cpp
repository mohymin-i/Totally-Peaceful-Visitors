// Survival: waves of visitors, and the lulls between them.

#include "sim/survival/survival.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <functional>
#include <string>
#include <vector>

#include "sim/fleet/scenario_runner.hpp"
#include "sim/fleet/surrender.hpp"
#include "sim/survival/save.hpp"
#include "tools/automatic_host.hpp"

namespace {

namespace survival = sim::survival;
using Catch::Matchers::WithinAbs;
using sim::Gauge;
using sim::ShipId;
using sim::Side;
using survival::Fate;
using survival::Phase;
using survival::Result;
using survival::VisitStatus;

constexpr std::size_t kStation = 0;
constexpr std::size_t kCruiser = 1;
constexpr std::size_t kFrigate = 2;

const survival::Content& content() {
  static const survival::Content loaded = survival::load_content(TPV_DATA_DIR);
  return loaded;
}

survival::Survival start(std::uint64_t seed = 1) {
  return {content(), content().places.front(), "normal", sim::Random(seed)};
}

// A run that starts out differently.
survival::Survival with_state(const std::function<void(survival::State&)>& change) {
  survival::State state = start().state();
  change(state);
  return {content(), state};
}

survival::Survival rich() {
  return with_state([](survival::State& state) { state.materiel = 1e4; });
}

std::size_t first_visitor(const survival::Survival& run) { return run.state().ships.size(); }

// The battle against the first party, with every visitor giving up at once.
sim::Battle cleared(survival::Survival& run) {
  REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
  sim::Scenario scenario = run.scenario();
  for (sim::ShipSetup& ship : scenario.ships) ship.arrives_at_seconds = 0.0;
  sim::Battle battle(scenario, sim::Random(1));
  for (std::size_t i = first_visitor(run); i < battle.ships().size(); ++i) {
    REQUIRE(battle.submit(sim::Surrender{{i}}) == sim::CommandResult::kAccepted);
  }
  return battle;
}

// The battle against the first party, in which the cruiser seizes one of the visitors.
sim::Battle seizing(survival::Survival& run, const std::string& name) {
  REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
  sim::Scenario scenario = run.scenario();
  scenario.start_scatter = 0.0;
  for (sim::ShipSetup& ship : scenario.ships) ship.arrives_at_seconds = 0.0;
  const auto target = std::ranges::find(scenario.ships, name, &sim::ShipSetup::name);
  REQUIRE(target != scenario.ships.end());
  const ShipId visitor{static_cast<std::size_t>(target - scenario.ships.begin())};
  target->motion = scenario.ships[kCruiser].motion;
  target->motion.position.x += 3.0;
  sim::Battle battle(scenario, sim::Random(1));
  for (std::size_t i = first_visitor(run); i < battle.ships().size(); ++i) {
    REQUIRE(battle.submit(sim::Surrender{{i}}) == sim::CommandResult::kAccepted);
  }
  REQUIRE(battle.submit(sim::HoldRange{{kCruiser}, visitor, 3.0}) ==
          sim::CommandResult::kAccepted);
  REQUIRE(battle.submit(sim::SendBoardingParty{{kCruiser}, visitor}) ==
          sim::CommandResult::kAccepted);
  while (battle.ship(visitor).status != sim::ShipStatus::kSeized && battle.seconds() < 300.0) {
    battle.step();
  }
  REQUIRE(battle.ship(visitor).status == sim::ShipStatus::kSeized);
  return battle;
}

Fate fate(const survival::Report& report, const std::string& name) {
  const auto ship = std::ranges::find(report.ships, name, &survival::ShipReport::name);
  REQUIRE(ship != report.ships.end());
  return ship->fate;
}

}  // namespace

TEST_CASE("a run begins with a station, a fleet and somebody at the door") {
  const auto run = start();
  const survival::State& state = run.state();
  CHECK(state.wave == 1);
  CHECK(state.phase == Phase::kLull);
  REQUIRE(state.ships.size() == 4);
  CHECK(run.outfitted(state.ships[kStation]).max_acceleration == 0.0);
  for (const auto& ship : state.ships) CHECK(run.repair_price(ship) == 0.0);
  CHECK(state.offers.size() == 3);
  REQUIRE(state.parties.size() == 2);
  CHECK(state.parties[0].kind != state.parties[1].kind);
  CHECK_FALSE(start(2).state().parties[0].ships[0].name == state.parties[0].ships[0].name);
}

TEST_CASE("each kind of visitor can be received anywhere, in any wave") {
  for (const survival::Place& place : content().places) {
    for (const survival::VisitorKind& kind : content().visitors) {
      for (const int wave : {1, 8, 15, 30}) {
        INFO(place.id << ", " << kind.id << ", wave " << wave);
        // The only one who can come.
        survival::Content data = content();
        data.visitors = {kind};
        data.visitors[0].every = 0;
        data.visitors[0].from_wave = 1;
        data.tuning.parties = 1;
        survival::Survival before(data, place, "normal", sim::Random(1));
        if (wave > 1) {
          survival::State state = before.state();
          state.wave = wave - 1;
          before = survival::Survival(data, state);
          const sim::Battle battle = cleared(before);
          before.conclude(battle);
        }
        REQUIRE(before.state().wave == wave);
        const survival::Party& party = before.state().parties.front();
        REQUIRE(party.kind == kind.id);
        REQUIRE(before.submit(survival::Receive{0}) == Result::kAccepted);
        const sim::Scenario scenario = before.scenario();
        CHECK(scenario.ships.size() == before.state().ships.size() + party.ships.size());
        sim::Battle visit(scenario, sim::Random(3));  // Checks every start.
        CHECK(survival::visit_status(visit, 720.0) == VisitStatus::kUnderway);

        // As strong as the wave should be, unless one ship is already more than that or no more
        // may come.
        const double wanted = before.usual_points(wave) * kind.points;
        const double got = before.worth(party);
        const bool crowded =
            party.ships.size() == static_cast<std::size_t>(data.tuning.most_visitors);
        CHECK((got < 1.15 * wanted || party.ships.size() == 1));
        CHECK((got > 0.55 * wanted || crowded));
      }
    }
  }
}

TEST_CASE("nobody falls into a planet by waiting for visitors") {
  for (const survival::Place& place : content().places) {
    INFO(place.id);
    survival::State state = start().state();
    state.place = place;
    while (state.ships.size() < 7) {
      state.ships.push_back(state.ships[kFrigate]);
      state.ships.back().name += " " + std::to_string(state.ships.size());
    }
    survival::Survival run(content(), state);
    REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
    sim::Scenario scenario = run.scenario();
    std::erase_if(scenario.ships,
                  [](const sim::ShipSetup& ship) { return ship.side == Side::kEnemy; });
    scenario.objective.reset();
    sim::Battle battle(scenario, sim::Random(1));
    while (battle.seconds() < content().tuning.visiting_seconds) battle.step();
    const sim::Vec2 station = battle.ships()[kStation].motion.position;
    CHECK_THAT(length(station), WithinAbs(length(place.station), 6.0));
    for (const sim::Ship& ship : battle.ships()) CHECK(ship.active());
  }
}

TEST_CASE("the landlord comes alone, every fifth wave") {
  survival::Survival run = with_state([](survival::State& state) { state.wave = 3; });
  std::vector<std::size_t> parties;
  std::vector<bool> landlords;
  for (int i = 0; i < 7; ++i) {
    const sim::Battle battle = cleared(run);
    run.conclude(battle);
    parties.push_back(run.state().parties.size());
    landlords.push_back(run.state().parties.front().kind == "landlord");
  }
  CHECK(parties == std::vector<std::size_t>{2, 1, 2, 2, 2, 2, 1});
  CHECK(landlords == std::vector<bool>{false, true, false, false, false, false, true});
}

TEST_CASE("surviving a wave pays, and brings the next one") {
  auto run = start();
  const double before = run.state().materiel;
  const sim::Battle battle = cleared(run);
  const std::size_t visitors = battle.ships().size() - run.state().ships.size();
  CHECK(survival::visit_status(battle, 720.0) == VisitStatus::kCleared);
  CHECK_FALSE(survival::visit_over(battle, 720.0));  // There may be prizes to take.
  CHECK(run.submit(survival::Hire{}) == Result::kNotNow);
  const survival::Report report = run.conclude(battle);
  CHECK(report.status == VisitStatus::kCleared);
  CHECK(report.wage > 0.0);
  CHECK(report.salvage > 0.0);
  CHECK_THAT(run.state().materiel, WithinAbs(before + report.wage + report.salvage, 1e-9));
  CHECK(run.state().wave == 2);
  CHECK(run.state().phase == Phase::kLull);
  CHECK(run.state().tally.beaten == static_cast<int>(visitors));
  CHECK(run.state().tally.lost == 0);
  CHECK_THROWS(run.conclude(battle));
}

TEST_CASE("a battle that is still going on cannot be concluded") {
  auto run = start();
  CHECK_THROWS(run.scenario());
  REQUIRE(run.submit(survival::Receive{1}) == Result::kAccepted);
  const sim::Battle battle(run.scenario(), sim::Random(1));
  CHECK_THROWS(run.conclude(battle));
}

TEST_CASE("visitors go home when visiting hours are over") {
  auto run = start();
  REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
  sim::Scenario scenario = run.scenario();
  for (sim::ShipSetup& ship : scenario.ships) ship.ship_class.batteries.clear();
  scenario.objective.reset();
  sim::Battle battle(scenario, sim::Random(1));
  while (battle.seconds() < content().tuning.visiting_seconds) {
    CHECK_FALSE(survival::visit_over(battle, content().tuning.visiting_seconds));
    for (int i = 0; i < 200; ++i) battle.step();
  }
  CHECK(survival::visit_over(battle, content().tuning.visiting_seconds));
  const survival::Report report = run.conclude(battle);
  CHECK(report.status == VisitStatus::kOutlasted);
  CHECK(report.salvage == 0.0);
  CHECK(report.wage > 0.0);
  CHECK(report.ships.back().fate == Fate::kEscaped);
  CHECK(run.state().tally.beaten == 0);
}

TEST_CASE("damage lasts, and ships that were put out of action are towed home") {
  auto run = with_state([](survival::State& state) {
    state.ships[kCruiser].condition.hull *= 0.5;
    state.ships[kCruiser].condition.fighters = 7.0;
    state.ships[kFrigate].condition.gauges[Gauge::kMorale] = 1.0;
    state.ships[kFrigate].condition.gauges[Gauge::kGuns] = 1.0;
  });
  sim::Battle battle = cleared(run);
  CHECK_THAT(battle.ships()[kCruiser].hull_fraction(), WithinAbs(0.5, 1e-9));
  REQUIRE(battle.submit(sim::Surrender{{kFrigate}}) == sim::CommandResult::kAccepted);
  const survival::Report report = run.conclude(battle);
  CHECK(fate(report, "Kind Regards") == Fate::kSafe);
  CHECK(fate(report, "Mild Concern") == Fate::kRecovered);
  const auto& ships = run.state().ships;
  REQUIRE(ships.size() == 4);
  CHECK_THAT(ships[kCruiser].condition.hull / run.outfitted(ships[kCruiser]).hull,
             WithinAbs(0.5, 1e-9));
  CHECK(ships[kCruiser].condition.fighters == 7.0);
  // A quiet hour steadies the crew and lets it fix what can be fixed without a dock.
  const sim::ShipClass frigate = run.outfitted(ships[kFrigate]);
  CHECK(ships[kFrigate].condition.gauges[Gauge::kMorale] == frigate.gauges[Gauge::kMorale]);
  CHECK_THAT(ships[kFrigate].condition.gauges[Gauge::kGuns],
             WithinAbs(0.8 * frigate.gauges[Gauge::kGuns], 1e-9));
}

TEST_CASE("the run ends when the station falls") {
  auto run = start();
  sim::Battle battle = cleared(run);
  REQUIRE(battle.submit(sim::Surrender{{kStation}}) == sim::CommandResult::kAccepted);
  CHECK(survival::visit_over(battle, 720.0));
  const survival::Report report = run.conclude(battle);
  CHECK(report.status == VisitStatus::kLost);
  CHECK(report.wage == 0.0);
  CHECK(run.state().phase == Phase::kOver);
  CHECK(run.state().wave == 1);
  CHECK(run.submit(survival::Receive{0}) == Result::kNotNow);
}

TEST_CASE("the run ends when nobody is left to defend the station") {
  auto run = start();
  REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
  sim::Battle battle(run.scenario(), sim::Random(1));
  for (std::size_t i = 1; i < run.state().ships.size(); ++i) {
    REQUIRE(battle.submit(sim::Surrender{{i}}) == sim::CommandResult::kAccepted);
  }
  CHECK(survival::visit_status(battle, 720.0) == VisitStatus::kLost);
  CHECK(run.conclude(battle).status == VisitStatus::kLost);
}

TEST_CASE("a seized visitor can join the fleet or be sold") {
  auto run = start();
  const std::string name = run.state().parties[0].ships[0].name;
  const sim::Battle battle = seizing(run, name);
  CHECK(fate(run.conclude(battle), name) == Fate::kPrize);
  CHECK(run.state().tally.seized == 1);
  REQUIRE(run.state().prizes.size() == 1);

  auto sold = run;
  const double price = sold.sale_price(sold.state().prizes[0]);
  const double before = sold.state().materiel;
  REQUIRE(sold.submit(survival::SellPrize{0}) == Result::kAccepted);
  CHECK_THAT(sold.state().materiel, WithinAbs(before + price, 1e-9));

  auto forgotten = run;
  REQUIRE(forgotten.submit(survival::Receive{0}) == Result::kAccepted);
  CHECK(forgotten.state().prizes.empty());
  CHECK_THAT(forgotten.state().materiel, WithinAbs(before + price, 1e-9));

  REQUIRE(run.submit(survival::KeepPrize{0}) == Result::kAccepted);
  CHECK(run.submit(survival::KeepPrize{0}) == Result::kUnknownShip);
  CHECK(run.state().ships.back().name == name);
  REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
  CHECK(run.scenario().ships[4].side == Side::kPlayer);
}

TEST_CASE("a prize is the ship that was seized, whichever group it came with") {
  auto run = with_state([](survival::State& state) {
    survival::Party& party = state.parties[0];
    party.groups = {{0.0, 0.0}, {3.0, 0.0}};
    party.ships = {{"Quick Word", "light_frigate", {}, 0},
                   {"Small Print", "light_frigate", {"flak"}, 1},
                   {"Dress Code", "heavy_cruiser", {"bunks"}, 0}};
  });
  run.conclude(seizing(run, "Dress Code"));
  REQUIRE(run.state().prizes.size() == 1);
  CHECK(run.state().prizes[0].name == "Dress Code");
  CHECK(run.state().prizes[0].ship_class == "heavy_cruiser");
  CHECK(run.state().prizes[0].fittings == std::vector<std::string>{"bunks"});
}

TEST_CASE("repairs cost by the damage, and go as far as the Materiel does") {
  const auto damaged = [](double materiel) {
    return with_state([&](survival::State& state) {
      state.materiel = materiel;
      state.ships[kCruiser].condition.hull *= 0.4;
      state.ships[kCruiser].condition.boarding_craft = 0;
    });
  };
  auto run = damaged(1000.0);
  const double price = run.repair_price(run.state().ships[kCruiser]);
  CHECK(price > 0.0);
  CHECK(run.submit(survival::Repair{kFrigate}) == Result::kNothingToRepair);
  CHECK(run.submit(survival::Repair{9}) == Result::kUnknownShip);
  REQUIRE(run.submit(survival::Repair{kCruiser}) == Result::kAccepted);
  CHECK_THAT(run.state().materiel, WithinAbs(1000.0 - price, 1e-9));
  CHECK(run.state().ships[kCruiser].condition.hull == 900.0);
  CHECK(run.state().ships[kCruiser].condition.boarding_craft == 2);

  auto poor = damaged(price / 2.0);
  REQUIRE(poor.submit(survival::Repair{kCruiser}) == Result::kAccepted);
  CHECK(poor.state().materiel == 0.0);
  CHECK_THAT(poor.state().ships[kCruiser].condition.hull, WithinAbs(0.7 * 900.0, 1e-6));
  CHECK(poor.state().ships[kCruiser].condition.boarding_craft == 1);
  CHECK(poor.submit(survival::Repair{kCruiser}) == Result::kCannotAfford);
}

TEST_CASE("ships can be hired up to a full fleet, and sold down to the last one") {
  auto run = rich();
  for (int i = 0; i < 3; ++i) REQUIRE(run.submit(survival::Hire{}) == Result::kAccepted);
  CHECK(run.submit(survival::Hire{}) == Result::kFleetFull);
  std::vector<std::string> names;
  for (const auto& ship : run.state().ships) names.push_back(ship.name);
  std::ranges::sort(names);
  CHECK(std::ranges::adjacent_find(names) == names.end());

  const double before = run.state().materiel;
  CHECK(run.submit(survival::SellShip{kStation}) == Result::kNotTheStation);
  for (int i = 0; i < 5; ++i) REQUIRE(run.submit(survival::SellShip{1}) == Result::kAccepted);
  CHECK(run.submit(survival::SellShip{1}) == Result::kLastShip);
  CHECK(run.state().materiel > before);

  auto trader = rich();
  REQUIRE(trader.submit(survival::Hire{}) == Result::kAccepted);
  REQUIRE(trader.submit(survival::SellShip{4}) == Result::kAccepted);
  CHECK(trader.state().materiel < 1e4);
  auto poor = with_state([](survival::State& state) { state.materiel = 1.0; });
  CHECK(poor.submit(survival::Hire{}) == Result::kCannotAfford);
}

TEST_CASE("every fitting improves the ship that gets it") {
  for (const survival::Fitting& fitting : content().fittings) {
    INFO(fitting.id);
    auto run = with_state([&](survival::State& state) {
      state.materiel = 1e4;
      state.offers = {fitting.id, fitting.id, fitting.id};
      state.ships[kCruiser].condition.hull *= 0.5;
    });
    const double damage = run.repair_price(run.state().ships[kCruiser]);
    const double before = run.state().materiel;
    const sim::ShipClass old = run.outfitted(run.state().ships[kCruiser]);
    REQUIRE(run.submit(survival::Fit{0, kCruiser}) == Result::kAccepted);
    CHECK(run.state().offers.size() == 2);
    CHECK_THAT(before - run.state().materiel, WithinAbs(fitting.price * run.full_worth({
                   "", "heavy_cruiser", {}, {}}), 1e-9));
    const survival::HostShip& ship = run.state().ships[kCruiser];
    const sim::ShipClass now = run.outfitted(ship);
    CHECK(run.full_worth(ship) >= run.full_worth({"", "heavy_cruiser", {}, {}}) - 1e-9);
    CHECK((now.hull > old.hull || now.max_acceleration > old.max_acceleration ||
           now.power_capacity > old.power_capacity || now.reactor_output > old.reactor_output ||
           now.longest_range() > old.longest_range() || now.anti_aircraft > old.anti_aircraft ||
           now.fighters > old.fighters || now.crew > old.crew || now.defenders > old.defenders ||
           now.batteries[0].weapon.reload_seconds < old.batteries[0].weapon.reload_seconds));
    // The new part is not broken, and it repairs nothing else. A larger hull is dearer to mend.
    if (fitting.id != "plating" && fitting.id != "capacitors") {
      CHECK_THAT(run.repair_price(ship), WithinAbs(damage, 1e-6));
    }
    CHECK(run.submit(survival::Fit{0, kCruiser}) == Result::kAlreadyFitted);
    const bool for_ships_only = fitting.id == "engines" || fitting.id == "clamps";
    CHECK(run.submit(survival::Fit{0, kStation}) ==
          (for_ships_only ? Result::kDoesNotFit : Result::kAccepted));
  }
}

TEST_CASE("a ship has room for only so many fittings") {
  auto run = with_state([](survival::State& state) {
    state.materiel = 1e4;
    state.offers = {"flak", "bunks", "hangars", "engines"};
  });
  for (int i = 0; i < 3; ++i) REQUIRE(run.submit(survival::Fit{0, 1}) == Result::kAccepted);
  CHECK(run.submit(survival::Fit{0, 1}) == Result::kNoRoom);
  CHECK(run.submit(survival::Fit{0, 8}) == Result::kUnknownShip);
  CHECK(run.submit(survival::Fit{5, 1}) == Result::kUnknownOffer);
  auto poor = with_state([](survival::State& state) { state.materiel = 1.0; });
  CHECK(poor.submit(survival::Fit{0, kCruiser}) == Result::kCannotAfford);
}

TEST_CASE("what a kind of visitor thinks of the player shows in battle") {
  for (const auto& [kind, never_surrenders] : {std::pair{"creditors", true},
                                               std::pair{"lost_tourists", false}}) {
    survival::Content data = content();
    std::erase_if(data.visitors, [&](const auto& entry) { return entry.id != kind; });
    data.visitors[0].from_wave = 1;
    survival::Survival run(data, data.places.front(), "normal", sim::Random(1));
    REQUIRE(run.submit(survival::Receive{0}) == Result::kAccepted);
    const sim::Battle battle(run.scenario(), sim::Random(1));
    CHECK(sim::never_surrenders(Side::kEnemy, battle.standing(), battle.rules().surrender) ==
          never_surrenders);
  }
}

TEST_CASE("a saved run goes on exactly as it would have") {
  const HostStrategy& careful = host_strategies().front();
  const sim::CommanderRules visitors = content().rules.commander;
  auto run = start(4);
  spend_lull(run, careful);
  play_visit(run, visitors);
  REQUIRE(run.state().phase == Phase::kLull);
  const std::string text = survival::save(run);
  auto copy = survival::load(content(), text);
  CHECK(survival::save(copy) == text);
  for (survival::Survival* each : {&run, &copy}) {
    spend_lull(*each, careful);
    play_visit(*each, visitors);
  }
  CHECK(survival::save(copy) == survival::save(run));
}

TEST_CASE("damaged runs are refused with a reason") {
  const std::string text = survival::save(start());
  const auto changed = [&](const std::string& from, const std::string& to) {
    std::string copy = text;
    REQUIRE(copy.find(from) != std::string::npos);
    copy.replace(copy.find(from), from.size(), to);
    return copy;
  };
  CHECK_THROWS(survival::load(content(), ""));
  CHECK_THROWS(survival::load(content(), text.substr(0, text.size() / 2)));
  CHECK_THROWS(survival::load(content(), changed("\"version\":1", "\"version\":2")));
  CHECK_THROWS(survival::load(content(), changed("heavy_cruiser", "heavy_bruiser")));
  CHECK_THROWS(survival::load(content(), changed("\"group\":0", "\"group\":99")));
  CHECK_THROWS(survival::load(content(), changed("\"phase\":0", "\"phase\":7")));
  CHECK_THROWS(survival::load(content(), changed("supply_station", "light_frigate")));
}

// Rough on purpose. tools/run_survival measures the balance.
TEST_CASE("spending well keeps a run going for longer") {
  const auto waves = [](const std::string& name) {
    const auto strategy = std::ranges::find(host_strategies(), name, &HostStrategy::name);
    int total = 0;
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
      auto run = start(seed);
      while (run.state().phase != Phase::kOver && run.state().wave < 30) {
        spend_lull(run, *strategy);
        play_visit(run, content().rules.commander);
      }
      total += run.state().wave - 1;
    }
    return total;
  };
  const int careful = waves("careful");
  const int idle = waves("idle");
  CHECK(idle >= 4 * 3);
  CHECK(careful >= idle + 4);
  CHECK(careful <= 4 * 16);
}

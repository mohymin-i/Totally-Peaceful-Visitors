// The campaign between battles: travel, orders, money, ships and saving.

#include "sim/campaign/campaign.hpp"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <map>
#include <set>
#include <stdexcept>

#include "sim/campaign/save.hpp"
#include "sim/fleet/condition.hpp"
#include "sim/fleet/points.hpp"
#include "tests/campaign_help.hpp"

using namespace campaign_help;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using sim::Gauge;
using sim::ShipStatus;
using sim::Side;

// --- The map ---

TEST_CASE("the star map matches the design") {
  const auto& data = content();
  std::map<std::string, int> owned;
  int pirates = 0;
  std::set<std::string> star_types;
  std::map<std::size_t, int> stars;
  std::set<std::string> worlds;
  for (const auto& system : data.systems) {
    const auto& owner = data.parties[system.owner.index];
    ++owned[owner.kind == campaign::PartyKind::kFaction ? owner.id : "independent"];
    if (owner.kind == campaign::PartyKind::kPirates) ++pirates;
    star_types.insert(system.star_types.begin(), system.star_types.end());
    ++stars[system.star_types.size()];
    worlds.insert(system.world);
  }
  CHECK(owned == std::map<std::string, int>{
                     {"greens", 10}, {"purples", 13}, {"yellows", 4}, {"independent", 12}});
  CHECK(pirates == 2);
  CHECK(star_types.size() >= 8);
  CHECK(stars[2] >= 5);
  CHECK(stars[3] >= 2);
  CHECK(worlds.size() > 30);
}

TEST_CASE("journeys take weeks to months") {
  const auto& data = content();
  for (const auto& route : data.routes) {
    CHECK(route.days >= 14);
    CHECK(route.days <= 42);
  }
  int longest = 0;
  for (const auto& row : data.days_between) longest = std::max(longest, std::ranges::max(row));
  CHECK(longest >= 180);
  CHECK(longest <= 300);
}

TEST_CASE("most trade passes the Yellow stronghold, but there are ways around it") {
  const auto& data = content();
  const auto stronghold = data.find_system("adamantine_ward");
  std::map<std::size_t, int> passing;
  for (std::size_t a = 0; a < data.systems.size(); ++a) {
    for (std::size_t b = 0; b < data.systems.size(); ++b) {
      const auto path = data.path({a}, {b});
      for (std::size_t i = 0; i + 1 < path.size(); ++i) ++passing[path[i].index];
    }
  }
  const auto busiest = std::ranges::max_element(
      passing, [](const auto& a, const auto& b) { return a.second < b.second; });
  CHECK(busiest->first == stronghold.index);

  // Search from the far west without the stronghold.
  std::set<std::size_t> reached{data.find_system("rathe_stead").index};
  for (bool grew = true; grew;) {
    grew = false;
    for (const auto& route : data.routes) {
      if (route.a == stronghold || route.b == stronghold) continue;
      if (reached.contains(route.a.index) != reached.contains(route.b.index)) {
        reached.insert({route.a.index, route.b.index});
        grew = true;
      }
    }
  }
  CHECK(reached.size() == data.systems.size() - 1);
}

TEST_CASE("paths follow routes and add up") {
  const auto& data = content();
  const auto from = data.find_system("vespertine_stow");
  const auto to = data.find_system("aureate_flet");
  auto here = from;
  int days = 0;
  for (const auto next : data.path(from, to)) {
    days += data.route(here, next).days;
    here = next;
  }
  CHECK(here == to);
  CHECK(days == data.courier_days(from, to));
  CHECK(data.path(to, to).empty());
}

// --- Travel and orders ---

TEST_CASE("fleets arrive after a believable time, never faster than a courier") {
  for (std::uint64_t seed = 1; seed <= 20; ++seed) {
    auto game = start(seed);
    const auto fleet = flagship_fleet(game);
    const auto to = game.content().find_system("adamantine_ward");
    const int courier = game.content().courier_days(game.find_fleet(fleet)->at, to);
    REQUIRE(game.submit(kPlayer, campaign::MoveFleet{fleet, to}) == Result::kAccepted);
    CHECK_FALSE(game.find_fleet(fleet)->in_port());
    while (!game.find_fleet(fleet)->in_port()) REQUIRE(game.step());
    CHECK(game.find_fleet(fleet)->at == to);
    CHECK(game.day() >= courier);
    CHECK(game.day() <= courier * game.content().worst_weather + 3);
  }
}

TEST_CASE("a fleet between systems turns at the next one") {
  auto game = start();
  const auto fleet = flagship_fleet(game);
  const auto home = game.find_fleet(fleet)->at;
  game.submit(kPlayer, campaign::MoveFleet{fleet, game.content().find_system("adamantine_ward")});
  game.step();
  const auto next = game.find_fleet(fleet)->path.front();
  REQUIRE(game.submit(kPlayer, campaign::MoveFleet{fleet, home}) == Result::kAccepted);
  CHECK(game.find_fleet(fleet)->path == std::vector{next, home});
  while (!game.find_fleet(fleet)->in_port()) REQUIRE(game.step());
  CHECK(game.find_fleet(fleet)->at == home);
}

TEST_CASE("orders to a distant fleet take as long as a courier") {
  auto game = start();
  const auto& data = game.content();
  // Leave the frigate behind and take the flagship away.
  const auto frigate = ship_named(game, "Mild Concern");
  REQUIRE(game.submit(kPlayer, campaign::TransferShip{frigate, {}}) == Result::kAccepted);
  const auto left_behind = fleet_with(game, "Mild Concern");
  const auto home = game.find_fleet(left_behind)->at;
  const auto away = data.find_system("halcyon_wick");
  move_and_wait(game, flagship_fleet(game), away);

  const int sent = game.day();
  const auto to = data.find_system("nemorous_holt");
  REQUIRE(game.submit(kPlayer, campaign::MoveFleet{left_behind, to}) == Result::kAccepted);
  while (game.find_fleet(left_behind)->in_port()) {
    REQUIRE(game.day() < sent + 200);
    game.step();
  }
  CHECK(game.day() == sent + data.courier_days(away, home));
}

TEST_CASE("orders given on the way wait until the admiral arrives") {
  auto game = start();
  const auto to = game.content().find_system("eath_ham");
  give_system(game, "eath_ham", kPlayer);
  game.submit(kPlayer, campaign::MoveFleet{flagship_fleet(game), to});
  game.step();
  const std::size_t frigate = class_index(game, "light_frigate");
  REQUIRE(game.submit(kPlayer, campaign::BuildShip{to, frigate, "Small Favor"}) ==
          Result::kAccepted);
  CHECK(game.state().constructions.empty());
  while (!game.find_fleet(flagship_fleet(game))->in_port()) {
    CHECK(game.state().constructions.empty());
    game.step();
  }
}

TEST_CASE("an order that no longer makes sense is reported") {
  auto game = start();
  const auto& data = game.content();
  give_system(game, "rathe_stead", kPlayer);
  move_and_wait(game, flagship_fleet(game), data.find_system("halcyon_wick"));
  const auto yard = data.find_system("rathe_stead");
  const std::size_t frigate = class_index(game, "light_frigate");
  REQUIRE(game.submit(kPlayer, campaign::BuildShip{yard, frigate, "Small Favor"}) ==
          Result::kAccepted);
  // The system falls before the order gets there.
  give_system(game, "rathe_stead", data.find_party("greens"));
  bool failed = false;
  for (int i = 0; i < 100 && !failed; ++i) {
    game.step();
    failed = happened(game, EventKind::kOrderFailed);
  }
  CHECK(failed);
  CHECK(game.state().constructions.empty());
}

TEST_CASE("senseless orders are refused and change nothing") {
  auto game = start();
  const auto& data = game.content();
  const auto greens = data.find_party("greens");
  const auto fleet = flagship_fleet(game);
  const auto flagship = ship_named(game, "Kind Regards");
  const auto here = game.find_fleet(fleet)->at;
  const auto enemy = fleet_with(game, "Rightful Owner");
  const std::string before = campaign::save(game);
  const auto refused = [&](const campaign::Command& command, Result why) {
    CHECK(game.submit(kPlayer, command) == why);
    CHECK(campaign::save(game) == before);
  };
  refused(campaign::MoveFleet{{999}, here}, Result::kUnknownFleet);
  refused(campaign::MoveFleet{enemy, here}, Result::kUnknownFleet);
  refused(campaign::MoveFleet{fleet, {999}}, Result::kUnknownSystem);
  refused(campaign::MoveFleet{fleet, here}, Result::kAlreadyThere);
  refused(campaign::TransferShip{{999}, {}}, Result::kUnknownShip);
  refused(campaign::TransferShip{flagship, fleet}, Result::kAlreadyThere);
  refused(campaign::TransferShip{flagship, enemy}, Result::kUnknownFleet);
  refused(campaign::RepairShip{flagship, 0.0}, Result::kInvalidValue);
  refused(campaign::RepairShip{flagship, 1.0}, Result::kNotYourSystem);
  refused(campaign::RepairShip{ship_named(game, "Rightful Owner"), 1.0}, Result::kUnknownShip);
  refused(campaign::BuildShip{here, class_index(game, "heavy_cruiser"), "X"},
          Result::kCannotBeBuilt);
  refused(campaign::BuildShip{here, 999, "X"}, Result::kInvalidValue);
  refused(campaign::BuildShip{here, class_index(game, "light_frigate"), ""}, Result::kInvalidValue);
  refused(campaign::NameFlagship{flagship}, Result::kOnlyFlagship);
  refused(campaign::CedeSystem{here, greens}, Result::kNotYourSystem);
  refused(campaign::CedeSystem{here, {999}}, Result::kUnknownParty);
}

TEST_CASE("a system can be handed over by its owner") {
  auto game = start();
  const auto& data = game.content();
  const campaign::CedeSystem order{data.find_system("rathe_stead"), kPlayer};
  CHECK(submit_as_owner(game, order));
  CHECK(count_systems(game, kPlayer) == 1);
}

// --- Money ---

TEST_CASE("income, administration and upkeep add up") {
  auto game = start();
  const auto& data = game.content();
  const auto greens = data.find_party("greens");
  double expected = 0.0;
  for (const auto& system : data.systems) {
    if (system.owner == greens) expected += system.materiel;
  }
  expected -= data.economy.administration * 10 * 9;
  expected -= 6.0 + 4 * 2.5;
  CHECK(game.monthly_materiel(greens) == Approx(expected));

  const double before = game.purse(greens).materiel;
  for (int i = 0; i < data.economy.days_per_month; ++i) game.step();
  CHECK(game.purse(greens).materiel == Approx(before + expected));
}

TEST_CASE("nobody earns less than the minimum") {
  const auto game = start();
  REQUIRE(count_systems(game, kPlayer) == 0);
  CHECK(game.monthly_materiel(kPlayer) == Approx(content().economy.minimum_materiel - 8.5));
  CHECK(game.monthly_manpower(kPlayer) == Approx(1.0));
}

TEST_CASE("a new system pays only once it has settled") {
  auto game = start();
  give_system(game, "eath_ham", kPlayer);
  give_system(game, "nemorous_holt", kPlayer);
  const double before = game.monthly_materiel(kPlayer);
  for (int i = 0; i < game.content().economy.settling_days; ++i) game.step();
  CHECK(game.monthly_materiel(kPlayer) > before);
}

TEST_CASE("crews without pay lose heart until they are paid") {
  auto game = with_state([](campaign::State& state, const campaign::Content& data) {
    state.parties[kPlayer.index].purse.materiel = 0.0;
    // Far more ships than the minimum income can feed.
    auto& ships = player_fleet(state).ships;
    for (int i = 0; i < 6; ++i) {
      ships.push_back(extra_ship(data, "heavy_cruiser", "Extra " + std::to_string(i), 900 + i));
    }
  });
  const auto fleet = flagship_fleet(game);
  const auto morale = [&] {
    return game.battle_fleet(fleet)[0].condition.gauges[Gauge::kMorale] /
           game.battle_fleet(fleet)[0].ship_class.gauges[Gauge::kMorale];
  };
  CHECK(morale() == Approx(1.0));
  game.step();
  CHECK(happened(game, EventKind::kCrewsUnpaid));
  for (int i = 0; i < 200; ++i) game.step();
  CHECK(morale() == Approx(game.content().economy.lowest_morale));
  CHECK(game.purse(kPlayer).materiel == 0.0);
}

// --- Ships ---

TEST_CASE("repairs take money, people and time, and make a ship as good as new") {
  auto game = with_state([](campaign::State& state, const campaign::Content&) {
    auto& ship = player_fleet(state).ships[1];
    ship.condition.hull *= 0.2;
    ship.condition.gauges[Gauge::kGuns] *= 0.5;
    ship.condition.gauges[Gauge::kCrew] *= 0.5;
    ship.condition.fighters = 2.0;
  });
  give_system(game, "rathe_stead", kPlayer);
  const auto number = ship_named(game, "Mild Concern");
  const auto cost = game.estimate_repairs(*game.find_ship(number), 1.0);
  CHECK(cost.materiel > 0.0);
  CHECK(cost.manpower == Approx(4.0));
  const auto before = game.purse(kPlayer);
  REQUIRE(game.submit(kPlayer, campaign::RepairShip{number, 1.0}) == Result::kAccepted);
  CHECK(game.purse(kPlayer).materiel == Approx(before.materiel - cost.materiel));
  CHECK(game.purse(kPlayer).manpower == Approx(before.manpower - cost.manpower));
  // It can neither leave nor fight meanwhile.
  const auto fleet = flagship_fleet(game);
  CHECK(game.submit(kPlayer, campaign::MoveFleet{fleet, game.content().find_system(
                                                            "dern_hythe")}) == Result::kInDock);
  CHECK(game.battle_fleet(fleet).size() == 1);
  for (int i = 0; i < cost.days; ++i) game.step();
  CHECK(happened(game, EventKind::kShipRepaired));
  const auto& ship = *game.find_ship(number);
  CHECK(ship.condition.hull == game.ship_class(ship).hull);
  CHECK(ship.condition.gauges.values == game.ship_class(ship).gauges.values);
  CHECK(ship.condition.fighters == game.ship_class(ship).fighters);
  CHECK(game.submit(kPlayer, campaign::RepairShip{number, 1.0}) == Result::kNothingToRepair);
}

TEST_CASE("half a repair mends half the damage for half the price") {
  auto game = with_state([](campaign::State& state, const campaign::Content&) {
    player_fleet(state).ships[1].condition.hull *= 0.2;
  });
  give_system(game, "rathe_stead", kPlayer);
  const auto number = ship_named(game, "Mild Concern");
  const auto full = game.estimate_repairs(*game.find_ship(number), 1.0);
  const auto half = game.estimate_repairs(*game.find_ship(number), 0.5);
  CHECK(half.materiel == Approx(full.materiel / 2.0));
  REQUIRE(game.submit(kPlayer, campaign::RepairShip{number, 0.5}) == Result::kAccepted);
  for (int i = 0; i < half.days; ++i) game.step();
  const auto& ship = *game.find_ship(number);
  CHECK(ship.condition.hull == Approx(0.6 * game.ship_class(ship).hull));
}

TEST_CASE("frigates can be built in a shipyard, and are lost with it") {
  for (const bool falls : {false, true}) {
    auto game = with_state([](campaign::State& state, const campaign::Content&) {
      state.parties[kPlayer.index].purse = {500.0, 50.0, 0.0};
    });
    give_system(game, "rathe_stead", kPlayer);
    const auto yard = game.content().find_system("rathe_stead");
    const std::size_t frigate = class_index(game, "light_frigate");
    REQUIRE(game.submit(kPlayer, campaign::BuildShip{yard, frigate, "Small Favor"}) ==
            Result::kAccepted);
    CHECK(game.purse(kPlayer).materiel == Approx(350.0));
    CHECK(game.submit(kPlayer, campaign::BuildShip{yard, frigate, "Small Favor"}) ==
          Result::kNameTaken);
    if (falls) give_system(game, "rathe_stead", game.content().find_party("greens"));
    for (int i = 0; i < 90; ++i) game.step();
    CHECK(has_ship(game, "Small Favor") == !falls);
  }
}

TEST_CASE("a party with a system but no ships is given one after a while") {
  auto game = with_state([](campaign::State& state, const campaign::Content&) {
    std::erase_if(state.fleets,
                  [](const campaign::Fleet& fleet) { return fleet.owner == kPlayer; });
  });
  CHECK(game.outcome() == campaign::Outcome::kLost);
  give_system(game, "rathe_stead", kPlayer);
  CHECK(game.outcome() == campaign::Outcome::kOngoing);
  bool raised = false;
  for (int i = 0; i < 61; ++i) {
    game.step();
    raised = raised || has_ship(game, "Rathe Stead Militia 1");
  }
  CHECK(raised);
  CHECK(count_ships(game, kPlayer) == 1);
}

// --- After a battle ---

TEST_CASE("damage carries over exactly from a battle to the campaign and back") {
  // Against one frigate, so that the player surely has ships left.
  auto game = with_state([](campaign::State& state, const campaign::Content&) {
    for (campaign::Fleet& fleet : state.fleets) {
      if (!(fleet.owner == kPlayer)) fleet.ships.erase(fleet.ships.begin(), fleet.ships.end() - 1);
    }
  });
  const auto [mine, theirs] = meet(game, "Final Notice");
  const auto battle = meeting();
  sim::ScenarioRunner runner(
      sim::build_scenario(battle, game.battle_fleet(mine), game.battle_fleet(theirs), {}),
      sim::Random(3));
  while (!runner.finished()) runner.step();
  const auto result = sim::battle_result(runner.battle());
  game.conclude_battle(mine, theirs, result);
  int checked = 0;
  for (const auto& ship : result.ships) {
    if (!has_ship(game, ship.name) || ship.status != ShipStatus::kDeparted || ship.air_lost) {
      continue;
    }
    const auto& kept = *game.find_ship(ship_named(game, ship.name));
    CHECK(kept.condition.hull == std::max(ship.condition.hull, 0.1 * game.ship_class(kept).hull));
    CHECK(kept.condition.fighters == ship.condition.fighters);
    CHECK(kept.condition.gauges[Gauge::kCrew] == ship.condition.gauges[Gauge::kCrew]);
    ++checked;
  }
  CHECK(checked > 0);
}

TEST_CASE("whoever holds the field keeps the disabled ships") {
  for (const Side holder : {Side::kPlayer, Side::kEnemy}) {
    auto game = start();
    const auto [mine, theirs] = meet(game, "Rightful Owner");
    auto result = quiet_result(game, mine, theirs);
    result.holds_field = holder;
    result_of(result, "Mild Concern").status = ShipStatus::kDisabled;
    result_of(result, "Mild Concern").condition.hull = 0.0;
    result_of(result, "Final Notice").status = ShipStatus::kSurrendered;
    game.conclude_battle(mine, theirs, result);
    const auto greens = game.content().find_party("greens");
    const auto winner = holder == Side::kPlayer ? kPlayer : greens;
    CHECK(owner_of(game, "Mild Concern") == winner);
    CHECK(owner_of(game, "Final Notice") == winner);
    // Neither side loses its ship for nothing: the campaign remembers whose it was.
    const auto& prize = *game.find_ship(
        ship_named(game, holder == Side::kPlayer ? "Final Notice" : "Mild Concern"));
    CHECK(prize.taken_from == (holder == Side::kPlayer ? greens : kPlayer));
    // The losers flee, and the winners stay.
    CHECK(game.find_fleet(mine)->in_port() == (holder == Side::kPlayer));
    // Every ship that is left can at least get home.
    for (const auto& fleet : game.state().fleets) {
      if (fleet.at == game.find_fleet(mine)->at && fleet.in_port()) {
        CHECK(game.battle_fleet(fleet.id).size() == fleet.ships.size());
      }
    }
  }
}

TEST_CASE("wrecks are worth something to whoever holds the field") {
  auto game = start();
  const auto [mine, theirs] = meet(game, "Rightful Owner");
  auto result = quiet_result(game, mine, theirs);
  result.holds_field = Side::kPlayer;
  result_of(result, "Rightful Owner").status = ShipStatus::kDestroyed;
  const double before = game.purse(kPlayer).materiel;
  game.conclude_battle(mine, theirs, result);
  const auto& data = game.content();
  const double value = sim::full_points(data.ship_classes[class_index(game, "heavy_cruiser")],
                                        data.battle_rules.points);
  CHECK(game.purse(kPlayer).materiel == Approx(before + 0.2 * value));
  CHECK_FALSE(has_ship(game, "Rightful Owner"));
}

TEST_CASE("a ship without air is lost even if it gets home") {
  auto game = start();
  const auto [mine, theirs] = meet(game, "Rightful Owner");
  auto result = quiet_result(game, mine, theirs);
  result_of(result, "Mild Concern").air_lost = true;
  game.conclude_battle(mine, theirs, result);
  CHECK_FALSE(has_ship(game, "Mild Concern"));
}

TEST_CASE("the campaign is lost with both the flagship and the last system") {
  for (const bool has_system : {true, false}) {
    auto game = start();
    if (has_system) give_system(game, "rathe_stead", kPlayer);
    const auto [mine, theirs] = meet(game, "Rightful Owner");
    auto result = quiet_result(game, mine, theirs);
    result.holds_field = Side::kEnemy;
    for (auto& ship : result.ships) {
      if (ship.side == Side::kPlayer) ship.status = ShipStatus::kDestroyed;
    }
    game.conclude_battle(mine, theirs, result);
    CHECK(happened(game, EventKind::kFleetLost));
    CHECK(game.outcome() == (has_system ? campaign::Outcome::kOngoing : campaign::Outcome::kLost));
    if (has_system) CHECK(game.seat(kPlayer).at == game.content().find_system("rathe_stead"));
  }
}

TEST_CASE("another ship can become the flagship") {
  auto game = start();
  const auto frigate = ship_named(game, "Mild Concern");
  REQUIRE(game.submit(kPlayer, campaign::NameFlagship{frigate}) == Result::kAccepted);
  CHECK(game.find_ship(frigate)->flagship);
  CHECK_FALSE(game.find_ship(ship_named(game, "Kind Regards"))->flagship);
}

// --- Saving ---

TEST_CASE("the same seed and orders give the same campaign, even after loading") {
  const auto play = [](bool reload) {
    auto game = start(7);
    give_system(game, "rathe_stead", kPlayer);
    game.submit(kPlayer, campaign::TransferShip{ship_named(game, "Mild Concern"), {}});
    const auto frigate = fleet_with(game, "Mild Concern");
    const auto to = game.content().find_system("fuliginous_smithy");
    game.submit(kPlayer, campaign::MoveFleet{flagship_fleet(game), to});
    for (int i = 0; i < 400; ++i) {
      if (i == 40) {
        game.submit(kPlayer,
                    campaign::MoveFleet{frigate, game.content().find_system("dern_hythe")});
      }
      // In the middle of a journey, with an order on its way.
      if (reload && i == 45) {
        REQUIRE_FALSE(game.state().couriers.empty());
        game = campaign::load(content(), campaign::save(game));
      }
      game.step();
    }
    return campaign::save(game);
  };
  CHECK(play(false) == play(true));
  CHECK(play(false) != campaign::save(start(7)));
}

TEST_CASE("unusable saves are refused") {
  const std::string good = campaign::save(start());
  CHECK_NOTHROW(campaign::load(content(), good));
  CHECK_THROWS_WITH(campaign::load(content(), good.substr(0, good.size() / 2)),
                    ContainsSubstring("cannot load"));
  std::string other = good;
  const std::string version = "\"version\":";
  other.insert(other.find(version) + version.size(), "9");
  CHECK_THROWS_WITH(campaign::load(content(), other), ContainsSubstring("another version"));
  auto changed = content();
  changed.systems[0].id = "elsewhere";
  CHECK_THROWS_WITH(campaign::load(changed, good), ContainsSubstring("other game data"));
}

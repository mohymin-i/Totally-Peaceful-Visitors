// Who knows what in the campaign, what they think of it, and people and ships in the wrong hands.

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <regex>

#include "sim/campaign/campaign.hpp"
#include "sim/campaign/save.hpp"
#include "tests/campaign_help.hpp"

using namespace campaign_help;
using Catch::Approx;
using sim::ShipStatus;
using sim::Side;

namespace {

campaign::PartyId party(const std::string& id) { return content().find_party(id); }
campaign::SystemId place(const std::string& id) { return content().find_system(id); }
double opinion(const campaign::Campaign& game, const std::string& id) {
  return game.state().parties[party(id).index].opinion;
}
void wait(campaign::Campaign& game, int days) {
  for (int i = 0; i < days; ++i) REQUIRE(game.step());
}
// The player holds a system, and has enough to pay for things.
campaign::Campaign settled() {
  auto game = with_state([](campaign::State& state, const campaign::Content&) {
    state.parties[kPlayer.index].purse = {1000.0, 100.0, 0.0};
  });
  give_system(game, "rathe_stead", kPlayer);
  return game;
}
// A battle beside the player's flagship that the player won, taking one frigate that gave up.
campaign::Campaign after_capture() {
  auto game = settled();
  const auto [mine, theirs] = meet(game, "Rightful Owner");
  auto result = quiet_result(game, mine, theirs);
  result.holds_field = Side::kPlayer;
  result_of(result, "Final Notice").status = ShipStatus::kSurrendered;
  game.conclude_battle(mine, theirs, result);
  return game;
}
// The same, but the League won and took the player's frigate.
campaign::Campaign after_loss() {
  auto game = settled();
  const auto [mine, theirs] = meet(game, "Rightful Owner");
  auto result = quiet_result(game, mine, theirs);
  result.holds_field = Side::kEnemy;
  result_of(result, "Mild Concern").status = ShipStatus::kSurrendered;
  game.conclude_battle(mine, theirs, result);
  return game;
}

}  // namespace

// --- News ---

TEST_CASE("nobody ever knows anything sooner than a ship could have told them") {
  auto game = start(11);
  const auto& data = game.content();
  game.submit(kPlayer, campaign::MoveFleet{flagship_fleet(game), place("aureate_flet")});
  game.submit(party("purples"),
              campaign::MoveFleet{fleet_with(game, "Lesser Cousin"), place("swart_fen")});
  for (int day = 0; day < 500; ++day) {
    if (day == 100) {
      game.submit(party("yellows"),
                  campaign::CedeSystem{place("ubertous_lea"), party("halcyon_wick")});
    }
    game.step();
    for (std::size_t i = 0; i < data.parties.size(); ++i) {
      const auto seat = game.seat({i});
      if (seat.day > game.day()) continue;
      for (std::size_t j = 0; j < data.systems.size(); ++j) {
        const auto& known = game.known({i}, {j});
        // A traveling admiral may know more than people here, but never from the future.
        if (!(campaign::PartyId{i} == kPlayer)) {
          REQUIRE(known.day == game.day() - data.courier_days({j}, seat.at));
        }
        REQUIRE(known.day <= game.day());
      }
    }
    for (const auto& message : game.news()) {
      const auto seat = game.seat(message.reader);
      const int delay = data.courier_days(message.event.at, seat.at);
      if (seat.day == game.day()) REQUIRE(message.event.day + delay <= game.day());
    }
  }
}

TEST_CASE("a change of ruler is seen as late as it is far away") {
  auto game = start();
  const auto lea = place("ubertous_lea");
  const auto yellows = party("yellows");
  REQUIRE(game.submit(yellows, campaign::CedeSystem{lea, party("halcyon_wick")}) ==
          Result::kAccepted);
  int changed = 0;
  while (changed == 0) {
    game.step();
    if (happened(game, EventKind::kSystemChangedHands)) changed = game.day();
  }
  for (const char* id : {"greens", "purples", "gelid_burn"}) {
    auto copy = game;
    const int delay = content().courier_days(lea, copy.seat(party(id)).at);
    wait(copy, delay - 1);
    CHECK(copy.known(party(id), lea).view.owner == yellows);
    CHECK_FALSE(copy.has_heard(party(id), lea, changed));
    copy.step();
    CHECK(copy.known(party(id), lea).view.owner == party("halcyon_wick"));
    CHECK(copy.known(party(id), lea).day == changed);
    CHECK(std::ranges::any_of(copy.news(), [&](const campaign::Message& message) {
      return message.reader == party(id) && message.event.kind == EventKind::kSystemChangedHands &&
             message.event.day == changed;
    }));
  }
}

TEST_CASE("distant fleets are remembered where they were last seen") {
  auto game = start();
  const auto burh = place("orgulous_burh");
  game.submit(party("purples"),
              campaign::MoveFleet{fleet_with(game, "Lesser Cousin"), place("wlonk_sele")});
  game.step();
  REQUIRE_FALSE(game.find_fleet(fleet_with(game, "Lesser Cousin"))->in_port());
  CHECK(game.known(party("purples"), burh).view.fleets.empty());
  REQUIRE(game.known(kPlayer, burh).view.fleets.size() == 1);
  CHECK(game.known(kPlayer, burh).view.fleets[0].ships.size() == 4);
  wait(game, 300);
  CHECK(game.known(kPlayer, burh).view.fleets.empty());
}

TEST_CASE("an admiral between systems hears nothing, and catches up when calling at one") {
  auto game = start();
  const auto fleet = flagship_fleet(game);
  game.submit(kPlayer, campaign::MoveFleet{fleet, place("adamantine_ward")});
  const auto here = place("halcyon_wick");
  game.step();
  const int before = game.known(kPlayer, here).day;
  const int calls = game.find_fleet(fleet)->arrives_day;
  while (game.day() + 1 < calls) game.step();
  CHECK(game.known(kPlayer, here).day == before);
  game.step();
  // It passes through Halcyon Wick without stopping.
  CHECK_FALSE(game.find_fleet(fleet)->in_port());
  CHECK(game.known(kPlayer, here).day == game.day());
}

TEST_CASE("orders to a fleet that was lost far away do not give the loss away") {
  auto game = settled();
  game.submit(kPlayer, campaign::TransferShip{ship_named(game, "Mild Concern"), {}});
  const auto frigate = fleet_with(game, "Mild Concern");
  const auto number = ship_named(game, "Mild Concern");
  const auto far = place("lief_cot");
  move_and_wait(game, frigate, far);
  wait(game, 100);

  campaign::State state = game.state();
  const auto theirs = fleet_with(game, "Rightful Owner");
  std::ranges::find(state.fleets, theirs, &campaign::Fleet::id)->at = far;
  game = campaign::Campaign(content(), state);
  auto result = quiet_result(game, frigate, theirs);
  result.holds_field = Side::kEnemy;
  result_of(result, "Mild Concern").status = ShipStatus::kSurrendered;
  game.conclude_battle(frigate, theirs, result);
  REQUIRE(game.find_fleet(frigate) == nullptr);

  const campaign::MoveFleet order{frigate, place("rathe_stead")};
  CHECK(game.submit(kPlayer, order) == Result::kAccepted);
  CHECK(game.submit(kPlayer, campaign::BuyBackShip{number}) == Result::kUnknownShip);
  CHECK(game.submit(kPlayer, campaign::BuyBackPrisoners{party("greens")}) == Result::kNoPrisoners);
  wait(game, content().courier_days(far, game.seat(kPlayer).at));
  CHECK(game.submit(kPlayer, order) == Result::kUnknownFleet);
  CHECK(happened(game, EventKind::kOrderFailed));
  CHECK(game.submit(kPlayer, campaign::BuyBackShip{number}) != Result::kUnknownShip);
}

// --- Opinions ---

TEST_CASE("an act counts in full for its victim and half for others, once they hear of it") {
  auto game = after_capture();
  // Taking a surrender peacefully pleases the League. Nobody has heard of it yet.
  const double spared = content().battle_rules.surrender.spared_opinion;
  const double greens = opinion(game, "greens");
  const double purples = opinion(game, "purples");
  const auto here = game.seat(kPlayer).at;
  const int to_greens = content().courier_days(here, game.seat(party("greens")).at);
  const int to_purples = content().courier_days(here, game.seat(party("purples")).at);
  REQUIRE(to_greens < to_purples);
  wait(game, to_greens - 1);
  CHECK(opinion(game, "greens") == greens);
  game.step();
  CHECK(opinion(game, "greens") == Approx(greens + spared));
  CHECK(opinion(game, "purples") == purples);
  wait(game, to_purples - to_greens);
  CHECK(opinion(game, "purples") == Approx(purples + 0.5 * spared));
  wait(game, 300);
  CHECK(opinion(game, "greens") == Approx(greens + spared));
  CHECK(game.state().acts.empty());
}

TEST_CASE("what happens in a battle changes opinions afterwards") {
  auto game = settled();
  const auto [mine, theirs] = meet(game, "Rightful Owner");
  auto result = quiet_result(game, mine, theirs);
  CHECK(result.opinion_change == 0.0);
  result.opinion_change = -30.0;
  const double before = opinion(game, "greens");
  game.conclude_battle(mine, theirs, result);
  wait(game, 300);
  CHECK(opinion(game, "greens") == Approx(before - 30.0));
}

TEST_CASE("a battle starts from what both sides think and how they treat captives") {
  const auto game = start();
  const auto standing = game.standing(party("yellows"));
  CHECK(standing.opinion == opinion(game, "yellows"));
  CHECK(standing.enemy.quarter == Approx(0.4));
  CHECK(standing.enemy.custody == Approx(0.6));
  CHECK(standing.reputation ==
        Approx((opinion(game, "greens") + opinion(game, "purples") + opinion(game, "yellows")) /
               3.0));
}

// --- Prisoners ---

TEST_CASE("prisoners can be released, pressed or ransomed") {
  const auto greens = party("greens");
  const auto taken = after_capture();
  const double people = taken.prisoners_held(kPlayer, greens);
  CHECK(people == Approx(8000.0));  // Everyone aboard surrendered.
  const auto treat = [&](const campaign::Command& command) {
    auto game = taken;
    const auto purse = game.purse(kPlayer);
    REQUIRE(game.submit(kPlayer, command) == Result::kAccepted);
    CHECK(game.prisoners_held(kPlayer, greens) == 0.0);
    struct Outcome {
      double opinion, manpower;
    } outcome{0.0, game.purse(kPlayer).manpower - purse.manpower};
    wait(game, 300);
    outcome.opinion = opinion(game, "greens");
    return outcome;
  };
  auto left_alone = taken;
  wait(left_alone, 300);
  const double base = opinion(left_alone, "greens");
  const auto released = treat(campaign::ReleasePrisoners{greens});
  const auto pressed = treat(campaign::PressPrisoners{greens});
  CHECK(released.opinion == Approx(base + 4.0));
  CHECK(released.manpower == 0.0);
  CHECK(pressed.opinion == Approx(base - 8.0));
  CHECK(pressed.manpower == Approx(4.0));
}

TEST_CASE("a ransom is paid once the answer is back") {
  auto game = after_capture();
  const auto greens = party("greens");
  const double price = game.prisoner_price(kPlayer, greens);
  CHECK(price > 0.0);
  auto without = game;
  REQUIRE(game.submit(kPlayer, campaign::RansomPrisoners{greens}) == Result::kAccepted);
  CHECK(game.submit(kPlayer, campaign::RansomPrisoners{greens}) == Result::kNoPrisoners);
  const int days = 2 * content().courier_days(game.seat(kPlayer).at, game.seat(greens).at);
  wait(game, days - 1);
  wait(without, days - 1);
  CHECK(game.purse(kPlayer).materiel == Approx(without.purse(kPlayer).materiel));
  game.step();
  without.step();
  CHECK(game.purse(kPlayer).materiel == Approx(without.purse(kPlayer).materiel + price));
  CHECK(happened(game, EventKind::kOfferAccepted));
}

TEST_CASE("prisoners come back when nobody can pay for them") {
  auto game = after_capture();
  campaign::State state = game.state();
  const auto greens = party("greens");
  // Poor, and with too little income to save up in time.
  state.parties[greens.index].purse.materiel = 0.0;
  for (auto& system : state.systems) {
    if (system.owner == greens) system.joined_day = 100000;
  }
  game = campaign::Campaign(content(), state);
  const double people = game.prisoners_held(kPlayer, greens);
  state.prisoners[0].people = people * 1000.0;
  game = campaign::Campaign(content(), state);
  REQUIRE(game.submit(kPlayer, campaign::RansomPrisoners{greens}) == Result::kAccepted);
  bool refused = false;
  for (int i = 0; i < 300 && !refused; ++i) {
    game.step();
    refused = happened(game, EventKind::kOfferRefused);
  }
  CHECK(refused);
  CHECK(game.prisoners_held(kPlayer, greens) == Approx(people * 1000.0));
}

// --- Reclaimed ships ---

TEST_CASE("a captured ship can be bought back from a holder who is willing") {
  for (const bool willing : {true, false}) {
    auto game = after_loss();
    const auto greens = party("greens");
    const auto number = ship_named(game, "Mild Concern");
    REQUIRE(owner_of(game, "Mild Concern") == greens);
    campaign::State state = game.state();
    state.parties[greens.index].opinion = willing ? 0.0 : -80.0;
    game = campaign::Campaign(content(), state);
    auto without = game;
    while (game.seat(kPlayer).day > game.day()) {
      game.step();
      without.step();
    }
    const double price = game.ship_price(game.state().lost_ships.at(0));
    REQUIRE(game.submit(kPlayer, campaign::BuyBackShip{number}) == Result::kAccepted);
    CHECK(game.submit(kPlayer, campaign::BuyBackShip{number}) == Result::kAlreadyOffered);
    CHECK(game.purse(kPlayer).materiel == Approx(without.purse(kPlayer).materiel - price));
    wait(game, 300);
    CHECK(owner_of(game, "Mild Concern") == (willing ? kPlayer : greens));
    // Pirates may have taken other ships in the meantime.
    CHECK(std::ranges::none_of(game.state().lost_ships, [&](const campaign::LostShip& lost) {
            return lost.number == number;
          }) == willing);
    CHECK(game.state().offers.empty());
    if (!willing) {
      wait(without, 300);
      CHECK(game.purse(kPlayer).materiel == Approx(without.purse(kPlayer).materiel));
    }
  }
}

TEST_CASE("a captured ship can be retaken in battle") {
  auto game = after_loss();
  while (!game.find_fleet(flagship_fleet(game))->in_port()) REQUIRE(game.step());
  const auto [mine, theirs] = meet(game, "Mild Concern");
  // The prize crew alone is enough to be part of the fight.
  auto result = quiet_result(game, mine, theirs);
  result.holds_field = Side::kPlayer;
  result_of(result, "Mild Concern").status = ShipStatus::kDisabled;
  game.conclude_battle(mine, theirs, result);
  CHECK(owner_of(game, "Mild Concern") == kPlayer);
  CHECK(game.state().lost_ships.empty());
  CHECK_FALSE(game.find_ship(ship_named(game, "Mild Concern"))->taken_from);
}

TEST_CASE("news, offers and prisoners survive saving") {
  const auto play = [](bool reload) {
    auto game = after_capture();
    game.submit(kPlayer, campaign::RansomPrisoners{party("greens")});
    wait(game, 20);
    REQUIRE_FALSE(game.state().offers.empty());
    REQUIRE_FALSE(game.state().mail.empty());
    REQUIRE_FALSE(game.state().acts.empty());
    if (reload) game = campaign::load(content(), campaign::save(game));
    wait(game, 200);
    return campaign::save(game);
  };
  CHECK(play(false) == play(true));
}

TEST_CASE("a long campaign stays small and in order") {
  auto game = start(5);
  for (int day = 0; day < 3000; ++day) {
    if (day % 60 == 0) {
      // Keep everyone moving.
      for (const auto& fleet : std::vector(game.state().fleets)) {
        const std::size_t to = static_cast<std::size_t>(day / 60 * 7 + fleet.id.number) % 39;
        game.submit(fleet.owner, campaign::MoveFleet{fleet.id, {to}});
      }
    }
    game.step();
    for (const auto& state : game.state().parties) {
      REQUIRE(state.purse.materiel >= 0.0);
      REQUIRE(state.purse.manpower >= 0.0);
      REQUIRE(state.opinion >= -100.0);
      REQUIRE(state.opinion <= 100.0);
    }
  }
  CHECK(game.state().mail.size() < 100);
  CHECK(campaign::save(game).size() < 2'000'000);
}

// --- What the player knows of their own fleets ---

TEST_CASE("the player follows distant fleets only as far as news allows") {
  auto game = settled();
  const auto near = place("rathe_stead");
  const auto far = place("lief_cot");
  game.submit(kPlayer, campaign::TransferShip{ship_named(game, "Mild Concern"), {}});
  const auto frigate = fleet_with(game, "Mild Concern");
  const auto report = [&]() -> std::optional<campaign::Campaign::FleetReport> {
    for (const auto& fleet : game.own_fleets()) {
      if (fleet.id == frigate) return fleet;
    }
    return std::nullopt;
  };
  // Beside the admiral, everything shows at once.
  REQUIRE(game.own_fleets().size() == 2);
  CHECK(game.own_fleets()[0].has_admiral);
  REQUIRE(report());
  CHECK(report()->seen_at == near);
  CHECK(report()->ships.at(0).hull == 100);

  REQUIRE(game.submit(kPlayer, campaign::MoveFleet{frigate, far}) == Result::kAccepted);
  CHECK_FALSE(report()->seen_at);
  REQUIRE(report()->sent);
  CHECK(report()->sent->to == far);
  CHECK(report()->ships.size() == 1);  // They remember whom they sent.

  while (!game.find_fleet(frigate)->in_port()) REQUIRE(game.step());
  CHECK_FALSE(report()->seen_at);
  const int days = content().courier_days(near, far);
  wait(game, days - 1);
  CHECK_FALSE(report()->seen_at);
  wait(game, 1);
  CHECK(report()->seen_at == far);
  CHECK(report()->seen_day == game.day() - days);

  // Lost far away. Nothing changes for the player until the news is there.
  auto state = game.state();
  const auto theirs = fleet_with(game, "Rightful Owner");
  std::ranges::find(state.fleets, theirs, &campaign::Fleet::id)->at = far;
  game = campaign::Campaign(content(), state);
  auto result = quiet_result(game, frigate, theirs);
  result.holds_field = Side::kEnemy;
  result_of(result, "Mild Concern").status = ShipStatus::kSurrendered;
  game.conclude_battle(frigate, theirs, result);
  for (int i = 0; i < days; ++i) {
    REQUIRE(report());
    REQUIRE(report()->seen_at == far);
    wait(game, 1);
  }
  CHECK_FALSE(report());
}

TEST_CASE("the admiral's name survives saving") {
  auto game = start();
  game.set_admiral({"Quill", {"they", "them", "their"}, true});
  const auto copy = campaign::load(content(), campaign::save(game));
  CHECK(copy.state().admiral.name == "Quill");
  CHECK(copy.state().admiral.pronouns.size() == 3);
  CHECK(copy.state().admiral.relaxed);
}

TEST_CASE("the player learns what a distant ruler thinks only once a ship could have told them") {
  auto game = settled();
  const auto purples = game.content().find_party("purples");
  const auto seat = game.seat(purples).at;
  const int days = game.content().courier_days(seat, game.seat(kPlayer).at);
  REQUIRE(days > 1);
  auto state = game.state();
  state.parties[purples.index].opinion = 33.0;
  game = campaign::Campaign(content(), state);
  REQUIRE(game.step());
  const int changed = game.day();
  REQUIRE(game.known_mood(purples));
  while (game.day() < changed + days) {
    CHECK(game.known_mood(purples)->opinion != 33.0);
    REQUIRE(game.step());
  }
  CHECK(game.known_mood(purples)->opinion == 33.0);
  CHECK(game.known_mood(purples)->day == changed);
  CHECK_FALSE(game.known_mood(game.content().find_party("good_cheer")));
}

TEST_CASE("the news the player has heard is kept, with both dates") {
  campaign::Campaign game(full_content(), sim::Random(3));
  while (game.state().log.empty()) REQUIRE(game.step());
  const auto& first = game.state().log.front();
  CHECK(first.day == game.day());
  CHECK(first.event.day <= first.day);
  const auto copy = campaign::load(full_content(), campaign::save(game));
  CHECK(copy.state().log.size() == game.state().log.size());
}

TEST_CASE("an order that reaches a fleet after it was captured changes nothing") {
  auto game = settled();
  const auto theirs = fleet_with(game, "Rightful Owner");
  const auto greens = party("greens");
  const auto far = place("lief_cot");
  REQUIRE(content().courier_days(far, game.seat(greens).at) > 2);
  auto state = game.state();
  const auto fleet = std::ranges::find(state.fleets, theirs, &campaign::Fleet::id);
  fleet->owner = kPlayer;
  fleet->at = far;
  // Their headquarters have not heard of it, so they still send it orders.
  state.disappearances.push_back({theirs.number, greens, far, state.day});
  const campaign::MoveFleet order{theirs, place("rathe_stead")};
  state.couriers.push_back({greens, order, far, state.day + 1});
  game = campaign::Campaign(content(), state);
  wait(game, 2);
  CHECK(game.find_fleet(theirs)->in_port());
  CHECK(game.find_fleet(theirs)->owner == kPlayer);
}

// --- Couriers ---

namespace {

// The player's frigate is far from the flagship, and the League's cruiser waits halfway. Whoever can
// catch a courier always does.
struct Passage {
  campaign::Campaign game;
  campaign::FleetId frigate;
  campaign::FleetId league;
  campaign::SystemId halfway;
  campaign::SystemId far;
};
Passage passage(bool at_war) {
  campaign::Content data = content();
  data.couriers_caught = 1.0;
  auto start = settled();
  start.submit(kPlayer, campaign::TransferShip{ship_named(start, "Mild Concern"), {}});
  const auto frigate = fleet_with(start, "Mild Concern");
  const auto league = fleet_with(start, "Rightful Owner");
  const auto far = place("lief_cot");
  const auto way = data.path(start.seat(kPlayer).at, far);
  REQUIRE(way.size() > 1);
  auto state = start.state();
  // Nobody else is there, and the player has never heard of anyone there.
  std::erase_if(state.fleets,
                [&](const campaign::Fleet& fleet) { return fleet.at == way.front(); });
  state.parties[kPlayer.index].known[way.front().index].view.fleets.clear();
  std::ranges::find(state.fleets, frigate, &campaign::Fleet::id)->at = far;
  std::ranges::find(state.fleets, league, &campaign::Fleet::id)->at = way.front();
  state.parties[party("greens").index].at_war = at_war;
  return {campaign::Campaign(data, state), frigate, league, way.front(), far};
}
bool heard(const campaign::Campaign& game, campaign::PartyId reader, EventKind kind) {
  return std::ranges::any_of(game.news(), [&](const campaign::Message& message) {
    return message.reader == reader && message.event.kind == kind;
  });
}

}  // namespace

TEST_CASE("an enemy on the way catches an order, and the player only notices the silence") {
  auto [game, frigate, league, halfway, far] = passage(true);
  const int days = game.content().courier_days(game.seat(kPlayer).at, far);
  REQUIRE(game.submit(kPlayer, campaign::MoveFleet{frigate, halfway}) == Result::kAccepted);
  int caught = 0;
  for (int day = 1; day < 2 * days; ++day) {
    REQUIRE(game.step());
    if (happened(game, EventKind::kCourierCaught)) caught = day;
    CHECK_FALSE(heard(game, kPlayer, EventKind::kCourierCaught));
    CHECK_FALSE(heard(game, kPlayer, EventKind::kOrderLost));
  }
  CHECK(caught == game.content().courier_days(game.seat(kPlayer).at, halfway));
  CHECK(game.find_fleet(frigate)->at == far);
  CHECK(game.find_fleet(frigate)->in_port());
  // By now, a reply would have been back.
  REQUIRE(game.step());
  CHECK(heard(game, kPlayer, EventKind::kOrderLost));
  CHECK(game.state().couriers.empty());
}

TEST_CASE("only enemies who are able to stop a courier do") {
  const auto arrives = [](Passage passage) {
    auto& game = passage.game;
    REQUIRE(game.submit(kPlayer, campaign::MoveFleet{passage.frigate, passage.halfway}) ==
            Result::kAccepted);
    wait(game, game.content().courier_days(game.seat(kPlayer).at, passage.far));
    return !game.find_fleet(passage.frigate)->in_port();
  };
  CHECK_FALSE(arrives(passage(true)));
  CHECK(arrives(passage(false)));
  Passage wrecked = passage(true);
  auto state = wrecked.game.state();
  for (auto& ship : std::ranges::find(state.fleets, wrecked.league, &campaign::Fleet::id)->ships) {
    ship.condition.hull = 0.01;
  }
  wrecked.game = campaign::Campaign(wrecked.game.content(), state);
  CHECK(arrives(wrecked));
  Passage lucky = passage(true);
  campaign::Content calm = lucky.game.content();
  calm.couriers_caught = 0.0;
  lucky.game = campaign::Campaign(calm, lucky.game.state());
  CHECK(arrives(lucky));
}

TEST_CASE("the player can catch the couriers of an enemy and read their orders") {
  auto [game, frigate, league, halfway, far] = passage(true);
  const auto greens = party("greens");
  auto state = game.state();
  // The other way round: the player waits on the way from the League's capital.
  const auto way = game.content().path(state.parties[greens.index].seat, far);
  REQUIRE(way.size() > 1);
  std::ranges::find(state.fleets, league, &campaign::Fleet::id)->at = far;
  std::ranges::find(state.fleets, flagship_fleet(game), &campaign::Fleet::id)->at = way.front();
  game = campaign::Campaign(game.content(), state);
  const auto goal = place("rathe_stead");
  REQUIRE(game.submit(greens, campaign::MoveFleet{league, goal}) == Result::kAccepted);
  wait(game, game.content().courier_days(game.seat(greens).at, way.front()));
  REQUIRE(heard(game, kPlayer, EventKind::kCourierCaught));
  const auto message = std::ranges::find(game.news(), kPlayer, &campaign::Message::reader);
  CHECK(message->event.other == greens);
  CHECK(message->event.detail == game.content().systems[goal.index].name);
  for (int i = 0; i < 300; ++i) {
    REQUIRE(game.step());
    CHECK_FALSE(heard(game, greens, EventKind::kCourierCaught));
  }
  CHECK(game.find_fleet(league)->at == far);
}

TEST_CASE("the dangers named before an order are those the player has heard of") {
  auto [game, frigate, league, halfway, far] = passage(true);
  CHECK(game.courier_dangers(kPlayer, far).empty());
  wait(game, game.content().courier_days(game.seat(kPlayer).at, halfway) + 1);
  CHECK(game.courier_dangers(kPlayer, far) == std::vector{halfway});
  CHECK(game.courier_dangers(kPlayer, halfway).empty());
}

TEST_CASE("couriers survive saving, and those from older saves get through") {
  auto [game, frigate, league, halfway, far] = passage(true);
  REQUIRE(game.submit(kPlayer, campaign::MoveFleet{frigate, halfway}) == Result::kAccepted);
  REQUIRE(game.step());
  const auto finish = [&](campaign::Campaign copy) {
    wait(copy, copy.content().courier_days(copy.seat(kPlayer).at, far));
    return !copy.find_fleet(frigate)->in_port();
  };
  const std::string saved = campaign::save(game);
  CHECK_FALSE(finish(campaign::load(game.content(), saved)));
  std::string old = std::regex_replace(saved, std::regex(R"("version":7)"), "\"version\":6");
  old = std::regex_replace(
      old, std::regex(R"re(,"sent_day":\d+,"sent_from":\{"index":\d+\})re"), "");
  old = std::regex_replace(old, std::regex(R"("caught":false,)"), "");
  REQUIRE(old.size() < saved.size() - 40);
  CHECK(finish(campaign::load(game.content(), old)));
}

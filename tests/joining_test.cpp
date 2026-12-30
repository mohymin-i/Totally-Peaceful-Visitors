// How systems join the player, how fleets come to fight, and what pirates do about it all.

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "sim/campaign/campaign.hpp"
#include "sim/campaign/save.hpp"
#include "tests/campaign_help.hpp"

using namespace campaign_help;
using campaign::PartyKind;
using Catch::Approx;
using sim::ShipStatus;
using sim::Side;

namespace {

campaign::PartyId party(const std::string& id) { return content().find_party(id); }
campaign::SystemId place(const std::string& id) { return content().find_system(id); }
campaign::SystemState& system_in(campaign::State& state, const std::string& id) {
  return state.systems[place(id).index];
}
campaign::PartyId ruler(const campaign::Campaign& game, const std::string& id) {
  return game.state().systems[place(id).index].owner;
}
double support(const campaign::Campaign& game, const std::string& id) {
  return game.state().systems[place(id).index].support;
}
double opinion(const campaign::Campaign& game, const std::string& id) {
  return game.state().parties[party(id).index].opinion;
}
void wait(campaign::Campaign& game, int days) {
  for (int i = 0; i < days; ++i) REQUIRE(game.step());
}

// The player's fleet lies at this system, with money. There are no pirate bands to interfere, and
// guards are only there if asked for.
campaign::Campaign visiting(const std::string& id, bool guarded = false,
                            const std::function<void(campaign::State&)>& change = {}) {
  return with_state([&](campaign::State& state, const campaign::Content& data) {
    std::erase_if(state.fleets, [&](const campaign::Fleet& fleet) {
      return data.parties[fleet.owner.index].kind == PartyKind::kBand ||
             (!guarded && !(fleet.owner == kPlayer) && fleet.at == place(id));
    });
    player_fleet(state).at = place(id);
    state.parties[kPlayer.index].seat = place(id);
    state.parties[kPlayer.index].purse = {2000.0, 200.0, 2.0};
    if (change) change(state);
  });
}

campaign::FleetId fleet_of(const campaign::Campaign& game, const std::string& owner) {
  const auto found = std::ranges::find(game.state().fleets, party(owner), &campaign::Fleet::owner);
  REQUIRE(found != game.state().fleets.end());
  return found->id;
}

}  // namespace

// --- Conquest and raids ---

TEST_CASE("a system can only be taken or robbed once nobody defends it") {
  auto game = visiting("halcyon_wick", true);
  const auto fleet = flagship_fleet(game);
  CHECK(game.submit(kPlayer, campaign::ConquerSystem{fleet}) == Result::kDefended);
  CHECK(game.submit(kPlayer, campaign::RaidSystem{fleet}) == Result::kDefended);
  CHECK(ruler(game, "halcyon_wick") == party("halcyon_wick"));
}

TEST_CASE("conquest makes enemies, frightens the neighbors and pays late") {
  auto game = visiting("halcyon_wick");
  const auto fleet = flagship_fleet(game);
  const double before = opinion(game, "halcyon_wick");
  std::vector<double> supports;
  for (const auto& system : game.state().systems) supports.push_back(system.support);
  REQUIRE(game.submit(kPlayer, campaign::ConquerSystem{fleet}) == Result::kAccepted);
  CHECK(ruler(game, "halcyon_wick") == kPlayer);
  const auto& rules = content().war;
  const auto& system = game.state().systems[place("halcyon_wick").index];
  CHECK(system.joined_day == game.day() + rules.conquest_settling_days);
  CHECK(game.submit(kPlayer, campaign::ConquerSystem{fleet}) == Result::kYourOwnSystem);
  wait(game, content().joining.hope_days);
  CHECK(opinion(game, "halcyon_wick") == Approx(before + rules.first_strike + rules.conquest));
  int frightened = 0;
  for (std::size_t i = 0; i < supports.size(); ++i) {
    const int days = content().courier_days(place("halcyon_wick"), {i});
    const bool near = days > 0 && days <= content().joining.hope_days;
    const double change = near ? content().joining.dread : 0.0;
    CHECK(game.state().systems[i].support == Approx(std::max(0.0, supports[i] + change)));
    frightened += near;
  }
  CHECK(frightened > 0);
}

TEST_CASE("a raid moves money once, and not again for a while") {
  auto game = visiting("ubertous_lea");
  const auto fleet = flagship_fleet(game);
  const auto yellows = party("yellows");
  const double mine = game.purse(kPlayer).materiel;
  const double theirs = game.purse(yellows).materiel;
  REQUIRE(game.submit(kPlayer, campaign::RaidSystem{fleet}) == Result::kAccepted);
  const double loot = game.purse(kPlayer).materiel - mine;
  CHECK(loot == Approx(3.0 * content().systems[place("ubertous_lea").index].materiel));
  CHECK(game.purse(yellows).materiel == Approx(theirs - loot));
  CHECK(ruler(game, "ubertous_lea") == yellows);
  CHECK(game.state().parties[yellows.index].at_war);
  CHECK(game.submit(kPlayer, campaign::RaidSystem{fleet}) == Result::kRaidedLately);
}

TEST_CASE("attacking an ally is a betrayal, and attacking pirates offends nobody else") {
  auto game = visiting("halcyon_wick", true, [](campaign::State& state) {
    state.parties[party("halcyon_wick").index].ally = true;
  });
  const double before = opinion(game, "halcyon_wick");
  const double others = opinion(game, "purples");
  REQUIRE(game.submit(kPlayer, campaign::AttackFleet{flagship_fleet(game),
                                                     fleet_of(game, "halcyon_wick")}) ==
          Result::kAccepted);
  CHECK_FALSE(game.state().parties[party("halcyon_wick").index].ally);
  REQUIRE(game.state().acts.size() == 1);
  CHECK(game.state().acts[0].amount == content().war.betrayal);
  CHECK(before == opinion(game, "halcyon_wick"));  // Until they hear of it.
  CHECK(others == opinion(game, "purples"));

  auto pirates = visiting("esurient_den", true);
  REQUIRE(pirates.submit(kPlayer, campaign::AttackFleet{flagship_fleet(pirates),
                                                        fleet_of(pirates, "esurient_den")}) ==
          Result::kAccepted);
  CHECK(pirates.state().acts.empty());
}

// --- Battles ---

TEST_CASE("time stands still until the player's battle is fought") {
  auto game = visiting("halcyon_wick", true);
  const auto fleet = flagship_fleet(game);
  const auto guard = fleet_of(game, "halcyon_wick");
  REQUIRE(game.submit(kPlayer, campaign::AttackFleet{fleet, guard}) == Result::kAccepted);
  REQUIRE(game.waiting_battle());
  const int day = game.day();
  CHECK_FALSE(game.step());
  CHECK(game.day() == day);
  CHECK(game.submit(kPlayer, campaign::MoveFleet{fleet, place("rathe_stead")}) ==
        Result::kInBattle);
  CHECK(game.submit(kPlayer, campaign::AttackFleet{fleet, guard}) == Result::kInBattle);

  // The battle itself can be saved, and turns out the same.
  auto copy = campaign::load(content(), campaign::save(game));
  REQUIRE(copy.waiting_battle());
  game.fight(*game.waiting_battle());
  copy.fight(*copy.waiting_battle());
  CHECK(campaign::save(game) == campaign::save(copy));
  CHECK_FALSE(game.waiting_battle());
  CHECK(game.step());
}

TEST_CASE("the player always fights on the player's side") {
  auto game = visiting("halcyon_wick", true);
  const auto mine = flagship_fleet(game);
  const auto theirs = fleet_of(game, "halcyon_wick");
  CHECK(game.sides({mine, theirs}) == std::pair(mine, theirs));
  CHECK(game.sides({theirs, mine}) == std::pair(mine, theirs));
  REQUIRE(game.submit(party("halcyon_wick"), campaign::AttackFleet{theirs, mine}) ==
          Result::kAccepted);
  CHECK(game.waiting_battle());
}

TEST_CASE("only as many ships fight as there is room for, the strongest first") {
  auto game = visiting("halcyon_wick", true, [](campaign::State& state) {
    for (int i = 0; i < 9; ++i) {
      player_fleet(state).ships.push_back(
          extra_ship(content(), "light_frigate", "Extra " + std::to_string(i), 9000 + i));
    }
  });
  const auto scenario = game.scenario({flagship_fleet(game), fleet_of(game, "halcyon_wick")});
  const auto mine = std::ranges::count(scenario.ships, Side::kPlayer, &sim::ShipSetup::side);
  CHECK(static_cast<std::size_t>(mine) == content().meeting.player_places.size());
  const auto cruiser = std::ranges::find(scenario.ships, "heavy_cruiser",
                                         [](const auto& ship) { return ship.ship_class.id; });
  CHECK(cruiser != scenario.ships.end());
}

TEST_CASE("nearby systems give up after a major defeat, but only if nobody guards them") {
  auto game = visiting("dern_hythe", true, [](campaign::State& state) {
    for (auto& fleet : state.fleets) {
      if (fleet.owner == party("greens") && fleet.at == place("eath_ham")) {
        fleet.at = place("dern_hythe");
      }
    }
  });
  const auto mine = flagship_fleet(game);
  const auto theirs = fleet_with(game, "Rightful Owner");
  auto result = quiet_result(game, mine, theirs);
  result.holds_field = Side::kPlayer;
  for (auto& ship : result.ships) {
    if (ship.side == Side::kEnemy) ship.status = ShipStatus::kSurrendered;
  }
  const int before = count_systems(game, party("greens"));
  game.conclude_battle(mine, theirs, result);
  CHECK(count_systems(game, party("greens")) == before);  // Nobody has heard of it.
  std::vector<campaign::Rumor> giving_up;
  for (const auto& rumor : game.state().rumors) {
    if (rumor.abandons) giving_up.push_back(rumor);
  }
  REQUIRE(giving_up.size() == 3);
  std::vector<bool> guarded;
  for (const auto& rumor : giving_up) {
    CHECK_FALSE(rumor.at == place("eath_ham"));
    guarded.push_back(game.defender(party("greens"), rumor.at).has_value());
  }
  wait(game, 150);
  for (std::size_t i = 0; i < giving_up.size(); ++i) {
    const auto owner = game.state().systems[giving_up[i].at.index].owner;
    CHECK(owner == (guarded[i] ? party("greens") : kPlayer));
  }
  CHECK(std::ranges::count(guarded, false) > 0);
}

// --- Revolts ---

TEST_CASE("people who like the player enough can rise up") {
  const int days = content().joining.revolt_days;
  for (const bool guarded : {false, true}) {
    auto game = visiting("rathe_stead", false, [&](campaign::State& state) {
      system_in(state, "rathe_stead").support = 75.0;
      if (!guarded) return;
      state.fleets.push_back({{9999},
                              party("greens"),
                              place("rathe_stead"),
                              {},
                              0,
                              {extra_ship(content(), "light_frigate", "Guard", 9998)}});
    });
    const double income = game.monthly_materiel(party("greens"));
    REQUIRE(game.submit(kPlayer, campaign::CallRevolt{place("rathe_stead")}) == Result::kAccepted);
    CHECK(game.submit(kPlayer, campaign::CallRevolt{place("rathe_stead")}) ==
          Result::kAlreadyInRevolt);
    CHECK(game.monthly_materiel(party("greens")) < income);
    wait(game, days - 1);
    CHECK(ruler(game, "rathe_stead") == party("greens"));
    CHECK(game.known(kPlayer, place("rathe_stead")).view.in_revolt);
    wait(game, 1);
    CHECK(ruler(game, "rathe_stead") == (guarded ? party("greens") : kPlayer));
    if (guarded) CHECK(support(game, "rathe_stead") <= content().joining.crushed_support);
  }
}

TEST_CASE("a revolt needs support, and a foreign ruler") {
  auto game = visiting("rathe_stead");
  CHECK(game.submit(kPlayer, campaign::CallRevolt{place("rathe_stead")}) ==
        Result::kNotEnoughSupport);
  const double before = support(game, "rathe_stead");
  const double purse = game.purse(kPlayer).materiel;
  REQUIRE(game.submit(kPlayer, campaign::SendAid{place("rathe_stead"), 65.0}) == Result::kAccepted);
  CHECK(support(game, "rathe_stead") == Approx(before + 26.0));
  CHECK(game.purse(kPlayer).materiel == Approx(purse - 65.0));
  CHECK(game.submit(kPlayer, campaign::CallRevolt{place("rathe_stead")}) == Result::kAccepted);
  for (const double wrong : {0.0, -5.0, std::numeric_limits<double>::quiet_NaN()}) {
    CHECK(game.submit(kPlayer, campaign::SendAid{place("rathe_stead"), wrong}) ==
          Result::kInvalidValue);
  }
  auto free = visiting("halcyon_wick");
  CHECK(free.submit(kPlayer, campaign::CallRevolt{place("halcyon_wick")}) == Result::kCannotRevolt);
}

TEST_CASE("taking a system in revolt frees it") {
  auto game = visiting("rathe_stead", false, [](campaign::State& state) {
    system_in(state, "rathe_stead").support = 75.0;
  });
  REQUIRE(game.submit(kPlayer, campaign::CallRevolt{place("rathe_stead")}) == Result::kAccepted);
  const auto acts = game.state().acts.size();
  REQUIRE(game.submit(kPlayer, campaign::ConquerSystem{flagship_fleet(game)}) == Result::kAccepted);
  CHECK(game.state().acts.size() == acts);
  CHECK(game.state().systems[place("rathe_stead").index].joined_day == game.day());
}

// --- Letters ---

TEST_CASE("independent worlds join by treaty, purchase or referendum if they think well of it") {
  const auto wick = party("halcyon_wick");
  struct Case {
    campaign::Command command;
    double needed;
    int extra_days;
  };
  const auto& rules = content().joining;
  const std::vector<Case> cases{
      {campaign::OfferTreaty{wick}, rules.treaty_opinion, 0},
      {campaign::OfferPurchase{wick}, rules.purchase_opinion, 0},
      {campaign::AskReferendum{wick}, rules.vote_opinion, rules.vote_days},
  };
  for (const auto& [command, needed, extra_days] : cases) {
    for (const bool liked : {true, false}) {
      auto game = visiting("halcyon_wick", true, [&](campaign::State& state) {
        state.parties[wick.index].opinion = needed + (liked ? 1.0 : -1.0);
        system_in(state, "halcyon_wick").support = 90.0;
      });
      const double before = game.purse(kPlayer).materiel;
      const double price = std::holds_alternative<campaign::OfferPurchase>(command)
                               ? game.purchase_price(wick)
                               : 0.0;
      REQUIRE(game.submit(kPlayer, command) == Result::kAccepted);
      CHECK(game.purse(kPlayer).materiel == Approx(before - price));
      const double monthly = game.monthly_materiel(kPlayer) / content().economy.days_per_month;
      wait(game, 3);
      if (!liked) CHECK(game.purse(kPlayer).materiel == Approx(before + 3 * monthly));
      wait(game, extra_days);
      CHECK(ruler(game, "halcyon_wick") == (liked ? kPlayer : wick));
      // The guards come along.
      CHECK(game.defender(kPlayer, place("halcyon_wick")));
      CHECK(game.defender(wick, place("halcyon_wick")).has_value() == !liked);
    }
  }
}

TEST_CASE("a treaty is worth nothing without ships close by") {
  const auto wick = party("halcyon_wick");
  auto game = visiting("rathe_stead", false, [&](campaign::State& state) {
    state.parties[wick.index].opinion = 90.0;
    player_fleet(state).at = place("orgulous_burh");
  });
  CHECK(game.protection(place("halcyon_wick")) == 0.0);
  REQUIRE(game.submit(kPlayer, campaign::OfferTreaty{wick}) == Result::kAccepted);
  wait(game, 300);
  CHECK(ruler(game, "halcyon_wick") == wick);
}

TEST_CASE("a lost vote costs support") {
  auto game = visiting("halcyon_wick", true, [](campaign::State& state) {
    state.parties[party("halcyon_wick").index].opinion = 50.0;
    system_in(state, "halcyon_wick").support = 35.0;
  });
  REQUIRE(game.submit(kPlayer, campaign::AskReferendum{party("halcyon_wick")}) ==
          Result::kAccepted);
  wait(game, content().joining.vote_days + 2);
  CHECK(ruler(game, "halcyon_wick") == party("halcyon_wick"));
  CHECK(support(game, "halcyon_wick") == Approx(25.0));
}

TEST_CASE("allies stay independent and open their docks") {
  auto game = visiting("halcyon_wick", true, [](campaign::State& state) {
    state.parties[party("halcyon_wick").index].opinion = 50.0;
    player_fleet(state).ships[0].condition.hull *= 0.5;
  });
  const auto ship = player_fleet(const_cast<campaign::State&>(game.state())).ships[0].number;
  CHECK(game.submit(kPlayer, campaign::RepairShip{ship, 1.0}) == Result::kNotYourSystem);
  REQUIRE(game.submit(kPlayer, campaign::OfferAlliance{party("halcyon_wick")}) ==
          Result::kAccepted);
  wait(game, 3);
  CHECK(ruler(game, "halcyon_wick") == party("halcyon_wick"));
  CHECK(game.submit(kPlayer, campaign::OfferAlliance{party("halcyon_wick")}) ==
        Result::kAlreadyAllied);
  CHECK(game.submit(kPlayer, campaign::RepairShip{ship, 1.0}) == Result::kAccepted);
}

TEST_CASE("pirate rulers only listen to money") {
  auto game = visiting("esurient_den", true);
  const auto den = party("esurient_den");
  CHECK(game.submit(kPlayer, campaign::OfferTreaty{den}) == Result::kPiratesRefuse);
  CHECK(game.submit(kPlayer, campaign::OfferAlliance{den}) == Result::kPiratesRefuse);
  CHECK(game.submit(kPlayer, campaign::AskReferendum{den}) == Result::kPiratesRefuse);
  CHECK(game.submit(kPlayer, campaign::OfferTreaty{party("greens")}) == Result::kNotIndependent);
  REQUIRE(game.submit(kPlayer, campaign::OfferPurchase{den}) == Result::kAccepted);
  wait(game, 3);
  CHECK(ruler(game, "esurient_den") == kPlayer);
}

TEST_CASE("supplies can be sent once the player has heard that they are wanted") {
  const auto wick = party("halcyon_wick");
  auto game = visiting("halcyon_wick", true, [&](campaign::State& state) {
    state.parties[wick.index].favor = campaign::Favor{std::nullopt, 50.0, 1, 300};
  });
  CHECK(game.submit(kPlayer, campaign::GrantFavor{wick}) == Result::kNoFavorAsked);
  wait(game, 1);
  const double before = opinion(game, "halcyon_wick");
  REQUIRE(game.submit(kPlayer, campaign::GrantFavor{wick}) == Result::kAccepted);
  wait(game, 5);
  CHECK(opinion(game, "halcyon_wick") == Approx(before + content().favors.supplies_opinion));
  CHECK_FALSE(game.state().parties[wick.index].favor);
}

// --- Pirate bands ---

TEST_CASE("a band's lair has to be found before it can be attacked there") {
  auto game = with_state([](campaign::State& state, const campaign::Content&) {
    player_fleet(state).at = place("mizzly_worth");
    state.parties[kPlayer.index].purse.intel = 1.0;
    state.parties[party("halcyon_wick").index].favor =
        campaign::Favor{party("good_cheer"), 0.0, 0, 1000};
  });
  const auto band = party("good_cheer");
  const auto target = fleet_of(game, "good_cheer");
  const campaign::AttackFleet attack{flagship_fleet(game), target};
  for (const auto& fleet : game.known(kPlayer, place("mizzly_worth")).view.fleets) {
    CHECK_FALSE(fleet.owner == band);
  }
  CHECK(game.submit(kPlayer, attack) == Result::kNoTarget);
  REQUIRE(game.submit(kPlayer, campaign::LocateBand{band}) == Result::kAccepted);
  CHECK(game.purse(kPlayer).intel == 0.0);
  CHECK(game.submit(kPlayer, campaign::LocateBand{band}) == Result::kAlreadyKnown);
  REQUIRE(game.submit(kPlayer, attack) == Result::kAccepted);

  // Beating the whole band does a favor for whoever asked.
  auto result = quiet_result(game, attack.fleet, target);
  result.holds_field = Side::kPlayer;
  for (auto& ship : result.ships) {
    if (ship.side == Side::kEnemy) ship.status = ShipStatus::kSurrendered;
  }
  const double before = opinion(game, "halcyon_wick");
  game.conclude_battle(attack.fleet, target, result);
  CHECK(happened(game, EventKind::kBandDestroyed));
  CHECK_FALSE(game.state().parties[party("halcyon_wick").index].favor);
  wait(game, content().courier_days(place("mizzly_worth"), place("halcyon_wick")));
  CHECK(opinion(game, "halcyon_wick") >= before + content().favors.pirates_opinion);
}

TEST_CASE("bands rob others but never their patron, each other or the lair's own system") {
  int raids = 0;
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    auto game = start(seed);
    for (int day = 0; day < 1200; ++day) {
      if (!game.step()) game.fight(*game.waiting_battle());
      for (const auto& event : game.events()) {
        if (event.kind != EventKind::kRaided) continue;
        ++raids;
        const auto& band = content().parties[event.other.index];
        REQUIRE(band.kind == PartyKind::kBand);
        CHECK_FALSE(campaign::is_pirate(content().parties[event.who.index].kind));
        CHECK_FALSE(band.patron == event.who);
        CHECK_FALSE(event.at == band.capital);
      }
    }
    for (std::size_t i = 0; i < content().parties.size(); ++i) {
      if (content().parties[i].kind == PartyKind::kBand) CHECK(count_systems(game, {i}) == 0);
    }
  }
  CHECK(raids > 10);
}

TEST_CASE("a band never robs its patron, whoever that is") {
  int robbed[2] = {0, 0};
  for (const bool friends : {false, true}) {
    auto data = content();
    for (auto& other : data.parties) {
      if (other.kind != PartyKind::kBand) continue;
      other.patron.reset();
      if (friends) other.patron = party("yellows");
    }
    auto game = campaign::Campaign(data, sim::Random(1));
    for (int day = 0; day < 1200; ++day) {
      if (!game.step()) game.fight(*game.waiting_battle());
      for (const auto& event : game.events()) {
        robbed[friends] += event.kind == EventKind::kRaided && event.who == party("yellows");
      }
    }
  }
  CHECK(robbed[0] > 0);
  CHECK(robbed[1] == 0);
}

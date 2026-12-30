// The five acts from the canceled election to the peace, and the factions that fight meanwhile.

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <map>
#include <set>

#include "sim/campaign/campaign.hpp"
#include "sim/campaign/save.hpp"
#include "tests/campaign_help.hpp"

using namespace campaign_help;
using campaign::StoryPhase;
using Catch::Approx;
using sim::ShipStatus;
using sim::Side;

namespace {

campaign::PartyId party(const std::string& id) { return full_content().find_party(id); }
campaign::SystemId place(const std::string& id) { return full_content().find_system(id); }
campaign::PartyId ruler(const campaign::Campaign& game, const std::string& id) {
  return game.state().systems[place(id).index].owner;
}
campaign::Campaign full_start(std::uint64_t seed = 1) {
  return {full_content(), sim::Random(seed)};
}

// The whole campaign with the factions at war, but no key battles. The change comes before day 1.
campaign::Campaign only_war(const std::function<void(campaign::State&)>& change = {},
                            bool feud = true) {
  auto data = full_content();
  for (auto& other : data.parties) {
    if (!feud) other.enemies.clear();
  }
  data.story.first_day = 1'000'000;
  data.bands.rest_days = 1'000'000;
  auto state = campaign::Campaign(data, sim::Random(1)).state();
  std::erase_if(state.fleets, [&](const campaign::Fleet& fleet) {
    return data.parties[fleet.owner.index].kind == campaign::PartyKind::kBand;
  });
  for (auto& other : state.parties) other.strikes_from_day = 0;
  if (change) change(state);
  return {data, state};
}

const campaign::Fleet& force(const campaign::Campaign& game) {
  REQUIRE(game.state().story.force);
  const auto* fleet = game.find_fleet(*game.state().story.force);
  REQUIRE(fleet != nullptr);
  return *fleet;
}

// Ends the waiting battle at once. The losers surrender.
void decide(campaign::Campaign& game, Side winner) {
  const auto encounter = game.waiting_battle();
  REQUIRE(encounter);
  const auto [mine, theirs] = game.sides(*encounter);
  auto result = sim::battle_result(sim::Battle(game.scenario(*encounter), sim::Random(1)));
  result.holds_field = winner;
  result.score = winner == Side::kPlayer ? 1.0 : -1.0;
  for (auto& ship : result.ships) {
    if (ship.side != winner) ship.status = ShipStatus::kSurrendered;
  }
  game.conclude_battle(mine, theirs, result);
}

// Puts the flagship's fleet somewhere, as good as new.
void appear(campaign::Campaign& game, campaign::SystemId at) {
  auto state = game.state();
  auto& fleet = *std::ranges::find(state.fleets, flagship_fleet(game), &campaign::Fleet::id);
  fleet.at = at;
  fleet.path.clear();
  for (auto& ship : fleet.ships) {
    ship.dock_until = 0;
    ship.repaired_share = 0.0;
    ship.condition = sim::new_condition(game.ship_class(ship));
  }
  game = campaign::Campaign(game.content(), state);
}

// Until the first squadron stands before the player at Rathe Stead.
campaign::Campaign first_battle(std::uint64_t seed = 1) {
  auto game = full_start(seed);
  while (!game.waiting_battle()) {
    REQUIRE(game.day() < 200);
    REQUIRE(game.step());
  }
  REQUIRE(game.is_story_force(game.sides(*game.waiting_battle()).second));
  return game;
}

}  // namespace

// --- The story ---

TEST_CASE("the story matches the design") {
  const auto& data = full_content();
  std::vector<std::size_t> battles;
  std::vector<std::string> against;
  std::set<std::size_t> gained;
  std::map<std::size_t, campaign::PartyId> borders;
  std::map<std::string, int> count;
  for (const auto& [system, owner] : data.story.borders) {
    borders[system.index] = owner;
    ++count[data.parties[owner.index].id];
  }
  for (const auto& act : data.story.acts) {
    battles.push_back(act.battles.size());
    against.push_back(data.parties[act.against.index].id);
    for (const auto& battle : act.battles) {
      for (const auto& list : {battle.gains, battle.rises}) {
        for (const auto system : list) {
          CHECK(data.systems[system.index].owner == act.against);
          CHECK(borders.at(system.index) == kPlayer);  // The peace takes no reward back.
          CHECK(gained.insert(system.index).second);
        }
      }
      CHECK(battle.force.size() + battle.reinforcements.size() <= data.meeting.enemy_places.size());
    }
  }
  CHECK(battles == std::vector<std::size_t>{3, 3, 3, 4, 2});
  CHECK(against == std::vector<std::string>{"greens", "purples", "greens", "yellows", "greens"});
  CHECK(count == std::map<std::string, int>{{"player", 13}, {"greens", 10}, {"purples", 4}});
  CHECK(gained.size() == 12);  // The last colony is freed by the treaty.
}

TEST_CASE("the story can be played to the peace, and always ends the same way") {
  for (const std::uint64_t seed : {1, 2, 3}) {
    auto game = full_start(seed);
    int key_battles = 0;
    while (game.state().story.phase != StoryPhase::kPeaceOffered) {
      REQUIRE(game.day() < 8000);
      if (const auto waiting = game.waiting_battle()) {
        key_battles += game.is_story_force(game.sides(*waiting).second);
        decide(game, Side::kPlayer);
        continue;
      }
      const campaign::KeyBattle battle = *game.key_battle();
      const auto mine = flagship_fleet(game);
      if (game.state().story.phase == StoryPhase::kOpen) {
        const auto there = force(game);
        const auto& own = *game.find_fleet(mine);
        if (!own.in_port() || !(own.at == battle.at)) appear(game, battle.at);
        if (there.in_port() && !game.state().story.force_attacks) {
          INFO("day " << game.day() << ", " << battle.id << ", attempt "
                      << game.state().story.attempt << ", squadron at "
                      << game.content().systems[there.at.index].id);
          REQUIRE(there.at == battle.at);
          REQUIRE(game.submit(kPlayer, campaign::AttackFleet{mine, there.id}) == Result::kAccepted);
          continue;
        }
      }
      CHECK(game.submit(kPlayer, campaign::SignPeace{}) == Result::kNoPeaceOffered);
      game.step();
    }
    CHECK(key_battles == 15);
    CHECK(game.outcome() == campaign::Outcome::kOngoing);
    // Whatever else the player has taken from the factions goes back.
    give_system(game, "eath_ham", kPlayer);
    give_system(game, "orgulous_burh", kPlayer);
    // The offer has to reach the player first.
    while (game.submit(kPlayer, campaign::SignPeace{}) != Result::kAccepted) {
      REQUIRE(game.day() < 8000);
      if (game.waiting_battle()) decide(game, Side::kPlayer);
      game.step();
    }
    CHECK(game.outcome() == campaign::Outcome::kWon);
    CHECK(count_systems(game, party("greens")) == 10);
    CHECK(count_systems(game, party("purples")) == 4);
    CHECK(count_systems(game, party("yellows")) == 0);
    CHECK(count_systems(game, kPlayer) >= 13);
    for (const auto& other : game.state().parties) CHECK_FALSE(other.at_war);
    // Nobody fights on.
    const auto rulers = game.state().systems;
    for (int day = 0; day < 400; ++day) {
      if (game.waiting_battle()) decide(game, Side::kPlayer);
      game.step();
    }
    for (std::size_t i = 0; i < rulers.size(); ++i) {
      CHECK(game.state().systems[i].owner == rulers[i].owner);
    }
  }
}

TEST_CASE("the colony rises, a militia joins, and the League answers with a squadron") {
  auto game = first_battle();
  CHECK(ruler(game, "rathe_stead") == kPlayer);
  CHECK(count_ships(game, kPlayer) == 3);
  CHECK(game.key_battle()->id == "disobeying_orders");
  CHECK(game.scenario(*game.waiting_battle()).title == "Disobeying Orders");
}

TEST_CASE("word of a key battle takes time like any other news") {
  auto game = full_start();
  const auto& data = game.content();
  while (game.state().story.phase == StoryPhase::kWaiting) REQUIRE(game.step());
  const int days = data.courier_days(place("dern_hythe"), place("rathe_stead"));
  REQUIRE(days > 0);
  for (int i = 0; i < days; ++i) {
    CHECK_FALSE(game.knows_key_battle());
    REQUIRE(game.step());
  }
  CHECK(game.knows_key_battle());
}

TEST_CASE("a lost key battle comes back stronger, later, and never takes the last system") {
  auto game = first_battle();
  REQUIRE(count_systems(game, kPlayer) == 1);
  std::size_t strength = force(game).ships.size();
  int pause = 0;
  for (int attempt = 1; attempt <= 3; ++attempt) {
    const int day = game.day();
    decide(game, Side::kEnemy);
    CHECK(ruler(game, "rathe_stead") == kPlayer);
    CHECK(game.state().story.attempt == attempt);
    CHECK(game.state().story.next_day - day > pause);
    pause = game.state().story.next_day - day;
    // It is reinforced once, and does not grow from the ships it captured.
    CHECK(force(game).ships.size() == 2);
    CHECK(force(game).ships.size() >= strength);
    strength = force(game).ships.size();
    CHECK(game.key_battle()->id == "disobeying_orders");
    // Give the player something to lose again.
    auto state = game.state();
    state.parties[party("greens").index].strikes_from_day = 1'000'000;
    state.fleets.push_back({{9000 + attempt},
                            kPlayer,
                            place("rathe_stead"),
                            {},
                            0,
                            {extra_ship(game.content(), "light_frigate",
                                        "Again " + std::to_string(attempt), 9100 + attempt)}});
    game = campaign::Campaign(game.content(), state);
    while (!(game.waiting_battle() &&
             game.is_story_force(game.sides(*game.waiting_battle()).second))) {
      REQUIRE(game.day() < 5000);
      if (game.waiting_battle()) decide(game, Side::kPlayer);
      game.step();
    }
  }
}

TEST_CASE("a squadron that wins takes the system if the player has another") {
  auto game = first_battle();
  auto state = game.state();
  state.systems[place("halcyon_wick").index].owner = kPlayer;
  game = campaign::Campaign(game.content(), state);
  decide(game, Side::kEnemy);
  CHECK(ruler(game, "rathe_stead") == party("greens"));
  CHECK_FALSE(game.state().story.force_attacks);  // Now it waits to be driven out.
  CHECK(force(game).at == place("rathe_stead"));
}

TEST_CASE("a key battle nobody comes to is lost") {
  auto game = full_start();
  while (game.state().story.phase == StoryPhase::kWaiting) REQUIRE(game.step());
  auto state = game.state();
  for (auto& fleet : state.fleets) {
    if (fleet.owner == kPlayer) fleet.at = place("halcyon_wick");
  }
  game = campaign::Campaign(game.content(), state);
  bool lost = false;
  while (!lost) {
    REQUIRE(game.day() < 200);
    REQUIRE(game.step());
    lost = happened(game, EventKind::kKeyBattleLost);
  }
  CHECK(game.state().story.attempt == 1);
}

TEST_CASE("the story survives saving") {
  auto game = first_battle();
  auto copy = campaign::load(full_content(), campaign::save(game));
  for (auto* one : {&game, &copy}) {
    decide(*one, Side::kPlayer);
    for (int day = 0; day < 200; ++day) {
      if (one->waiting_battle()) one->fight(*one->waiting_battle());
      one->step();
    }
  }
  CHECK(campaign::save(game) == campaign::save(copy));
}

// --- The factions ---

TEST_CASE("headquarters plan by what they have heard, not by what is true") {
  const auto purples = party("purples");
  const auto run = [&](bool surprise) {
    return only_war([&](campaign::State& state) {
      for (auto& other : state.parties) other.at_war = false;
      if (!surprise) return;
      // Three cruisers nobody has heard of, at a place the Purples want.
      state.fleets.push_back({{9000}, party("greens"), place("frore_mere"), {}, 0, {}});
      for (int i = 0; i < 3; ++i) {
        state.fleets.back().ships.push_back(
            extra_ship(full_content(), "heavy_cruiser", "Surprise " + std::to_string(i), 9001 + i));
      }
    });
  };
  auto calm = run(false);
  auto tense = run(true);
  const int heard = full_content().courier_days(place("frore_mere"), calm.seat(purples).at);
  const auto targets = [&](const campaign::Campaign& game) {
    std::vector<std::pair<std::int64_t, std::size_t>> list;
    for (const auto& mission : game.state().parties[purples.index].missions) {
      list.emplace_back(mission.fleet.number, mission.to.index);
    }
    return list;
  };
  bool planned = false;
  while (calm.day() < heard) {
    REQUIRE(targets(calm) == targets(tense));
    planned = planned || !targets(calm).empty();
    REQUIRE(calm.step());
    REQUIRE(tense.step());
  }
  CHECK(planned);
  // They do see it once the news is there.
  tense.step();
  double seen = 0.0;
  for (const auto& fleet : tense.known(purples, place("frore_mere")).view.fleets) {
    for (const auto& ship : fleet.ships) seen += ship.points;
  }
  CHECK(seen > 1000.0);
}

TEST_CASE("the League strikes back once the player's ships are worn down") {
  const auto greens = party("greens");
  for (const bool worn : {false, true}) {
    auto game = only_war(
        [&](campaign::State& state) {
          state.parties[greens.index].at_war = true;
          state.systems[place("nemorous_holt").index].owner = kPlayer;
          auto& fleet = player_fleet(state);
          fleet.at = place("nemorous_holt");
          fleet.ships.push_back(extra_ship(full_content(), "heavy_cruiser", "Second", 9001));
          if (!worn) return;
          for (auto& ship : fleet.ships) ship.condition.hull *= 0.4;
        },
        false);
    bool strikes = false;
    // It first looks where it last saw the player, so this takes a while.
    for (int day = 0; day < 500; ++day) {
      if (game.waiting_battle()) break;
      game.step();
      for (const auto& mission : game.state().parties[greens.index].missions) {
        strikes = strikes || mission.to == place("nemorous_holt");
      }
    }
    CHECK(strikes == worn);
  }
}

TEST_CASE("captains attack what they can beat and take what they want") {
  auto game = only_war([](campaign::State& state) {
    auto& fleet = *std::ranges::find_if(state.fleets, [](const campaign::Fleet& other) {
      return other.owner == party("greens") && other.ships.size() == 3;
    });
    fleet.at = place("yare_ford");
  });
  for (int day = 0; day < 5; ++day) REQUIRE(game.step());
  CHECK(ruler(game, "yare_ford") == party("greens"));
}

TEST_CASE("the League's own fleets leave the player alone while an act begins") {
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    auto game = first_battle(seed);
    const auto& rules = game.content().powers;
    decide(game, Side::kPlayer);
    const int until = game.content().story.first_day + rules.regroup_days;
    while (game.day() < until) {
      if (const auto waiting = game.waiting_battle()) {
        REQUIRE(game.is_story_force(game.sides(*waiting).second));
        decide(game, Side::kPlayer);
      }
      game.step();
      REQUIRE(ruler(game, "rathe_stead") == kPlayer);
    }
  }
}

TEST_CASE("nobody fights the same hopeless battle forever, and nobody grows without limit") {
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    auto game = full_start(seed);
    int fights = 0;
    for (int day = 0; day < 3000; ++day) {
      while (game.waiting_battle()) {
        ++fights;
        game.fight(*game.waiting_battle());
      }
      game.step();
    }
    CHECK(fights < 60);
    for (const char* id : {"greens", "purples", "yellows"}) {
      CHECK(count_ships(game, party(id)) < 40);
      CHECK(game.purse(party(id)).materiel < 1500.0);
      CHECK(count_systems(game, party(id)) >= 4);
    }
    CHECK(campaign::save(game).size() < 2'000'000);
  }
}

// --- Too many ships ---

TEST_CASE("a ship can be broken up, unless the admiral is aboard") {
  auto game = start();
  give_system(game, "rathe_stead", kPlayer);
  const auto before = game.purse(kPlayer);
  CHECK(game.submit(kPlayer, campaign::ScrapShip{ship_named(game, "Kind Regards")}) ==
        Result::kOnlyFlagship);
  const auto ship = ship_named(game, "Mild Concern");
  const double upkeep = -game.monthly_materiel(kPlayer);
  REQUIRE(game.submit(kPlayer, campaign::ScrapShip{ship}) == Result::kAccepted);
  CHECK(game.find_ship(ship) == nullptr);
  CHECK(game.purse(kPlayer).materiel > before.materiel);
  CHECK(game.purse(kPlayer).manpower == Approx(before.manpower + 8.0));
  CHECK(-game.monthly_materiel(kPlayer) < upkeep);
}

TEST_CASE("the League is no enemy until the player disobeys, and they hear why at once") {
  campaign::Campaign game(full_content(), sim::Random(4));
  const auto greens = party("greens");
  CHECK_FALSE(game.state().parties[greens.index].at_war);
  bool told = false;
  while (!told) {
    REQUIRE(game.step());
    const bool joined = game.state().systems[place("rathe_stead").index].owner == kPlayer;
    for (const auto& message : game.news()) {
      told = told ||
             (message.reader == kPlayer && message.event.kind == campaign::EventKind::kActBegan);
    }
    CHECK(joined == told);
    CHECK(game.state().parties[greens.index].at_war == told);
  }
}

// --- Hopelessness ---

namespace {

// The second key battle is open, and the player has next to nothing.
campaign::Campaign beaten(int systems, double materiel = 0.0) {
  auto game = first_battle();
  decide(game, Side::kPlayer);
  while (game.state().story.battle < 1 || game.state().story.phase != StoryPhase::kOpen) {
    REQUIRE(game.day() < 300);
    game.step();
  }
  auto state = game.state();
  for (auto& fleet : state.fleets) {
    if (!(fleet.owner == kPlayer)) continue;
    std::erase_if(fleet.ships, [](const auto& ship) { return !ship.flagship; });
    for (auto& ship : fleet.ships) ship.condition.hull *= 0.15;
  }
  std::erase_if(state.fleets, [](const auto& fleet) { return fleet.ships.empty(); });
  state.constructions.clear();
  const auto home = place("rathe_stead").index;
  if (systems == 0) {
    state.systems[home].owner = party("greens");
    state.parties[kPlayer.index].known[home].view.owner = party("greens");
  }
  state.parties[kPlayer.index].purse.materiel = materiel;
  auto data = full_content();
  // No help, and no enemies but the squadron.
  data.economy.militia_days = 1'000'000;
  data.economy.minimum_materiel = 1.0;
  data.systems[home].materiel = 0.0;
  for (auto& other : state.parties) other.strikes_from_day = 1'000'000;
  return {data, state};
}

bool told(campaign::Campaign& game, int days) {
  for (int day = 0; day < days; ++day) {
    while (const auto battle = game.waiting_battle()) game.fight(*battle);
    game.step();
    for (const auto& event : game.events()) {
      if (event.kind == campaign::EventKind::kHopeless) return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("a player who cannot win is told, once") {
  auto game = beaten(0);
  const int days = game.content().hopeless.days;
  CHECK_FALSE(told(game, days - 5));  // A bad month is not the end.
  CHECK(told(game, 10));
  CHECK(game.state().story.hope == campaign::Hope::kNone);
  CHECK_FALSE(told(game, 2 * days));
}

TEST_CASE("nobody is told so who can still pay for new ships") {
  auto game = beaten(1, 1000.0);
  CHECK(game.prospects() > 500.0);
  CHECK_FALSE(told(game, 2 * game.content().hopeless.days));
  // Without a shipyard, the same Materiel is worth nothing.
  CHECK(beaten(0, 1000.0).prospects() < 100.0);
}

TEST_CASE("a last stand has to be hopeless, and comes to an end") {
  for (const int systems : {0, 1}) {
    auto game = beaten(systems);
    CHECK(game.submit(kPlayer, campaign::FightOn{}) == campaign::Result::kStillHope);
    REQUIRE(told(game, 1000));
    CHECK(game.submit(kPlayer, campaign::FightOn{}) == campaign::Result::kAccepted);
    CHECK(game.submit(kPlayer, campaign::FightOn{}) == campaign::Result::kStillHope);
    game = campaign::load(game.content(), campaign::save(game));
    for (int day = 0; day < 1500 && game.outcome() == campaign::Outcome::kOngoing; ++day) {
      while (const auto battle = game.waiting_battle()) game.fight(*battle);
      game.step();
    }
    CHECK(game.outcome() == campaign::Outcome::kLost);
    CHECK(game.state().story.fought_on);
  }
}

TEST_CASE("beating the squadron in a last stand brings hope back") {
  auto game = beaten(1);
  REQUIRE(told(game, 1000));
  game.submit(kPlayer, campaign::FightOn{});
  while (!game.waiting_battle()) {
    REQUIRE(game.day() < 3000);
    game.step();
  }
  const auto before = game.state().story.battle;
  decide(game, Side::kPlayer);
  CHECK(game.state().story.battle == before + 1);
  CHECK(game.state().story.hope == campaign::Hope::kSome);
}

TEST_CASE("a legend is better liked from the first day") {
  const auto plain = full_start();
  auto game = full_start();
  game.set_admiral({"Quill", {}, false, true, 1});
  const double legend = game.content().opinions.legend;
  REQUIRE(legend > 0.0);
  for (std::size_t i = 1; i < game.state().parties.size(); ++i) {
    const auto& before = plain.state().parties[i];
    CHECK(game.state().parties[i].opinion == Approx(before.opinion + legend));
    const auto old_mood = plain.known_mood({i});
    if (old_mood) CHECK(game.known_mood({i})->opinion == Approx(old_mood->opinion + legend));
  }
}

TEST_CASE("campaigns saved before last stands existed still load") {
  auto text = campaign::save(first_battle());
  const auto remove = [&](const std::string& part, const std::string& instead = "") {
    const auto found = text.find(part);
    REQUIRE(found != std::string::npos);
    text.replace(found, part.size(), instead);
  };
  remove("\"version\":6", "\"version\":5");
  remove("\"hope\":0,");
  remove("\"fought_on\":false,");
  remove(",\"weak_since\":null");
  remove("\"campaign\":0,");
  remove("\"legend\":false,");
  const auto game = campaign::load(full_content(), text);
  CHECK(game.state().story.hope == campaign::Hope::kSome);
}

// Whether a whole campaign can be won, survived and lost, played by the automatic admiral of
// tools/run_campaign. The runner measures how often. These tests only keep it possible.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>

#include "tests/campaign_help.hpp"
#include "tools/automatic_admiral.hpp"

using namespace campaign_help;
using campaign::Outcome;

namespace {

constexpr int kYear = 360;

const Strategy& careful() {
  return *std::ranges::find(strategies(), std::string("careful"), &Strategy::name);
}

campaign::SystemId place(const std::string& id) { return full_content().find_system(id); }

// Plays until something happens, and returns whether it did.
template <typename Condition>
bool play_until(campaign::Campaign& game, int days, Condition condition) {
  AutomaticAdmiral admiral(game, careful());
  for (int day = 0; day < days && game.outcome() == Outcome::kOngoing; ++day) {
    if (condition()) return true;
    admiral.act();
    while (const auto battle = game.waiting_battle()) game.fight(*battle);
    game.step();
  }
  return condition();
}

// In how many of 10 campaigns something happens, counted no further than needed. Processors round
// differently, which is enough to turn a single campaign around, so a sample of 3 failed by chance.
constexpr int kEnough = 4;
template <typename Attempt>
int count_successes(Attempt attempt) {
  int successes = 0;
  for (std::uint64_t seed = 1; seed <= 10 && successes < kEnough; ++seed) {
    if (attempt(seed)) ++successes;
  }
  return successes;
}

std::size_t battles_won(const campaign::Campaign& game) {
  const auto& story = game.state().story;
  std::size_t won = story.battle;
  for (std::size_t i = 0; i < story.act; ++i) won += game.content().story.acts[i].battles.size();
  return won;
}

// A player with one system and a badly damaged fleet, at war with the Purples only.
campaign::Campaign worn_out(double player_worth) {
  auto data = full_content();
  data.powers.player_worth = player_worth;
  data.story.first_day = 1'000'000;
  data.bands.rest_days = 1'000'000;
  for (auto& party : data.parties) party.enemies.clear();
  auto state = campaign::Campaign(data, sim::Random(1)).state();
  std::erase_if(state.fleets, [&](const campaign::Fleet& fleet) {
    return data.parties[fleet.owner.index].kind == campaign::PartyKind::kBand;
  });
  auto& purples = state.parties[data.find_party("purples").index];
  purples.at_war = true;
  purples.strikes_from_day = 0;
  state.systems[place("rathe_stead").index].owner = kPlayer;
  state.parties[kPlayer.index].purse = {1000.0, 100.0, 0.0};
  std::erase_if(state.fleets, [&](const campaign::Fleet& fleet) {
    return !(fleet.owner == kPlayer) && fleet.at == place("rathe_stead");
  });
  for (auto& fleet : state.fleets) {
    if (!(fleet.owner == kPlayer)) continue;
    fleet.at = place("rathe_stead");
    for (auto& ship : fleet.ships) ship.condition.hull *= 0.2;
  }
  return {data, state};
}

const campaign::Fleet& player_fleet(const campaign::Campaign& game) {
  return *std::ranges::find(game.state().fleets, kPlayer, &campaign::Fleet::owner);
}

}  // namespace

TEST_CASE("a careful player can finish the campaign") {
  const int successes = count_successes([](std::uint64_t seed) {
    campaign::Campaign game(full_content(), sim::Random(seed));
    play_until(game, 30 * kYear, [] { return false; });
    return game.outcome() == Outcome::kWon;
  });
  CHECK(successes >= kEnough);
}

TEST_CASE("a player can recover from losing the flagship") {
  const int successes = count_successes([](std::uint64_t seed) {
    campaign::Campaign game(full_content(), sim::Random(seed));
    if (!play_until(game, 3 * kYear, [&] { return battles_won(game) == 2; })) return false;
    auto state = game.state();
    for (auto& fleet : state.fleets)
      std::erase_if(fleet.ships, [](const auto& ship) { return ship.flagship; });
    std::erase_if(state.fleets, [](const auto& fleet) { return fleet.ships.empty(); });
    game = campaign::Campaign(game.content(), state);
    return play_until(game, 15 * kYear, [&] { return battles_won(game) >= 5; });
  });
  CHECK(successes >= kEnough);
}

TEST_CASE("an enemy takes the home of a player whose ships are worn out") {
  const double worth = full_content().powers.player_worth;
  for (const bool docked : {false, true}) {
    // An enemy that only wants systems of its own would leave the player alone forever.
    for (const double player_worth : {0.0, worth}) {
      auto game = worn_out(player_worth);
      for (int day = 0; day < 2 * kYear && game.outcome() == Outcome::kOngoing; ++day) {
        // Repairs that begin when the enemy is already on its way, but not in sight.
        if (docked && day == 300) {
          for (const auto& ship : std::vector(player_fleet(game).ships)) {
            REQUIRE(game.submit(kPlayer, campaign::RepairShip{ship.number, 1.0}) ==
                    campaign::Result::kAccepted);
          }
        }
        while (const auto battle = game.waiting_battle()) game.fight(*battle);
        game.step();
      }
      const bool struck = player_worth > 0.0;
      CHECK((count_systems(game, kPlayer) == 0) == struck);
      // Ships that can still sail get away. Those in dock are lost together with the system.
      CHECK((game.outcome() == Outcome::kLost) == (struck && docked));
    }
  }
}

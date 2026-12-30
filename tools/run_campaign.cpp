// Plays whole campaigns without graphics and prints how they went, to balance them.
// With one campaign it tells the story of that one. With more it plays every seed from the first on
// and prints a summary, including where campaigns spend their time.

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "sim/campaign/campaign.hpp"
#include "tools/automatic_admiral.hpp"

namespace {

namespace campaign = sim::campaign;
using campaign::EventKind;
using campaign::kPlayer;

// What happened at one key battle.
struct Stage {
  bool reached = false;
  bool won = false;
  int began = 0;
  int ended = 0;
  int lost = 0;
  double points = 0.0;  // Of the player's fleet when it was won.
  double materiel = 0.0;
};

struct Record {
  campaign::Outcome outcome = campaign::Outcome::kOngoing;
  int days = 0;
  int battles = 0;
  int flagships_lost = 0;
  // Whether it won a key battle after losing a flagship.
  bool recovered = false;
  int most_systems = 0;
  // When the player was first told that there is no hope, and whether they won a key battle after.
  std::optional<int> hopeless_day;
  bool proved_wrong = false;
  std::vector<Stage> stages;
  // Where an unfinished campaign stands.
  std::string stuck;
};

double own_points(const campaign::Campaign& game) {
  double points = 0.0;
  for (const auto& fleet : game.own_fleets()) {
    for (const auto& ship : fleet.ships) points += ship.points;
  }
  return points;
}

int own_systems(const campaign::Campaign& game) {
  return static_cast<int>(
      std::ranges::count(game.state().systems, kPlayer, &campaign::SystemState::owner));
}

std::string describe_end(const campaign::Campaign& game) {
  std::size_t ships = 0;
  for (const auto& fleet : game.own_fleets()) ships += fleet.ships.size();
  const campaign::KeyBattle* battle = game.key_battle();
  std::ostringstream text;
  text << std::fixed << std::setprecision(0) << "day " << game.day() << ", "
       << (battle == nullptr ? "peace offered" : battle->id) << ": " << ships << " ships with "
       << own_points(game) << " points, " << own_systems(game) << " systems, "
       << game.purse(kPlayer).materiel << " Materiel (" << std::showpos
       << game.monthly_materiel(kPlayer) << std::noshowpos << " a month), "
       << game.purse(kPlayer).manpower << " Manpower";
  return text.str();
}

void tell(const campaign::Campaign& game, const campaign::Event& event) {
  const auto& content = game.content();
  const char* what = nullptr;
  switch (event.kind) {
    case EventKind::kActBegan:
      what = "act begins";
      break;
    case EventKind::kKeyBattleNear:
      what = "key battle comes up";
      break;
    case EventKind::kKeyBattleWon:
      what = "key battle won";
      break;
    case EventKind::kKeyBattleLost:
      what = "key battle lost";
      break;
    case EventKind::kPeaceOffered:
      what = "peace offered";
      break;
    case EventKind::kHopeless:
      what = "no hope left";
      break;
    case EventKind::kPeaceSigned:
      what = "peace signed";
      break;
    case EventKind::kSystemChangedHands:
      what = "changes hands";
      break;
    case EventKind::kBattle:
      what = "battle";
      break;
    case EventKind::kShipLost:
      what = "ship lost";
      break;
    case EventKind::kShipCaptured:
      what = "ship captured";
      break;
    case EventKind::kShipBuilt:
      what = "ship built";
      break;
    case EventKind::kMilitiaRaised:
      what = "militia raised";
      break;
    default:
      return;
  }
  const bool concerns_player = event.who == kPlayer || event.other == kPlayer;
  if (!concerns_player) return;
  std::cout << "day " << std::setw(5) << event.day << "  " << std::setw(20) << std::left << what
            << std::right << ' ' << content.systems[event.at.index].name << ", "
            << content.parties[event.who.index].name << " / "
            << content.parties[event.other.index].name << ' ' << event.detail << "  ["
            << static_cast<int>(own_points(game)) << " points, "
            << static_cast<int>(game.purse(kPlayer).materiel) << " Materiel, " << own_systems(game)
            << " systems]\n";
}

Record play(const campaign::Content& content, const Strategy& strategy, std::uint64_t seed,
            int years, bool talk) {
  campaign::Campaign game(content, sim::Random(seed));
  AutomaticAdmiral admiral(game, strategy);
  Record record;
  std::vector<std::string> ids;
  for (const auto& act : content.story.acts) {
    for (const auto& battle : act.battles) ids.push_back(battle.id);
  }
  record.stages.resize(ids.size());
  const auto stage = [&](const std::string& id) -> Stage& {
    return record.stages[static_cast<std::size_t>(std::ranges::find(ids, id) - ids.begin())];
  };
  const auto flagship = [&] {
    return std::ranges::any_of(game.own_fleets(),
                               [](const auto& fleet) { return fleet.has_admiral; });
  };
  bool had_flagship = true;
  std::size_t noted = 0;  // Events of today that are already counted.
  const auto note = [&] {
    for (; noted < game.events().size(); ++noted) {
      const campaign::Event& event = game.events()[noted];
      if (talk) tell(game, event);
      if (event.kind == EventKind::kHopeless && !record.hopeless_day) {
        record.hopeless_day = event.day;
      }
      if (event.kind == EventKind::kKeyBattleWon && record.hopeless_day) record.proved_wrong = true;
      if (event.kind == EventKind::kKeyBattleNear) {
        stage(event.detail).reached = true;
        stage(event.detail).began = event.day;
      } else if (event.kind == EventKind::kKeyBattleWon) {
        Stage& now = stage(event.detail);
        now.won = true;
        now.ended = event.day;
        now.points = own_points(game);
        now.materiel = game.purse(kPlayer).materiel;
        record.recovered = record.recovered || record.flagships_lost > 0;
      } else if (event.kind == EventKind::kKeyBattleLost) {
        ++stage(event.detail).lost;
      }
    }
  };
  const int last_day = years * 12 * content.economy.days_per_month;
  while (game.day() < last_day && game.outcome() == campaign::Outcome::kOngoing) {
    admiral.act();
    // The events of a battle are reported at once, and step() clears them.
    while (const auto battle = game.waiting_battle()) {
      ++record.battles;
      game.fight(*battle);
    }
    note();
    const bool has_flagship = flagship();
    if (had_flagship && !has_flagship) ++record.flagships_lost;
    had_flagship = has_flagship;
    record.most_systems = std::max(record.most_systems, own_systems(game));
    game.step();
    noted = 0;
    note();
  }
  record.outcome = game.outcome();
  record.days = game.day();
  if (game.outcome() != campaign::Outcome::kWon) record.stuck = describe_end(game);
  return record;
}

template <typename Value>
Value middle(std::vector<Value> values) {
  if (values.empty()) return {};
  std::ranges::sort(values);
  return values[values.size() / 2];
}

void summarize(const campaign::Content& content, const Strategy& strategy,
               const std::vector<Record>& records, std::uint64_t seed) {
  const double days_per_year = 12.0 * content.economy.days_per_month;
  const auto count = [&](auto condition) { return std::ranges::count_if(records, condition); };
  std::vector<int> days;
  std::vector<int> battles;
  int flagships = 0;
  for (const Record& record : records) {
    if (record.outcome == campaign::Outcome::kWon) days.push_back(record.days);
    battles.push_back(record.battles);
    flagships += record.flagships_lost;
  }
  std::cout << std::fixed << std::setprecision(1) << strategy.name << ": " << records.size()
            << " campaigns, " << days.size() << " reached the peace, "
            << count([](const Record& r) { return r.outcome == campaign::Outcome::kLost; })
            << " lost";
  if (!days.empty())
    std::cout << ", half of them within " << middle(days) / days_per_year << " years";
  std::cout << "\n  half fought " << middle(battles) << " battles or more. "
            << static_cast<double>(flagships) / static_cast<double>(records.size())
            << " flagships lost per campaign. "
            << count([](const Record& r) { return r.flagships_lost > 0; })
            << " lost a flagship, and " << count([](const Record& r) { return r.recovered; })
            << " of those won again\n";
  std::vector<int> last_stands;
  for (const Record& record : records) {
    if (record.hopeless_day && record.outcome == campaign::Outcome::kLost) {
      last_stands.push_back(record.days - *record.hopeless_day);
    }
  }
  std::cout << "  " << count([](const Record& r) { return r.hopeless_day.has_value(); })
            << " were told there is no hope. " << last_stands.size()
            << " of those lost, half within " << middle(last_stands) / days_per_year
            << " years, and " << count([](const Record& r) { return r.proved_wrong; })
            << " won a key battle again\n";
  std::cout
      << "  key battle                 reached  won  defeats each  years taken  points  Materiel\n";
  std::size_t index = 0;
  for (const auto& act : content.story.acts) {
    for (const auto& battle : act.battles) {
      int reached = 0, won = 0, lost = 0;
      std::vector<int> taken;
      std::vector<double> points, materiel;
      for (const Record& record : records) {
        const Stage& stage = record.stages[index];
        reached += stage.reached ? 1 : 0;
        lost += stage.lost;
        if (!stage.won) continue;
        ++won;
        taken.push_back(stage.ended - stage.began);
        points.push_back(stage.points);
        materiel.push_back(stage.materiel);
      }
      ++index;
      if (reached == 0) continue;
      std::cout << "  " << std::setw(26) << std::left << battle.id << std::right << std::setw(8)
                << reached << std::setw(5) << won << std::setw(14)
                << static_cast<double>(lost) / reached << std::setw(13)
                << middle(taken) / days_per_year << std::setw(8) << static_cast<int>(middle(points))
                << std::setw(10) << static_cast<int>(middle(materiel)) << '\n';
    }
  }
  for (std::size_t i = 0; i < records.size(); ++i) {
    if (records[i].stuck.empty()) continue;
    std::cout << "  seed " << seed + i
              << (records[i].outcome == campaign::Outcome::kLost ? " lost on " : " unfinished on ")
              << records[i].stuck << '\n';
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::cerr << "usage: run_campaign <data folder> <strategy|all> <seed> [campaigns] [years]\n"
                 "strategies:";
    for (const Strategy& strategy : strategies()) std::cerr << ' ' << strategy.name;
    std::cerr << '\n';
    return 2;
  }
  try {
    const campaign::Content content = campaign::load_content(argv[1]);
    const std::string wanted = argv[2];
    const std::uint64_t seed = std::strtoull(argv[3], nullptr, 10);
    const int count = argc > 4 ? std::atoi(argv[4]) : 1;
    const int years = argc > 5 ? std::atoi(argv[5]) : 30;
    if (count < 1 || years < 1) throw std::runtime_error("campaigns and years must be positive");
    bool found = false;
    for (const Strategy& strategy : strategies()) {
      if (wanted != "all" && wanted != strategy.name) continue;
      found = true;
      std::vector<Record> records(static_cast<std::size_t>(count));
      std::atomic<int> next = 0;
      std::vector<std::jthread> workers;
      const unsigned cores = std::max(2U, std::thread::hardware_concurrency()) - 1;
      for (unsigned i = 0; i < std::min(cores, static_cast<unsigned>(count)); ++i) {
        workers.emplace_back([&] {
          for (int k = next++; k < count; k = next++) {
            records[static_cast<std::size_t>(k)] =
                play(content, strategy, seed + static_cast<std::uint64_t>(k), years, count == 1);
          }
        });
      }
      workers.clear();  // Waits for all of them.
      summarize(content, strategy, records, seed);
    }
    if (!found) throw std::runtime_error("unknown strategy: " + wanted);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}

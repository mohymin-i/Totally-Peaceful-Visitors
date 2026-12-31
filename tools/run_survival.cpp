// Plays runs of survival without graphics and prints how far they got, to balance them. With one
// run it tells the story of that one. With more, it plays every seed from the first on.

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "sim/fleet/scenario.hpp"
#include "tools/automatic_host.hpp"

namespace {

namespace survival = sim::survival;

// Nobody should get this far. It only keeps a broken balance from running forever.
constexpr int kMostWaves = 40;

struct KindRecord {
  int visits = 0;
  int fatal = 0;
  int outlasted = 0;
  double seconds = 0.0;
  double pay = 0.0;
};

struct Record {
  int waves = 0;  // Survived.
  bool station_lost = false;
  survival::Tally tally;
  std::size_t most_ships = 0;
  std::map<std::string, KindRecord> kinds;
};

void tell(const survival::Survival& run) {
  const survival::State& state = run.state();
  std::cout << "wave " << state.wave << "  Materiel " << static_cast<int>(state.materiel) << '\n';
  for (const survival::HostShip& ship : state.ships) {
    std::cout << "    " << ship.name << " (" << ship.ship_class << ")  "
              << static_cast<int>(run.worth(ship)) << " of "
              << static_cast<int>(run.full_worth(ship)) << " points";
    for (const std::string& fitting : ship.fittings) std::cout << "  +" << fitting;
    std::cout << '\n';
  }
  const survival::Party& party = state.parties[state.received];
  std::cout << "  receives " << party.kind << ": " << party.ships.size() << " ships with "
            << static_cast<int>(run.worth(party)) << " points\n";
}

Record play(const survival::Content& content, const survival::Place& place,
            const HostStrategy& strategy, const sim::Difficulty& level, std::uint64_t seed,
            bool aloud) {
  survival::Survival run(content, place, level.id, sim::Random(seed));
  Record record;
  while (run.state().phase != survival::Phase::kOver && record.waves < kMostWaves) {
    spend_lull(run, strategy);
    if (aloud) tell(run);
    record.most_ships = std::max(record.most_ships, run.state().ships.size() - 1);
    KindRecord& kind = record.kinds[run.state().parties[run.state().received].kind];
    const Visit visit = play_visit(run, level.commander);
    const bool lost = visit.report.status == survival::VisitStatus::kLost;
    ++kind.visits;
    kind.fatal += lost ? 1 : 0;
    kind.outlasted += visit.report.status == survival::VisitStatus::kOutlasted ? 1 : 0;
    kind.seconds += visit.seconds;
    kind.pay += visit.report.wage + visit.report.salvage;
    if (lost) record.station_lost = visit.station_lost;
    if (!lost) ++record.waves;
    if (aloud) {
      constexpr const char* kFates[] = {"safe", "recovered", "lost", "prize", "salvaged", "escaped"};
      std::cout << "  " << (lost ? "lost" : "survived") << " after "
                << static_cast<int>(visit.seconds) << "s, pay "
                << static_cast<int>(visit.report.wage + visit.report.salvage) << "\n   ";
      for (const survival::ShipReport& ship : visit.report.ships) {
        std::cout << ' ' << ship.name << ": " << kFates[static_cast<std::size_t>(ship.fate)] << ';';
      }
      std::cout << '\n';
    }
  }
  record.tally = run.state().tally;
  return record;
}

void summarize(const std::string& title, std::vector<Record> records) {
  std::ranges::sort(records, {}, &Record::waves);
  const auto count = static_cast<double>(records.size());
  const auto at = [&](double share) {
    return records[static_cast<std::size_t>(share * (count - 1.0) + 0.5)].waves;
  };
  double beaten = 0.0;
  double seized = 0.0;
  double lost = 0.0;
  double most_ships = 0.0;
  int stations = 0;
  std::map<std::string, KindRecord> kinds;
  for (const Record& record : records) {
    beaten += record.tally.beaten;
    seized += record.tally.seized;
    lost += record.tally.lost;
    most_ships += static_cast<double>(record.most_ships);
    stations += record.station_lost ? 1 : 0;
    for (const auto& [id, kind] : record.kinds) {
      KindRecord& sum = kinds[id];
      sum.visits += kind.visits;
      sum.fatal += kind.fatal;
      sum.outlasted += kind.outlasted;
      sum.seconds += kind.seconds;
      sum.pay += kind.pay;
    }
  }
  std::cout << title << ": waves survived " << at(0.0) << " / " << at(0.25) << " / " << at(0.5)
            << " / " << at(0.75) << " / " << at(1.0) << std::fixed << std::setprecision(1)
            << "  beaten " << beaten / count << "  seized " << seized / count << "  own lost "
            << lost / count << "  largest fleet " << most_ships / count << "  station fell in "
            << stations << " of " << records.size() << '\n';
  for (const auto& [id, kind] : kinds) {
    std::cout << "    " << std::left << std::setw(16) << id << std::right << std::setw(5)
              << kind.visits << " visits  fatal " << std::setw(4)
              << 100.0 * kind.fatal / kind.visits << "%  outlasted " << std::setw(4)
              << 100.0 * kind.outlasted / kind.visits << "%  minutes " << std::setw(4)
              << kind.seconds / kind.visits / 60.0 << "  pay " << std::setw(5)
              << kind.pay / kind.visits << '\n';
  }
  std::cout << std::defaultfloat;
}

// Shares `count` jobs among all processors but one.
void run_all(int count, const std::function<void(int)>& job) {
  std::atomic<int> next = 0;
  std::vector<std::jthread> workers;
  const unsigned cores = std::max(2U, std::thread::hardware_concurrency()) - 1;
  for (unsigned i = 0; i < std::min(cores, static_cast<unsigned>(count)); ++i) {
    workers.emplace_back([&] {
      for (int k = next++; k < count; k = next++) job(k);
    });
  }
}

void play_endless_runs(const survival::Content& content, const survival::Place& place,
                       const sim::Difficulty& level, std::uint64_t seed, int runs) {
  constexpr double kMostSeconds = 2.0 * 3600.0;
  std::vector<EndlessVisit> visits(static_cast<std::size_t>(runs));
  run_all(runs, [&](int k) {
    visits[static_cast<std::size_t>(k)] = play_endless(
        content, place, level.commander, seed + static_cast<std::uint64_t>(k), kMostSeconds);
  });
  std::ranges::sort(visits, {}, &EndlessVisit::seconds);
  const auto count = static_cast<double>(runs);
  const auto at = [&](double share) {
    return visits[static_cast<std::size_t>(share * (count - 1.0) + 0.5)].seconds / 60.0;
  };
  double groups = 0.0;
  double beaten = 0.0;
  double driven_off = 0.0;
  double most_present = 0.0;
  int stations = 0;
  for (const EndlessVisit& visit : visits) {
    groups += visit.groups;
    beaten += visit.tally.beaten;
    driven_off += visit.tally.driven_off;
    most_present += visit.most_present;
    stations += visit.station_lost ? 1 : 0;
  }
  std::cout << std::fixed << std::setprecision(1) << "endless, " << level.id << ", " << place.id
            << ": minutes " << at(0.0) << " / " << at(0.25) << " / " << at(0.5) << " / "
            << at(0.75) << " / " << at(1.0) << "  groups " << groups / count << "  beaten "
            << beaten / count << "  driven off " << driven_off / count << "  most present "
            << most_present / count << "  station fell in " << stations << " of " << runs << '\n';
  if (runs == 1) {
    for (std::size_t i = 0; i < visits[0].group_seconds.size(); ++i) {
      std::cout << "  group " << i + 1 << " after " << visits[0].group_seconds[i] / 60.0
                << " minutes, all visitors now worth " << visits[0].group_points[i] << '\n';
    }
  }
  std::cout << std::defaultfloat;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4 || argc > 7) {
    std::cerr << "usage: run_survival <data-dir> <strategy|all|endless> <first-seed> "
                 "[runs [difficulty|all [place]]]\nstrategies:\n";
    for (const HostStrategy& strategy : host_strategies()) {
      std::cerr << "  " << strategy.name << ": " << strategy.description << '\n';
    }
    std::cerr << "  endless: Not a strategy. Plays the wave that never ends\n";
    return EXIT_FAILURE;
  }
  try {
    const survival::Content content = survival::load_content(argv[1]);
    const std::string wanted = argv[2];
    const std::uint64_t seed = std::stoull(argv[3]);
    const int runs = argc >= 5 ? std::max(1, std::stoi(argv[4])) : 1;
    const std::string level_id = argc >= 6 ? argv[5] : "normal";
    const survival::Place& place = argc >= 7 ? content.place(argv[6]) : content.places.front();
    bool found = false;
    for (const sim::Difficulty& level : sim::load_difficulties(argv[1])) {
      if (level_id != "all" && level_id != level.id) continue;
      if (wanted == "endless") {
        found = true;
        play_endless_runs(content, place, level, seed, runs);
        continue;
      }
      for (const HostStrategy& strategy : host_strategies()) {
        if (wanted != "all" && wanted != strategy.name) continue;
        found = true;
        std::vector<Record> records(static_cast<std::size_t>(runs));
        run_all(runs, [&](int k) {
          records[static_cast<std::size_t>(k)] = play(
              content, place, strategy, level, seed + static_cast<std::uint64_t>(k), runs == 1);
        });
        summarize(strategy.name + ", " + level.id + ", " + place.id, std::move(records));
      }
    }
    if (!found) throw std::runtime_error("unknown strategy or difficulty");
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}

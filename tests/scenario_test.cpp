#include "sim/fleet/scenario.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "sim/fleet/scenario_runner.hpp"

namespace {

// State fingerprint after every tick, so a difference anywhere in the run is caught.
std::vector<std::uint64_t> run(const sim::Scenario& scenario, std::uint64_t seed) {
  sim::ScenarioRunner runner(scenario, sim::Random(seed));
  std::vector<std::uint64_t> hashes{runner.battle().state_hash()};
  while (!runner.finished()) {
    runner.step();
    hashes.push_back(runner.battle().state_hash());
  }
  return hashes;
}

// A temporary copy of the real data folder, which tests can then break.
class TemporaryData {
 public:
  TemporaryData() : path_(unique_path()) {
    std::filesystem::copy(TPV_DATA_DIR, path_, std::filesystem::copy_options::recursive);
  }
  ~TemporaryData() { std::filesystem::remove_all(path_); }
  TemporaryData(const TemporaryData&) = delete;
  TemporaryData& operator=(const TemporaryData&) = delete;

  // Replaces the first occurrence of `from`, which must exist.
  void replace(const std::string& file, const std::string& from, const std::string& to) const {
    std::ostringstream text;
    text << std::ifstream(path_ / file).rdbuf();
    std::string content = text.str();
    const auto at = content.find(from);
    REQUIRE(at != std::string::npos);
    std::ofstream(path_ / file) << content.replace(at, from.size(), to);
  }
  const std::filesystem::path& path() const { return path_; }

 private:
  // Tests may run in parallel processes, so each needs its own folder.
  static std::filesystem::path unique_path() {
    std::random_device device;
    return std::filesystem::temp_directory_path() /
           ("tpv_scenario_test_" + std::to_string(device()) + std::to_string(device()));
  }

  std::filesystem::path path_;
};

using Catch::Matchers::ContainsSubstring;

}  // namespace

TEST_CASE("the same seed repeats a scenario exactly") {
  for (const char* name : {"foundation", "supply_station"}) {
    const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, name);
    const auto first = run(scenario, 42);
    CHECK(first.size() > 1000);
    CHECK(first == run(scenario, 42));
    CHECK(first != run(scenario, 43));
  }
}

TEST_CASE("scripted commands change the outcome") {
  sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "foundation");
  REQUIRE_FALSE(scenario.script.empty());
  const auto scripted = run(scenario, 42);
  scenario.script.clear();
  CHECK(scripted.back() != run(scenario, 42).back());
}

TEST_CASE("scripts are sorted and converted to ticks") {
  const TemporaryData data;
  data.replace("scenarios/foundation.json", "\"at_seconds\": 0", "\"at_seconds\": 100");
  const sim::Scenario scenario = sim::load_scenario(data.path(), "foundation");
  REQUIRE(scenario.script.size() == 3);
  CHECK(scenario.duration_ticks == 12000);
  CHECK(scenario.script[0].tick == 600);
  CHECK(scenario.script[1].tick == 2000);
  CHECK(scenario.script[2].tick == 4800);
}

TEST_CASE("data errors name the file and the problem") {
  const auto error_after = [](const std::string& file, const std::string& from,
                              const std::string& to) {
    const TemporaryData data;
    data.replace(file, from, to);
    try {
      sim::load_scenario(data.path(), "foundation");
    } catch (const std::runtime_error& error) {
      return std::string(error.what());
    }
    return std::string("no error");
  };
  const std::string scenario = "scenarios/foundation.json";
  CHECK_THAT(error_after(scenario, "heavy_cruiser", "battleship"),
             ContainsSubstring("foundation.json: unknown ship class: battleship"));
  CHECK_THAT(error_after(scenario, "\"ship\": \"Mild Concern\"", "\"ship\": \"Nobody\""),
             ContainsSubstring("unknown ship: Nobody"));
  CHECK_THAT(error_after("ship_classes.json", "\"hull\": 900", "\"hull\": 0"),
             ContainsSubstring("ship_classes.json: hull must be positive"));
  CHECK_THAT(error_after(scenario, "\"mu\": 2.4", "\"mu\": 24"),
             ContainsSubstring("too weak to stay clear of every body"));
  CHECK_THAT(error_after(scenario, "[25, 0]", "[9, 0]"),
             ContainsSubstring("Kind Regards may start inside a planet or moon"));
  CHECK_THAT(error_after(scenario, "[25, 0]", "[200, 0]"),
             ContainsSubstring("Kind Regards may start outside the boundary"));
  CHECK_THAT(error_after("rules.json", "\"objective\": 50", "\"objective\": 60"),
             ContainsSubstring("score weights must add up to 100"));
  CHECK_THROWS_WITH(sim::load_scenario(TPV_DATA_DIR, "missing"),
                    ContainsSubstring("missing.json: cannot open"));
}

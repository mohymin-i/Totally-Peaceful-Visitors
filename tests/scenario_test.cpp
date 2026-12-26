#include "sim/fleet/scenario.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "sim/fleet/scenario_runner.hpp"

namespace {

// State fingerprint after every tick, so a difference anywhere in the run is caught.
std::vector<std::uint64_t> run(const sim::Scenario& scenario, std::uint64_t seed) {
  sim::Random random(seed);
  sim::ScenarioRunner runner(scenario, random);
  std::vector<std::uint64_t> hashes{runner.battle().state_hash()};
  while (!runner.finished()) {
    runner.step();
    hashes.push_back(runner.battle().state_hash());
  }
  return hashes;
}

// A temporary data folder with one valid scenario, which tests can then break.
class TemporaryData {
 public:
  TemporaryData() : path_(unique_path()) {
    std::filesystem::create_directories(path_ / "scenarios");
    write("simulation.json", R"({"ticks_per_second": 10})");
    write("ship_classes.json", R"({"frigate": {"max_acceleration": 1}})");
  }
  ~TemporaryData() { std::filesystem::remove_all(path_); }
  TemporaryData(const TemporaryData&) = delete;
  TemporaryData& operator=(const TemporaryData&) = delete;

  void write(const std::string& file, const std::string& text) const {
    std::ofstream(path_ / file) << text;
  }
  void write_scenario(const std::string& ship_class, const std::string& script) const {
    write("scenarios/test.json",
          R"({"duration_seconds": 5, "start_scatter": 0, "bodies": [], "ships": [{"name": "A",
          "class": ")" +
              ship_class + R"(", "position": [0, 0], "velocity": [0, 0]}], "script": [)" + script +
              "]}");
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
using Catch::Matchers::MessageMatches;

}  // namespace

TEST_CASE("the same seed repeats a scenario exactly") {
  const sim::Scenario scenario = sim::load_scenario(TPV_DATA_DIR, "foundation");
  const auto first = run(scenario, 42);
  CHECK(first.size() == static_cast<std::size_t>(scenario.duration_ticks) + 1);
  CHECK(first == run(scenario, 42));
  CHECK(first != run(scenario, 43));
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
  data.write_scenario("frigate", R"(
      {"at_seconds": 2, "command": "burn", "ship": "A", "velocity_change": [2, 0]},
      {"at_seconds": 1, "command": "burn", "ship": "A", "velocity_change": [1, 0]})");
  const sim::Scenario scenario = sim::load_scenario(data.path(), "test");
  REQUIRE(scenario.script.size() == 2);
  CHECK(scenario.duration_ticks == 50);
  CHECK(scenario.script[0].tick == 10);
  CHECK(scenario.script[1].tick == 20);
}

TEST_CASE("data errors name the file and the problem") {
  const TemporaryData data;
  const auto load = [&] { return sim::load_scenario(data.path(), "test"); };

  CHECK_THROWS_MATCHES(load(), std::runtime_error,
                       MessageMatches(ContainsSubstring("test.json: cannot open")));

  data.write_scenario("battleship", "");
  CHECK_THROWS_MATCHES(load(), std::runtime_error,
                       MessageMatches(ContainsSubstring("unknown ship class: battleship")));

  data.write_scenario("frigate", R"({"at_seconds": 0, "command": "burn", "ship": "B",
                                     "velocity_change": [1, 0]})");
  CHECK_THROWS_MATCHES(load(), std::runtime_error,
                       MessageMatches(ContainsSubstring("unknown ship: B")));

  data.write("ship_classes.json", R"({"frigate": {"max_acceleration": 0}})");
  CHECK_THROWS_MATCHES(
      load(), std::runtime_error,
      MessageMatches(ContainsSubstring("ship_classes.json: max_acceleration must be positive")));
}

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
  const auto objective_error = [](const std::string& from, const std::string& to) {
    const TemporaryData data;
    data.replace("scenarios/supply_station.json", from, to);
    try {
      sim::load_scenario(data.path(), "supply_station");
    } catch (const std::runtime_error& error) {
      return std::string(error.what());
    }
    return std::string("no error");
  };
  CHECK_THAT(objective_error("\"take\"", "\"borrow\""),
             ContainsSubstring("unknown objective type: borrow"));
  CHECK_THAT(
      objective_error("\"target\": \"Provisional Depot Nine\"", "\"target\": \"Kind Regards\""),
      ContainsSubstring("on the wrong side"));
  CHECK_THROWS_WITH(sim::load_scenario(TPV_DATA_DIR, "missing"),
                    ContainsSubstring("missing.json: cannot open"));
}

TEST_CASE("a scenario can say how things stand with the enemy") {
  const auto load_with = [](const std::string& standing) {
    const TemporaryData data;
    data.replace("scenarios/foundation.json", "\"start_scatter\"",
                 "\"standing\": " + standing + ", \"start_scatter\"");
    return sim::load_scenario(data.path(), "foundation").standing;
  };
  const sim::Scenario plain = sim::load_scenario(TPV_DATA_DIR, "foundation");
  CHECK(plain.standing.opinion == 0.0);
  CHECK(plain.standing.reputation == 0.0);
  CHECK(plain.standing.enemy.quarter == plain.rules.surrender.neutral.quarter);

  const sim::Standing standing = load_with(
      R"({ "opinion": -20, "reputation": 35, "enemy": { "quarter": 0.2, "custody": 0.9 } })");
  CHECK(standing.opinion == -20.0);
  CHECK(standing.reputation == 35.0);
  CHECK(standing.enemy.quarter == 0.2);
  CHECK(standing.enemy.custody == 0.9);
  CHECK_THROWS_WITH(
      load_with(R"({ "opinion": -200, "reputation": 0, "enemy": { "quarter": 1, "custody": 1 } })"),
      ContainsSubstring("opinion must be from -100 to 100"));
}

TEST_CASE("difficulties change only what they list") {
  const auto levels = sim::load_difficulties(TPV_DATA_DIR);
  REQUIRE(levels.size() == 5);
  CHECK(levels.front().id == "easy");
  CHECK(levels.back().id == "almost_impossible");
  const sim::CommanderRules base =
      sim::load_scenario(TPV_DATA_DIR, "supply_station").rules.commander;
  // The normal level is the commander that the scenarios were tuned with.
  CHECK(levels[2].id == "normal");
  CHECK(levels[2].commander.engage_range_share == base.engage_range_share);
  CHECK(levels[0].commander.engage_range_share != base.engage_range_share);
  CHECK(levels[0].commander.prize_distance == base.prize_distance);
}

TEST_CASE("mistakes in difficulties are reported") {
  const auto message = [](const char* from, const char* to) {
    const TemporaryData data;
    data.replace("difficulties.json", from, to);
    try {
      sim::load_difficulties(data.path());
    } catch (const std::runtime_error& error) {
      return std::string(error.what());
    }
    return std::string("no error");
  };
  CHECK_THAT(message("\"decision_seconds\"", "\"decision_second\""),
             ContainsSubstring("unknown commander value: decision_second"));
  CHECK_THAT(message("\"relaxed\"", "\"easy\""), ContainsSubstring("duplicate difficulty: easy"));
  CHECK_THAT(message("\"withdraw_power\": 0.05", "\"withdraw_power\": 0.9"),
             ContainsSubstring("withdraw_power is above return_power"));
  CHECK_THAT(message("\"withdraw_power\": 0.05", "\"withdraw_power\": 9"),
             ContainsSubstring("difficulties.json"));
}

namespace {

std::string scenario_text(const std::string& name) {
  std::ostringstream text;
  text << std::ifstream(std::filesystem::path(TPV_DATA_DIR) / "scenarios" / (name + ".json"))
              .rdbuf();
  return text.str();
}

std::string with(std::string text, const std::string& from, const std::string& to) {
  const auto at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

}  // namespace

TEST_CASE("every challenge is also a valid level") {
  for (const std::string name : {"lunch_break", "supply_station", "demolition", "house_guests",
                                 "scheduling_conflict", "stern_letter"}) {
    INFO(name);
    const sim::Scenario level = sim::read_level(TPV_DATA_DIR, scenario_text(name));
    CHECK(run(level, 3) == run(sim::load_scenario(TPV_DATA_DIR, name), 3));
  }
}

TEST_CASE("levels that nobody could play are refused with a reason") {
  using Catch::Matchers::ContainsSubstring;
  const std::string good = scenario_text("scheduling_conflict");
  const auto refused = [](const std::string& text, const std::string& reason) {
    CHECK_THROWS_WITH(sim::read_level(TPV_DATA_DIR, text), ContainsSubstring(reason));
  };
  refused("", "not a level");
  refused("[1, 2]", "not a level");
  refused(good.substr(0, good.size() / 2), "not a level");
  refused("{}", "missing or damaged");
  refused(with(good, "\"radius\": 12", "\"radius\": \"big\""), "missing or damaged");
  refused(with(good, "\"objective\": { \"type\": \"defeat\" },", ""), "no objective");
  refused(with(good, "[-190, -10]", "[-1900, -10]"), "Kind Regards may start outside");

  std::string peaceful = good;
  while (peaceful.find("\"enemy\"") != std::string::npos) {
    peaceful = with(peaceful, "\"enemy\"", "\"player\"");
  }
  refused(peaceful, "no enemy");

  std::string late = good;
  std::size_t at = 0;
  while ((at = late.find("\"side\": \"player\"", at)) != std::string::npos) {
    late.insert(at, "\"arrives_at_seconds\": 60, ");
    at += 60;
  }
  refused(late, "there from the start");
}

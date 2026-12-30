#pragma once

// Checked access to data files. Include it only in source files, because it brings in the whole
// JSON library.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <numbers>
#include <stdexcept>
#include <string>

#include "sim/physics/vec2.hpp"

namespace sim::json_reader {

using Json = nlohmann::json;

inline void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

inline double positive(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value > 0.0, std::string(key) + " must be positive");
  return value;
}

inline double not_negative(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value >= 0.0, std::string(key) + " must not be negative");
  return value;
}

// A share, chance or other value from 0 to 1.
inline double share(const Json& json, const char* key) {
  const double value = json.at(key).get<double>();
  require(value >= 0.0 && value <= 1.0, std::string(key) + " must be from 0 to 1");
  return value;
}

inline int count(const Json& json, const char* key) {
  const int value = json.at(key).get<int>();
  require(value >= 0, std::string(key) + " must not be negative");
  return value;
}

// Data files use degrees because they are easier to read and edit.
inline double radians(const Json& json, const char* key) {
  return json.at(key).get<double>() * std::numbers::pi / 180.0;
}

inline Vec2 vec2(const Json& value) {
  require(value.is_array() && value.size() == 2, "expected [x, y]");
  return {value[0].get<double>(), value[1].get<double>()};
}

inline Vec2 vec2(const Json& json, const char* key) { return vec2(json.at(key)); }

// Parses a file and passes it to `read`, adding the file name to any error.
template <typename Read>
auto read_file(const std::filesystem::path& path, Read read) {
  try {
    std::ifstream file(path);
    require(file.is_open(), "cannot open file");
    return read(Json::parse(file));
  } catch (const std::exception& error) {
    throw std::runtime_error(path.string() + ": " + error.what());
  }
}

}  // namespace sim::json_reader

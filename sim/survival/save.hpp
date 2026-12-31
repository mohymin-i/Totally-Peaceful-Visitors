#pragma once

#include <string>

#include "sim/survival/survival.hpp"

namespace sim::survival {

// Text that load() turns back into the same run.
std::string save(const Survival& run);

// Throws std::runtime_error with a reason if the text is damaged or does not fit the content.
Survival load(Content content, const std::string& text);

}  // namespace sim::survival

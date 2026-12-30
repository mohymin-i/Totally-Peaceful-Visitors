#pragma once

#include <string>

#include "sim/campaign/campaign.hpp"

namespace sim::campaign {

// The whole campaign as text. A loaded campaign continues exactly like the original.
std::string save(const Campaign& campaign);

// Throws std::runtime_error if the text is damaged, comes from another version, or was saved with
// other systems, parties or ship classes than those in `content`.
Campaign load(Content content, const std::string& text);

}  // namespace sim::campaign

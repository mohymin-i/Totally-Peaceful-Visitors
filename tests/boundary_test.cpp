#include "sim/physics/boundary.hpp"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

namespace {

const std::vector<sim::Body> kPlanetOnly{{{0.0, 0.0}, 3.0, 12.0, 200.0}};
const std::vector<sim::Body> kPlanetAndMoon{{{0.0, 0.0}, 3.0, 12.0, 200.0},
                                            {{0.0, 180.0}, 0.5, 5.0, 90.0}};

}  // namespace

TEST_CASE("jump strain is 1 at the jump radius of a single body") {
  CHECK(jump_strain(kPlanetOnly, {0.0, 200.0}) == Catch::Approx(1.0));
  CHECK(jump_strain(kPlanetOnly, {0.0, 100.0}) == Catch::Approx(4.0));
  const sim::Room room = room_inside(kPlanetOnly, {150.0, 0.0}, 1.0);
  CHECK(room.distance == Catch::Approx(50.0));
  CHECK(room.outward.x == Catch::Approx(1.0));
}

TEST_CASE("the outline follows the boundary and bulges around a moon") {
  const auto outline = boundary_outline(kPlanetAndMoon, 72);
  for (const sim::Vec2 point : outline) {
    CHECK(boundary_share(kPlanetAndMoon, point) == Catch::Approx(1.0).epsilon(1e-6));
  }
  // The moon is at 90 degrees, a quarter of the way around.
  CHECK(length(outline[18]) > 1.2 * length(outline[54]));
}

TEST_CASE("goals outside are pulled to the boundary and others are left alone") {
  const sim::Vec2 inside{50.0, 20.0};
  CHECK(length(pull_inside(kPlanetAndMoon, inside, 0.95) - inside) == 0.0);
  const sim::Vec2 pulled = pull_inside(kPlanetAndMoon, {900.0, 100.0}, 0.95);
  CHECK(boundary_share(kPlanetAndMoon, pulled) == Catch::Approx(0.95));
}

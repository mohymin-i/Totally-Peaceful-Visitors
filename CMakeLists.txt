cmake_minimum_required(VERSION 3.25)
project(totally_peaceful_visitors LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Unoptimized simulation code is many times slower, so never build that way by accident.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Shared by every target so that all code is held to the same standard.
add_library(project_warnings INTERFACE)
if(MSVC)
  target_compile_options(project_warnings INTERFACE /W4 /WX)
else()
  target_compile_options(project_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()

include(FetchContent)
# Hashes pin the exact downloads. SYSTEM keeps our warning rules off code we do not own.
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  DOWNLOAD_EXTRACT_TIMESTAMP OFF
  SYSTEM)
FetchContent_MakeAvailable(nlohmann_json)

add_library(sim
  sim/core/fixed_step_clock.cpp
  sim/core/random.cpp
  sim/fleet/battle.cpp
  sim/fleet/battle_condition.cpp
  sim/fleet/battle_fighters.cpp
  sim/fleet/battle_objective.cpp
  sim/fleet/battle_people.cpp
  sim/fleet/battle_result.cpp
  sim/fleet/battle_surrender.cpp
  sim/fleet/command.cpp
  sim/fleet/commander.cpp
  sim/fleet/condition.cpp
  sim/fleet/flight.cpp
  sim/fleet/gunnery.cpp
  sim/fleet/points.cpp
  sim/fleet/scenario.cpp
  sim/fleet/scenario_runner.cpp
  sim/fleet/surrender.cpp
  sim/physics/boundary.cpp
  sim/physics/orbit.cpp)
target_include_directories(sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sim PRIVATE project_warnings nlohmann_json::nlohmann_json)

# Depends on the battle simulation, never the reverse. A target of its own makes the build enforce
# that.
add_library(campaign
  sim/campaign/aftermath.cpp
  sim/campaign/bands.cpp
  sim/campaign/campaign.cpp
  sim/campaign/content.cpp
  sim/campaign/encounters.cpp
  sim/campaign/joining.cpp
  sim/campaign/news.cpp
  sim/campaign/powers.cpp
  sim/campaign/prisoners.cpp
  sim/campaign/save.cpp
  sim/campaign/story.cpp)
target_link_libraries(campaign PUBLIC sim PRIVATE project_warnings nlohmann_json::nlohmann_json)

# Like the campaign, it only uses battles from the outside.
add_library(survival
  sim/survival/content.cpp
  sim/survival/endless.cpp
  sim/survival/save.cpp
  sim/survival/survival.cpp
  sim/survival/visitors.cpp)
target_link_libraries(survival PUBLIC sim PRIVATE project_warnings nlohmann_json::nlohmann_json)

option(TPV_BUILD_CLIENT "Build the Godot extension used by client/" OFF)
if(TPV_BUILD_CLIENT)
  set_target_properties(sim campaign survival PROPERTIES POSITION_INDEPENDENT_CODE ON)
  add_subdirectory(client/extension)
endif()

add_executable(run_scenario tools/run_scenario.cpp)
target_link_libraries(run_scenario PRIVATE sim project_warnings)

find_package(Threads REQUIRED)
add_executable(run_campaign tools/run_campaign.cpp tools/automatic_admiral.cpp)
target_link_libraries(run_campaign PRIVATE campaign sim project_warnings Threads::Threads)

add_executable(run_survival tools/run_survival.cpp tools/automatic_host.cpp)
target_link_libraries(run_survival PRIVATE survival sim project_warnings Threads::Threads)

include(CTest)
if(BUILD_TESTING)
  FetchContent_Declare(
    Catch2
    URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.8.1.tar.gz
    URL_HASH SHA256=18b3f70ac80fccc340d8c6ff0f339b2ae64944782f8d2fca2bd705cf47cadb79
    DOWNLOAD_EXTRACT_TIMESTAMP OFF
    SYSTEM)
  FetchContent_MakeAvailable(Catch2)
  include(${catch2_SOURCE_DIR}/extras/Catch.cmake)

  add_executable(sim_tests
    tests/balance_test.cpp
    tests/battle_test.cpp
    tests/boundary_test.cpp
    tests/campaign_test.cpp
    tests/carry_over_test.cpp
    tests/condition_test.cpp
    tests/core_test.cpp
    tests/fighter_test.cpp
    tests/joining_test.cpp
    tests/newcomer_test.cpp
    tests/news_test.cpp
    tests/objective_test.cpp
    tests/orbit_test.cpp
    tests/people_test.cpp
    tests/regression_test.cpp
    tests/retreat_test.cpp
    tests/scenario_test.cpp
    tests/soak_test.cpp
    tests/story_test.cpp
    tests/surrender_test.cpp
    tests/survival_test.cpp
    tests/endless_test.cpp
    tools/automatic_admiral.cpp
    tools/automatic_host.cpp)
  target_link_libraries(sim_tests PRIVATE campaign survival sim project_warnings Catch2::Catch2WithMain)
  target_compile_definitions(sim_tests PRIVATE TPV_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
  catch_discover_tests(sim_tests)

  if(TPV_BUILD_CLIENT)
    # Plays the real interface without a window. See client/tests/run_tests.gd.
    find_program(GODOT_EXECUTABLE NAMES godot godot4 HINTS ${CMAKE_CURRENT_SOURCE_DIR}/.tools)
    if(GODOT_EXECUTABLE)
      set(run_godot ${GODOT_EXECUTABLE} --headless --path ${CMAKE_CURRENT_SOURCE_DIR}/client)
      add_test(NAME client_import COMMAND ${CMAKE_COMMAND} -DGODOT=${GODOT_EXECUTABLE}
        -DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/client
        -P ${CMAKE_CURRENT_SOURCE_DIR}/client/tests/import_project.cmake)
      # In parts, so that they can run at the same time.
      foreach(part 1 2 3)
        add_test(NAME client_tests_${part} COMMAND ${run_godot}
          --script res://tests/run_tests.gd -- ${part}/3)
        list(APPEND client_tests client_tests_${part})
      endforeach()
      # Godot carries on after a script error, so look for one in the output as well.
      set_tests_properties(client_import ${client_tests} PROPERTIES
        TIMEOUT 60 FAIL_REGULAR_EXPRESSION "ERROR:;FAIL:")
      # The first import of a fresh checkout may have to run twice.
      set_tests_properties(client_import PROPERTIES FIXTURES_SETUP client TIMEOUT 180)
      set_tests_properties(${client_tests} PROPERTIES FIXTURES_REQUIRED client)
    else()
      message(WARNING "Godot was not found, so the interface will not be tested. "
                      "Set GODOT_EXECUTABLE to its path.")
    endif()
  endif()
endif()

# The bridge between the simulation and Godot. Only the Godot classes named in build_profile.json
# are compiled, which cuts the first build from minutes to seconds.
set(GODOTCPP_BUILD_PROFILE ${CMAKE_CURRENT_SOURCE_DIR}/build_profile.json CACHE PATH "" FORCE)
# The profile is read while configuring, so a change to it must trigger that again.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GODOTCPP_BUILD_PROFILE})
set(GODOTCPP_API_VERSION "4.5" CACHE STRING "" FORCE)
# The scenario loader reports bad data with exceptions, which the bridge catches.
set(GODOTCPP_DISABLE_EXCEPTIONS OFF CACHE BOOL "" FORCE)
set(GODOTCPP_SYSTEM_HEADERS ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  godot-cpp
  URL https://github.com/godotengine/godot-cpp/archive/refs/tags/10.0.1-stable.tar.gz
  URL_HASH SHA256=c9add3f7bc69b3f893071a30179553e59b3f150c5c589a925830ee36c2daa239
  DOWNLOAD_EXTRACT_TIMESTAMP OFF
  SYSTEM)
FetchContent_MakeAvailable(godot-cpp)

add_library(tpv_extension SHARED battle_sim.cpp campaign_sim.cpp level_tools.cpp
  register_types.cpp survival_sim.cpp)
target_link_libraries(tpv_extension PRIVATE campaign survival sim project_warnings godot-cpp)
set_target_properties(tpv_extension PROPERTIES
  OUTPUT_NAME tpv
  PREFIX lib
  LIBRARY_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/client/bin
  RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/client/bin)

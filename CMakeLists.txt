cmake_minimum_required(VERSION 3.21)
project(totally_peaceful_visitors LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Shared by every target so that all code is held to the same standard.
add_library(project_warnings INTERFACE)
if(MSVC)
  target_compile_options(project_warnings INTERFACE /W4 /WX)
else()
  target_compile_options(project_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()

add_library(sim sim/physics/orbit.cpp)
target_include_directories(sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sim PRIVATE project_warnings)

include(CTest)
if(BUILD_TESTING)
  add_executable(orbit_test tests/orbit_test.cpp)
  target_link_libraries(orbit_test PRIVATE sim project_warnings)
  add_test(NAME orbit_test COMMAND orbit_test)
endif()

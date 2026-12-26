# Totally Peaceful Visitors

*Working title.*

A single-player-first sci-fi war game about fleet battles among the failed descendants of a better age. Boarding actions are a smaller game inside those battles.

**Status:** Milestone 0 is complete: a scripted scenario runs without graphics and repeats exactly from the same seed. Milestone 1, the first fleet battle, is next. There is nothing to play yet.

## Build and test

You need CMake 3.25 or newer and a compiler that supports C++20. The first configure downloads two pinned libraries: nlohmann/json for data files and Catch2 for tests.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Run a scripted scenario by data folder, name and seed:

```sh
./build/run_scenario data foundation 42
```

## Layout

| Path | Contents |
|---|---|
| `docs/GAME_DESIGN.md` | The design. Start here |
| `docs/concepts/` | Concept art for ships, colors and the boarding view |
| `sim/` | Simulation library, with no graphics or engine code |
| `data/` | Tuning values and scenarios |
| `tools/` | Command-line programs, such as the scenario runner |
| `tests/` | Automated tests |
| `CLAUDE.md` | Working rules for Claude Code |

Concept images show direction, not final art. When an image and the design document disagree, follow the document.

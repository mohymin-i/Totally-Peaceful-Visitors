# Totally Peaceful Visitors

*Working title.*

A single-player-first sci-fi war game about fleet battles among the failed descendants of a better age. Boarding actions are a smaller game inside those battles.

**Status:** Milestone 1, one fleet battle, is playable with placeholder art and ready for playtesting.

## Build and test

You need CMake 3.25 or newer and a compiler that supports C++20. The first configure downloads two pinned libraries: nlohmann/json for data files and Catch2 for tests.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The last command runs the whole test suite. Add `-j8` to run it in parallel, or `-R <words>` to run only tests whose names match. It covers:

| Tests | What they check |
|---|---|
| `core`, `orbit`, `boundary` | Random numbers, timing, gravity and the shape of the boundary |
| `battle`, `fighter`, `scenario` | Each battle rule, and errors in data files |
| `regression` | Bugs that were fixed and must not return |
| `soak` | Whole battles, checked on every tick for impossible states, plus rough balance |
| `client_tests` | The real interface, played with simulated input and no window |

`client_tests` runs only when the client is built (see Play) and Godot is on your path or at `.tools/godot`.

Run a scripted scenario by data folder, name and seed:

```sh
./build/run_scenario data foundation 42
```

Add a number to run that many battles with the AI on both sides and see a summary:

```sh
./build/run_scenario data supply_station 1 300
```

## Play

You need Godot 4.5 or newer. Build the extension that connects it to the simulation, import the project once, then start it:

```sh
cmake -S . -B build -DTPV_BUILD_CLIENT=ON
cmake --build build
godot --headless --path client --import
godot --path client
```

The briefing explains the controls. Balance lives in `data/`, and changes there need no rebuild.

## Layout

| Path | Contents |
|---|---|
| `docs/GAME_DESIGN.md` | The design. Start here |
| `docs/concepts/` | Concept art for ships, colors and the boarding view |
| `sim/` | Simulation library, with no graphics or engine code |
| `data/` | Tuning values and scenarios |
| `client/` | Godot project, and the C++ extension that connects it to the simulation |
| `tools/` | Command-line programs, such as the scenario runner |
| `tests/` | Automated tests |
| `CLAUDE.md` | Working rules for Claude Code |

Concept images show direction, not final art. When an image and the design document disagree, follow the document.

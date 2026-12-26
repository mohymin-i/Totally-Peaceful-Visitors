# Totally Peaceful Visitors

*Working title.*

A single-player-first sci-fi war game about fleet battles among the failed descendants of a better age. Boarding actions are a smaller game inside those battles.

**Status:** Milestone 0. The build system and a first physics test work. There is nothing to play yet.

## Build and test

You need CMake 3.21 or newer and a compiler that supports C++20.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Layout

| Path | Contents |
|---|---|
| `docs/GAME_DESIGN.md` | The design. Start here |
| `docs/concepts/` | Concept art for ships, colors and the boarding view |
| `sim/` | Simulation library, with no graphics or engine code |
| `tests/` | Automated tests |
| `CLAUDE.md` | Working rules for Claude Code |

Concept images show direction, not final art. When an image and the design document disagree, follow the document.

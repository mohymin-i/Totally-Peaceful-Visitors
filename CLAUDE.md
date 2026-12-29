# Working rules

Read `docs/GAME_DESIGN.md` before planning a feature. It marks every rule as Decided, Proposed or Open.

## Current milestone

**Milestone 1: One fleet battle.** Everything planned for it is built, and playtesting is postponed. Next comes Milestone 2: the campaign, once the designer has described it. Update this line when a milestone is finished. Build only what the current milestone needs.

## Rules

- Ask before changing anything Decided or settling anything Open.
- `sim/` must never depend on graphics, input or an engine.
- Every action by the player, the AI or a script goes through a command.
- Use a fixed timestep and an explicitly passed, seeded random generator.
- Keep tuning values in data files, not in code.
- Do not add sound of any kind.
- Use the in-world terms from the design document in code, data and text.
- Explain the reasoning behind significant technical choices, including the alternatives.
- When debugging, reproduce the problem and find the cause before changing code.
- Keep changes small, with tests alongside them.

## Commands

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Configure with `-DTPV_BUILD_CLIENT=ON` to build the Godot extension and include the interface tests.

## Style

- C++20, formatted with `.clang-format`.
- Types use `PascalCase`. Functions and variables use `snake_case`. Constants use `kPascalCase`.
- Warnings are errors.

# Totally Peaceful Visitors

*Working title.*

A single-player-first sci-fi war game about fleet battles among the failed descendants of a better age. Boarding actions are a smaller game inside those battles.

**Status:** Milestone 1, one fleet battle, is playable with placeholder art. Milestone 2, the campaign, can be played from start to end. There is also a survival mode and a level creator. Only automatic players have balanced all this so far.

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
| `battle`, `condition`, `fighter`, `objective`, `people`, `retreat`, `scenario`, `surrender` | Each battle rule, and errors in data files |
| `carry_over`, `campaign`, `joining`, `news`, `story` | Ships that go from battle to battle, and everything between battles |
| `survival` | Waves of visitors, the lulls between them, saved runs, and the endless wave |
| `regression` | Bugs that were fixed and must not return |
| `newcomer` | Someone who has never played, sends every ship at the target, and may or may not heed warnings |
| `soak` | Whole battles, checked on every tick for impossible states, plus rough balance and tactics |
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

The summary ends with how often each gauge aboard fails in a battle, from engines to morale, and how many crews waver and surrender.

Add a tactic to change how the player's side fights: `standard`, `no_rotation`, `brawl` or `rush`. Comparing them shows whether good tactics beat brute force:

```sh
./build/run_scenario data supply_station 1 300 brawl
```

Add a difficulty from `data/difficulties.json` to change how the enemy fights:

```sh
./build/run_scenario data supply_station 1 300 standard hard
```

With the AI on both sides, the player's side won this many of 100 battles at each level:

| Battle | Easy | Relaxed | Normal | Hard | Almost impossible |
|---|---|---|---|---|---|
| `lunch_break` | 100 | 100 | 100 | 100 | 100 |
| `supply_station` | 100 | 94 | 88 | 57 | 0 |
| `demolition` | 97 | 83 | 31 | 27 | 0 |
| `house_guests` | 93 | 90 | 94 | 56 | 12 |
| `scheduling_conflict` | 99 | 100 | 88 | 59 | 4 |
| `stern_letter` | 77 | 71 | 40 | 14 | 8 |

The other challenges, as percentages from 50 battles at each level:

| Battle | Easy | Relaxed | Normal | Hard | Almost impossible |
|---|---|---|---|---|---|
| `opening_remarks` | 100 | 100 | 100 | 100 | 100 |
| `parking_violation` | 100 | 100 | 100 | 100 | 100 |
| `lost_property` | 100 | 100 | 100 | 100 | 100 |
| `light_touch` | 100 | 100 | 88 | 76 | 12 |
| `small_print` | 96 | 96 | 80 | 18 | 6 |
| `double_booking` | 78 | 82 | 62 | 26 | 0 |
| `grand_opening` | 94 | 94 | 60 | 10 | 0 |
| `safe_conduct` | 100 | 98 | 96 | 84 | 10 |
| `open_house` | 88 | 92 | 88 | 64 | 6 |
| `hostile_takeover` | 96 | 72 | 52 | 24 | 8 |
| `debt_collection` | 70 | 64 | 26 | 10 | 0 |
| `parting_words` | 96 | 90 | 36 | 16 | 24 |

`lunch_break` comes first and is easy on purpose. These numbers only compare the levels with each other. People will do better or worse than the AI.

Play whole campaigns with an automatic admiral, by strategy, first seed, number of campaigns and years:

```sh
./build/run_campaign data careful 1 20 30
```

The strategies are `careful`, `bold`, `loner`, `reckless` and `all`. The summary shows how many reached the peace, where the others got stuck, and how long each key battle took. With a single campaign, it lists what happened instead. To compare tuning values, copy `data/`, change the copy and pass its path.

Play whole runs of survival with an automatic host, by strategy, first seed, number of runs, difficulty and place:

```sh
./build/run_survival data all 1 12 normal open_house
```

The strategies are `careful`, `builder`, `mender`, `greedy`, `idle` and `all`. The summary shows the fewest, middle and most waves survived, and how dangerous each kind of visitor was. With a single run, it tells the story of that one.

`endless` in place of a strategy plays the endless wave instead. The summary shows the fewest, lower quarter, middle, upper quarter and most minutes held out.

## Play

You need Godot 4.5 or newer. Build the extension that connects it to the simulation, import the project once, then start it:

```sh
cmake -S . -B build -DTPV_BUILD_CLIENT=ON
cmake --build build
godot --headless --path client --import
godot --path client
```

The first import can crash on exit because of [a Godot bug](https://github.com/godotengine/godot/issues/111645). If it does, run it again.

The game opens on a menu:

- **Tutorial** introduces the game, then teaches moving, fighting and boarding in 14 short steps, in a real battle against a practice station. Lessons wait for the player and can be skipped.
- **Campaign** is the story, played on a star map between battles. Give orders, then advance time until something needs your attention. It saves automatically, and relaxed mode also allows manual saves. If you can no longer win, the game tells you. You can then start over, go back to an earlier day, or fight to the bitter end for a better reputation next time. Nobody has played it to the end by hand yet.
- **Survival** is one station against uninvited visitors, in one of two ways:
  - **In waves,** you repair, trade and choose who comes in next between battles. It saves itself in every lull.
  - **Endless** is a single battle that you can only lose. Visitors come one by one, then in larger and stronger groups, and your result is how long you hold out.
- **Challenges** are 18 separate battles with no story, at any of five difficulties. Start with Basic training.
- **Level creator** is for battles of your own. Start from an even fight or a copy of a challenge, place ships and planets on the map, choose the objective, and play it. Trial battles show whether it is fair. Every change is saved at once.
- **Settings** covers text size, contrast, motion and controls.

Each level is a file, and **Open the folder** shows where they are. To share one, send the file. Levels and challenges have the same format.

To add a challenge, add a file with an objective to `data/scenarios/`, for example one from the level creator. Its `goal` is the line shown in the list, `group` the heading above it, and `menu_order` its place there. Add `"withdraw": true` to the objective if the fleet has to cross the boundary to finish. Otherwise the player can end the battle as soon as it is decided. An optional `standing` sets what the enemy and the other factions think of the player, which decides who surrenders, who shows mercy and whether crews mutiny. The lessons are in `tutorial.json` there, and `client/tutorial.gd` lists what can complete one. Balance lives in `data/`, and changes there need no rebuild.

## Accessibility

Open the settings from the menu, or press Escape during a battle. They are saved and apply at once:

- Text from 80% to 200%, and a high-contrast mode
- Reduced motion, and gunfire shown without flashing
- Any key or mouse button for any action, and selection without holding Shift
- An automatic pause when something important happens

`F1` shows the briefing and controls again during a battle, and `J` every message so far.

The whole game can be played by keyboard alone, or with a single mouse button through the Move and Attack buttons. You can pause at any time or slow it to a quarter speed. `T` opens a written report of the battle or the campaign. On the star map, every ruler has a shape as well as a color. Your ships are orange and the enemy's are blue, which stay distinct with common kinds of color blindness. Enemies also carry a ◆.

**Known gaps:** controls have names for screen readers, but no one has tried the game with one yet, and the maps themselves are only described by the report and the list of systems. There is no controller support. No disabled players have tested the game yet.

## Layout

| Path | Contents |
|---|---|
| `docs/GAME_DESIGN.md` | The design. Start here |
| `docs/CAMPAIGN_PAPER.md` | The campaign's economy, tested on paper |
| `docs/IDEAS.md` | Suggestions waiting for review |
| `docs/concepts/` | Concept art for ships, colors and the boarding view |
| `sim/` | Simulation libraries for battles, the campaign and survival, with no graphics or engine code |
| `data/` | Tuning values and scenarios |
| `client/` | Godot project, and the C++ extension that connects it to the simulation |
| `tools/` | Command-line programs: the scenario runner, the campaign runner with its automatic admiral, and the survival runner with its automatic host |
| `tests/` | Automated tests |
| `CLAUDE.md` | Working rules for Claude Code |

Concept images are not final art. When an image and the design document disagree, follow the document.

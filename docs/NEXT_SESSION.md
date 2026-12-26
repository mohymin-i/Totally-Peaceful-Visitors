# Questions for the next session

> **Temporary file.** Delete it once both changes below are implemented or turned down, and record the decisions in `GAME_DESIGN.md`.

Both questions are open. Ask the designer before building either one.

## 1. Should the first mission be an even fight?

**Suggestion:** add a second enemy frigate from the start in `data/scenarios/supply_station.json`, then rebalance the mission.

**Why:** rotation must matter (Decided), and Milestone 1 is not done until winning takes it. It matters in even fights, but not yet in this mission. The player starts with three ships against two, so pressing the attack is as good as resting or better.

| Situation | Result |
|---|---|
| Three cruisers each, only one side rests worn ships | The resting side won 73% of 300 battles |
| One cruiser and two frigates each, only one side rests | The resting side won 57% of 300 battles |
| First mission, computer playing both sides, attacking head-on | The player won 61% of 150 battles |
| First mission, with the player's frigates getting behind the enemy | The player won over 90% of 150 battles |

**Watch out for:**

- `Commander::can_rest` lets the AI rest a ship only if two others hold the line and its side does not have more ships. With three ships, the enemy would start to rotate too.
- Battles must still end within 20 minutes. The longest is already 19.8.
- `tests/soak_test.cpp` checks the balance of this mission. Tests refer to ships by their position in the scenario file, so add the new frigate at the end of the list or update them.

## 2. Should the enemy protect its stern?

**Suggestion:** yes, together with the first change.

**Why:** flanking wins almost every time because the enemy does not react to it. The AI never gives a facing order. Ships turn a broadside to their target and ignore anyone behind them.

**Watch out for:** positioning must still matter (Decided). The test "getting behind the enemy beats meeting it head-on" must keep passing, though its margin may need to change.

## Still needs a person

Milestone 1 also needs playtesting: is the battle fun enough to replay?

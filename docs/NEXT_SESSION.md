# Questions for the next session

> **Temporary file.** Delete it once both changes below are implemented or turned down, and record the decisions in `GAME_DESIGN.md`.

Both questions are open. Ask the designer before building either one.

## 1. Should the first mission be an even fight?

**Suggestion:** probably not needed any more. Decide after playtesting.

**Why it was asked:** rotation must matter (Decided), and it did not matter in this mission while the player had three ships against two. It does now. The AI may rest a ship whenever another with working shields holds the line, and shields drain faster.

| Tactic in the first mission, computer playing both sides | Player wins, of 100 battles |
|---|---|
| Lure the guards out and rotate worn ships | 73 |
| The same, without rotating | 34 |
| Fight under the station's guns | 5 |
| Rush the station | 14 |

**If it is still too easy:** add a second enemy frigate from the start in `data/scenarios/supply_station.json`. Tests refer to ships by their position in that file, so add it at the end or update them.

## 2. Should the enemy protect its stern?

**Suggestion:** yes, at Normal and above.

**Why:** the enemy does not react to being flanked. Ships turn a broadside to their target and ignore anyone behind them. Only Almost impossible turns its bow to the enemy, and only while pulling back. In `scheduling_conflict`, sending the frigates behind the enemy raised the player's wins from 33 to 51 of 100.

**Watch out for:** positioning must still matter (Decided). The test "getting behind the enemy beats meeting it head-on" must keep passing, though its margin may need to change.

## Still needs a person

Milestone 1 also needs playtesting: is the battle fun enough to replay?

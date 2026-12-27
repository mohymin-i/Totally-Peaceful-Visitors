# Questions for the next session

> **Temporary file.** Delete it once these are implemented or turned down, and record the decisions in `GAME_DESIGN.md`.

These questions are open. Ask the designer before building any of them.

## 1. Should ships back away bow first?

**Suggestion:** decide after playtesting. It makes the enemy tougher: the automatic player's head-on wins in `stern_letter` fall from about 43% to 25%.

Worn ships that kept their bow to the enemy while pulling back won about 93% of even fights, against about 63% without. Only Almost impossible does this now.

## 2. Should the first mission be an even fight?

**Suggestion:** no change until playtesting. If it is too easy, add a second enemy frigate from the start in `data/scenarios/supply_station.json`, at the end of the list, because tests refer to ships by position.

| Tactic in the first mission, computer playing both sides | Player wins, of 100 battles |
|---|---|
| Lure the guards out and rotate worn ships | 85 |
| The same, without rotating | 52 |
| Rush the station | 12 |
| Fight under the station's guns | 9 |

## 3. Should the enemy surround the player on purpose?

**Suggestion:** at Hard and above, after playtesting. Crossfire already weakens the player's ships, but the enemy only causes it by accident.

For the player, surrounding pays most when outgunned: in `stern_letter` the automatic player wins about 65 of 100 with it, against about 35 head-on. In `scheduling_conflict`, where the player has more ships, it makes no reliable difference.

## Still needs a person

Milestone 1 also needs playtesting: is the battle fun enough to replay?

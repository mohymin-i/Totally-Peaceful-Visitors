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

## 4. Is survival paced right?

**Suggestion:** decide after playing a run. All of this is in `data/survival.json`.

- A wave ends after 12 minutes at most. Section 3 of the design says that battles last about 15 to 20. Automatic players need about 8 on average.
- Automatic players last about 9 waves, which is more than an hour at normal speed. Is that a good length for a run?
- Does choosing between two parties feel like a real choice, or is one of them usually the obvious one?
- Is it worth boarding ships for prizes? Automatic players seize only about one per run.

## 5. Is the endless wave hard enough, and fair?

**Suggestion:** decide after two or three visits on Normal. All of this is in the `endless` part of `data/survival.json`.

- Are you hard pressed early enough? Automatic defenders keep their shields up for about the first 9 minutes, and fall after about 11.
- Does playing well pay off? Defenders who get no orders last only about a minute less than the automatic commander, and nobody has measured a person.
- Should the levels differ more? The automatic player lasts 12 minutes on Easy and 10 on Almost impossible.
- Can you still follow the map with ten or more visitors on it?

## 6. Is the level creator easy to understand?

**Suggestion:** decide after making one level from nothing and one from a copy.

- Is it clear what to do first, without opening the help?
- Is anything missing that you wanted to build?
- Do trial battles agree with how hard a level feels? Automatic commanders fight them, and people play differently.

## Still needs a person

Milestone 1 also needs playtesting: is the battle fun enough to replay?

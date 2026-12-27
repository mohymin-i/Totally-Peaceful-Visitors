# Questions for the next session

> **Temporary file.** Delete it once these are implemented or turned down, and record the decisions in `GAME_DESIGN.md`.

These questions are open. Ask the designer before building any of them.

## 1. How should flanking pay off?

**The problem:** positioning must matter (Decided), but getting behind an enemy does not beat meeting it head-on. It only seemed to while a bug let ships fly far above their top speed. The test "getting behind the enemy beats meeting it head-on" is marked as an expected failure until this is solved.

**Why numbers alone do not fix it:**

- A ship shows its target a broadside, and both broadsides are equally armed. An attacker on the far side just meets the other one.
- Circling to the stern at gun range takes over two minutes. Flanking frigates were behind the enemy for only 7 to 14% of their time in range.
- Up to 3.5 times damage to the stern, slower turning, faster frigates, closer fighting and swinging wide before contact were all tried. None made flanking reliably better.

**Options:**

| Option | Effect | Risk |
|---|---|---|
| Crossfire: a ship attacked from two sides at once shields itself less well (suggested) | Rewards surrounding a target, wherever its bow points | A new rule to explain on screen |
| Only one broadside can fire at a time | Makes the far side safe | Weakens every ship, so all battles need retuning |
| Wider stern arc | Easy to reach the weak side | Ships get hit there by accident |

Luring guards away from a station still pays off clearly, so positioning does matter there.

## 2. Should ships back away bow first?

**Suggestion:** yes, at Normal and above, but only after question 1, because it makes flanking harder still.

Worn ships that kept their bow to the enemy while pulling back won about 90% of even fights, against about 70% without. Only Almost impossible does this now.

## 3. Should the first mission be an even fight?

**Suggestion:** no change until playtesting. If it is too easy, add a second enemy frigate from the start in `data/scenarios/supply_station.json`, at the end of the list, because tests refer to ships by position.

| Tactic in the first mission, computer playing both sides | Player wins, of 100 battles |
|---|---|
| Lure the guards out and rotate worn ships | 84 |
| The same, without rotating | 52 |
| Rush the station | 16 |
| Fight under the station's guns | 4 |

## Still needs a person

Milestone 1 also needs playtesting: is the battle fun enough to replay?

# Ideas for later

Suggestions waiting for review. Nothing here is approved or scheduled, and `GAME_DESIGN.md` always comes first.

**How to use this file:** new ideas go under the heading that fits, with the date and where they came from. When one is chosen, build it and remove it from here. When one is turned down, move it to the last section with the reason, so that it is not suggested again.

## Accessibility

From the accessibility audit of 2026-12-26 unless noted.

### Smaller features

- **Easier pointing.** Larger click areas around ships, larger sliders and an adjustable speed for the keyboard pointer. Click areas are 22 pixels at every text size.
- **More control options.** A second input for each action, a reset for each action, one-handed layouts, and a choice of key in place of the fixed Shift.
- **More automatic pauses.** Low hull or power, a contested objective, or a ship about to leave. Let players choose which ones apply.
- **First-launch setup.** Ask about text size, contrast, motion and controls before the first battle.
- **Difficulty during a battle.** Allow changes from the pause screen, and offer separate options such as a slower-thinking enemy or later reinforcements. Replays would need to record the change.
- **Reading options.** An easier-to-read font, wider spacing and custom side colors.

### Larger projects

- **Controller support,** including adaptive controllers. It may belong in a later milestone.
- **Ships as screen reader items,** so the map can be explored directly instead of only through the report. Godot 4.8 has newer screen reader support than the 4.5 used here, so check that first.

### Needs people or more evidence

- **Screen reader session.** Controls have names, but no one has tried them with a real screen reader.
- **Testing with disabled players.** No tool can replace this.
- **Flash check of a full fleet battle.** A 12-second clip of light combat at 4x passed. Heavier fights have not been measured.

## Interface

- **Large text leaves little room.** At 200% the side panels show only a few lines at a time and must be scrolled. Tabs or collapsible panels would help. (2026-12-26, from screenshots)
- **Ship names can slide under the side panels,** mostly with large text. They now avoid each other, but not the panels. (2026-12-26, from screenshots)
- **Best results for challenges.** Remember the best score and highest difficulty beaten, and show them in the list. (2026-12-26, from building the menu)
- **Point new players to the tutorial.** Mark it as finished once completed, and suggest it until then. (2026-12-26, from building the menu)
- **A second lesson on tactics.** The tutorial covers controls. Luring guards away and taking turns to rest could have a lesson against ships that move. (2026-12-26, from building the tutorial)

## Balance

- **Easy and Relaxed** are close in most battles: the automatic player wins 81 of 100 against 78 in `supply_station`. Easy mostly runs out of time, not ships. (2026-12-27, from measurements)
- **Hard in `stern_letter`** is close to Almost impossible, with 2 wins of 100 against 32 at Normal. (2026-12-27, from measurements)
- **Almost impossible in `scheduling_conflict`** is no harder than Hard: both leave 18 wins of 100. Long range helps the enemy less without a station. (2026-12-27, from measurements)
- **`scheduling_conflict` at Normal** is harder than most battles at Normal, with 33 wins of 100. Decide whether that is intended. (2026-12-26, from measurements)
- **Almost impossible against experts.** An automatic player that copies the enemy's long-range tactics won about 15% in tuning runs, before shields collapsed. Human playtests will show whether the level deserves its name. (2026-12-26, from measurements)

## Turned down

Nothing yet.

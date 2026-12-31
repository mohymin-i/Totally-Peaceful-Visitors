# Ideas for later

Suggestions waiting for review. Nothing here is approved or scheduled, and `GAME_DESIGN.md` always comes first.

**How to use this file:** new ideas go under the heading that fits, with the date and where they came from. When one is chosen, build it and remove it from here. When one is turned down, move it to the last section with the reason, so that it is not suggested again.

## Easier to understand

The designer played on 2026-12-30 and found the game not very intuitive. These come from a review of the rules, the lessons and the first battle on that day, most useful first.

A newcomer's plan is to select everyone and attack the target. In `supply_station` that won 0 of 60 battles on Easy and on Normal, and lost every ship within 6 to 8 minutes. The automatic commander won 100% and 86% of the same battles.

- **A first battle that the obvious plan can win.** Fewer guards, or guards that arrive later. Luring and taking turns can come in the second battle.
- **Say why a battle was lost.** For example: "Kind Regards fought on for 1:20 without shields." Warn during the battle too, with a button that pulls the ship back.
- **Stances that count during an attack.** "Cautious" does nothing once a ship has an order, so a cautious ship told to attack fights until it is lost.
- **One order to take a ship.** Today the player must stop attacking, close in, wait, and then send a party. "Board" could do all of it, and wait for the right moment.
- **Attacking must not ruin the mission by accident.** The same click that disables a station destroys it the second time, which loses a battle about taking it. Right-clicking a disabled ship could close in on it, with "Finish off" as a separate button.
- **Fewer buttons at once.** About 40 are visible with one ship selected, all equally prominent, and Crash and Surrender sit beside everyday orders. Show attack, move, pull back, board and leave, and put the rest behind "More".
- **Ranges in words.** "Outside its reach", "Broadside" and "Close" instead of a slider from 5 to 110.
- **Show whether guns can hit.** Mark a ship whose guns cannot reach or do not bear, and draw a line from each ship to its target.
- **Drag a box to select ships.** Most games of this kind have it, and dragging with the left button does nothing here.
- **Shorter lessons that teach how to win.** The 16 lessons have about 530 words and explain controls. None is about guards or outnumbering.
- **Help by topic.** It is one text of over 400 words that also covers mutiny and quarter, which nobody meets in a first battle.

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
- **Point new players to the tutorial.** Mark it as finished once completed, and suggest it until then. (2026-12-26, from building the menu)
- **A second lesson on tactics.** The tutorial covers controls. Luring guards away and taking turns to rest could have a lesson against ships that move. (2026-12-26, from building the tutorial)

- **The bars cover part of the map.** "Show all" fits the whole boundary to the window, so its top and bottom lie behind the bars. Fitting it between them would make everything about a quarter smaller. (2026-12-28, from screenshots)
- **Guard a friendly ship.** Swarms can guard any friendly ship, but the interface only lets them guard their own. (2026-12-28, from a review)
- **Warn before abandoning a party.** Ordering a ship away while its party is aboard loses the party without a warning. (2026-12-28, from a review)
- **Explain the score.** It starts at -50 because the objective is not met yet, which can look like losing. (2026-12-28, from screenshots)

## Survival and level creator

- **Help during an endless visit.** Repairs, a new ship or a fitting for beating a whole group. Today what is lost stays lost, so a visit can only go downhill. (2026-12-30, from building the endless wave)
- **A larger class of visitor.** Late groups can only bring more and better equipped heavy cruisers, because there is no bigger warship yet. (2026-12-30, from building the endless wave)
- **Seized visitors join in.** A ship seized during an endless visit could fight for the station in the same battle. (2026-12-30, from building the endless wave)
- **Survival at a place of your own.** Use the planets of an own level as the place for a run. (2026-12-30, from building the level creator)
- **What the enemy thinks of the player, in own levels.** Files can set it with `standing`, and it decides who surrenders and shows mercy, but the creator has no fields for it. (2026-12-30, from building the level creator)
- **Worn ships in own levels.** Ships always start whole. Starting with damage or a small crew would allow last stands and rescues. (2026-12-30, from building the level creator)
- **A row of levels.** Several own levels in a fixed order, with damage kept in between. (2026-12-30, from building the level creator)

## Battles

- **Ships that change sides fight for them.** A ship lost to a mutiny can go over to the enemy, but it only counts as seized. It could turn its guns on the player in the same battle. (2026-12-29, from building surrender)
- **Ask an enemy to surrender.** The player can only wait for a crew to give up. A demand could shorten the warning for a ship that is badly outmatched. (2026-12-29, from building surrender)

## Balance

- **Hard is easier than it was** before ships had gauges: 57 wins of 100 instead of 31 in `supply_station`, and 27 instead of 9 in `demolition`. Decide after playing whether Hard should bite more. (2026-12-29, from measurements)
- **Easy and Relaxed** are close in most battles: the automatic player wins 100 of 100 against 94 in `supply_station`. (2026-12-27, measured again 2026-12-29)
- **Normal is uneven between battles,** from about 36 wins of 100 in `demolition` to about 90 in `house_guests`. Decide whether that is intended. (2026-12-27, measured again 2026-12-29)
- **Resting matters less than it did.** Fleets that never rest worn ships win about 65 of 100 in `supply_station` instead of 47, against 88 for those that do, because battered enemies now surrender. (2026-12-29, from measurements)
- **Quiet time.** The first major event comes after 3 to 4 minutes, and the fleet needs about 6 more to get home in `supply_station`. Fleets could start closer, or a decided battle could end early. (2026-12-27, from measurements)
- **Almost impossible against experts.** An automatic player that copies the enemy's long-range tactics won about 15% in tuning runs, before shields collapsed. Human playtests will show whether the level deserves its name. (2026-12-26, from measurements)

## Turned down

- **Towing a ship without engines** away from a planet. Only its own repair crews can save it, so losing the engines stays dangerous. (2026-12-29, from planning ship condition)
- **Fear as a rival path to mercy,** with its own rewards for a cruel reputation. Cruelty pays at first and harms lastingly, so mercy is the better choice in the long term. (2026-12-29, from planning surrender)

# Totally Peaceful Visitors: Game Design Baseline

*Working title.*

A single-player-first sci-fi war game about fleet battles, with boarding actions as a secondary game inside them, in a decayed human future.

## How to read this document

Every section or rule carries a status:

- **[Decided]**: set by the designer. Do not change without asking.
- **[Proposed]**: a suggested default. Use it until playtesting or the designer overrides it.
- **[Open]**: undecided. Ask before building anything that depends on it.

*Not built yet* marks rules that are agreed but have no code. It says nothing about their status.

All numbers are starting values for tuning, not requirements. Keep them in data files, not in code.

---

## 1. Vision

### Pillars [Decided]

1. **The fleet battle is the main game.** Boarding is an important and fun sub-game that can change how the battle goes.
2. **Objectives matter more than kills.** Ships are destroyed often, but destruction alone is rarely the best outcome.
3. **Losses persist.** Goals are strategic and long-term, so the player must spend forces wisely.
4. **Space is terrain.** Gravity, debris and jump limits shape every engagement.
5. **Distance is real (story mode only).** Travel takes weeks or months, and news moves no faster than ships.

### Core decision [Proposed]

The central question of every battle is: **"Which ship do I commit, and what do I risk by doing it?"** Boarding is one of the strongest answers: it can win what guns cannot, but it ties up a ship while its boarding parties are at work. Prefer features that make this decision more interesting, and delay or cut features that do not.

### Main menu [Decided]

- **Tutorial:** teaches the player how to play.
- **Campaign:** the story mode.
- **Survival:** visitors against one station, either wave after wave or in one wave that never ends. Added at the designer's request on 2026-12-30.
- **Challenges:** separate battles with no story behind them, playable in any order. The list shows the goal of each and the best result so far. They come in three groups: basic training, which is easy on purpose, skirmishes and missions. **[Proposed]**
  - The first one can be won by the obvious plan of sending everyone at the target, because that is what newcomers do. **[Decided]** on 2026-12-31. A careful player still does better: the obvious plan usually costs a ship, and good play costs none.
- **Level creator:** players make battles of their own and play them. Added at the designer's request on 2026-12-30.
- **Settings:** the same settings as during a battle.

**[Proposed]** The tutorial is an ordinary battle against a weak practice station. Lessons watch what the player does and never act for them. They have no time limit, use the player's own controls, and can be skipped. They come in three parts: moving, fighting and boarding. Each marks the button or ship it is about. Fighters, repairs and other details are left to the help.

**[Decided]** The tutorial opens with a short text that introduces the game.

### Survival [Proposed]

**[Decided]** The designer asked for two things on 2026-12-30:

- A creative survival mode that comes in waves.
- An endless survival wave. New ships appear one by one, then in larger and larger groups, with more and more powerful ships. The player should be hard pressed to defend against them.

Everything below is a proposal that no person has played yet. That includes offering the two side by side, as "In waves" and "Endless".

**The idea:** the player looks after a station, and visitors keep turning up uninvited. This time they claim to be the peaceful ones. It ends when the station falls, or when no ship is left to defend it.

#### In waves

The result is the number of waves survived, kept for each difficulty. Each wave is a battle of its own, with a lull before the next, so a run can be saved in between.

- **Visiting hours:** a wave lasts 12 minutes at most, less than the 15 to 20 minutes of other battles, because a run has many of them. Whoever is left then goes home. If every visitor is out of action earlier, the player may end the wave, or use the time to board their ships.
- **Damage stays.** Between waves, crews patch up only the worst of it. Ships that were put out of action are towed home, unless they were destroyed, seized or left without air or crew.
- **Materiel** comes from each wave survived and from wrecks. It pays for repairs, light frigates and fittings.
- **Fittings** improve one ship for the rest of the run, such as more power or longer barrels. Three random ones are for sale in each lull, and a ship has room for three.
- **Seized ships** can join the fleet, up to six ships, or be sold. No one can hire a heavy cruiser, so seizing is the only way to get another.
- **Two parties stand at the door, and the player lets in one.** The lull shows who they are, how strong, from which sides they come and whether they are after the station or the ships. Every fifth wave the landlord comes alone, about the rent.

**Kinds of visitor** differ in how they fight, not only in strength: salesmen surround the player, bailiffs go for the station, relatives arrive one by one, lost tourists are worn and give up early, and creditors never surrender but pay well. The rest are in `data/survival.json`.

**Difficulty** changes only the enemy commander, as elsewhere, and stays the same for a whole run. Each wave is worth 17% more points than the one before.

**The run saves itself** in every lull. Leaving a wave halfway goes back to the lull before it, and the same choice brings the same battle.

Automatic players survive about 9 waves if they spend well and 6 if they never spend anything. See `tools/run_survival.cpp`.

#### Endless

The result is the time held out, kept for each difficulty. It is one battle without lulls, trade or saving, and leaving early still counts.

- **Groups grow in number, class and equipment.** The first three are a single light frigate each. Every group is worth 15% more points than the one before, and may have one more ship about every third group, up to eight. Points that ships do not use up buy fittings.
- **Groups come faster and faster:** 75 seconds apart at first, and 40 at the least. If nobody is left, the next one is called at once, so playing well brings stronger visitors sooner.
- **Each group is announced** 30 seconds ahead, with its side and size, and the map marks where every ship will appear. Being hard pressed should come from the visitors, not from surprise. Its ships arrive one by one.
- **At most 14 visitors** are present or on their way at once. More would be hard to follow on the map.
- **Visitors never pull back to rest.** With others always arriving, the enemy commander rested most of its ships, and fights dragged on without a result. Without rest, about twice as many visitors are beaten. The player's ships can still take turns.
- **Lost tourists and creditors stay away,** because what they think of the player applies to a whole battle and not to one group.

Groups are drawn by rules from the same kinds of visitor as the waves. A fixed list was the alternative: easier to tune, but it would end, and every visit would be the same.

Automatic defenders last about 11 minutes on Normal, and are outnumbered for half of that. They beat about 4 visitors. Difficulty changes little: about 12 minutes on Easy and 10 on Almost impossible.

### Level creator [Proposed]

The designer asked for a level creator on 2026-12-30. That is **[Decided]**, and everything below is a proposal that no person has tried yet.

**A level is a battle in the same file format as a challenge.** A format of its own was the alternative. Sharing one means that every challenge can be copied and changed, that a good level can become a challenge by moving its file to `data/scenarios/`, and that both follow the same rules.

- **What can be made:** up to 7 ships for the player and 12 for the enemy, up to 6 planets and moons, late arrivals, any of the objective types in section 3, and the texts. The limits are in `data/level_creator.json`.
- **A new level starts from something that works:** an even fight, or a copy of a challenge.
- **The simulation judges whether a level can be played,** with the same checks as for every battle. The creator shows its answer all the time, such as a ship that starts outside the boundary.
- **Gravity is taken care of.** Ships are put in orbit unless the player wants something else, and moving a planet corrects the orbits around it.
- **Trial battles** let automatic commanders fight the level ten times and tell its maker who won how often.
- **Every change is saved at once,** and undo takes changes back.
- **Sharing** means sending the file. There is no online exchange.
- **Levels end on the spot** once they are decided, like most battles, unless their maker asks for a withdrawal.
- **No records are kept** for own levels, because their maker can change them at any time.

### Scope [Decided]

- Video game with a single-player story. Multiplayer comes after the story is fleshed out.
- Humans only. No aliens for now.

### Core loop [Proposed]

1. **Plan:** choose a destination, forces and equipment using possibly outdated information (story mode).
2. **Approach:** maneuver through the system for a good position.
3. **Fight:** manage range, facing, power and the rotation of worn ships.
4. **Board:** when it is worth the risk, send parties to cripple, rob or capture a ship.
5. **Leave:** complete the objective, recover what you can, and reach a viable jump point.
6. **Recover:** repair, replace losses and spend what was gained.

---

## 2. Setting and tone

### Tone [Decided]

- Grimy pirates and the failed descendants of a far better age, fighting over its scraps.
- Not driven by hope or ideology. Wars are fought over resources and power at least as much as belief.
- The player's admiral is the exception: someone with real ideals in a cynical world.
- A grimy, used future. Not gothic, and with few lasers.

### Humor

- A little silliness is mixed in, starting with the title. **[Decided]**
- Interface text follows common game conventions, such as Objective, Withdraw and Retry, with slight twists to fit this setting. **[Decided]**
- Put plain information first and the joke second. A joke must never hide what the player has to do. **[Proposed]**
- Keep it dry. Jokes come from people treating terrible things as normal, such as a polite greeting before a boarding. Never joke about the people suffering in the Holds. **[Proposed]**

### History [Decided]

- In its golden age, humanity spread across the stars and built great empires and states.
- The greatest was a republic centered on Earth. How free its citizens were varied from planet to planet.
- It never ruled the whole galaxy. It fought independent human powers even at its height.
- War was always present, even in the golden age, which was richer and more advanced.
- Over time the empires fell apart, technology stopped progressing, and society became feudal and disunited, loosely like the fall of the Roman Empire.

### Technology [Decided]

- Old technology is better than new technology.
- Some items are irreplaceable. Others survive as poor-quality copies.
- Equipment should not look welded together or heavily improvised. New items are complete, purpose-made products that are simply worse.

**Equipment tiers [Proposed]**

| Tier | Source | Traits |
|---|---|---|
| Relic | Golden age, cannot be manufactured | Best performance, precise finish, rare |
| Copy | Modern imitation of an old design | Recognizable shape, weaker, less reliable |
| Common | Modern design | Crude, cheap, replaceable |

### Sound [Decided]

The game is entirely muted for now. Do not add sound effects, music, voice, placeholder audio or an audio system. Sound will be designed much later in development.

Because of this, every alert and event must be readable visually. **[Proposed]**

### Accessibility [Proposed]

- No information depends on color alone. Side colors must also stay distinct with common kinds of color blindness, and text must keep a contrast of at least 4.5 to 1.
- Every action works by keyboard alone, or with one mouse button through buttons on screen, and can be moved to another key or mouse button. No action needs two inputs at once, quick reactions or repeated presses.
- Text scales from 80% to 200% without being cut off.
- Decorative motion and flashing can be turned off completely.
- Controls and messages carry names that screen readers can read. The game itself stays silent.
- The game never claims to be fully accessible. Tests catch mistakes, but only disabled players can say what works.

### Visual guidance

**[Decided]**

- Ships are blocky and pointed, including golden-age ships. They are not rounded.
- No ship has a plain triangular outline. Shapes are always more complex.
- The largest relic ships are four times as long as the smallest ships, at every zoom.
- Each class comes in several hull designs of one family. They differ in shape, and are never the same hull at another size.
- Hulls are long and narrow, with chisel-shaped bows and stepped, blocky sides.
- Newer ships are smaller, weaker and cruder.
- Chipped paint is everywhere.
- Ship paint is colorful but muted, with low saturation, as if faded by age: reds, greens, blues, oranges, yellows and purples.
- Avoid color combinations. Each ship has one main color. If a second is needed, use a related one, such as red with yellow or blue with purple, never a strongly contrasting one.

**[Proposed]**

- **Relic ships:** large, with crisp edges, tight panel lines and layered detail. Old paint is chipped down to earlier liveries.
- **Hull designs:** five for heavy cruisers, six for light frigates and three for stations, in `client/ship_art.gd`. A ship's name decides which it has, so it keeps its looks from battle to battle. Designs have no effect on a fight.
- **Newer ships:** the same design language simplified, with fewer facets, thicker plates, visible seams and flat, muted paint.
- **Wear:** chips, scratches, stains, soot and faded markings. Avoid scrap armor, random attachments and mismatched parts.
- **Ownership:** new rulers repaint old ships. Older insignia show through where the paint has chipped.
- **Interiors:** heavy bulkheads, angular frames, worn deck markings and dim lighting. Relic ships have larger, better-built spaces; newer ships are cramped.
- **Soldiers:** super soldiers use relic equipment, which explains why they are rare. Line squads use common gear.
- **Robots:** surviving relics are precise and capable. Modern copies are slower and simpler.
- **Color:** each faction has one muted main color, used in lighter and darker shades. A related second color appears only in small amounts, on stripes, markings and chips. Engines, guns and exposed metal stay dark so the paint stands out. Gameplay information must rely on outlines, icons and shapes, not color alone.
- **Production style:** simple stylized 3D with strong silhouettes and a small shared set of worn materials. Fine detail will not read from the distance of a fleet battle.

### Originality [Decided]

Use broad genre concepts only. Do not use names, factions, logos or distinctive designs from Warhammer 40,000, Star Wars or other existing properties.

### Open questions

- What are the republic and its old rivals called?
- How long ago did the collapse happen, and what caused it?
- Who are the four factions outside the first campaign, and which of the seven claim descent from the old powers?

---

## 3. Fleet combat

### Commanding the fleet

**[Decided]**

- The player commands three to six ships. The tutorial and the easiest challenges use two.
- A battle lasts about 15 to 20 minutes on its own clock, not counting time spent paused.
- The normal speed runs that clock at 1.5 times real time, so most battles take 10 to 14 minutes to play. The value is `pace` in `data/rules.json`. **[Proposed]**, after the designer found the old speed too slow **[Decided]**.
- The player sets course, range, facing and power. Crews aim and fire.
- Winning means completing the objective, not destroying everyone. Only some battles also require getting out.

**Ending a battle**

- Not every battle ends with a withdrawal across the boundary. **[Decided]**
- Raids need one: `supply_station`, `demolition`, `stern_letter`, `debt_collection`, `parting_words` and the tutorial, which teaches it. Any other battle, and every campaign battle, can be ended on the spot once its objective is met or lost. **[Proposed]**
- The player is asked, and may stay to board disabled ships. Ending has to wait for boarding parties. **[Proposed]**
- Crews finish the repairs they can make without a dock when such a battle ends, so waiting for them first gains nothing. **[Proposed]**
- Any ship can still withdraw at any time.

**Battle pacing [Proposed]**

| Time | Phase | Main question |
|---|---|---|
| 0 to 4 min | Approach | Which route, and which target? |
| 4 to 14 min | Main fight | Who holds, who flanks, who pulls back to recharge? |
| Any time | Boarding chance | Is this target worth tying up a ship? |
| 14 to 20 min | Conclusion | Finish the objective, or get out? |

- Something must force a conclusion, such as enemy reinforcements, a failing hull or a closing jump point.
- Fleet crises should build over 20 to 30 seconds, so a player who is jumped in has time to respond.

**Showing ships and orders**

- Ships on the map carry numbers instead of names, and are drawn large enough to see at any zoom. **[Decided]**
- The player's ships count 1, 2, 3, and enemies ◆1, ◆2, ◆3. Cards, messages and the goal use the same numbers. Full names appear in panels, in messages and at the pointer. **[Proposed]**
- Move, Attack, Board and Withdraw are always in sight. Everything else waits under More orders, because crews manage without it. **[Proposed]**
- The map says at the pointer what a click would do. Dashed lines show where each ship is going and whom it attacks. **[Proposed]**
- Rules may change where that makes the game better or easier to play. Record each change here. **[Decided]**

**Positioning and rotation must matter.** Winning should take both, rather than just more firepower. **[Decided]**

**Lessons from simple war games such as War of Dots [Proposed]**

- **Few types, deep positioning.** Start with two ship classes: a heavy cruiser and a light frigate. Add more only when a new class creates a new decision.
- **Rotation.** Ships recover power much faster once nobody is shooting at them, so a fresh ship can screen a worn one. Pulling a worn ship back and sending a fresh one forward is a core skill. A tired ship fights poorly before it is destroyed.
- **Encirclement.** Cutting a ship off from the jump boundary, or a squad off from its exit, matters more than raw damage.
- **Defense has the advantage.** A ship holding a steady course or orbit shoots more accurately than one that is maneuvering. Attacking a prepared enemy head-on is therefore a poor trade, which rewards flanking, distraction and boarding.
- **Drawn orders.** Drag a path to set a ship's course and final facing.
- **Do not copy** long front lines, large unit counts or producing units during a battle.

**Facing, range and stances [Proposed]**

- **Facing:** most guns fire to the sides, few fire forward, and almost none fire backward. The bow is the hardest part to damage. The stern is the weakest, and hits there are the most likely to ruin engines.
- **Range:** closer ships hit more often and harder. Powered guns reach farther than projectile guns.
- **Stances:** cautious ships keep their distance and pull back when power runs low. Standard ships hold their orders. Aggressive ships close in and keep fighting. Stances apply whenever the player is not giving direct orders.

**Pulling back** **[Decided]** on 2026-12-31

- One order sends a ship out of reach of every enemy, where it rests. It ends once the ship has most of its power back, and the player is told.
- A warning appears when one of the player's ships is under fire and its shields are down, its power is low or its crew is about to give up. It has a button that gives the order.
- A ship never pulls back by itself, except by its stance. When to stop fighting is one of the main decisions of a battle, so the game only points out the moment.

**[Proposed]** The warning comes at 20% power, and a rested ship has 80%. Both are in `data/rules.json`. In simulated battles, newcomers who heed the warnings lose about a third as many ships in the first challenge. An earlier warning made them waste time and win less often. It doesn't save a battle that is lost for other reasons: attacking a station and all its guards at once still fails.

### Ships

Ships are expensive and can be acquired. Sinking them is common, but it is not the main goal. **[Decided]**

A ship is usually disabled before it is destroyed. A disabled ship can be finished off, boarded or left behind. **[Proposed]**

Attacking a disabled ship brings the attackers alongside instead, and the player is told. Destroying it is a separate order, "Finish off", and the game asks first if the battle is about taking that ship. Before, attacking a station once too often destroyed it and lost the battle. **[Decided]** on 2026-12-31.

A disabled ship is out for the rest of the battle. It drifts and cannot be repaired until afterward. **[Decided]**

### Ship condition

**[Decided]**

- A ship has many gauges besides its hull, for its machinery and for the people aboard.
- Each can be drained in different ways, has its own consequences, and recovers in its own way. Consequences run from small, such as slower guns, to severe, such as a ship that cannot steer.
- Ships differ in how much they have of each. Weapons differ in what they harm.
- A ship without air keeps only its vital crew. It can fight on for a while, but it is lost afterward.
- Shelling can ruin machinery, but it rarely removes every defender unless the ship is destroyed.

**Machinery [Proposed]**

| Gauge | Mostly drained by | Going down | At zero |
|---|---|---|---|
| Engines | Hits on the stern, fighters | Slower to speed up and turn | The ship drifts, and may fall into a planet. It can still fire |
| Guns | Autocannons, fighters, hits on the flank | Slower reloading | Guns fall silent. Fighters and batteries still work |
| Reactor | Railguns | Less power | Only stored power is left |
| Air | Hits on the flank | Slower repairs | After 75 seconds only the vital crew lives. After 300 more, the ship is disabled |

- A hit that gets past the shields damages the hull, and may also damage one gauge. Which one is random, weighted by the weapon and the side it hits. Spreading every hit over all gauges was rejected, because every ship would then wear down in the same way.
- Working shields protect the gauges too. Most failures therefore follow a collapse, a hit on a weak side or crossfire.
- **Repairs:** the crew repairs one gauge at a time, ten times faster when nobody is shooting at the ship. It stops at 80%, because the rest needs a dock. A failed gauge works again at 10%.
- The player chooses what is repaired first, or lets the crew decide. The crew starts with whatever has failed: air, then engines, reactor and guns.
- Worn engines always stay strong enough to keep a ship out of a planet. Only failed ones let it fall.
- Failures must not decide a battle by themselves. Pulling a damaged ship back has to stay worthwhile.

**People [Proposed]**

| Gauge | Drained by | Going down | At zero | Recovers by |
|---|---|---|---|---|
| Crew | Hits, lost air, boarders | Slower reloading and repairs | The ship is disabled | Slowly, from the population, while nobody shoots at the ship |
| Defenders | Boarding. Gunfire only down to 40% while the ship holds together | Easier to board | No resistance | Arming part of the crew |
| Morale | Casualties, collapsed shields, crossfire, friendly ships lost nearby | Less accurate fire | Aim stays at its worst, and the crew may give up. See "Surrender and mutiny" | Rest, faster beside a friendly ship, and beaten enemies |

- Starting values: 40,000 crew and 12,000 defenders for a heavy cruiser, 8,000 and 1,500 for a light frigate, 15,000 and 5,000 for a supply station.
- An unhurt ship is as hard to board as before. A failed boarding still kills about a third of the defenders and some crew, and wrecks half of one machine.
- **Arming crew** turns a tenth of the crew into defenders, each worth half a trained one. At least 40% of the crew has to stay at its work. Whoever loses defenders therefore chooses between safety from boarders and a ship that works well.
- Repairs cannot restore people, and nothing hits morale directly. It only follows from what happens.
- Without its air, a ship keeps 2% of its crew and no defenders.
- A low gauge never makes a ship useless. With hardly any crew, guns take 30% longer to reload. With broken morale, they hit 20% less often.
- Enemy ships pull back when morale falls below 35%, and arm crew when defenders are low and a ship that could board is close.

### Surrender and mutiny

**[Decided]**

- Ships can surrender, on both sides. The player can order it, and chooses how to treat enemies who do.
- A crew whose morale breaks surrenders by itself, after a warning.
- If factions think worse of the player than -50 (see "Factions and reputation"), such a crew mutinies instead. The ship must send its defenders against its own crew, or it becomes unusable.
- A mutiny that is not put down can cost the ship for this battle, cost it for good, or take it over to the enemy. Usually it is lost only for this battle.
- What enemies think of the player changes how they fight. Those who expect mercy surrender sooner, and their boarders capture people instead of killing them. Those who expect none fight harder.

**[Proposed]**

*Giving up*

- The warning lasts 30 seconds, and only runs while the ship is under fire. It stops five seconds after the last shot. A warning that always ran out would make a broken crew certain to surrender. This way, pulling a ship back can still save it.
- Morale above 15% cancels the warning. A surrender cannot be undone.
- A ship that has surrendered no longer fights or takes orders. If its engines work, it holds a safe orbit.
- Enemies surrender by the same rules as the player's ships. Stations can surrender too.
- In automatic battles between neutral sides, 20 to 28% of the ships put out of action surrender. Crews waver on a third to a half of them, but gunfire often disables the ship before the warning runs out. Fewer than one wavering crew in ten recovers, because the automatic commanders rarely get a ship away in time.

*The captor's choice*

- Guns spare a ship that has surrendered. Each of the player's ships can be told to refuse quarter, and then keeps firing.
- The first shot at such a ship lowers the enemy's opinion by 30, once for each ship. Boarding it peacefully raises the opinion by 10.
- Boarding a surrendered ship always succeeds, but it still takes a boarding craft and ties up a ship. Everyone aboard is captured alive.
- If a ship is boarded against its will, only a share of its crew survives: half when a neutral captor takes it, and nobody without quarter.
- Boarders without quarter also kill twice as many people when they are beaten back.

*What enemies think of the player*

- An enemy accepts surrender if its own quarter value, plus a two-hundredth of its opinion, is at least a half. Most enemies start just above that, so one betrayal is enough for them to answer in kind.
- A good opinion makes crews give up before their morale is gone, at up to 25% morale. A bad one makes bad news hit up to half as hard.
- Below -50, crews never surrender, and scuttle a ship rather than lose it to boarders. Nobody scuttles a station, because hundreds of thousands of people live there.
- The briefing, the help and the report say all this, so nothing is a hidden bonus.
- Challenges have no reputation. Everyone in them starts neutral, and what happens there is forgotten afterwards. The player's crews can therefore never mutiny in a challenge.

*Mutiny*

- It depends on the average opinion of all factions, which stays the same during a battle. The opinion of the present enemy changes at once, because it sees what happens.
- During a mutiny the guns are silent and nothing is repaired. It lasts 30 seconds.
- Sending in the defenders decides it at once, for better or worse. It costs a tenth of the crew and a fifth of the defenders. The chance of success compares the defenders with the crew, and a full crew counts for 40% of a full force of defenders. The player sees the odds first.
- After a victory, morale is back at 40%.
- If it fails or is not tried: lost for this battle 75%, lost for good 15%, over to the enemy 10%.
- A ship lost for good counts as destroyed in the score, and one that goes over to the enemy as seized. It does not fight for the enemy in the same battle.

### Battle score

**[Decided]**

- Every battle ends with a graded score from -100 to 100. It weighs the objectives and the enemy's losses against the player's losses.
- A positive score is a victory. A negative score is a defeat.
- 100 is a total victory: every enemy ship seized, the objectives captured, and minimal losses. -100 is the same result for the enemy.

- Objectives count for 50 points, enemy losses for 30 and keeping your own ships for 20. The enemy is scored by the same rules, and the battle score is the difference.
- A seized ship counts as fully lost, a destroyed one as about half and a disabled one as about a third.
- A score of 0 is a stalemate.
- A ship that has lost its air counts as destroyed, even if it gets home. It is not a survivor for an objective that needs one.
- A ship that surrenders counts as disabled until someone secures it, and then as seized.
- After the score, the player reads why the objective failed, how each ship was lost, and one thing to do better. It only says what the battle recorded, such as how long a ship fought on without shields. **[Decided]** on 2026-12-31.
- If an objective that must be taken is held, but every ship is then lost, the result depends on how weakened the enemy is, because nobody is left to hold it.

**[Proposed]** The target must have been held for its full time first, so that dying early never beats getting home. The objective then counts from -50 points against an unhurt enemy fleet to 50 points against one with nothing left working. In between, it follows the hull and value of the enemy ships that still work. Reinforcements count only once they have arrived.

### Objective types

**[Decided]** What counts as meeting the objective depends on its type:

| Type | Met when | Survivors needed |
|---|---|---|
| Destroy | The target is destroyed | No |
| Protect | The target still works when the time is up | No |
| Defeat | Every enemy ship is out of action | No |
| Wound | The enemy has lost a set share of its points, even if repairs bring some back later | No |
| Take | The target is taken and held | At least one ship |

**[Proposed]**

- Seizing a target also counts as destroying it.
- A target is taken once it is disabled, has surrendered or is seized. A mutiny counts like a surrender. It is held by keeping a ship near it for a set time. The clock stops while an enemy ship is near or no friendly ship is.
- Destroying a target that must be taken fails the objective.
- Losing every ship after holding a target also fails it, but the score still counts it by how weakened the enemy is. See "Battle score".

### Points

**[Decided]** Points measure the value of a ship. They take into account its health, armament, crew and other qualities.

**[Proposed]**

- Points add up hull, shields, firepower, anti-aircraft batteries, fighters, boarding craft, engines, crew, defenders and population, each with its own weight.
- A ship's points fall as it loses hull, guns, engines, people, fighters and boarding craft, and rise again as it repairs and recruits. A ship that is out of action or has lost its air has none.
- The battle score weighs each ship by its points when undamaged.
- Population counts for little, so that people aboard stay background.

### Difficulty

**[Decided]** There are five levels, from easy to almost impossible.

**[Proposed]**

- The levels are Easy, Relaxed, Normal, Hard and Almost impossible. Normal is the level that battles are tuned for.
- Only the enemy commander changes: how fast it thinks, the range it fights at, how it splits power, when it rests ships and how it uses fighters. Ships, numbers and rules stay the same at every level, and both sides follow the same rules, so a loss is never the result of a hidden bonus. The alternative, stronger enemy ships, is easier to tune but would make points and visible stats misleading.
- Each level says in plain words how the enemy will behave.
- The player picks a level before a battle and can change it for the next one.

### Ship populations

**[Decided]**

- Ships carry very large populations, from hundreds of thousands to millions.
- They are mostly background: reserves, cannon fodder and a recruitment pool for the actual crew.
- They should not change the mechanics much. The crew, defenders and morale under "Ship condition" do, and the population only refills them.

**[Proposed]**

- Store population as one number per ship. Never simulate or show individuals. Suggest crowding through the environment instead.
- Small modern ships sit at the low end of the range, and the largest relics at the high end.
- Boarding maps show one section of a ship, not the whole ship.
- A ship is captured by taking key locations, not by defeating everyone aboard.
- Ships slowly replace lost crew and line squads from their own population. Specialists cannot be replaced this way.
- Ships must be many kilometers long for these numbers to be believable. Choose exact lengths later.

### Life aboard

**[Decided]**

- Conditions aboard are abject misery, with severe poverty, crime and abuse.
- Even the grandest and best-supplied ships have decks where people live and work in bondage.
- Destroying a ship kills most of the people on it. The game does not need to stop and comment on this.

**[Proposed]**

- In-world terms: these areas are **the Holds**, and the people there are **bound crew**. Use only in-world terms like these in game text, code, data files and documents.
- The player's own ships are somewhat better. People in their Holds are still bound, but have more rights and better treatment from the start. **[Decided]**
- Show conditions through places: stacked bunks, ration queues, barred hatches, gang markings and improvised shrines. Imply abuse, and never depict it graphically or as a reward.
- The Holds make it easier for squads to go to ground.
- **Unrest:** an optional single value per ship. High unrest helps enemy boarding parties and hidden squads. Leave it out of the first versions. It would describe the Holds, while morale describes the crew.

### Incentives [Proposed]

Destroying a ship is faster and safer but yields little. Boarding can yield intel, salvage, prisoners or the ship itself. Capturing a ship should cost much less than building one.

Relic ships cannot be built at all, only captured, salvaged or inherited. This makes boarding the main route to the best ships.

### Fighters

**[Decided]**

- Ships can launch fighters in swarms to attack enemy ships.
- The defender can answer with fighters of its own or with anti-aircraft batteries.
- The price is protection. A ship that sends out all its fighters is unprotected, and one that sends some is weakly protected.

**[Proposed]**

- The player chooses what share of the fighters aboard to send. Those sent together act as one swarm, shown with its number of fighters.
- A swarm sent at an enemy attacks it. A swarm sent to a friendly ship guards it by meeting enemy fighters early.
- Fighters still aboard shoot at enemy swarms and make their ship harder to board.
- Batteries fire at a fixed rate, so one large swarm achieves more than several small ones.
- Swarms return when recalled, when their target is out of action or when their endurance runs out. They must then rearm. If no friendly ship is left to land on, they are lost.
- Fighters disable ships but never finish off a disabled one.

Milestone 1 has one kind of fighter that does both jobs. The roles below come later **[Proposed]**.

| Craft | Role |
|---|---|
| Interceptors | Escort friendly boarding craft and destroy enemy craft |
| Bombers | Suppress point defense and subsystems |
| Boarding craft | Slow, vulnerable squad transports |

Intended chain: win local fighter control, land squads, take the objective.

### Power, shields and weapons

**[Decided]**

- There is no fuel resource. Fuel is treated as virtually infinite.
- Ships have a **power** resource that determines the strength of shields and powered guns.
- Projectile guns and missiles do not depend on power.

**[Proposed]**

- Power is generated continuously by the reactor, up to a storage limit. It is a battle resource, not a campaign currency.
- The player splits power between shields and powered guns. Favoring one weakens the other. Favoring shields also makes the same power last longer.
- Shields hold at full strength while there is power, then collapse. **[Decided]** They return once the ship has half its power again.
- **Crossfire:** when guns from two or more ships hit from directions at least 60° apart within 10 seconds, the target's shields stop 75% less. It works against both sides and against stations. Fighters do not cause it. **[Decided]**, with the numbers **[Proposed]**.
- After 20 seconds without being shot at, a ship recovers its power within seconds.
- Reactor damage lowers generation, so boarding the reactor also weakens shields and powered guns.
- Engines do not draw from this pool, so low power never strands a ship.

| Weapon type | Examples | Uses power | Limited by |
|---|---|---|---|
| Powered guns | Railguns, rare beam weapons | Yes | Available power |
| Projectile guns | Autocannons | No | Range, accuracy, reload time |
| Missiles | Missiles, torpedoes | No | Ammunition, point defense |

Railguns are classed as powered because they accelerate rounds electrically, although they fire physical projectiles.

---

## 4. Boarding actions

### Role in the game

**[Decided]** Boarding is an important and fun sub-game, not the main focus. Boarding parties are expendable.

**[Proposed]**

- A boarding action lasts about three to five minutes.
- Boarding should never be required to win an ordinary battle, but it should be the only way to capture ships and gain intel.
- A player who never jumps in should still get reasonable results. Jumping in improves the odds but stays optional.
- The attacking ship must stay close while its party is aboard, so boarding always costs something in the fleet battle.

### Player control

The sidebar is the normal way to run boarding actions. Jumping in is optional. **[Proposed]**

**[Decided]** The player can influence every boarding action and send orders to boarding parties in two ways:

| Mode | Control | Cost |
|---|---|---|
| **Jump in** | Granular control of the boarding action | Attention leaves the fleet battle |
| **Sidebar** | Receive reports and send orders | Less effective than jumping in |

**[Decided]** When jumped in, the player controls every squad in that boarding party, as if they were its ranking officer. They do not control a single soldier directly.

**Jump-in rules [Proposed]**

- View: a map of connected areas seen from above. Unexplored areas show no details.
- Orders can go to one squad, several squads or the whole party.
- Boarding parties are small. **[Decided]** Start with three to five squads.

**Why the sidebar is less effective [Proposed]**

The sidebar gives less information and less precision. It never applies a hidden combat penalty.

| | Jump in | Sidebar |
|---|---|---|
| Orders | Send squads to specific areas and choose how they act there | Choose an objective and a stance |
| Information | Full area map, squad stats and estimated outcomes | Short text reports and squad status |
| Squad behavior | Uses the chosen area and option | Chooses its own route and options |

**Sidebar orders [Proposed]**

- **Objective:** attack, hold, sabotage, fall back or extract
- **Stance:** cautious (protect the squad), standard or aggressive (finish quickly)

**Sidebar reports [Proposed]**

- Each party shows its objective, strength, stance and the condition of the ship it is aboard.
- Only important events create an alert: heavy losses, objective taken, party cut off, hull failing.
- Some alerts ask for a decision, such as "Reactor taken: overload it or hold it?" If ignored, the party acts on its stance.
- Selecting an alert jumps in at that location.

**While jumped in [Proposed]**

- The fleet battle continues. Ships follow their last orders and a stance, just like squads do.
- A compact fleet panel shows ship status and urgent alerts.
- One key returns to the fleet view.

**Pausing [Decided]**

- Battles run in real time.
- Single player can pause at any time, in both the fleet and jump-in views. Orders can be given while paused. **[Proposed]**
- Multiplayer cannot pause.

**Rules [Proposed]**

- Both modes control the same simulation and issue the same kinds of commands. Never use a separate dice-roll result for boarding actions the player is not watching. The Milestone 1 placeholder is a temporary exception and is replaced in Milestone 3.
- Player attention is the limited resource. A cautious party should usually survive without supervision, while difficult objectives should benefit from jumping in.
- Start with a limit of two active boarding parties across the whole fleet, to prevent alert overload in a 15 to 20 minute battle. Adjust through playtesting.

### Opening a boarding window [Proposed]

Milestone 1 uses low power as a stand-in for suppressed point defense.

A target can be boarded when its point defense is suppressed and the relative speed is low enough for boarding craft to dock. Disabling engines makes the second condition easier.

### Areas, squad stats and options

**[Decided]**

- Show squads only, never individual people.
- The player directs squads into areas of the ship.
- Squads have different stats that determine their effectiveness.
- The player chooses between a variety of options for how a squad acts.

**Areas [Proposed]**

- A boarding map is a graph of about 5 to 8 connected areas, such as corridors, crew quarters and gun decks.
- Each area has a type, a size, connections, and conditions such as fire, vacuum or darkness.
- Size limits how many squads fit: one per side in a corridor, two or three in a large hall.
- Squads move from area to area. No positions, cover or pathfinding exist inside an area.

**Stats [Proposed]**

| Stat | Used for |
|---|---|
| Strength | Remaining numbers. Scales every other result |
| Assault | Attacking and breaching |
| Defense | Holding an area |
| Technical | Doors, sabotage and ship systems |
| Stealth | Slipping past enemies and going to ground |
| Nerve | Continuing under losses, fire or isolation |

| Unit | Assault | Defense | Technical | Stealth | Nerve |
|---|---|---|---|---|---|
| Line squad | Medium | Medium | Low | High | Low |
| Super soldiers | Very high | High | Medium | Low | Very high |
| Mechanized infantry | High | Very high | Low | Very low | High |
| Battle robots | Medium | High | High | Very low | Does not break |

**Options [Proposed]**

| Option | Main stat | Trade-off |
|---|---|---|
| Assault | Assault | Fast, but costly and loud |
| Breach | Technical | Opens a new route, but takes time |
| Ambush | Defense | Strong, but only if the enemy comes to you |
| Slip past | Stealth | Avoids a fight, but failure leaves the squad exposed |
| Hold | Defense | Safe, but gives up the initiative |
| Sabotage | Technical | Lasting effect, but the squad cannot fight well meanwhile |
| Withdraw | Nerve | Saves the squad, but loses the area |
| Go to ground | Stealth | Permanent; see "Going to ground" |

- Only offer options that make sense for the squad and area, usually three to five at a time.
- Show the estimated odds and likely losses before the player confirms.
- Results combine stats, area conditions and some randomness. Fights play out over several rounds, so the player can react.

### Objectives [Proposed]

| Objective | Effect when taken or destroyed |
|---|---|
| Bridge | Ship loses coordination, or can be captured |
| Reactor | Starts a timed explosion that damages nearby ships |
| Gun deck | Silences a broadside, or turns it on the enemy |
| Hangar | Grounds fighters and opens an extraction point |
| Jump drive | Prevents the ship from escaping |
| Archive or prisoner | Grants intel or advances the story if extracted |

### Failing ships [Proposed]

Ships can die while squads are aboard. A failing hull is a natural mission timer, expressed through fires, breaches, sealed doors and power loss rather than only a countdown.

### Variety

**[Decided]** Boarding actions vary by ship type, enemy behavior and the reason for being aboard.

**[Proposed]** Build each boarding from four parts:

| Part | Examples |
|---|---|
| Ship | Warship, troop carrier, prison ship, ore hauler, abandoned relic |
| Reason | Capture, steal, rescue, sabotage, defend your own ship from boarders |
| Enemy commander | Holds key areas, counterattacks, seals and vents sections, destroys the ship rather than lose it |
| Complication | Fire spreading, third party aboard, power failing, uprising in the Holds, ship drifting into a gravity well |

- A new part is worth adding only if it changes the best plan, not just the appearance.
- Give each faction a preferred commander type, so players learn to recognize how it fights.
- Avoid repeating the same ship and reason in consecutive battles.

### Forces

Unit concepts are **[Decided]**. Roles are **[Proposed]**.

| Unit | Role | Limitation |
|---|---|---|
| Line squads | Hold ground, absorb risk | Weak against prepared defenses |
| Super soldiers | Breach and seize objectives | Few, costly, slow to replace |
| Mechanized infantry | Hold large spaces with heavy firepower | Vehicles fit only in hangars and cargo decks |
| Battle robots | Fight in vacuum, fire and radiation | Poor adaptability |

### Going to ground

**[Decided]** A squad can be ordered to go to ground. It leaves the boarding party, blends into the ship's population, and causes small, incremental damage for a limited time, with some randomness.

**[Proposed]**

- The order cannot be reversed, and the player loses control of the squad.
- At random intervals, the squad does one of the following: nothing, starts a fire, jams a door, cuts some power, or misaligns a gun. Each effect is minor and temporary.
- Every action carries a chance of discovery, which rises over time. Discovery ends the effect.
- The total damage should be clearly less than taking a major objective. It gives a squad that is cut off something to do, and should never replace boarding.
- Hidden squads do not count toward the limit on active boarding parties, but each ship can hold only two at once.
- If the player captures the ship, surviving hidden squads rejoin the fleet.
- Line squads are best at it. Super soldiers and battle robots cannot blend in.
- Use the seeded random generator so results can be reproduced.

### Expendability

- Squads are more expendable than ships. **[Decided]**
- Boarding parties can be spent freely to gain an advantage. **[Decided]**

**[Proposed]**

- Line squads are cheap and refill from the ship's population between battles. They do not gain experience and need no individual management.
- Super soldiers and special gear stay scarce. They are the only boarding losses that should hurt.
- Each ship carries a few boarding craft, which limits how many parties it can send per battle. Without a limit, sending every squad every time would always be correct.

---

## 5. Space, physics and hazards

### Physics model

**Goal [Decided]:** realistic-ish. Preserve believable consequences and simplify whatever is not fun.

**Rules [Proposed]:**

- Simulate movement on a 2D plane. Visuals may be 3D.
- Ships keep their momentum. There is no drag in open space.
- Flight computers never aim for more than cruise speed when following a ship that can react, or two ships could speed each other up without end.
- Heavier ships accelerate and turn more slowly.
- Gravity affects ships, missiles, projectiles and debris.
- A flight computer handles routine corrections. The player gives destinations and maneuvers, not individual thruster inputs.
- **[Decided]** Gravity bends the way there, but a ship ends up where the player pointed, without needless loops. (2026-12-30)
- To do that, ships follow the line of a course and slow down in time for its corners. A waypoint counts as passed once the ship is beyond it. Touching every point was the rule before. Heavy ships missed some, and flew loops to go back for them.
- A drawn stroke that begins beside a ship means "from here on", so no ship flies back to where the stroke began.
- Compress distances and time. True scale would make crossing a system take far too long.
- Use a fixed timestep and semi-implicit Euler integration, which keeps orbits much more stable than explicit Euler at similar cost.

### Gravity wells and orbits

**[Decided]**

- Ships must move differently in orbit.
- Gravity noticeably alters trajectories, but engines can overcome it. Its influence sits between "strong near planets" and "light".
- A ship that can steer never crashes into a planet by accident, only if the player explicitly orders it to.
- A ship that is disabled or has lost its engines can fall into a planet. Nobody can tow it. Only its own crew can save it, by repairing the engines in time.
- A prize crew keeps a seized ship from falling, unless its engines are already lost or it was not seized in time.

Implementation is **[Proposed]**:

- Acceleration toward a body: `a = mu / d^2`
- Circular orbital speed: `v = sqrt(mu / d)`
- Orbital period: `T = 2 * pi * sqrt(d^3 / mu)`

`mu` is the body's gravity parameter and `d` is the distance from its center. Both are in game units.

Gameplay consequences:

- Lower orbits are faster, so a ship can drop lower to catch a target ahead of it.
- Matching orbits is a natural way to create a boarding window.
- Holding orbit needs almost no thrust. Hovering or climbing out uses much of a ship's acceleration, leaving less for evasion.
- Planets block line of sight and bend projectile paths.
- Disabled ships in low orbit may decay and crash, creating another boarding timer.
- Without engines a working ship also drifts, and may fall or leave the battle before its crew repairs them. See "Ship condition".

The interface must show predicted paths. Without them, orbital movement will feel arbitrary.

### Scale and moons

**[Decided]**

- Space must feel vast. Ships are slow compared with the size of the battlefield, and weapon ranges are long.
- Planets have moons, and the moons are far away from them.

**[Proposed]**

- Moons have their own gravity, block shots and can be orbited. They stay still during a battle, because one would barely move in 20 minutes and a moving moon would shift the boundary.

### Dust clouds

**[Decided]**

- These are not literal clouds of dust. They are regions where matter is denser than average and microasteroids are more common.
- Direct damage is minimal.
- Forcing an enemy into one should turn an equal fight into a somewhat one-sided exchange.

**[Proposed]** The disadvantage comes from constant small impacts:

```text
impact_load = 0                                          if density < safe_density
impact_load = density * (base_rate + speed_rate * v^2)     otherwise
```

`v` is speed relative to the cloud.

| Effect on a ship inside | Result |
|---|---|
| Shields absorb `impact_load` | Drains power, leaving less for shields and powered guns |
| Impacts clutter its sensors | Lower accuracy and shorter detection range |
| Impacts flash against its shields and hull | Easier for ships outside to see and target |
| Slowing down reduces impacts | Must choose between losing power and being an easy target |
| Shields are down | Minor hull damage |

Clouds must not hide the ships inside them, because that would reward entering one.

**Balance target:** when two identical ships fight with one inside a cloud, the ship outside should win about 70% of the time. The ship inside must be able to reduce the penalty by leaving.

### Debris fields

Debris fields deal passive damage. **[Decided]** Details are **[Proposed]**: they contain larger wreckage than dust clouds, so they damage hulls more seriously, block shots and provide cover. Destroyed ships can create new ones.

---

## 6. FTL jumps

### Rules [Decided]

- "FTL gates" are lines or points where it is safe to jump out of the system. This document treats them as natural features, not built structures.
- The main safe line is a boundary near the edge of the system. It curves outward around planets and the sun, so it is an irregular blob and not a circle.
- A few stable and unstable anomalous points exist inside the boundary.
- Jumping always has a toll:
  - **Small:** beyond the boundary, or at the most stable points.
  - **Higher:** at unstable points, scaling with their instability.
  - **Highest:** inside the boundary with no jump point at all, scaling with how unsafe the location is.

### Jump strain [Proposed]

One value drives the boundary, the toll and the interface. For position `p`:

```text
strain(p) = sum over bodies of (R_i / d_i)^2
```

- `d_i`: distance from `p` to body `i`
- `R_i`: jump-limit radius of body `i`, proportional to `sqrt(mu_i)`

The safe boundary is the contour where `strain = 1`. It bulges around massive bodies automatically, so it does not need to be drawn by hand.

With realistic masses, the sun dominates and most planets barely affect the line. Exaggerate planetary `R_i` values until the curve is readable.

### Anomalous points [Proposed]

Each point has a radius and an instability value `u`, where `u = 0` is perfectly stable. Inside its radius:

```text
effective_strain = min(strain(p), 1 + u)
```

Elsewhere, `effective_strain = strain(p)`. An anomaly can therefore help the player but never make a jump worse.

### Toll [Proposed]

```text
multiplier = 1                                       if effective_strain <= 1
multiplier = min(10, 1 + 2 * (effective_strain - 1))   otherwise
toll = base_toll * multiplier
```

| Situation | Effective strain | Toll |
|---|---:|---:|
| Beyond boundary, or stable point | 1.0 or less | 1x |
| Mildly unstable point (`u = 0.5`) | 1.5 | 2x |
| Very unstable point (`u = 2`) | 3.0 | 5x |
| Unanchored, at half of `R` from a single body | 4.0 | 7x |
| Unanchored, deep in a gravity well | 5.5 or more | 10x (cap) |

The table assumes the unstable points sit where the natural strain is at least as high as the value shown.

There is no fuel cost. **[Decided]** The toll is paid as follows **[Proposed]**:

1. **Drive and hull wear** on every jump, repaired with Materiel
2. **Subsystem damage** at medium multipliers
3. **Crew and squad casualties** at high multipliers

Show the exact toll before the player confirms. A player should always know the price of a desperate jump.

### Jump sequence [Proposed]

Drives need time to charge, and a charging ship is visible to everyone. Charging also diverts power from shields and powered guns. This gives attackers a last chance to board and take the jump drive. Squads left aboard an enemy ship when it jumps are captured or lost.

---

## 7. Campaign layer

### Star map

*Built.*

**[Decided]**

- The campaign is played on a star map, and fleets travel between its systems.
- The first campaign takes place in a backwater arm of the galaxy with 39 systems: 10 Green, 13 Purple, 4 Yellow and 12 independent.
- The player can have several fleets.
- The player commands the story battles and any others they choose. The automatic commander fights the rest by the same rules, and the player hears the result once the news arrives.
- **Names:** every planet has an official designation built from its star's, such as ARC 4967-III for the third planet of the star ARC 4967. Its everyday name is only a nickname: a rare or archaic adjective with an Old English noun, such as Rathe Stead or Caliginous Shaw.
- **Variety:** not every system is like Earth's. Stars range from dwarfs to giants, some systems have two or three, and worlds differ as much.

**[Proposed]**

- ARC stands for the Arm Registry Catalogue. In a system with several stars, a letter shows which ones the planet circles, such as B-III or AB-II.
- Star and world types are description only for now.
- Most trade between east and west passes the Yellow stronghold. Slower routes lead around it to the north and south. The Greens and Purples share no route, so their war runs through other people's systems.
- Orders to distant fleets and systems are carried by couriers, and take effect when they arrive. Fleets are never faster than couriers, and weather can slow them by up to a quarter.
- A fleet between two systems can only turn at the next one.
- The player gives orders and then advances the date. It stops for arrivals, news and decisions. News about others only goes into the log.
- Each ruler has a shape on the map as well as a color, and every system shows how old the news from it is.
- Sending a fleet asks first and names the travel time, because it can only turn at the next system.
- The player is asked to command every battle of theirs, however far away. Left to the captains, its result comes home as news. Key battles cannot be left to them.
- Leaving a battle halfway returns to the moment before it, with the same luck.

### Travel time [Decided]

Travel should feel like 17th-century ocean sailing. It is slow and hard to reverse. Crossing half the galaxy in days is not possible.

| Journey | Starting value [Proposed] |
|---|---|
| Neighboring systems | 2 to 6 weeks |
| Across a region | 3 to 8 months |
| Across known space | More than a year |

The player mostly experiences this through the economy. **[Decided]** Present travel as a date advance with occasional events. **[Proposed]**

### Information delay (story mode only)

Messages between systems travel only as fast as the fastest ships. This matters only in story mode, not in the core game. **[Decided]**

Implementation is **[Proposed]**:

- It applies only to the story's campaign layer, between star systems. It never affects sensors, orders or communication during a battle.
- Standalone battles and multiplayer do not use it.
- Messages and orders are carried by ships and can be delayed.
- **Caught couriers:** a fleet catches three in ten enemy couriers that pass the system it is in, and reads the order. The sender only notices when no answer comes. Orders name the known dangers on their way before they are sent.
- Only orders can be caught. News travels with every ship, so nobody can stop it, and letters between rulers are left alone, because everyone wants their own to arrive.
- Each faction stores its own last-known state of every system, with the date of that information.
- The campaign map shows what the player **knows**, including its age.
- The enemy campaign AI follows the same rule and never reads the true campaign state.
- An admiral hears nothing between systems, and catches up when passing through one.
- Orders for a fleet that was lost far away are accepted until the news arrives. Refusing them would give the loss away.

Consequences: intel loses value over time, a raid can succeed because no warning arrived, and shipyard orders take effect only after the message arrives.

### Factions and reputation

*Built.* The campaign remembers opinions and passes them on to battles.

**[Decided]**

- There are seven factions. Their main colors are red, blue, green, yellow, purple, black and white.
- Each has its own **humaneness**: several values that describe how it treats people it captures.
- Each has its own opinion of the player, from -100 to 100. Lower is worse.
- How the player treats one faction also changes what every other faction thinks, though somewhat less.
- Mercy is the better choice in the long term. Cruelty gains something quickly and does lasting harm.
- Only the Greens, Purples and Yellows appear in the first campaign. All three are loose federations rather than unified states, and most of their strength lies outside this arm.

| Faction | Character |
|---|---|
| Greens: **the League of Free Worlds** | A corrupt, illiberal democracy with a colonial empire. Its systems here are colonies with little say, and their people are eager to rebel |
| Purples: simply **the Purples** | A feudal empire |
| Yellows: **the Amalgamated Concern** **[Proposed]** | A conglomerate of mining, manufacturing and farming corporations. It cracks down on piracy near its holdings |

- The Greens and Purples are at war with each other. The Yellows supply both, in a tenuous alliance with each.
- Two of the four Yellow systems are the largest centers of industry and population in the region. The third is a stronghold on the main routes in and out, which most trade passes. The fourth is large and sparsely populated, and grows much of the region's food.

**[Proposed]**

- Humaneness has three parts from 0 to 1. **Quarter** is whether a faction accepts surrender, **custody** the share of a crew that survives capture, and **return** how willing it is to give back ships and people. A good opinion of the player raises all three.
- An act counts in full for the faction it was done to, and about half for the others, once the news reaches them.
- Black ships need a light outline, or they would vanish against space. As with every color, shapes and labels carry the same information.

- Starting values. Surrender is accepted from a quarter of 0.5, so the Yellows and pirates refuse it at a neutral opinion, and the Purples after any bad act:

| | Quarter | Custody | Return |
|---|---:|---:|---:|
| Greens | 0.7 | 0.5 | 0.3 |
| Purples | 0.5 | 0.3 | 0.5 |
| Yellows | 0.4 | 0.6 | 0.3 |
| Pirates | 0.4 | 0.3 | 0.2 |

**[Open]** The name and character of the red, blue, black and white factions, and their humaneness.

### Independent worlds and pirates

*Built.*

**[Decided]**

- Worlds that govern themselves are common. Each has its own ruler and its own opinion of the player.
- Pirates rule at least two of the twelve independent systems.
- Other pirates are thieves. They are rival bands, military defectors and bands tied to independent worlds, and the player fights them for control.
- Neither independents nor pirates count among the seven factions.

**[Proposed]**

- Three bands roam the arm: robbers, deserters from the League, and one band tied to Hungry Godric, who rules Esurient Den. They rob systems with weak guards and carry the loot home, but leave their patron, other pirates and the system they hide in alone.
- Nobody sees a band in its lair. Finding it costs one Intel.
- From time to time, an independent world asks for a favor: supplies, or a band beaten.
- An ally stays independent but opens its docks to the player.
- Every independent world starts with at least one militia frigate.

### Winning systems

*Built.*

**[Decided]** A system can join the player through a revolt, a treaty, conquest, purchase or favors, or a referendum. A few major battles make several systems give in without a fight. Some independent worlds become allies or stay neutral instead.

**[Proposed]** The numbers are first guesses, in `data/campaign/rules.json`.

| Way | Who | What it takes |
|---|---|---|
| Revolt | Faction systems | Support of 70. The ruler has 60 days to send a fleet |
| Treaty | Independents, not pirates | An opinion of 40, and a cruiser's worth of the player's ships within 60 days |
| Conquest | Anyone | No fleet left that can defend it. It pays 6 months later than usual |
| Purchase | Independents and pirates | An opinion of 0, and 10 to 30 months of its income. The better the opinion, the cheaper |
| Referendum | Independents, not pirates | An opinion of 10. The people vote after 60 days, by their support |

- **Support** is how much the people of a system want to join, from 0 to 100. It is separate from their ruler's opinion. Aid raises it, and favors raise opinions.
- A system that joins freely raises support nearby. A conquest lowers it.
- The first attack on anyone not at war lowers their opinion by 20, or by 40 if they were an ally. Nobody else minds attacks on pirates.
- A faction that loses a cruiser and a frigate in one battle, or more, may lose up to three nearby systems. Those without a guard give up when they hear of it. The capital never does.
- A raid takes three months of a system's income, and it cannot be raided again for half a year.
- Time stands still while the player has a battle to fight. Battles between others are fought at once by automatic commanders, under the same rules.

### Prisoners and reclaimed ships

*Built.*

**[Decided]** Ships captured by an enemy who takes prisoners can be reclaimed later, possibly at the cost of a victory elsewhere.

**[Proposed]**

- Prisoners can be released, ransomed, held, or pressed into the Holds. Pressing them gives Manpower at once and worsens every opinion.
- A lost ship can be bought back, or retaken in a raid.
- Releasing prisoners raises the opinion of their party by 0.5 for each thousand, and pressing them lowers it by 1. Neither changes it by more than 30 at once. Ransom changes nothing.
- A ransom or purchase is offered by letter, so it takes a courier both ways. Whoever buys sends the price along, and gets it back if the holder refuses.
- Holders less willing to give things back ask for more. The least willing never sell, so a bad reputation can cost a ship for good.

### Economy

A rudimentary economy for building the fleet, boarding squads, gear and specialized weapons is **[Decided]**. The resource model is **[Proposed]**.

| Resource | Earned by | Spent on |
|---|---|---|
| Materiel | Holding systems, salvage | Ships, repairs, gear |
| Manpower | Holding populated worlds, slow recruitment from ship populations, pressing prisoners | Squads and crews |
| Intel | Boarding objectives only | Locating targets, unlocking special weapons |

**Costs [Proposed]**, tested in `CAMPAIGN_PAPER.md`:

- Heavy cruisers are relics and cannot be built, only captured, salvaged or retaken. Light frigates are modern and can be.
- Whoever holds the field after a battle recovers the disabled ships and the wrecks. Ships usually come home either nearly whole or not at all, so this matters more than wear.
- A new system starts to pay after six months, and administration costs rise with every system held.
- Repairing a disabled ship costs half its value, and Manpower to replace half its crew. Ships in dock can neither move nor fight.
- Recovered ships are patched up just enough to sail home, because docks are only found in systems of one's own.
- Crews without pay lose heart over 90 days, and recover once they are paid.
- Whoever holds a system but has no ships is given a militia frigate after 60 days.
- A lost flagship can be replaced by naming another ship.

Intel comes only from boarding, so that boarding stays worthwhile even though it is not the main focus.

### Strategic objectives

Long-term objectives are **[Decided]**. Methods are **[Proposed]**.

- **Attrition:** damage and losses carry over between engagements.
- **Relics:** a unique ship or machine can be worth an entire campaign. Losing one is permanent.
- **Linked targets:** destroying a shipyard stops reinforcements; stolen codes reveal supply routes.
- **Enemy plan:** the enemy works toward a goal over time, which discourages endless stockpiling.
- **Valid retreat:** withdrawing intact is often the right decision.

### The enemy plan [Proposed]

*Built.*

- **Headquarters** of each faction plan once a month, by what they have heard. They defend their systems, retake lost ones and pursue a few war aims. Their orders travel by courier.
- **Captains** decide by what they see: attack what they can beat, take an undefended system that their faction wants, or repair. Damaged prizes do not stop them from taking a system.
- The Greens want three Purple systems, and the Purples two Green ones. The Yellows only defend what is theirs. All three attack pirate bands they meet.
- Damage to ships can be seen, and that news travels too. An enemy can therefore learn that a costly victory has left the player weak.
- A faction at war with the player also takes systems of the player that it has no claim to, if they look weak enough. Ships that can still sail escape, but ships in dock are lost with the system.
- A faction needs nine months before it tries to retake a system, or strikes at the player after an act begins.
- Factions build ships up to a limit set by their income or by the player's known strength. Materiel they cannot store leaves the arm.

### Preventing runaway success [Proposed]

- Larger fleets cost more to maintain.
- Enemies respond to the player's strength once news of it reaches them.
- Enemies strike back after a costly victory, while the player's ships are still in repair. Without this, waiting would undo any loss.
- A minimum income of 20 Materiel a month makes recovery from defeat possible. It is a little more than three ships cost, so that a player with one system does not stand still.
- A ship can be broken up for a fifth of its value, so that upkeep never becomes a trap.

### Making losses worth accepting [Proposed]

Goal: players should prefer to continue after a bad result, not reload.

- **Setbacks before destruction.** Squads usually break and retreat with wounded. Ships are usually disabled before they are destroyed.
- **Losses create opportunities.** Captured ship captains can be ransomed or rescued. A lost ship can reappear under enemy colors and be retaken.
- **Partial success.** Leaving early still keeps whatever was already taken.
- **Retreat is a real result.** Withdrawing in good order costs less than fighting to the end.
- **No unwinnable campaigns.** A minimum income and a basic ship are always available.
- **Two save modes.** Standard mode uses one continuous autosave, and only a hopeless campaign can go back to an earlier day. A relaxed mode allows free saving. Neither is treated as the lesser way to play.
- Give each boarding action its own random stream, derived from the battle seed. Reloading and repeating the same choices then gives the same result, even if the timing of other events differs slightly.

### When defeat is inevitable

*Built.*

**[Decided]**

- A player with no chance left is told that defeat is inevitable. They choose to start over, to go back to a save point from before things were hopeless, or to fight to the bitter end.
- Fighting to the bitter end is rewarded with a better starting reputation in the next campaign. The player can accept it or turn it off.

**[Proposed]**

- **When:** for 360 days in a row, the player's prospects are below half the strength of the next key battle's squadron. Prospects are their ships as they are, plus whatever their Materiel and a year of income could still buy at a shipyard.
- **Save points** are made in both save modes: on the first day and before each key battle, unless things already look bad. Going back erases the days after it.
- **The last stand:** the squadron of the key battle hunts the player, going by the latest news of them. It takes their last system too. Once they hold no system, losing to it is the end, because there is nowhere to retreat to. Beating it wins the key battle, and the war goes on.
- **The reward:** every other party starts with an opinion 10 points higher. It is earned however the campaign ends, works once, does not add up, and can be kept for a later campaign.

### Campaign premise

*Built.* The text and battles are in `data/campaign/story.json`.

**[Decided]**

- The player is an admiral of the League of Free Worlds who turns pirate for freedom and democracy. The player picks the admiral's name and pronouns.
- **The defection:** a League colony rebels after its election is canceled and a new governor appointed. The admiral is ordered to fire on it. Much of the crew comes from that colony, so the ship refuses and defends it instead.
- The player starts with one aging relic heavy cruiser and one light frigate.
- The story is about building a state: freeing colonies and bringing order and justice to the arm.
- It takes about 15 battles, in five acts: Greens, Purples, Greens, Yellows, Greens. The Yellows are the "final boss", and their industry gives the player overwhelming force against the Greens.
- **The ending** is a peace treaty that acknowledges the player's supremacy. The Greens must free some systems and make changes in others. The player accepts because their hold is tenuous, and total war would bring a retribution fleet and cost more lives.
- The goal is fixed, but the path is free. Fixed key battles lead to the peace. Smaller steps, independents, losses and reputation depend on the player.
- **What the peace changes:** in the worlds they keep, the Greens must hold free elections, grant far more self-government and conscript fewer people.
- Defeats are setbacks. The campaign is lost only if the last system and the flagship are lost together.

| Systems | Start | Lost | Gained | End |
|---|---:|---|---|---:|
| Greens | 10 | 3 to the player | 3 from the Purples | 10 |
| Purples | 13 | 6 to the player, 3 to the Greens | | 4 |
| Yellows | 4 | 4 to the player | | 0 |
| Player | 0 | | 13, plus independents that join | 13 or more |

**[Proposed]**

- The acts have 3, 3, 3, 4 and 2 battles.
- One colony is freed in each Green act, the last by the treaty.
- A colony militia frigate joins the first battle, which gives the player the usual three ships.
- Losing a key battle leads to a costlier second attempt instead of ending the story.
- **Key battles:** each is fought against a squadron from outside the arm, which fights only the player. It either comes to attack or waits. After a victory, it is as good as new and reinforced once. It never takes the player's last system, and an attacking one stays away longer after each victory.
- **Rewards:** the systems of the table join once they hear of the victory. Their guards leave.
- **The peace settles the borders.** Whatever else the player or the factions have taken from each other goes back, which is what makes the table certain. Independent worlds are not part of the treaty, so those that joined stay.
- The player signs the peace when they choose to. Until then, the campaign goes on.

**[Open]** Whether the admiral has a rival. There is none for now.

---

## 8. Technical baseline

### Stack

**[Decided]** The front end uses Godot with a C++ extension. raylib and Unreal Engine were considered. raylib is simpler to build, but the sidebar, fleet panel and area maps would all need a hand-built interface. Unreal is far heavier than simple stylized 3D needs.

**[Proposed]** The simulation is a separate C++20 library built with CMake and covered by unit tests.

### Architecture rules [Proposed]

1. **Separate simulation from presentation.** The simulation must run and be tested without graphics or input.
2. **Use commands for every action.** Player, AI and scripted events all issue commands such as `BoardShip(party, target)`. The simulation validates them.
3. **Use a fixed timestep.** Do not tie simulation speed to frame rate.
4. **Use seeded randomness.** Pass the generator in explicitly so bugs can be reproduced.
5. **Keep content in data files.** Ships, squads, weapons, hazards and tuning values should not require recompiling.
6. **Keep information delay inside the campaign module.** Campaign factions query their own knowledge, never the true campaign state. The battle simulation must not depend on this system.
7. **Version save files** from the first implementation.

Rules 1 to 4 also keep later multiplayer possible. Do not write networking code before the multiplayer milestone.

### Suggested layout [Proposed]

Create folders when they are first needed.

```text
docs/        Design documents and concept art
sim/         Simulation library with no engine dependencies
  physics/
  fleet/
  boarding/
  campaign/
  survival/
client/      Rendering, input and interface
data/        Tuning values and content definitions
tests/       Unit and scenario tests
tools/       Command-line programs
```

### Tests to write early [Proposed]

- A circular orbit stays within a set tolerance after many periods.
- Jump strain equals 1 at distance `R` from a single isolated body.
- Tolls never decrease as effective strain rises.
- An anomalous point never increases a toll.
- Dust below the safe density has no effect.
- Lower power weakens powered guns, but not projectile guns or missiles. Shields hold until power runs out, then collapse.
- A fleet that rests worn ships beats an equal fleet that does not.
- In even fights, the side whose machinery fails first still wins at least 20% of the time. It would win about 30% if failures did nothing, because the losing side tends to be hurt first.
- A ship with worn engines never falls into a planet, and one with failed engines can.
- Gunfire never takes defenders below 40% while their ship holds together.
- Crews never mutiny while reputation is at -50 or better.
- Guns never fire on a ship that has surrendered unless quarter is refused.
- In mirrored automated battles, the ship outside a dust cloud wins about 70% of the time.
- Battles run without the campaign module.
- An automated battle reaches a conclusion within 20 minutes of game time.
- Displayed odds match the measured results of many simulated fights.
- A squad that goes to ground produces the same events from the same seed, and never exceeds its damage limit.
- Switching between jump-in and sidebar never changes the result when the same commands are issued.
- A squad given only an objective and a stance can complete a simple mission.
- In story mode, a faction does not learn of an event before a ship could have carried the news.
- The same seed and commands produce the same result on the same build.

---

## 9. Milestones [Proposed]

Finish and playtest each milestone before starting the next. Milestone 1 is an exception for now, as noted there.

### Milestone 0: Foundation
Build system, tests, fixed-step loop, command handling, seeded randomness and data loading. **Status:** complete.

**Done when:** a scripted scenario runs without graphics and repeats exactly from the same seed.

### Milestone 1: One fleet battle
Two or three ships per side, two ship classes, momentum, facing, power, shields, fighter swarms, one planet with distant moons and orbital movement, and basic enemy AI. Include a clear objective and a way to leave. Boarding is a placeholder: send a party, wait, and get a result based on odds. Use placeholder art.

**First scenario [Proposed]:** an enemy squadron guards a supply station in orbit. Take the station, hold it, then leave with at least one ship. Enemy reinforcements arrive after 15 minutes. Four more battles cover the other objective types, and an easier version of this one comes first in the list, with a single frigate on guard and a cruiser that returns after 12 minutes. Ships leave by crossing the boundary from section 6, shaped by the planet and its moons. Tolls and anomalous points wait for Milestone 5.

**The battle ends** when every player ship has left, been disabled or been destroyed. The battle score decides the result, so leaving without meeting the objective is not automatically a defeat.

**Tuning [Proposed]:** the station's guns are strong but short-ranged, so raiders do best by luring its guards out and then shelling it from beyond its reach. Absorbing damage drains power faster than a reactor under fire replaces it, so worn ships must rotate out. Automated battles compare these tactics with brute force.

**Added in three stages:** machinery that can fail and be repaired (complete), then crew, defenders and morale (complete), then surrender and mutiny (complete). Playtesting is all that is left.

**Playtesting is postponed [Decided]:** more of the game is built before the designer plays it. Until then, automated battles and screenshots check each stage, and every balance value stays provisional.

**Done when:** testers want to replay it, and winning takes positioning and rotation rather than just more firepower. If not, fix this before building anything else.

### Milestone 2: Campaign
The star map, the first three factions and their opinions, independent worlds, prisoners, reclaimed ships, the economy, persistent losses, travel time, information delay and the enemy plan. Boarding stays a placeholder. Simulate five battles on paper or in a spreadsheet before writing code. **Status:** the paper test is done, in `CAMPAIGN_PAPER.md`.

**Also added [Decided]:** survival and the level creator, both described in section 1.

The whole story in section 7 is playable, with plain text and placeholder art. **So far:** the campaign can be played from the main menu, from the first battle to the peace. Automatic players have balanced it, with the results in `CAMPAIGN_PAPER.md`. No person has played a whole campaign yet, so all balance stays provisional.

**Done when:** a player can recover from a defeat and can lose through costly victories.

### Milestone 3: Boarding sub-game
One ship interior of five to eight areas, two squad types, three objectives and the option choices. Squads appear as single tokens and can pursue an objective without detailed orders. Test it separately from the fleet battle.

**Done when:** a boarding takes three to five minutes, and testers choose different options in different situations.

### Milestone 4: Connect the layers
Boarding results affect the fleet battle, and ship damage affects interiors. Add the boarding sidebar, the compact fleet panel and switching between views.

**Done when:** taking an objective can visibly turn a losing battle.

### Milestone 5: Hazards, jumps and fighters
Clouds, debris, anomalous points, tolls, and separate interceptors and bombers.

**Done when:** players sometimes choose to pay a high toll, and can explain why.

### Milestone 6: Story
Characters, the remaining factions, finished writing and final art direction. The premise and the outline of the first campaign belong to Milestone 2.

### Milestone 7: Multiplayer
Scope this only after the single-player game is solid.

---

## 10. Not in scope for now

- Aliens
- Multiplayer or networking
- Ground battles on planets
- Detailed trade or city management
- Procedurally generated story
- Sound of any kind
- Final art before Milestone 1 is fun

---

## 11. Decisions needed

| Decision | Needed before |
|---|---|
| Whether the admiral has a rival. There is none for now | Milestone 6 |
| The remaining four factions, history and final aesthetic | Milestone 6 |

---

## 12. Instructions for Claude Code

- Read this document before planning a feature.
- Work only on the current milestone. Suggest later ideas, but do not build them.
- Ask before settling anything marked **[Open]** or changing anything marked **[Decided]**.
- Explain the reasoning behind significant technical choices, including the alternatives rejected.
- Write tests for simulation rules alongside the code.
- When debugging, reproduce the problem and identify the cause before changing code.
- Prefer small, reviewable changes.
- Update this document when a decision changes.

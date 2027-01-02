# The campaign on paper

A test of the campaign's economy, worked out before any code was written. The design document asks for this in Milestone 2. The rules it led to are in `GAME_DESIGN.md`, section 7. Every number is a starting value. The last section has measurements of the finished campaign.

**Result:** the rules can produce both outcomes the milestone needs. The player recovers from losing the flagship, and one costly victory leaves them worse off than before it.

## What battles cost today

Measured with the computer playing both sides at Normal, 30 battles each:

| Battle | Player's cruiser | Player's frigates |
|---|---|---|
| `supply_station` | 30 of 30 got home, with 98% hull on average | 60 of 60, with 88% |
| `scheduling_conflict` | 29 of 30, with 95% | 55 of 60, with 79% |
| `house_guests` | 25 of 30, with 70% | 22 of 60, with 61% |
| `stern_letter`, usually lost | 4 of 30, with 51% | 10 of 60, with 66% |

**What this means:** ships either come home nearly whole or are disabled. Wear alone would hardly matter between battles. The main cost is disabled ships, so much depends on who holds the field afterward and can recover them.

## Rules used

| Item | Value |
|---|---|
| Start | 100 Materiel, 20 Manpower, one system |
| Income of an ordinary system, per month | 12 Materiel and 0.5 Manpower, from 6 months after it joins |
| Lowest income, per month | 15 Materiel and 1 Manpower, before upkeep. Now 20 Materiel |
| Administration, per month | n × (n - 1) / 4 Materiel for n systems |
| Upkeep, per month | Heavy cruiser 6, light frigate 2.5 |
| Value | Heavy cruiser 365, light frigate 146, from the points rules |
| New light frigate | 150 Materiel, 8 Manpower |
| New heavy cruiser | Cannot be built |
| Full repair of a disabled ship | Half its value, and half its crew in Manpower. One Manpower is 1,000 people |
| Salvage from a wreck on a field you hold | A fifth of its value |

## Five battles

Percentages show the condition of each ship, where 0% is disabled. Months count from the defection.

| Month | What happens | Materiel | Manpower | Systems |
|---:|---|---:|---:|---:|
| 0 | Start: flagship and one frigate | 100 | 20 | 1 |
| 0 | **Battle 1, won.** The colony is safe. Its militia frigate is disabled, and an enemy frigate surrenders | 129 | 20 | 1 |
| 5 | All repaired except the prize, with the militia frigate at 91% | 3 | 15 | 1 |
| 5 | **Battle 2, won.** A depot is raided for 60 Materiel, and an independent world joins | 92 | 15 | 2 |
| 8 | All four ships are ready | 4 | 13 | 2 |
| 8 | **Battle 3, lost.** The flagship is taken and the prize destroyed. Two frigates escape at 40% and 60% | 4 | 13 | 2 |
| 20 | Twelve months of saving buy a new frigate | 16 | 14 | 2 |
| 23 | **Battle 4, won.** The flagship is retaken at 30%, and a colony is freed | 123 | 17 | 3 |
| 29 | The fleet is almost whole again | 30 | 8 | 3 |
| 29 | **Battle 5, won at a ruinous price.** Another system joins, but three of four ships are disabled, the flagship among them | 103 | 8 | 4 |
| 31 | Two frigates work again. The enemy strikes back, and two systems fall | 39 | 5 | 2 |

- **Recovery works.** The flagship is lost in month 8 and back in month 23.
- **A victory can be a loss.** Repairs after battle 5 cost 365 Materiel. With 103 in store, the rest takes more than 13 months to earn. After the counterstroke, the rest would take over 22 months.
- **The campaign AI has to strike back.** Otherwise, the player could wait out any loss.

## Fifteen battles in a row

A battle every two months, gaining one system for each clean win, or for every second ruinous one:

| After 30 months | Materiel | Manpower | Systems | Ships that work |
|---|---:|---:|---:|---|
| Every win clean | 164 | 20 | 16 | All 10 |
| Every win ruinous | 734 | 8 | 9 | 1 of 3 |

## Faults found and fixed

| Fault in the first version | Fix |
|---|---|
| Clean wins piled up 2,955 Materiel with nothing to spend it on | Administration costs, a delay before new systems pay, and garrisons that need ships |
| Manpower never ran short | Half the income, and twice the crew needed after a ship is disabled |

After ruinous wins, Manpower is what runs out while Materiel piles up. Prisoners, ransom and the richer Yellow systems are not included here, so this had to be measured again.

## Measured with the finished campaign

`run_campaign` plays whole campaigns with an automatic admiral, who knows only what the player would know. Each strategy played the same 40 campaigns, of up to 30 years, before and after the changes below. These were not the campaigns used to choose the values.

| Strategy | What it does | Peace, before | Peace, now | Lost, before | Lost, now | Years to the peace, now |
|---|---|---:|---:|---:|---:|---:|
| `careful` | Attacks with 1.2 times the enemy's strength, and repairs everything first | 35 | 35 | 1 | 0 | 13.9 |
| `bold` | Attacks with 0.8 times, and repairs only bad damage | 29 | 35 | 2 | 1 | 11.6 |
| `loner` | As careful, but never deals with independents or colonies | 19 | 23 | 0 | 2 | 20.2 |
| `reckless` | Always attacks, and never repairs | 0 | 0 | 0 | 2 | |

The years are the median. Every other campaign was still undecided after 30 years.

- **Much of the apparent imbalance came from a weak automatic player.** An earlier version rarely got past the second act. It overspent, forgot to scrap ships it could not pay for, and never went back for a lost shipyard.
- **Recovery works.** 27 of the 60 campaigns that lost a flagship were `careful`, `bold` or `loner`, and 13 of those won another key battle afterward.
- **Losing was possible, but rare.** Most players who did badly got stuck without being beaten. See "Hopeless campaigns".

| Fault found | Change |
|---|---|
| Three ships cost as much as one system pays, so the second act often began with years of waiting | The minimum income is 18 Materiel, not 15. At 22, all 32 careful and bold test campaigns reached the peace, almost without a setback |
| Nobody attacked a worn-out player during the acts against the Purples and the Yellows, so ruinous victories had no price | A faction at war also takes systems of the player that it has no claim to |
| An order that reached a fleet after its capture crashed the game | Such an order now fails |

**Catching couriers** came later, and did not make campaigns harder. Of 20 campaigns each, `careful` reached the peace in 17, `bold` in 16 and `loner` in 13, against 14, 17 and 9 without it. Differences this small are chance.

**Still open:** the second act remains the hardest, Manpower stops mattering later on, and a campaign takes 12 to 20 years on the map.

## After battles could end without a withdrawal

Measured again over 40 campaigns each, with seeds 1 to 40, once most battles could be ended on the spot. Winners now keep disabled ships that used to drift off or crash during the flight home, and captains no longer sail home with a damaged prize before taking an undefended system. Enemies gained more from this than the player, so the minimum income rose from 18 to 20 Materiel.

| Strategy | Peace, before | Peace, at 18 | Peace, at 20 | Lost, before | Lost, at 18 | Lost, at 20 |
|---|---:|---:|---:|---:|---:|---:|
| `careful` | 36 | 26 | 33 | 1 | 4 | 2 |
| `bold` | 28 | 28 | 40 | 2 | 9 | 0 |
| `loner` | | | 24 | | | 3 |
| `reckless` | | | 0 | | | 40 |

Seeds 1 to 40 were also used to choose the new income, so new campaigns may turn out slightly different.

Once enemies could also catch couriers, 30 campaigns each (seeds 1 to 30) gave 28 for `careful` and 30 for `bold`, with 1 and 0 lost.

## Hopeless campaigns

A player whose prospects stay below half of what the next key battle takes is told that defeat is inevitable. The warning must not be wrong, so it was measured with players who ignored it, in 40 campaigns each of `bold` and `loner`:

- **At half the strength,** 4 were warned, and 1 of those won a key battle again.
- **At 0.8 to 1 times the strength,** 7 or 8 of 48 were warned, and 2 or 3 of those won again. That is too often.

In 24 other campaigns for each of the four strategies, only `reckless` players were warned. All 24 fought on and lost, half of them within 1.1 years. Before this, such campaigns went on for decades.

Players who are stuck but nearly as strong as the enemy are not warned, because they could still win by attacking.

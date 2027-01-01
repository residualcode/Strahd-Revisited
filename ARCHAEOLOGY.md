# DOS archaeology · Why the sword misses

You find a Long Sword +2. You put away your old sword. You start missing more often. A run of bad luck would explain it. But what happens if you try every face of the die?

These notes give away a few mechanics of *Strahd’s Possession*. They come from controlled comparisons of item records and selected routines in one English CD edition with the native engine. The exact DOS patch level is uncertain. A surprising result can suggest a defect. It rarely tells us what the designer intended.

**Field notes** · [The sword](#a-plus-on-the-wrong-side) · [Arrows and the returning dagger](#an-arrow-a-dagger-and-six-missing-hit-points) · [Levelling up](#when-another-level-makes-you-worse) · [Traps](#the-corridor-that-fires-itself) · [The warning](#the-scream-comes-last) · [Spell differences](#two-differences-we-kept)

## How we checked

For the sword test we held the attacker, target and weapon damage steady, changed the enchantment and tried the same twenty die faces. For the trap test we fed known clock values to the original dispatcher and recorded which operations it requested. For the crypt encounter we controlled the random draw and followed the order of the saving throws and sound request.

Those are tests of individual routines with controlled inputs. A whole play session also depends on movement, random draws, sound channels and timing. Below, **Original** names a MistEngine setting. **DOS** describes the game we tested. Where they disagree, we say so.

## Reading the old character sheet

THAC0 means **To Hit Armour Class 0**. Start with that number and subtract the target’s Armour Class (AC) to find the required roll before adjustments. Lower is better for both numbers. A Fighter with THAC0 14 needs 10 against AC 4 and 16 against AC −2.

Prefer higher numbers? Subtract each value from 20. The same Fighter now has a +6 attack bonus. AC 4 becomes defence 16. A roll of 10 plus 6 meets 16, just as before. Enhanced can display either convention.

High Strength has two separate jobs. In the warrior comparison, plain 18 gave +1 to hit and +3 damage. Exceptional 18/00 gave +3 and +6. A base wound of four becomes seven or ten before defences. Temporary Strength above 18 also affects carrying capacity. MistEngine now uses the higher load bands, putting a load of 200 at Strength 20 in band two.

## A plus on the wrong side

With a fixed attacker and defender the tested DOS melee routine added positive enchantment to the **number to beat**. Changing just that field produced the same pattern as changing swords.

| Sword | Required roll | Successful faces out of 20 |
| --- | ---: | ---: |
| Plain | 8 | 13 |
| +1 | 9 | 12 |
| +2 | 10 | 11 |
| +3 | 11 | 10 |

This looks like a sign error. Original keeps it. Improved Magical Weapons moves the bonus to your side of the contest. That +2 sword now needs a 6. The damage check is separate. A weapon with its magic already in the wound roll gets no second helping.

## An arrow, a dagger and six missing hit points

**An arrow.** The bow has damage dice. The ordinary arrow has none. The tested contact routine consults the arrow and exits before rolling any damage. Even the magical arrows tested can lose their special effect this way. The first beta borrowed the bow’s die. Original now keeps the empty record. Improved Archery deliberately gives a bow shot one six-sided die plus the arrow’s magic.

**A returning dagger.** The old Dagger of Throwing +2 has two points in the die description and gets two more in the projectile calculation. One three-sided die plus two plus two gives **5–7 per contact**. Strength helps range. A creature in the way on both legs can suffer two hits. Nothing guarantees it will still be there.

**Six missing hit points.** In an early native replay, one target finished with 79 HP at one frame rate and 73 at another. A creature was due to move about 711 milliseconds into the sequence. The blade checked the square at 720. One long frame let the blade go first. MistEngine now orders these events by their deadlines and advances movement and doors to the moment of contact. This was an engine timing bug. The dagger kept its dice.

## When another level makes you worse

A Fighter 6 / Mage 6 has THAC0 14. Advance the Mage to seven and it can jump to 18. The highest level decides which class supplies the score, with the first listed class winning a tie. Improved Multiclass Progression chooses the best available score. Losing a level has another surprise. The old attack score can survive until the next qualifying XP award.

The tested saving throws use the **first** class even when a later class is stronger. Improved Multiclass Saving Throws can choose separately for status effects and damaging projectiles. Each test still uses a single die.

A Thief faces an even stranger curve. The tested lock check wants at least the Thief’s level plus three and rejects a natural 20. At six, rolls 9–19 work. At nine, only 12–19 work. By seventeen, nothing works. This looks inverted. Improved Lockpicking keeps the level-six odds and reverses the slope.

## The spell you can cast but cannot choose

A Fighter/Mage in plate managed to cast an already selected spell. Open the book in the same armour and the mage list can disappear. Selection and dispatch are different checks. MistEngine now checks armour when opening the list. Elves have exceptions for Elven Chain Mail and Ancient Elven Plate Mail. Half-Elves do not share these exceptions.

## A ward spent on the wrong enemy

A Skeleton cannot drain your level. Can it use up your Negative Plane Protection before a Wight reaches you?

In the DOS contact test, a miss left the ward intact. A qualifying undead hit spent it, even when the attacker had no drain to attempt. The ward requested a single retaliation of two six-sided dice. The blow could still hurt. If the Wight came second, the protection was already gone.

Original retains that risk. With Improved selected, the ward guards against repeated level loss for six game minutes. It still retaliates only once. The longer protection is a new rule for this player.

## The corridor that fires itself

We started by looking for a pressure plate. Then the next fireball came while the party stood still.

The DOS dispatcher also reads a clock. Set the last poll to zero and feed it tick 180. Nothing happens. Give it tick 181 and it advances. A strict **greater than** makes the difference. Five phases select overlapping groups of actions.

| Phase | Groups called in this phase |
| --- | --- |
| 1 | E |
| 2 | D, E |
| 3 | C, D, E |
| 4 | B, C, D, E |
| 5 | A, B, C, D, E |

The letters stand for groups, and a group can request more than one shot. Across ten maps, one cycle gave **112 launch requests from 29 timed sources**, 16 lightning and 13 fire. A request can fail if every flight slot is occupied. Even a successful shot can strike a creature before the party sees it.

One party damage check also hid a surprise. It rolls **one die and triples it**. A five gives 15 damage, or 7 after a successful save. Three separate dice could have produced 14 before the save. That single tripled die never will.

In the Lesser Catacombs, MistEngine now lets a shot leave its starting square in both profiles. Distant creatures can take the hit. The party gets neither the experience nor a victory announcement for a trap’s kill.

## The scream comes last

*Minor encounter spoilers for a crypt guardian.*

Listen for the scream and you may already be too late. In the tested DOS routine, visibility of the occupied square allows a check. Only 25 of 1,000 possible draws start the attack. No sound plays at that instant.

The visible windup lasts two creature updates, about **0.22 seconds** in the test. A hit can interrupt it. Turning away does not cancel it because the game never checks facing again before resolving the attack. Each living character rolls a saving throw. Only then does the game request the scream.

That order explains why the animation is the useful warning and why the sound can seem late. We shortened the native warning from eight updates to two to match the sequence.

## Who is out there?

**The hour at the door matters.** For 35 affected placements the old loader suppresses creatures on entry between 05:00 and 20:59. Arrive at 20:59 and wait a minute. You can have a quieter evening than someone who entered at 21:00. Rest and reload retain the entry decision. Re-entering samples the time again.

**Another kill can pay again.** The original can renew certain defeated creatures at another position and award experience for another defeat. Placement can fail. The next creature may be unreachable. MistEngine now follows this rule when a creature dies. Loading an old save leaves its dead records alone.

**Direction can decide the victim.** In trials with three or four members and two eligible front seats, an attack from one angle could repeatedly pick the first hero. Another angle favoured the second. Other directions allowed a roll between them. The two-founder case has its own handling. This choice happens before armour decides whether the attack connects.

## Two differences we kept

**Prayer.** The original set a timer, yet in a level-seven comparison the tested physical attacks and two kinds of saves showed no bonus. MistEngine deliberately grants one point in both profiles. Across twenty rolls that meant 11 hits against the original 10, 12 successful status saves against 11 and 9 projectile saves against 8. High-level Paladin duration can also be longer here. These tests leave other effects and timing paths open.

**Turn Undead.** Give both games the same effective level and the sampled outcomes agree. The catch comes earlier. One original lookup reverses the character position and class arguments, which can bring another character’s level into play. MistEngine uses the actual caster and subtracts two levels for a Paladin. Neither of these spell differences disappears in Classic.

[Choose your rules](GAMEPLAY-OPTIONS.md) · [Other limitations](KNOWN-ISSUES.md) · [Changes since Beta 1](CHANGELOG.md)

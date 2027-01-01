# MistEngine changelog

## v0.3.0-beta.2 · Kingdoms in the Mist

### Important notes before upgrading

**Keep your Beta 1 player and back up the entire 0.3 data folder before launch.** Bring the notebooks and settings too. New progress can be unreadable by the older game. [Upgrade and rollback instructions](UPGRADING.md)

[Combat](#combat) · [Magic](#magic) · [Companions](#companions) · [New classes](#character-classes) · [Presentation](#visual-presentation) · [Saves](#saving-and-loading) · [Limitations](#remaining-limitations)

### Highlights

- Deal two new Tarokka cards in [The Old Ways](THE-OLD-WAYS.md). Try a Bard’s song or fight in the shape of a wolf.
- Pick which quirks to keep. A magic sword can finally help your aim, or you can play with the old arithmetic. Try Improved Enemy Pursuit if running round a corner feels too safe.
- Return to the village for a word with the locals. Look up at the vaults and down at the worn mosaics.

Changes below are for Strahd’s Possession unless another adventure is named. The Old Ways includes the Enhanced changes.

### Gameplay compatibility corrections

- Restored 29 timed fire and lightning traps on ten maps. Standing still is enough to see the next volley.
- Nine one-shot floor triggers now stay spent across rest, travel and reload, even when a message cannot appear.
- Restored two cemetery inscriptions. You can read them again after dismissing nearby warnings.
- Resting outdoors advances the encounter roll even without a suitable attacker. The engine keeps its safer adjacent placement when rest is interrupted.
- A party falls when everyone is dead, absent, paralysed or haunted. One companion able to act can keep you in the game.
- Restored the animated defeat sequence and return to the opening. A fatal hit can lead straight to defeat before a scream plays.

### Optional Enhanced rules

Choose each rule separately in [Gameplay Options](GAMEPLAY-OPTIONS.md). Fresh settings keep Original or Caster Only. The two spell choices at the end also work in Classic.

- **Armour Class Display** can show rising AC and attack bonuses. Higher is better, with the same dice.
- **Magical Weapons** can make enchantment help melee accuracy and fill in missing damage bonuses.
- **Archery** can give bow shots a six-sided damage die and arrow magic, including restricted undead slaying.
- **Enemy Pursuit** lets suitable enemies take short detours, investigate a last sighting and react to attacks from out of sight.
- **Warrior Abilities** adds training for Fighters and Rangers with On. Revised admits more weapons, allows mixed Ranger pairs and improves the Paladin’s own contact poison save.
- **Multiclass Progression** can use the best class attack score even when another class has a higher level.
- **Multiclass Saving Throws** can take the best class separately for status effects and damaging projectiles.
- **Multiclass Equipment** opens up more chain and plate to eligible Fighter/Thieves.
- **Thief Abilities** adds a deliberate inspection of the floor ahead. Found traps stay armed.
- **Lockpicking** can improve with level. The change makes locks harder below level six and easier above it.
- **Companion Progression** gives eligible waiting companions future combat XP without reducing the active party’s share.
- **Improved Identify** can reach the entire active party and nested bags in a single cast.
- **Negative Plane Protection** can cover repeated level drains for six game minutes, with one retaliation per cast.

### Combat

- Corrected hand restrictions for slings. The Sling of Seeking keeps the ammunition when it cannot find a visible target.
- Returning weapons leave the hand in flight, can hit on the way back and can land on the ground if there is nowhere to stow them.
- Fixed a timing error that could change a return hit with frame rate. The game accounts for moving enemies, doors and party travel at impact.
- Separated the javelin’s physical and lightning effects and restored the short delay between them.
- Loose ammunition and oil can be thrown directly. A flask can ignite on contact or land intact.
- Original bow shots use the arrow’s damage record again. An ordinary arrow can hit for zero.
- In the Lesser Catacombs, timed and pressure-plate fireballs travel clear of their launch point in both profiles. Distant creatures can take damage. Trap kills award no party experience and show no defeat message.
- Classic now shows these fireballs in flight. Both profiles show them down long, unobstructed corridors.
- Existing saves reopen the path through a defeated Living Wall and the Paladin reward chamber after the handoff. Collected items stay collected.
- Mischa stays visible and selectable from every angle when waiting at the tavern.

### Character progression

- Temporary Strength above 18 now uses the appropriate carrying limits.
- After level drain, Original keeps the previous attack score until the character participates in an XP award. Changing equipment no longer refreshes it early.

### Equipment and inventory

- More documents and quest objects fit in a hand. Four fragments can be read repeatedly.
- Enhanced lets you drop a carried item on a clear floor in the adventure view. Watch where you click with a key on the cursor.

### Magic

- Scrolls now check the acting hand throughout casting. Equipping a two-handed weapon can prevent use even after selection.
- Conjured weapons can move displaced equipment into the pack or onto the ground. If safe placement fails, both spell and belongings stay intact.
- Opening the mage list now checks armour, including two Elven exceptions. A previously selected spell follows a separate rule.
- An Original Negative Plane Protection ward can be spent by an undead hit even if that enemy cannot drain levels.

### Enemy behaviour

- Restored the entry-hour check for 35 creature placements. Entering by daylight can leave a route quieter until your next visit.
- Certain defeated creatures can appear elsewhere and pay XP again. Loading an old save leaves dead records alone.
- A guardian now blocks the passage she guards. If an old save puts you inside her space you can back out.
- Restored a guardian’s wider visibility check and shorter warning. Turning away once the warning starts no longer cancels the attack.

### Companions

- Enhanced lets you renew a declined invitation and send another eligible companion to wait at the tavern with their possessions.
- A waiting companion can appear at the tavern and give different replies on later Enhanced visits.
- An optional companion event has a short new scene in Enhanced.
- Restored a temporary companion’s protection from certain melee wounds and secondary effects, even after party rearrangements.
- Fixed missed companion deaths during a world update. Later attacks and conversations no longer interrupt defeat.

### Character classes

- Choose The Old Ways in Setup for a separate experimental campaign. Human and Half-Elf can select either new founder from the upper Tarokka spread.
- Play a Bard with lore and Steady Verse or a Druid with nature prayers and three animal forms. Saves retain transformations, spent uses and Bard recovery.

### Village dialogue

- Talk to residents inside their homes for new conversations. Returning companions can have something to say when you meet again.
- In Enhanced, face a nearby walker and press **E**. Ten villagers share 130 short remarks.

### Architecture and visual details

- **The Burgomaster’s mansion.** A stepped red-brick gable rises above the perimeter wall. Look for a small blue shield above the handles at each entrance. Inside, an armoured figure fills a stained-glass window. A mounted knight stretches across two wall panels in mosaic. Try the window at noon and again after dark.
- **The Old Church.** Follow the vaulted approach on the first lower level to a carved frieze and an empty chair. Twelve candles have gone out. A thirteenth still burns to the right. The gallery is scenery, so you can walk past without missing a switch.
- **The Lesser Catacombs.** Two cracked sentries and the remains of a rider emerge from the rock. Parts of their surfaces have fallen away to reveal the older stone beneath. In Enhanced, use Refined scenery and Full interior detail to see the new work.

These changes appear in Enhanced.

- Fixed disappearing walls when looking up or down around the cemetery and church. Closed gaps between church roofs.
- Added roofs to three cemetery structures and corrected seven roof outlines.
- Corrected ceiling height in tall interiors so the stonework no longer races past as you walk.

### Visual presentation

- Restored the crow’s full animation in Classic. With refined scenery and subtle motion, Enhanced can show a continuous departure.
- Smoothed bat and rat movement between steps in Enhanced while retaining their travel checks.
- Enhanced daylight rain is easier to see.
- Added adjustable Enhanced lighting for spells in flight and on impact. Turning it off leaves the spell artwork in place.
- Enhanced can add a faint blue glow around Wights and Spectres. Detection effects take priority.

### Sound

- The player packages include both the woodland rain and midnight bell effects. Keep both files with the player when extracting it.
- Corrected how bat and rat calls compete with simultaneous sound effects.
- Restored two environmental music cues and corrected the outgoing fade. Movement and combat wait for the change, including when a cue restarts.

### Performance

- The Enhanced outdoor renderer shares more work across CPU cores and skips redundant sky calculations. Some busy views drew faster in controlled tests. Occasional village stalls remain under investigation.

### Interface

- The map keeps the party’s coordinates visible while you pan, so you can record a location without losing your bearings.
- Enhanced groups thirteen Gameplay Options under Combat, Characters and Adventuring. Read help for each value at the title or during play.
- The Enhanced combat log distinguishes misses, resistance, immunity, saves, drain, return hits and actual health lost. Detailed entries keep the roll and class used at the time.
- Enhanced maps mark explored entrances, stairs and exits. Destination details depend on explored landings.

### Saving and loading

- Saves can preserve a timed ward or attack score after drain. Beta 1 rejects formats 20 and 21 and can reject newer settings. Keep all notebook generations with their matching slots.

### Stone Prophet

- Fixed starting another session after character creation or Quick Start. Quit fully before switching games.
- A missed advancement can catch up on the next qualifying positive award. Loading alone grants no level.

### Menzoberranzan

The adventure remains experimental. The window title carries the new version. Its game-specific rules are unchanged from Beta 1. Changes to the shared player can still affect it.

### Platform and packaging changes

One application still runs all three adventures. Setup adds a separate experimental Strahd choice. Beta 2 uses separate working folders under the existing data root. See [installation](INSTALL.md) and [building from source](BUILDING.md).

### DOS archaeology

- Added [a guide to the original calculations](ARCHAEOLOGY.md). Compare twenty attacks with and without a magical bonus, see why a Thief can get worse at picking locks, and follow a returning dagger on both legs of its flight.
- Documented when a ward is spent, how a five-phase trap cycle works and why the warning sound in a crypt can follow the saving throws. The guide separates the observed DOS rules from optional changes and remaining engine differences.

### Remaining limitations

Prayer and Turn Undead still differ from the tested DOS game. Assisted campaigns leave many founder pairings unproven. Native Windows qualification and hands-on Mac checks are pending. Read the [known issues](KNOWN-ISSUES.md) and the [story behind the combat rules](ARCHAEOLOGY.md).

[Release notes](RELEASE-NOTES.md) · [Known issues](KNOWN-ISSUES.md)

## v0.3.0-beta.1 · The Land Is Watching

- Revisited Classic skies, inventory, dialogue, spell preparation and hit feedback.
- Added Enhanced observation, finer switch targeting, a personal journal and longer map annotations. Revised outdoor lighting, weather and architecture.
- See [the Beta 1 notes](https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.3.0-beta.1) before opening an existing save.

## v0.3.0-alpha · The Three Adventures

- **One application for three games.** Setup selects Strahd’s Possession, Stone Prophet or Menzoberranzan, checks the original files and keeps separate settings and saves for each adventure.
- **Strahd’s Possession.** Quick Start and custom parties reached the credits in Classic and Enhanced. The optimized renderer retains a software fallback.
- **Presentation.** Wildlife uses the available animation frames. Multipart furniture now shares a consistent viewing direction. Enhanced dialogue uses a clearer serif font. Classic keeps its original lettering.
- **Floor items.** Loose items in Svalich Woods and the room below the hatch can be collected again. Pickup distance, collision and quest requirements are unchanged.
- **Experimental adventures.** Stone Prophet includes both endings, verified with test fixtures. Menzoberranzan has reached both ending films in native testing. See [remaining limitations](KNOWN-ISSUES.md) before starting either campaign.

## v0.2.1-alpha · The Ravenloft Experience

Changes since [The Complete Adventure](https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.2.0-alpha)

- **Atmosphere.** Restored opening messages and added optional Enhanced CRT presets, vignette, local lights, mist and volumetric effects. Reused sprite sorting storage between frames.
- **The journey.** Restored opening portraits and the walk into the mists. Revised load penalties and melee bonuses. Improved Identify works across the caster’s items and Heal restores health to living targets. Several side areas now respond to keys, switches, pressure plates and stairs. Added feedback for locks and switches.
- **Sound.** Revised score changes around combat, tempo and overlapping notes. Added area ambience, nearby creature calls, dialogue speech from CD data, scripted cues and distinct ending music. Enhanced can pan selected effects.
- **Dialogue.** Added optional spacing and larger dialogue text with matching page breaks and click targets. Removed the experimental raised lettering. Its old preference has no effect.
- **Crossing the mist.** Kept the Enhanced HUD visible and restored captured aim after the reply sequence. Added two opt-in experiments for the opening assassin and outdoor skies.
- **Ending credits.** Audio now refills between credit frames to prevent regular gaps in the closing cue.

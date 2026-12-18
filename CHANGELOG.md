# MistEngine changelog

[Downloads and release notes](RELEASE-NOTES.md) · [Compatibility](COMPATIBILITY.md)

## v0.3.0-alpha · The Three Adventures

- **One application for three games.** Setup selects Strahd’s Possession, Stone Prophet or Menzoberranzan, checks the original files and keeps separate settings and saves for each adventure.
- **Strahd’s Possession.** Quick Start and custom parties reached the credits in Classic and Enhanced. The optimized renderer retains a software fallback.
- **Presentation.** Wildlife uses the available animation frames. Multipart furniture now shares a consistent viewing direction. Enhanced dialogue uses a clearer serif font. Classic keeps its original lettering.
- **Floor items.** Loose items in Svalich Woods and the room below the hatch can be collected again. Pickup distance, collision and quest requirements are unchanged.
- **Experimental adventures.** Stone Prophet includes both endings, verified with test fixtures. Menzoberranzan has reached both ending films in native testing. See [remaining limitations](COMPATIBILITY.md) before starting either campaign.

## v0.2.1-alpha · The Ravenloft Experience

Changes since [The Complete Adventure](https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.2.0-alpha)

- **M003 · Atmosphere.** Restored opening messages and added optional Enhanced CRT presets, vignette, local lights, mist and volumetric effects. Reused sprite sorting storage between frames.
- **M004 · The journey.** Restored opening portraits and the walk into the mists. Revised load penalties and melee bonuses. Improved Identify works across the caster’s items and Heal restores health to living targets. Several side areas now respond to keys, switches, pressure plates and stairs. Added feedback for locks and switches.
- **M005 · Sound.** Revised score changes around combat, tempo and overlapping notes. Added area ambience, nearby creature calls, dialogue speech from CD data, scripted cues and distinct ending music. Enhanced can pan selected effects.
- **M005B · Dialogue.** Added optional spacing and larger dialogue text with matching page breaks and click targets. Removed the experimental raised lettering. Its old preference has no effect.
- **M005C · Crossing the mist.** Kept the Enhanced HUD visible and restored captured aim after the reply sequence. Added two opt-in experiments for the opening assassin and outdoor skies.
- **Ending credits.** Audio now refills between credit frames to prevent regular gaps in the closing cue.

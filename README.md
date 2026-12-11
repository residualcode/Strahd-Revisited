# Strahd Revisited (MistEngine)

**A native engine reimplementation of Ravenloft: Strahd's Possession (1994).**

Strahd Revisited is an unofficial fan project dedicated to bringing SSI's classic first-person AD&D role-playing game to modern systems while preserving the atmosphere and mechanics of the original adventure.

MistEngine is the name of the native engine powering Strahd Revisited. The project aims to offer both a faithful Classic experience and an optional Enhanced experience with modern controls and presentation. It runs native C code using SDL3 and reads the player's own original game data at runtime, without requiring DOS emulation.

> **Development status: early alpha.** Working builds are being tested privately. The full campaign is not yet playable, and public source code and downloads are not available at this stage.

## Current progress

The native campaign supports the opening encounter, Svalich Woods, Old Svalich Road, the brigand surrender branches, the hidden camp and the journey to Barovia. Town quest interactions and later campaign progression are still under development.

| Feature | Status |
| --- | --- |
| Original maps, textures and sprites | Native decoding and rendering |
| Classic interface and controls | Implemented; fidelity work ongoing |
| Enhanced movement and mouselook | Implemented |
| Character creation, inventory and equipment | Supported subset |
| Melee combat and character advancement | Supported subset |
| Spell preparation and casting | Initial four spells supported |
| Native save and load | Implemented |
| Original introduction and title menu | Implemented |
| Sampled effects and AdLib music | Implemented |
| Roland MT-32 / CM-32L music | Optional, with external library and user-supplied ROMs |
| Complete campaign | In development |

## Two ways to experience Ravenloft

- **Classic:** original-style 4:3 presentation, clickable interface, mouse-driven travel and tile-based or continuous movement.
- **Enhanced:** modern first-person mouselook, WASD movement and crosshair-based interaction.

Both profiles use the same underlying campaign, gameplay state and native save format. Players can switch between them during an adventure.

## Platforms

| Platform | Status |
| --- | --- |
| Windows x64 | Working private alpha; automated package verification passed |
| macOS (Apple Silicon) | Working private alpha; current bundled build requires macOS 27 |
| Linux | Planned; not yet validated |
| Steam Deck | Planned; not yet validated |

## Engineering approach

The project combines original resource-format analysis, behavioral reverse engineering and a portable C99/SDL3 implementation. DOS execution and executable analysis serve as research references, not runtime dependencies.

Automated checks cover resource decoding, gameplay state, deterministic campaign replays, save/load behavior and release packaging. Fidelity to the original remains an ongoing goal, rather than a claim of complete compatibility.

## Inspiration

The name Strahd Revisited is a deliberate nod to [Underworld Revisited](https://github.com/PQMarine/UnderworldRevisited) by @PQMarine, a project that inspired this effort to bring another pioneering first-person CRPG to modern systems while respecting its original gameplay.

MistEngine is a separate C99/SDL3 implementation, not a fork of Underworld Revisited.

## Roadmap

- [x] Decode original game resources and render the world natively.
- [x] Implement the opening campaign route through arrival in Barovia.
- [x] Add Classic and Enhanced experience profiles.
- [x] Implement native saves, introductory cinematics and title menu.
- [x] Build working macOS and Windows alphas.
- [x] Automate Windows package verification.
- [ ] Continue playtesting and address fidelity and usability issues.
- [ ] Complete source-provenance and licensing review for public release.
- [ ] Publish the first public alpha and build documentation.
- [ ] Implement Barovia's town quest interactions and subsequent campaign areas.
- [ ] Expand combat, magic and audio compatibility.
- [ ] Validate Linux and Steam Deck support.
- [ ] Support the complete original campaign.

## Original game data

Strahd Revisited is an engine project, not a distribution of the original game. A legally obtained copy of Ravenloft: Strahd's Possession is required. Original game assets, executables and Roland ROMs are not provided here and will not be bundled with public engine releases.

## Feedback

Reports about original-game behavior, compatibility, controls and reproducible bugs are welcome. Please do not attach copyrighted game files, ROM images or personal save data to public issues. Technical documentation and contribution guidance will be added as the public release takes shape.

## Licensing and affiliation

This is an unofficial, independently developed fan project. It is not affiliated with or endorsed by the original developers, publishers or current rights holders. All original game content, names and trademarks belong to their respective owners.

Engine source and binaries are pending publication review. Project licensing will be announced with the public source release; no license to the unpublished engine is granted by this announcement.

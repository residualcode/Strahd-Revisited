# MistEngine · Kingdoms in the Mist

[**Download Beta 2**](https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.3.0-beta.2) · [Install](INSTALL.md) · [Full changelog](CHANGELOG.md) · [DOS archaeology](#dos-archaeology) · [Films and screenshots](#the-land-is-watching)

You can walk back into Barovia with the party you saved in Beta 1. Or you can turn over two new cards.

<p align="center">
  <a href="docs/media/beta2/cards.png">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/media/beta2/cards.png">
      <img src="docs/media/beta2/cards.gif" width="720" alt="The Bard and Druid cards rise in turn against a moonlit skyline. Choose 7 for Bard or 8 for Druid.">
    </picture>
  </a>
</p>

*The Old Ways · Two new class cards from MistEngine, animated for this guide.* [Still image](docs/media/beta2/cards.png)

MistEngine plays **Ravenloft: Strahd’s Possession**, **Stone Prophet** and **Menzoberranzan** natively. Bring your own supported DOS installation. This unofficial fan project includes no commercial game data or Roland ROMs.

## Downloads

**Upgrading from Beta 1?** Close the game and [back up the entire 0.3 folder](UPGRADING.md) before launching. Keep the older player. It may reject new saves or settings.

| Beta 2 | What to expect |
| --- | --- |
| [**macOS · Apple silicon**](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.2/MistEngine-v0.3.0-beta.2-macos-arm64.zip) | macOS 27.2 or newer. Ad hoc signed, without notarization. Hands-on launch and device testing remain open. |
| [**Windows · x64**](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.2/MistEngine-v0.3.0-beta.2-windows-x64.zip) | **Experimental cross-build.** Native verification of this package, including migration and rollback, is pending. |
| [Source archive](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.2/MistEngine-v0.3.0-beta.2-source.zip) | [Build instructions](BUILDING.md) and [third-party notices](THIRD-PARTY-NOTICES.md) |

[SHA-256 checksums](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.2/SHA256SUMS.txt) · [Release notes](RELEASE-NOTES.md) · [Known issues](KNOWN-ISSUES.md)

## Two new founders

In Setup choose **Strahd’s Possession → The Old Ways**. Pick **Create Characters → Foresee**, then Human or Half-Elf. Turn to the last class page. The two new cards are on the upper row.

| Card | Try this |
| --- | --- |
| **7 · Bard** | Give the Bard an unidentified weapon in the right hand and press **N**. Before a dangerous fight, **Y** starts Steady Verse to help the party resist paralysis. |
| **8 · Druid** | Reach level seven, then press **H** to take the shape of a Wolf, Raven or Adder. Change back before you need to cast a healing spell. |

[The Old Ways](THE-OLD-WAYS.md) is experimental and uses separate saves. Select it again in Setup to return to that party.

## DOS archaeology

Why does a **Long Sword +2** miss more often than a plain sword? In the DOS melee routine we tested, the enchantment raises the number you have to roll. We tried every face of the die against the same target.

<p align="center">
  <a href="docs/media/beta2/sword.png">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/media/beta2/sword.png">
      <img src="docs/media/beta2/sword.gif" width="720" alt="In the same fight a plain sword hits on 8 or better. A +2 needs 10 in the DOS test and 6 with Improved Magical Weapons.">
    </picture>
  </a>
</p>

*Each square is one possible roll. The marker shows the lowest hit. In this example the plain sword hits 13 times out of 20, the enchanted sword 11, and the same enchanted sword with Improved Magical Weapons 15.* [Still image](docs/media/beta2/sword.png)

The sword was only the beginning. [Read the field notes](ARCHAEOLOGY.md) on arrows with no damage die, the Thief who gets worse at picking locks, the crypt warning that comes too late and a corridor that shoots while you stand still.

## A walk through Barovia

The **Burgomaster’s mansion** has a new silhouette. Find the stepped gable from the street, then go inside and watch the stained glass change with the light. Beneath the **Old Church**, follow the vaults to the one candle still burning.

[Architecture and visual details](CHANGELOG.md#architecture-and-visual-details) · [Screenshots](#screenshots)

## Back with your old party

- **Take a walk through the village.** Face a passer-by and press **E** in Enhanced. Ten villagers have 130 short remarks between them. Visit a house or check who’s waiting at the tavern.
- **Look twice at a fight.** Press **L** in Enhanced to see why an attack missed, what the target resisted or how much health the hit actually cost. Pick individual rules in [Gameplay Options](GAMEPLAY-OPTIONS.md).
- **Resume the Paladin quest.** If the Living Wall is already dead, return to its passage. The reward chamber also recognizes a completed handoff. Keep your save.

## Choose an adventure

| Game | Development status |
| --- | --- |
| Ravenloft: Strahd’s Possession | Primary development and human playtesting target. Selected assisted campaigns have reached the credits. |
| Ravenloft: Stone Prophet | Experimental. Both endings have controlled test coverage. A normal campaign victory remains unverified. |
| Menzoberranzan | Experimental. Native play has reached both ending films. Timing, spells and companions still need comparison. |

## First trip to Barovia

Extract the entire player archive into a fresh folder. Open **MistEngine.app** on Mac or **Play.cmd** on Windows. In Setup select Strahd’s Possession. Pick an experience.

- **Classic** keeps the original-style 4:3 view and established rules. Some DOS differences remain.
- **Enhanced** adds widescreen, mouse look, clearer dialogue and [thirteen gameplay choices](GAMEPLAY-OPTIONS.md). Try improved pursuit, change which multiclass score counts, or give a waiting companion a share of future XP.
- **The Old Ways — Experimental** adds [Bard and Druid](THE-OLD-WAYS.md) to Enhanced character creation. Select it each session to return to its separate campaigns and settings.

Browse to your installed DOS game and choose **Check Files**. Leave **AdLib** selected for music. The optional [Roland setup](INSTALL.md#optional-roland-music) requires a compatible Munt library and your own matching ROMs. Click **Save and Play**. Try **Quick Start** for the supplied party or **Create Characters** to choose your founders.

## At the controls

Move with **W / S** and strafe with **A / D**. Use **E** at a nearby door, **I** for inventory, **B** for the spellbook and **M** for the map. In Enhanced, **Tab** switches aim and pointer, **J** opens the journal and **L** shows the combat log. **F5 / F9** open Strahd save and load slots. [Controls, spells and picking up items](INSTALL.md#strahd-controls)

## Where progress lives

- macOS uses `~/Library/Application Support/MistEngine/0.3/Beta2`.
- Windows uses `%APPDATA%\MistEngine\0.3\Beta2`.

Classic and Enhanced share `strahd`. The Old Ways uses `old-ways`. The other games use `stone` and `men`. Each has its own `Saves` and `Settings`. Keep every notebook generation beside its matching save. [Backup and recovery](UPGRADING.md)

## Films and screenshots from earlier builds

## The Land Is Watching

Follow the sign past the wet cobbles to the warmth of the tavern. Look back across the rooftops as the storm breaks.

**Lightning warning.** The preview flashes once per loop. [Still image](docs/media/forum/barovia-storm.png) · [Skip to gameplay](#first-trip-to-barovia)

<p align="center">
  <a href="https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-The-Land-Is-Watching.mp4">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/media/forum/barovia-storm.png">
      <img src="docs/media/forum/barovia-storm.gif" width="640" alt="Rain falls on Barovia’s rooftops as lightning lights up Castle Ravenloft. Download the trailer.">
    </picture>
  </a>
</p>

[Download the MistEngine trailer · MP4 · 1:34](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-The-Land-Is-Watching.mp4) · [Film checksums](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-SHA256SUMS.txt)

The trailer and documentary contain lightning and thunder. Film links download video and may open a player in some browsers. The sound is original ambience, without dialogue or music.

<p align="center">
  <a href="docs/media/forum/dungeon-torchlight.png">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/media/forum/dungeon-torchlight.png">
      <img src="docs/media/forum/dungeon-torchlight.gif" width="720" alt="Two torches light the stone passage. The party portraits and movement pad sit below the view.">
    </picture>
  </a>
</p>

*Back underground, with the original party portraits and a little more light.* [Still image](docs/media/forum/dungeon-torchlight.png)

### Original DOS · Classic · Enhanced

[![A standing stone in the western woods in Classic. Download the three-way comparison.](docs/media/thumbnails/comparison.webp)](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-DOS-Classic-Enhanced.mp4)

[Download the comparison · silent MP4 · 0:39](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-DOS-Classic-Enhanced.mp4)

Svalich Woods, the western woods, the lower halls, the cemetery and Barovia, in that order. Each location starts with the original DOS program in DOSBox, then shows Classic and Enhanced from a development build. Position and direction match. The wider field of view, cursor and party state can differ. The brief damage indicator in the lower halls is part of the DOS capture.

## Beyond the village

The road through Svalich Woods is still where you remember it. There are considerably more trees in the way now. Under **Setup → Graphics** you can adjust the woodland scenery, lighting, mist and weather.

<p align="center">
  <a href="docs/media/forum/svalich-woods.png">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/media/forum/svalich-woods.png">
      <img src="docs/media/forum/svalich-woods.gif" width="720" alt="Mist drifts between the trees above a carpet of fallen leaves in Svalich Woods.">
    </picture>
  </a>
</p>

[Still image of Svalich Woods](docs/media/forum/svalich-woods.png)

## The Old Church

The Old Church has had a little work done since 1994.

<p align="center">
  <a href="docs/media/forum/old-church.png">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/media/forum/old-church.png">
      <img src="docs/media/forum/old-church.gif" width="720" alt="The steep tiled roof and pointed windows of the Old Church above the mist.">
    </picture>
  </a>
</p>

[Still image of the Old Church](docs/media/forum/old-church.png)

## Screenshots

<details>
<summary>Eight beta views · select a picture for the full frame</summary>

<a href="docs/media/screenshots/rain.png"><img src="docs/media/thumbnails/rain.webp" width="360" alt="Puddles between the cobbles in Barovia"></a>
<a href="docs/media/screenshots/castle.png"><img src="docs/media/thumbnails/castle.webp" width="360" alt="Lightning over Castle Ravenloft beyond the roofs"></a>
<a href="docs/media/screenshots/svalich.png"><img src="docs/media/thumbnails/svalich.webp" width="360" alt="A path through the trees in Svalich Woods"></a>
<a href="docs/media/screenshots/tavern.png"><img src="docs/media/thumbnails/tavern.webp" width="360" alt="A long table in the warm light of the tavern"></a>
<a href="docs/media/screenshots/stone.png"><img src="docs/media/thumbnails/stone.webp" width="360" alt="The Old Church in daylight"></a>
<a href="docs/media/screenshots/dungeon.png"><img src="docs/media/thumbnails/dungeon.webp" width="360" alt="Stone walls and a torch below ground"></a>
<a href="docs/media/screenshots/classic.png"><img src="docs/media/thumbnails/classic.webp" width="360" alt="The sign for Barovia and the Classic party interface"></a>
<a href="docs/media/screenshots/equipment.png"><img src="docs/media/thumbnails/equipment.webp" width="360" alt="Equipment and character details in Enhanced"></a>

Captured with the beta engine using a stock party and staged viewpoints. Classic is shown at 4:3. The other seven views use Enhanced with Refined scenery.

</details>

<details>
<summary>Earlier screenshots and the Svalich Woods settings</summary>

[The woods in v0.3.0-alpha](https://github.com/residualcode/Strahd-Revisited/blob/3bee3e4a4584514f79ef25a4645b137abb9f87da/docs/images/screenshots/v0.3.0-alpha/svalich-woods.png) used Arcade CRT, deep vignette, high dynamic lighting, high atmospheric fog, high volumetric light and fog, voxel models and enhanced sky. The capture precedes display scaling. GPU display was checked separately on macOS. [Browse the alpha gallery for all three games](https://github.com/residualcode/Strahd-Revisited/tree/3bee3e4a4584514f79ef25a4645b137abb9f87da/docs/images/screenshots/v0.3.0-alpha).

</details>

## Thirty-Two Years in the Mists

The moment we kept coming back to was the return of two faces in the lower left. We’d been looking at a door, a torch and a stone ceiling. With the party portraits back, it felt like our adventure again.

[![Thirty-Two Years in the Mists. Download the documentary.](docs/media/thumbnails/mists.webp)](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-Thirty-Two-Years-in-the-Mists.mp4)

[Download the documentary · MP4 · 1:29](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-Thirty-Two-Years-in-the-Mists.mp4) · **The Evolution of Barovia** · [Download silent MP4](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-Evolution-of-Barovia.mp4) or [Download MP4 with wind and rain](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-beta.1/Film-Barovia-Rain.mp4) · 0:25 each

<details>
<summary>From the 1994 DOS game to the 2026 engine · twelve frames</summary>

[![Barovia in DOS, an early door, the restored ceiling and party, firelight, village roofs, The Old Church and the beta skyline](docs/media/history/barovia.webp)](docs/media/history/barovia.webp)

[Read the twelve descriptions and capture notes](docs/media/HISTORY.md)

</details>

*With gratitude to the people who first brought Barovia to our screens.*

## Reporting problems

In the project issue tracker, include the version, game and edition, operating system, experience, relevant rules and the shortest repeatable steps. Tell us what happened and what you expected. For a stall, mention the location and graphics settings. Leave out personal details, file paths, saves, notebooks, game files and ROMs.

## Credits and license

Thank you to DreamForge Intertainment’s developers, artists and composers, to original publisher Strategic Simulations, Inc., and to everyone who tested a party or reported a discrepancy. MistEngine development and documentation use AI assistance. Some environmental sound effects were generated using OpenAI Sound and edited for MistEngine.

The [MIT license](LICENSE) covers authorized engine contributions. See the [third-party notices](THIRD-PARTY-NOTICES.md) for SDL3, emu8950, emuadpcm, Noto Serif and the optional Munt interface. Original games, art, sound and trademarks belong to their respective owners. Game files, disc images and Roland ROMs are excluded.

These images and films are unofficial Fan Content under the Wizards Fan Content Policy. Wizards of the Coast has neither approved nor endorsed them. Portions belong to Wizards of the Coast LLC. © Wizards of the Coast LLC. [Fan Content Policy](https://company.wizards.com/en/legal/fancontentpolicy)

<p align="center">
  <img src="docs/images/mistengine.png" width="220" alt="MistEngine emblem: bats crossing a golden moon above misty pine trees">
</p>

<h1 align="center">Strahd Revisited · MistEngine</h1>

<p align="center"><strong>v0.2.1-alpha · The Ravenloft Experience</strong></p>

<p align="center">
  <a href="#downloads">Downloads</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.2.1-alpha">Release notes</a> ·
  <a href="#start-here">First launch</a> ·
  <a href="COMPATIBILITY.md">Compatibility</a> ·
  <a href="LICENSE">MIT license</a>
</p>

---

MistEngine is an unofficial native C/SDL3 engine for *Ravenloft: Strahd's Possession* (1994). Create two heroes, recruit companions and follow the campaign through the final confrontation with Strahd and the ending credits. Choose **Classic** for the original-style interface or **Enhanced** for widescreen play and mouselook.

> **Bring your own game files.** You need a [supported DOS installation and original CD resources](native/BUILDING.md#original-game-files). No original game files or Roland ROMs are included. MistEngine reads the data directly without running the DOS program.

## Downloads

| v0.2.1-alpha prerelease | Download | Verify | After extraction |
| --- | --- | --- | --- |
| macOS 27.0+ · Apple Silicon | [ARM64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-macos-arm64.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-macos-arm64.zip.sha256) | Open `MistEngine.app` |
| Windows · 64-bit | [x64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-windows-x64.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-windows-x64.zip.sha256) | Run `Play.cmd` |
| Source for both builds | [Source ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-source.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-source.zip.sha256) | [Build from source](native/BUILDING.md) |

**Building from source?** Use the verified Source ZIP or the [matching release tag](https://github.com/residualcode/Strahd-Revisited/tree/v0.2.1-alpha). Download links are for the planned prerelease and will work once it is published.

## What’s new in The Ravenloft Experience

The party now sees the pursuit and the crossing into the Woods. Enhanced keeps its HUD through the mist and restores mouse look if it was captured. Listen for nearby creatures and changes in the score as combat approaches. The update also revisits equipment, spells, locks and pressure plates. See the [changelog](CHANGELOG.md) and [release notes](RELEASE-NOTES.md).

**This is an alpha.** Both profiles share six native save slots. Back up saves and settings before upgrading and rotate slots as you play. Tested paths cover both final decisions in both profiles. Other routes can still fail. [Compatibility and known issues](COMPATIBILITY.md)

## Optional presentation settings

In Enhanced, press Escape and choose Options → Experimental Graphics. Turn on the master switch, then choose a CRT preset and vignette, local lighting, outdoor fog or volumetric effects. **Voxel models** changes the living opening assassin. **Outdoor sky → Enhanced** adds a day and night panorama. Both are experimental. All effects start off. Switch the master off to keep your selections inactive or use Reset Graphics to clear them. Choose Save Defaults to remember the changes. Classic bypasses these effects.

For one launch, use `--dialogue-style spaced` for more line spacing or `--dialogue-style clear` for larger Enhanced dialogue. The default is `original`. Try `--spatial-effects 65` for experimental directional door and creature sounds in Enhanced. Width ranges from 0 (default, off) to 100. These command-line choices are separate from Save Defaults.

## Screenshots

Follow the party from Svalich Woods into Barovia and beyond. Select any image to open the full 1920 × 1200 capture.

<table>
  <tr>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/classic.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/classic.png" alt="Autumn trees under an amber sky above the original movement arrows and two party portraits."></a><br><strong>Svalich Woods · Classic</strong></td>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/vestibule.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/vestibule.png" alt="Gold designs line a blue stone passage in widescreen, with three portraits in the party bar."></a><br><strong>Beyond the threshold · Enhanced</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/title.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/title.png" alt="Create Characters is highlighted beneath the Ravenloft logo and a moonlit Strahd."></a><br><strong>Title screen</strong></td>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/vistani-cards.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/vistani-cards.png" alt="A fortune teller deals a second card while a cat watches from the edge of the table."></a><br><strong>The Vistani reading</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/dialogue.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/dialogue.png" alt="A Vistani traveller points the party north in the illustrated dialogue panel."></a><br><strong>Directions to Barovia</strong></td>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/barovia.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/barovia.png" alt="A sign hangs by the road between trees and timbered houses, with mountains in the distance."></a><br><strong>Exploring Barovia</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/mirror.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/mirror.png" alt="A dark oval mirror in a gold frame stands against a stone wall."></a><br><strong>The cracked mirror</strong></td>
    <td align="center" width="50%"><a href="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/crypt.png"><img src="https://raw.githubusercontent.com/residualcode/Strahd-Revisited/68b2545a0b71f7a01e371d3addf48a471c5a7817/docs/images/screenshots/crypt.png" alt="A red chair and a wooden door stand beyond a row of torches in a stone chamber."></a><br><strong>By torchlight</strong></td>
  </tr>
</table>

*Captured in MistEngine v0.2.0-alpha with a separately installed copy of Ravenloft: Strahd’s Possession. The original game artwork belongs to its respective owners.*

## Start here

1. Compare the ZIP’s SHA-256 with the matching checksum above. Extract the entire archive into a writable folder and launch the app or script listed in the table. On Windows, keep `SDL3.dll` beside the executable. On macOS, the app is ad hoc signed and unnotarized, so macOS may block it.
2. Browse to the installed DOS folder or paste its path. Look for `COLORS`, `INIT`, `LEVELS.DAT` and `RES0`. Use Advanced Options only if the DOS program files live separately. [Required files and fingerprints](native/BUILDING.md#original-game-files)
3. Choose **Check Files**. Check the Quick Start and CD indicators. Choose **AdLib** to use the original instruments without additional software. Select a profile and continue. The next launch should remember the installation.
4. Skip the introduction with Escape if desired. Choose **Quick Start** for the original party, create a party, or load a native save. Use the arrow keys and Enter or click.
5. Pause before leaving. Choose Save Game, select an empty slot and wait for confirmation. Resume or choose Quit. Use Continue at the title to load that slot later.

## Two presentations, one adventure

| | Classic | Enhanced |
| --- | --- | --- |
| View | Original-style 4:3 image and clickable HUD | Widescreen layout with crosshair and mouselook |
| Interact | Click a target on screen | Capture the mouse and click with the target centered |
| Pause | P or the top edge of the game image | Escape |
| Resume | P or Resume. Leaving the unpinned top strip also resumes. | Escape or Resume |

Use W/S to move, A/D to strafe, arrows to move or turn, Tab to toggle mouse capture, E for a nearby door, F to pick up items and I for inventory. Use Z/X for hand attacks, F1 for help and F8 to switch profiles. F5 and F9 open save and load slots. Inside a panel, Escape backs out one level. Return to Title is available when you entered through the title screen.

In **Settings** at the title or **Options** during pause, adjust levels with Left/Right or the minus and plus buttons. F6 toggles effects and F7 toggles music. Changes apply immediately. **Save Defaults** remembers both levels, mutes, graphics and the current experience. Restore Defaults selects Enhanced, both sounds on and both levels at 100 and experimental graphics off for this session. Use setup to persist a different installation or music backend. Command-line overrides take precedence on launch.

AdLib is built in. Optional MT-32 or CM-32L playback requires your own matching control and PCM ROMs and a compatible Munt library. If setup cannot validate them, choose AdLib. A missing Roland backend at runtime falls back to AdLib. Sound Canvas is unsupported.

## Talking to characters

In Classic, click the character. In Enhanced, center the crosshair and click while mouse look is active. Select a visible response by number or click its text. Use Back and Next or the left and right arrows to change pages. Acknowledge a final reply with Enter, Space or Continue. Escape leaves optional conversations.

The travelling Vistani will quote the same price again if asked. Leave the conversation and find the Vistani at Blood o’ the Vine in Barovia. The offer to visit the camp is separate from buying the potion.

## Creating a party

Choose character creation from the title. Watch the two deals or use Enter, Space or a single click to skip the animation in Enhanced. Choose each card by number or click. After choosing alignment, check the roll, use Left/Right for portraits and R to reroll, then Enter to name each hero and confirm the party. Escape backs up or cancels. Loading a save bypasses the deal. See [optional Roland music](native/BUILDING.md#optional-roland-music) for alternative music.

## Optional developer controls

Start with `--dev-mode --campaign` and your explicit `--game-dir` to see DEV. Cheats start off. F2 toggles protection against enemy strikes. F3 restores party HP and prepared spells. F4 adds one coin up to 15 if space permits. [ and ] cycle placement details. This mode uses separate saves and settings. For a diagnostic map visit and image capture see [exploration](native/BUILDING.md#exploration).

## Help and project information

For missing files, sound or write errors see [troubleshooting](native/BUILDING.md#troubleshooting). [Report a problem](CONTRIBUTING.md) with the version and steps that reproduce it. Please keep game data and personal information out of reports.

The project is independent and is not affiliated with the original developers, publisher or rights holders. The engine uses resource analysis and behavioral reverse engineering. The [MIT License](LICENSE) covers MistEngine-owned implementation material. See the [third-party notices](THIRD-PARTY-NOTICES.md).

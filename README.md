<p align="center">
  <img src="docs/images/mistengine.png" width="220" alt="MistEngine emblem: bats crossing a golden moon above misty pine trees">
</p>

<h1 align="center">Strahd Revisited · MistEngine</h1>

<p align="center"><strong>v0.2.1-alpha · The Ravenloft Experience</strong></p>

<p align="center">
  <a href="#downloads">Downloads</a> ·
  <a href="#highlights">What’s new</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.2.1-alpha">Release notes</a> ·
  <a href="#start-here">First launch</a> ·
  <a href="COMPATIBILITY.md">Compatibility</a> ·
  <a href="LICENSE">MIT license</a>
</p>

---

<p align="center"><em>Barovia, 1994–2026. Still no decent road out of the place.</em></p>

All I wanted was to make the scrolling in *Ravenloft: Strahd’s Possession* a bit less painful. Thirty-two years after the game came out, here I am adjusting the volume of a worg.

Anyway, **The Ravenloft Experience** is out. Turn the music down a little, leave the effects up and take a walk through Svalich Woods. You’ll hear why.

MistEngine is an unofficial native C/SDL3 engine for the 1994 game. Roll two unfortunate souls, pick up a few more along the way and pay Count Strahd a visit. **Classic** keeps the original-style 4:3 interface. **Enhanced** gives you widescreen and mouselook. Press **F8** to change your mind mid-adventure.

> **Bring your own game files.** You need a [supported DOS installation and original CD resources](native/BUILDING.md#original-game-files). No original game files or Roland ROMs are included. MistEngine reads the data directly without running the DOS program.

## Downloads

| v0.2.1-alpha prerelease | Download | Verify | After extraction |
| --- | --- | --- | --- |
| macOS 27.0+ · Apple Silicon | [ARM64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-macos-arm64.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-macos-arm64.zip.sha256) | Open `MistEngine.app` |
| Windows · 64-bit | [x64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-windows-x64.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-windows-x64.zip.sha256) | Run `Play.cmd` |
| Source for both builds | [Source ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-source.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.1-alpha/MistEngine-v0.2.1-alpha-source.zip.sha256) | [Build from source](native/BUILDING.md) |

**Building from source?** Use the verified Source ZIP or the [matching release tag](https://github.com/residualcode/Strahd-Revisited/tree/v0.2.1-alpha).

## Highlights

### I. A perfectly ordinary walk in the woods

The opening pursuit is back, portraits and all. Follow the assassin into the mist and watch what happens to the scenery. Enhanced keeps the party panel visible during the crossing and restores mouselook after the conversation if you had it on.

### II. What was that?

More conversations now use the voices from the original CD. You can hear creatures nearby, the music changes as a fight approaches and the two endings have their own cues. For those of us who can remember every line of dialogue but can no longer read it, try `--dialogue-style clear` in Enhanced.

### III. How many swords does one man need?

The rules for carrying too much have changed, melee bonuses have had another pass and Improved Identify now goes through the caster’s belongings. Keys, switches, pressure plates and stairs work in more of the side areas. A little feedback when you try a lock goes a long way in a game with this many doors.

### IV. Heresy, entirely optional

Yes, there’s a voxel assassin. One assassin. There’s also a changing sky, mist, local lighting and a choice of CRT presets. Prefer the old sprite and sky? Do absolutely nothing. The experiments are off by default.

[Full changelog](CHANGELOG.md) · [Release notes](RELEASE-NOTES.md) · [Compatibility and known issues](COMPATIBILITY.md)

**Can I finish it?** Automated runs with newly created parties reach the credits through both final decisions in Classic and Enhanced. Other routes can still break. Combat, spells and sound have gaps, and timings differ from DOS. Back up saves and settings before upgrading. Both profiles share six native save slots. Use more than one.

## Optional presentation settings

In Enhanced, press Escape and choose Options → Experimental Graphics. Turn on the master switch, then choose a CRT preset and vignette, local lighting, outdoor fog or volumetric effects. Choose **Voxel models** for the opening assassin. **Outdoor sky → Enhanced** adds a day and night panorama. Both are experimental. All effects start off. Switch the master off to keep your selections inactive or use Reset Graphics to clear them. Choose Save Defaults to remember the changes. Classic bypasses these effects.

For one launch, use `--dialogue-style spaced` for more line spacing or `--dialogue-style clear` for larger Enhanced dialogue. The default is `original`. Try `--spatial-effects 65` for experimental directional door and creature sounds in Enhanced. Width ranges from 0 (default, off) to 100. These command-line choices are separate from Save Defaults.

## Screenshots

Six frames from the v0.2.1-alpha Enhanced campaign and graphics tests. Click any image for the full 960 × 600 capture. Some show optional graphics or larger dialogue text.

<table>
  <tr>
    <td align="center" width="50%"><a href="docs/images/screenshots/assassin.png"><img src="docs/images/screenshots/assassin.png" alt="The assassin stands with his blade drawn between orange trees."></a><br><strong>One voxel assassin</strong></td>
    <td align="center" width="50%"><a href="docs/images/screenshots/svalich.png"><img src="docs/images/screenshots/svalich.png" alt="Mist hangs over a stand of trees in Svalich Woods."></a><br><strong>On the other side of the mist</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="docs/images/screenshots/moonrise.png"><img src="docs/images/screenshots/moonrise.png" alt="A moon hangs over a dark mountain ridge and low clouds."></a><br><strong>The experimental night sky</strong></td>
    <td align="center" width="50%"><a href="docs/images/screenshots/worg.png"><img src="docs/images/screenshots/worg.png" alt="A worg charges the party on a foggy road."></a><br><strong>There goes the quiet evening</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="docs/images/screenshots/brigand.png"><img src="docs/images/screenshots/brigand.png" alt="A wounded brigand raises a hand and offers information in exchange for his life."></a><br><strong>Terms of surrender · larger dialogue text</strong></td>
    <td align="center" width="50%"><a href="docs/images/screenshots/underground.png"><img src="docs/images/screenshots/underground.png" alt="A robed figure stands in a low chamber lit by torches."></a><br><strong>Below Barovia</strong></td>
  </tr>
</table>

*Captured with separately installed game data. Original artwork belongs to its respective owners.*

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

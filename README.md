<p align="center">
  <img src="docs/images/mistengine.png" width="300" alt="MistEngine emblem: bats crossing a golden moon above misty pine trees">
</p>

<h1 align="center">Strahd Revisited · MistEngine</h1>

<p align="center"><em>The Complete Adventure</em></p>

<p align="center">
  <a href="https://github.com/residualcode/Strahd-Revisited/releases/tag/v0.2.0-alpha">v0.2.0-alpha</a> ·
  <a href="native/BUILDING.md">Build &amp; play</a> ·
  <a href="COMPATIBILITY.md">Compatibility</a> ·
  <a href="LICENSE">MIT license</a>
</p>

---

MistEngine is an unofficial native C/SDL3 engine for *Ravenloft: Strahd's Possession* (1994). Play through the campaign with original game resources, Classic controls or modern movement and mouselook.

> **v0.2.0-alpha — The Complete Adventure.** You can now take a new party from character creation through the final encounter and ending credits. This is still an alpha. You must supply a supported DOS installation and original media. No game files or Roland ROMs are included. MistEngine reads game data and compatibility tables at runtime and does not execute the DOS program.

## At a glance

| Feature | What to expect |
| --- | --- |
| Classic | Original-style 4:3 presentation, clickable HUD and dialogue artwork |
| Enhanced | Widescreen layout, modern movement and free mouselook |
| Adventure | Character creation, recruitment, exploration, combat, spellcasting and native saves |
| Audio | Built-in AdLib and optional Roland MT-32/CM-32L through Munt |
| Interface | First-run setup, pause menu, options and persistent preferences |
| Developer tools | Isolated test saves, enemy-strike protection and placement diagnostics |

## Downloads

| Platform | Release archive | Launch |
| --- | --- | --- |
| Apple Silicon, macOS 27.0 or later | [macOS ARM64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.0-alpha/MistEngine-v0.2.0-alpha-macos-arm64.zip) | MistEngine.app |
| Windows x64 | [Windows AMD64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.2.0-alpha/MistEngine-v0.2.0-alpha-windows-x64.zip) | Play.cmd |

See the [release notes](RELEASE-NOTES.md) and [known limitations](COMPATIBILITY.md) for details. The project is independent and is not affiliated with the original developers, publisher or rights holders.

## Start here

1. Download the ZIP for your platform and compare its SHA-256 with the release checksum. Extract the entire archive into a writable folder. Keep the included library with the application. On macOS, the app is ad hoc signed and unnotarized. For a source build, see [Build and launch](native/BUILDING.md).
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

In **Settings** at the title or **Options** during pause, adjust levels with Left/Right or the minus and plus buttons. F6 toggles effects and F7 toggles music. Changes apply immediately. **Save Defaults** remembers both levels, mutes and the current experience. Restore Defaults selects Enhanced, both sounds on and both levels at 100 for this session. Use setup to persist a different installation or music backend. Command-line overrides take precedence on launch.

AdLib is built in. Optional MT-32 or CM-32L playback requires your own matching control and PCM ROMs and a compatible Munt library. If setup cannot validate them, choose AdLib. A missing Roland backend at runtime falls back to AdLib. Sound Canvas is unsupported.

## Talking to characters

In Classic, click the character. In Enhanced, center the crosshair and click while mouse look is active. Select a visible response by number or click its text. Use Back and Next or the left and right arrows to change pages. Acknowledge a final reply with Enter, Space or Continue. Escape leaves optional conversations.

The travelling Vistani will quote the same price again if asked. Leave the conversation and find the Vistani at Blood o’ the Vine in Barovia. The offer to visit the camp is separate from buying the potion.

## Creating a party

Choose character creation from the title. Watch the two deals or use Enter, Space or a single click to skip the animation in Enhanced. Choose each card by number or click. After choosing alignment, check the roll, use Left/Right for portraits and R to reroll, then Enter to name each hero and confirm the party. Escape backs up or cancels. Loading a save bypasses the deal. See [optional Roland music](native/BUILDING.md#optional-roland-music) for alternative music.

## Optional developer controls

Start with `--dev-mode --campaign` and your explicit `--game-dir` to see DEV. Cheats start off. F2 toggles protection against enemy strikes. F3 restores party HP and prepared spells. F4 adds one coin up to 15 if space permits. [ and ] cycle placement details. This mode uses separate saves and settings. For a diagnostic map visit and image capture see [exploration](native/BUILDING.md#exploration).

## How far can I play?

Automated playthroughs took newly created parties to the ending credits in Classic and Enhanced, covering both final decisions. Other combinations of party members, spells, quest order and saves may still reveal progression bugs. Keep backups and rotate slots. See [compatibility and known issues](COMPATIBILITY.md).

For missing files, sound or write errors see [troubleshooting](native/BUILDING.md#troubleshooting). [Report a problem](CONTRIBUTING.md) with the version and steps that reproduce it. Please keep game data and personal information out of reports.

The engine uses resource analysis and behavioral reverse engineering. The [MIT License](LICENSE) covers MistEngine-owned implementation material. See the license and [third-party notices](THIRD-PARTY-NOTICES.md).

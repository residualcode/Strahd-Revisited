# Installation and controls

[Original game files](#original-game-files) · [Saves](#settings-and-saves) · [Roland music](#optional-roland-music) · [Strahd controls](#strahd-controls) · [Spellcasting](#prepare-and-cast-a-spell) · [Floor items](#pick-up-floor-items)

## First launch

1. Download the [player ZIP and its checksum](RELEASE-NOTES.md#downloads) for your platform. You need a supported DOS installation of each adventure you want to play. No game data or ROMs are bundled.
2. Compare the ZIP’s SHA-256 with the value in `SHA256SUMS.txt`. Use `shasum -a 256 FILE.zip` in Terminal on macOS or `Get-FileHash FILE.zip -Algorithm SHA256` in Windows PowerShell, replacing `FILE.zip` with the downloaded filename. Stop if the values differ.
3. Extract the entire archive and launch the application as described below.
4. In **Setup**, choose your adventure. Click **Browse** beside **Game Directory**, [select the installed game folder](#where-to-put-the-game-files) and click **Check Files**.
5. Choose **Classic** or **Enhanced**. For Strahd, leave **AdLib** selected. Click **Save and Play** and try **Quick Start** for your first Strahd party.

### Apple silicon

On Apple silicon, use macOS 27.2 or newer. Open **MistEngine.app** in Finder. This beta is ad hoc signed, without a Developer ID signature or Apple notarization. macOS may block the first launch.

If the warning says Apple cannot verify the developer, first check the source and SHA-256. Only if you trust this copy, open **System Settings → Privacy & Security**, scroll to **Security**, choose **Open Anyway** for MistEngine and confirm **Open**. If the option is unavailable, the file is reported damaged or malicious, or the checksum differs, stop. Keep system protections enabled. See [Apple’s first-launch guidance](https://support.apple.com/en-us/102445).

### Windows x64

Windows x64 is experimental. This build was cross-compiled and checked for architecture and dependencies. Native execution of this package is unverified. Extract the entire folder and run **Play.cmd**. Keep **MistEngine.exe**, **SDL3.dll** and both WAV files together.

### Where to put the game files

You can leave each DOS game where you installed it. MistEngine remembers the folder for each game when you click **Save and Play**. You only need the game you want to play.

If you prefer to keep copies together, create a `game-data` folder beside the application. Copy each complete installation into a separate subfolder, preserving filenames and subfolders. Here are example folders to select in **Browse**.

| Game | Example folder to select | Files to look for inside |
| --- | --- | --- |
| Strahd’s Possession | `game-data/Strahd` | `CODE.2`, `RES0`, `SAVE01/` and either `RLOFT.ISO`, `cd/RLOFT.ISO` or the loose CD files |
| Stone Prophet | `game-data/StoneProphet` | `CODE.2` and `gog.game` |
| Menzoberranzan | `game-data/Menzoberranzan` | `INIT`, `CODE.1`, `CODE.2`, `SAVE01/` and `game.gog` |

If you see only the three game folders, open the one you want. Select the folder containing the files and leave the disc image inside it. If **Check Files** reports a problem, compare your installation with the [full file requirements](#original-game-files).

## Settings and saves

**Back up saves before testing.** In Strahd, use the save menu for native slots. In Stone Prophet and Menzoberranzan, **F5** writes the game’s single quick-save file and **F9** restores it. Saving again replaces that game’s quick-save.

| System | Default location |
| --- | --- |
| macOS | `~/Library/Application Support/MistEngine/0.3` |
| Windows | `%APPDATA%\MistEngine\0.3` |

Each root contains `strahd`, `stone` and `men` folders with individual `Settings` and `Saves` directories. To use another writable folder, pass `--engine-root PATH` before other arguments. A previous 0.3 installation may share the same folders. Read [save compatibility and backups](SAVE-COMPATIBILITY.md) first.

## Original game files

### Strahd original DOS files

Use a full installation of Ravenloft: Strahd's Possession. Preserve names,
case and subfolders. Point Setup at the directory containing these files.

```text
COLORS       INIT         LEVELS.DAT   NPCS.DAT   OBJECTS.DAT
T            SAMPLE.AD    RES0         RES1       RES2
RES3         RES4         RES5         RES6       RES7       RES8
```

The following three files must match exactly, even with AdLib selected.
They supply compatibility data. MistEngine reads them without running DOS
code. Keep them together in the game folder or select their directory under
Advanced Options. The identifiers below are SHA-256 digests.

```text
CODE.1       277787 bytes
fd9b709ceee190e6a70870f9012ebea3bc437cae6bc74e0150d6f922fa750fed
CODE.2       558689 bytes
853e0a4dfcabebcfeecb975cf2a92b92eb4d94806d835ad30a0bab3e265bd314
A32MT32.DLL   14336 bytes
c783b293f1664c248505c6bb0591acb9874cbdfaa55e9086a6abdc313820daf0
```

To compare your files, run this in their directory in PowerShell.

```powershell
Get-FileHash CODE.1,CODE.2,A32MT32.DLL -Algorithm SHA256
```

#### Quick Start

Keep the original, unplayed party and opening level in the game directory.

```text
SAVE01/SAVE.DAT
SAVE01/LEV022.DAT
```

An overwritten DOS save may pass the presence check and still fail to load.
Keep personal saves separate.

#### CD media

Supply the original disc image as RLOFT.ISO or cd/RLOFT.ISO, relative to the
game directory. Alternatively put the following loose CD files directly in
that directory for dialogue, speech and movies.

```text
RES9        RES10
CINE00.ANM  CINE01.ANM  CINE02.ANM  CINE03.ANM  CINE04.ANM
CINE05.ANM  CINE06.ANM  CINE07.ANM  CINE08.ANM  CINE09.ANM
CINE10.ANM  CINE11.ANM  CINE12.ANM
```

Loose files take priority. Setup probes RES9, RES10, CINE00.ANM and
CINE12.ANM. A positive indicator does not validate every movie.

#### Optional Roland music

**Want to play right away?** Leave **AdLib** selected. It uses `SAMPLE.AD` from the game and needs no extra software or ROMs. You can leave `roland-roms` empty. Keep `A32MT32.DLL` in your DOS installation. MistEngine reads compatibility data from that game file even with AdLib.

**Why are the ROMs missing?** [Munt](https://github.com/munt/munt) is an open-source emulator for Roland sound modules. The control ROM contains the module’s firmware and the PCM ROM contains its recorded sounds. [Roland holds the copyright to the ROMs](https://www.dosbox-staging.org/0.83/manual/sound/sound-devices/roland-mt-32/#roland-rom-images). Munt’s license gives us no permission to redistribute those files, so MistEngine leaves them out. Installing Munt alone won’t supply them.

**To use Roland music in Strahd**

1. Put your own matching control and PCM ROM images for the **MT-32** or **CM-32L** together in one folder. You can use `roland-roms` on Windows or choose any folder on either platform. Unpack the files first.
2. Obtain a trusted build of Munt’s `libmt32emu` 2.x for your platform with C API version 2.8.6 or newer and its dependencies. The library runs native code. Extract it before use.
3. In **Setup**, choose the matching device. Under **Roland ROM Directory**, browse to the folder from step 1. Under **Munt Shared Library**, select `libmt32emu.dylib` on Apple silicon or `mt32emu-2.dll` on Windows x64.
4. Click **Check Files**, then **Save and Play**. If the ROM or library check fails, switch back to **AdLib** and click **Check Files** again.

Use one directory of unpacked regular files. The scanner accepts up to
512 entries, 128 candidate images and 16 MiB of candidates. For split sets,
use matching halves and a library exporting mt32emu_merge_and_add_rom_data.
For CM-32L the matching MT base PCM plus CM extension can be used.
CM-32LN and Sound Canvas are unsupported in this release.

### Stone Prophet (experimental)

Use a full installation with the original `gog.game` CD image in the
selected directory. Preserve the installed archives and CODE.2. The
supported CODE.2 SHA-256 is
`00e225ec8f141a8fdb72ff0547fe93b2ea3aabdb4ec3b59d9261a5268de9203e`

### Menzoberranzan (experimental)

Keep the installed files, including INIT, CODE.1, CODE.2 and SAVE01, with
the original `game.gog` CD image. Preserve the original filename case.
The two experimental games use different disc filenames and archives.
Choose the folder containing the installation.

## Strahd controls

**Classic** uses the original-style 4:3 interface. **Enhanced** adds widescreen and mouselook. Choose the profile in Setup. See [controls and targeting](CONTROLS.md). Use **P** to pause in Classic or **Esc** in Enhanced.

| Action | Controls |
| --- | --- |
| Move and strafe | **W / S** and **A / D** |
| Interact with a nearby door | **E** |
| Open inventory | **I** |
| Attack with the right or left hand | **Z / X** |
| Open save or load slots | **F5 / F9** |
| Toggle sound effects or music | **F6 / F7** |
| Show help | **F1** |

### Prepare and cast a spell

1. Press **B** for the spellbook. Select a party member with the number keys. In the Quick Start party, **1** selects the mage and **2** the cleric.
2. Use **←** and **→** to change tiers. Click **+** on the spell’s row to plan a copy. Use **−** to remove a planned copy.
3. Press **R** somewhere safe to rest. Check the **Ready** count. If rest is interrupted, move away from enemies and try again.
4. When a copy is ready and the casting delay has passed, click the spell name or **Cast**.
5. For **Cure Light Wounds** or **Armor**, click a party member’s name or press their number. For **Magic Missile**, click a visible enemy in Classic. In Enhanced, click inside the view to capture the mouse if needed, aim the crosshair at the enemy and left-click. **Esc** cancels targeting.

### Pick up floor items

| Mode | Action |
| --- | --- |
| Classic | Click the item, then click a character portrait with space in the pack. |
| Enhanced | Capture the mouse, look down, center the crosshair on the item and left-click or press **F**. |

If an item falls below the view, step back and adjust your angle. **G** switches between grid and smooth movement. **Tab** toggles mouse capture.

## Redistribution

Keep [the licence](Licenses/LICENSE.txt), [component notices](THIRD-PARTY-NOTICES.md), Licenses folder and matching source together.

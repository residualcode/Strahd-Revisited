# Installing Kingdoms in the Mist

**Upgrading?** Read [Upgrading and rollback](UPGRADING.md) before first launch. Keep the old player, the entire data folder and your original game installation.

[Game files](#original-game-files) · [Storage](#settings-and-saves) · [Roland music](#optional-roland-music) · [Controls](#strahd-controls) · [Spells](#prepare-and-cast-a-spell) · [Items](#pick-up-floor-items)

## First launch

1. Choose a player archive for your platform. If you have the source archive, follow the [build guide](BUILDING.md). Check the ZIP against its accompanying SHA-256 manifest. In Terminal use `shasum -a 256 FILE.zip` or in PowerShell use `Get-FileHash FILE.zip -Algorithm SHA256`, substituting the archive name. Stop on a mismatch.
2. Extract the entire ZIP into a new folder. Keep the documentation and licences with it.
3. On **Apple silicon with macOS 27.2 or newer**, open **MistEngine.app**. The app has an ad hoc signature and no notarization. macOS can block it. If the system reports a problem, stop and check the package and its origin. Keep system protections enabled.
4. On **Windows x64**, run **Play.cmd** from the extracted folder. Keep **MistEngine.exe**, **SDL3.dll**, **woodland-rain.wav** and **midnight-bell.wav** together. Native Windows acceptance is pending. See [platform limits](KNOWN-ISSUES.md#platform-limits).
5. In **Setup** choose an adventure. For Strahd, select **Classic**, **Enhanced** or **The Old Ways**. The last choice is experimental. Select it explicitly on each visit. It has separate saves and settings. Select Classic or Enhanced for ordinary play.
6. Use **Browse** beside **Game Directory** to select the installed DOS game folder. Choose **Check Files**. Leave **AdLib** selected for your first Strahd session. Choose **Save and Play**. If settings cannot be saved, cancel and check your storage before continuing.
7. For Strahd, use **Quick Start** for the supplied party or **Create Characters** for your own. For Stone Prophet the **Quick Start** and **Create Party** buttons are in Setup. Quit fully before changing games.

## Where to put the game files

Leave your DOS installation where it is. Select the folder containing its files, one level below any folder containing several games. Leave disc images inside the installation. Keep your original game and ROM directories separate from saved campaigns and settings.

## Settings and saves

Use [the data locations and backup instructions](UPGRADING.md#find-your-data). Strahd has six native slots. In Stone Prophet and Menzoberranzan, **F5** replaces the title’s one quick-save and **F9** loads it. Preserve each separately before testing.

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

AdLib uses `SAMPLE.AD` from Strahd. It needs no separate library or ROM. Leave `A32MT32.DLL` in the installation for compatibility data.

1. For MT-32 or CM-32L, supply your own matching control and PCM ROM images together in one folder. Use unpacked regular files.
2. Supply a compatible Munt libmt32emu 2.x shared library with C API 2.8.6 or newer and its dependencies. Use a trusted build for the correct architecture.
3. Select the device in Setup. Browse to **Roland ROM Directory** and select **Munt Shared Library** (`libmt32emu.dylib` on Mac or `mt32emu-2.dll` on Windows).
4. Choose **Check Files** and **Save and Play**. If either check fails, return to **AdLib** and check again. CM-32LN and Sound Canvas are unsupported.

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

**Classic** uses the original-style 4:3 interface. **Enhanced** adds widescreen and mouselook. Choose the profile in Setup. Use **P** to pause in Classic or **Esc** in Enhanced.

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

### When you get stuck

- In Enhanced, press **Space** to try the next usable attack. Read **L** for combat details. A shield or a two-handed weapon can leave a hand unavailable.
- Use **M** for the automap and **T** on a selected square to add a note. **J** opens the Enhanced journal. Save the game to keep written notes.
- For Inspect, close the map first. See [Gameplay Options](GAMEPLAY-OPTIONS.md#thief-abilities). For Bard and Druid shortcuts see [The Old Ways](THE-OLD-WAYS.md).

Keep the project licence, [component notices](THIRD-PARTY-NOTICES.md), Licenses folder and matching source together. [Back to the README](README.md)

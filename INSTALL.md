# Installation

## Apple silicon

MistEngine v0.3.0-alpha | The Three Adventures

Extract the entire ZIP. Open MistEngine.app on Apple silicon running
macOS 27 or later. This ad hoc signed build is not notarized. Verify the
archive SHA-256 before launch.
Choose a game in Setup. Select its installed DOS folder, check files, pick
Classic or Enhanced and continue. See GAME-FILES.txt for edition and CD
requirements. Each game needs its own files. No games or ROMs are included.

Strahd's Possession is the primary game. For a first run choose Quick Start.
Use the game's save menu for native slots. In Stone Prophet and
Menzoberranzan, press F5 to save and F9 to restore during play. Each of
these experimental games has one quick-save file. Back up saves first.

Settings and saves are kept under ~/Library/Application Support/MistEngine/0.3,
in strahd, stone and men subfolders, each with Settings and Saves.
To use another writable folder, pass --engine-root PATH before other
arguments. Previous banks are never imported automatically.

Strahd defaults to AdLib. For optional MT-32 or CM-32L, choose the device,
your own ROM folder and a trusted matching Munt library in Setup.
Read LICENSE.txt and THIRD-PARTY-NOTICES.txt before redistribution.

## Windows x64

MistEngine v0.3.0-alpha | The Three Adventures

Extract the entire ZIP. Run Play.cmd on Windows x64.
Keep SDL3.dll next to MistEngine.exe.
Choose a game in Setup. Select its installed DOS folder, check files, pick
Classic or Enhanced and continue. See GAME-FILES.txt for edition and CD
requirements. Each game needs its own files. No games or ROMs are included.

Strahd's Possession is the primary game. For a first run choose Quick Start.
Use the game's save menu for native slots. In Stone Prophet and
Menzoberranzan, press F5 to save and F9 to restore during play. Each of
these experimental games has one quick-save file. Back up saves first.

Settings and saves are kept under %APPDATA%\MistEngine\0.3,
in strahd, stone and men subfolders, each with Settings and Saves.
To use another writable folder, pass --engine-root PATH before other
arguments. Previous banks are never imported automatically.

Strahd defaults to AdLib. For optional MT-32 or CM-32L, choose the device,
your own ROM folder and a trusted matching Munt library in Setup.
Read LICENSE.txt and THIRD-PARTY-NOTICES.txt before redistribution.

## Original game files

Strahd original DOS files
=======================
Use a full installation of Ravenloft: Strahd's Possession. Preserve names,
case and subfolders. Point Setup at the directory containing these files.

  COLORS       INIT         LEVELS.DAT   NPCS.DAT   OBJECTS.DAT
  T            SAMPLE.AD    RES0         RES1       RES2
  RES3         RES4         RES5         RES6       RES7       RES8

The following three files must match exactly, even with AdLib selected.
They supply compatibility data. MistEngine reads them without running DOS
code. Keep them together in the game folder or select their directory under
Advanced Options. The identifiers below are SHA-256 digests.

  CODE.1       277787 bytes
  fd9b709ceee190e6a70870f9012ebea3bc437cae6bc74e0150d6f922fa750fed
  CODE.2       558689 bytes
  853e0a4dfcabebcfeecb975cf2a92b92eb4d94806d835ad30a0bab3e265bd314
  A32MT32.DLL   14336 bytes
  c783b293f1664c248505c6bb0591acb9874cbdfaa55e9086a6abdc313820daf0

To compare your files, run this in their directory in PowerShell.

  Get-FileHash CODE.1,CODE.2,A32MT32.DLL -Algorithm SHA256

Quick Start
-----------
Keep the original, unplayed party and opening level in the game directory.

  SAVE01/SAVE.DAT
  SAVE01/LEV022.DAT

An overwritten DOS save may pass the presence check and still fail to load.
Keep personal saves separate.

CD media
--------
Supply the original disc image as RLOFT.ISO or cd/RLOFT.ISO, relative to the
game directory. Alternatively put the following loose CD files directly in
that directory for dialogue, speech and movies.

  RES9        RES10
  CINE00.ANM  CINE01.ANM  CINE02.ANM  CINE03.ANM  CINE04.ANM
  CINE05.ANM  CINE06.ANM  CINE07.ANM  CINE08.ANM  CINE09.ANM
  CINE10.ANM  CINE11.ANM  CINE12.ANM

Loose files take priority. Setup probes RES9, RES10, CINE00.ANM and
CINE12.ANM. A positive indicator does not validate every movie.

Optional Roland music
---------------------
AdLib uses SAMPLE.AD and needs no additional software. For MT-32 or CM-32L
provide a trusted platform-specific build of Munt libmt32emu 2.x with C API version
2.8.6 or newer, its dependencies and your own matching control and PCM ROMs.
Select the device, library file and ROM directory in Setup and check files.
The library runs native code. Keep it outside the ZIP. Select libmt32emu.dylib on macOS or mt32emu-2.dll on Windows.

Use one directory of unpacked regular files. The scanner accepts up to
512 entries, 128 candidate images and 16 MiB of candidates. For split sets,
use matching halves and a library exporting mt32emu_merge_and_add_rom_data.
For CM-32L the matching MT base PCM plus CM extension can be used.
CM-32LN and Sound Canvas are not supported options. Choose AdLib if the
library or ROMs cannot be validated.

Stone Prophet (experimental)
----------------------------
Use a full installation with the original gog.game CD image in the
selected directory. Preserve the installed archives and CODE.2. The
supported CODE.2 SHA-256 is
00e225ec8f141a8fdb72ff0547fe93b2ea3aabdb4ec3b59d9261a5268de9203e

Menzoberranzan (experimental)
-----------------------------
Keep the installed files, including INIT, CODE.1, CODE.2 and SAVE01, with
the original game.gog CD image. Preserve the original filename case.
The two experimental games use different disc filenames and archives.
Choose the folder containing the installation, not the image itself.

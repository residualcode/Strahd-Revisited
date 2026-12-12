# Build and launch

Use CMake 3.20 or newer, a C99 compiler and the SDL3 development SDK for your architecture (3.2 or newer, tested with 3.4.18 headers). Start at the extracted source root. The build needs neither Python nor game files.

## macOS on Apple Silicon

Use Apple Clang and an SDK with Objective-C and AppKit for the file picker. Set `SDL3_PREFIX` to the SDL3 installation prefix, then run

```sh
cmake -S native -B ../mist-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$SDL3_PREFIX"
cmake --build ../mist-build
../mist-build/strahd-revisited
```

The SDL build and SDK determine the minimum OS version. Keep the matching SDL3 runtime installed.

## Windows x64

Use a compiler shell with a compatible x64 C compiler and Ninja. Set `SDL3_PREFIX` to the matching SDL3 CMake SDK prefix. For a MinGW layout with a bin directory, use PowerShell

```powershell
cmake -S native -B ..\mist-build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$env:SDL3_PREFIX"
cmake --build ..\mist-build
Copy-Item "$env:SDL3_PREFIX\bin\SDL3.dll" ..\mist-build\
..\mist-build\strahd-revisited.exe
```

Other generators can place the executable in a Release subfolder. Put the matching DLL beside it. A separately supplied clean ZIP needs no compiler. Extract to a writable folder and run `Play.cmd`. Keep the launcher, executable, DLL and notices together.

## Original game files

Use your own full installation. The supported DOS files are checked by size and SHA-256 at launch.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| CODE.1 | 277787 | `fd9b709ceee190e6a70870f9012ebea3bc437cae6bc74e0150d6f922fa750fed` |
| CODE.2 | 558689 | `853e0a4dfcabebcfeecb975cf2a92b92eb4d94806d835ad30a0bab3e265bd314` |
| A32MT32.DLL | 14336 | `c783b293f1664c248505c6bb0591acb9874cbdfaa55e9086a6abdc313820daf0` |

Keep COLORS, INIT, RES0 through RES8, LEVELS.DAT, NPCS.DAT, OBJECTS.DAT, T and SAMPLE.AD together. Quick Start uses the stock SAVE01/SAVE.DAT and SAVE01/LEV022.DAT. For dialogue, speech and movies, provide the original RLOFT.ISO in that folder or under cd/, or corresponding loose RES9, RES10 and CINE*.ANM files. Preserve filenames and case.

## Troubleshooting

- **Setup repeats.** Check that the selected folder is still available and the settings location is writable. Use `--setup` to reopen setup. Browse or paste an absolute path. The bitmap preview uses question marks for some Unicode characters.
- **Missing or different data.** Check the folder and supported hashes above. Use `--game-dir "game folder" --original-dir "DOS folder"` for an explicit split installation. These options bypass graphical setup. The game archive alone is insufficient.
- **No sound.** Check F6, F7, levels and the active backend. Choose AdLib in setup. See [optional Roland music](BUILDING.md#optional-roland-music). [Munt notices](licenses/mt32emu/NOTICE.md)
- **Write failure.** Saves normally go to Saves beside the executable. Settings use an existing adjacent Settings directory or the user preference location. For read-only installs use `--save-dir "writable save folder" --settings-dir "writable settings folder"` outside the game data. Use the same folders on later launches. No elevated privileges are needed.
- **After moving the engine.** Keep Saves and any portable Settings together with the application. Back up saves before replacing a build. If the original game moved, select it again in setup.
- **Diagnosis.** Run the executable with `--help`. To verify decoding without starting a game, use `--game-dir "game folder" --self-test`. If it fails, [report](../CONTRIBUTING.md) the first diagnostic after removing personal paths.

## Optional Roland music

AdLib needs no extra files. For MT-32 or CM-32L, supply a trusted, same-architecture libmt32emu 2.x with the C API at least 2.8.6. A library executes native code. Use a private installation directory. The explicit `--roland-library` path takes priority over a saved path. A broken selection blocks automatic search. For automatic discovery leave the field blank.

- Windows searches for `mt32emu-2.dll` next to the executable. macOS looks for `libmt32emu.dylib` beside a standalone executable, or in a bundle's Resources, then Frameworks, then beside the app. Keep signed bundles intact. Supply any dependencies required by your own build.
- Choose one device and a directory of your own unpacked ROM files in setup. Use **Check Files** and look for the firmware identifier, CONTROL and PCM status, and complete set count for that device. Use `--music-backend mt32` or `--music-backend cm32l` with `--roland-rom-dir "absolute directory"` for a direct launch. A fallback warning means AdLib is playing.
- The scanner reads one directory, up to 512 entries, 128 candidate images and 16 MiB. Keep files local and regular. No archive extraction, subfolders or linked files. Use a smaller directory if you hit a limit. File names alone never establish compatibility. A valid legacy full control named `MT32_CONTROL.ROM` or `CM32L_CONTROL.ROM` is preferred, followed by the first complete machine ID in byte order. Full images win over halves for that machine. Use a separate directory to select a specific revision.
- Real 2.8.6 initialization covered MT-32 1.04 through 1.07 and BlueRidge with full or paired control dumps, full or split MT PCM, and later MT-32 2.04, 2.06 and 2.07 with full images. CM-32L 1.00 and 1.02 worked with compatible PCM, including the MT base plus the CM extension. CM-32LN is a different machine. Other revisions remain unverified. For split sets use matching halves and a library exporting `mt32emu_merge_and_add_rom_data`. Munt combines them in memory. If validation fails, check model, revision, file permissions and architecture, or select AdLib.

## Exploration

Use `--game-dir "game folder" --dev-mode --level 23 --camera 9.5 58.5 24` for a standalone visit. Coordinates are map units and heading is in degrees. Replace the level option with `--campaign` or `--load-slot N` to use a campaign map and its own valid coordinates. Invalid destinations stop the launch. Standalone visits do not advance quests. Append `--render tree.ppm > tree.txt` for a local frame and a placement list. IN and HIDDEN are map flags. SCRIPT is the mapped conversation number, including zero, or -1 if absent. TALK means a campaign interaction is enabled. Distance, occlusion and aiming still apply. The dialogue overlay reports the active script, text record and stage.

Default developer folders are Saves-Developer and Settings-Developer, with a separate user preference location if needed. Explicit existing `--save-dir` and `--settings-dir` roots use a Developer child. Never point ordinary mode at that child. No saves are automatically imported. Keep captures, settings, saves and optional libraries out of the source tree.

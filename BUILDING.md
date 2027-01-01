# Building MistEngine v0.3.0-beta.2 — Kingdoms in the Mist

Start at the root of a fresh **source** extraction. Use a C99 compiler, Python 3 and the SDL3 3.4.18 development kit matching your target architecture. No commercial game files are needed to compile. Use the complete source tree. In particular, keep both `native/assets/woodland-rain.wav` and `native/assets/midnight-bell.wav` in place.

## Apple silicon

Use Apple Clang and the macOS 27.2 SDK with the command line build tools installed. The target is arm64 on macOS 27.2 or newer. Prepare an SDL3 prefix containing `include/SDL3/SDL.h` and `lib/libSDL3.0.dylib`. The library install name must be `@rpath/libSDL3.0.dylib`. Substitute your prefix below. Choose an output directory that does not yet exist.

```sh
python3 native/beta04.py --sdk /path/to/SDL3 --out build
codesign --verify --strict build/MacOS/MistEngine
build/MacOS/MistEngine --version
```

The script compiles the player, stages the WAVs beside the executable and places SDL3 in `build/Frameworks`. Keep that layout. The signature is local and ad hoc. This builds a runnable executable. The packaged application also has a bundle, icon and metadata. To play, read [Upgrading](UPGRADING.md), then run `build/MacOS/MistEngine` without arguments.

## Windows x64

The native procedure awaits qualification. Use CMake 3.20 or newer, Visual Studio with x64 C tools and a Windows SDK resource compiler. Replace the SDL3 prefix with the directory containing the development package. CMake must be able to find its SDL3 configuration.

```powershell
$env:CMAKE_PREFIX_PATH = 'C:\SDK\SDL3'
cmake -S native -B build -A x64
cmake --build build --config Release
```

Check for `build\Release\strahd-revisited.exe` with the compiled Windows resource. Copy the matching x64 `SDL3.dll` beside it. Check for both WAVs in the same folder. The packaged player is named `MistEngine.exe`. Launch only after [backing up your data](UPGRADING.md).

## Optional Windows cross-build

Use the Python ziglang package for Zig 0.15.2, SDL3 headers and matching x64 GNU import library. Use a working Windows resource compiler. On some Apple hosts the Zig resource compiler can fail to link. Stop on failure and build the resource with a working compatible compiler before running the cross-build. The following example uses a shell on the build host. Substitute the two SDL3 paths. Work in a fresh source extraction with no previous outputs.

```sh
(cd native/branding && python3 -m ziglang rc /fo ../../MistEngine.res MistEngine.rc)
python3 cross.py /path/to/SDL3/include /path/to/libSDL3.dll.a MistEngine.res
```

The script stages both WAVs alongside `MistEngine.exe`. Add the matching `SDL3.dll` to that folder. Cross-compilation alone gives no native play or installation results.

## Rebuilding the optional interface

The modified emu8950 and emuadpcm sources are included. After changing the optional Munt interface headers, start a fresh build and relink the player. A compatible user-supplied runtime library can be replaced via Setup. Consult the Licenses directory and [component notices](THIRD-PARTY-NOTICES.md). [Original game requirements](INSTALL.md#original-game-files)

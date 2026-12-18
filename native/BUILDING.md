# Build MistEngine

Use CMake 3.20 or newer, C99 and the SDL3 development SDK for the target architecture (3.4.18 tested). Use Apple Clang with AppKit on macOS arm64 or a Windows x64 C compiler and resource compiler. Run in the source root with SDL3 available to CMake.

    cmake -S native -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Launch MistEngine on macOS or MistEngine.exe on Windows from the build directory (Release for multi-configuration builds). Supply the matching SDL3 runtime. Leave the experimental forest option off. The glyphs are embedded. No installed font, game data or Munt library is needed to compile.

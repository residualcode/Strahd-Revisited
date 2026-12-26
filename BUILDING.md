# Rebuilding the beta

Start from the source ZIP. Supply Python 3, a C99 compiler and the SDL3 3.4.18 development kit matching your target. The source ships the complete compiled engine inputs, including the modified synthesis library and the optional dynamic interface. No original files are needed to build.

On Apple silicon with Apple Clang 21 and macOS SDK 27.2, prepare a prefix containing include/SDL3 and lib/libSDL3.0.dylib with install name @rpath/libSDL3.0.dylib. Run from the extracted directory.

    python3 native/beta04.py --sdk /path/to/SDL3 --out build

The executable uses ../Frameworks relative to MacOS. The script applies a local ad hoc signature. The default build copies both optional environmental effects. The test targets require the private development kit.

For a Windows x64 native build use CMake 3.20+, a Windows C and resource compiler, and SDL3 development files on the CMake search path.

    cmake -S native -B build -A x64
    cmake --build build --config Release

Copy the matching x64 SDL3.dll next to the executable. For the cross-build use Zig 0.15.2, the SDL include directory, a matching libSDL3.dll.a and the compiled icon resource from native/branding/MistEngine.rc. Run the supplied cross.py with those three paths. The resource must be generated from the included ICO. For the cross-build copy both WAV files from native/assets beside the executable and include SDL3.dll. Native Windows acceptance is outstanding.

Recompile and relink after changing the interface headers. The optional runtime library is selected by path and can be replaced with a compatible modified library. Licence terms and source changes are documented under Licenses and native/vendor.

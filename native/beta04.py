"""MistEngine v0.3.0-beta.2 ARM64 build from a clean source tree. No downloads or game data."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess

native = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sdk', type=Path, required=True, help='SDL3 prefix with include and lib')
parser.add_argument('--out', type=Path, required=True, help='new output directory')
args = parser.parse_args()
out = args.out.resolve()
sdk = args.sdk.resolve()
if not (sdk/'include/SDL3/SDL.h').is_file():
    parser.error('SDL3 headers missing')
out.mkdir(parents=True, exist_ok=False)
obj = out/'objects'
bin_dir = out/'MacOS'
lib = out/'Frameworks/libSDL3.0.dylib'
for directory in (obj, bin_dir, lib.parent):
    directory.mkdir()
shutil.copy2(sdk/'lib'/lib.name, lib)
for asset in ('midnight-bell.wav','woodland-rain.wav'):
    if not (native/'assets'/asset).is_file():
        parser.error('Missing required effect '+asset)
    shutil.copy2(native/'assets'/asset, bin_dir/asset)
os.environ.update(TMPDIR=str(obj), CLANG_MODULE_CACHE_PATH=str(obj/'modules'))
flags = ['clang','-std=c99','-ffile-prefix-map='+str(native)+'=native','-O2','-Wall','-Wextra','-UNDEBUG',
         '-DMISTENGINE_COCOA_EDIT_MENU','-I',native/'src','-mmacosx-version-min=27.2','-arch','arm64','-MMD',
         '-I',sdk/'include',f'-DMIST_COMBAT_BUILD="v0.3.0-beta.2"']
sources = [native/name for name in re.findall(r'(?:src|vendor/emu8950)/\w+\.c\b',
                                               (native/'CMakeLists.txt').read_text())]
sources.append(native/'src/setup_macos.m')
if len(set(p.stem for p in sources)) != len(sources) or len(sources) != 51:
    parser.error('review the CMake source list')

def compile_file(p):
    subprocess.run([*flags,'-c',p,'-o',obj/(p.stem+'.o')], check=True)

for source in sources:
    compile_file(source)
exe=bin_dir/'MistEngine'
subprocess.run(['clang','-arch','arm64','-mmacosx-version-min=27.2',
                *[obj/(p.stem+'.o') for p in sources],'-framework','AppKit',lib,
                '-Wl,-rpath,@executable_path/../Frameworks','-o',exe],check=True)
subprocess.run(['codesign','--force','--sign','-','--identifier','MistEngine',
                '--timestamp=none',exe],check=True)
subprocess.run(['codesign','--verify','--strict',exe],check=True)

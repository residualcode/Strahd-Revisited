"""Private ARM64 build from a clean source tree. No downloads or game data."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import shutil
import subprocess

native = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sdk', type=Path, required=True, help='SDL3 prefix with include and lib')
parser.add_argument('--out', type=Path, required=True, help='new output directory')
parser.add_argument('--tests', nargs='*', default=[])
parser.add_argument('--build-id', choices=('BETA04','FIX004','FIX005','0.3.0-beta.1 RC4'), default='0.3.0-beta.1 RC4')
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
    if (native/'assets'/asset).is_file():
        shutil.copy2(native/'assets'/asset, bin_dir/asset)
os.environ.update(TMPDIR=str(obj), CLANG_MODULE_CACHE_PATH=str(obj/'modules'))
flags = ['clang','-std=c99','-O2','-Wall','-Wextra','-UNDEBUG',
         '-DMISTENGINE_COCOA_EDIT_MENU','-I',native/'src','-I',native/'tests',
         '-I',sdk/'include',f'-DMIST_COMBAT_BUILD="{args.build_id}"']
sources = [native/name for name in re.findall(r'(?:src|vendor/emu8950)/\w+\.c\b',
                                               (native/'CMakeLists.txt').read_text())]
sources.append(native/'src/setup_macos.m')
if len(set(p.stem for p in sources)) != len(sources) or len(sources) != 51:
    parser.error('review the CMake source list')

def compile_file(p):
    subprocess.run([*flags,'-c',p,'-o',obj/(p.stem+'.o')], check=True)

def link(t):
    files = []
    omit = set()
    if t != 'MistEngine':
        if not re.fullmatch(r'\w+',t):
            parser.error('invalid test name')
        test = native/'tests'/('test_'+t+'.c')
        files.append(test)
        omit = {'unified'} | set(re.findall(r'#include "\.\./src/(\w+)\.c"',test.read_text()))
        if t != 'unified':
            omit.add('main')
        if t not in ('unified','stone') and not t.startswith('men'):
            omit.update(p.stem for p in sources if p.stem.startswith(('men_','stone')))
    files.extend(obj/(p.stem+'.o') for p in sources if p.stem not in omit)
    subprocess.run([*flags,*files,'-framework','AppKit',lib,
                    '-Wl,-rpath,@executable_path/../Frameworks','-o',bin_dir/t],check=True)

with concurrent.futures.ThreadPoolExecutor(2) as pool:
    list(pool.map(compile_file,sources))
    link('MistEngine')
    subprocess.run(['codesign','--force','--sign','-','--identifier','MistEngine',
                    '--timestamp=none',bin_dir/'MistEngine'],check=True)
    list(pool.map(link,args.tests))

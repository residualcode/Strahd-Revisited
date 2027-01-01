"""Cross-build in the source root. Pass SDL include, import library and compiled RC."""
from pathlib import Path
import re
import subprocess
import sys
include,library,resource=sys.argv[1:]
n=Path('native')
units=[n/p for p in re.findall(r'(?:src|vendor/emu8950)/\w+\.c\b',(n/'CMakeLists.txt').read_text())]
if len(units)!=50: sys.exit("Unexpected CMake inventory")
import shutil
effects=[n/'assets'/p for p in ['midnight-bell.wav','woodland-rain.wav']]
for path in effects:
    if not path.is_file(): sys.exit(f"Missing required effect {path}")
subprocess.run([sys.executable,'-m','ziglang','cc','-target','x86_64-windows-gnu',
                '-std=c99','-ffile-prefix-map='+str(Path.cwd())+'=.','-DMIST_COMBAT_BUILD="v0.3.0-beta.2"','-O2','-Wall','-Wextra','-g0','-s',
                '-Wl,--subsystem,windows','-I',include,'-I',n/'src','-I',n/'vendor/emu8950',
                *units,resource,library,'-o','MistEngine.exe'],check=True)
for path in effects: shutil.copyfile(path,path.name)

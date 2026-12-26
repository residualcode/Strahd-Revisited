"""Cross-build in the source root. Pass SDL include, import library and compiled RC."""
from pathlib import Path
import re
import subprocess
import sys
include,library,resource=sys.argv[1:]
n=Path('native')
units=[n/p for p in re.findall(r'(?:src|vendor/emu8950)/\w+\.c\b',(n/'CMakeLists.txt').read_text())]
assert len(units)==50
subprocess.run([sys.executable,'-m','ziglang','cc','-target','x86_64-windows-gnu',
                '-std=c99','-DMIST_COMBAT_BUILD="0.3.0-beta.1 RC4"','-O2','-Wall','-Wextra','-g0','-s',
                '-Wl,--subsystem,windows','-I',include,'-I',n/'src','-I',n/'vendor/emu8950',
                *units,resource,library,'-o','MistEngine.exe'],check=True)

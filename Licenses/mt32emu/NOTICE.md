# Optional libmt32emu support

Strahd Revisited can load a user-provided, interface-compatible
libmt32emu shared library. The engine bundle includes these notices
and does not include that library or any Roland ROM.

The verified upstream source is [Munt libmt32emu 2.8.6](https://github.com/munt/munt/tree/91d2205eb8f2591d177b257b92e2c75f830508de/mt32emu),
copyright the authors listed in [AUTHORS.txt](AUTHORS.txt), distributed
under the GNU Lesser General Public License, version 2.1 or later.
[LGPL 2.1](COPYING.LESSER.txt) · [GPL 2.0](COPYING.txt)

The local `native/src/munt_abi.h` adapts a subset of the pinned upstream
declarations. It carries the upstream copyright and is provided under
LGPL-2.1-or-later. [C type definitions](https://github.com/munt/munt/blob/91d2205eb8f2591d177b257b92e2c75f830508de/mt32emu/src/c_interface/c_types.h) ·
[C API declarations](https://github.com/munt/munt/blob/91d2205eb8f2591d177b257b92e2c75f830508de/mt32emu/src/c_interface/c_interface.h)

The runtime library remains replaceable using `--roland-library PATH`.
When distributing a copy of the library, preserve the notices and
provide the exact corresponding source with any distributed changes
and the build instructions. The license permits debugging modifications
to the library and substituting an interface-compatible build.

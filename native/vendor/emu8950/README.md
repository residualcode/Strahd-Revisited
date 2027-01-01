# emu8950

Source is pinned to [emu8950 commit 994824869af571414e75f2f6c17421f9df8e3d20](https://github.com/digital-sound-antiques/emu8950/tree/994824869af571414e75f2f6c17421f9df8e3d20).
The two C translation units and their headers are distributed under the
[MIT license](../../../Licenses/emu8950-LICENSE.txt). The macOS bundle includes the same notice.

Local changes mark unused compatibility parameters, handle partial
allocation failures, double signed samples without shifting negative values and reuse the configured rate converter across
chip resets. Strahd Revisited uses YM3812 mode. Instrument patches are
loaded at runtime from the user's original `SAMPLE.AD`.

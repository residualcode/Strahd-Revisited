# Component notices

Keep these notices and the Licenses directory with every copy. The project MIT text in LICENSE.txt applies to authorized MistEngine contributions. Original game material and Roland ROMs are excluded.

- SDL3 3.4.18 runtime, zlib licence, SDL3-LICENSE.txt.
- Modified emu8950 and emuadpcm, MIT, emu8950-LICENSE.txt. The engine adjusts error handling, signed arithmetic and rate conversion. Instrument patches come from player data.
- Enhanced dialogue uses rasterized Noto Serif Regular 2.015. See NotoSerif-OFL.txt for SIL Open Font License 1.1.
- The adapted optional Munt C interface is LGPL-2.1-or-later. See mt32emu/NOTICE.md, AUTHORS.txt, COPYING.LESSER.txt and COPYING.txt. Users may replace the separately loaded compatible library and debug modifications. No Munt implementation or ROM is included. Matching source and rebuild instructions accompany this release in the source ZIP.

System frameworks and the operating system runtime are supplied by the platform. Proprietary files must be provided separately by the player.

## Environmental audio

Some environmental sound effects were generated using OpenAI Sound and edited for MistEngine.

The two effects are woodland-rain.wav and midnight-bell.wav. Music, instrument patches, speech and original game effects come from the player's own game data.

## Artwork

### Transformation portraits

The Wolf, Raven and Adder portraits in The Old Ways were adapted from images generated with OpenAI’s ChatGPT. The project converted them to indexed colour and refined individual pixels.

### Companion scene

The Enhanced companion scene uses cinematic frames and other artwork from your installed copy of the game. MistEngine composes the scene during playback.

## Source and credits

The source archive identifies the modified emu8950 and emuadpcm sources in native/vendor/emu8950/README.md. The optional interface is based on Munt libmt32emu 2.8.6. See Licenses/mt32emu/NOTICE.md for its source and credits.

The original games, their names, characters and settings belong to their respective rights holders. MistEngine is an independent project. The project licence grants no rights to the original games.

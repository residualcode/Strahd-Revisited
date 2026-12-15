#ifndef STRAHD_ROLAND_H
#define STRAHD_ROLAND_H

#include "original_data.h"

#include "xmidi.h"

typedef struct RolandMusic RolandMusic;

RolandMusic *roland_create(const OriginalTables *original, bool cm32l, const char *rom_dir, const char *library, unsigned rate,
                           char *error, size_t error_size);
const char *roland_description(const RolandMusic *music);
void roland_destroy(RolandMusic *music);
bool roland_start(RolandMusic *music, XmidiSequence sequence);
void roland_tempo(RolandMusic *music, unsigned percent);
bool roland_active(const RolandMusic *music);
size_t roland_render(RolandMusic *music, int16_t *pcm, size_t frames);

#endif

#ifndef STRAHD_MUSIC_H
#define STRAHD_MUSIC_H

#include "xmidi.h"

typedef struct FmMusic FmMusic;

typedef struct {
    uint8_t pitch, modulator[5], feedback, carrier[5];
    bool present;
} FmPatch;

enum { FM_PROGRAMS = 128, FM_BANKS = 3 };
typedef struct { FmPatch patches[FM_BANKS][FM_PROGRAMS]; } FmBank;

bool fm_read_bank(FmBank *bank, const uint8_t *bytes, size_t size);
const FmPatch *fm_patch(const FmBank *bank, unsigned bank_number, unsigned program);
FmMusic *fm_create(const GameData *game, unsigned rate);
void fm_destroy(FmMusic *music);
bool fm_start(FmMusic *music, XmidiSequence sequence);
void fm_tempo(FmMusic *music, unsigned percent);
bool fm_active(const FmMusic *music);
size_t fm_render(FmMusic *music, int16_t *pcm, size_t frames);

#endif

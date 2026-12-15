#include "music.h"
#include "../vendor/emu8950/emu8950.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    FM_CLOCK = 3579545, FM_VOICES = 9, MAX_TIMBRE_BYTES = 65536
};

typedef struct {
    unsigned program, bank, volume, expression, bend, modulation;
    bool sustain;
} FmChannel;

typedef struct {
    const FmPatch *patch;
    uint64_t age;
    uint8_t channel, key, velocity, pitch_reg;
    bool active, released;
} FmVoice;

struct FmMusic {
    OPL *opl;
    FmBank bank;
    XmidiClock clock;
    FmChannel channels[16];
    FmVoice voices[FM_VOICES];
    uint64_t age;
    unsigned rate;
};

static const uint8_t operator_slot[FM_VOICES] = {0,1,2,8,9,10,16,17,18};
static const uint8_t operator_register[5] = {0x20,0x40,0x60,0x80,0xe0};

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int bank_index(unsigned number) {
    if (number == 127) return 2;
    return number < 2 ? (int)number : -1;
}

bool fm_read_bank(FmBank *bank, const uint8_t *bytes, size_t size) {
    if (!bytes || size > MAX_TIMBRE_BYTES) return false;
    size_t index = 0;
    while (size-index >= 2 && bytes[index] != 255 && bytes[index+1] != 255) {
        if (size-index < 6 || index/6 == FM_BANKS*FM_PROGRAMS) return false;
        index += 6;
    }
    if (!index || size-index < 2 || bytes[index] != 255 || bytes[index+1] != 255) return false;
    FmBank next = {0};
    for (size_t cursor = 0; cursor < index; cursor += 6) {
        unsigned program = bytes[cursor];
        int slot = bank_index(bytes[cursor+1]);
        size_t patch = le32(bytes+cursor+2);
        if (program >= FM_PROGRAMS || slot < 0 || patch < index+2 || patch > size || size-patch < 14
            || bytes[patch] != 14 || bytes[patch+1] || bytes[patch+2] > 127
            || next.patches[slot][program].present) return false;
        FmPatch *out = &next.patches[slot][program];
        out->pitch = bytes[patch+2];
        memcpy(out->modulator, bytes+patch+3, sizeof(out->modulator));
        out->feedback = bytes[patch+8];
        memcpy(out->carrier, bytes+patch+9, sizeof(out->carrier));
        out->present = true;
    }
    *bank = next;
    return true;
}

const FmPatch *fm_patch(const FmBank *bank, unsigned bank_number, unsigned program) {
    int index = bank_index(bank_number);
    if (index < 0 || program >= FM_PROGRAMS || !bank->patches[index][program].present) return NULL;
    return &bank->patches[index][program];
}

static bool load_bank(FmBank *bank, const GameData *game) {
    char filename[8192];
    int length = snprintf(filename, sizeof(filename), "%s/SAMPLE.AD", game->directory);
    if (length < 0 || (size_t)length >= sizeof(filename)) return false;
    FILE *file = gd_open_file(filename);
    if (!file) return false;
    uint8_t *bytes = malloc(MAX_TIMBRE_BYTES+1);
    size_t count = bytes ? fread(bytes, 1, MAX_TIMBRE_BYTES+1, file) : 0;
    bool ok = count && !ferror(file) && fm_read_bank(bank, bytes, count);
    if (fclose(file)) ok = false;
    free(bytes);
    return ok;
}

FmMusic *fm_create(const GameData *game, unsigned rate) {
    if (rate < 4000 || rate > 96000) return NULL;
    FmMusic *music = calloc(1, sizeof(*music));
    if (!music) return NULL;
    if (!load_bank(&music->bank, game)) { free(music); return NULL; }
    music->opl = OPL_new(FM_CLOCK, rate);
    if (!music->opl) { free(music); return NULL; }
    music->rate = rate;
    OPL_setChipType(music->opl, 2);
    return music;
}

void fm_destroy(FmMusic *music) {
    if (!music) return;
    OPL_delete(music->opl);
    free(music);
}

static FmChannel default_channel(void) {
    return (FmChannel){.volume = 100, .expression = 127, .bend = 8192};
}

bool fm_start(FmMusic *music, XmidiSequence sequence) {
    music->clock = (XmidiClock){0};
    if (sequence.timbre_count && !sequence.timbres) return false;
    for (unsigned i = 0; i < sequence.timbre_count; ++i)
        if (!fm_patch(&music->bank, sequence.timbres[i*2+1], sequence.timbres[i*2])) return false;
    if (!xmidi_clock_start(&music->clock, sequence, music->rate)) return false;
    OPL_reset(music->opl);
    OPL_writeReg(music->opl, 1, 0x20); /* YM3812 waveform selection. */
    memset(music->voices, 0, sizeof(music->voices));
    for (unsigned i = 0; i < 16; ++i) music->channels[i] = default_channel();
    music->age = 0;
    return true;
}

void fm_tempo(FmMusic *music, unsigned percent) {
    if (music) xmidi_clock_tempo(&music->clock, percent);
}

bool fm_active(const FmMusic *music) { return music && xmidi_clock_active(&music->clock); }

static unsigned level(uint8_t base, const FmVoice *voice, const FmChannel *channel) {
    unsigned scale = voice->velocity*channel->volume*channel->expression;
    unsigned attenuation = scale ? (unsigned)lround(-8.0*log2(scale/(127.0*127.0*127.0))) : 63;
    unsigned total = (base & 63)+attenuation;
    return (base & 192) | (total < 63 ? total : 63);
}

static void voice_volume(FmMusic *music, unsigned i) {
    FmVoice *voice = &music->voices[i];
    const FmPatch *patch = voice->patch;
    const FmChannel *channel = &music->channels[voice->channel];
    unsigned slot = operator_slot[i];
    OPL_writeReg(music->opl, 0x40+slot, patch->feedback & 1
                 ? (uint8_t)level(patch->modulator[1], voice, channel) : patch->modulator[1]);
    OPL_writeReg(music->opl, 0x43+slot, (uint8_t)level(patch->carrier[1], voice, channel));
}

static void voice_modulation(FmMusic *music, unsigned i) {
    FmVoice *voice = &music->voices[i];
    const FmPatch *patch = voice->patch;
    unsigned vibrato = music->channels[voice->channel].modulation >= 64 ? 0x40 : 0;
    OPL_writeReg(music->opl, 0x20+operator_slot[i], (uint8_t)(patch->modulator[0] | vibrato));
    OPL_writeReg(music->opl, 0x23+operator_slot[i], (uint8_t)(patch->carrier[0] | vibrato));
}

static void voice_pitch(FmMusic *music, unsigned i) {
    FmVoice *voice = &music->voices[i];
    const FmChannel *channel = &music->channels[voice->channel];
    double note = voice->channel == 9 ? voice->patch->pitch : voice->key;
    note += ((int)channel->bend-8192)/4096.0; /* Default two-semitone MIDI bend range. */
    int block = (int)floor(note/12)-1;
    if (block < 0) block = 0;
    if (block > 7) block = 7;
    double frequency = 440.0*exp2((note-69.0)/12.0);
    unsigned fnum = (unsigned)lround(ldexp(frequency*72/FM_CLOCK, 20-block));
    if (fnum > 1023) fnum = 1023;
    voice->pitch_reg = (uint8_t)((unsigned)block << 2 | fnum >> 8);
    OPL_writeReg(music->opl, 0xa0+i, (uint8_t)fnum);
    OPL_writeReg(music->opl, 0xb0+i, (uint8_t)(0x20 | voice->pitch_reg));
}

static void voice_off(FmMusic *music, unsigned i) {
    OPL_writeReg(music->opl, 0xb0+i, music->voices[i].pitch_reg);
    music->voices[i].active = false;
}

static void note_on(FmMusic *music, unsigned channel, uint8_t key, uint8_t velocity) {
    FmChannel *state = &music->channels[channel];
    const FmPatch *patch = channel == 9 ? fm_patch(&music->bank, 127, key)
                                      : fm_patch(&music->bank, state->bank, state->program);
    if (!patch) return;
    unsigned index = 0;
    for (unsigned i = 0; i < FM_VOICES; ++i) {
        if (!music->voices[i].active) { index = i; break; }
        if (music->voices[i].age < music->voices[index].age) index = i;
    }
    if (music->voices[index].active) voice_off(music, index);
    music->voices[index] = (FmVoice){.patch = patch, .age = ++music->age, .channel = (uint8_t)channel,
                                    .key = key, .velocity = velocity, .active = true};
    unsigned slot = operator_slot[index];
    for (unsigned i = 2; i < sizeof(operator_register); ++i) {
        OPL_writeReg(music->opl, operator_register[i]+slot, patch->modulator[i]);
        OPL_writeReg(music->opl, operator_register[i]+slot+3, patch->carrier[i]);
    }
    OPL_writeReg(music->opl, 0xc0+index, patch->feedback);
    voice_volume(music, index);
    voice_modulation(music, index);
    voice_pitch(music, index);
}

static void note_off(FmMusic *music, unsigned channel, unsigned key) {
    unsigned index = FM_VOICES;
    for (unsigned i = 0; i < FM_VOICES; ++i) {
        FmVoice *voice = &music->voices[i];
        if (voice->active && !voice->released && voice->channel == channel && voice->key == key
            && (index == FM_VOICES || voice->age < music->voices[index].age)) index = i;
    }
    if (index == FM_VOICES) return;
    if (music->channels[channel].sustain) music->voices[index].released = true;
    else voice_off(music, index);
}

static void control(FmMusic *music, unsigned channel, unsigned controller, unsigned value) {
    FmChannel *state = &music->channels[channel];
    switch (controller) {
    case 0: case 114: state->bank = value; return;
    case 1: state->modulation = value; break;
    case 7: state->volume = value; break;
    case 11: state->expression = value; break;
    case 64: state->sustain = value >= 64; break;
    case 121:
        state->bend = 8192;
        state->expression = 127;
        state->modulation = 0;
        state->sustain = false;
        break;
    case 120: case 123: break;
    default: return;
    }
    for (unsigned i = 0; i < FM_VOICES; ++i) {
        FmVoice *voice = &music->voices[i];
        if (!voice->active || voice->channel != channel) continue;
        if (controller == 120 || controller == 123 || (voice->released && !state->sustain))
            voice_off(music, i);
        else if (controller == 7 || controller == 11) voice_volume(music, i);
        else if (controller == 1) voice_modulation(music, i);
        else if (controller == 121) {
            voice_volume(music, i);
            voice_modulation(music, i);
            voice_pitch(music, i);
        }
    }
}

static void dispatch(void *synth, XmidiEvent event) {
    FmMusic *music = synth;
    unsigned channel = event.status & 15;
    switch (event.status & 0xf0) {
    case 0x80: note_off(music, channel, event.first); break;
    case 0x90:
        if (event.second) note_on(music, channel, event.first, event.second);
        else note_off(music, channel, event.first);
        break;
    case 0xb0: control(music, channel, event.first, event.second); break;
    case 0xc0: music->channels[channel].program = event.first; break;
    case 0xe0:
        music->channels[channel].bend = event.first | (unsigned)event.second << 7;
        for (unsigned i = 0; i < FM_VOICES; ++i)
            if (music->voices[i].active && music->voices[i].channel == channel) voice_pitch(music, i);
        break;
    default: break;
    }
}

static void finish(void *synth) {
    FmMusic *music = synth;
    for (unsigned i = 0; i < FM_VOICES; ++i) voice_off(music, i);
}

static void render_pcm(void *synth, int16_t *pcm, size_t frames) {
    FmMusic *music = synth;
    for (size_t i = 0; i < frames; ++i) {
        int32_t stereo[2];
        OPL_calcStereo(music->opl, stereo);
        int32_t value = (stereo[0]+stereo[1])/2;
        if (value > INT16_MAX) value = INT16_MAX;
        if (value < INT16_MIN) value = INT16_MIN;
        pcm[i] = (int16_t)value;
    }
}

size_t fm_render(FmMusic *music, int16_t *pcm, size_t frames) {
    static const XmidiOutput output = {dispatch, finish, render_pcm};
    return music ? xmidi_clock_render(&music->clock, &output, music, pcm, frames) : 0;
}

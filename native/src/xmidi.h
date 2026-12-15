#ifndef STRAHD_XMIDI_H
#define STRAHD_XMIDI_H

#include "game_data.h"

enum { XMIDI_HZ = 120, XMIDI_NOTES = 64, XMIDI_LOOPS = 4 };

typedef struct {
    const uint8_t *events, *timbres;
    size_t length;
    unsigned timbre_count;
    bool branches;
} XmidiSequence;

typedef struct {
    const uint8_t *payload;
    size_t payload_size;
    uint32_t delay, duration;
    uint8_t status, first, second;
} XmidiEvent;

typedef struct {
    uint64_t tick;
    XmidiEvent event;
    bool generated;
} XmidiMessage;

typedef enum { XMIDI_MESSAGE, XMIDI_END, XMIDI_INVALID } XmidiResult;

typedef struct {
    size_t offset;
    uint64_t tick;
    uint8_t remaining;
    bool infinite;
} XmidiLoop;

typedef struct {
    uint64_t tick;
    uint8_t status, key;
} XmidiNote;

typedef struct {
    XmidiSequence sequence;
    XmidiEvent pending;
    uint64_t tick;
    size_t offset;
    XmidiNote notes[XMIDI_NOTES];
    XmidiLoop loops[XMIDI_LOOPS];
    unsigned depth;
    bool ended, invalid;
} XmidiPlayer;

enum { XMIDI_PCM_CHUNK = 256 };
typedef struct {
    XmidiPlayer player;
    XmidiMessage pending;
    uint64_t tick;
    uint64_t phase; /* Fractional tick, in units of 1/(rate*100). */
    unsigned rate, tempo, tail;
    bool next;
} XmidiClock;

typedef struct {
    void (*event)(void *synth, XmidiEvent event);
    void (*finish)(void *synth);
    void (*pcm)(void *synth, int16_t *samples, size_t frames);
} XmidiOutput;

/* Views borrow from the RES5 archive. Indices are zero based. */
bool xmidi_load(const GameData *game, unsigned track, unsigned sequence,
                XmidiSequence *selected, unsigned *count);
bool xmidi_read(const XmidiSequence *sequence, size_t *offset, XmidiEvent *event);
bool xmidi_validate(const XmidiSequence *sequence);
bool xmidi_start(XmidiPlayer *player, XmidiSequence sequence);
XmidiResult xmidi_next(XmidiPlayer *player, XmidiMessage *message);
bool xmidi_clock_start(XmidiClock *clock, XmidiSequence sequence, unsigned rate);
/* Relative sequence speed. New scores start at 100. The original
   adventure uses 100..107 and other values are ignored. */
void xmidi_clock_tempo(XmidiClock *clock, unsigned percent);
bool xmidi_clock_active(const XmidiClock *clock);
size_t xmidi_clock_render(XmidiClock *clock, const XmidiOutput *output, void *synth,
                          int16_t *pcm, size_t frames);

#endif

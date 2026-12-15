#include "xmidi.h"

#include <string.h>

enum { MAX_MUSIC_BYTES = 1024*1024, MAX_EVENTS_PER_FRAME = 1024 };

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

static bool section(const uint8_t *data, size_t size, size_t *cursor, size_t *length) {
    if (size-*cursor < 8) return false;
    *length = be32(data+*cursor+4);
    *cursor += 8;
    return *length <= size-*cursor && (!(*length & 1) || *length < size-*cursor);
}

bool xmidi_load(const GameData *game, unsigned track, unsigned sequence,
                XmidiSequence *selected, unsigned *total) {
    const uint8_t *entry;
    size_t size;
    if (!gd_entry(&game->resources[5], track, &entry, &size) || size < 43 || size > MAX_MUSIC_BYTES+9
        || memcmp(entry, "EH\3", 3)
        || ((uint32_t)le16(entry+5) | (uint32_t)le16(entry+7) << 16) != size-9) return false;
    const uint8_t *music = entry+9;
    size_t length = size-9;
    if (memcmp(music, "FORM", 4) || be32(music+4) != 14 || memcmp(music+8, "XDIRINFO", 8)
        || be32(music+16) != 2 || memcmp(music+22, "CAT ", 4)
        || be32(music+26) != length-30 || memcmp(music+30, "XMID", 4)) return false;
    unsigned expected = le16(music+20), count = 0;
    XmidiSequence result = {0};
    for (size_t cursor = 34; cursor < length;) {
        size_t bytes;
        if (length-cursor < 12 || memcmp(music+cursor, "FORM", 4)
            || memcmp(music+cursor+8, "XMID", 4) || !section(music, length, &cursor, &bytes)
            || bytes < 4) return false;
        size_t end = cursor+bytes;
        cursor += 4;
        XmidiSequence form = {0};
        while (cursor < end) {
            const uint8_t *tag = music+cursor;
            size_t chunk;
            if (!section(music, end, &cursor, &chunk)) return false;
            const uint8_t *data = music+cursor;
            if (!memcmp(tag, "EVNT", 4)) {
                if (!chunk || form.events) return false;
                form.events = data;
                form.length = chunk;
            } else if (!memcmp(tag, "TIMB", 4)) {
                if (form.timbres || chunk < 2 || chunk != 2u+2u*le16(data)) return false;
                form.timbres = data+2;
                form.timbre_count = le16(data);
                for (unsigned i = 0; i < 2*form.timbre_count; ++i)
                    if (form.timbres[i] > 127) return false;
            } else if (!memcmp(tag, "RBRN", 4)) {
                if (chunk < 2 || chunk != 2u+6u*le16(data)) return false;
                form.branches = le16(data) != 0;
            }
            cursor += chunk+(chunk & 1);
        }
        if (!form.events) return false;
        if (count++ == sequence) result = form;
        cursor += bytes & 1;
    }
    if (!expected || expected != count || sequence >= count) return false;
    *selected = result;
    if (total) *total = count;
    return true;
}

static bool vlq(const XmidiSequence *sequence, size_t *offset, uint32_t *value) {
    *value = 0;
    for (unsigned n = 0; n < 4 && *offset < sequence->length; ++n) {
        uint8_t byte = sequence->events[(*offset)++];
        *value = *value << 7 | (byte & 127);
        if (byte < 128) return true;
    }
    return false;
}

bool xmidi_read(const XmidiSequence *sequence, size_t *offset, XmidiEvent *event) {
    if (!sequence->events || sequence->length > MAX_MUSIC_BYTES) return false;
    const uint8_t *bytes = sequence->events;
    size_t at = *offset;
    XmidiEvent next = {0};
    while (at < sequence->length && bytes[at] < 128) next.delay += bytes[at++];
    if (at >= sequence->length) return false;
    next.status = bytes[at++];
    if (next.status < 0xf0) {
        unsigned kind = next.status & 0xf0, arguments = kind == 0xc0 || kind == 0xd0 ? 1 : 2;
        if (arguments > sequence->length-at || bytes[at] >= 128) return false;
        next.first = bytes[at++];
        if (arguments == 2) {
            if (bytes[at] >= 128) return false;
            next.second = bytes[at++];
        }
        if (kind == 0x90 && !vlq(sequence, &at, &next.duration)) return false;
    } else {
        if (next.status == 0xff) {
            if (at >= sequence->length) return false;
            next.first = bytes[at++];
        } else if (next.status != 0xf0 && next.status != 0xf7) return false;
        uint32_t length;
        if (!vlq(sequence, &at, &length) || length > sequence->length-at) return false;
        next.payload = bytes+at;
        next.payload_size = length;
        at += length;
        if (next.status == 0xff && ((next.first == 0x2f && length) || (next.first == 0x51 && length != 3)
                                    || (next.first == 0x58 && length != 4))) return false;
    }
    *event = next;
    *offset = at;
    return true;
}

static bool end_event(XmidiEvent event) { return event.status == 0xff && event.first == 0x2f; }

bool xmidi_validate(const XmidiSequence *sequence) {
    size_t offset = 0;
    XmidiEvent event;
    while (xmidi_read(sequence, &offset, &event)) {
        if (!end_event(event)) continue;
        /* Some installed EVNT chunks include an alignment byte in their length. */
        return offset == sequence->length || (offset+1 == sequence->length && !sequence->events[offset]);
    }
    return false;
}

static bool prime(XmidiPlayer *player) {
    if (!xmidi_read(&player->sequence, &player->offset, &player->pending)
        || UINT64_MAX-player->tick < player->pending.delay) return false;
    player->tick += player->pending.delay;
    return true;
}

bool xmidi_start(XmidiPlayer *player, XmidiSequence sequence) {
    *player = (XmidiPlayer){.sequence = sequence};
    player->invalid = sequence.branches || !xmidi_validate(&sequence) || !prime(player);
    return !player->invalid;
}

static bool loop_event(XmidiPlayer *player, XmidiEvent event) {
    if ((event.status & 0xf0) != 0xb0) return true;
    if (event.first == 116) {
        if (player->depth == XMIDI_LOOPS) return false;
        player->loops[player->depth++] = (XmidiLoop){player->offset, player->tick, event.second, !event.second};
    } else if (event.first == 117 && player->depth && event.second >= 64) {
        XmidiLoop *loop = &player->loops[player->depth-1];
        if (!loop->infinite && !--loop->remaining) --player->depth;
        else {
            if (loop->tick == player->tick) return false;
            player->offset = loop->offset;
            loop->tick = player->tick;
        }
    }
    return true;
}

static bool note_event(XmidiPlayer *player, XmidiEvent event) {
    unsigned kind = event.status & 0xf0;
    unsigned off = 0x80 | (event.status & 15);
    if (kind == 0x80 || (kind == 0x90 && !event.second)) {
        /* One explicit release retires one voice. Cancel its next due
           release without stranding overlapping notes of the same key. */
        XmidiNote *next = NULL;
        for (unsigned i = 0; i < XMIDI_NOTES; ++i) {
            XmidiNote *note = &player->notes[i];
            if (note->status == off && note->key == event.first
                && (!next || note->tick < next->tick)) next = note;
        }
        if (next) next->status = 0;
    } else if (kind == 0xb0 && (event.first == 120 || event.first == 123)) {
        /* Old expirations must not cut off a new note after a channel stop. */
        for (unsigned i = 0; i < XMIDI_NOTES; ++i)
            if (player->notes[i].status == off) player->notes[i].status = 0;
    } else if (kind == 0x90) {
        uint32_t duration = event.duration ? event.duration : 1;
        if (UINT64_MAX-player->tick < duration) return false;
        for (unsigned i = 0; i < XMIDI_NOTES; ++i) {
            if (player->notes[i].status) continue;
            player->notes[i] = (XmidiNote){player->tick+duration, (uint8_t)(0x80 | (event.status & 15)), event.first};
            return true;
        }
        return false;
    }
    return true;
}

XmidiResult xmidi_next(XmidiPlayer *player, XmidiMessage *message) {
    if (player->invalid) return XMIDI_INVALID;
    if (player->ended) return XMIDI_END;
    bool end = end_event(player->pending);
    XmidiNote *release = NULL;
    uint64_t when = player->tick;
    for (unsigned i = 0; i < XMIDI_NOTES; ++i) {
        XmidiNote *note = &player->notes[i];
        if (!note->status) continue;
        uint64_t tick = end && note->tick > player->tick ? player->tick : note->tick;
        if (tick <= when && (!release || tick < when)) { release = note; when = tick; }
    }
    if (release) {
        *message = (XmidiMessage){.tick = when, .event = {.status = release->status, .first = release->key},
                                  .generated = true};
        release->status = 0;
        return XMIDI_MESSAGE;
    }
    XmidiEvent event = player->pending;
    *message = (XmidiMessage){.tick = player->tick, .event = event};
    if (end) player->ended = true;
    else if (!loop_event(player, event) || !note_event(player, event) || !prime(player)) {
        player->invalid = true;
        return XMIDI_INVALID;
    }
    return XMIDI_MESSAGE;
}

bool xmidi_clock_start(XmidiClock *clock, XmidiSequence sequence, unsigned rate) {
    *clock = (XmidiClock){.rate = rate, .tempo = 100};
    clock->next = rate >= XMIDI_HZ && xmidi_start(&clock->player, sequence)
        && xmidi_next(&clock->player, &clock->pending) == XMIDI_MESSAGE;
    return clock->next;
}

void xmidi_clock_tempo(XmidiClock *clock, unsigned percent) {
    if (percent >= 100 && percent <= 107) clock->tempo = percent;
}

bool xmidi_clock_active(const XmidiClock *clock) {
    return clock->next || clock->tail;
}

size_t xmidi_clock_render(XmidiClock *clock, const XmidiOutput *output, void *synth,
                          int16_t *pcm, size_t frames) {
    /* The DOS relative tempo request changes event spacing, not pitch.
       A fixed denominator preserves sub-tick time across tempo changes. */
    const uint64_t period = (uint64_t)clock->rate * 100;
    const unsigned step = XMIDI_HZ * clock->tempo;
    size_t produced = 0;
    while (produced < frames && xmidi_clock_active(clock)) {
        unsigned events = 0;
        while (clock->next && clock->pending.tick <= clock->tick) {
            output->event(synth, clock->pending.event);
            clock->next = xmidi_next(&clock->player, &clock->pending) == XMIDI_MESSAGE;
            /* The budget limits simultaneous events only. An event due
               on a future frame belongs to the next dispatch batch. */
            if (++events == MAX_EVENTS_PER_FRAME && clock->next && clock->pending.tick <= clock->tick) {
                clock->player.invalid = true;
                clock->next = false;
            }
            if (!clock->next) {
                output->finish(synth);
                clock->tail = clock->rate/4;
            }
        }
        unsigned count = frames-produced < XMIDI_PCM_CHUNK ? (unsigned)(frames-produced) : XMIDI_PCM_CHUNK;
        if (clock->next) {
            /* Render up to, but not including, the frame where the next event is due. */
            uint64_t delta = clock->pending.tick-clock->tick;
            if (delta <= (clock->phase+count*step)/period)
                count = (unsigned)((delta*period-clock->phase+step-1)/step);
        } else {
            if (count > clock->tail) count = clock->tail;
            clock->tail -= count;
        }
        output->pcm(synth, pcm+produced, count);
        produced += count;
        clock->phase += count*step;
        clock->tick += clock->phase/period;
        clock->phase %= period;
    }
    return produced;
}

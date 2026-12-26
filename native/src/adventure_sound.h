/* Game rules only. Called from the foreground adventure loop, never SDL.
   Keep the DOS presentation draws independent of saved campaign randomness. */
/* C+1ef7c. Absolute RES6 IDs. Return -1 for silent areas. */
static int ambient_sample(App *a) {
    bool night = a->campaign.hour <= 4 || a->campaign.hour >= 21;
    switch (a->level) {
    case 0: return 18+sound_draw(a,2);
    case 1: return 15;
    case 2: return 16+sound_draw(a,2);
    case 3: return 24+sound_draw(a,2);
    case 4: return 26+sound_draw(a,2);
    case 5: return 38+sound_draw(a,4);
    case 6: return 34+sound_draw(a,4);
    case 8: return (night ? 22 : 20)+sound_draw(a,2);
    case 9: case 23: case 24: case 25: case 26: case 31:
        return (night ? 4 : 1)+sound_draw(a,3);
    case 11: return (night ? 11 : 7)+sound_draw(a,4);
    case 12: case 13: case 14: return 28+sound_draw(a,3);
    case 16: case 17: return 42+sound_draw(a,4);
    case 22: return 0;
    case 28: case 29: return 32+sound_draw(a,3);
    default: return -1;
    }
}

/* C+2b1bc scans the actor records, without a line-of-sight test. */
static unsigned sound_distance(const App *a) {
    unsigned distance = 15;
    const NpcArea *area = active_npcs(a);
    for (unsigned i = 0; i < a->map.placement_count; ++i) {
        const GdPlacement *p = &a->map.placements[i];
        if (p->kind != GD_PLACEMENT_NPC) continue;
        if ((p->type_id >= 34 && p->type_id != 80) || p->type_id == 8 || p->hidden || !p->in_bounds)
            continue;
        if (area && i < area->count && area->actors[i].def.supported
            && !npc_present(&area->actors[i],a->level,p->type_id,area->entry_hour)) continue;
        double dx = fabs(a->x-p->x_fixed/65536.0), dy = fabs(a->y-p->y_fixed/65536.0);
        unsigned delta = (unsigned)floor(fmax(dx,dy)+0.5);
        if (delta < distance) distance = delta;
    }
    return distance;
}

static void adventure_sound(App *a, double dt) {
    if (a->talk_sound.active || !a->campaign.active || !a->audio.enabled || a->dialogue.stage != DIALOGUE_CLOSED
        || a->pending_cinematic || !isfinite(dt) || dt <= 0) return;
    /* C+201f7 waits two BIOS ticks. Bound catch-up after host stalls. */
    const double interval = ENCOUNTER_SECONDS;
    a->sound_elapsed += fmin(dt,interval);
    if (a->sound_elapsed < interval) return;
    a->sound_elapsed -= interval;
    bool fighting = a->campaign.combat_tick < a->combat_score_until
        && a->audio.music_track == a->map.music_track;
    audio_proximity(&a->audio,&a->game,fighting ? 1 : sound_distance(a));
    if (sound_draw(a,1000) == 999) {
        int sample = ambient_sample(a);
        if (sample >= 0) audio_event(&a->audio,"ambient",(unsigned)sample,255,1,6);
    }
}

/* Only observe committed dialogue. Keep a recruitment interlude from
   restarting a response. Returning to a different area owns its score. */
static void dialogue_sound(App *a) {
    Audio *s = &a->audio;
    if (!s->enabled) return;
    Dialogue *d = &a->dialogue;
    bool talking = d->stage != DIALOGUE_CLOSED && (d->words || (d->party_portrait && d->voice_count));
    if (a->talk_sound.active && (!talking || d->conversation != a->talk_sound.conversation)) {
        if (a->joining_reply.words && a->joining_reply.stage == DIALOGUE_REPLY) {
            audio_cancel_speech(s);
            return;
        }
        a->talk_sound.active = false;
        audio_cancel_speech(s);
        if (a->level == a->talk_sound.area && a->talk_sound.conversation != 28
            && a->talk_sound.score && s->music_track == a->talk_sound.score-1) {
            if (a->talk_sound.track == AUDIO_NO_TRACK) audio_stop(s);
            else {
                audio_select_sequence(s,&a->game,a->talk_sound.track,a->talk_sound.sequence);
                audio_controls(s,a->talk_sound.gain,a->talk_sound.tempo);
            }
        }
    }
    if (!talking) return;
    if (!a->talk_sound.active) {
        a->talk_sound.active = true;
        a->talk_sound.area = a->level;
        a->talk_sound.score = 0;
        a->talk_sound.line = UINT32_MAX;
        a->talk_sound.conversation = d->conversation;
        a->talk_sound.track = s->music_track;
        a->talk_sound.sequence = s->music_sequence;
        a->talk_sound.gain = s->gain;
        a->talk_sound.tempo = s->tempo;
    }
    if (a->talk_sound.score != d->score) {
        a->talk_sound.score = d->score;
        if (d->score) {
            audio_select_music(s,&a->game,d->score-1);
            if (s->music_track == d->score-1) audio_controls(s,55,100);
        }
    }
    if (a->talk_sound.line != d->line) {
        a->talk_sound.line = d->line;
        a->talk_sound.next = 0;
        audio_cancel_speech(s);
    }
    if (a->talk_sound.next < d->voice_count && s->span >= s->voice.count) {
        unsigned clip=d->voices[a->talk_sound.next++];
        /* DOS +17961 issues logical cues 50..53. On the Strahd CD the four
           matching performances start at RES10 97 (INIT speech base +49).
           Keep the script cue and single random draw intact. */
        if (d->party_portrait && d->text_id>=351 && d->text_id<=354 &&
            clip==a->game.speech_base+50+(d->text_id-351)) --clip;
        audio_speech(s,&a->game,clip);
    }
}

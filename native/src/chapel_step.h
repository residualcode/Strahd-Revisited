/* C+b8 and C+18cd1. Conversation 9 has two entry points and no speaker
   placement. Save/load must not replay arrival or award the key again. */
static void chapel_offer(App *a) {
    Campaign *party = &a->campaign;
    if (!party->active || !campaign_party_alive(party) || a->dialogue.stage != DIALOGUE_CLOSED) return;
    bool returning = campaign_flag(party,32);
    if (a->level == 8 && !returning) return;
    if (campaign_flag(party,61)) {
        if (a->level == 8) campaign_clear_flag(party,32);
        return;
    }
    if (!returning && campaign_flag(party,60)) return;
    if (!dialogue_open_for_party(&a->dialogue,&a->game,9,party)) {
        say(a,"DIALOGUE UNAVAILABLE. CHECK THE ORIGINAL MEDIA");
        return;
    }
    a->talk.pointer_x = a->talk.pointer_y = -1;
    a->dialogue_speaker = UINT32_MAX;
    a->dialogue_level = a->level;
    a->dialogue.place_items = place_dialogue_items;
    a->dialogue.context = a;
    a->message_time = 0;
    format_party_dialogue(a);
}

/* C+2dd32 enters the plate on arrival as well as on a later step. */
static void chapel_arrival(App *a) {
    if (a->level == 8) {
        chapel_offer(a);
    } else if (a->level == 10 && (int)a->x == 22 && (int)a->y == 93) {
        const GdCellEvent *e = gd_cell_event(&a->map,22,93);
        const uint8_t *actions;
        unsigned count;
        if (e && e->raw[0] == 3 && (e->raw[1] & 4) && e->raw[2] == 3
            && gd_area_actions(&a->game,10,3,&actions,&count)
            && count == 1 && actions[0] == 11 && actions[3] == 12)
            chapel_offer(a);
    }
}

static void chapel_finish(App *a) {
    Campaign *party = &a->campaign;
    bool changed = false;
    if (campaign_flag(party,32)) {
        campaign_set_flag(party,61);
        campaign_clear_flag(party,60);
        if (a->level == 8) campaign_clear_flag(party,32);
        for (unsigned i = 0; i < campaign_size(party); ++i) {
            CampaignMember *member = &party->party[i];
            if (member->portrait_offset >= 2*PORTRAIT_SEX_STRIDE) {
                member->portrait_offset -= 2*PORTRAIT_SEX_STRIDE;
                member->haunted = false;
                changed = true;
            }
        }
    } else {
        /* C+131 prefers living founders. The fallback name exclusions
           at D+4, +16 and +28 correspond to roster indices 5, 8 and 4.
           The 0x100 portrait bank already travels with each saved member. */
        campaign_set_flag(party,60);
        unsigned selected=PARTY_CAPACITY;
        for (unsigned i = 0; i < campaign_size(party); ++i) {
            if (party->party[i].hp <= 0) continue;
            unsigned id=party->companion[i];
            if (!id) { selected=i; break; }
            if (selected == PARTY_CAPACITY && id!=6 && id!=9 && id!=5) selected=i;
        }
        if (selected < PARTY_CAPACITY) {
            CampaignMember *member = &party->party[selected];
            if (member->portrait_offset >= 0 && member->portrait_offset < 2*PORTRAIT_SEX_STRIDE) {
                member->portrait_offset += 2*PORTRAIT_SEX_STRIDE;
                changed = true;
            }
        }
    }
    if (changed && !a->no_hud && !hud_load(&a->hud,&a->game,party,a->palette)) hud_free(&a->hud);
}

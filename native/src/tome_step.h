#ifndef STRAHD_TOME_STEP_H
#define STRAHD_TOME_STEP_H

/* C+0x25815 checks the visible cell for type 57. */
static bool tome_visible(App *a, unsigned index) {
    const GdPlacement *p = &a->map.placements[index];
    if (p->kind != GD_PLACEMENT_NPC || p->type_id != 57 || p->hidden || !p->in_bounds
        || a->hide_original_entities) return false;
    return quest_cell_visible(a,p->x_fixed>>16,p->y_fixed>>16);
}

static bool read_tome(App *a, SDL_Window *window, unsigned member, unsigned slot) {
    if (member >= campaign_size(&a->campaign) || (slot != HAND_RIGHT && slot != HAND_LEFT)) return false;
    const CampaignMember *pc = &a->campaign.party[member];
    if (pc->inventory[slot] != 53) return false;
    if (pc->hp <= 0 || pc->hand_ready[slot-HAND_RIGHT] > a->campaign.combat_tick) {
        say(a,"HAND UNAVAILABLE");
        return true;
    }
    /* C+0x257cf and C+0x257e2 both test bit 2. Page 100 is accepted,
       but its bit 3 is never a prerequisite for the transformation. */
    if (campaign_flag(&a->campaign,44)) { say(a,"THE TOME HAS BEEN READ"); return true; }
    for (unsigned i = 0; i < 3; ++i)
        if (!campaign_flag(&a->campaign,i)) { say(a,"THE TOME IS MISSING PAGES"); return true; }
    unsigned index = 0;
    if (a->level == 1) {
        while (index < a->map.placement_count && !tome_visible(a,index)) ++index;
    }
    if (a->level != 1 || index == a->map.placement_count) {
        say(a,"NO ONE IN VIEW TO HEAR THE TOME");
        return true;
    }
    Dialogue d = {0};
    Campaign draft = a->campaign;
    campaign_set_flag(&draft,44);
    if (!dialogue_open_for_party(&d,&a->game,23,&draft) || d.stage != DIALOGUE_REPLY) {
        say(a,"DIALOGUE UNAVAILABLE. CHECK RES9");
        return true;
    }
    if (a->inventory_open) close_inventory(a,window);
    capture(a,window,false);
    classic_leave_relative(a,window);
    a->campaign = draft;
    d.party = &a->campaign;
    a->dialogue = d;
    a->dialogue_level = a->level;
    a->dialogue_speaker = index;
    a->talk.tome_start = SDL_GetTicksNS();
    a->talk.tome_frame = UINT_MAX;
    a->talk.pointer_x = a->talk.pointer_y = -1;
    a->message_time = 0;
    tome_actors(a);
    return true;
}

#endif

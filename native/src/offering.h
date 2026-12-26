/* C+258f8 tests the visible cell of actor 55 and flag 67, then
   consumes one scroll per invocation. +25a10 uses the same visibility
   test for the two spirits. Stage the last offering with the dialogue. */
static bool use_offering(App *a, SDL_Window *window, unsigned member, unsigned slot, int item) {
    Campaign *party=&a->campaign;
    bool dust=item==124;
    if (!dust && campaign_flag(party,39)) return true;
    for (unsigned i=0;i<a->map.placement_count;++i) {
        GdPlacement *p=&a->map.placements[i];
        if (p->kind!=GD_PLACEMENT_NPC || p->hidden || !p->in_bounds || a->hide_original_entities) continue;
        unsigned type=p->type_id, flag=ritual_flag(item);
        if (dust) {
            if (a->level!=8 || (type!=59 && type!=60) || campaign_flag(party,72)) continue;
            flag=type-6;
        } else if (a->level!=30 || type!=55 || !campaign_flag(party,67)) continue;
        if (campaign_flag(party,flag) || !quest_cell_visible(a,p->x_fixed>>16,p->y_fixed>>16)) continue;
        Campaign draft=*party;
        campaign_set_item(&draft.party[member],slot,-1,false);
        campaign_set_flag(&draft,flag);
        if (!dust && !(campaign_flag(&draft,50) && campaign_flag(&draft,51) && campaign_flag(&draft,52))) {
            *party=draft;
            say(a,"THE SCROLL IS CONSUMED");
            return true;
        }
        if (!dust) campaign_set_flag(&draft,39);
        Dialogue d={0};
        if (!dialogue_open_for_party(&d,&a->game,type-34,&draft)) {
            say(a,"DIALOGUE UNAVAILABLE. CHECK RES9");
            return true;
        }
        if (a->inventory_open) close_inventory(a,window);
        classic_leave_relative(a,window);
        capture(a,window,false);
        *party=draft;
        d.party=party;
        d.context=a;
        d.place_items=place_dialogue_items;
        a->dialogue=d;
        a->dialogue_level=a->level;
        a->dialogue_speaker=i;
        a->talk.pointer_x=a->talk.pointer_y=-1;
        a->message_time=0;
        if (!dust) p->hidden=true;
        format_party_dialogue(a);
        return true;
    }
    /* CODE.2 +259fe queues repeatable notice 21. +1d615 tests the
       Guide read bit, not possession of the book or identification. */
    if (!dust && opening_reply(a,campaign_flag(party,73) ? 701 : 700)) {
        a->dialogue.party_portrait=true;
        a->talk.pointer_x=a->talk.pointer_y=-1;
        if (a->inventory_open) close_inventory(a,window);
        classic_leave_relative(a,window);
        capture(a,window,false);
    } else say(a,"NO VALID TARGET IN SIGHT");
    return true;
}

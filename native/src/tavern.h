/* An invitation is local to the original return actor. The tavern
   also retains the gathering list for guests without a safe actor. */
static bool guest_nearby(const App *a,unsigned id) {
    if (id>=PARTY_TEMPLATES || !reunion[id].level || reunion[id].level!=a->level
        || !(a->campaign.waiting_mask & (1u<<id)) || campaign_flag(&a->campaign,15+id)) return false;
    if (a->level==20) return true;
    for (unsigned i=0;i<a->map.placement_count;++i) {
        const GdPlacement *p=a->map.placements+i;
        if (p->kind==GD_PLACEMENT_NPC && !p->hidden && p->type_id==reunion[id].type)
            return line_to_entity(a,p->x_fixed/65536.,p->y_fixed/65536.,INTERACT_REACH,false);
    }
    return false;
}
static void panel_image(App *,const uint8_t *,int,int,Viewport);

static const char *party_lock(const App *a) {
    if (a->profile!=PROFILE_ENHANCED || !a->inventory_open || !save_available(a)
        || a->view!=EXPLORE || a->camp.active || a->help || a->slots.mode!=SLOTS_CLOSED)
        return "Finish the current encounter first.";
    if (a->campaign.cursor_item || a->drag.pending || a->open_container || a->item_selected)
        return "Finish handling items first.";
    if (party_in_combat(a))
        return "Move clear of danger first.";
    return NULL;
}

static void party_answer(App *a, SDL_Keycode key) {
    if (key==SDLK_ESCAPE || key==SDLK_N) { a->meeting=CLOSED_PARTY; return; }
    const char *error=party_lock(a);
    if (error) { say(a,error); a->meeting=CLOSED_PARTY; return; }
    Campaign *c=&a->campaign;
    unsigned n=campaign_size(c);
    if (a->meeting==CLOSED_PARTY) {
        a->meeting=PARTY_LIST;
        a->send_slot=PARTY_CAPACITY;
        a->invite_id=PARTY_TEMPLATES;
        return;
    }
    if (a->meeting==PARTY_LIST && key>=SDLK_A && key<SDLK_A+PARTY_TEMPLATES) {
        unsigned id=key-SDLK_A;
        if (!guest_nearby(a,id)) return;
        a->invite_id=id;
        a->meeting=n==PARTY_CAPACITY ? PARTY_REPLACE : PARTY_CONFIRM;
        return;
    }
    if (a->meeting!=PARTY_CONFIRM && key>=SDLK_1 && key<=SDLK_4) {
        unsigned slot=key-SDLK_1;
        if (slot>=n || !c->companion[slot]) return;
        a->send_slot=slot;
        a->meeting=PARTY_CONFIRM;
        return;
    }
    if (key!=SDLK_Y || a->meeting!=PARTY_CONFIRM) return;
    a->meeting=CLOSED_PARTY;
    if (a->invite_id!=PARTY_TEMPLATES && !guest_nearby(a,a->invite_id)) return;
    Campaign draft=*c;
    error=campaign_tavern(&draft,&a->game,a->send_slot,a->invite_id);
    if (error) { say(a,error); return; }
    RosterPlan plan={0};
    PartyTransfer transfer={.slot=a->send_slot};
    if (!stage_roster(a,&plan,&draft,&transfer,&a->map,a->door_open,a->level,a->x,a->y,a->yaw)) {
        say(a,"Unable to prepare the party."); return;
    }
    publish_roster(a,&plan,&a->map,campaign_size(&draft)<n);
    *c=draft;
    refresh_reunions(a);
    say(a,a->invite_id==PARTY_TEMPLATES ? "Companion departed." : "Companion rejoined.");
}

/* One layout for drawing and hit testing. */
static void party_panel(App *a, bool paint, int x, int y) {
    const unsigned gold=0xffffd689u, cream=0xffffecd0u;
    const Campaign *c=&a->campaign;
    char line[112];
    if (paint) inventory_backdrop(a,(Viewport){200,54,560,494});
    if (a->meeting==PARTY_CONFIRM) {
        if (paint) {
            unsigned out=a->send_slot,in=a->invite_id;
            if (out<PARTY_CAPACITY) {
                panel_image(a,a->hud.portraits[out],48,80,(Viewport){432,90,96,96});
                snprintf(line,sizeof line,"Dismiss %.16s?",c->party[out].name);
                reading(a,222,204,516,27,1,line,gold);
                unsigned id=c->companion[out]-1;
                if (id<PARTY_TEMPLATES && reunion[id].level)
                    snprintf(line,sizeof line,"They will wait at %s.",reunion[id].place);
                else snprintf(line,sizeof line,"This companion must stay.");
                reading(a,222,253,516,20,1,line,cream);
                reading(a,222,286,516,19,1,"Quest items and their bags stay with the party.",cream);
            }
            if (in<PARTY_TEMPLATES) {
                snprintf(line,sizeof line,"Invite %.16s to rejoin?",c->departed[in].name);
                reading(a,222,335,516,24,1,line,gold);
            }
            reading(a,265,448,180,22,1,"Y   Confirm",gold);
        } else if (x>=265 && x<445 && y>=440 && y<482) { party_answer(a,SDLK_Y); return; }
    } else {
        bool replacing=a->meeting==PARTY_REPLACE;
        if (paint) reading(a,222,72,516,24,1,replacing ? "Who will leave the party?" : "Dismiss Companion",gold);
        int row=111;
        for (unsigned i=0;i<campaign_size(c);++i) if (c->companion[i]) {
            if (paint) {
                snprintf(line,sizeof line,"%u    %.16s",i+1,c->party[i].name);
                reading(a,230,row,500,21,1,line,cream);
            } else if (x>=230 && x<730 && y>=row && y<row+32) { party_answer(a,SDLK_1+i); return; }
            row+=32;
        }
        if (paint && row==111) reading(a,230,row,500,19,1,"The founders must stay.",cream);
        if (!replacing && c->waiting_mask) {
            if (paint) reading(a,222,182,516,22,1,"Companions   /   Invite when nearby",gold);
            row=218;
            for (unsigned id=0; id<PARTY_TEMPLATES; ++id) if (c->waiting_mask & (1u<<id)) {
                if (paint) {
                    snprintf(line,sizeof line,"%c   %.16s    %s",guest_nearby(a,id) ? 'A'+id : '-',
                             c->departed[id].name,reunion[id].place);
                    reading(a,230,row,500,20,1,line,cream);
                } else if (x>=230 && x<730 && y>=row && y<row+27) { party_answer(a,SDLK_A+id); return; }
                row+=27;
            }
        }
    }
    if (paint) reading(a,507,448,180,22,1,"Esc   Cancel",gold);
    else if (x>=507 && x<687 && y>=440 && y<482) party_answer(a,SDLK_ESCAPE);
}

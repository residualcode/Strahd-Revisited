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

/* Both the Companions panel and a spoken invitation restore the
   waiting record, including equipment, HP and any earned experience. */
static bool change_tavern_party(App *a,unsigned slot,unsigned invite) {
    Campaign *c=&a->campaign;
    unsigned n=campaign_size(c);
    if (invite!=PARTY_TEMPLATES && !guest_nearby(a,invite)) return false;
    Campaign draft=*c;
    const char *error=campaign_tavern(&draft,&a->game,slot,invite);
    if (error) { say(a,error); return false; }
    RosterPlan plan={0};
    PartyTransfer transfer={.slot=slot};
    if (!stage_roster(a,&plan,&draft,&transfer,&a->map,a->door_open,a->level,a->x,a->y,a->yaw)) {
        say(a,"Unable to prepare the party."); return false;
    }
    publish_roster(a,&plan,&a->map,campaign_size(&draft)<n);
    *c=draft;
    refresh_reunions(a);
    if (a->game.improved_companions && invite<PARTY_TEMPLATES) {
        /* Show current totals. There is no reliable pre-dismissal snapshot. */
        static const char *const classes[]={"Fighter","Paladin","Ranger","Cleric","Mage","Thief"};
        for (unsigned i=0;i<campaign_size(c);++i) if (c->companion[i]==invite+1) {
            const CampaignMember *pc=c->party+i;
            for (unsigned j=0;j<PARTY_CLASSES && pc->levels[j];++j)
                record_event(a,LOG_INFO,"%.16s returns. %s %u, %u XP.",pc->name,
                             classes[pc->classes[j]],pc->levels[j],pc->experience[j]);
        }
    }
    return true;
}

/* Shared by the actor and Companions routes. Mischa retains his
   scripted tavern exchange. Vladislav cannot be dismissed. */
static const struct {
    const char *first, *second, *accept, *wait;
} welcome[PARTY_TEMPLATES]={
    [0]={"Since we parted I've worked out the spell.",
         "Shall we see if my arithmetic holds?", "Stand well clear when I try it.", "One more calculation, then."},
    [1]={"I put my sword away when you left.",
         "I never did take off the belt.", "Give me the front rank.", "The belt stays on."},
    [3]={"I was taking bets you'd come back for me.",
         "Do try to look desperate.", "Pay up, friends. I'm off!", "Double or nothing, then."},
    [4]={"When you sent me home I slept for a day.",
         "I woke reaching for my shield. Ready?", "Keep to my shield side.", "I'll keep my shield handy."},
    [5]={"I prayed for you by name after we parted.",
         "I'd rather be there to bind the wounds.", "Let me see those hands.", "I'll light another candle."},
    [6]={"I knew those tracks would turn back here.",
         "You still tread like a herd of oxen.", "Tread where I tread.", "Mind the wind on the ridge."},
    [7]={"I have filled three pages since you left.",
         "The fourth will require a field trial.", "Hold this. The ink is wet.", "Back to my notes, then."},
    [9]={"I sharpened my blade when you left me here.",
         "Another night and I'll have a needle.", "At last. A proper edge!", "I'll put the stone away."}
};

static void party_answer(App *a, SDL_Keycode key) {
    if (key==SDLK_ESCAPE || key==SDLK_N) {
        if (a->meeting==PARTY_CONFIRM && a->invite_id<PARTY_TEMPLATES && welcome[a->invite_id].wait)
            say(a,welcome[a->invite_id].wait);
        a->meeting=CLOSED_PARTY;
        return;
    }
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
    unsigned in=a->invite_id;
    if (change_tavern_party(a,a->send_slot,in)) {
        if (in==PARTY_TEMPLATES) say(a,"Companion departed.");
        else say(a,welcome[in].accept ? welcome[in].accept : "Companion rejoined.");
    }
}

static const struct {
    const char *greeting, *invite, *accept, *decline, *farewell;
} mischa_lines[] = {
    {"You have given me a second life, my friends. I would be a poor servant of the gods if I spent it warming myself by this fire.",
     "Then come with us, Mischa. Our work is far from done.",
     "Gladly. This time, I shall face the devil with worthy companions.",
     "Rest awhile longer. We shall return.",
     "Then I shall pray for your safe return."},
    {"Each night I offer a prayer for the souls of Barovia. Each morning I wonder whether prayers alone will ever suffice.",
     "Perhaps it is time to put your faith to the test.",
     "Indeed. Let us carry the light into the darkness.",
     "Your prayers are welcome, old friend.",
     "May they reach you, wherever the Mists may lead."},
    {"There are nights when I can still feel the cold of those naked bones. And sometimes, in the silence, I hear his laughter.",
     "Come with us. Let us silence that laughter forever.",
     "Aye. I have feared him long enough.",
     "We shall leave you to your thoughts.",
     "Beware the Count. Death is seldom the end of his cruelties."}
};

static void open_mischa_greeting(App *a) {
    /* Two unused campaign bits keep the next greeting local to this save.
       Advance once on opening, never on a redraw or replacement retry. */
    enum { MISCHA_PRAYER=254, MISCHA_MEMORY=255 };
    Campaign *c=&a->campaign;
    unsigned i=campaign_flag(c,MISCHA_PRAYER) ? 1 : campaign_flag(c,MISCHA_MEMORY) ? 2 : 0;
    campaign_clear_flag(c,MISCHA_PRAYER);
    campaign_clear_flag(c,MISCHA_MEMORY);
    if (i==0) campaign_set_flag(c,MISCHA_PRAYER);
    if (i==1) campaign_set_flag(c,MISCHA_MEMORY);

    /* Reuse the stock portrait and panel only. No library actions,
       speech clips or change of music belongs to the reunion. */
    Dialogue *d=&a->dialogue;
    *d=(Dialogue){.stage=DIALOGUE_MENU,.words=d->words,.conversation=d->conversation,
        .portrait=d->portrait,.has_portrait=d->has_portrait,.party=c,
        .tavern_greeting=i+1,.choice_count=2};
    snprintf(d->text,sizeof d->text,"\"%s\"",mischa_lines[i].greeting);
    snprintf(d->choices[0].text,sizeof d->choices[0].text,"\"%s\"",mischa_lines[i].invite);
    snprintf(d->choices[1].text,sizeof d->choices[1].text,"\"%s\"",mischa_lines[i].decline);
}

static void answer_mischa(App *a,unsigned choice) {
    Dialogue *d=&a->dialogue;
    unsigned i=d->tavern_greeting-1;
    if (choice==0) {
        if (a->campaign.cursor_item) { say(a,"Put the held item away first."); return; }
        if (party_in_combat(a)) { say(a,"Move clear of danger first."); return; }
        if (campaign_size(&a->campaign)==PARTY_CAPACITY && !a->replacement_slot) {
            a->replacement_choice=choice+1;
            return;
        }
        unsigned slot=a->replacement_slot ? a->replacement_slot-1 : PARTY_CAPACITY;
        if (!change_tavern_party(a,slot,2)) return;
        d->recruit=3;
    }
    d->stage=DIALOGUE_REPLY;
    d->page=d->choice_count=0;
    a->message_time=0;
    snprintf(d->text,sizeof d->text,"\"%s\"",choice ? mischa_lines[i].farewell : mischa_lines[i].accept);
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
                int top=out<PARTY_CAPACITY ? 320 : 190;
                reading(a,222,top,516,24,1,line,gold);
                if (welcome[in].first) {
                    snprintf(line,sizeof line,"\"%s",welcome[in].first);
                    reading(a,222,top+42,516,22,1,line,cream);
                    snprintf(line,sizeof line,"%s\"",welcome[in].second);
                    reading(a,222,top+70,516,22,1,line,cream);
                }
            }
            reading(a,265,448,180,22,1,in<PARTY_TEMPLATES ? "Y   Join us" : "Y   Confirm",gold);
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

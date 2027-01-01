/* Included by main.c after the settings actions. Presentation order is
   independent of the action identifiers and the on-disk preference order. */
typedef struct {
    unsigned id;
    const char *section, *name;
    const char *values[3], *help[3];
} GameplayRow;
#define RULE_PAIR {"ORIGINAL","IMPROVED"}
static const GameplayRow handbook[] = {
    {ARMOUR_DISPLAY,"COMBAT","ARMOUR CLASS DISPLAY",{"ORIGINAL","ASCENDING"},
        {"Lower armour class and THAC0 are better.",
         "Higher AC and attack bonuses are better. The odds stay the same."}},
    {WEAPON_MODE,NULL,"MAGICAL WEAPONS",RULE_PAIR,
        {"A magical plus can make a melee weapon less accurate.",
         "The bonus helps you hit and adds any missing damage in melee."}},
    {ARCHERY_MODE,NULL,"ARCHERY",RULE_PAIR,
        {"An ordinary arrow can hit without dealing damage.",
         "A bow shot deals 1 to 6 damage plus the arrow's magic."}},
    {PURSUIT_MODE,NULL,"ENEMY PURSUIT",RULE_PAIR,
        {"Foes can get stuck behind corners when chasing you.",
         "Foes can take short detours and search where they last saw you."}},
    {WARRIOR_MODE,NULL,"WARRIOR ABILITIES",{"ORIGINAL","ON","REVISED"},
        {"Warriors use their usual attacks and defences.",
         "Level 7 Fighters and Rangers hit better with some plain weapons.",
         "More weapons qualify. Paladins also resist contact poison better."}},
    {MULTICLASS_MODE,"CHARACTERS","MULTICLASS PROGRESSION",RULE_PAIR,
        {"Your highest level sets accuracy. The first class wins ties.",
         "Use the class that gives you the best chance to hit."}},
    {SAVES_MODE,NULL,"MULTICLASS SAVING THROWS",RULE_PAIR,
        {"Your first class sets your chance to resist every type of threat.",
         "Use your strongest class against each kind of threat."}},
    {EQUIPMENT_MODE,NULL,"MULTICLASS EQUIPMENT",RULE_PAIR,
        {"Fighter/Thieves follow the usual armour restrictions.",
         "Fighter/Thieves can wear more chain and plate armour."}},
    {THIEF_MODE,NULL,"THIEF ABILITIES",{"ORIGINAL","ON"},
        {"Thieves have their usual skills without a separate Inspect action.",
         "Press T to check the square ahead. Both hands rest for one second."}},
    {LOCKPICKING_MODE,NULL,"LOCKPICKING",RULE_PAIR,
        {"With picks, a Thief's chance of success falls as levels rise.",
         "Harder before level 6, the same at 6 and easier from level 7."}},
    {IDENTIFY_SCOPE,"ADVENTURING","IMPROVED IDENTIFY",{"CASTER ONLY","PARTY AND BAGS"},
        {"Only the caster's gear is identified. Bags are left unopened.",
         "One cast covers the whole party, including bags inside bags."}},
    {PLANE_MODE,NULL,"NEGATIVE PLANE PROTECTION",RULE_PAIR,
        {"The next undead hit spends the ward, even without level loss.",
         "New casts block level loss for six minutes and strike back once."}},
    {COMPANION_MODE,NULL,"COMPANION PROGRESSION",RULE_PAIR,
        {"Dismissed companions gain no experience while away.",
         "Eligible companions earn a share without reducing yours."}}
};
#undef RULE_PAIR

enum { HANDBOOK_LEFT=82, HANDBOOK_WIDTH=796, HANDBOOK_LINE=25, HANDBOOK_SECTION=26, HANDBOOK_BACK=535 };
static bool has_handbook(const App *a) {
    return a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD;
}
static const unsigned enhanced_order[] = {
    MUSIC_SWITCH, MUSIC_LEVEL, EFFECTS_SWITCH, EFFECTS_LEVEL, BACKEND, EXPERIENCE,
    GAMEPLAY_OPTIONS, FRAME_STATS, RESTORE_DEFAULTS, SAVE_DEFAULTS, SETTINGS_BACK
};

static unsigned book_value(const App *a,unsigned id) {
    switch (id) {
    case ARMOUR_DISPLAY: return ascending_display(a);
    case WEAPON_MODE: return a->game.improved_weapons;
    case ARCHERY_MODE: return a->game.improved_archery;
    case PURSUIT_MODE: return hunt_enabled(a);
    case WARRIOR_MODE: return a->game.expanded_warrior;
    case MULTICLASS_MODE: return a->game.improved_multiclass;
    case SAVES_MODE: return a->game.improved_saves;
    case EQUIPMENT_MODE: return a->game.improved_equipment;
    case THIEF_MODE: return a->game.expanded_thief;
    case LOCKPICKING_MODE: return a->game.improved_lockpicking;
    case IDENTIFY_SCOPE: return a->party_identify;
    case PLANE_MODE: return a->improved_plane;
    case COMPANION_MODE: return a->game.improved_companions;
    default: return 0;
    }
}

static int book_y(unsigned row) {
    int y=43;
    for (unsigned i=0;i<=row;i++) if (handbook[i].section) y+=HANDBOOK_SECTION;
    return y+(int)row*HANDBOOK_LINE;
}

static unsigned row_for(const unsigned *ids,unsigned count,unsigned id) {
    for (unsigned i=0;i<count;i++) if (ids[i]==id) return i;
    return 0;
}

static void book_draw(App *a,const ApplicationFlow *flow) {
    const uint32_t ink=0xffe6d4b8u, gold=0xffffcc83u, edge=0xff826643u;
    const int left=HANDBOOK_LEFT, width=HANDBOOK_WIDTH;
    box(a,0,0,SCREEN_W,SCREEN_H,0xff261e21u);
    label(a,left,14,"GAMEPLAY OPTIONS",3,ink);
    reading(a,left+330,16,width-330,20,2,a->pause.options ? "Adventure Options" : "Settings",ink);
    for (unsigned i=0;i<SDL_arraysize(handbook);i++) {
        const GameplayRow *r=&handbook[i];
        int y=book_y(i);
        if (r->section) {
            label(a,left,y-20,r->section,2,gold);
            int start=12*(int)strlen(r->section)+14;
            box(a,left+start,y-13,width-start,1,edge);
        }
        bool chosen=flow->setting==r->id;
        box(a,left,y,width,HANDBOOK_LINE-2,chosen ? 0xff675032u : 0xff3a3028u);
        if (chosen) box(a,left,y,4,HANDBOOK_LINE-2,gold);
        label(a,left+14,y+5,r->name,2,ink);
        const char *v=r->values[book_value(a,r->id)];
        label(a,left+width-12-(int)strlen(v)*12,y+5,v,2,chosen ? gold : 0xffd7c49fu);
    }
    box(a,left,454,width,1,edge);
    if (flow->setting==SETTINGS_BACK) {
        reading(a,left,473,width,22,1,"Changes apply now. Choose Save Defaults after going back to keep them.",ink);
    } else {
        for (unsigned i=0;i<SDL_arraysize(handbook);i++) {
            const GameplayRow *r=&handbook[i];
            if (r->id!=flow->setting) continue;
            for (unsigned k=0;k<3 && r->values[k];k++) {
                int y=(r->values[2] ? 460 : 470)+(int)k*23;
                uint32_t color=k==book_value(a,r->id) ? gold : ink;
                reading(a,left+12,y,168,20,0,r->values[k],color);
                reading(a,left+192,y,width-198,20,0,r->help[k],color);
            }
        }
    }
    box(a,left,HANDBOOK_BACK,width,27,flow->setting==SETTINGS_BACK ? 0xff675032u : 0xff3a3028u);
    label(a,left+14,HANDBOOK_BACK+6,"BACK",2,ink);
    reading(a,left,570,width,19,1,flow->profile_status ? flow->profile_status :
            "Up / Down   Select       Left / Right or Enter   Change       Esc   Back",
            flow->profile_status ? gold : ink);
}

static void book_select(ApplicationFlow *flow,unsigned index) {
    flow->profile_status=NULL;
    flow->setting=index<SDL_arraysize(handbook) ? handbook[index].id : SETTINGS_BACK;
    if (flow->setting!=SETTINGS_BACK) flow->book_row=index;
}

static void book_event(App *a,ApplicationFlow *flow,SDL_Renderer *renderer,SDL_Event e) {
    const unsigned count=SDL_arraysize(handbook);
    bool click=e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button==SDL_BUTTON_LEFT;
    SDL_Keycode key=e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat ? e.key.key : 0;
    if ((click || e.type==SDL_EVENT_MOUSE_MOTION) && renderer && SDL_ConvertEventToRenderCoordinates(renderer,&e)) {
        float x=click ? e.button.x : e.motion.x, y=click ? e.button.y : e.motion.y;
        if (x<HANDBOOK_LEFT || x>=HANDBOOK_LEFT+HANDBOOK_WIDTH || (click && e.button.clicks>1)) return;
        unsigned i=0;
        while (i<count && !(y>=book_y(i) && y<book_y(i)+HANDBOOK_LINE-2)) ++i;
        if (i==count && !(y>=HANDBOOK_BACK && y<HANDBOOK_BACK+27)) return;
        if (flow->setting!=(i<count ? handbook[i].id : SETTINGS_BACK)) book_select(flow,i);
        if (!click) return;
        key=SDLK_RETURN;
    }
    bool enter=key==SDLK_RETURN || key==SDLK_KP_ENTER;
    if (key==SDLK_ESCAPE || (enter && flow->setting==SETTINGS_BACK)) {
        flow->book_open=false;
        flow->setting=GAMEPLAY_OPTIONS;
        flow->profile_status=NULL;
    } else if (key==SDLK_UP || key==SDLK_DOWN) {
        unsigned i=flow->setting==SETTINGS_BACK ? count : flow->book_row;
        book_select(flow,(i+(key==SDLK_UP ? count : 1))%(count+1));
    } else if (key==SDLK_F6 || key==SDLK_F7) {
        unsigned old=flow->setting;
        flow->setting=key==SDLK_F6 ? EFFECTS_SWITCH : MUSIC_SWITCH;
        change_setting(a,flow,1);
        flow->setting=old;
    } else if (flow->setting!=SETTINGS_BACK && (enter || key==SDLK_LEFT || key==SDLK_RIGHT))
        change_setting(a,flow,key==SDLK_LEFT ? -1 : 1);
}

enum { HANDBOOK_PITCH=35 };
static void parent_activate(App *a,ApplicationFlow *flow,int direction) {
    if (flow->setting==GAMEPLAY_OPTIONS && has_handbook(a)) {
        flow->book_open=true;
        book_select(flow,flow->book_row);
    } else change_setting(a,flow,direction);
}

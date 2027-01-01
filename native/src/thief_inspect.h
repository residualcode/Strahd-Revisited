/* Included by main.c after the adventure predicates. No serialized skill state. */
#include "gplay_policy.h"

enum { INSPECT_SELECT=1, INSPECT_CONFIRM, INSPECT_TICKS=18 };
static const char inspect_warning[]="Warning! Floor linked to a launcher";

/* Fingerprints of the 32 reviewed LEVELS.DAT entries, FNV-1a. Check only
   on explicit selection and confirmation, never in the render loop. */
static bool inspect_map(const App *a, const uint8_t **entry, size_t *size) {
    static const uint32_t known[]={
        0x17a143cbu, 0x0450df70u, 0xbab309cbu, 0x8832f8e2u,
        0x723f223au, 0x33905d1eu, 0x7cf13b52u, 0x45a20270u,
        0xe346ef2cu, 0xdc789ce6u, 0x64ee7124u, 0x2cedee9bu,
        0xe5b7ca16u, 0x94fd6b6bu, 0x72ea9321u, 0x4e8bf829u,
        0x25a1322cu, 0x1309a431u, 0x73e9679eu, 0x05afdc18u,
        0xbcf2e2d8u, 0x0f34a62au, 0xfdcbfcecu, 0x2b06adc1u,
        0x3c2a933bu, 0x526d40d0u, 0xa96748c8u, 0xbabfa2d3u,
        0x3d452f25u, 0x599a0c92u, 0x8ea1e319u, 0xa7194dbcu
    };
    if (a->level>=sizeof known/sizeof *known || !gd_entry(&a->game.levels,a->level,entry,size)) return false;
    uint32_t hash=2166136261u;
    for (size_t i=0;i<*size;++i) hash=(hash^(*entry)[i])*16777619u;
    return hash==known[a->level];
}

/* Only active, unmodified entry plates with reviewed launch groups.
   The group can contain several shots, a material command and a sound.
   This function never dispatches, disables or advances any of them. */
static bool inspect_link(const App *a,const GdCellEvent *e,const uint8_t *entry,size_t size) {
    static const struct { unsigned map,offset,group; } plates[]={
        {5,8981,21},{5,8991,21},{5,9293,7},
        {7,4643,28},{7,4763,28},{7,4805,29},{7,4815,29},{7,4877,29},
        {12,9831,12},
        {14,8927,1},{14,8949,1},{14,8963,1},{14,8975,1},{14,8985,1},
        {14,9009,1},{14,9419,1},{14,9461,1},{14,9577,1},{14,9589,1},{14,9601,1}
    };
    if (!e || e->raw[0]!=3 || !(e->raw[1]&4) || e->raw[3]!=255 ||
        e->record_offset>size || sizeof e->raw>size-e->record_offset ||
        memcmp(e->raw,entry+e->record_offset,sizeof e->raw)) return false;
    for (unsigned i=0;i<sizeof plates/sizeof *plates;++i) {
        if (a->level!=plates[i].map || e->record_offset!=plates[i].offset ||
            e->raw[2]!=plates[i].group) continue;
        const uint8_t *ops;
        unsigned count;
        if (!gd_area_actions(&a->game,a->level,e->raw[2],&ops,&count)) return false;
        for (unsigned j=0;j<count;++j) if (ops[5*j]==3) return true;
    }
    return false;
}

/* Probe only the visible floor straight ahead, no diagonals or ray
   extension. A level view sees the far edge of the next grid square.
   Looking down can reveal a nearer portion in continuous travel. */
static bool inspect_floor(App *a,int *x,int *y) {
    SceneCamera c=world_camera(a);
    double dx=cos(c.yaw),dy=sin(c.yaw);
    int px=(int)floor(a->x),py=(int)floor(a->y);
    if (material(a,px,py)) return false;
    for (int row=c.height-5;row>=0;row-=8) {
        SceneSlope s=scene_slope(&c,row+.5);
        if (s.rise>=-1e-6 || s.forward<=0) return false;
        double depth=-c.eye_height*s.forward/s.rise;
        if (depth-c.setback>1.5) return false;
        double u=c.x+depth*dx,v=c.y+depth*dy;
        int tx=(int)floor(u),ty=(int)floor(v);
        if (tx==px && ty==py) continue;
        RayHit hit;
        if (depth<=c.setback || abs(tx-px)+abs(ty-py)!=1 ||
            (tx-px)*dx+(ty-py)*dy<.924 || material(a,tx,ty) ||
            cast_ray_from(a,c.x,c.y,dx,dy,depth,true,0,false,&hit) ||
            scene_pick_at(&a->scene,a->level,&c,&a->game,&a->map,depth,c.width*.5,row+.5).kind!=SCENE_HIT_NONE)
            return false;
        *x=tx; *y=ty;
        return true;
    }
    return false;
}

static bool inspect_allowed(const App *a) {
    return a->game.expanded_thief && a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD &&
        can_pause_adventure(a) && !a->pause.options && !a->pause.transition && a->pause.mode==PAUSE_CLOSED &&
        !a->camp.active && !a->eye.active && !mist_playing(a) && !a->defeated && !a->heart_pending &&
        !a->scene_enabled && campaign_party_alive(&a->campaign);
}

static void inspect_result(App *a,const char *text,bool warning) {
    a->thief_prompt.stage=0;
    say(a,text);
    record_event(a,warning ? LOG_ALERT : LOG_INFO,"Inspect / %s",text);
}

static void inspect_actor(App *a,unsigned member,bool confirm) {
    Campaign *party=&a->campaign;
    if (!inspect_allowed(a)) { a->thief_prompt.stage=0; return; }
    if (party->cursor_item || classic_holding(a)) { inspect_result(a,"Empty the cursor first",false); return; }
    if (member>=campaign_size(party)) { inspect_result(a,"Choose a present Thief",false); return; }
    CampaignMember *pc=party->party+member;
    GpDecision d=gp_decide(&a->game,party,pc,GP_INSPECT,pc->inventory[BODY_ARMOR]);
    if (!d.allowed) { inspect_result(a,d.reason,false); return; }
    int x,y;
    if (!inspect_floor(a,&x,&y)) { inspect_result(a,"Face a clear floor tile nearby",false); return; }
    const uint8_t *entry;
    size_t size;
    if (!inspect_map(a,&entry,&size)) { inspect_result(a,"No clear sign",false); return; }
    const GdCellEvent *e=gd_cell_event(&a->map,x,y);
    bool link=e && e->raw[5]==x && e->raw[4]==y &&
        (a->map.cells[y*a->map.width+x]&0x1000) && inspect_link(a,e,entry,size);
    unsigned offset=e ? e->record_offset : 0;
    if (!confirm) {
        a->thief_prompt=(InspectPrompt){INSPECT_CONFIRM,member,a->area_generation,a->level,offset,party->companion[member],
                                  pc->portrait_offset,x,y,link};
        return;
    }
    InspectPrompt p=a->thief_prompt;
    if (p.stage!=INSPECT_CONFIRM || p.member!=member || p.portrait!=pc->portrait_offset ||
        p.companion!=party->companion[member] ||
        p.generation!=a->area_generation || p.map!=a->level || p.x!=x || p.y!=y ||
        p.offset!=offset || p.link!=link || party->combat_tick>UINT64_MAX-INSPECT_TICKS)
        { inspect_result(a,"Inspection interrupted",false); return; }
    pc->hand_ready[0]=pc->hand_ready[1]=party->combat_tick+INSPECT_TICKS;
    char line[80];
    snprintf(line,sizeof line,"%.16s - %s",pc->name,link ? inspect_warning : "No clear sign");
    inspect_result(a,line,link);
}

static void inspect_panel(App *a) {
    if (!a->thief_prompt.stage) {
        if (a->game.expanded_thief && a->message_time>0 && strstr(a->message,inspect_warning)
            && inspect_allowed(a)) {
            box(a,114,42,24,24,0xff541f17u);
            box(a,124,46,4,10,0xffffda85u);
            box(a,124,59,4,4,0xffffda85u);
        }
        return;
    }
    if (!inspect_allowed(a)) { a->thief_prompt.stage=0; return; }
    char text[96]="Inspect floor ahead   /   Choose portrait 1-4 or right-click   /   Esc cancels";
    if (a->thief_prompt.stage==INSPECT_CONFIRM) {
        unsigned i=a->thief_prompt.member;
        if (i>=campaign_size(&a->campaign)) { a->thief_prompt.stage=0; return; }
        snprintf(text,sizeof text,"%.16s   /   Inspect floor ahead (1s)   /   Enter or right-click again   /   Esc",
                 a->campaign.party[i].name);
        if (show_hud(a)) box(a,12+HUD_SCALE*(int)hud_party_offset(i),465,132,3,0xffffd681u);
    }
    box(a,111,42,738,28,0xff241c1bu);
    box(a,111,42,738,2,0xffa58349u);
    /* Small magnifying glass in the action strip. */
    box(a,121,50,11,11,0xffffda85u);
    box(a,123,52,7,7,0xff241c1bu);
    for (int j=0;j<6;++j) box(a,130+j,59+j,3,2,0xffffda85u);
    reading(a,143,46,699,21,1,text,0xffffecd0u);
}

/* T selects, 1..4 chooses the actor, Enter commits. Right-clicking
   the same portrait twice is the pointer-only equivalent. All other
   adventure actions keep their normal routing and abandon the prompt. */
static bool inspect_event(App *a,bool adventure,const SDL_Event *event) {
    if (!a->game.expanded_thief || (!a->thief_prompt.stage && event->type!=SDL_EVENT_MOUSE_BUTTON_DOWN
        && event->type!=SDL_EVENT_KEY_DOWN)) return false;
    if (!adventure || event->type==SDL_EVENT_WINDOW_FOCUS_LOST || !inspect_allowed(a)) {
        a->thief_prompt.stage=0;
        return false;
    }
    if (event->type==SDL_EVENT_KEY_DOWN && !event->key.repeat) {
        SDL_Keycode key=event->key.key;
        if (!(event->key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI|SDL_KMOD_ALT))) {
            if (key==SDLK_T) {
                if (a->campaign.cursor_item || classic_holding(a)) inspect_result(a,"Empty the cursor first",false);
                else a->thief_prompt.stage=INSPECT_SELECT;
                return true;
            }
            if (a->thief_prompt.stage && key==SDLK_ESCAPE) { a->thief_prompt.stage=0; return true; }
            if (a->thief_prompt.stage && key>=SDLK_1 && key<=SDLK_4) {
                inspect_actor(a,key-SDLK_1,false);
                return true;
            }
            if (a->thief_prompt.stage==INSPECT_CONFIRM && (key==SDLK_RETURN || key==SDLK_KP_ENTER)) {
                inspect_actor(a,a->thief_prompt.member,true);
                return true;
            }
        }
        a->thief_prompt.stage=0;
    }
    if (event->type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (event->button.button==SDL_BUTTON_RIGHT && !a->captured && !a->pointer_outside && show_hud(a)
            && !classic_holding(a) && !a->campaign.cursor_item) {
            ClassicHit hit=classic_party_hit(&a->game,(int)a->pointer_x/HUD_SCALE,
                                            2*(int)a->pointer_y/HUD_SCALE,campaign_size(&a->campaign));
            if (hit.action==CLASSIC_PORTRAIT) {
                inspect_actor(a,hit.member,a->thief_prompt.stage==INSPECT_CONFIRM && a->thief_prompt.member==(unsigned)hit.member);
                return true;
            }
        }
        a->thief_prompt.stage=0;
    }
    return false;
}

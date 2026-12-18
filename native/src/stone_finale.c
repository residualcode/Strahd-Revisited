#include "stone.h"
#include "stone_combat.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* LEVELS 20 has 29 NPCs. Reserve the next slot even before awakening
   so the indexes of subsequent scenery and loose objects never change.
   The map loader reserves space for this extra placement. */
enum { PHARAOH=29, AWAKE=5, RETURN_SCROLL=148, MALLET=206 };

void stone_prepare_tomb(GdMap *map,const Expedition *e) {
    if (map->placement_count<=PHARAOH || map->placements[PHARAOH].kind!=GD_PLACEMENT_AUXILIARY)
        return;
    GdPlacement *p=map->placements+PHARAOH;
    memmove(p+1,p,(map->placement_count-PHARAOH)*sizeof *p);
    map->placement_count++;
    bool present=stone_flag(e,119) && !e->battle;
    *p=(GdPlacement){.kind=GD_PLACEMENT_NPC,.type_id=1,.in_bounds=present,
        .hidden=!present,.x_fixed=4u<<16,.y_fixed=0xf8000};
}

/* C+3831e tests projected scenery 186 with threshold 100. Use the same
   native projection and ray sampling as the Large Chain interaction. */
static bool sees_gong(const Stone *s) {
    const Expedition *e=&s->state;
    double a=e->heading*SP_PI/180;
    for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=186 || p->hidden) continue;
        double dx=p->x_fixed/65536.-e->x,dy=p->y_fixed/65536.-e->y;
        double z=-dx*cos(a)+dy*sin(a);
        if (z<.125 || z>7.125 || fabs(dx*sin(a)+dy*cos(a))*175>z*128) continue;
        for (int j=1;j<=32;j++)
            if (!stone_walkable(&s->map,(int)(e->x+dx*j/32),(int)(e->y+dy*j/32))) return false;
        return true;
    }
    return false;
}

/* C+38356 consumes the mallet. C+1adcc plays AWAKE, opens (3,15),
   spawns type 1 at (2.5,15.5), then advances him six quarter steps.
   Commit the final positions before scheduling the cinematic. */
bool stone_awaken(Stone *s,unsigned hand) {
    Expedition *e=&s->state;
    if (hand>=4 || e->party[hand/2].items[14+hand%2]!=MALLET) return false;
    if (!e->party[hand/2].hp || e->cooldown[hand]) return true;
    e->cooldown[hand]=18;
    if (e->level!=20 || stone_flag(e,119) || !sees_gong(s)) {
        stone_notice(s,"NO EFFECT");
        return true;
    }
    int door=gd_door_index(&s->map,3,15);
    if (door<0 || s->map.placement_count<=PHARAOH) return true;
    GdPlacement *p=s->map.placements+PHARAOH;
    if (p->kind!=GD_PLACEMENT_NPC || p->type_id!=1) return true;
    unsigned hp=stone_enemy_hp(&s->game,1,&e->rng);
    if (!hp) return true;
    e->party[hand/2].items[14+hand%2]=65535;
    stone_set_flag(e,119,true);
    s->map.doors[door].initial_closedness=0;
    p->hidden=false;
    p->in_bounds=true;
    stone_actors(e)[PHARAOH]=(StoneFoe){.active=true,.x=p->x_fixed,.y=p->y_fixed,.hp=hp};
    e->x=7.5;
    e->y=15.5;
    e->heading=0;
    s->battle_movie=AWAKE;
    return true;
}

/* C+3ec3c tests the old map and the integer positions before the
   (40,15) passage to level 2. A distant pharaoh does not follow. */
bool stone_battle_gate(Stone *s) {
    const Expedition *e=&s->state;
    int x=(int)e->x,y=(int)e->y;
    if (e->level!=20 || e->battle || !stone_flag(e,119) || x<39 || x>41 || y<14 || y>16
        || s->map.placement_count<=PHARAOH) return false;
    const GdPlacement *p=s->map.placements+PHARAOH;
    return !p->hidden && p->kind==GD_PLACEMENT_NPC && p->type_id==1
        && abs((int)(p->x_fixed>>16)-x)<=4 && abs((int)(p->y_fixed>>16)-y)<=4;
}

/* C+299ed..29a50 dispatches three different one-shot remarks through
   C+29338. The event number and the one-shot flag are separate. */
static void remark(Expedition *e,unsigned event) {
    stone_remark(e,event+104,1226+event);
}

void stone_battle_step(Stone *s,unsigned previous_level) {
    Expedition *e=&s->state;
    if (!e->battle || e->ending) return;
    if (previous_level==20 && e->level==2 && e->battle==1) {
        /* C+2c792, +2c817 and movie return C+1b417. */
        stone_set_flag(e,42,true);
        s->battle_movie=1;
        remark(e,stone_flag(e,85) ? 83 : 84);
    } else if (previous_level==2 && e->level!=2 && e->battle==1) {
        /* C+23f21. */
        s->battle_movie=e->battle=2;
    }
    if (e->level==41 && e->battle==2 && (int)e->x>=146 && (int)e->x<=154 && (int)e->y>=250) {
        /* C+23f5d and +3f7bb check both entering the area and walking. */
        s->battle_movie=e->battle=3;
    }
}

void stone_battle_pickup(Stone *s) {
    Expedition *e=&s->state;
    if (e->held!=RETURN_SCROLL) return;
    if (e->battle==3) s->battle_movie=e->battle=4;
    remark(e,85); /* C+2f4cb sets event 85 even outside stage 3. */
}

bool stone_return_scroll(Stone *s,unsigned hand) {
    Expedition *e=&s->state;
    if (hand>=4 || e->party[hand/2].items[14+hand%2]!=RETURN_SCROLL) return false;
    if (e->party[hand/2].hp && !e->cooldown[hand] && !e->ending)
        e->ending=1; /* C+368be calls C+1117c directly. */
    return true;
}

/* C+2c822 tests strictly past the fifth 1080-tick boundary.
   C+15200 searches the cursor first, then all 18 slots of each member. */
void stone_battle_tick(Stone *s) {
    Expedition *e=&s->state;
    if (!e->battle || e->ending || ++e->battle_ticks<=5400) return;
    bool found=e->held==RETURN_SCROLL;
    for (unsigned i=0;i<3 && !found;i++) if (e->party[i].maximum)
        for (unsigned j=0;j<18;j++) if (e->party[i].items[j]==RETURN_SCROLL) found=true;
    e->ending=found ? 1 : 2;
}

static bool victory(const GameData *game,SDL_Renderer *renderer,bool *quit,unsigned count,bool gate) {
    char movie[]="CINE/WIN-1B.DFA";
    movie[9]=(char)('0'+count);
    /* C+111be plays the same speaker movie with distinct voice cues.
       The supported party has no status-0x80 placeholders. */
    for (unsigned id=gate ? 71 : 72;id<=73 && !*quit;id++)
        if (!stone_movie_speech(game,"CINE/URCHSPK.DFA",renderer,quit,id)) return false;
    if (!*quit && !stone_movie_play(game,movie,renderer,quit)) return false;
    static const char *const caps[]={"CINE/WINCAP3.DFA","CINE/WINCAP1.DFA","CINE/WINCAP2.DFA"};
    for (unsigned i=0;i<3 && !*quit;i++)
        if (!stone_movie_speech(game,caps[i],renderer,quit,30+i)) return false;
    return true;
}

bool stone_finale(Stone *s,SDL_Renderer *renderer,bool *quit) {
    Expedition *e=&s->state;
    if (s->battle_movie) {
        static const char *const member[]={NULL,"CINE/BATTLE-1.DFA","CINE/BATTLE-2.DFA",
            "CINE/BATTLE-3.DFA","CINE/BATTLE-4.DFA","CINE/AWAKE.DFA"};
        unsigned id=s->battle_movie;
        s->battle_movie=0;
        if (id>AWAKE || !stone_movie_play(&s->game,member[id],renderer,quit)) return false;
    }
    if (!e->ending || *quit) return true;
    unsigned living=0;
    for (unsigned i=0;i<3;i++) living+=e->party[i].hp!=0;
    if (!living) return false;
    char win[]="CINE/WIN-1.DFA",fail[]="CINE/FAIL-1.DFA";
    win[9]=fail[10]=(char)('0'+living);
    bool won=e->ending==1;
    bool ok=stone_movie_play(&s->game,won ? win : fail,renderer,quit);
    if (ok && won && !*quit) ok=victory(&s->game,renderer,quit,living,stone_flag(e,122));
    if (ok && !*quit) ok=stone_movie_cards(&s->game,renderer,quit,won);
    *quit=true;
    return ok;
}

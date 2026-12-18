#include "stone.h"
#include "stone_combat.h"
#include "stone_talk.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t dword(const uint8_t *p) {
    return p[0] | p[1]<<8 | p[2]<<16 | (uint32_t)p[3]<<24;
}

static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }

void stone_notice(Stone *s,const char *message) {
    snprintf(s->message,sizeof s->message,"%s",message);
    s->until=SDL_GetTicks()+2400;
}

static bool occupied(const GdMap *map,int x,int y) {
    for (unsigned i=0;i<map->placement_count;i++) {
        const GdPlacement *p=map->placements+i;
        if (p->kind==GD_PLACEMENT_NPC && !p->hidden && (int)(p->x_fixed>>16)==x
            && (int)(p->y_fixed>>16)==y) return true;
    }
    return false;
}

static void reveal(Stone *s) {
    /* Trace the explored wedge. Do not expose unseen sectors of the desert. */
    for (int ray=-36;ray<=36;ray++) {
        double a=(s->state.heading+ray)*SP_PI/180;
        double dx=-cos(a)*.25,dy=sin(a)*.25;
        for (int i=0;i<56;i++) {
            int x=(int)floor(s->state.x+dx*i),y=(int)floor(s->state.y+dy*i);
            if (x<0 || y<0 || x>=(int)s->map.width || y>=(int)s->map.height) break;
            s->state.seen[s->state.level][32*x+y/8]|=1u<<(y%8);
            if (!stone_walkable(&s->map,x,y)) break;
        }
    }
}

/* Reserve room on map load so dismissal never loses an item to an
   allocation failure. Keep the original placement IDs stable for saves. */
void stone_restore_items(Stone *s) {
    StoneGifts *g=&s->state.gifts;
    while (s->map.placement_count && s->map.placements[s->map.placement_count-1].player_drop)
        s->map.placement_count--;
    for (unsigned drop=0;drop<2;drop++) {
        g=drop ? &s->state.returned : &s->state.gifts;
        if (g->level!=s->state.level) continue;
        for (unsigned j=0;j<g->count;j++) {
            GdPlacement *p=&s->map.placements[s->map.placement_count++];
            *p=(GdPlacement){.kind=GD_PLACEMENT_OBJECT,.type_id=g->items[j],
                .x_fixed=g->x,.y_fixed=g->y,.in_bounds=true,.player_drop=true};
        }
    }
    if (s->state.level==13 && stone_flag(&s->state,90)) {
        GdPlacement *p=&s->map.placements[s->map.placement_count++];
        *p=(GdPlacement){.kind=GD_PLACEMENT_OBJECT,.type_id=490,
            .x_fixed=s->state.rays_x,.y_fixed=s->state.rays_y,.in_bounds=true,.player_drop=true};
    }
    for (unsigned i=0;i<s->map.placement_count && i<SP_MAX_ITEMS;i++)
        if (s->map.placements[i].kind==GD_PLACEMENT_OBJECT)
            s->map.placements[i].hidden=(s->state.taken[s->state.level][i/8]>>(i%8))&1;
}

/* CODE.2 +381e3 passes sequence zero for the lute. RES5/49 has only
   one sequence. The area scores use sequence one for exploration. */
StoneScore *stone_world_score(Stone *s) {
    return s->state.lute_ticks ? stone_score_start(&s->game,49,0)
                               : stone_score_start(&s->game,s->map.music_track,1);
}

bool stone_enter(Stone *s,unsigned level,double x,double y) {
    if (level>=SP_LEVELS || !(x>=0 && y>=0 && x<256 && y<256)) return false;
    GdMap next={0};
    if (!stone_load_map(&s->game,level,&next)) return false;
    if (level==18 || level==20) stone_ra_restore(s,&next,&s->state);
    stone_seal_restore(&next,&s->state,level);
    if (level==30) stone_royal_restore(s,&next,&s->state);
    if (level==13 || level==14 || level==15) stone_set_walls(&next,level,&s->state);
    if (!level || level==11) stone_side_restore(&next,level,&s->state);
    if (level==10) stone_doors(&next,s->state.cat_doors,0);
    if (level==12) stone_doors(&next,s->state.open_doors,s->state.passages);
    if (!stone_walkable(&next,(int)x,(int)y)) { gd_free_map(&next); return false; }
    if (next.placement_count>SP_MAX_ITEMS-2*SP_GIFTS-1) {gd_free_map(&next);return false;}
    GdPlacement *room=realloc(next.placements,(next.placement_count+2*SP_GIFTS+1)*sizeof *room);
    if (!room) {gd_free_map(&next);return false;}
    next.placements=room;
    if (level==20) stone_prepare_tomb(&next,&s->state);
    gd_free_map(&s->map);
    s->map=next;
    memset(s->state.bolts,0,sizeof s->state.bolts);
    s->state.ghost_ticks=0;
    s->state.level=level;
    s->state.x=x;
    s->state.y=y;
    s->inventory=-1;
    s->automap=false;
    stone_restore_items(s);
    stone_restore_foes(s);
    stone_restore_companion(s);
    reveal(s);
    stone_score_stop(s->score);
    s->score=s->music ? stone_world_score(s) : NULL;
    return true;
}

static bool decode_hero(const GameData *g,StoneHero *h,const uint8_t *p) {
    h->water=dword(p+0x327);
    memcpy(h->name,p,18);
    h->name[18]=0;
    h->portrait=g->portrait_base+p[18]+72u*p[19];
    h->race=p[20];
    h->sex=p[19];
    h->alignment=p[26];
    h->age=word(p+24);
    for (int j=0;j<3;j++) {
        h->classes[j]=p[21+j];
        h->levels[j]=word(p+32+2*j);
        h->xp[j]=dword(p+38+4*j);
    }
    for (int j=0;j<7;j++) h->stats[j]=p[51+2*j];
    h->hp=word(p+28);
    h->maximum=word(p+30);
    if (h->sex>1 || (h->race>6 && h->race!=10) || h->portrait>=640 || !h->maximum || h->hp>h->maximum) return false;
    for (unsigned j=0;j<18;j++) {
        h->items[j]=word(p+64+2*j);
        if (h->items[j]!=65535 && h->items[j]>=g->object_definitions.count) return false;
    }
    return true;
}

void stone_restore_companion(Stone *s) {
    if (s->state.level==13) {
        for (unsigned i=0;i<s->map.placement_count;i++) {
            GdPlacement *p=s->map.placements+i;
            if (p->kind==GD_PLACEMENT_NPC && p->type_id==68)
                p->hidden=stone_flag(&s->state,90);
        }
        return;
    }
    if (s->state.level==10) {
        for (unsigned i=0;i<s->map.placement_count;i++) {
            GdPlacement *p=s->map.placements+i;
            if (p->kind==GD_PLACEMENT_NPC && p->type_id==62)
                p->hidden=stone_flag(&s->state,5) || stone_flag(&s->state,15);
        }
        return;
    }
    if (s->state.level==14) {
        /* C+22977. Isu moves between levels according to flag 87. */
        bool absent=stone_flag(&s->state,87);
        stone_set_flag(&s->state,86,!absent);
        for (unsigned i=0;i<s->map.placement_count;i++) {
            GdPlacement *p=s->map.placements+i;
            if (p->kind==GD_PLACEMENT_NPC && p->type_id==59) p->hidden=absent;
        }
        return;
    }
    if (s->state.level!=0 && s->state.level!=40 && s->state.level!=12 && s->state.level!=41) return;
    for (unsigned i=0;i<s->map.placement_count;i++) {
        GdPlacement *p=s->map.placements+i;
        if (p->kind==GD_PLACEMENT_AUXILIARY) {
            if (s->state.level==12 && stone_flag(&s->state,117) && (p->type_id==138 || p->type_id==140))
                p->type_id++;
            if (s->state.level==41 && p->type_id>=233 && p->type_id<=235)
                p->type_id=stone_flag(&s->state,120) ? 235 : stone_flag(&s->state,116) ? 234 : 233;
        }
        if (p->kind!=GD_PLACEMENT_NPC) continue;
        if (s->state.level==41 && p->type_id==54)
            p->hidden=stone_flag(&s->state,107) || s->state.ghost_ticks!=0;
        if (p->type_id==80)
            p->hidden=stone_flag(&s->state,8) || stone_flag(&s->state,18) ||
                (s->state.level==12 ? !stone_flag(&s->state,63) :
                    stone_flag(&s->state,48) || stone_flag(&s->state,63));
        if (s->state.level==12 && p->type_id==76) p->hidden=stone_flag(&s->state,106);
        if (s->state.level==40 && stone_council(p) && p->type_id!=56) {
            p->hidden=!stone_flag(&s->state,46) || !stone_flag(&s->state,55)
                || (p->type_id==78 && stone_flag(&s->state,49));
            if (p->hidden || p->type_id!=71) continue;
        }
        if (p->type_id==71)
            p->hidden=stone_flag(&s->state,7) || stone_flag(&s->state,17)
                || (s->state.level==40 ? !stone_flag(&s->state,103) : stone_flag(&s->state,103));
    }
}

/* CODE.2 +23cd4, checked on tile changes and on arrival through a door. */
void stone_escort(Stone *s,bool transition) {
    Expedition *e=&s->state;
    if (!stone_flag(e,7) || !e->party[2].hp || e->line || stone_flag(e,67)) return;
    int x=(int)e->x,y=(int)e->y;
    if ((e->level==41 && x>=135 && x<=179 && y>=69 && y<=114)
        || (e->level==40 && y>=12)) {
        stone_set_flag(e,67,true);
        stone_set_flag(e,161,true);
        e->speaker=2;
        e->line=886;
    } else if (transition && !e->level && !stone_flag(e,163)) {
        stone_set_flag(e,163,true);
        e->speaker=2;
        e->line=884;
    }
}

void stone_dismiss(Stone *s) {
    Expedition *e=&s->state;
    if (e->line==886 || e->line==887) {
        StoneHero *guest=e->party+2;
        StoneGifts gifts={.level=e->level};
        bool equipped=false;
        for (unsigned i=0;i<18;i++) {
            unsigned id=guest->items[i];
            if (id!=65535) equipped=true;
            if (id!=65535 && id!=38) gifts.items[gifts.count++]=id;
        }
        if (e->line==886 && equipped) {
            stone_set_flag(e,162,true);
            e->line=887;
            return;
        }
        /* DOS uses screen X128 with projection centred at 160. */
        double a=(e->heading-10)*SP_PI/180;
        double x=e->x-.875*cos(a),y=e->y+.875*sin(a);
        if (!stone_walkable(&s->map,(int)floor(x),(int)floor(y))) {x=e->x;y=e->y;}
        gifts.x=(unsigned)(x*65536);
        gifts.y=(unsigned)(y*65536);
        e->gifts=gifts;
        memset(guest,0,sizeof *guest);
        e->invisible&=3;
        stone_set_flag(e,7,false);
        stone_set_flag(e,103,true);
        stone_restore_items(s);
        stone_restore_companion(s);
    }
    e->line=e->speaker=0;
}

/* C+1c6a4 copies template 5, D+22940 + 5*41c. The clear at
   +1c70c resets water. +1c719 skips the living companion allowance. */
bool stone_gloriantha(const GameData *game,Expedition *e) {
    if (e->level!=10 || e->party[2].maximum || stone_flag(e,5) || stone_flag(e,15)) return false;
    char error[128];
    uint8_t *image=original_stone_adventure(game->directory,error,sizeof error);
    if (!image) return false;
    StoneHero h={0};
    bool ok=decode_hero(game,&h,image+0x9d924+0x23dcc);
    free(image);
    if (!ok || h.race!=10 || h.portrait!=637 || h.maximum!=48) return false;
    h.water=0;
    e->party[2]=h;
    return true;
}

bool stone_kineta(const GameData *game,Expedition *e) {
    if (e->party[2].maximum || e->level!=12 || !stone_flag(e,48)) return false;
    char error[128];
    uint8_t *image=original_stone_adventure(game->directory,error,sizeof error);
    if (!image) return false;
    StoneHero h={0};
    bool ok=decode_hero(game,&h,image+0xc2344);
    free(image);
    if (!ok || h.race!=6 || h.portrait!=635 || h.hp!=2) return false;
    h.water=24;
    e->party[2]=h;
    return true;
}

bool stone_recruit(Stone *s) {
    if (s->state.party[2].maximum) return false;
    uint8_t *image=original_stone_adventure(s->game.directory,s->game.error,sizeof s->game.error);
    if (!image) return false;
    StoneHero h={0};
    bool ok=decode_hero(&s->game,&h,image+0xc1f28);
    free(image);
    if (!ok || h.race!=6 || h.portrait!=636) return false;
    h.water=24;
    s->state.party[2]=h;
    stone_restore_companion(s);
    return true;
}

static bool quick(Stone *s,StoneHero *party,bool start) {
    /* Shipped installer slot 1 only. Later DOS saves have a different size. */
    memset(party,0,sizeof(StoneHero)*2);
    uint8_t data[0x3b46+2*0x41c];
    GdMedia file={0};
    if (!gd_open_media(&s->game,"QUICK.DAT",&file)) return false;
    bool ok=file.size==39002 && gd_read_media(&file,0,data,sizeof data);
    gd_close_media(&file);
    if (!ok || memcmp(data,"QUICK START PARTY",17) || word(data+106)!=41) return false;
    for (int i=0;i<2;i++)
        if (!decode_hero(&s->game,party+i,data+0x3b46+0x41c*i) || party[i].race>=6) return false;
    if (!start) return true;
    s->state.rng=(uint32_t)SDL_GetTicksNS();
    s->state.held=65535;
    s->selected=-1;
    s->state.heading=(450-word(data+118)%360)%360;
    s->state.line=1303;
    return stone_enter(s,word(data+106),word(data+116)+word(data+114)/65536.,
                       word(data+112)+word(data+110)/65536.);
}

void stone_turn(Stone *s,double degrees) {
    s->state.heading=fmod(s->state.heading+fmod(degrees,360)+360,360);
    reveal(s);
}

/* Match the level 41 script as well as the event. Other levels reuse
   the same group number for unrelated actions. */
static bool cell_script(const Stone *s,int x,int y,unsigned group,unsigned op,unsigned action) {
    const GdCellEvent *event=gd_cell_event(&s->map,x,y);
    const uint8_t *data;
    size_t size;
    if (!event || event->raw[0]!=3 || !(event->raw[1]&4) || event->raw[2]!=group
        || !gd_entry(&s->game.levels,s->state.level,&data,&size) || size<26*group+6) return false;
    uint32_t offset=dword(data+21);
    return offset<=size-26*group-6 &&
        !memcmp(data+offset+26*group,(uint8_t[]){1,op,0,0,action,0},6);
}

bool stone_well_event(const Stone *s,int x,int y) {
    return s->state.level==41 && cell_script(s,x,y,2,12,80);
}

/* CODE.2 +1afd8, action 25. Attaching the chain and learning
   the name can occur in either order. The remarks are one-shot. */
static void monument(Stone *s) {
    Expedition *e=&s->state;
    if (!stone_flag(e,115)) return;
    bool complete=stone_flag(e,116);
    unsigned flag=complete ? 185 : 186;
    if (!stone_flag(e,flag)) {
        stone_set_flag(e,flag,true);
        e->line=complete ? 1307 : 1308;
        e->speaker=e->party[0].hp ? 0 : 1;
    }
    if (complete && !stone_flag(e,120)) {
        stone_set_flag(e,120,true);
        s->slab_movie=true;
    }
    stone_restore_companion(s);
}

bool stone_chain(Stone *s) {
    Expedition *e=&s->state;
    if (e->level!=41 || e->held!=162 || stone_flag(e,116)) return false;
    /* +3841d probes the projected scenery list for 233. Use the
       native viewport, height threshold 100 and unobstructed rays. */
    double a=e->heading*SP_PI/180;
    for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=233 || p->hidden) continue;
        double dx=p->x_fixed/65536.-e->x,dy=p->y_fixed/65536.-e->y;
        double z=-dx*cos(a)+dy*sin(a);
        if (z<.125 || z>7.125 || fabs(dx*sin(a)+dy*cos(a))*175>z*128) continue;
        for (int j=1;j<=32;j++)
            if (!stone_walkable(&s->map,(int)(e->x+dx*j/32),(int)(e->y+dy*j/32))) return false;
        e->held=65535;
        stone_set_flag(e,116,true);
        stone_restore_companion(s);
        monument(s);
        return true;
    }
    return false;
}

/* CODE.2 +37365, +38226. Use the equipped Coffer of Ra while the
   speaker projects into view. Action 4 drops a quarter at the party,
   then removes actor 68. The hand recovers after 18 ticks (+35974). */
bool stone_rays(Stone *s,unsigned hand) {
    Expedition *e=&s->state;
    if (hand>=4 || e->party[hand/2].items[14+hand%2]!=199) return false;
    if (e->cooldown[hand] || !e->party[hand/2].hp) return true;
    e->cooldown[hand]=18;
    if (e->level!=13 || stone_flag(e,90)) return true;
    double a=e->heading*SP_PI/180;
    for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        if (p->kind!=GD_PLACEMENT_NPC || p->type_id!=68 || p->hidden) continue;
        double dx=p->x_fixed/65536.-e->x,dy=p->y_fixed/65536.-e->y;
        double depth=-dx*cos(a)+dy*sin(a);
        if (depth<.125 || depth>7.125 || fabs(dx*sin(a)+dy*cos(a))*175>depth*128) continue;
        for (int j=1;j<=32;j++)
            if (!stone_walkable(&s->map,(int)(e->x+dx*j/32),(int)(e->y+dy*j/32))) return true;
        e->rays_x=(unsigned)(e->x*65536);
        e->rays_y=(unsigned)(e->y*65536);
        stone_set_flag(e,90,true);
        stone_restore_items(s);
        stone_restore_companion(s);
        s->rays_movie=true;
        break;
    }
    return true;
}

void stone_seal_restore(GdMap *map,const Expedition *e,unsigned level) {
    if (level!=2 && level!=20) return;
    if (level==2 && e->battle) {
        int door=gd_door_index(map,10,20);
        if (door>=0) map->doors[door].initial_closedness=8;
    }
    bool tomb=level==20;
    if (!stone_flag(e,tomb ? 104 : 105)) return;
    unsigned x=tomb ? 40 : 1,y=tomb ? 14 : 19;
    if (x>=map->width || y+1>=map->height) return;
    unsigned k=y*map->width+x;
    map->cells[k]=(map->cells[k]&~63u)|(tomb ? 45 : 47);
    k+=map->width;
    map->cells[k]=(map->cells[k]&~63u)|(tomb ? 43 : 48);
}

static bool advance(Stone *s,double nx,double ny,bool grid) {
    int x=(int)floor(nx),y=(int)floor(ny);
    int ox=(int)s->state.x,oy=(int)s->state.y;
    if (x!=ox && y!=oy && !stone_walkable(&s->map,x,oy) && !stone_walkable(&s->map,ox,y)) return false;
    /* +3e9eb enters the Royal Burial Hall on contact with scenery
       235. The destination angle 362 means absolute DOS heading 2. */
    if (s->state.level==41 && stone_flag(&s->state,120) && x==94 && y==225) {
        for (unsigned i=0;i<s->map.placement_count;i++) {
            const GdPlacement *p=s->map.placements+i;
            if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=235 || p->hidden ||
                hypot(nx-p->x_fixed/65536.,ny-p->y_fixed/65536.)>.45) continue;
            if (!stone_enter(s,30,23.5,24.5)) return false;
            s->state.heading=88;
            return true;
        }
    }
    if (grid && occupied(&s->map,x,y)) return false;
    int tx,ty;
    unsigned dest;
    if (stone_transition(&s->map,x,y,&dest,&tx,&ty)) {
        bool seals=stone_flag(&s->state,104) && stone_flag(&s->state,105);
        if (!stone_crossing_open(&s->game,&s->map,s->state.level,x,y,seals)) return false;
        bool battle=s->state.level==20 && dest==2 && stone_battle_gate(s);
        if (battle) {tx=12;ty=20;}
        int turn=gd_cell_event(&s->map,x,y)->raw[9];
        unsigned origin=s->state.level;
        if (!stone_enter(s,dest,tx+.5,ty+.5)) return false;
        if (origin==41 && dest==0 && x==222 && y==95)
            stone_notice(s,"THE PARTY CLIMBS DOWN THE ROPE INTO THE WELL.");
        else if (origin==0 && dest==41 && x==1 && y==34)
            stone_notice(s,"THE PARTY CLIMBS UP THE ROPE OUT OF THE WELL.");
        stone_turn(s,turn*45.);
        if (battle) {
            s->state.battle=1;
            s->state.heading=0;
            stone_seal_restore(&s->map,&s->state,dest);
        }
        stone_battle_step(s,origin);
        stone_escort(s,true);
        return true;
    }
    if (!stone_walkable(&s->map,x,y)) return false;
    if (!grid) for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        if (p->kind!=GD_PLACEMENT_NPC || p->hidden || !p->in_bounds) continue;
        if (hypot(nx-p->x_fixed/65536.,ny-p->y_fixed/65536.)<.26) return false;
    }
    unsigned before=stone_heat(s);
    s->state.x=nx;
    s->state.y=ny;
    if (ox!=x || oy!=y) {
        if (s->state.level==10 && stone_cat_floor(s,x,y)) return true;
        stone_battle_step(s,s->state.level);
        stone_environment(s,!before);
        /* Group zero on the three ground cells under the stone face.
           Action 12, remark 95 has no once-only flag at C+29acf. */
        if (s->state.level==38 && cell_script(s,x,y,0,12,95)) {
            s->state.line=1321;
            s->state.speaker=s->state.party[0].hp ? 0 : 1;
        }
        if (s->state.level==41 && cell_script(s,x,y,1,11,25)) monument(s);
        if (s->state.level==30 && !stone_flag(&s->state,84) && cell_script(s,x,y,4,11,26))
            stone_village_start(s,53,false);
        const GdCellEvent *trap=gd_cell_event(&s->map,x,y);
        /* C+3fb20 dispatches the entry group. The exit group is -1
           on all eight projectile plates in this pair of levels. */
        if ((s->state.level==15 || s->state.level==16) && trap &&
            trap->raw[0]==3 && (trap->raw[1]&4) && trap->raw[2]<7) {
            const uint8_t *data;
            size_t size;
            if (gd_entry(&s->game.levels,s->state.level,&data,&size) && size>=29) {
                size_t start=dword(data+21),end=dword(data+25);
                if (start<=end && end<=size && end-start>=26u*(1u+trap->raw[2])) {
                    const uint8_t *group=data+start+26u*trap->raw[2];
                    if (group[0]==1 && group[1]==3 && !group[4])
                        stone_set_trap(s,group[3],group[2],group[5]);
                }
            }
        }
        if (s->state.level==30 && stone_royal_floor(s,trap)) return true;
        if (!s->state.level || s->state.level==11) stone_side_floor(s,trap);
        bool tomb_current=stone_ra_event(s,trap);
        bool lower_current=s->state.level==13 && stone_lower_event(s,trap);
        if ((!s->state.level || s->state.level==11 || s->state.level==30 || tomb_current || lower_current || s->state.level==12 || s->state.level==15 || s->state.level==16)
            && trap && trap->raw[0]==7 && (trap->raw[1]&4)
            && trap->raw[6]<4 && trap->raw[7]<=7 && !s->state.force) {
            /* C+3fd35, direction byte in N,E,S,W order, then cell count. */
            static const int dx[]={-1,0,1,0},dy[]={0,1,0,-1};
            unsigned dir=trap->raw[6],count=trap->raw[7],origin=s->state.level;
            s->state.force=1;
            for (unsigned j=0;j<count;j++) {
                bool blocked=false;
                double step=grid ? 1 : .25;
                for (int k=0;k<(grid ? 1 : 4);k++)
                    if (!advance(s,s->state.x+dx[dir]*step,s->state.y+dy[dir]*step,grid)
                        || origin!=s->state.level) {blocked=true;break;}
                if (blocked) break;
            }
            s->state.force=0;
        }
        stone_escort(s,false);
    }
    reveal(s);
    return true;
}

bool stone_move(Stone *s,int forward,int strafe) {
    double a=round(s->state.heading/45)*SP_PI/4;
    double x=floor(s->state.x)+.5+round(-forward*cos(a)+strafe*sin(a));
    double y=floor(s->state.y)+.5+round(forward*sin(a)+strafe*cos(a));
    return advance(s,x,y,true);
}

/* Bound each substep so a slow frame cannot skip a tile or a portal.
   Slide along an obstruction when only one component is blocked. */
bool stone_walk(Stone *s,double forward,double strafe) {
    double a=s->state.heading*SP_PI/180;
    int n=(int)ceil(hypot(forward,strafe)*12);
    if (!n) return false;
    double dx=(-forward*cos(a)+strafe*sin(a))/n,dy=(forward*sin(a)+strafe*cos(a))/n;
    unsigned level=s->state.level;
    bool moved=false;
    for (int i=0;i<n && s->state.level==level;i++) {
        if (s->state.line && s->state.line!=1303) break;
        double x=s->state.x,y=s->state.y;
        if (!advance(s,x+dx,y+dy,false) && !(dy && advance(s,x,y+dy,false))
            && !(dx && advance(s,x+dx,y,false))) break;
        moved=true;
    }
    return moved;
}

static bool contact(Stone *s,const GdPlacement *target) {
    bool lost=s->state.level==0;
    if (lost && s->state.held!=65535) {
        stone_notice(s,"STOW THE HELD ITEM BEFORE TALKING");
        return false;
    }
    if (!lost && ((s->state.level!=10 && s->state.level!=14 && s->state.level!=13 && s->state.level!=12 && s->state.level!=40 && s->state.level!=41) || (s->state.seer && s->state.seer!=381))) return false;
    double best=.75;
    const GdPlacement *candidate=NULL;
    for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=&s->map.placements[i];
        if (p->kind!=GD_PLACEMENT_NPC || (target && target!=p) || (lost && p->type_id!=71) || p->hidden) continue;
        if (p->type_id>=98 && p->type_id<=106 && !stone_can_see_watchers(&s->state)) continue;
        if (p->type_id==80 && stone_flag(&s->state,48)) continue;
        double dx=p->x_fixed/65536.-s->state.x,dy=p->y_fixed/65536.-s->state.y;
        double distance=hypot(dx,dy),angle=s->state.heading*SP_PI/180;
        double facing=(-dx*cos(angle)+dy*sin(angle))/fmax(.001,distance);
        if (distance>(lost || p->type_id==50 ? 1.55 : 1.85) || facing<best) continue;
        bool clear=true;
        for (int step=1;step<8;step++)
            if (!stone_walkable(&s->map,(int)(s->state.x+dx*step/8),(int)(s->state.y+dy*step/8))) clear=false;
        if (clear) {candidate=p;best=facing;}
    }
    if (candidate) {
        const GdPlacement *p=candidate;
        /* A second guest cannot be stored by this party model. Avoid
           entering a conversation that would overwrite a companion. */
        if ((lost || p->type_id==62) && s->state.party[2].maximum) {
            stone_notice(s,"NO FREE COMPANION SLOT");
            return false;
        }
        if (lost) {
            s->state.woman=LOST_MENU;
            if (stone_lost_draw(s)) return true;
            s->state.woman=0;
            return false;
        }
        if (s->state.level==40 && stone_council(p)) return stone_village_start(s,56,true);
        if (p->type_id==54 && !s->state.lute_ticks) return false;
        if (p->type_id!=50) return stone_village_start(s,p->type_id,false);
        for (unsigned h=0;h<2;h++)
            for (unsigned j=0;j<18;j++) if (s->state.party[h].items[j]==143) return false;
        if (s->state.held==143) return false;
        if (!stone_seer_draw(&s->game,s->pixels,373,s->state.party[0].name,s->state.party[1].name,
                        s->state.party[0].portrait,s->state.party[1].portrait)) return false;
        s->state.seer=373;
        return true;
    }
    return false;
}

bool stone_contact(Stone *s) { return contact(s,NULL); }

void stone_use(Stone *s,int x,int y,bool pickup) {
    if (!pickup && stone_wall_use(s,x,y)) return;
    SceneHit hit=scene_pick_at(&s->scene,s->state.level,&s->camera,&s->game,&s->map,
                              2.0,x+.5,y+.5);
    if (hit.kind!=SCENE_HIT_ORIGINAL) return;
    GdPlacement *p=&s->map.placements[hit.index];
    double dx=p->x_fixed/65536.-s->camera.x,dy=p->y_fixed/65536.-s->camera.y;
    if (x<0 || x>=256 || dx*cos(s->camera.yaw)+dy*sin(s->camera.yaw)>s->walls[x].depth) return;
    if (!pickup && p->kind==GD_PLACEMENT_AUXILIARY && p->type_id==233 && stone_chain(s)) return;
    if (!pickup && p->kind==GD_PLACEMENT_NPC && stone_enemy(&s->game,p->type_id)) {
        for (unsigned hand=0;hand<4;hand++) {
            StoneHero *h=s->state.party+hand/2;
            if (h->hp && !s->state.cooldown[hand] && stone_recovery(&s->game,h->items[14+hand%2])) {
                stone_attack(s,hand);
                break;
            }
        }
        return;
    }
    if (!pickup && p->kind==GD_PLACEMENT_NPC) { contact(s,p); return; }
    if (!pickup || p->kind!=GD_PLACEMENT_OBJECT || p->type_id>=s->game.object_definitions.count
        || hit.index>=SP_MAX_ITEMS) return;
    const uint8_t *row=s->game.object_definitions.bytes+4+65*p->type_id;
    if (row[45]>254 || s->state.held!=65535) return;
    s->state.held=p->type_id;
    if (p->type_id==148) stone_battle_pickup(s);
    p->hidden=true;
    s->state.taken[s->state.level][hit.index/8]|=1u<<(hit.index%8);
    char name[48];
    snprintf(name,sizeof name,"YOU PICK UP %.32s",(const char *)row);
    stone_notice(s,name);
}

bool stone_quick_party(Stone *s,StoneHero *party) {
    return quick(s,party,false);
}

bool stone_start(Stone *s) {
    s->scroll_item=s->battle_movie=0;
    s->rays_movie=false;
    memset(&s->state,0,sizeof s->state);
    return quick(s,s->state.party,true);
}

/* C+381d0. The game tests the timer even without a MIDI device. */
bool stone_lute(Stone *s) {
    Expedition *e=&s->state;
    if (e->held!=198 || s->map.music_track==61) return false;
    e->lute_ticks=540;
    if (s->music) {
        stone_score_stop(s->score);
        s->score=stone_world_score(s);
    }
    stone_notice(s,"TEKHEN'S LUTE");
    return true;
}

void stone_desert_tick(Stone *s) {
    Expedition *e=&s->state;
    if (e->lute_ticks && !--e->lute_ticks && s->music) {
        stone_score_stop(s->score);
        s->score=stone_world_score(s);
    }
    if (e->ghost_ticks && !--e->ghost_ticks) stone_restore_companion(s);
    if (e->level!=41 || e->lute_ticks || e->ghost_ticks || stone_flag(e,107)
        || s->map.placement_count<=234) return;
    /* C+2728a, C+2c66d. The Grieving Ghost vanishes for one game hour.
       Her first two remarks alternate until the lute is recovered. */
    GdPlacement *p=s->map.placements+234;
    if (p->kind!=GD_PLACEMENT_NPC || p->type_id!=54 || p->hidden ||
        fabs(p->x_fixed/65536.-e->x)>1.5 || fabs(p->y_fixed/65536.-e->y)>1.5) return;
    p->hidden=true;
    e->ghost_ticks=1080;
    bool lute=e->held==198;
    for (unsigned i=0;i<3;i++) if (e->party[i].maximum)
        for (unsigned j=0;j<18;j++) if (e->party[i].items[j]==198) lute=true;
    if (lute) {
        if (stone_flag(e,172)) return;
        e->line=1294;
        stone_set_flag(e,172,true);
    } else {
        bool again=stone_flag(e,170);
        e->line=again ? 1293 : 1292;
        stone_set_flag(e,170,!again);
        stone_set_flag(e,171,again);
    }
    e->speaker=e->party[0].hp ? 0 : 1;
}

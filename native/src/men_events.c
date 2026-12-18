#include "men_events.h"
#include "men_patrol.h"
#include "men_final.h"
#include "men_underdark.h"
#include "campaign.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Section 5 has 50 groups of five-byte instructions. These bits describe
   repeatable changes to a group, never pointers into the borrowed archive. */
bool men_controls(int level) {
    return level==18 || level==21 || level==24 || level==27 || level==30 || level==35 || level==44 ||
           level==47 || level==49 || level==50 || level==51 || level==53 || level==54;
}

static void message(MenPlay *g,const char *label) {
    snprintf(g->state.ui.message,sizeof g->state.ui.message,"%s",label);
}

static bool has(const MenUI *u,int item) {
    for (int i=0;i<4;i++) if (u->hero[i].name[0])
        for (int j=0;j<24;j++) if (u->hero[i].items[j]==item) return true;
    return false;
}

static void material(MenMap *m,const uint8_t *r) {
    if (r[3]>=m->grid.width || r[2]>=m->grid.height) return;
    uint16_t *v=m->grid.cells+r[3]+r[2]*m->grid.width;
    *v=(*v&~63u)|(r[4]&63);
}

enum { HORN_SOUND=1u<<18, RANGER_CAPTURED=1u<<19, RELIC_WARNING=1u<<23 };

/* C+2b0c8 replaces scenery 145 in place and releases object 139
   0x5000 units farther along X. The extra object follows the static ones. */
static bool reveal(MenMap *m,MenState *s) {
    GdMap *map=&m->grid;
    unsigned count=0;
    GdPlacement *statue=NULL;
    for (unsigned i=0;i<map->placement_count;i++) {
        GdPlacement *p=map->placements+i;
        if (p->kind==GD_PLACEMENT_AUXILIARY && p->type_id==145) statue=p;
        if (p->kind==GD_PLACEMENT_OBJECT) count++;
    }
    if (!statue || count>=64) return false;
    statue->type_id=146;
    map->placements[map->placement_count++]=(GdPlacement){.in_bounds=true,
        .kind=GD_PLACEMENT_OBJECT,.type_id=139,.x_fixed=statue->x_fixed+0x5000,
        .y_fixed=statue->y_fixed,.hidden=s->areas[24].taken[count]!=0};
    s->story.flags|=HORN_SOUND;
    return true;
}

void men_horn(MenPlay *g) {
    MenState *s=&g->state;
    if (!has(&s->ui,80)) { message(g,"The party needs a horn"); return; }
    if (s->level==24 && !(s->story.flags&HORN_SOUND)) {
        double angle=s->angle*0.017453292519943295;
        for (unsigned i=0;i<g->map.grid.placement_count;i++) {
            const GdPlacement *p=g->map.grid.placements+i;
            if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=145) continue;
            double x=p->x_fixed/65536.-s->x,y=p->y_fixed/65536.-s->y;
            double range=hypot(x,y);
            if (range<1.7 && y*cos(angle)-x*sin(angle)>.75*range && reveal(&g->map,s)) {
                message(g,"A chalice appears");
                return;
            }
        }
    }
    message(g,"No response to the horn");
}

bool men_event_restore(MenMap *m,MenState *s) {
    if (s->count>MEN_MAX_SHOTS || s->phase>=1000) return false;
    for (unsigned i=0;i<s->count;i++) {
        const MenShot *p=s->shots+i;
        if (p->kind>6 || p->direction>7 || p->x<0 || p->y<0 ||
            p->x>=(512<<16) || p->y>=(512<<16)) return false;
    }
    if (!men_controls(m->level)) return !s->count || m->level!=s->level;
    GdMap *map=&m->grid;
    GdPlacement *all=realloc(map->placements,(map->placement_count+MEN_MAX_SHOTS+2)*sizeof *all);
    if (!all) return false;
    map->placements=all;
    if (m->level==24 && (s->story.flags&HORN_SOUND) && !reveal(m,s)) return false;
    if (m->level==35) {
        /* Reserve both slots in group order even when the second plate
           is crossed first. Object indices stay relative to the object list. */
        if (map->placement_count<63 || map->placements[62].kind!=GD_PLACEMENT_NPC) return false;
        memmove(all+65,all+63,(map->placement_count-63)*sizeof *all);
        map->placement_count+=2;
        for (int j=0;j<2;j++) {
            const uint8_t *r=m->actions+26*(19+j);
            if (r[1]!=13 || r[4]!=13 || r[3]>=map->width || r[2]>=map->height) return false;
            all[63+j]=(GdPlacement){.kind=GD_PLACEMENT_NPC,.type_id=r[4],.in_bounds=true,
                .x_fixed=r[3]*65536u+32768,.y_fixed=r[2]*65536u+32768,
                .hidden=!(s->triggers[35].disabled&(1ULL<<(19+j)))};
        }
    }
    m->switches=s->triggers[m->level].changed;
    for (int i=0;i<50;i++) if (m->switches & (1ULL<<i)) {
        const uint8_t *row=m->actions+26*i;
        for (int j=0;j<row[0] && j<5;j++) if (row[j*5+1]==4) material(m,row+j*5);
    }
    return true;
}

/* C+25964 rejects an occupied doorway even when a group temporarily
   sets the interactive flag. Keep the saved door and visible door in sync. */
static void toggle_door(MenPlay *g,int x,int y) {
    GdMap *map=&g->map.grid;
    int index=gd_door_index(map,x,y);
    if ((unsigned)index>=64) return;
    GdDoor *door=map->doors+index;
    if ((door->raw[1]&64) || door->raw[7]) return;
    if (fabs(g->state.x-x-.5)<.844 && fabs(g->state.y-y-.5)<.844) return;
    for (unsigned i=0;i<map->placement_count;i++) {
        const GdPlacement *p=map->placements+i;
        if (!p->hidden && p->kind==GD_PLACEMENT_NPC &&
            (int)(p->x_fixed>>16)==x && (int)(p->y_fixed>>16)==y) return;
    }
    door->initial_closedness=door->initial_closedness?0:8;
    g->state.areas[g->state.level].open[index]=!door->initial_closedness;
    message(g,door->initial_closedness?"Door closes":"Door opens");
}

/* C+409 maps action parameters 0/3 to fire, 1/4 to lightning
   and 2/5 to an aimed projectile. Positions are signed 16.16. */
static void launch(MenPlay *g,const uint8_t *r) {
    MenState *s=&g->state;
    if (s->count>=MEN_MAX_SHOTS || r[4]>5 || r[3]>=g->map.grid.width || r[2]>=g->map.grid.height) return;
    int kind=((int[]){0,1,6})[r[4]%3];
    int dir=(8-r[5])&7;
    if (kind==6) dir=((int)lround(atan2(r[3]+.5-s->x,s->y-r[2]-.5)*4/3.141592653589793)+8)&7;
    if (!s->count) s->phase=0;
    s->shots[s->count++]=(MenShot){.x=(r[3]<<16)+32768,.y=(r[2]<<16)+32768,.kind=kind,.direction=dir};
    message(g,kind==0?"Fireball!":kind==1?"Lightning!":"Incoming missile!");
    audio_request(&g->audio,248+(kind==0?27:kind==1?54:56),70,0,1);
}

static void run_group(MenPlay *g,int group) {
    if ((unsigned)group>=50) return;
    MenMap *m=&g->map;
    MenTriggers *t=&g->state.triggers[m->level];
    if (t->disabled&(1ULL<<group)) return;
    const uint8_t *row=m->actions+26*group;
    for (int i=0;i<row[0] && i<5;i++) {
        const uint8_t *r=row+i*5;
        int x=r[3],y=r[2];
        switch (r[1]) {
        case 0: {
            /* C+27a opens a closed door. It never toggles an open one. */
            int index=gd_door_index(&m->grid,x,y);
            if (m->level==35 && index>=0 && m->grid.doors[index].initial_closedness)
                toggle_door(g,x,y);
            break;
        }
        case 12:
            if (m->level==51) men_final_group(g,r[4]);
            if (m->level==35 && r[4]==11 && !(g->state.quest&MEN_CHASM) &&
                has(&g->state.ui,264)) {
                g->state.quest|=MEN_CHASM;
                g->state.story.text=967;
                g->state.story.speaker=-1;
            }
            break;
        case 13:
            if (m->level==35 && (group==19 || group==20))
                m->grid.placements[63+group-19].hidden=false;
            break;
        case 1: {
            /* Tower Sorcere groups 16..23 disable the portal touched by
               the corresponding toggle in groups 8..15 (C+354, C+39e). */
            if (m->level==44 && group>=16 && group<=23)
                t->changed|=1ULL<<group;
            const uint8_t *e=men_event(m,x,y,3);
            if (e && e[2]<50) t->disabled|=1ULL<<e[2];
            break;
        }
        case 2:
            if (m->level==44 && group>=8 && group<=15) {
                for (int j=16;j<=23;j++) {
                    const uint8_t *target=m->actions+26*j;
                    if (target[1]==1 && target[3]==x && target[2]==y)
                        t->changed^=1ULL<<j;
                }
            } else toggle_door(g,x,y);
            break;
        case 3: launch(g,r); break;
        case 4: material(m,r); t->changed|=1ULL<<group; break;
        case 11:
            if (m->level==50 || m->level==51) men_final_group(g,r[4]);
            if (m->level==53 && r[4]==33) men_patrol_start(g);
            if (m->level==30 && r[4]==29) men_gate_begin(g);
            /* C+1687c, C+16929. A darkness attack removes Drizzt and his gear. */
            if (m->level==18 && r[4]==30 && !(g->state.story.flags&RANGER_CAPTURED)) {
                MenUI *u=&g->state.ui;
                for (int j=2;j<4;j++) if (!strcmp(u->hero[j].name,"DRIZZT")) {
                    for (int i=0;i<4;i++) for (int k=0;k<24;k++) {
                        int *id=u->hero[i].items+k;
                        if (*id==21 || *id==22 || *id==120 || *id==121) *id=-1;
                    }
                    /* Preserve other cargo in remaining backpacks when there is room. */
                    for (int k=0;k<24;k++) {
                        int id=u->hero[j].items[k];
                        for (int i=0;i<4 && id>=0;i++) if (i!=j && u->hero[i].name[0])
                            for (int n=4;n<24;n++) if (u->hero[i].items[n]<0) {
                                u->hero[i].items[n]=id;
                                id=-1;
                                break;
                            }
                    }
                    memset(u->hero+j,0,sizeof u->hero[j]);
                    for (int k=0;k<24;k++) u->hero[j].items[k]=-1;
                    if (u->selected==j) u->selected=0;
                    g->state.armor[j]=g->state.web_ms[j]=0;
                    g->state.story.flags|=RANGER_CAPTURED;
                    /* C+168dc posts observation 25 with index 39.
                       C+169a3 then schedules observation 7 (14, 15). */
                    g->state.story.text=987;
                    g->state.story.speaker=-1;
                    break;
                }
            }
            if (r[4]==31 && m->level==24 && !(t->disabled&(1ULL<<group))) {
                if (has(&g->state.ui,118) && has(&g->state.ui,139)) {
                    toggle_door(g,48,35);
                    if (men_passable(m,48,35)) t->disabled|=1ULL<<group;
                } else if (!has(&g->state.ui,118) && !has(&g->state.ui,139) &&
                           !(g->state.story.flags&RELIC_WARNING)) {
                    /* C+24f0e suppresses message 21 if either relic is held. */
                    g->state.story.flags|=RELIC_WARNING;
                    g->state.story.text=982;
                    g->state.story.speaker=-1;
                }
            }
            break;
        }
    }
    m->switches=t->changed;
}

void men_cross(MenPlay *g,int x,int y,int field) {
    if (!men_controls(g->state.level)) return;
    /* C+33ebd turns the party through half a revolution. Group 24 on
       the first floor disables all four such cells with opcode 1. */
    const uint8_t *turn=men_event(&g->map,x,y,6);
    if (field==2 && turn && (turn[1]&4) && !turn[6] &&
        !(g->state.level==21 && (g->map.switches&(1ULL<<24)))) {
        g->state.angle=remainder(g->state.angle+180,360);
        message(g,"The room spins!");
    }
    const uint8_t *e=men_event(&g->map,x,y,3);
    if (e && (e[1]&4) && e[field]<50) run_group(g,e[field]);
}

/* The four face numbers match the renderer. The original additionally
   checks the projected hit rectangle. Space operates the facing panel. */
bool men_switch(MenPlay *g,int x,int y) {
    MenState *s=&g->state;
    if (!men_controls(s->level)) return false;
    if (x!=(int)s->x && y!=(int)s->y) return false;
    int face=x>(int)s->x?0:x<(int)s->x?2:y>(int)s->y?3:1;
    for (int type=2;type<=4;type+=2) {
        const uint8_t *e=men_event(&g->map,x,y,type);
        if (!e || e[14]!=face || e[2]>=50) continue;
        /* L24 group 36 sets the wall material and enables the companion
           switch in group 35 with opcode zero. */
        if (!(e[1]&4) && !(s->level==24 && e[2]==35 &&
            (g->map.switches&(1ULL<<36)))) continue;
        if (type==4 && !has(&s->ui,e[6])) {
            char name[41];
            campaign_item_name(men_game(g->data),e[6],name);
            snprintf(s->ui.message,sizeof s->ui.message,"Requires %.40s",name);
            return true;
        }
        if (type==2 && s->level!=35) s->triggers[s->level].changed^=1ULL<<e[2];
        audio_request(&g->audio,222+(type==4?6:3),65,0,1);
        message(g,type==4?"Unlocked":"Switch");
        run_group(g,e[2]);
        return true;
    }
    return false;
}

/* C+9d70 and C+f78c use the spell damage and class save tables
   from the same validated CODE.2 as men_ui_tables. */
static void hit_party(MenPlay *g,unsigned kind) {
    MenState *s=&g->state;
    const uint8_t *code;
    size_t size;
    if (!men_file(g->data,"CODE.2",&code,&size) || size!=650385) return;
    const uint8_t *dice=code+565584+kind*4;
    Campaign rng={.random=s->ui.seed};
    int total=0;
    for (int j=0;j<4;j++) {
        MenHero *h=&s->ui.hero[j];
        if (h->hp<=0) continue;
        bool resist=(kind==1 && (h->items[0]==30 || h->items[1]==30));
        int amount=campaign_roll(&rng,dice[0],dice[1]-(resist?2:0),dice[2],0);
        int job=h->job>=6?0:h->job;
        int save=code[567232+92*job+4*h->level]+(resist?2:0);
        if (campaign_roll(&rng,1,20,0,0)>=save) amount/=2;
        CampaignMember pc={.hp=h->hp,.max_hp=h->max_hp,.spell_armor=s->armor[j]};
        campaign_hurt_member(&pc,amount);
        total+=h->hp-pc.hp;
        h->hp=pc.hp;
        s->armor[j]=pc.spell_armor;
    }
    s->ui.seed=rng.random;
    snprintf(s->ui.message,sizeof s->ui.message,"Trap hits party for %d",total);
}

/* C+28290, C+33f10. A grid update advances one cell, free movement
   clamps 0xc000 to 0xafff. The precise update frequency is provisional. */
void men_projectiles(MenPlay *g,uint64_t elapsed) {
    MenState *s=&g->state;
    if (!s->count) return;
    uint32_t ticks=s->phase+(uint32_t)(elapsed>60000?60000:elapsed)*18;
    s->phase=ticks%1000;
    static const int dx[]={0,-1,-1,-1,0,1,1,1},dy[]={1,1,0,-1,-1,-1,0,1};
    for (unsigned step=0;step<ticks/1000 && s->count;step++) {
        unsigned kept=0;
        for (unsigned j=0;j<s->count;j++) {
            MenShot p=s->shots[j];
            int delta=!g->free_move?65536:(p.direction&1)?31858:0xafff;
            p.x+=delta*dx[p.direction];
            p.y+=delta*dy[p.direction];
            if (p.x<0 || p.y<0 || !men_passable(&g->map,p.x>>16,p.y>>16)) continue;
            if (fabs(s->x*65536-p.x)<=0x8fa0 && fabs(s->y*65536-p.y)<=0x8fa0) {
                hit_party(g,p.kind);
                if (p.kind!=1) continue;
            }
            p.frame++;
            s->shots[kept++]=p;
        }
        s->count=kept;
    }
}

/* Reserve space at level load. The caller restores the count after drawing,
   keeping the persistent placement indices and combat targets unchanged. */
void men_show_projectiles(MenPlay *g) {
    GdMap *m=&g->map.grid;
    for (unsigned i=0;i<g->state.count;i++) {
        const MenShot *p=g->state.shots+i;
        m->placements[m->placement_count++]=(GdPlacement){.kind=GD_PLACEMENT_KIND_COUNT,
            .type_id=p->kind,.x_fixed=p->x,.y_fixed=p->y,.in_bounds=true,
            .frame_offset=p->frame,.raw={[10]=p->direction}};
    }
}

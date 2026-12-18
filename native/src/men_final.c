#include "men_final.h"
#include "men_underdark.h"
#include "campaign.h"
#include <stdlib.h>
#include <string.h>

/* The original placements always precede the actors created by C+10.
   Keep the same indices through saves and reserve dormant slots for
   each wave separately, even if Malice dies before the ritual. */
enum { YOCHOL=35, PRIESTESS=42, RIZZEN=25 };
static const uint8_t temple[]={4,9,9,9,9,9,9,27,25,25,25};
static const uint8_t residence[]={30,25,25,25};

static bool say(MenState *s,int text,int speaker) {
    s->story.text=text;
    s->story.speaker=speaker;
    s->story.count=0;
    return true;
}

static void hide_helm(MenMap *m,MenState *s) {
    for (unsigned i=0;i<m->grid.placement_count;i++) {
        GdPlacement *p=m->grid.placements+i;
        if (p->kind==GD_PLACEMENT_OBJECT && p->type_id==164) {
            if (p->hidden) s->house|=MEN_HELM_TAKEN;
            p->hidden=true;
        }
    }
}

bool men_final_restore(MenMap *m,MenState *s) {
    if (m->level!=50 && m->level!=51) return true;
    GdMap *map=&m->grid;
    MenLevel *a=&s->areas[m->level];
    bool ritual=m->level==50;
    unsigned first=ritual?YOCHOL:RIZZEN;
    unsigned extra=ritual?sizeof temple:sizeof residence;
    unsigned n=map->placement_count;
    if (n<first || n>65535) return false;
    for (unsigned i=0;i<n;i++)
        if ((map->placements[i].kind==GD_PLACEMENT_NPC)!=(i<first)) return false;
    GdPlacement *p=realloc(map->placements,(n+extra+MEN_MAX_SHOTS+2)*sizeof *p);
    if (!p) return false;
    map->placements=p;
    memmove(p+first+extra,p+first,(n-first)*sizeof *p);
    map->placement_count+=extra;
    for (unsigned i=first;i<first+extra;i++) {
        bool present=a->x[i] && a->y[i];
        if (present && (a->x[i]/256u>=map->width || a->y[i]/256u>=map->height)) return false;
        p[i]=(GdPlacement){.kind=GD_PLACEMENT_NPC,
            .type_id=(ritual?temple:residence)[i-first],
            .in_bounds=present,.hidden=!present || a->hp[i]<0,
            .x_fixed=a->x[i]*256u,.y_fixed=a->y[i]*256u};
    }
    /* Flag 75 follows the ambush or taking chest 377 (C+264a8). */
    if (ritual && ((s->house&MEN_RIZZEN) || men_carried(&s->ui,377)))
        for (unsigned i=0;i<first;i++) if (p[i].type_id==69) p[i].hidden=true;
    if (!ritual && (s->house&MEN_RIZZEN)) hide_helm(m,s);
    return true;
}

static void spawn(MenPlay *g,Campaign *rng,int slot,int x,int y) {
    MenLevel *a=&g->state.areas[g->map.level];
    GdPlacement *p=g->map.grid.placements+slot;
    /* C+d8 consumes the hit dice before choosing the next position. */
    const uint8_t *npc=men_game(g->data)->npc_definitions.bytes+4+88*p->type_id;
    a->hp[slot]=campaign_roll(rng,npc[48],8,0,0);
    a->x[slot]=x*256+128;
    a->y[slot]=y*256+128;
    p->x_fixed=a->x[slot]*256u;
    p->y_fixed=a->y[slot]*256u;
    p->in_bounds=true;
    p->hidden=false;
}

/* C+178fc and C+2025b both try random centers in the same 15x6
   rectangle. Bound retries, then scan the rectangle for a free cell. */
static bool vacant(MenPlay *g,int x,int y) {
    if (!men_passable(&g->map,x,y)) return false;
    /* Mode 400 in C+33664 skips scenery. C+3303a, C+332e0 still
       reject occupied positions, including the party (D+8f68). */
    int fx=x*65536+32768,fy=y*65536+32768;
    if (abs(fx-(int)(g->state.x*65536))<=0x8fa0 &&
        abs(fy-(int)(g->state.y*65536))<=0x8fa0) return false;
    const uint8_t *defs=men_game(g->data)->npc_definitions.bytes+4;
    for (unsigned i=0;i<g->map.grid.placement_count;i++) {
        GdPlacement *p=g->map.grid.placements+i;
        if (p->hidden || !p->in_bounds || p->kind!=GD_PLACEMENT_NPC) continue;
        const uint8_t *npc=defs+88*p->type_id;
        int radius=1000+npc[24]+256*npc[25];
        if (abs(fx-(int)p->x_fixed)<=radius && abs(fy-(int)p->y_fixed)<=radius) return false;
    }
    return true;
}

static void wave(MenPlay *g,Campaign *rng,int first,int count) {
    for (int i=0;i<count;i++) {
        for (int n=-128;n<90;n++) {
            int x=n<0?10+campaign_roll(rng,1,15,0,0):11+n%15;
            int y=n<0?campaign_roll(rng,1,6,0,0):1+n/15;
            if (!vacant(g,x,y)) continue;
            spawn(g,rng,first+i,x,y);
            break;
        }
    }
}

void men_final_group(MenPlay *g,int param) {
    MenState *s=&g->state;
    if (s->level==50 && param==10 && !(s->house&MEN_RITUAL)) {
        /* C+178c6, following the arrival plate at (18,6). */
        s->house|=MEN_RITUAL;
        say(s,780,28);
        Campaign rng={.random=s->ui.seed};
        spawn(g,&rng,YOCHOL,18,3);
        wave(g,&rng,YOCHOL+1,6);
        s->ui.seed=rng.random;
    }
    if (s->level!=51) return;
    if (param==32 && !(s->house&MEN_RIZZEN)) {
        /* C+16a74 removes the level object and writes #164 to
           container 24. All three triggering plates share group 21. */
        s->house|=MEN_RIZZEN;
        say(s,1000,-1);
        hide_helm(&g->map,s);
        Campaign rng={.random=s->ui.seed};
        spawn(g,&rng,RIZZEN,32,2);
        spawn(g,&rng,RIZZEN+1,34,1);
        spawn(g,&rng,RIZZEN+2,34,2);
        spawn(g,&rng,RIZZEN+3,27,1);
        s->ui.seed=rng.random;
    }
    if (param==36 || param==42) {
        s->triggers[51].disabled|=UINT64_C(1)<<(param==36?20:22);
        say(s,param==36?999:1008,-1);
    }
}

/* C+20220 sets flag 87 on the second wave. C+2014c tests that
   flag on a priestess death, without comparing the actor slot. */
bool men_final_kill(MenPlay *g,int type_id) {
    MenState *s=&g->state;
    if (type_id==28 && s->level==50 && !(s->house&MEN_MALICE_DEAD)) {
        s->house|=MEN_MALICE_DEAD;
        say(s,986,-1);
        Campaign rng={.random=s->ui.seed};
        wave(g,&rng,PRIESTESS,4);
        s->ui.seed=rng.random;
    }
    if (type_id!=27 || !(s->house&MEN_MALICE_DEAD) || (s->house&MEN_END)) return false;
    s->house|=MEN_END;
    return true;
}

/* Conversations 20 and 21. C+1aed6 and C+1aee5 queue party
   observations after the guards finish. Neither opens the prison. */
bool men_final_converse(MenPlay *g,int index) {
    MenState *s=&g->state;
    if ((unsigned)index>=g->map.grid.placement_count) return false;
    GdPlacement *p=g->map.grid.placements+index;
    int id=p->type_id;
    if (p->kind!=GD_PLACEMENT_NPC || p->hidden ||
        !((id==69 && s->level==50) || (id==70 && s->level==49))) return false;
    const uint8_t *r;
    size_t n;
    int base=id==69?667:668;
    if (!men_record(g->data,9,369+id,&r,&n) || n<28 || r[2]!=39 ||
        r[6]!=25 || r[8]+256*r[9]!=base || r[10]!=23 || r[22]!=43) return false;
    return say(s,base,id);
}

bool men_final_answer(MenPlay *g,int choice) {
    MenState *s=&g->state;
    if (choice) return false;
    switch (s->story.text) {
    case 668: return say(s,669,70);
    case 669:
        if (s->house&MEN_PRISONERS) break;
        s->house|=MEN_PRISONERS;
        return say(s,996,-1);
    case 667:
        if (s->house&MEN_ANTECHAMBER) break;
        s->house|=MEN_ANTECHAMBER;
        return say(s,998,-1);
    case 780: case 986: case 996: case 998: case 999: case 1000: case 1008: break;
    default: return false;
    }
    return say(s,0,-1);
}

bool men_final_chest(MenPlay *g) {
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    if (!men_carried(u,377)) return false;
    bool key=!(s->house&MEN_BLACK_KEY);
    bool helm=(s->house&MEN_RIZZEN) && !(s->house&MEN_HELM_TAKEN);
    if (!key && !helm && (men_carried(u,378) || men_carried(u,379))) return false;
    const uint8_t *code,*item=campaign_item(men_game(g->data),377);
    size_t size;
    if (!item || item[47]!=1 || item[49]!=24 ||
        !men_file(g->data,"CODE.2",&code,&size) || size!=650385) return false;
    const uint8_t *d=code+0x83324,*box=d+0x8120+14*item[49];
    unsigned offset=box[5]+256*box[6];
    if (box[0]!=8 || box[7] || box[8] || offset!=0x7ac2 ||
        d[offset+8]!=148 || d[offset+9]) return false;
    MenHero *h=&u->hero[u->selected];
    const char *msg=key || helm?"Make room in this pack":"The chest is empty";
    for (int j=4;j<24 && h->hp>0 && (key || helm);j++) if (h->items[j]<0) {
        if (key) {
            h->items[j]=d[offset+8];
            s->house|=MEN_BLACK_KEY;
            key=false;
            msg=helm?"Black gem key taken. Helm still inside":"Recovered the black gem key";
        } else {
            h->items[j]=164;
            s->house|=MEN_HELM_TAKEN;
            helm=false;
            msg="Recovered the helm with its crest";
        }
    }
    snprintf(u->message,sizeof u->message,"%s",msg);
    return true;
}

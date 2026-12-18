#include "men_patrol.h"
#include "men_underdark.h"
#include <stdlib.h>
#include <string.h>

/* The supported Mantle map has 24 NPCs and 12 objects. The original
   fighters on this map carry no insignia. Only the four added by
   CODE.2 C+16b32..16ba5 receive item 90 in their first loot slot. */
enum { MANTLE=53, ACTORS=24, OBJECTS=12, PATROL=4, FIGHTER=25, INSIGNIA=90 };
static const uint8_t spawn[PATROL][2]={{27,6},{29,6},{30,5},{27,2}};

bool men_patrol_prepare(MenMap *m,MenState *s) {
    if (m->level!=MANTLE) return true;
    GdMap *map=&m->grid;
    unsigned n=map->placement_count;
    if (n<ACTORS+OBJECTS || !map->placements) return false;
    for (unsigned i=0;i<n;i++) {
        GdPlacementKind kind=i<ACTORS?GD_PLACEMENT_NPC:
            i<n-OBJECTS?GD_PLACEMENT_AUXILIARY:GD_PLACEMENT_OBJECT;
        if (map->placements[i].kind!=kind) return false;
    }
    MenLevel *area=&s->areas[MANTLE];
    for (int j=0;j<PATROL;j++) {
        int i=ACTORS+j;
        if (spawn[j][0]>=map->width || spawn[j][1]>=map->height ||
            area->x[i]/256>=map->width || area->y[i]/256>=map->height) return false;
    }
    /* Keep actors first and objects last so the ordinary combat and
       inventory paths use stable indices for both existing and new rows. */
    GdPlacement *all=realloc(map->placements,(n+2*PATROL)*sizeof *all);
    if (!all) return false;
    map->placements=all;
    memmove(all+ACTORS+PATROL,all+ACTORS,(n-ACTORS)*sizeof *all);
    map->placement_count=n+2*PATROL;
    for (int j=0;j<PATROL;j++) {
        all[ACTORS+j]=(GdPlacement){.kind=GD_PLACEMENT_NPC,.type_id=FIGHTER,
            .in_bounds=true,.hidden=true,.x_fixed=spawn[j][0]*65536u+32768,
            .y_fixed=spawn[j][1]*65536u+32768};
        all[n+PATROL+j]=(GdPlacement){.kind=GD_PLACEMENT_OBJECT,
            .type_id=INSIGNIA,.in_bounds=true,.hidden=true};
    }
    return true;
}

void men_patrol_restore(MenMap *m,MenState *s) {
    if (m->level!=MANTLE) return;
    GdMap *map=&m->grid;
    MenLevel *area=&s->areas[MANTLE];
    for (int j=0;j<PATROL;j++) {
        int i=ACTORS+j;
        GdPlacement *actor=map->placements+i;
        GdPlacement *loot=map->placements+map->placement_count-PATROL+j;
        bool dead=area->hp[i]<0;
        actor->hidden=!(s->house&MEN_PATROL) || dead;
        loot->hidden=!(s->house&MEN_PATROL) || !dead || area->taken[OBJECTS+j];
        loot->x_fixed=actor->x_fixed;
        loot->y_fixed=actor->y_fixed;
    }
}

void men_patrol_start(MenPlay *g) {
    /* Both entrances call group 0. C+16b00 requires flag 78 and sets
       flag 82 once, before the first spawn. */
    MenState *s=&g->state;
    if (g->map.level!=MANTLE || !(s->house&MEN_RETURNED) || (s->house&MEN_PATROL)) return;
    s->house|=MEN_PATROL;
    men_patrol_restore(&g->map,s);
}

/* C+26694..266ff checks a death drop in mode 400. The dying actor
   still occupies its collision box at C+105ec. Free movement therefore
   falls back to the party. Step first tries the center of the cell. */
static bool clear_center(MenPlay *g,int index,int x,int y) {
    const GdMap *map=&g->map.grid;
    unsigned cell=map->cells[(y>>16)*map->width+(x>>16)];
    if ((cell&63) && (cell&0xa00)!=0xa00) return false;
    const uint8_t *defs=men_game(g->data)->npc_definitions.bytes+4;
    for (int i=0;i<ACTORS+PATROL;i++) {
        const GdPlacement *p=map->placements+i;
        if (!p->in_bounds || (p->hidden && i!=index)) continue;
        const uint8_t *npc=defs+88*p->type_id;
        int radius=1000+npc[24]+256*npc[25];
        if (abs(x-(int)p->x_fixed)<=radius && abs(y-(int)p->y_fixed)<=radius) return false;
    }
    return true;
}

void men_patrol_death(MenPlay *g,int index) {
    MenState *s=&g->state;
    if (g->map.level!=MANTLE || !(s->house&MEN_PATROL) ||
        index<ACTORS || index>=ACTORS+PATROL) return;
    MenLevel *area=&s->areas[MANTLE];
    GdMap *map=&g->map.grid;
    GdPlacement *actor=map->placements+index;
    GdPlacement *loot=map->placements+map->placement_count-PATROL+(index-ACTORS);
    if (!loot->hidden || area->taken[OBJECTS+index-ACTORS]) return;
    int x=(actor->x_fixed&0xffff0000u)+32768;
    int y=(actor->y_fixed&0xffff0000u)+32768;
    if (g->free_move || !clear_center(g,index,x,y)) {
        x=(int)(s->x*65536.);
        y=(int)(s->y*65536.);
    }
    /* Once dead, the actor no longer moves. Its saved position tracks
       the drop so leaving the level cannot move or duplicate it. */
    area->x[index]=(uint16_t)(x>>8);
    area->y[index]=(uint16_t)(y>>8);
    loot->x_fixed=area->x[index]*256u;
    loot->y_fixed=area->y[index]*256u;
    loot->hidden=false;
}

#include "stone.h"
#include <math.h>

/* LEVELS 18 and 20. Group numbers refer to section 5, while door
   numbers are indices in the decoded column order. */
static unsigned word(const uint8_t *p) {
    return p[0]+256u*p[1];
}

static void material(GdMap *map,unsigned x,unsigned y,unsigned value) {
    unsigned i=y*map->width+x;
    map->cells[i]=(map->cells[i]&~63u)|value;
}

static void enable(GdMap *map,unsigned x,unsigned y,bool active) {
    for (unsigned j=map->event_columns[x];j<map->event_columns[x+1];j++) {
        GdCellEvent *ev=map->events+j;
        if (ev->raw[4]!=y) continue;
        if (active) ev->raw[1]|=4;
        else ev->raw[1]&=~4u;
    }
}

static const uint8_t *actions(Stone *s,unsigned level,unsigned group) {
    const uint8_t *data;
    size_t size;
    if (!gd_entry(&s->game.levels,level,&data,&size) || size<29 || group>=32) return NULL;
    size_t start=word(data+21)+65536u*word(data+23);
    size_t end=word(data+25)+65536u*word(data+27);
    if (end>size || start>end || end-start<26*(group+1)) return NULL;
    return data+start+26*group;
}

void stone_ra_restore(Stone *s,GdMap *map,const Expedition *e) {
    /* On entry e->level still names the previous map. */
    if (map->width==13 && map->height==24) {
        stone_doors(map,e->crypt_doors,0);
        return;
    }
    if (map->width!=70 || map->height!=32) return;
    unsigned doors=e->ra_doors;
    int north=gd_door_index(map,3,15);
    if (north>=0 && north<9 && stone_flag(e,119)) doors|=1u<<north;
    stone_doors(map,doors,0);
    int heart=gd_door_index(map,8,15);
    if (heart>=0 && heart<9 && (doors&(1u<<heart))) material(map,8,15,51);
    /* C+31b, +39b and +480 enable/disable other records or remove
       material. Group 12 closes three portals. The switch at
       (12,7) can re-enable (30,1) afterwards, so apply group 3 last. */
    unsigned bits=e->ra_groups;
    for (unsigned j=0;j<30;j++) {
        unsigned group=(j+4)%30;
        if (!(bits&(1u<<group))) continue;
        const uint8_t *a=actions(s,20,group);
        if (!a || *a>5) continue;
        for (unsigned k=0;k<*a;k++) {
            const uint8_t *op=a+1+5*k;
            if (op[2]>=map->width || op[1]>=map->height) continue;
            if (op[0]<=1) enable(map,op[2],op[1],!op[0]);
            if (op[0]==4) material(map,op[2],op[1],op[3]&63);
        }
    }
}

bool stone_ra_action(Stone *s,const uint8_t *p,const uint8_t *a) {
    Expedition *e=&s->state;
    unsigned group=p[2];
    bool crypt=e->level==18;
    if ((!crypt && e->level!=20) || group>=30 || !*a || *a>5) return false;
    if (p[0]==4 && e->held!=word(p+6)) {
        stone_notice(s,"THE LOCK REQUIRES A KEY");
        return true;
    }
    /* Crypt group 4 is remark 102. C+29b59 invokes C+29338 with
       one-shot index 56, offset by 150 in the quest bitset. */
    if (crypt && group==4 && a[1]==12 && a[4]==102) {
        if (!stone_flag(e,206) && !e->line) {
            stone_set_flag(e,206,true);
            e->line=1328;
            e->speaker=e->party[0].hp ? 0 : 1;
        }
        return true;
    }
    unsigned *doors=crypt ? &e->crypt_doors : &e->ra_doors;
    unsigned bit=1u<<group;
    for (unsigned j=0;j<*a;j++) {
        const uint8_t *op=a+1+5*j;
        if (op[2]>=s->map.width || op[1]>=s->map.height) return false;
        int door=gd_door_index(&s->map,op[2],op[1]);
        if (op[0]<=1 && door>=0 && door<(crypt ? 4 : 9)) {
            if (op[0]==0) *doors|=1u<<door;
            else *doors&=~(1u<<door);
        } else if (!crypt && (op[0]<=1 || op[0]==4)) {
            if (group==12) e->ra_groups&=~(1u<<3);
            e->ra_groups|=bit;
        } else if (!crypt && op[0]==3 && !op[3]) {
            stone_set_trap(s,op[2],op[1],op[4]);
        } else return false;
    }
    if (!crypt && p[0]==2) e->ra_switches^=bit;
    stone_ra_restore(s,&s->map,e);
    return true;
}

bool stone_ra_event(Stone *s,const GdCellEvent *event) {
    Expedition *e=&s->state;
    if (e->level!=18 && e->level!=20) return false;
    if (e->level==20 && (s->map.cells[(unsigned)e->y*s->map.width+(unsigned)e->x]&0x2000))
        stone_notice(s,"PARALYSIS TRAP UNSUPPORTED");
    if (!event || !(event->raw[1]&4)) return false;
    const uint8_t *p=event->raw;
    if (p[0]==3) {
        const uint8_t *a=actions(s,e->level,p[2]);
        if (a) stone_ra_action(s,p,a);
    }
    return p[0]==7;
}

/* C+38384 checks visible door (8,15) on 20 via C+34204. Approximate
   its projected height threshold with an adjacent facing check. The
   hand path changes the material to 51. C+2e380 also accepts the
   cursor item, consuming it before opening the same door. */
bool stone_ra_key(Stone *s,unsigned hand) {
    Expedition *e=&s->state;
    if (e->level!=20 || hand>4) return false;
    unsigned *item=hand==4 ? &e->held : &e->party[hand/2].items[14+hand%2];
    if (*item!=213) return false;
    if (hand<4) {
        if (!e->party[hand/2].hp || e->cooldown[hand]) return true;
        e->cooldown[hand]=18;
    }
    double angle=e->heading*SP_PI/180;
    int dx=8-(int)e->x,dy=15-(int)e->y;
    if (dx*dx+dy*dy!=1 || -dx*cos(angle)+dy*sin(angle)<.8) return false;
    int door=gd_door_index(&s->map,8,15);
    if (door<0 || door>=9 || (e->ra_doors&(1u<<door))) return false;
    *item=65535;
    e->ra_doors|=1u<<door;
    stone_ra_restore(s,&s->map,e);
    stone_notice(s,"THE DOOR OPENS");
    return true;
}

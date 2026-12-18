#include "stone.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One native slot. All integers and binary64 coordinates are little endian.
   The map bitsets and the final FNV-1a checksum are common to all versions. */
enum {
    MAP_BYTES=SP_LEVELS*(8192+SP_MAX_ITEMS/8),
    LEGACY_PREFIX=20+2*14*2,
    V3_PREFIX=8+3*8+13*4+32+2*(19+42*4)+SP_MAX_ITEMS*6*4,
    V4_PREFIX=V3_PREFIX+4+19+42*4,
    V5_CHOICES=9, V5_PREFIX=V4_PREFIX+(4+SP_GIFTS+7+V5_CHOICES)*4,
    V6_PREFIX=V5_PREFIX+4*(15+4+SP_GIFTS+SP_CHOICES-V5_CHOICES),
    V7_PREFIX=V6_PREFIX+(3+2+63+2)*4, V8_PREFIX=V7_PREFIX+(3+4*SP_BOLTS)*4,
    V9_PREFIX=V8_PREFIX+13*4, V10_PREFIX=V9_PREFIX+4, V11_PREFIX=V10_PREFIX+13*4,
    SLOT_BYTES=V11_PREFIX+MAP_BYTES+4
};

static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }
static uint32_t dword(const uint8_t *p) { return word(p)|((uint32_t)word(p+2)<<16); }
static void put32(uint8_t *p,uint32_t x) {
    for (unsigned j=0;j<4;j++) p[j]=(uint8_t)(x>>(8*j));
}

static uint32_t checksum(const uint8_t *p,size_t n) {
    uint32_t h=2166136261u;
    for (size_t i=0;i<n;i++) h=(h^p[i])*16777619u;
    return h;
}

/* The same field order in both directions, independent of struct padding. */
typedef struct { uint8_t *p; bool load; } Slot;

static unsigned field(Slot *slot,unsigned value) {
    if (slot->load) value=dword(slot->p);
    else put32(slot->p,value);
    slot->p+=4;
    return value;
}

static double coordinate(Slot *slot,double x) {
    uint64_t bits;
    memcpy(&bits,&x,sizeof bits);
    uint64_t lo=field(slot,(uint32_t)bits);
    uint64_t hi=field(slot,(uint32_t)(bits>>32));
    bits=lo|(hi<<32);
    memcpy(&x,&bits,sizeof bits);
    return x;
}

static void hero_fields(Slot *io,StoneHero *h) {
    Slot slot=*io;
    bool load=slot.load;
    if (load) memcpy(h->name,slot.p,19);
    else memcpy(slot.p,h->name,19);
    slot.p+=19;
    h->race=field(&slot,h->race);
    h->sex=field(&slot,h->sex);
    h->alignment=field(&slot,h->alignment);
    h->age=field(&slot,h->age);
    h->portrait=field(&slot,h->portrait);
    h->hp=field(&slot,h->hp);
    h->maximum=field(&slot,h->maximum);
    h->water=field(&slot,h->water);
    for (unsigned j=0;j<3;j++) {
        h->classes[j]=field(&slot,h->classes[j]);
        h->levels[j]=field(&slot,h->levels[j]);
        h->xp[j]=field(&slot,h->xp[j]);
    }
    for (unsigned j=0;j<7;j++) h->stats[j]=field(&slot,h->stats[j]);
    for (unsigned j=0;j<18;j++) h->items[j]=field(&slot,h->items[j]);
    *io=slot;
}

static void companion(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V3_PREFIX,load};
    e->woman=field(&slot,e->woman);
    hero_fields(&slot,e->party+2);
}

static void muhar(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V4_PREFIX,load};
    StoneGifts *g=&e->gifts;
    g->level=field(&slot,g->level);
    g->x=field(&slot,g->x);
    g->y=field(&slot,g->y);
    g->count=field(&slot,g->count);
    for (unsigned i=0;i<SP_GIFTS;i++) g->items[i]=field(&slot,g->items[i]);
    StoneVillage *v=&e->village;
    v->npc=field(&slot,v->npc);
    v->pc=field(&slot,v->pc);
    v->reply=field(&slot,v->reply);
    v->voice=field(&slot,v->voice);
    v->local=field(&slot,v->local);
    v->ask=field(&slot,v->ask);
    v->page=field(&slot,v->page);
    for (unsigned i=0;i<V5_CHOICES;i++) v->menu[i]=field(&slot,v->menu[i]);
}

static void temple(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V5_PREFIX,load};
    e->open_doors=field(&slot,e->open_doors);
    e->buttons=field(&slot,e->buttons);
    e->passages=field(&slot,e->passages);
    for (unsigned i=0;i<3;i++) {
        e->drain[i]=field(&slot,e->drain[i]);
        e->recovery[i]=field(&slot,e->recovery[i]);
    }
    e->force=field(&slot,e->force);
    e->sack_taken=field(&slot,e->sack_taken);
    e->poison_ticks=field(&slot,e->poison_ticks);
    for (unsigned i=0;i<3;i++) e->affliction[i]=field(&slot,e->affliction[i]);
    StoneGifts *g=&e->returned;
    g->level=field(&slot,g->level);
    g->x=field(&slot,g->x);
    g->y=field(&slot,g->y);
    g->count=field(&slot,g->count);
    for (unsigned i=0;i<SP_GIFTS;i++) g->items[i]=field(&slot,g->items[i]);
    /* The priest's rescue topics have IDs 10 and 11. Keep v5 offsets fixed. */
    for (unsigned i=V5_CHOICES;i<SP_CHOICES;i++)
        e->village.menu[i]=field(&slot,e->village.menu[i]);
}

static void catacombs(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V6_PREFIX,load};
    for (unsigned j=0;j<3;j++) e->party[j].blind=field(&slot,e->party[j].blind);
    e->cat_doors=field(&slot,e->cat_doors);
    e->cat_buttons=field(&slot,e->cat_buttons);
    for (unsigned j=0;j<63;j++) e->troll_down[j]=field(&slot,e->troll_down[j]);
    e->ghost_ticks=field(&slot,e->ghost_ticks);
    e->lute_ticks=field(&slot,e->lute_ticks);
}

static void set_temple(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V7_PREFIX,load};
    e->set_doors=field(&slot,e->set_doors);
    e->set_switches=field(&slot,e->set_switches);
    e->maze_switches=field(&slot,e->maze_switches);
    for (unsigned i=0;i<SP_BOLTS;i++) {
        StoneBolt *p=e->bolts+i;
        p->type=field(&slot,p->type);
        p->x=field(&slot,p->x);
        p->y=field(&slot,p->y);
        p->angle=field(&slot,p->angle);
    }
}

static void lower_temple(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V8_PREFIX,load};
    e->lower_doors=field(&slot,e->lower_doors);
    e->lower_switches=field(&slot,e->lower_switches);
    e->lower_groups=field(&slot,e->lower_groups);
    for (unsigned i=0;i<5;i++) e->shriek[i]=field(&slot,e->shriek[i]);
    e->royal_doors=field(&slot,e->royal_doors);
    unsigned low=field(&slot,(unsigned)e->royal_groups);
    e->royal_groups=low|((uint64_t)field(&slot,(unsigned)(e->royal_groups>>32))<<32);
    low=field(&slot,(unsigned)e->royal_switches);
    e->royal_switches=low|((uint64_t)field(&slot,(unsigned)(e->royal_switches>>32))<<32);
}

static bool transfer(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+8,load};
    e->x=coordinate(&slot,e->x);
    e->y=coordinate(&slot,e->y);
    e->heading=coordinate(&slot,e->heading);
    e->level=field(&slot,e->level);
    e->line=field(&slot,e->line);
    e->seer=field(&slot,e->seer);
    e->held=field(&slot,e->held);
    e->rng=field(&slot,e->rng);
    e->hours=field(&slot,e->hours);
    e->heat_ticks=field(&slot,e->heat_ticks);
    e->hour_ticks=field(&slot,e->hour_ticks);
    e->speaker=field(&slot,e->speaker);
    if (e->speaker>2) return false;
    if (load) memcpy(e->flags,slot.p,sizeof e->flags);
    else memcpy(slot.p,e->flags,sizeof e->flags);
    slot.p+=sizeof e->flags;
    for (unsigned i=0;i<4;i++) e->cooldown[i]=field(&slot,e->cooldown[i]);
    for (int i=0;i<2;i++) hero_fields(&slot,e->party+i);
    for (unsigned i=0;i<SP_MAX_ITEMS;i++) {
        StoneFoe *f=e->foes+i;
        f->x=field(&slot,f->x);
        f->y=field(&slot,f->y);
        f->hp=field(&slot,f->hp);
        f->wait=field(&slot,f->wait);
        f->frame=field(&slot,f->frame);
        unsigned active=field(&slot,f->active);
        if (active>1 || f->x>=256u*65536 || f->y>=256u*65536) return false;
        if (f->wait>64 || (f->frame && !(f->frame>=24 && f->frame<=29)
            && !(f->frame>=32 && f->frame<=35))) return false;
        f->active=active!=0;
    }
    return slot.p==b+V3_PREFIX;
}

static bool item(const Stone *s,unsigned id) {
    return id==65535 || id<s->game.object_definitions.count;
}

static void seals(uint8_t *b,Expedition *e,bool load) {
    Slot slot={b+V10_PREFIX,load};
    unsigned *fields[]={&e->ra_doors,&e->ra_groups,&e->ra_switches,&e->crypt_doors,
        &e->battle,&e->battle_ticks,&e->ending,&e->rays_x,&e->rays_y,
        &e->shrine_doors,&e->shrine_switches,&e->excavation_doors,&e->excavation_switches};
    for (unsigned j=0;j<sizeof fields/sizeof *fields;j++) *fields[j]=field(&slot,*fields[j]);
}

static bool valid(const Stone *s,const Expedition *e) {
    if (e->shrine_doors>>21 || e->shrine_switches>>30 ||
        e->excavation_doors>>4 || e->excavation_switches>>8) return false;
    if (e->ra_doors>=512 || e->crypt_doors>=16 || (e->ra_groups&~0x27f0b00au) ||
        (e->ra_switches&~0x200fe00au) || e->ending || e->battle>4 || e->battle_ticks>5400 ||
        (!e->battle && e->battle_ticks) || (e->battle && (!stone_flag(e,42) ||
        !stone_flag(e,104) || !stone_flag(e,105) || !stone_flag(e,119)))) return false;
    if (e->rays_x>=40*65536 || e->rays_y>=40*65536 ||
        (!!(e->rays_x || e->rays_y)!=stone_flag(e,90))) return false;
    for (unsigned i=0;i<SP_BOLTS;i++) {
        const StoneBolt *p=e->bolts+i;
        if ((p->type && p->type!=1 && p->type!=24 && p->type!=256) || p->x>=256u*65536 ||
            p->y>=256u*65536 || p->angle>=360) return false;
    }
    if (e->invisible>7) return false;
    for (unsigned j=0;j<3;j++)
        if ((e->invisible&(1u<<j)) && (!e->party[j].maximum || !e->party[j].hp)) return false;
    if (e->royal_doors>=4096 || (e->royal_groups>>45) || (e->royal_switches>>45)) return false;
    if (e->lower_doors>=1024 || (e->lower_switches&~0xf09u) ||
        (e->lower_groups&~0xf3bu) || e->shriek[4]>=8) return false;
    if (e->set_doors>=2048 || (e->set_switches&~4u) || e->maze_switches>=8) return false;
    if (e->cat_doors>=16384 || e->cat_buttons>=65536 || e->ghost_ticks>1080 || e->lute_ticks>540) return false;
    for (unsigned j=0;j<3;j++) if (e->party[j].blind>12) return false;
    for (unsigned j=0;j<63;j++) if (e->troll_down[j]>256) return false;
    if (e->passages>=128 || (e->force && e->level!=12)) return false;
    for (unsigned i=0;i<3;i++) if (e->drain[i]>20 || e->recovery[i]>86400) return false;
    if (e->open_doors>=2048 || e->buttons>=1024 || e->sack_taken>255 || e->force>10 || e->poison_ticks>540) return false;
    for (unsigned i=0;i<3;i++) if (e->affliction[i]>1) return false;
    const StoneGifts *r=&e->returned;
    if (r->count>SP_GIFTS || r->x>=64u*65536 || r->y>=64u*65536 || (r->count && r->level!=40)) return false;
    for (unsigned i=0;i<r->count;i++) if (r->items[i]>=s->game.object_definitions.count) return false;
    const StoneGifts *g=&e->gifts;
    if (g->count>SP_GIFTS || g->x>=256u*65536 || g->y>=256u*65536 ||
        (g->count && (!stone_flag(e,103) || (g->level!=40 && g->level!=41)))) return false;
    for (unsigned i=0;i<g->count;i++) if (g->items[i]>=s->game.object_definitions.count) return false;
    bool escort=e->line==884 || e->line==886 || e->line==887;
    if ((e->speaker==2)!=escort || (escort && (!e->party[2].hp || !stone_flag(e,7)))) return false;
    if (!stone_village_valid(&s->game,e)) return false;
    if (e->woman>LOST_TRAVEL || (e->woman && (e->level || e->line))) return false;
    if (e->level>=SP_LEVELS || !(e->heading>=0 && e->heading<360)
        || !(e->x>=0 && e->x<256 && e->y>=0 && e->y<256)
        || e->heat_ticks>91 || e->hours>=24 || e->hour_ticks>=1080
        || (e->line && !escort && e->line!=1321 && e->line!=1328 && (e->line<1309 || e->line>1311) && (e->line<1292 || e->line>1295) && e->line!=1307 && e->line!=1308 && e->line!=1303 && e->line!=1306 && e->line!=1228 && e->line!=1229) || (e->seer && (e->seer<373 || e->seer>381))
        || !item(s,e->held)) return false;
    for (int i=0;i<4;i++) if (e->cooldown[i]>255) return false;
    const StoneHero *guest=e->party+2;
    if (stone_flag(e,5)) {
        if (!guest->maximum || guest->race!=10 || guest->portrait!=637 || e->woman ||
            stone_flag(e,7) || stone_flag(e,8) || stone_flag(e,15)) return false;
    } else if (guest->maximum && (e->woman || guest->race!=6 ||
               guest->portrait!=(stone_flag(e,8) ? 635u : 636u))) return false;
    for (unsigned i=0;i<(e->party[2].maximum ? 3u : 2u);i++) {
        const StoneHero *h=e->party+i;
        if (!h->name[0] || h->name[18] || (i<2 && h->race>=6) || h->sex>1 || h->alignment>=6
            || h->portrait<s->game.portrait_base || h->portrait>=640 || !h->maximum || h->maximum>65535 || h->hp>h->maximum
            || h->classes[0]>=6 || h->stats[6]>100) return false;
        for (unsigned j=0;j<3;j++) {
            if (h->classes[j]==255 && h->levels[j]==65535) continue;
            if (h->classes[j]>=6 || !h->levels[j] || h->levels[j]>20) return false;
        }
        for (unsigned j=0;j<6;j++) if (h->stats[j]>255) return false;
        for (unsigned j=0;j<18;j++) if (!item(s,h->items[j])) return false;
    }
    return true;
}

/* v1/v2 had only the shipped party and its first fourteen inventory slots.
   Import in memory. An explicit successful save is the only migration write. */
static bool legacy(Stone *s,Expedition *e,const uint8_t *b) {
    if (memcmp(b,"SP001v1",8) && memcmp(b,"SP001v2",8)) return false;
    if (!stone_quick_party(s,e->party)) return false;
    e->rng=(uint32_t)SDL_GetTicksNS();
    e->level=b[8];
    e->x=b[9]+(b[6]=='1' ? .5 : b[18]/256.);
    e->y=b[10]+(b[6]=='1' ? .5 : b[19]/256.);
    e->heading=word(b+11)*.01;
    e->line=b[13] ? 1303 : 0;
    e->seer=word(b+14);
    e->held=word(b+16);
    for (unsigned i=0;i<28;i++) e->party[i/14].items[i%14]=word(b+20+2*i);
    return true;
}

bool stone_save(Stone *s,const char *path) {
    if (s->scroll_item || !valid(s,&s->state)) return false;
    uint8_t *b=malloc(SLOT_BYTES);
    if (!b) return false;
    memcpy(b,"SP001v11",8);
    seals(b,&s->state,false);
    put32(b+V9_PREFIX,s->state.invisible);
    lower_temple(b,&s->state,false);
    set_temple(b,&s->state,false);
    catacombs(b,&s->state,false);
    temple(b,&s->state,false);
    muhar(b,&s->state,false);
    companion(b,&s->state,false);
    bool ok=transfer(b,&s->state,false);
    memcpy(b+V11_PREFIX,s->state.seen,sizeof s->state.seen);
    memcpy(b+V11_PREFIX+sizeof s->state.seen,s->state.taken,sizeof s->state.taken);
    char temp[4096];
    int n=snprintf(temp,sizeof temp,"%s.tmp",path);
    if (ok && n>0 && n<(int)sizeof temp) {
        put32(b+SLOT_BYTES-4,checksum(b,SLOT_BYTES-4));
        ok=SDL_SaveFile(temp,b,SLOT_BYTES) && SDL_RenamePath(temp,path);
    } else ok=false;
    free(b);
    return ok;
}

bool stone_resume(Stone *s,const char *path) {
    size_t n;
    uint8_t *b=SDL_LoadFile(path,&n);
    if (!b) return false;
    Expedition *e=calloc(1,sizeof *e);
    bool ok=e && (n==SLOT_BYTES || n==V10_PREFIX+MAP_BYTES+4 || n==V9_PREFIX+MAP_BYTES+4 || n==V8_PREFIX+MAP_BYTES+4 || n==V7_PREFIX+MAP_BYTES+4 || n==V6_PREFIX+MAP_BYTES+4 || n==V5_PREFIX+MAP_BYTES+4 || n==V4_PREFIX+MAP_BYTES+4 || n==V3_PREFIX+MAP_BYTES+4 || n==LEGACY_PREFIX+MAP_BYTES+4)
        && checksum(b,n-4)==dword(b+n-4)
        && (n==SLOT_BYTES ? !memcmp(b,"SP001v11",8) && transfer(b,e,true)
            : n==V10_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v10",8) && transfer(b,e,true)
            : n==V9_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v9",8) && transfer(b,e,true)
            : n==V8_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v8",8) && transfer(b,e,true)
            : n==V7_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v7",8) && transfer(b,e,true)
            : n==V6_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v6",8) && transfer(b,e,true)
            : n==V5_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v5",8) && transfer(b,e,true)
            : n==V4_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v4",8) && transfer(b,e,true)
            : n==V3_PREFIX+MAP_BYTES+4 ? !memcmp(b,"SP001v3",8) && transfer(b,e,true) : legacy(s,e,b));
    if (ok && n>=V4_PREFIX+MAP_BYTES+4) companion(b,e,true);
    if (ok && n>=V5_PREFIX+MAP_BYTES+4) muhar(b,e,true);
    if (ok && n>=V6_PREFIX+MAP_BYTES+4) temple(b,e,true);
    if (ok && n>=V7_PREFIX+MAP_BYTES+4) catacombs(b,e,true);
    if (ok && n>=V8_PREFIX+MAP_BYTES+4) set_temple(b,e,true);
    if (ok && n>=V9_PREFIX+MAP_BYTES+4) lower_temple(b,e,true);
    if (ok && n==SLOT_BYTES) seals(b,e,true);
    if (ok && n>=V10_PREFIX+MAP_BYTES+4) e->invisible=dword(b+V9_PREFIX);
    if (ok && e->seer>=379) stone_set_flag(e,30,true);
    if (ok) ok=valid(s,e);
    if (ok) {
        /* Restore the complete candidate before rehydrating doors, actors
           and drops. stone_enter leaves the old map intact on failure. */
        const uint8_t *maps=b+n-4-MAP_BYTES;
        memcpy(e->seen,maps,sizeof e->seen);
        memcpy(e->taken,maps+sizeof e->seen,sizeof e->taken);
        /* v11 reserves the first non-NPC index for the awakened
           pharaoh. Move earlier collection bits with their objects. */
        if (n<SLOT_BYTES) {
            uint8_t *bits=e->taken[20];
            for (unsigned i=SP_MAX_ITEMS-1;i>29;i--) {
                unsigned bit=(bits[(i-1)/8]>>((i-1)%8))&1;
                bits[i/8]=(bits[i/8]&~(1u<<(i%8)))|(bit<<(i%8));
            }
            bits[29/8]&=~(1u<<(29%8));
        }
        Expedition *previous=malloc(sizeof *previous);
        if (!previous) ok=false;
        else {
            *previous=s->state;
            s->state=*e;
            ok=stone_enter(s,e->level,e->x,e->y);
            s->state=ok ? *e : *previous;
            free(previous);
        }
    }
    if (ok) {
        s->rays_movie=s->slab_movie=s->ship_movie=s->water_movie=false;
        s->battle_movie=0;
        s->selected=-1;
        s->scroll_item=0;
        s->handout=0;
        s->sack_open=false;
        s->ticks=0;
        s->drawing=s->spoken=0;
        s->create.step=PLAY;
        stone_restore_items(s);
        stone_restore_foes(s);
        stone_restore_companion(s);
        if (e->village.npc) stone_village_draw(s);
    }
    free(e);
    SDL_free(b);
    return ok;
}

#include "men_story.h"

/* Opening events from CODE.2 and RES9. These bits are private native state.
   Neither the DOS flag array nor DOS saves are modified. */
enum {
    WARNED=1, TOOK_BUCKET=2, SAW_WELL=4, AT_GATE=8, LEFT_TOWN=16,
    REWARDED=32, MET_CAPTAIN=64, RECRUITED=128, SAW_WOODS=256, REMINDED=512,
    ASKED_GEMS=1024, ENCHANTED=2048, JUMP=4096, RAISED=8192, WARNED_LAIR=16384, MET_RANGER=32768,
    SAW_RUNES=1u<<20, SAW_DIAMOND=1u<<21, SAW_FOUNTAIN=1u<<22
};
enum { WINTER=10, GEM=14, INFRA=15, POTION=327, EMPTY=114, WATER=115, WELL=163, FLAME=86, HELM=163, ALL_FIRES=0xfff };

/* C+4df8 requires flag 22 (fire out) or 52 (innkeeper reward). */
bool men_rest_unlocked(const MenStory *s) {
    return s->fires==ALL_FIRES || (s->flags&REWARDED);
}

static bool line(MenStory *s, int text, int speaker) {
    s->text=text;
    s->speaker=speaker;
    s->count=0;
    return true;
}

/* C+249f4 checks a per-observation flag and sets it at C+24ade. */
static bool observation(MenStory *s,unsigned flag,int text) {
    if (s->flags&flag) return false;
    s->flags|=flag;
    return line(s,text,-1);
}

/* C+247cc, C+24c0a. Prefer a party member matching a script predicate. */
bool men_matches(const MenUI *u, int test) {
    for (int i=0;i<4;i++) {
        const MenHero *h=&u->hero[i];
        if (h->hp<=0) continue;
        switch (test) {
        case 19: if (h->race==5) return true; break;
        case 21: if (h->race==4) return true; break;
        case 22: if (h->race==3) return true; break;
        case 23: if (h->race==2) return true; break;
        case 26: if (h->job==2) return true; break;
        case 27: if (h->job==1) return true; break;
        case 28: if (h->job==4 || h->job==6) return true; break;
        case 29: if (h->job==3) return true; break;
        case 30: if (h->job==5) return true; break;
        }
    }
    return false;
}

void men_begin(MenStory *s, MenUI *u, MenData *d) {
    (void)d;
    *s=(MenStory){0};
    line(s,men_matches(u,19)?948:men_matches(u,28)?949:men_matches(u,23)?950:951,-1);
}

static int *item(MenUI *u, int wanted) {
    for (int i=0;i<4;i++) {
        MenHero *h=&u->hero[(u->selected+i)%4];
        if (h->hp<=0) continue;
        for (int j=wanted<0?4:0;j<24;j++)
            if (h->items[j]==wanted) return &h->items[j];
    }
    return NULL;
}

static int material(const MenMap *m, int x, int y) {
    if ((unsigned)x>=m->grid.width || (unsigned)y>=m->grid.height) return 0;
    return m->grid.cells[y*m->grid.width+x]&63;
}

static bool burning(int mat) { return mat>=51 && mat<=62; }

/* CODE.2 C+2b328 changes all sixteen wall words for this material to
   the final frame in each fire sequence. C+2b21c removes the flame. */
static void restore(MenStory *s, MenMap *m) {
    for (int mat=51;mat<=62;mat++) if (s->fires & (1u<<(mat-51))) {
        for (int i=0;i<4;i++) for (int j=0;j<4;j++) {
            int *slot=&m->walls[mat][i][j];
            if (*slot>=90 && *slot<=119) *slot=*slot-*slot%5+4;
        }
    }
    for (unsigned i=0;i<m->grid.placement_count;i++) {
        GdPlacement *p=m->grid.placements+i;
        if (p->kind==GD_PLACEMENT_NPC && p->type_id==51 && (s->flags&RECRUITED))
            p->hidden=true;
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=FLAME) continue;
        int mat=material(m,p->x_fixed>>16,p->y_fixed>>16);
        if (burning(mat) && (s->fires & (1u<<(mat-51)))) p->hidden=true;
    }
}

static bool water(MenStory *s, MenUI *u, MenMap *m, int x, int y) {
    int mat=material(m,x,y);
    if (burning(mat)) {
        unsigned mask=1u<<(mat-51);
        int *slot=item(u,WATER);
        if (s->fires & mask) snprintf(u->message,sizeof u->message,"This fire is out.");
        else if (!slot) snprintf(u->message,sizeof u->message,"You need a bucket of water.");
        else {
            *slot=EMPTY;
            s->fires|=mask;
            restore(s,m);
            if (s->fires==ALL_FIRES) return line(s,957,-1);
            snprintf(u->message,sizeof u->message,"The flames die down.");
        }
        return true;
    }
    /* C+2bfb7 checks for visible scenery 163. Native use selects the facing cell. */
    for (unsigned i=0;i<m->grid.placement_count;i++) {
        GdPlacement *p=m->grid.placements+i;
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=WELL || p->hidden ||
            (int)(p->x_fixed>>16)!=x || (int)(p->y_fixed>>16)!=y) continue;
        int *slot=item(u,EMPTY);
        if (slot) *slot=WATER;
        snprintf(u->message,sizeof u->message,"%s",slot?"You fill the bucket.":"You need an empty bucket.");
        return true;
    }
    return false;
}

static int carried(const MenUI *u, int id) {
    int count=0;
    for (int i=0;i<4;i++) if (u->hero[i].name[0])
        for (int j=0;j<24;j++) count+=u->hero[i].items[j]==id;
    return count;
}

static const uint8_t *entry_group(const MenMap *m, int x, int y) {
    const uint8_t *r=men_event(m,x,y,3);
    return r && (r[1]&4) && r[2]<50 ? m->actions+26*r[2] : NULL;
}

/* Level 11 group 0 invokes cinematic 5. CODE.2 C+17af4 gates
   C+17815's (7,46) transfer behind the three gems and Stone of Winter. */
bool men_descent(const MenUI *u, const MenMap *m, int x, int y) {
    const uint8_t *r=entry_group(m,x,y);
    return m->level==11 && r && r[0]==1 && r[1]==11 && r[4]==5 &&
           carried(u,INFRA)>=3 && carried(u,WINTER)>=1;
}

static void hide_innkeeper(MenMap *m) {
    for (unsigned i=0;i<m->grid.placement_count;i++) {
        GdPlacement *p=m->grid.placements+i;
        if (p->kind==GD_PLACEMENT_NPC && p->type_id==32) p->hidden=true;
    }
}

/* RES9/419 to /421 are word programs. Read the text and artwork bases
   from opcodes 25 and 39. Only the opening branches are handled here. */
static bool talk(MenStory *s, MenUI *u, MenData *d, const GdPlacement *p) {
    if (p->kind==GD_PLACEMENT_NPC && !p->hidden && p->type_id==32 && !(s->flags&REWARDED)) {
        if (!item(u,-1)) {
            snprintf(u->message,sizeof u->message,"Make room for the innkeeper's reward.");
            return true;
        }
        return line(s,384,12);
    }
    if (p->kind!=GD_PLACEMENT_NPC || p->hidden || (p->type_id<50 || p->type_id>52))
        return false;
    bool inn=p->type_id==50;
    const uint8_t *r;
    size_t n;
    if (!men_record(d,9,419+p->type_id-50,&r,&n) || n<10 || r[2]!=39 || r[6]!=25) return false;
    int base=r[8]+256*r[9], art=11+r[4];
    if (p->type_id==52) {
        if (s->flags&ENCHANTED) return line(s,base+23,-1);
        if ((s->flags&ASKED_GEMS) || carried(u,GEM)>=4) return line(s,base+26,-1);
        return line(s,base+3,-1);
    }
    if (inn) {
        if (s->flags&REWARDED) return line(s,base+12,art);
        if (s->fires==ALL_FIRES || (s->flags&LEFT_TOWN)) {
            if (!item(u,-1)) {
                snprintf(u->message,sizeof u->message,"Make room for the innkeeper's reward.");
                return true;
            }
            if (s->flags&LEFT_TOWN) return line(s,base+14,art);
            return line(s,base+(men_matches(u,28)?8:men_matches(u,19)?9:10),-1);
        }
        if (s->flags&WARNED) return line(s,base+6,art);
        s->flags|=WARNED;
        return line(s,base+(men_matches(u,19)?1:men_matches(u,27)?2:3),-1);
    }
    if (s->flags&MET_CAPTAIN) return line(s,base+21,art);
    if (s->fires!=ALL_FIRES)
        return line(s,base+(men_matches(u,27)?0:men_matches(u,28)?1:2),-1);
    return line(s,base+16,art);
}

static bool advance(MenStory *s, MenUI *u, MenData *d, MenMap *m, int index) {
    switch (s->text) {
    case 370: case 371: case 372: case 373: return line(s,374,12);
    case 374: return line(s,375,12);
    case 377: case 378: case 379: case 380: return line(s,381,12);
    case 381: case 384: {
        int *slot=item(u,-1);
        if (!slot) break;
        *slot=HELM;
        if (m->level==4) {
            hide_innkeeper(m);
        }
        s->flags|=REWARDED;
        return line(s,s->text==381?383:385,-1);
    }
    case 386: case 387: case 388: return line(s,389,22);
    case 389: return line(s,390,22);
    case 402: return line(s,men_matches(u,26)?392:393,-1);
    case 391: case 392: case 393: return line(s,403,22);
    case 403: return line(s,men_matches(u,30)?394:395,-1);
    case 394: case 395: return line(s,404,22);
    case 404: return line(s,396,-1);
    case 396:
        line(s,405,22);
        s->choice[0]=men_matches(u,29)?399:400;
        s->choice[1]=401;
        s->count=2;
        return true;
    case 405:
        if ((unsigned)index>=2) return true;
        return line(s,s->choice[index],-1);
    case 399: case 400: {
        int slot=2;
        while (slot<4 && u->hero[slot].name[0]) ++slot;
        if (slot==4 || !men_ui_companion(u,d,slot,0)) {
            snprintf(u->message,sizeof u->message,"Baldassar could not join the party.");
            break;
        }
        s->flags|=MET_CAPTAIN|RECRUITED;
        restore(s,m);
        return line(s,406,22);
    }
    case 401:
        s->flags|=MET_CAPTAIN;
        return line(s,407,22);
    case 412: return line(s,420,31);
    case 420: return line(s,413,-1);
    case 413: return line(s,421,31);
    case 421: return line(s,415,-1);
    case 415: return line(s,422,31);
    case 422: return line(s,416,-1);
    case 416: return line(s,423,31);
    case 423: return line(s,417,-1);
    case 417: return line(s,424,31);
    case 424:
        s->flags|=ASKED_GEMS;
        return line(s,418,-1);
    case 418: return line(s,425,31);
    case 425: return line(s,419,-1);
    case 419: return line(s,426,31);
    case 435: return line(s,carried(u,GEM)>=4?429:436,31);
    case 429: return line(s,430,31);
    case 430: {
        /* RES9/421 words 160..167 remove four copies of 14. Words
           203..210 grant three copies of 15 and one 10. */
        if (carried(u,GEM)<4 || (s->flags&ENCHANTED)) break;
        unsigned n=0;
        for (int i=0;i<4;i++) if (u->hero[i].name[0])
            for (int j=0;j<24 && n<4;j++) if (u->hero[i].items[j]==GEM)
                u->hero[i].items[j]=++n==4?WINTER:INFRA;
        s->flags|=ENCHANTED;
        return line(s,428,-1);
    }
    case 428: return line(s,431,31);
    /* RES9/422. The encounter in the plains calls conversation 4. */
    case 445: return line(s,437,-1);
    case 437: return line(s,446,44);
    case 446: return line(s,438,-1);
    case 438: return line(s,447,44);
    case 447: return line(s,men_matches(u,19)?440:men_matches(u,21)?441:men_matches(u,23)?442:439,-1);
    case 439: case 440: case 441: case 442:
        line(s,448,44);
        s->choice[0]=443;
        s->choice[1]=444;
        s->count=2;
        return true;
    case 448:
        if ((unsigned)index>=2) return true;
        return line(s,s->choice[index],-1);
    case 443: {
        int slot=u->hero[2].name[0]?3:2;
        if (!men_ui_companion(u,d,slot,4)) {
            snprintf(u->message,sizeof u->message,"No room for Drizzt.");
            break;
        }
        return line(s,449,44);
    }
    case 444: return line(s,450,44);
    case 987: return line(s,962,-1);
    case 962: return line(s,963,-1);
    case 432: return line(s,433,31);
    default: break;
    }
    return line(s,0,-1);
}

bool men_story(MenStory *s, MenUI *u, MenData *d, MenMap *m,
               int x, int y, int action, int index) {
    if (action==3) return advance(s,u,d,m,index);
    if (action==6) {
        if (m->level!=9) {
            snprintf(u->message,sizeof u->message,"Jump is only available in the lair.");
            return true;
        }
        if (!(s->flags&JUMP)) {
            int *slot=item(u,POTION);
            if (!slot) return line(s,974,-1);
            *slot=-1;
            s->flags|=JUMP;
        }
        return true;
    }
    if (action==5) {
        s->flags&=~RAISED; /* Retire the pre-v8 height toggle on load. */
        if (m->level!=9) {
            s->flags&=~JUMP;
            /* C+1d496 removes the lair potion on departure. */
            for (int i=0;i<4;i++) for (int j=0;j<24;j++)
                if (u->hero[i].items[j]==POTION) u->hero[i].items[j]=-1;
        }
        if (!m->level) restore(s,m);
        /* C+1c53e and C+1c594 hide the woods innkeeper after flag 52. */
        if (m->level==4 && (s->flags&REWARDED)) {
            hide_innkeeper(m);
        }
        if (m->level==4 && !(s->flags&SAW_WOODS)) {
            s->flags|=LEFT_TOWN|SAW_WOODS;
            return line(s,959,-1);
        }
        return false;
    }
    if (m->level==8 && action==0 && !(s->flags&MET_RANGER)) {
        const uint8_t *r=entry_group(m,x,y);
        if (r && r[0]==2 && r[1]==11 && r[4]==12) {
            /* C+1607c centers the party and turns to 180, C+16111
               moves to row 27 and C+16288 calls dialogue 4. */
            s->flags|=MET_RANGER;
            return line(s,445,44);
        }
    }
    if (m->level==27 && action==0) {
        const uint8_t *r=entry_group(m,x,y);
        /* C+2509c and C+250c2 select text offsets 45 and 46.
           The Dwarven Book flag selects the alternate fountain line. */
        if (r && r[0]==1 && r[1]==12 && r[4]==31) return observation(s,SAW_DIAMOND,993);
        if (r && r[0]==1 && r[1]==12 && r[4]==32) return observation(s,SAW_FOUNTAIN,994);
    }
    if (m->level==18 && action==0) {
        const uint8_t *r=entry_group(m,x,y);
        if (r && r[0]==1 && r[1]==12 && r[4]==22) return observation(s,SAW_RUNES,983);
    }
    if (m->level==11 && action==0) {
        const uint8_t *r=entry_group(m,x,y);
        if (r && r[0]==1 && r[1]==11 && r[4]==5 && !men_descent(u,m,x,y))
            return line(s,s->flags&ASKED_GEMS?985:984,-1);
    }
    if (m->level==9 && action==0 && !(s->flags&WARNED_LAIR)) {
        const uint8_t *r=entry_group(m,x,y);
        if (r && r[0]==1 && r[1]==12 && r[4]==18) {
            s->flags|=WARNED_LAIR;
            return line(s,(s->flags&JUMP)?976:item(u,POTION)?975:974,-1);
        }
    }
    if (m->level!=0 && m->level!=1 && m->level!=4 && m->level!=5) return false;
    if (action==1 || action==4) {
        if ((unsigned)index>=m->grid.placement_count) return false;
        GdPlacement *p=m->grid.placements+index;
        if (action==1) return talk(s,u,d,p);
        if (p->kind==GD_PLACEMENT_OBJECT && (p->type_id==EMPTY || p->type_id==WATER) &&
            !(s->flags&TOOK_BUCKET)) {
            s->flags|=TOOK_BUCKET;
            return line(s,970,-1);
        }
        return false;
    }
    if (m->level) return false;
    if (action==2) return water(s,u,m,x,y);
    if (action!=0) return false;
    /* C+33e72 selects type 3's entry group. Section 5 stores up to five
       actions per group. C+64e uses opcode 12 for party observations. */
    const uint8_t *group=entry_group(m,x,y);
    if (!group || group[0]!=1 || group[1]!=12) return false;
    int event=group[4];
    if (event!=2 && event!=15 && event!=16) return false;
    unsigned flag=event==2?SAW_WELL:event==15?AT_GATE:REMINDED;
    if (s->flags & flag) return false;
    s->flags|=flag;
    if (event==16 && s->fires==ALL_FIRES) return false;
    return line(s,event==2?952:event==15?971:972,-1);
}

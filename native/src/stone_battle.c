#include "stone.h"
#include "stone_combat.h"
#include <math.h>
#include <stdlib.h>

/* Level 41 actors retain their original section index. A dormant zombie
   should neither render nor block travel before its rising sequence. */
static bool opponent(const Stone *s,unsigned i) {
    const GdPlacement *p=s->map.placements+i;
    unsigned level=s->state.level;
    if (i>=stone_actor_count(level) || p->kind!=GD_PLACEMENT_NPC || !p->in_bounds) return false;
    if (level==11 && p->type_id!=13 && p->type_id!=23) return false;
    if (level==37 && p->type_id!=6 && p->type_id!=8 && p->type_id!=12) return false;
    if ((level==18 || level==19) && p->type_id!=26) return false;
    if (level==20 && p->type_id!=1 && p->type_id!=11 && p->type_id!=19 && p->type_id!=26) return false;
    if (level==41 && p->type_id!=6 && p->type_id!=8 && p->type_id!=12) return false;
    if (level==30 && p->type_id!=7 && p->type_id!=13 && p->type_id!=23) return false;
    if (level==13 && p->type_id!=2 && p->type_id!=9 && p->type_id!=23) return false;
    if (level==16 && p->type_id!=3 && p->type_id!=22) return false;
    if ((level==14 || level==15) && p->type_id!=3 && p->type_id!=25 && p->type_id!=29) return false;
    if (level==10 && p->type_id!=5 && p->type_id!=13) return false;
    if (level==38 && p->type_id!=5) return false;
    return stone_enemy(&s->game,p->type_id);
}

/* C+27b28. Trolls can fall below zero and rise again. Store the HP
   deficit to 11 in the original placement slot, leaving zero for an
   upright regenerating troll and 256 for permanently disabled healing. */
static unsigned *troll(Expedition *e,unsigned i) {
    return &e->troll_down[(e->level==38 ? 33 : 0)+i];
}

static bool fallen(unsigned state) {
    return state && state<256;
}

static unsigned draw(Expedition *e,unsigned sides) {
    e->rng=e->rng*UINT32_C(0x41c64e6d)+12345u;
    return (((e->rng>>16)&32767)*sides)>>15;
}

/* CODE.2 +1394d drops a Fire Beetle Gland at the dying beetle.
   Keep the death position in the foe slot. Reuse its placement index
   so the normal item mask tracks each pickup independently. */
static void gland(Stone *s,unsigned i) {
    GdPlacement *p=s->map.placements+i;
    *p=(GdPlacement){.kind=GD_PLACEMENT_OBJECT,.type_id=210,.in_bounds=true,
        .x_fixed=p->x_fixed,.y_fixed=p->y_fixed,
        .hidden=(s->state.taken[s->state.level][i/8]>>(i%8))&1};
}

void stone_restore_foes(Stone *s) {
    if (!stone_actor_count(s->state.level)) return;
    for (unsigned i=0;i<s->map.placement_count;i++) if (opponent(s,i)) {
        GdPlacement *p=s->map.placements+i;
        StoneFoe *f=stone_actors(&s->state)+i;
        p->hidden=f->active ? !f->hp : (p->type_id==6 || p->type_id==13);
        if (p->type_id==5 && fallen(*troll(&s->state,i))) p->hidden=true;
        if (f->active) {p->x_fixed=f->x;p->y_fixed=f->y;}
        if (p->type_id==9 && p->hidden) gland(s,i);
    }
}

static StoneFoe *wake(Stone *s,unsigned i) {
    StoneFoe *f=stone_actors(&s->state)+i;
    GdPlacement *p=s->map.placements+i;
    if (!f->active) {
        f->active=true;
        f->x=p->x_fixed;
        f->y=p->y_fixed;
        f->hp=stone_enemy_hp(&s->game,p->type_id,&s->state.rng);
        p->hidden=false;
        if (p->type_id==6) {f->frame=33;f->wait=11;}
        /* +26f61 uses upward poses 30..33 for the Grave Elemental.
           Native frames 32..35 reserve those four rising steps. */
        if (p->type_id==13) {f->frame=32;f->wait=9;}
    }
    return f;
}

static bool clear(Stone *s,double dx,double dy) {
    int count=(int)ceil(hypot(dx,dy)*8);
    for (int j=1;j<count;j++)
        if (!stone_walkable(&s->map,(int)(s->state.x+dx*j/count),(int)(s->state.y+dy*j/count))) return false;
    return true;
}

static void hurt(Expedition *e,unsigned slot,unsigned damage) {
    StoneHero *h=e->party+slot;
    h->hp=h->hp>damage ? h->hp-damage : 0;
    if (!h->hp) e->invisible&=~(1u<<slot);
}

/* CODE.2 +3ea7c checks three bands in map coordinates. The opening
   party has neither of the later campaign exemptions (42 and 118). */
unsigned stone_heat(const Stone *s) {
    if (s->state.level!=41 || stone_flag(&s->state,42)) return 0;
    int x=(int)s->state.x,y=(int)s->state.y;
    if (x>=250 || y<=5 || y>=250) return 3;
    if (x>=240 || y<=15 || y>=240) return 2;
    return x>=237 || y<=18 || y>=237;
}

static void pulse(Stone *s) {
    for (int i=0;i<3;i++) {
        StoneHero *h=s->state.party+i;
        hurt(&s->state,i,stone_heat(s)==3 ? h->hp : h->maximum/10);
    }
    s->state.heat_ticks=91;
}

/* CODE.2 +29338 and +28f34. The original probes four party slots,
   wrapping to the first eligible speaker. Only two are occupied here. */
void stone_remark(Expedition *e,unsigned flag,unsigned line) {
    if (e->flags[flag/8]&(1u<<(flag%8))) return;
    e->rng=e->rng*UINT32_C(0x41c64e6d)+12345u;
    unsigned first=(e->rng>>29)&3;
    for (unsigned j=0;j<4;j++) {
        unsigned i=(first+j)&3;
        if (i>=2 || !e->party[i].hp) continue;
        e->speaker=i;
        e->flags[flag/8]|=1u<<(flag%8);
        e->line=line;
        break;
    }
}

void stone_environment(Stone *s,bool entered) {
    Expedition *e=&s->state;
    if (e->level==12) stone_hazard(s);
    /* C+3f64d, +3f96f, +3fa83. On 13 the marked cells inflict
       two points per step. The poison predicate at +347f4 excludes 13. */
    if (e->level==13 && (s->map.cells[(unsigned)e->y*s->map.width+(unsigned)e->x]&0x2000)) {
        for (unsigned j=0;j<3;j++) if (e->party[j].hp) {
            hurt(e,j,2);
            if (stone_flag(e,118)) break;
        }
        stone_notice(s,"THE PARTY TAKES DAMAGE");
    }
    unsigned heat=stone_heat(s);
    if (heat==1 && entered) stone_remark(e,153,1228);
    if (heat>=2) {
        pulse(s);
        stone_remark(e,154,1229);
    } else e->heat_ticks=0;
    if (stone_well_event(s,(int)e->x,(int)e->y)) stone_remark(e,184,1306);
    /* Script 30 below the well writes zero. CODE.2 +2d104 skips
       dispatch in that case, even though the jump table has case 0. */
}

static void counter(Stone *s,unsigned type) {
    s->state.rng=s->state.rng*UINT32_C(0x41c64e6d)+12345u;
    unsigned slot=(s->state.rng>>16)&1;
    /* C+11c58 and +12a7d. Invisible heroes are ineligible even
       when the attacker is already midway through a melee pose. */
    if (!s->state.party[slot].hp || (s->state.invisible&(1u<<slot))) slot=1-slot;
    if (!s->state.party[slot].hp || (s->state.invisible&(1u<<slot))) return;
    StoneHero *h=s->state.party+slot;
    unsigned shield=65535;
    for (int i=14;i<16;i++) if (h->items[i]!=65535 &&
        s->game.object_definitions.bytes[4+65*h->items[i]+47]==2) shield=h->items[i];
    StoneStrike hit=stone_retaliate(&s->game,type,h,h->items[16],shield,&s->state.rng);
    if (!hit.roll) return;
    char text[96];
    const char *name=(const char *)s->game.npc_definitions.bytes+4+88*type;
    if (hit.hit) {
        /* C+12e3d, +45d4d. A failed save replaces the remaining
           blindness time, even if a previous blow lasted longer. */
        if (type==8 && !stone_resisted(s,h)) h->blind=1+draw(&s->state,4);
        /* C+12ddf and +12e1b. Both snake species with +76 bit zero can poison.
           The delayed damage uses the same status as the temple gas. */
        if ((type==22 || type==25) && h->race!=10 && !stone_resisted(s,h) && !stone_flag(&s->state,100))
            s->state.affliction[slot]=1;
        if (type==23) stone_shadow_hit(s,slot);
        hurt(&s->state,slot,hit.damage);
        snprintf(text,sizeof text,"%.18s HITS %.17s FOR %u",name,h->name,hit.damage);
    } else snprintf(text,sizeof text,"%.18s SWINGS AND MISSES",name);
    stone_notice(s,text);
}

static bool drink(Stone *s) {
    for (int j=0;j<3;j++) for (int i=0;i<14;i++) {
        unsigned *slot=&s->state.party[j].items[i];
        if (*slot==205) { *slot=65535;return true; }
    }
    return false;
}

static void hour(Stone *s) {
    s->state.hours=(s->state.hours+1)%24;
    for (int j=0;j<3;j++) {
        StoneHero *h=s->state.party+j;
        if (!h->hp) continue;
        if (h->blind) h->blind--;
        /* C+45d9d calls +33b30 for races 9 and 10 before checking
           water, after updating blindness. Flag 98 suppresses thirst
           penalties (+45e4e) when the party runs out of skins. */
        if (h->race==9 || h->race==10) continue;
        if (h->water) h->water--;
        else if (drink(s)) {h->water=48;stone_notice(s,"WATER CONSUMED");}
        else if (!stone_flag(&s->state,98)) {
            if (h->stats[0]<=3) hurt(&s->state,j,3);
            else if (!(s->state.hours%12)) h->stats[0]--;
            stone_notice(s,"OUT OF WATER");
        }
    }
}

/* +4b5..+567. Action 3 in these groups fires projectile zero in a
   fixed direction from the specified cell centre. Zero marks an empty
   native slot, so use 256 for that resource and mask it on lookup. */
static void trap(Stone *s,unsigned x,unsigned y,unsigned direction,unsigned type) {
    Expedition *e=&s->state;
    if (x>=s->map.width || y>=s->map.height || direction>7) return;
    for (unsigned i=0;i<SP_BOLTS;i++) if (!e->bolts[i].type) {
        e->bolts[i]=(StoneBolt){type,x*65536u+32768u,y*65536u+32768u,(90+direction*45)%360};
        return;
    }
}

void stone_set_trap(Stone *s,unsigned x,unsigned y,unsigned direction) {
    unsigned level=s->state.level;
    if (level==0 || level==20 || level==13 || level==15 || level==16) trap(s,x,y,direction,256);
}

void stone_lightning_trap(Stone *s,unsigned x,unsigned y,unsigned direction) {
    if (s->state.level==30) trap(s,x,y,direction,1);
}

/* Heading is stored in native degrees. */
static void launch(Expedition *e,StoneFoe *f,unsigned kind,double dx,double dy) {
    unsigned angle=(unsigned)(360+lround(atan2(-dy,dx)*180/SP_PI))%360;
    for (unsigned i=0;i<SP_BOLTS;i++) if (!e->bolts[i].type) {
        e->bolts[i]=(StoneBolt){.type=kind,.x=f->x,.y=f->y,.angle=angle};
        return;
    }
}

/* +1288c..+1290a marks a Caterwaul's first attack on that actor.
   +11c0c uses the spell save, +344d8 gives the bearer of item 164 a
   bonus. The cry damages each failed save independently of the bite. */
static void shriek(Stone *s,unsigned i) {
    Expedition *e=&s->state;
    uint32_t bit=UINT32_C(1)<<(i%32);
    if (e->shriek[i/32]&bit) return;
    uint8_t *image=original_stone_adventure(s->game.directory,s->game.error,sizeof s->game.error);
    if (!image) {stone_notice(s,"MISSING ADVENTURE TABLES");return;}
    e->shriek[i/32]|=bit;
    const uint8_t *save=image+0x9d924+0x13694;
    for (unsigned j=0;j<3;j++) {
        StoneHero *h=e->party+j;
        if (!h->hp || h->classes[0]>=6 || h->levels[0]>20) continue;
        unsigned bonus=e->held==164;
        for (unsigned k=0;k<18;k++) if (h->items[k]==164) bonus=1;
        if (1+draw(e,20)+bonus<save[4*(23*h->classes[0]+h->levels[0])])
            hurt(e,j,1+draw(e,8));
    }
    free(image);
}

/* +ac34, +ad71, +b018 and +11c0c. Damage is rolled separately for
   each living hero in the party box. The save for half damage differs
   from the two saves against poison and blindness. */
static void impact(Stone *s,unsigned kind) {
    Expedition *e=&s->state;
    if (!kind && stone_flag(e,99)) return;
    uint8_t *image=original_stone_adventure(s->game.directory,s->game.error,sizeof s->game.error);
    if (!image) {stone_notice(s,"MISSING ADVENTURE TABLES");return;}
    const uint8_t *data=image+0x9d924,*die=data+0x1316c+4*kind;
    for (unsigned i=0;i<3;i++) {
        StoneHero *h=e->party+i;
        if (!h->hp || h->classes[0]>=6 || h->levels[0]>20) continue;
        unsigned sides=die[1],bonus=e->held==164;
        for (unsigned j=0;j<18;j++) {
            if (h->items[j]==164) bonus=1;
            if (kind==1 && (j==14 || j==15) && h->items[j]==16) sides=die[1]-2;
        }
        unsigned damage=0;
        for (unsigned j=0;j<die[0];j++) damage+=draw(e,sides)+1+die[2];
        unsigned target=data[0x13694+4*(23*h->classes[0]+h->levels[0])];
        if (1+draw(e,20)+bonus>=target+(sides<die[1] ? 2 : 0)) damage/=2;
        hurt(e,i,damage);
    }
    free(image);
    /* +aeab signals a spit hit. +126fa and +12748 apply both saves.
       Resolve on impact rather than retaining the original global latch. */
    if (kind==24 && !stone_flag(e,100)) for (unsigned i=0;i<3;i++) {
        StoneHero *h=e->party+i;
        if (!h->hp || h->race==10) continue;
        if (!stone_resisted(s,h)) e->affliction[i]=1;
        if (!stone_resisted(s,h)) {
            h->blind=2+draw(e,6);
            h->blind+=draw(e,6);
        }
    }
    stone_notice(s,!kind ? "THE PARTY IS HIT BY FIRE" : kind==24 ? "THE PARTY IS HIT BY VENOM" : "THE PARTY IS HIT BY LIGHTNING");
}

static void slain(Stone *s,unsigned index);

/* +3e499 and +a6fa use the NPC record's full half-width on both
   axes. Resolve all overlaps in placement order, even if the party
   was hit at the same endpoint. An immune enemy still makes contact. */
static bool hit_enemies(Stone *s,const StoneBolt *b) {
    Expedition *e=&s->state;
    unsigned kind=b->type&255;
    bool contact=false;
    uint8_t *image=NULL;
    for (unsigned i=0;i<stone_actor_count(e->level) && i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        if (p->hidden || !opponent(s,i)) continue;
        const uint8_t *npc=s->game.npc_definitions.bytes+4+88*p->type_id;
        unsigned radius=npc[24]+256u*npc[25];
        if (fabs((double)p->x_fixed-b->x)>radius || fabs((double)p->y_fixed-b->y)>radius) continue;
        contact=true;
        /* +a594 dispatches fire to +a7b3, lightning to +a7bc,
           and spit to +a887. No saving throw for these NPC hits. */
        if (kind==0 ? (npc[65]&0x21) : kind==1 ? (npc[65]&3) : ((npc[77]&2) || (npc[65]&4))) continue;
        if (!image) image=original_stone_adventure(s->game.directory,s->game.error,sizeof s->game.error);
        if (!image) {stone_notice(s,"MISSING ADVENTURE TABLES");break;}
        const uint8_t *die=image+0x9d924+0x1316c+4*kind;
        StoneFoe *f=wake(s,i);
        unsigned damage=0;
        for (unsigned j=0;j<die[0];j++) damage+=draw(e,die[1])+1+die[2];
        if (damage>=f->hp) slain(s,i);
        else f->hp-=damage;
    }
    free(image);
    return contact;
}

/* +327ca requests a 0xc000 step, clamped to 0xafff by +3fe15 in
   continuous motion. Sample intermediate cells to avoid closed doors.
   The two attacks advance independently of the shooter after launch. */
static void missiles(Stone *s) {
    Expedition *e=&s->state;
    for (unsigned i=0;i<SP_BOLTS;i++) {
        StoneBolt *b=e->bolts+i;
        if (!b->type) continue;
        double a=b->angle*SP_PI/180;
        int dx=(int)lround(-cos(a)*0xafff),dy=(int)lround(sin(a)*0xafff);
        bool blocked=false;
        for (int j=1;j<=6;j++) {
            int x=(int)b->x+dx*j/6,y=(int)b->y+dy*j/6;
            if (x<0 || y<0 || !stone_walkable(&s->map,x/65536,y/65536)) {blocked=true;break;}
        }
        if (!blocked) {
            b->x+=dx;
            b->y+=dy;
            bool party=fabs(b->x-e->x*65536.)<=0x8fa0 && fabs(b->y-e->y*65536.)<=0x8fa0;
            if (party) impact(s,b->type&255);
            /* +32972..+32989 retains lightning on open ground. */
            bool enemy=hit_enemies(s,b);
            blocked=(party || enemy) && b->type!=1;
        }
        if (blocked) *b=(StoneBolt){0};
    }
}

/* CODE.2 +26c03, +2770c, +27c89. Advance on the actor's decision
   deadline. The inspected rows all have four steps, 0x5000 each.
   Work in map coordinates, approximating the heading with direct pursuit. */
static void moving_actor(Stone *s,unsigned i,double dx,double dy) {
    Expedition *e=&s->state;
    GdPlacement *p=s->map.placements+i;
    StoneFoe *f=stone_actors(e)+i;
    unsigned *state=p->type_id==5 ? troll(e,i) : NULL;
    const uint8_t *npc=s->game.npc_definitions.bytes+4+88*p->type_id;
    if (f->active && !f->hp) {
        /* +27d7f calls +26dd4 at the end of a four-pose death.
           +26e3f targets the party's position at that instant. */
        if (p->type_id==7 && f->wait && !--f->wait) launch(e,f,256,dx,dy);
        return;
    }
    if (f->active && f->wait && --f->wait) return;
    if (state && fallen(*state)) {
        if (*state>3) {
            *state-=3;
            f->wait=npc[51]+1;
        } else {
            f->hp=14-*state;
            *state=0;
            f->frame=33;
            f->wait=npc[51]+7;
            p->hidden=false;
        }
        return;
    }
    /* +27158, +34964. Use the close threshold and a clear path for
       waking. The original also uses a more distant visibility bit. */
    double reach=e->level==38 || e->level==41 ? 6 : 3;
    if (fabs(dx)>reach*(f->active ? 2 : 1) || fabs(dy)>reach*(f->active ? 2 : 1)
        || !clear(s,dx,dy)) return;
    if (!f->active && p->type_id==13) {
        /* +270ed checks both axes and the original visibility bit.
           The preceding clear-path check approximates that bit. */
        if (fabs(dx)<=2 && fabs(dy)<=2) wake(s,i);
        return;
    }
    if (!f->active) wake(s,i);
    f->wait=npc[51]+7;
    if (f->frame>=32) {
        if (p->type_id==13) {
            if (++f->frame>=36) f->frame=0;
        } else if (--f->frame<32) f->frame=0;
        return;
    }
    if (f->frame>=24) {
        bool alternate=f->frame>=27 && npc[29]==2;
        unsigned first=alternate ? 27 : 24;
        const uint8_t *attack=npc+(alternate ? 9 : 0);
        if (++f->frame>=first+attack[35]) {
            f->frame=0;
            unsigned recovery=draw(e,36);
            if (state) f->wait+=recovery;
            else f->wait*=1+recovery/(npc[51]+4);
        } else if (f->frame==first+attack[38]) {
            if ((attack[33]&12) || (alternate && (attack[33]&1))) {
                /* +12539, +125ca and +12830. Projectile zero (fire)
                   uses 256 in saves to distinguish it from a free slot. */
                unsigned kind=(attack[33]&4) ? 1 : (attack[33]&8) ? 256 : 24;
                if (draw(e,100)>70) launch(e,f,kind,dx,dy);
            } else if (fabs(dx)<=1 && fabs(dy)<=1) {
                if (e->level==13 && p->type_id==2) shriek(s,i);
                counter(s,p->type_id);
            }
        }
        return;
    }
    if (state && !*state && f->hp<5u*npc[48]) f->hp+=3;
    /* +27aca..+27af6, base threshold without level scaling. */
    if (p->type_id==1 && f->hp<65) {
        f->hp+=1+draw(e,6);
        f->hp+=1+draw(e,6);
    }
    double distance=hypot(dx,dy);
    if (distance>0) {
        double step=(npc[56]+256u*npc[57])/65536.;
        /* C+268f4 and +2749e reverse pursuit when any living
           party member is invisible. Projectiles still test contact. */
        if (e->invisible) step=-step;
        double x=p->x_fixed/65536.-dx*step/distance;
        double y=p->y_fixed/65536.-dy*step/distance;
        bool free_cell=stone_walkable(&s->map,(int)x,(int)y)
            && (fabs(x-e->x)>.44 || fabs(y-e->y)>.44);
        for (unsigned j=0;free_cell && j<stone_actor_count(e->level) && j<s->map.placement_count;j++) {
            const GdPlacement *other=s->map.placements+j;
            if (i!=j && other->kind==GD_PLACEMENT_NPC && !other->hidden && other->type_id &&
                hypot(other->x_fixed/65536.-x,other->y_fixed/65536.-y)<.44) free_cell=false;
        }
        if (free_cell) {
            f->x=p->x_fixed=(uint32_t)(x*65536);
            f->y=p->y_fixed=(uint32_t)(y*65536);
            dx=x-e->x;
            dy=y-e->y;
        }
    }
    /* +26cf0 prefers the shorter attack when both are in reach.
       Caterwaul, Doom Guard and Serpent of Set have paired identical
       melee attacks. Ranged types 3 and 25 use the draw at +27638. */
    if (fabs(dx)<=1 && fabs(dy)<=1)
        f->frame=(p->type_id==2 || p->type_id==7 || p->type_id==22) && draw(e,2) ? 27 : 24;
    else if (p->type_id==3 || p->type_id==25 || (npc[33]&12) || (npc[42]&8)) {
        /* +27619 changes the ranged decision, not the release roll. */
        unsigned roll=draw(e,100);
        if (e->invisible ? roll<20 : roll>70) f->frame=npc[29]==2 ? 27 : 24;
    }
}

static void actor(Stone *s,unsigned i) {
    GdPlacement *p=s->map.placements+i;
    double dx=p->x_fixed/65536.-s->state.x,dy=p->y_fixed/65536.-s->state.y;
    if (s->state.level==0 || s->state.level==20 || s->state.level==18 || s->state.level==19 || p->type_id==5 || p->type_id==8 || p->type_id==13 || s->state.level==30 || (s->state.level>=13 && s->state.level<=16)) {
        moving_actor(s,i,dx,dy);
        return;
    }
    double distance=hypot(dx,dy);
    if (distance>8 || (stone_actors(&s->state)[i].active && !stone_actors(&s->state)[i].hp)) return;
    /* Provisional detection and straight pursuit for the supported
       species. Do not chase through walls or other actors. */
    if (!stone_actors(&s->state)[i].active) {
        if (p->type_id==6 && (fabs(dx)>2 || fabs(dy)>2)) return;
        if (p->type_id!=6 && (fabs(dx)>6 || fabs(dy)>6)) return;
    }
    if (!clear(s,dx,dy)) return;
    StoneFoe *f=wake(s,i);
    unsigned delay=s->game.npc_definitions.bytes[4+88*p->type_id+51]+7;
    if (f->wait && --f->wait) return;
    if (f->frame>=32) {
        if (++f->frame<36) {f->wait=delay;return;}
        f->frame=0;
    }
    if (fabs(dx)<=1 && fabs(dy)<=1) {
        if (f->frame<24) f->frame=24;
        else if (++f->frame>=27) {
            f->frame=0;
            f->wait=p->type_id==12 ? 24 : 1+((s->state.rng>>16)%36);
            return;
        }
        f->wait=delay;
        if (f->frame==25) counter(s,p->type_id);
        return;
    }
    f->frame=0;
    double speed=(p->type_id!=6 ? 1.15 : .65)/18;
    if (s->state.invisible) speed=-speed;
    double x=s->state.x+dx*(1-speed/distance),y=s->state.y+dy*(1-speed/distance);
    if (!stone_walkable(&s->map,(int)x,(int)y)) return;
    for (unsigned j=0;j<s->map.placement_count;j++) {
        GdPlacement *other=s->map.placements+j;
        if (j==i || other->kind!=GD_PLACEMENT_NPC || other->hidden || !other->type_id) continue;
        if (hypot(other->x_fixed/65536.-x,other->y_fixed/65536.-y)<.44) return;
    }
    f->x=p->x_fixed=(uint32_t)(x*65536);
    f->y=p->y_fixed=(uint32_t)(y*65536);
}

void stone_tick(Stone *s,unsigned ticks) {
    Expedition *e=&s->state;
    while (ticks-- && (e->party[0].hp || e->party[1].hp)) {
        for (int j=0;j<4;j++) if (e->cooldown[j]) e->cooldown[j]--;
        if (e->ending) break;
        stone_battle_tick(s);
        if (e->ending) break;
        stone_recover(e);
        stone_desert_tick(s);
        if (e->line) break;
        if (++e->poison_ticks>540) {
            e->poison_ticks=0;
            for (int j=0;j<3;j++) if (e->affliction[j]) hurt(e,j,1);
        }
        if (++e->hour_ticks==1080) {e->hour_ticks=0;hour(s);}
        if (!stone_actor_count(e->level)) continue;
        if (e->heat_ticks && !--e->heat_ticks && stone_heat(s)>=2) pulse(s);
        for (unsigned i=0;i<s->map.placement_count;i++)
            if (opponent(s,i)) actor(s,i);
        if ((e->level>=13 && e->level<=16) || e->level==30 || e->level==20 || !e->level) missiles(s);
    }
}

/* CODE.2 +134eb..+13636. Resolve only components that actually earned
   XP from this kill. One benefit per changed component, even across
   multiple levels. The next attack reads the new levels directly. */
static unsigned advance_founders(Stone *s,unsigned before[2][3]) {
    Expedition *e=&s->state;
    unsigned changed=0;
    uint8_t *image=NULL;
    for (unsigned i=0;i<2;i++) {
        StoneHero *h=e->party+i;
        if (!h->hp || h->stats[2]>19) continue;
        unsigned count=0;
        while (count<3 && h->classes[count]<6) count++;
        for (unsigned j=0;j<count;j++) {
            unsigned k=h->classes[j],level=h->levels[j];
            if (!level || level>=19 || h->xp[j]<=before[i][j]) continue;
            if (!image) image=original_stone_adventure(s->game.directory,s->game.error,sizeof s->game.error);
            if (!image) return changed;
            const uint8_t *data=image+0x9d924,*threshold=data+0x1497c+40*k;
            while (level<20 && threshold[2*level]+256u*threshold[2*level+1]<=h->xp[j]/1000) level++;
            if (level==h->levels[j]) continue;
            /* +1324c rolls even for fixed gains. Divide before applying
               the Constitution modifier, which only affects rolled gains. */
            static const unsigned fixed_from[]={10,10,10,10,11,11};
            static const int fixed_gain[]={3,3,3,2,1,2};
            int roll=1+(int)draw(e,data[0x133cf+k]);
            bool fixed=level>=fixed_from[k];
            int gain=(fixed ? fixed_gain[k] : roll)/(int)count;
            if (gain<1) gain=1;
            if (!fixed) gain+=(int8_t)data[0x133a8+19*(k/3)+h->stats[2]];
            if ((int)h->hp+gain<=0 || (int)h->maximum+gain>65535) continue;
            h->levels[j]=level;
            h->hp=(unsigned)((int)h->hp+gain);
            h->maximum=(unsigned)((int)h->maximum+gain);
            changed|=1u<<i;
        }
    }
    free(image);
    return changed;
}

/* CODE.2 +aa81 sends projectile damage through the same death and
   experience handling at +13880 as a physical hit. */
static void slain(Stone *s,unsigned index) {
    Expedition *e=&s->state;
    GdPlacement *p=s->map.placements+index;
    StoneFoe *f=stone_actors(e)+index;
    const char *name=(const char *)s->game.npc_definitions.bytes+4+88*p->type_id;
    f->hp=0;
    p->hidden=true;
    unsigned before[2][3];
    for (unsigned i=0;i<2;i++) memcpy(before[i],e->party[i].xp,sizeof before[i]);
    stone_award(&s->game,p->type_id,e->party);
    /* CODE.2 +13979, the shadow in the temple. */
    if (e->level==12 && p->type_id==23) {
        stone_set_flag(e,72,true);
        stone_set_flag(e,95,true);
    }
    if (p->type_id==7) f->wait=4*(s->game.npc_definitions.bytes[4+88*7+51]+7);
    if (p->type_id==9) gland(s,index);
    unsigned changed=advance_founders(s,before);
    char text[96];
    if (changed==3) {
        bool fighters=true;
        for (unsigned i=0;i<2;i++)
            if (e->party[i].classes[0]!=0 || e->party[i].classes[1]!=255) fighters=false;
        snprintf(text,sizeof text,"%s",fighters ? "BOTH FIGHTERS GAIN A LEVEL" : "BOTH HEROES GAIN A LEVEL");
    }
    else if (changed) snprintf(text,sizeof text,"%.17s GAINS A LEVEL",e->party[changed-1].name);
    else snprintf(text,sizeof text,"A %.18s HAS BEEN SLAIN",name);
    stone_notice(s,text);
}

void stone_attack(Stone *s,unsigned hand) {
    Expedition *e=&s->state;
    if (hand>=4 || e->cooldown[hand] || !stone_actor_count(e->level)) return;
    StoneHero *h=e->party+hand/2;
    if (!h->hp) return;
    unsigned weapon=h->items[14+hand%2];
    unsigned wait=stone_recovery(&s->game,weapon);
    if (!wait) {stone_notice(s,"SELECT A MELEE WEAPON");return;}
    /* C+13baf calls +13a78 before resolving the melee attempt. */
    e->invisible=0;
    double a=e->heading*SP_PI/180,nearest=10;
    unsigned index=SP_MAX_ITEMS;
    for (unsigned i=0;i<s->map.placement_count;i++) if (opponent(s,i)) {
        GdPlacement *p=s->map.placements+i;
        if (p->hidden || stone_actors(e)[i].frame>=32) continue;
        double dx=p->x_fixed/65536.-e->x,dy=p->y_fixed/65536.-e->y;
        double depth=-dx*cos(a)+dy*sin(a),side=dx*sin(a)+dy*cos(a);
        if (depth<.1289 || depth>=1.26953125 || fabs(side)*175>(depth+.34)*128 || !clear(s,dx,dy)) continue;
        double score=depth+((side>0)!=(hand>=2) ? 2 : 0);
        if (score<nearest) {nearest=score;index=i;}
    }
    if (index==SP_MAX_ITEMS) {stone_notice(s,"NO TARGET IN REACH");return;}
    GdPlacement *p=s->map.placements+index;
    StoneFoe *f=wake(s,index);
    StoneStrike hit=stone_melee(&s->game,p->type_id,h,weapon,&e->rng);
    if (!hit.roll) return;
    e->cooldown[hand]=wait;
    char text[96];
    const char *name=(const char *)s->game.npc_definitions.bytes+4+88*p->type_id;
    if (p->type_id==5) {
        unsigned *state=troll(e,index);
        if (weapon==191 && hit.hit) *state=256; /* +13ecd, Sword of Wounding */
        if (!*state && hit.damage>=f->hp) {
            *state=11+hit.damage-f->hp;
            f->hp=1; /* Count permanent kills only. */
            f->frame=0;
            f->wait=33;
            p->hidden=true;
            stone_notice(s,"THE DESERT TROLL FALLS");
            return;
        }
    }
    if (hit.damage>=f->hp) {
        slain(s,index);
        return;
    }
    if (hit.hit) {
        f->hp-=hit.damage;
        snprintf(text,sizeof text,"%.17s HITS %.18s FOR %u",h->name,name,hit.damage);
    } else snprintf(text,sizeof text,"%.17s SWINGS AND MISSES",h->name);
    stone_notice(s,text);
}

#include "stone.h"
#include <stdlib.h>
#include <string.h>

/* All offsets below are relative to the verified CODE.1 data object.
   Selection and starting equipment use different indices. */
static const uint8_t *tables(const Stone *s) { return s->create.image+290084; }
static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }
static unsigned dice(Stone *s,unsigned n,unsigned sides) {
    unsigned sum=0;
    while (n--) {
        s->state.rng=s->state.rng*UINT32_C(0x41c64e6d)+12345u;
        sum+=1+(((s->state.rng>>16)&32767)*sides>>15);
    }
    return sum;
}

static unsigned professions(const StoneHero *h) {
    unsigned mask=0;
    for (unsigned j=0;j<3;j++) if (h->classes[j]<6) mask|=1u<<h->classes[j];
    return mask;
}

static unsigned kit(const StoneHero *h) {
    static const unsigned masks[]={1,2,4,8,16,32,33,9,17,40,12,24,48,49,25};
    for (unsigned i=0;i<15;i++) if (professions(h)==masks[i]) return i;
    return 15;
}

bool stone_available(const Stone *s,unsigned choice) {
    const StoneCreation *c=&s->create;
    const StoneHero *h=s->state.party+c->slot;
    if (choice>=6 || !c->image) return false;
    unsigned mask=professions(h);
    switch (c->step) {
    case FORESEE:return choice<2;
    case SEX:return choice<2;
    case CLASS:
        if (!mask) return tables(s)[0xb1e + 6*h->race+choice]!=0;
        if (h->classes[1]==255) return tables(s)[0xb60+36*h->race+6*h->classes[0]+choice]!=0;
        if ((mask>>choice)&1) return false;
        mask|=1u<<choice;
        return (h->race==1 && mask==25) || ((h->race==1 || h->race==5) && mask==49);
    case ALIGN:
        return (!(mask&2) || !choice) && (!(mask&4) || !(choice&1)) && (!(mask&32) || choice);
    case FACE: {
        unsigned index=c->page*6+choice;
        return index<(h->sex ? 43u : 53u) && (!c->ready[1-c->slot] ||
            s->game.portrait_base+h->sex*72+index!=s->state.party[1-c->slot].portrait);
    }
    default:return true;
    }
}

static void roll(Stone *s,StoneHero *h) {
    const uint8_t *d=tables(s);
    for (unsigned j=0;j<3;j++) { h->levels[j]=65535;h->xp[j]=UINT32_MAX; }
    unsigned count=0,total=0,limit=0,lowest=20,highest=0,kind=0;
    while (count<3 && h->classes[count]<6) count++;
    for (unsigned i=0;i<count;i++) {
        unsigned k=h->classes[i],level=0;
        h->xp[i]=35004/count;
        while (level<20 && word(d+0x968+k*40+2*level)<=h->xp[i]/1000) level++;
        h->levels[i]=level;
        if (level>highest) highest=level;
        if (level<lowest) lowest=level;
        limit+=level*d[0xd7a+k];
    }
    const uint8_t *age=d+0xd46+3*h->race;
    h->age=age[0]+dice(s,age[1],age[2]);
    for (unsigned i=0;i<6;i++) h->stats[i]=3+dice(s,3,6);
    h->stats[6]=h->stats[0]>=18 && h->race!=2 && (professions(h)&7) ? dice(s,1,100) : 0;
    for (unsigned i=0;i<6;i++) {
        int mod=(int8_t)d[0xadc+6*h->race+i];
        const uint8_t *bounds=d+0xa58+12*h->race+2*i;
        unsigned lo=bounds[0]+mod,hi=bounds[1]+mod;
        if (h->stats[i]<lo) h->stats[i]=lo;
        if (h->stats[i]>hi) h->stats[i]=hi;
        for (unsigned j=0;j<count;j++) {
            unsigned min=d[0xcec+15*i+h->classes[j]];
            if (h->stats[i]<min) h->stats[i]=min;
        }
    }
    for (unsigned i=0;i<count;i++) {
        kind=h->classes[i];
        total+=dice(s,h->levels[i],d[0xd7a+kind]);
    }
    /* +50ff averages rolled dice, then adds a single constitution bonus.
       The bounds in +4e00..5020 apply the bonus per level. */
    int con=(int8_t)d[0x8c0+4*(19*(kind/3)+h->stats[2])];
    int hp=(int)(total/count)+con;
    int lo=(int)lowest+con*(int)highest,hi=(int)(limit/count)+con*(int)highest;
    if (hp>hi) hp=hi;
    if (hp<lo) hp=lo;
    h->hp=h->maximum=hp>0 ? (unsigned)hp : 1;
}

static bool equip(Stone *s) {
    for (int i=0;i<2;i++) {
        StoneHero *h=s->state.party+i;
        unsigned row=kit(h);
        if (row>=15) return false;
        const uint8_t *p=tables(s)+0xebc+28*(6*row+h->race);
        for (int j=0;j<18;j++) h->items[j]=65535;
        for (int j=0;j<14;j++) {
            unsigned id=word(p+2*j);
            if (id==65535) continue;
            if (id>=s->game.object_definitions.count) return false;
            if (j>=4 && i && row==kit(s->state.party) && h->race==s->state.party[0].race
                && s->game.object_definitions.bytes[4+65*id+47]==1) continue;
            static const unsigned gear[]={17,16,14,15};
            h->items[j<4 ? gear[j] : (unsigned)j-4]=id;
        }
    }
    return true;
}

bool stone_create(Stone *s) {
    if (!s->create.image) s->create.image=original_stone_creator(s->game.directory,s->game.error,sizeof s->game.error);
    if (!s->create.image) return false;
    s->create=(StoneCreation){.image=s->create.image,.step=FORESEE};
    memset(&s->state,0,sizeof s->state);
    s->state.rng=(uint32_t)SDL_GetTicksNS();
    s->state.held=65535;
    s->inventory=s->selected=-1;
    return true;
}

void stone_name(Stone *s,const char *text) {
    if (s->create.step!=NAME) return;
    char *name=s->state.party[s->create.slot].name;
    size_t n=strlen(name);
    for (;*text && n<17;text++)
        if ((*text>='A' && *text<='Z') || (*text>='a' && *text<='z') ||
            (n && (*text==' ' || *text=='-' || *text=='\''))) name[n++]=*text;
    name[n]=0;
}

/* 0..5 select a visible card, 6 operates the extra action, 7 goes back. */
bool stone_choose(Stone *s,unsigned choice) {
    StoneCreation *c=&s->create;
    StoneHero *h=s->state.party+c->slot;
    if (c->step==PLAY || choice>7) return false;
    if (choice==7 && c->step!=FORESEE) {
        if (c->step!=CLASS || h->classes[0]==255) c->step--;
        if (c->step==CLASS) for (int j=0;j<3;j++) h->classes[j]=255;
        return true;
    }
    if (choice<6 && !stone_available(s,choice)) return false;
    switch (c->step) {
    case FORESEE:
        if (choice==6 && c->ready[0] && c->ready[1]) {
            if (!equip(s)) return false;
            s->state.heading=45;
            s->state.line=1303;
            if (!stone_enter(s,41,232.5,27.5)) return false;
            c->step=PLAY;
            return true;
        }
        if (choice>=2) return false;
        c->slot=choice;
        c->ready[choice]=false;
        h=s->state.party+choice;
        *h=(StoneHero){.classes={255,255,255},.levels={65535,65535,65535},.xp={UINT32_MAX,UINT32_MAX,UINT32_MAX}};
        break;
    case SEX:if (choice>=2) return false; h->sex=choice;break;
    case RACE:if (choice>=6) return false; h->race=choice;break;
    case CLASS:
        if (choice==6) { if (kit(h)>=15) return false; break; }
        for (int j=0;j<3;j++) if (h->classes[j]==255) {h->classes[j]=choice;break;}
        for (int j=0;j<6;j++) if (stone_available(s,j)) return true;
        break;
    case ALIGN:if (choice>=6) return false; h->alignment=choice;c->page=0;break;
    case FACE:
        if (choice==6) { c->page=(c->page+1)%(h->sex ? 8 : 9);return true; }
        h->portrait=s->game.portrait_base+72*h->sex+6*c->page+choice;
        roll(s,h);
        break;
    case ROLL:if (choice==6) {roll(s,h);return true;} break;
    case KEEP:
        if (choice==1) { c->step=FORESEE; return true; }
        break;
    case NAME:
        if (!h->name[0]) return false;
        /* C+2165c initializes 48. The first hourly update has already
           run in the DOS world arrival saves for both party sources. */
        h->water=47;
        c->ready[c->slot]=true;
        c->step=FORESEE;
        return true;
    default:return false;
    }
    c->step++;
    return true;
}

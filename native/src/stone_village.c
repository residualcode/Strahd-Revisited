#include "stone.h"
#include <string.h>

/* RES9 conversation words, after the count. Only enable scripts whose
   control flow and effects have been inspected. No animation bytecode. */
typedef struct {
    unsigned npc,length;
    const uint8_t *words;
} Script;

static unsigned word(const Script *a,unsigned pc) {
    if (pc>=a->length) return 65535;
    return a->words[pc*2]+256u*a->words[pc*2+1];
}

static bool statue(unsigned npc) {return npc>=85 && npc<=90;}
static bool watcher(unsigned npc) {return npc>=98 && npc<=106;}

/* CODE.2 +1f61d and +344fc. Spell effects are not simulated yet. */
bool stone_can_see_watchers(const Expedition *e) {
    if (e->held==179) return true;
    for (unsigned i=0;i<3;i++) {
        const StoneHero *h=e->party+i;
        if (!h->maximum) continue;
        if (h->hp && h->items[17]==144) return true;
        for (unsigned j=0;j<18;j++) if (h->items[j]==179) return true;
    }
    return false;
}

static bool script(const GameData *game,unsigned npc,Script *a) {
    static const unsigned lengths[33]={[2]=427,[4]=529,[5]=283,[7]=518,[8]=316,[9]=1036,[10]=461,[13]=406,[14]=560,[15]=626,[19]=278,
        [22]=456,[23]=335,[27]=467,[29]=611,[31]=279,[32]=436};
    const uint8_t *p;
    size_t size;
    unsigned id=npc-49;
    unsigned length=statue(npc) ? 59 : watcher(npc) ? 51 : id<33 ? lengths[id] : 0;
    if (!length || !gd_entry(&game->dialogue_archive,
        game->dialogue_base+id,&p,&size) || size!=2+2*length
        || p[0]+256u*p[1]!=length) return false;
    *a=(Script){npc,length,p+2};
    return word(a,0)==39 && word(a,2)==25 && word(a,4)==23 && word(a,6)==(statue(npc) ? 9u : watcher(npc) ? 24u : 55u);
}

bool stone_council(const GdPlacement *p) {
    unsigned x=p->x_fixed>>16,y=p->y_fixed>>16;
    return x>=25 && x<=28 && y>=28 && y<=31
        && (p->type_id==56 || p->type_id==63 || p->type_id==71 || p->type_id==78 || p->type_id==109);
}

/* CODE.2 D+15b88. The bit identifies the original step even when a
   speaker is absent. Other scripts only use the low local bits. */
static const unsigned roll[]={56,78,56,63,71,78,71,63,78,71,56};

static unsigned step(const StoneVillage *v) {
    for (unsigned i=0;i<11;i++) if (v->local==(1u<<(16+i)) && roll[i]==v->npc) return i+1;
    return 0;
}

static bool option(const Script *a,unsigned p,unsigned i) {
    return p && p+4<a->length && word(a,p)==19 && word(a,p+1)<a->length
        && word(a,p+2)==i+1 && word(a,p+3)==38;
}

static unsigned voice(const Script *a,unsigned operand) {
    return operand==65535 ? 65535 : word(a,1)+operand;
}

/* RES9/571 channel 1 advances verses during a single recording.
   T499 follows the initial schedule. Subsequent verses also schedule
   a portrait change on channel 3. */
static unsigned verse_task(const Script *a,const StoneVillage *v) {
    if (v->npc!=54 || v->reply<499 || v->reply>504 || v->pc<13) return 0;
    unsigned p=v->pc-(v->reply==499 ? 7 : 13);
    return word(a,p)==15 && word(a,p+1)==1 ? p : 0;
}

unsigned stone_verse_delay(const Stone *s) {
    Script a;
    const StoneVillage *v=&s->state.village;
    if (v->npc!=54 || !script(&s->game,54,&a)) return 0;
    unsigned task=verse_task(&a,v);
    return task ? word(&a,task+3) : 0;
}

bool stone_village_valid(const GameData *game,const Expedition *e) {
    const StoneVillage *v=&e->village;
    if (!v->npc) return true;
    Script a;
    bool grounds=v->npc==58 || v->npc==76 || (v->npc==80 && e->level==12);
    bool desert=v->npc==54 || v->npc==64 || v->npc==81;
    bool set=watcher(v->npc) || v->npc==59;
    unsigned level=v->npc==62 ? 10 : v->npc==53 ? 30 : (statue(v->npc) || v->npc==68) ? 13 : set ? 14 : grounds ? 12 : desert ? 41 : 40;
    if (!script(game,v->npc,&a) || e->line || e->woman || (e->seer && e->seer!=381)
        || v->pc>=a.length || v->page>8 || e->level!=level) return false;
    if ((v->npc==71 && !step(v)) || (step(v) && (!stone_flag(e,46) || !stone_flag(e,55)))) return false;
    if (watcher(v->npc) || statue(v->npc)) {
        if ((watcher(v->npc) && !stone_can_see_watchers(e)) || v->pc<4 || v->page || v->ask ||
            word(&a,v->pc-4)!=43 || word(&a,v->pc-2)!=(statue(v->npc) ? 99u : 98u) ||
            v->reply!=word(&a,3)+word(&a,v->pc-1) ||
            v->voice!=voice(&a,word(&a,v->pc-3))) return false;
        for (unsigned i=0;i<SP_CHOICES;i++) if (v->menu[i]) return false;
        return true;
    }
    if (v->reply && (v->pc<3 || word(&a,v->pc-3)!=2
        || v->reply!=word(&a,3)+word(&a,v->pc-1)
        || v->voice!=voice(&a,word(&a,v->pc-2)))) return false;
    bool choices=false;
    for (unsigned i=0;i<SP_CHOICES;i++) if (v->menu[i]) {
        if (!option(&a,v->menu[i],i)) return false;
        choices=true;
    }
    return v->reply || choices;
}

static unsigned *item(Expedition *e,unsigned id) {
    if (e->held==id) return &e->held;
    for (unsigned h=0;h<3;h++) if (e->party[h].maximum)
        for (unsigned j=0;j<18;j++) if (e->party[h].items[j]==id) return &e->party[h].items[j];
    return NULL;
}

static bool next_speaker(const GameData *g,Expedition *e,Script *a,unsigned index) {
    StoneVillage *v=&e->village;
    while (index<11 && ((roll[index]==71 && !stone_flag(e,103))
        || (roll[index]==78 && stone_flag(e,49)))) index++;
    *v=(StoneVillage){0};
    if (index==11) return true;
    if (!script(g,roll[index],a)) return false;
    v->npc=roll[index];
    v->local=1u<<(index+16);
    v->pc=8+word(a,7);
    return true;
}

/* CODE.2 +1f5c6 audits missed opportunities before the Guardian
   speaks. Each penalty can only be recorded once. */
static void audit(Expedition *e) {
    if (stone_flag(e,94)) stone_set_flag(e,75,true);
    if (!stone_flag(e,81) && stone_flag(e,93)) stone_set_flag(e,76,true);
    if (stone_flag(e,48) && stone_flag(e,92)) stone_set_flag(e,77,true);
    if (stone_flag(e,44) && !stone_flag(e,43)) stone_set_flag(e,78,true);
    if (stone_flag(e,61) && !stone_flag(e,95)) stone_set_flag(e,79,true);
}

/* C+1ebaa, +1df94 and +1e040. Native deed awards each carry one
   point. The separate Senmet event grants two by setting 65 and 66.
   A redeemed penalty still counts against the score, but no longer
   appears on the Guardian's list of outstanding offences. */
static bool judgment(const Expedition *e,unsigned op) {
    static const unsigned amended[]={70,71,64,65,72};
    int credit=0,debit=0;
    bool outstanding=false;
    for (unsigned j=64;j<=73;j++) if (stone_flag(e,j)) credit++;
    for (unsigned j=0;j<5;j++) if (stone_flag(e,75+j)) {
        debit++;
        if (!stone_flag(e,amended[j])) outstanding=true;
    }
    return op==51 ? credit-debit>=5 : op==52 ? credit>0 : outstanding;
}

static bool advance(const GameData *g,Expedition *e,Script *a,unsigned *action) {
    StoneVillage *v=&e->village;
    for (unsigned fuel=0;fuel<128;fuel++) {
        unsigned p=v->pc,op=word(a,p),x=word(a,p+1),y=word(a,p+2);
        if (p>=a->length) return false;
        v->pc++;
        switch (op) {
        case 2:
            v->reply=word(a,3)+y;
            v->voice=voice(a,x);
            v->pc+=2;
            return true;
        case 43: /* +1e9b4. An in-world portrait, voice and line. */
            if (!((watcher(v->npc) && y==98) || (statue(v->npc) && y==99))) return false;
            v->reply=word(a,3)+word(a,p+3);
            v->voice=voice(a,x);
            v->pc+=3;
            return true;
        case 5:
            if (v->npc==62 && x==5) {
                if (!stone_gloriantha(g,e)) return false;
            } else if (x!=8 || v->npc!=58 || !stone_kineta(g,e)) return false;
            v->pc++;
            break;
        case 6:
            if (x>=g->object_definitions.count) return false;
            if (x!=211 && x!=214 && x!=216 && x!=366 && !(v->npc==58 && x==97)) return false;
            if (e->held==65535) e->held=x;
            else {
                unsigned *empty=NULL;
                for (unsigned i=0;i<3 && !empty;i++) if (e->party[i].maximum)
                    for (unsigned j=0;j<12;j++) if (e->party[i].items[j]==65535) {
                        empty=&e->party[i].items[j];break;
                    }
                if (!empty) return false;
                *empty=x;
            }
            v->pc++;
            break;
        case 7: case 14:
            v->ask=0;
            for (unsigned i=0;i<SP_CHOICES;i++) if (v->menu[i]) return true;
            /* No topics left. */
            /* fall through */
        case 27: {
            unsigned n=step(v);
            /* CODE.2 +1f9e9 chains father -> Kineta -> father, then
               clears both transient flags before world input resumes. */
            if (!n && (stone_flag(e,45) || stone_flag(e,51))) {
                unsigned npc=stone_flag(e,45) ? 80 : 63;
                if (!script(g,npc,a)) return false;
                *v=(StoneVillage){.npc=npc,.pc=8+word(a,7)};
                break;
            }
            if (!n) {*v=(StoneVillage){0};return true;}
            if (!next_speaker(g,e,a,n)) return false;
            if (!v->npc) return true;
            break;
        }
        case 8: v->pc=item(e,x) ? y : p+3;break;
        case 9: case 13: {
            if (x>=256) return false;
            bool on=stone_flag(e,x);
            if (x==128) {
                /* C+1df54, the mask must actually be worn. */
                on=false;
                for (unsigned i=0;i<3;i++)
                    if (e->party[i].maximum && e->party[i].items[17]==142) on=true;
            }
            if (v->npc==58 && x==48 && (stone_flag(e,8) || stone_flag(e,18))) on=false;
            v->pc=on==(op==9) ? y : p+3;
            break;
        }
        case 10: case 11:
            if (x>=256) return false;
            stone_set_flag(e,x,op==10);
            v->pc++;
            break;
        case 15: case 16: v->pc+=3;break; /* pose and placement */
        case 17: break;
        case 18:
            /* Kineta invokes the first answer as a subroutine. Its
               return immediately displays the newly added topic. */
            if (v->npc==80 && x==77) v->pc=x;
            else v->pc++;
            break;
        case 21:
            /* Clear topics. Scripts may still clear flags before returning. */
            memset(v->menu,0,sizeof v->menu);
            break;
        case 22:
            if (!((v->npc==62 && x==62) || (v->npc==54 && x==54) || (v->npc==76 && x==76) || ((v->npc==58 || v->npc==80) && x==80))) return false;
            v->pc++; /* Actor removal persists through the corresponding quest flags. */
            break;
        case 29: v->pc++;break;
        case 19:
            if (!y || y>SP_CHOICES || !option(a,p,y-1)) return false;
            v->menu[y-1]=p;
            v->pc+=4;
            break;
        case 20:
            if (!x || x>SP_CHOICES) return false;
            v->menu[x-1]=0;
            v->pc++;
            break;
        case 24: v->pc=x;break;
        case 30: case 31:
            if (x>=32) return false;
            if (op==30) v->local|=1u<<x;
            else v->local&=~(1u<<x);
            v->pc++;
            break;
        case 33: case 34:
            if (x>=32) return false;
            v->pc=!!(v->local&(1u<<x))==(op==33) ? y : p+3;
            break;
        case 36:
            if (*action || !((v->npc==53 && x==3) || (v->npc==58 && x==10)
                || ((watcher(v->npc) || statue(v->npc)) && x==21))) return false;
            *action=x;
            v->pc++;
            break;
        case 46:
            /* +1d594. Object 999 tests for an empty slot, 21 is the cursor. */
            if (y!=21 || (!watcher(v->npc) && !statue(v->npc))) return false;
            if (x!=999 && !(statue(v->npc) && x==v->npc+64)) return false;
            v->pc=e->held==(x==999 ? 65535 : x) ? word(a,p+3) : p+4;
            break;
        case 40: {
            unsigned *slot=item(e,x);
            if (!slot || !((v->npc==51 && x==183) || (v->npc==78 && x==214)
                || (v->npc==58 && x==159) || (watcher(v->npc) && x==187)
                || (statue(v->npc) && x==v->npc+64 && e->held==x))) return false;
            *slot=65535;
            v->pc++;
            break;
        }
        case 50: {
            if (x!=8 || v->npc!=63 || e->level!=40 || !stone_flag(e,8) || e->party[2].portrait!=635)
                return false;
            StoneGifts *r=&e->returned;
            *r=(StoneGifts){.level=40,.x=(unsigned)(65536*e->x),.y=(unsigned)(65536*e->y)};
            for (unsigned i=0;i<18;i++) {
                unsigned id=e->party[2].items[i];
                if (id!=65535 && id!=38) r->items[r->count++]=id;
            }
            e->party[2]=(StoneHero){0};
            e->affliction[2]=0;
            stone_set_flag(e,8,false);
            v->pc++;
            break;
        }
        case 51: case 52: case 53:
            if (v->npc!=53) return false;
            v->pc=judgment(e,op) ? x : p+2;
            break;
        case 49:
            if (x!=0 && x!=2 && !(v->npc==51 && x==4)) return false;
            stone_set_flag(e,64+x,true);
            v->pc++;
            break;
        default: return false;
        }
    }
    return false;
}

/* Roll back every writable field on an unsupported instruction or a bad
   text/portrait resource. No game state is stored in the renderer. */
static bool run(Stone *s,Script *a,StoneVillage next) {
    Expedition *e=&s->state;
    StoneVillage before=e->village;
    StoneGifts returned=e->returned;
    unsigned status=e->affliction[2];
    unsigned held=e->held;
    StoneHero party[3];
    uint8_t flags[32];
    memcpy(flags,e->flags,sizeof flags);
    memcpy(party,e->party,sizeof party);
    e->village=next;
    if (next.npc==53 && !before.npc) audit(e);
    /* Commit external effects only after the script and its display pass. */
    unsigned action=0;
    if (advance(&s->game,e,a,&action) && stone_village_valid(&s->game,e)
        && (!e->village.npc || stone_village_draw(s))
        && (action!=21 || stone_watcher_door(s,next.npc))) {
        /* +1b2c8 applies the same effects after playback or skipping. */
        if (action==10) {
            s->water_movie=true;
            stone_set_flag(e,117,true);
            stone_set_flag(e,73,true);
        }
        if (action==3) {
            s->ship_movie=true;
            stone_set_flag(e,122,true);
        }
        if (!e->party[2].maximum) e->invisible&=3;
        s->until=0;
        stone_restore_companion(s);
        stone_restore_items(s);
        return true;
    }
    e->held=held;
    e->village=before;
    e->returned=returned;
    e->affliction[2]=status;
    memcpy(e->flags,flags,sizeof flags);
    memcpy(e->party,party,sizeof party);
    stone_notice(s,"UNSUPPORTED CONVERSATION");
    return false;
}

bool stone_village_start(Stone *s,unsigned npc,bool council) {
    Expedition *e=&s->state;
    Script a;
    if (npc==62 && (e->level!=10 || stone_flag(e,5) || stone_flag(e,15))) return false;
    if (npc==53 && e->level!=30) return false;
    if (npc==54 && (e->level!=41 || !e->lute_ticks || e->ghost_ticks || stone_flag(e,107))) return false;
    if (watcher(npc) && (e->level!=14 || !stone_can_see_watchers(e))) return false;
    if ((statue(npc) || npc==68) && e->level!=13) return false;
    if (npc==59 && (e->level!=14 || stone_flag(e,87))) return false;
    if (npc==71 || !script(&s->game,npc,&a)) return false;
    if (e->held!=65535 && (npc==64 || npc==81)) {
        stone_notice(s,"STOW THE HELD ITEM BEFORE TALKING");
        return false;
    }
    StoneVillage v={.npc=npc,.pc=(watcher(npc) || statue(npc)) ? 6 : 8+word(&a,7)};
    if (council && stone_flag(e,46) && stone_flag(e,55)) {
        if (!script(&s->game,roll[0],&a)) return false;
        v=(StoneVillage){.npc=roll[0],.pc=8+word(&a,7),.local=1u<<16};
    }
    return run(s,&a,v);
}

bool stone_village_choose(Stone *s,unsigned choice) {
    StoneVillage v=s->state.village;
    Script a;
    if (!script(&s->game,v.npc,&a)) return false;
    if (v.reply && s->more) {
        s->state.village.page++;
        return stone_village_draw(s);
    }
    if (v.npc==54 && v.reply) {
        unsigned p=verse_task(&a,&v);
        if (!p) return false;
        unsigned next=word(&a,p+2);
        if (next!=65535) {
            if (word(&a,next)==39) next+=2;
            if (word(&a,next)!=15 || word(&a,next+1)!=1) return false;
            v.pc=next;
        }
    }
    if (!v.reply) {
        unsigned i=0;
        while (i<SP_CHOICES && (!v.menu[i] || choice--)) i++;
        if (i==SP_CHOICES || !option(&a,v.menu[i],i)) return false;
        v.ask=word(&a,3)+word(&a,v.menu[i]+4);
        v.pc=word(&a,v.menu[i]+1);
    }
    v.reply=v.voice=v.page=0;
    if (!run(s,&a,v)) return false;
    Expedition *e=&s->state;
    if (v.npc==54 && !e->village.npc && stone_flag(e,107) && !stone_flag(e,173)) {
        stone_set_flag(e,173,true);
        e->line=1295;
        e->speaker=e->party[0].hp ? 0 : 1;
    }
    return true;
}

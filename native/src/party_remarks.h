/* CODE.2 +1ce68 selects a notice, +1cd48 tries its speaker/text pairs in
   order and consumes the shared bit even if the party lacks that speaker.
   The IDs here belong to the original action groups, not to map squares. */
typedef struct { unsigned selector, text; } RemarkChoice;
enum { REMARK_ANY=33 };

static bool remark_eligible(const CampaignMember *pc, unsigned selector) {
    if (!campaign_participates(pc)) return false;
    switch (selector) {
    case 0: return pc->alignment==0;
    case 8: return campaign_strength(pc)>16;
    case 10: return pc->attributes[INTELLIGENCE]>16;
    case 19: return pc->race==5;
    case 25: return opening_class(pc,0);
    case 26: return opening_class(pc,2);
    case 27: return pc->classes[0]==1;
    case 29: return opening_class(pc,3);
    case 30: return opening_class(pc,5);
    case REMARK_ANY: return true;
    default: return false;
    }
}

/* Mirror +30ca2 locally for presentation. +1c924 wraps from one random
   seat and prefers founders. A named selector always scans from seat 0. */
static unsigned remark_draw(uint32_t *seed, unsigned sides) {
    *seed=*seed*UINT32_C(0x41c64e6d)+12345;
    return (((*seed>>16)&32767)*sides)>>15;
}

static void party_remark(App *a, unsigned id) {
    Campaign *c=&a->campaign;
    if (a->dialogue.stage!=DIALOGUE_CLOSED || a->pending_cinematic) return;
    bool repeat=id==7 || id==25 || id==26 || (id>=62 && id<=65) || id==73 || id==95 || id==105 || id==106;
    unsigned seen=repeat ? 0 : 128+id;
    if (seen && campaign_flag(c,seen)) return;
    uint32_t seed=c->random;
    RemarkChoice options[3]={{0}};
    unsigned any=0;
    switch (id) {
    case 7: options[0]=(RemarkChoice){8,673}; options[1]=(RemarkChoice){25,674}; any=675; break;
    case 15: options[0]=(RemarkChoice){10,688}; break;
    case 25: any=705; break;
    case 26: any=706; break;
    case 29: any=713; break;
    case 37: options[0]=(RemarkChoice){29,722}; break;
    case 41: any=campaign_flag(c,77) ? 726 : 727; break;
    case 42: any=728; break;
    case 47: any=736; break;
    case 48: any=739; break;
    case 54:
        options[0]=(RemarkChoice){27,745};
        options[1]=(RemarkChoice){25,745};
        options[2]=(RemarkChoice){26,745};
        break;
    case 55: options[0]=(RemarkChoice){19,746}; break;
    case 56:
        if (campaign_flag(c,74)) any=748;
        else if (campaign_flag(c,43)) any=747;
        break;
    case 57: options[0]=(RemarkChoice){19,749}; break;
    case 58: any=750; break;
    case 60:
        if (campaign_flag(c,74)) any=753;
        else options[0]=(RemarkChoice){30,752};
        break;
    case 62: any=755; break;
    case 63: case 64: case 65:
        any=756+(id-63);
        options[0]=(RemarkChoice){30,any};
        break;
    case 66: any=759; break;
    case 69: any=761; break;
    case 73: any=762; break;
    case 76:
        options[0]=(RemarkChoice){27,767};
        options[1]=(RemarkChoice){19,768};
        any=769+remark_draw(&seed,2);
        break;
    case 86: case 87: case 88: case 89: case 90: case 91: case 92: case 93:
        any=784+(id-86); break;
    /* C+1e0a9, +1e199. Dialogue offsets at +1cd48 are relative to 658. */
    case 77:
        if (!campaign_flag(c,23)) return;
        options[0]=(RemarkChoice){27,771};
        options[1]=(RemarkChoice){0,771};
        any=772;
        break;
    case 80:
        if (!notice_church_key(a)) return;
        any=775;
        break;
    case 95: any=793; break;
    case 97: case 98: any=769+remark_draw(&seed,2); break;
    case 100: case 101: case 102: case 103: any=680+(id-100); break;
    case 105: any=801; break;
    case 106: any=802; break;
    case 107: any=803; break;
    default: return;
    }
    for (unsigned k=0;k<SDL_arraysize(options);++k) {
        RemarkChoice choice=options[k];
        if (!choice.text && any) choice=(RemarkChoice){REMARK_ANY,any};
        if (!choice.text) break;
        bool random=choice.selector==REMARK_ANY;
        unsigned start=random ? remark_draw(&seed,PARTY_CAPACITY) : 0;
        for (unsigned pass=0;pass<=(unsigned)random;++pass)
            for (unsigned n=0;n<PARTY_CAPACITY;++n) {
                unsigned i=(start+n)%PARTY_CAPACITY;
                if (i>=campaign_size(c) || (random && !pass && c->companion[i])) continue;
                if (!remark_eligible(c->party+i,choice.selector)) continue;
                if (!offer_party_notice(a,choice.text,seen)) return;
                a->voice=random && a->profile==PROFILE_ENHANCED ? generic_voice(a) : i;
                a->dialogue.party_portrait=true;
                a->talk.pointer_x=a->talk.pointer_y=-1;
                return;
            }
        if (random) break;
    }
    if (seen) campaign_set_flag(c,seen);
}

/* +21704, after a ground transfer succeeds. Container withdrawal has its
   own route and shares the scroll bit. Never fire on a cursor preview. */
static void pickup_remark(App *a, int item) {
    if (item>=167 && item<=201) party_remark(a,58);
    else switch (item) {
    case 73: party_remark(a,37); break;
    case 158: party_remark(a,54); break;
    case 95: party_remark(a,55); break;
    case 139: party_remark(a,56); break;
    case 16: party_remark(a,57); break;
    case 119: party_remark(a,60); break;
    case 97: case 98: case 99: case 100:
        if (campaign_carries_item(&a->campaign,&a->game,53)) party_remark(a,15);
        break;
    case 116:
        if (campaign_flag(&a->campaign,81)) party_remark(a,47);
        break;
    case 117: party_remark(a,41); break;
    }
}

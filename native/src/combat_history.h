/* Included by main.c. One record per resolved action, with optional arithmetic.
   Nothing here owns game objects, advances a timer or consumes random numbers. */
static void inventory_title(const GameData *,int,bool,char [41]);
static bool logging_combat(const App *a) {
    return a->profile==PROFILE_ENHANCED && !a->journal.disabled;
}

static CombatEvent *record_event(App *a,EventKind kind,const char *format,...) {
    CombatJournal *j=&a->journal;
    if (!logging_combat(a)) return NULL;
    if (!j->events) {
        j->events=calloc(LOG_LIMIT,sizeof *j->events);
        if (!j->events) { j->disabled=true; return NULL; }
        j->origin=a->campaign.combat_tick;
    }
    CombatEvent *e=&j->events[j->total++%LOG_LIMIT];
    *e=(CombatEvent){.tick=a->campaign.combat_tick-j->origin,.kind=kind};
    va_list ap;
    va_start(ap,format);
    vsnprintf(e->line,sizeof e->line,format,ap);
    va_end(ap);
    /* Mark names at capture time. Members can leave before export. */
    for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
        const char *name=a->campaign.party[i].name;
        size_t length=strlen(name);
        if (!length) continue;
        const char *p=e->line;
        while ((p=strstr(p,name))) {
            memset(e->party_name+(p-e->line),i+1,length);
            p+=length;
        }
    }
    for (char *p=e->line;*p;++p) if ((unsigned char)*p<32 || (unsigned char)*p>126) *p=' ';
    return e;
}

static void explain(CombatEvent *e,unsigned row,const char *format,...) {
    if (!e || row>=3) return;
    va_list ap;
    va_start(ap,format);
    vsnprintf(e->detail[row],sizeof e->detail[row],format,ap);
    va_end(ap);
}

static const char *foe_name(App *a,unsigned type) {
    /* Only plain monster definitions are display names. Keep aliases stable
       across prompts, damage reports and exported history. */
    switch (type) {
    case 34: case 70: return "Traveller";
    case 35: return "Brigand";
    case 36: case 66: return "Vistani";
    case 37: return "Innkeeper";
    case 38: return "Woman";
    case 39: case 49: return "Prisoner";
    case 40: return "Fhalken";
    case 41: case 42: return "Priest";
    case 43: return "Ghost";
    case 44: return "Cleric";
    case 45: return "Elven mage";
    case 46: case 47: case 48: case 82: return "Adventurer";
    case 50: return "Burgomaster";
    case 51: return "Captive";
    case 52: case 54: return "Man";
    case 53: return "Elven warrior";
    case 55: return "Afflicted man";
    case 56: return "Old woman";
    case 57: return "Black mirror";
    case 59: case 60: return "Spirit";
    case 61: return "Vladislav";
    case 62: return "Strahd";
    case 63: return "Traveller";
    case 64: return "Mage";
    case 65: return "Paladin";
    case 67: return "Glorianna";
    case 68: return "Anshelm";
    case 69: return "Velika";
    default: if (type>33 && type!=80) return "Stranger";
    }
    const uint8_t *def=campaign_npc(&a->game,type);
    return def && *def ? (const char *)def : "opponent";
}

static void log_impact(CombatEvent *e,int before,int after,int incoming) {
    if (!e || incoming<=0) return;
    if (after<0) after=0;
    int loss=before>after ? before-after : 0;
    size_t n=strlen(e->line);
    snprintf(e->line+n,sizeof e->line-n," for %d damage%s",loss,after ? "." : " - defeated.");
    explain(e,2,"Incoming %d    HP %d to %d    Actual loss %d",incoming,before,after,loss);
}

static const char *damage_faces(char text[40],const DamageDice *d,unsigned count) {
    size_t n=0;
    for (unsigned i=0;i<count && i<sizeof d->values;++i)
        n+=(size_t)snprintf(text+n,40-n,"%s%u",i ? "," : "",d->values[i]);
    strcpy(text+n,count>sizeof d->values ? ",..." : count ? "" : "-");
    return text;
}

static CombatEvent *log_swing(App *a,const CampaignAttack *s,unsigned type) {
    if (!logging_combat(a)) return NULL;
    if (s->status==ATTACK_UNUSABLE) return NULL;
    const CampaignMember *pc=a->campaign.party+s->member;
    if (s->status==ATTACK_RECOVERING) {
        /* One notice per hand deadline. Keep the first timestamp and last delay. */
        CombatJournal *j=&a->journal;
        uint64_t deadline=pc->hand_ready[s->hand];
        unsigned key=1+2*s->member+s->hand;
        CombatEvent *blocked=NULL;
        for (uint64_t k=0;k<j->total && k<LOG_LIMIT;++k) {
            CombatEvent *prior=&j->events[(j->total-1-k)%LOG_LIMIT];
            if (prior->hand_key==key && prior->deadline==deadline) { blocked=prior; break; }
        }
        if (!blocked) {
            blocked=record_event(a,LOG_INFO,"%.16s is still recovering (%s hand).",
                                  pc->name,s->hand ? "left" : "right");
            if (!blocked) return NULL;
            blocked->deadline=deadline;
            blocked->hand_key=key;
            explain(blocked,0,"No attack roll    %.2f s remaining at first attempt",
                    (deadline-a->campaign.combat_tick)*CAMPAIGN_TICK_SECONDS);
        }
        explain(blocked,1,"Attempts %u    %.2f s remaining at last attempt",++blocked->attempts,
                (deadline-a->campaign.combat_tick)*CAMPAIGN_TICK_SECONDS);
        return blocked;
    }
    const CombatMath *m=&s->math;
    char name[41]="bare hand";
    if (s->item>=HAND_CHILL && s->item<=HAND_LICH) strcpy(name,"magic touch");
    else if (s->item>=0) inventory_title(&a->game,s->item,pc->identified&(1u<<(HAND_RIGHT+s->hand)),name);
    CombatEvent *e=record_event(a,s->damage ? LOG_HIT : LOG_INFO,"%.16s %s %.20s / %.23s (%s)%s",
        pc->name,s->damage ? "hits" : "misses",foe_name(a,type),name,s->hand ? "left" : "right",
        m->resisted ? " (resisted)" : s->damage ? "" : ".");
    if (e) { e->target_id=type+1; e->area=a->level; }
    bool unknown=s->item>=0 && !(pc->identified&(1u<<(HAND_RIGHT+s->hand)))
        && campaign_magical_item(&a->game,s->item);
    if (m->automatic) explain(e,0,"#%u  Held target, automatic hit without a d20 roll",s->member+1);
    else if (unknown) explain(e,0,"#%u d20 %d   Base THAC0 %d   Identify weapon for details",
        s->member+1,m->roll,m->thac);
    else explain(e,0,"#%u d20 %d%+d vs %d  Base THAC0 %d Weapon cost%+d STR%+d Load%+d%s = %d minus AC %d",
        s->member+1,m->roll,m->bonus,m->target,m->thac,m->weapon,-m->str_hit,m->load,
        m->slow ? " Slow-4" : "",m->target+m->ac,m->ac);
    if (e && !unknown && m->bonus) {
        size_t used=strlen(e->detail[0]);
        snprintf(e->detail[0]+used,sizeof e->detail[0]-used,"  Die%s%s%s%s",
                 m->accessory ? " gear+3" : "",m->bless ? " Bless+1" : "",
                 m->aid ? " Aid+1" : "",m->prayer ? " Prayer+1" : "");
    }
    char faces[40];
    if (unknown) explain(e,1,"Damage %d   Recovery %.2f s",s->damage,m->recovery*CAMPAIGN_TICK_SECONDS);
    else if (s->damage)
        explain(e,1,"%dd%d [%s] %+d each STR%+d = %d%s   Recovery %.2f s",
            m->dice,m->sides,damage_faces(faces,&m->rolls,m->dice),m->per_die,m->strength,
            m->raw,m->resisted ? " resisted to 1" : "",m->recovery*CAMPAIGN_TICK_SECONDS);
    else explain(e,1,"Recovery %.2f s",m->recovery*CAMPAIGN_TICK_SECONDS);
    return e;
}

static void log_save(App *a,const CampaignMember *pc,const char *what,int roll,int target) {
    CombatEvent *e=record_event(a,LOG_ALERT,"%.16s %s against %s.",pc->name,
                               roll<target ? "fails to save" : "saves",what);
    explain(e,0,"Saving throw    d20 %d    Required %d",roll,target);
}

static void log_incoming(App *a,const CombatMath *m,int before,int reflected,unsigned type,unsigned actor_id) {
    const CampaignMember *pc=a->campaign.party+m->member;
    if (!logging_combat(a)) return;
    /* Contact saves consume rolls before HP is committed, including lethal hits. */
    if (m->hit) {
        if (m->saves[4]) {
            log_save(a,pc,"Strength drain",m->saves[4],m->thresholds[4]);
            if (m->saves[4]<m->thresholds[4]) {
                CombatEvent *drain=record_event(a,LOG_ALERT,"%.16s loses Strength.",pc->name);
                explain(drain,0,"STR %u   Drain %u   Next recovery in %llu ticks",campaign_strength(pc),
                        pc->strength_loss,(unsigned long long)(pc->strength_recovery-a->campaign.combat_tick));
            }
        }
        const char *names[]={"level drain","paralysis","poison","disease"};
        for (int i=0;i<4;++i) if (m->saves[i]) log_save(a,pc,names[i],m->saves[i],m->thresholds[i]);
    }
    /* Do not identify an unseen attacker. Only name a monster the party
       has already targeted on this map within the current exchange. */
    const char *attacker="An enemy";
    if (type<=33 || type==80) {
        CombatJournal *j=&a->journal;
        for (uint64_t k=0;k<j->total && k<LOG_LIMIT;++k) {
            CombatEvent *prior=&j->events[(j->total-1-k)%LOG_LIMIT];
            if (prior->tick+180<a->campaign.combat_tick-j->origin) break;
            if (prior->target_id==type+1 && prior->area==a->level) {
                attacker=foe_name(a,type);
                break;
            }
        }
    }
    CombatEvent *e=record_event(a,m->hit ? LOG_HIT : LOG_INFO,"%.20s %s %.16s%s",
        attacker,
        m->blocked ? "strikes" : m->hit ? "hits" : "misses",pc->name,m->blocked ?
        " / Stoneskin blocks the blow." : m->hit ? "" : ".");
    if (m->blocked) explain(e,0,"d20 %d   Stoneskin intercepted before AC check.   %u left",m->roll,pc->stoneskin);
    else explain(e,0,"#%d d20 %d vs %d   THAC0 %d - AC %d  Blur%+d Slow%+d",
        m->member+1,m->roll,m->target,m->thac,m->ac,m->blur,m->slow);
    if (e && actor_id) {
        size_t used=strlen(e->detail[0]);
        snprintf(e->detail[0]+used,sizeof e->detail[0]-used,"   Area %u actor %u",a->level,actor_id);
    }
    if (m->hit) {
        char faces[40];
        int excess=m->raw-m->absorbed-before;
        explain(e,1,"%dd%d [%s] %+d each = %d   Absorbed %d   Excess %d   Reflected %d",
                m->dice,m->sides,damage_faces(faces,&m->rolls,m->dice),m->per_die,m->raw,
                m->absorbed,excess>0 ? excess : 0,reflected);
        log_impact(e,before,pc->hp,m->raw);
    }
}

static void log_changes(App *a,unsigned i,int hp,unsigned conditions,const char *cause) {
    const CampaignMember *pc=a->campaign.party+i;
    if (pc->hp!=hp) {
        CombatEvent *e=record_event(a,pc->hp<hp ? LOG_HIT : LOG_CURE,"%.16s %s %d HP from %s%s",
            pc->name,pc->hp<hp ? "loses" : "recovers",abs(hp-pc->hp),cause,!pc->hp ? " and falls." : ".");
        explain(e,0,"HP %d to %d",hp,pc->hp);
    }
    if (!pc->hp) return;
    const unsigned masks[]={POISONED,DISEASED,PARALYZED};
    const char *labels[]={"poison","disease","paralysis"};
    for (int k=0;k<3;++k) if ((conditions^pc->conditions)&masks[k]) {
        bool on=(pc->conditions&masks[k])!=0;
        record_event(a,on ? LOG_ALERT : LOG_CURE,"%.16s %s %s.",pc->name,on ? "suffers" : "recovers from",labels[k]);
    }
}

static unsigned timed_effects(const CampaignMember *p) {
    return !!p->haste_until | (!!p->speed_until<<1) | (!!p->slow_poison_until<<2)
        | (!!p->shield_until<<3) | (!!p->blur_until<<4) | (!!p->fire_until<<5)
        | (!!p->giant_until<<6) | (!!p->divine.bless_until<<7) | (!!p->divine.aid_until<<8)
        | (!!p->divine.prayer_until<<9) | (!!p->sense_until[SENSE_ENEMIES]<<10);
}

static void observed_pulses(App *a, double dt) {
    unsigned impacts[PARTY_CAPACITY]={0};
    campaign_advance_combat_observed(&a->campaign,dt,impacts);
    for (unsigned i=0;i<PARTY_CAPACITY;++i)
        if (impacts[i]) portrait_impact(a,i,impacts[i]);
}

static unsigned observed_clock(App *a,double dt,unsigned minutes,bool rest,bool automatic) {
    if (!logging_combat(a)) {
        if (rest) {
            unsigned copies=campaign_end_rest(&a->campaign,minutes,automatic);
            observe_moon(a);
            return copies;
        }
        observed_pulses(a,dt);
        return 0;
    }
    unsigned n=campaign_size(&a->campaign),effects[PARTY_CAPACITY],conditions[PARTY_CAPACITY];
    int hp[PARTY_CAPACITY];
    unsigned loss[PARTY_CAPACITY];
    CampaignMember *p=a->campaign.party;
    for (unsigned i=0;i<n;++i) {
        loss[i]=p[i].strength_loss;
        hp[i]=p[i].hp; effects[i]=timed_effects(p+i); conditions[i]=p[i].conditions;
    }
    unsigned restored=0;
    if (rest) {
        restored=campaign_end_rest(&a->campaign,minutes,automatic);
        observe_moon(a);
    }
    else observed_pulses(a,dt);
    for (unsigned i=0;i<n;++i) {
        if (hp[i]!=p[i].hp || conditions[i]!=p[i].conditions)
            log_changes(a,i,hp[i],conditions[i],rest ? "rest" : p[i].hp>hp[i] ? "regeneration" : (conditions[i]&POISONED) ?
                (conditions[i]&DISEASED ? "illness" : "poison") : "disease");
        if (loss[i]>p[i].strength_loss)
            record_event(a,LOG_INFO,"%.16s recovers %u Strength.",p[i].name,loss[i]-p[i].strength_loss);
        unsigned ended=effects[i]&~timed_effects(p+i);
        if (!ended || !p[i].hp) continue;
        static const char *const names[]={"Haste","Speed","Slow Poison","Shield","Blur","Fire protection",
            "Giant strength","Bless","Aid","Prayer","Enemy detection"};
        for (unsigned k=0;k<sizeof names/sizeof *names;++k)
            if (ended&(1u<<k)) record_event(a,LOG_INFO,"%.16s / %s wears off.",p[i].name,names[k]);
    }
    return restored;
}

static void step_journal_clock(App *a,double dt) {
    observed_clock(a,dt,0,false,false);
}

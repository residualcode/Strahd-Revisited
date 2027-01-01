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

/* Only called when the matching resolver has reported immunity. */
static const char *immunity_reason(const uint8_t *npc,unsigned spell) {
    if (campaign_control_spell(spell)) return " - immune to this spell.";
    if (npc && (npc[0x32]&1)) return " - immune to magic.";
    switch (spell) {
    case SPELL_LIGHTNING: return " - immune to lightning.";
    case SPELL_CONE_COLD: case SPELL_ICE_STORM: case SPELL_ICE_KNIFE:
    case SPELL_FREEZING_SPHERE: return " - immune to cold.";
    default: return " - immune to fire.";
    }
}

static void log_impact(CombatEvent *e,int before,int after,int incoming) {
    if (!e || incoming<=0) return;
    if (after<0 || e->renewed) after=0;
    int loss=before>after ? before-after : 0;
    size_t n=strlen(e->line);
    if (e->protected_target && !loss) snprintf(e->line+n,sizeof e->line-n," - cannot be wounded.");
    else if (e->protected_target) snprintf(e->line+n,sizeof e->line-n," - limited to %d damage.",loss);
    else if (!loss) snprintf(e->line+n,sizeof e->line-n," - no damage.");
    else snprintf(e->line+n,sizeof e->line-n," for %d damage%s",loss,after ? "." : " - defeated.");
    if (e->target_id) {
        size_t used=strlen(e->detail[2]);
        snprintf(e->detail[2]+used,sizeof e->detail[2]-used,"  Actual loss %d",loss);
        return;
    }
    if (*e->detail[2]) {
        size_t used=strlen(e->detail[2]);
        snprintf(e->detail[2]+used,sizeof e->detail[2]-used,"   HP %d to %d   Actual loss %d",before,after,loss);
    } else explain(e,2,"Incoming %d    HP %d to %d    Actual loss %d",incoming,before,after,loss);
}

static const char *damage_faces(char text[40],const DamageDice *d,unsigned count) {
    size_t n=0;
    for (unsigned i=0;i<count && i<sizeof d->values;++i)
        n+=(size_t)snprintf(text+n,40-n,"%s%u",i ? "," : "",d->values[i]);
    strcpy(text+n,count>sizeof d->values ? ",..." : count ? "" : "-");
    return text;
}

/* Signed terms belong to different sides of the comparison. Omit
   empty terms without losing an AC, roll, threshold or result of zero. */
static void term(char *line,size_t cap,const char *label,int value) {
    size_t n=strlen(line);
    if (value && n<cap) snprintf(line+n,cap-n," %s%+d",label,value);
}

static void log_dice(CombatEvent *e,const char *source,unsigned dice,unsigned sides,
                     int each,int bonus,int total,int multiplier) {
    if (!e) return;
    char terms[52]="";
    term(terms,sizeof terms,"each ",each);
    term(terms,sizeof terms,"bonus ",bonus);
    explain(e,0,"%s%ud%u%s = %d",source,dice,sides,terms,total);
    if (multiplier>1) {
        size_t n=strlen(e->detail[0]);
        snprintf(e->detail[0]+n,sizeof e->detail[0]-n,"   Multiplier %d",multiplier);
    }
}

/* Freeze only the rows whose meaning changes. Everything else, including
   HP loss appended later by log_impact, is shared by both views. */
static const char *history_row(const CombatEvent *e,int row,bool ascending) {
    return ascending && row<2 && *e->ascending[row] ? e->ascending[row] : e->detail[row];
}

static void attack_result(char out[32],bool hit,int checked_die,int target) {
    const char *result=hit ? "HIT" : "MISS";
    if (checked_die==1 || checked_die>=20) snprintf(out,32,"%s (auto %d)",result,checked_die);
    else if (!hit && target>checked_die) snprintf(out,32,"MISS by %d",target-checked_die);
    else strcpy(out,result);
}

static void ascending_swing(CombatEvent *e,const CampaignAttack *s,bool unknown) {
    const CombatMath *m=&s->math;
    if (unknown) {
        snprintf(e->ascending[1],sizeof e->ascending[1],"Base attack %+d   Identify weapon for details",base_attack(m->thac));
        return;
    }
    char terms[80]="",result[32];
    if (m->focus) term(terms,sizeof terms,m->focus==FOCUS_FIGHTER ? "Fighter " : "Ranger ",1);
    term(terms,sizeof terms,"STR ",m->str_hit);
    term(terms,sizeof terms,"magic ",-m->weapon);
    term(terms,sizeof terms,"load ",-m->load);
    term(terms,sizeof terms,"slow ",-m->slow);
    term(terms,sizeof terms,"gear ",m->accessory);
    term(terms,sizeof terms,"Bless ",m->bless);
    term(terms,sizeof terms,"Aid ",m->aid);
    term(terms,sizeof terms,"Prayer ",m->prayer);
    int total=attack_total(m->roll,m->bonus,m->target,m->ac);
    snprintf(e->ascending[0],sizeof e->ascending[0],"#%u  Attack %d  base %+d%s = %d",
             s->member+1,m->roll,base_attack(m->thac),terms,total);
    attack_result(result,s->status==ATTACK_HIT,m->roll+m->bonus,m->target);
    snprintf(e->ascending[1],sizeof e->ascending[1],"Defence AC %d    %s    Recovery %.2f s",
             ascending_ac(m->ac),result,m->recovery*CAMPAIGN_TICK_SECONDS);
}

static void ascending_incoming(CombatEvent *e,const CombatMath *m,unsigned area,unsigned actor) {
    char terms[32]="",result[32],source[40]="";
    term(terms,sizeof terms,"Blur ",-m->blur);
    term(terms,sizeof terms,"Slow ",-m->slow);
    if (actor) snprintf(source,sizeof source,"   Area %u actor %u",area,actor);
    attack_result(result,m->hit,m->roll,m->target);
    snprintf(e->ascending[0],sizeof e->ascending[0],"Attack %d %+d%s = %d   #%d AC %d   %s%s",
             m->roll,base_attack(m->thac),terms,attack_total(m->roll,0,m->target,m->ac),
             m->member+1,ascending_ac(m->ac),result,source);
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
    if (pc->form) strcpy(name,shape_name(pc->form));
    if (s->item>=HAND_CHILL && s->item<=HAND_LICH) strcpy(name,"magic touch");
    else if (s->item>=0) inventory_title(&a->game,s->item,pc->identified&(1u<<(HAND_RIGHT+s->hand)),name);
    bool known=pc->identified&(1u<<(HAND_RIGHT+s->hand));
    if (s->item>=0 && known && m->weapon) {
        size_t used=strlen(name);
        snprintf(name+used,sizeof name-used," +%d",abs(m->weapon));
    }
    CombatEvent *e=record_event(a,s->status==ATTACK_HIT ? LOG_HIT : LOG_INFO,"%.16s %s %.20s / %.23s (%s)%s",
        pc->name,s->status==ATTACK_HIT ? "hits" : "misses",foe_name(a,type),name,s->hand ? "left" : "right",
        m->resisted ? " (weapon resisted)" : s->damage ? "" : ".");
    if (e) { e->target_id=type+1; e->area=a->level; }
    bool unknown=s->item>=0 && !(pc->identified&(1u<<(HAND_RIGHT+s->hand)))
        && campaign_magical_item(&a->game,s->item);
    if (!e) return NULL;
    char terms[72]="";
    if (m->automatic) explain(e,0,"#%u  Held target, automatic hit without a d20 roll",s->member+1);
    else {
        ascending_swing(e,s,unknown);
        term(terms,sizeof terms,"gear ",m->accessory);
        term(terms,sizeof terms,"Bless ",m->bless);
        term(terms,sizeof terms,"Aid ",m->aid);
        term(terms,sizeof terms,"Prayer ",m->prayer);
        explain(e,0,"#%u d20 %d%s",s->member+1,m->roll,terms);
        if (m->bonus) {
            size_t n=strlen(e->detail[0]);
            snprintf(e->detail[0]+n,sizeof e->detail[0]-n," = %d",m->roll+m->bonus);
        }
        if (unknown) explain(e,1,"Base THAC0 %d   Identify weapon for details",m->thac);
        else {
            terms[0]=0;
            term(terms,sizeof terms,m->weapon<0 ? "magic " : "enchantment ",m->weapon);
            if (m->focus) term(terms,sizeof terms,m->focus==FOCUS_FIGHTER ? "Fighter " : "Ranger ",-1);
            term(terms,sizeof terms,"STR ",-m->str_hit);
            term(terms,sizeof terms,"load ",m->load);
            term(terms,sizeof terms,"slow ",m->slow);
            explain(e,1,"Required %d   THAC0 %d   Modifiers%s",m->target,m->thac,terms);
        }
    }
    if (s->damage && !unknown) {
        char faces[40];
        terms[0]=0;
        term(terms,sizeof terms,"each ",m->per_die);
        term(terms,sizeof terms,s->item==HAND_FLAME ? "spell " : "STR ",m->strength);
        term(terms,sizeof terms,"magic ",m->magic_damage);
        if (s->item==HAND_HARM)
            explain(e,2,"Harm roll %d   Resolved damage %d",m->raw,s->damage);
        else explain(e,2,"%dd%d [%s]%s = %d%s",m->dice,m->sides,
                damage_faces(faces,&m->rolls,m->dice),terms,m->raw,m->resisted ? " resisted to 1" : "");
    }
    size_t n=strlen(e->detail[0]);
    snprintf(e->detail[0]+n,sizeof e->detail[0]-n,"   Recovery %.2f s",m->recovery*CAMPAIGN_TICK_SECONDS);
    return e;
}

static const char *save_class(unsigned cls) {
    static const char *classes[]={"Fighter","Paladin","Ranger","Cleric","Mage","Thief"};
    if (cls==DRUID_ID) return "Druid";
    if (cls==BARD_ID) return "Bard";
    return cls<SDL_arraysize(classes) ? classes[cls] : "Class";
}

static void explain_save(CombatEvent *e,CampaignSave kind,SaveChoice choice,int roll,int target) {
    if (!e) return;
    const char *family=kind==SAVE_STATUS ? "Status" : "Projectile";
    const char *result=roll>=target ? "Passed" : "Failed";
    if (!choice.base) {
        explain(e,0,"%s save   d20 %d   Required %d   %s",family,roll,target,result);
        return;
    }
    explain(e,0,"%s save  d20 %d  Required %d  %s  %s %u (%u%s%s)",
            family,roll,target,result,save_class(choice.cls),choice.level,choice.base,
            choice.prayer ? " Prayer -1" : "",choice.poison_guard ? " Paladin -1" :
            choice.cls==DRUID_ID && kind==SAVE_PROJECTILE && target<choice.base-choice.prayer ? " Nature -2" :
            target<choice.base-choice.prayer ? " Verse -1" :
            target>choice.base-choice.prayer ? " Protection +2" : "");
}

static CombatEvent *log_save(App *a,const CampaignMember *pc,const char *what,int roll,int target,
                             CampaignSave kind,SaveChoice choice) {
    CombatEvent *e=record_event(a,LOG_ALERT,"%.16s %s against %s.",pc->name,
                               roll<target ? "fails to save" : "saves",what);
    explain_save(e,kind,choice,roll,target);
    return e;
}

/* The lethal case retains its level-one save record. Report death
   explicitly instead of inventing an XP or maximum HP loss. */
static const char *drained_class(const CampaignMember *pc,unsigned slot) {
    return save_class(pc->classes[slot]);
}

static void drain_notice(App *a,const CombatMath *m,unsigned type) {
    const CampaignMember *pc=a->campaign.party+m->member;
    unsigned slot=m->drain_slot;
    char message[96];
    if (pc->drained_fatal)
        snprintf(message,sizeof message,"LEVEL DRAIN! %.16s DIES FROM %.16s",pc->name,foe_name(a,type));
    else
        snprintf(message,sizeof message,"LEVEL DRAIN! %.16s %s %u TO %u",pc->name,
                 drained_class(pc,slot),m->old_level,pc->levels[slot]);
    say(a,message);
    a->message_time=5;
}

static void log_drain(App *a,const CampaignMember *pc,const CombatMath *m,unsigned type) {
    unsigned slot=m->drain_slot;
    CombatEvent *e;
    if (!m->old_level) {
        e=record_event(a,LOG_INFO,"%.16s resists level drain from %.20s.",pc->name,foe_name(a,type));
    } else if (pc->drained_fatal) {
        e=record_event(a,LOG_ALERT,"%.20s drains %.16s fatally at %s level %u.",
                       foe_name(a,type),pc->name,drained_class(pc,slot),m->old_level);
    } else {
        unsigned xp=pc->experience[slot];
        e=record_event(a,LOG_ALERT,"%.20s drains %.16s permanently. %s level %u to %u.",
                       foe_name(a,type),pc->name,drained_class(pc,slot),m->old_level,pc->levels[slot]);
        explain(e,1,"XP %u to %u   %s %u",m->old_xp,xp,xp>m->old_xp ? "Gained" : "Lost",
                xp>m->old_xp ? xp-m->old_xp : m->old_xp-xp);
        explain(e,2,"Maximum HP %d to %d   Lost %d",m->old_max_hp,pc->max_hp,m->old_max_hp-pc->max_hp);
    }
    explain_save(e,SAVE_STATUS,m->choices[0],m->saves[0],m->thresholds[0]);
}

static void log_incoming(App *a,const CombatMath *m,int before,int reflected,unsigned type,unsigned actor_id) {
    const CampaignMember *pc=a->campaign.party+m->member;
    if (!logging_combat(a)) return;
    /* Contact saves consume rolls before HP is committed, including lethal hits. */
    if (m->hit) {
        if (m->plane_block || m->plane_discharge || reflected) {
            const char *state=m->plane_discharge ? "discharged" : pc->negative_plane ? "still active" : "ended";
            CombatEvent *ward=record_event(a,LOG_MAGIC,"%.16s / %s. Ward %s.",pc->name,
                m->plane_block ? "Level drain blocked" : "Negative Plane Protection",state);
            if (reflected) explain(ward,0,"One positive-energy return. Rolled %d on 2d6.",reflected);
        }
        if (m->saves[4]) {
            log_save(a,pc,"Strength drain",m->saves[4],m->thresholds[4],SAVE_STATUS,m->choices[4]);
            if (m->saves[4]<m->thresholds[4]) {
                CombatEvent *drain=record_event(a,LOG_ALERT,"%.16s temporarily loses Strength.",pc->name);
                explain(drain,0,"STR %u   Drain %u   Next recovery in %llu ticks",campaign_strength(pc),
                        pc->strength_loss,(unsigned long long)(pc->strength_recovery-a->campaign.combat_tick));
            }
        }
        if (m->saves[0]) log_drain(a,pc,m,type);
        const char *names[]={NULL,"paralysis","poison","disease"};
        for (int i=1;i<4;++i) if (m->saves[i]) log_save(a,pc,names[i],m->saves[i],m->thresholds[i],SAVE_STATUS,m->choices[i]);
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
    else {
        explain(e,0,"#%d d20 %d   Required %d   Defender AC %d",
                m->member+1,m->roll,m->target,m->ac);
        if (e) {
            ascending_incoming(e,m,a->level,actor_id);
            term(e->detail[0],sizeof e->detail[0],"Blur ",m->blur);
            term(e->detail[0],sizeof e->detail[0],"Slow ",m->slow);
        }
    }
    if (e && actor_id) {
        size_t used=strlen(e->detail[0]);
        snprintf(e->detail[0]+used,sizeof e->detail[0]-used,"   Area %u actor %u",a->level,actor_id);
    }
    if (m->hit) {
        char faces[40];
        /* The drain clips current HP before the contact wound. Do not
           attribute the reduction of the ceiling to weapon damage. */
        if (m->old_level && before>pc->max_hp) before=pc->max_hp;
        if (m->old_level && pc->drained_fatal) {
            explain(e,1,"Lethal level drain before contact damage");
            size_t n=strlen(e->line);
            snprintf(e->line+n,sizeof e->line-n," - fatal drain.");
            return;
        }
        if (m->contact_protected) {
            explain(e,1,"Contact protection prevented %d damage   Reflected %d",m->raw,reflected);
            log_impact(e,before,pc->hp,0);
            return;
        }
        int excess=m->raw-m->absorbed-before;
        char terms[24]="";
        term(terms,sizeof terms,"each ",m->per_die);
        explain(e,1,"%dd%d [%s]%s = %d   Absorbed %d   Excess %d   Reflected %d",
                m->dice,m->sides,damage_faces(faces,&m->rolls,m->dice),terms,m->raw,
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
        | (!!p->divine.prayer_until<<9) | (!!p->sense_until[SENSE_ENEMIES]<<10) | (!!p->plane_until<<11);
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
            "Giant strength","Bless","Aid","Prayer","Enemy detection","Negative Plane Protection"};
        for (unsigned k=0;k<sizeof names/sizeof *names;++k)
            if (ended&(1u<<k)) record_event(a,LOG_INFO,"%.16s / %s wears off.",p[i].name,names[k]);
    }
    return restored;
}

static void step_journal_clock(App *a,double dt) {
    observed_clock(a,dt,0,false,false);
}

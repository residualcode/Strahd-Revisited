/* Player sources only. C+8a80 launches, C+22e90 advances. A selection
   determines the ray, never a guaranteed victim. No placement pointers
   survive an update. Save and camp use the same guard as thrown gear. */
static bool can_launch_spell(const App *a,const GdPlacement *p) {
    return a->bolt_count+a->trap.count<AREA_TRAP_LIMIT &&
        (p->type_id<34 || p->type_id==80) && campaign_npc(&a->game,p->type_id) &&
        line_to_entity(a,p->x_fixed/65536.,p->y_fixed/65536.,0x7fff,false);
}

static void spell_contact(App *a,const SpellFlight *b,unsigned i,bool opening) {
    unsigned type=a->map.placements[i].type_id;
    SpellResult result;
    campaign_missile_impact(&a->campaign,&a->game,b->spell,b->level,type,&result);
    char label[45],faces[40],message[96];
    spell_name(a,b->spell,label,sizeof label);
    CombatEvent *event=record_event(a,LOG_MAGIC,"#%u %s%.23s hits %.20s%s",b->caster+1,
                                    b->wand ? "uses a wand, " : "",label,
                                    foe_name(a,type),result.immune ? " (resisted)" : "");
    if (event) { event->target_id=type+1; event->area=a->level; }
    if (a->profile==PROFILE_ENHANCED) a->spell_fx=(SpellFx){b->spell,i,0,.52,result.immune};
    if (result.immune) {
        explain(event,0,"No effect on the target.");
        say_npc(a,type,"IS IMMUNE");
        return;
    }
    explain(event,0,"%dd%d (%+d each)    Roll %d    Multiplier %d",result.dice,result.sides,
            result.per_die,result.rolled,result.multiplier);
    explain(event,1,"Dice [%s]",damage_faces(faces,&result.rolls,result.dice));
    NpcActor *actor=opening ? NULL : active_npcs(a)->actors+i;
    int hp=opening ? a->campaign.assassin_hp : actor->hp;
    bool alive=true;
    if (opening) damage_opening(a,result.amount);
    else alive=damage_npc(a,NULL,i,result.amount);
    log_impact(event,hp,opening ? a->campaign.assassin_hp : actor->hp,result.amount);
    if (!alive || a->dialogue.stage!=DIALOGUE_CLOSED || (opening && !a->campaign.assassin_hp)) return;
    snprintf(message,sizeof message,"%s HITS FOR %d",b->wand ? "WAND" : label,result.amount);
    say(a,message);
}

/* C+2d5d0 broad contact, C+8cf4 exact inclusive hit box. */
static bool advance_spell_flight(App *a,SpellFlight *b) {
    b->x+=b->vx;
    b->y+=b->vy;
    const double r=0x5800/65536.;
    for (int c=0;c<4;++c)
        if (blocked(a,(int)floor(b->x+((c&1)?r:-r)),(int)floor(b->y+((c&2)?r:-r)))) {
            record_event(a,LOG_MAGIC,"Spell stopped by terrain");
            return false;
        }
    bool opening=opening_encounter(a),contact=false;
    const NpcArea *area=opening ? NULL : active_npcs(a);
    unsigned first=opening ? a->campaign.assassin : 0;
    unsigned end=opening ? first+1 : area ? area->count : 0;
    for (unsigned i=first;i<end;++i) {
        const NpcActor *actor=opening ? &a->opening_pose : area->actors+i;
        const GdPlacement *p=&a->map.placements[i];
        if (p->hidden || !p->in_bounds || !actor->def.supported ||
            (!opening && !npc_present(actor,a->level,p->type_id,area->entry_hour))) continue;
        double dx=fabs(b->x*65536-actor->x_fixed),dy=fabs(b->y*65536-actor->y_fixed);
        double radius=actor->def.radius;
        if (dx>radius+1000 || dy>radius+1000) continue;
        contact=true;
        if (dx>radius || dy>radius || (opening ? a->campaign.assassin_hp<=0 : !live_npc_target(a,i))) continue;
        spell_contact(a,b,i,opening);
        if (a->dialogue.stage!=DIALOGUE_CLOSED) break;
    }
    return !contact;
}

static void step_spell_flights(App *a) {
    unsigned kept=0;
    for (unsigned i=0;i<a->bolt_count;++i) {
        SpellFlight shot=a->bolts[i];
        if (advance_spell_flight(a,&shot)) a->bolts[kept++]=shot;
        if (!a->bolt_count) return; /* A script replaced the map. */
    }
    a->bolt_count=kept;
}

static void launch_spell(App *a,const GdPlacement *p,unsigned spell,bool wand) {
    CampaignMember *pc=a->campaign.party+a->spell_member;
    unsigned level=1;
    for (int j=0;j<PARTY_CLASSES;++j)
        if (pc->classes[j]==4 && pc->levels[j]) level=pc->levels[j];
    double dx=p->x_fixed/65536.-a->x,dy=p->y_fixed/65536.-a->y;
    double angle=dx || dy ? atan2(dy,dx) : a->yaw;
    double speed=a->classic_travel.discrete ? 65536/fmax(fabs(cos(angle)),fabs(sin(angle))) : 45054;
    SpellFlight shot={a->x,a->y,round(speed*cos(angle))/65536.,round(speed*sin(angle))/65536.,
                      spell,level,a->spell_member,wand};
    char label[45];
    spell_name(a,spell,label,sizeof label);
    CombatEvent *event=record_event(a,LOG_MAGIC,"%.16s %s %.28s",pc->name,
                                    wand ? "launches by wand" : "casts",label);
    if (wand) explain(event,1,"Charge spent    Recovery 1 s");
    spell_attack_sound(a,spell);
    /* C+8be2..8c02 advances without party contact until clear of
       the inclusive C+2c9dc box. Point-blank impacts are immediate. */
    do {
        if (!advance_spell_flight(a,&shot)) return;
    } while (fabs(shot.x-a->x)<=0x8fa0/65536. && fabs(shot.y-a->y)<=0x8fa0/65536.);
    a->bolts[a->bolt_count++]=shot;
}

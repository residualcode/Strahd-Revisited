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
                                    foe_name(a,type),result.immune ? immunity_reason(campaign_npc(&a->game,type),b->spell) : "");
    if (event) { event->target_id=type+1; event->area=a->level; }
    if (a->profile==PROFILE_ENHANCED) a->spell_fx=(SpellFx){b->spell,i,0,.52,result.immune};
    if (result.immune) {
        explain(event,0,"Immunity checked before damage. No dice rolled.");
        say_npc(a,type,"IS IMMUNE");
        return;
    }
    log_dice(event,"",result.dice,result.sides,result.per_die,0,result.rolled,result.multiplier);
    explain(event,1,"Dice [%s]",damage_faces(faces,&result.rolls,result.dice));
    NpcActor *actor=opening ? NULL : active_npcs(a)->actors+i;
    int hp=opening ? a->campaign.assassin_hp : actor->hp;
    bool alive=true;
    if (opening) damage_opening(a,result.amount);
    else alive=wound_npc(a,NULL,i,result.amount,false,event);
    if (!opening && alive) hunt_hit(a,i,b->origin_x,b->origin_y);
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
            light_pulse(a,b->spell,b->x-b->vx,b->y-b->vy,.85f);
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
    if (contact) light_pulse(a,b->spell,b->x,b->y,1);
    return !contact;
}

/* +1bffe..1c0a7. INIT row 8 has three phases. The last update
   checks contact before removal. Kind 8 skips the elemental switch
   (+8e43) and uses the unscaled D+66e8 roll, including for the party. */
static bool step_oil(App *a,SpellFlight *b) {
    if (!b->oil_phase) {
        const uint8_t *dice=a->game.original.missile_dice[8];
        Campaign *c=&a->campaign;
        if (trap_overlaps_party(a,b->x,b->y)) {
            for (unsigned i=0;i<campaign_size(c);++i) {
                CampaignMember *pc=c->party+i;
                if (pc->hp<=0 || (pc->conditions&0xf240) || pc->haunted || c->companion[i]==9) continue;
                int damage=campaign_roll(c,dice[0],dice[1],dice[2],0);
                SaveChoice choice;
                unsigned target=campaign_save_choice(&a->game,pc,SAVE_PROJECTILE,&choice);
                unsigned roll=campaign_roll(c,1,20,0,0);
                CombatEvent *save=log_save(a,pc,"burning oil",roll,target,SAVE_PROJECTILE,choice);
                int raw=damage;
                if (roll>=target) damage/=2;
                explain(save,1,"Oil damage %d   After save %d",raw,damage);
                if (damage && !(a->developer && a->god)) {
                    int hp=pc->hp;
                    campaign_hurt_member(pc,damage);
                    portrait_impact(a,i,damage);
                    log_changes(a,i,hp,pc->conditions,"burning oil");
                    if (terminal_hit(a)) return false;
                }
            }
        }
        bool opening=opening_encounter(a);
        NpcArea *area=active_npcs(a);
        unsigned first=opening ? c->assassin : 0;
        unsigned end=opening ? first+1 : area ? area->count : 0;
        for (unsigned i=first;i<end;++i) {
            if (opening ? c->assassin_hp<=0 : !live_npc_target(a,i)) continue;
            const GdPlacement *p=&a->map.placements[i];
            const uint8_t *npc=campaign_npc(&a->game,p->type_id);
            if (!npc || (p->type_id>=34 && p->type_id!=80)) continue;
            double radius=npc[0x16]+256*npc[0x17];
            if (fabs(b->x*65536-p->x_fixed)>radius || fabs(b->y*65536-p->y_fixed)>radius) continue;
            int damage=campaign_roll(c,dice[0],dice[1],dice[2],0);
            CombatEvent *e=record_event(a,LOG_HIT,"Burning oil hits %.20s for %d",foe_name(a,p->type_id),damage);
            if (opening) damage_opening(a,damage);
            else if (wound_npc(a,NULL,i,damage,false,e)) hunt_hit(a,i,b->origin_x,b->origin_y);
            if (!a->bolt_count || a->defeated || a->dialogue.stage!=DIALOGUE_CLOSED) break;
        }
    }
    b->oil_phase=(b->oil_phase+1)%3;
    return --b->oil_ticks!=0;
}

static void step_spell_flights(App *a) {
    unsigned kept=0;
    for (unsigned i=0;i<a->bolt_count;++i) {
        SpellFlight shot=a->bolts[i];
        if (shot.oil_ticks ? step_oil(a,&shot) : advance_spell_flight(a,&shot)) a->bolts[kept++]=shot;
        if (a->defeated) return;
        if (!a->bolt_count) return; /* A script replaced the map. */
    }
    a->bolt_count=kept;
}

static void launch_spell(App *a,const GdPlacement *p,unsigned spell,bool wand) {
    CampaignMember *pc=a->campaign.party+a->spell_member;
    unsigned level=bard(pc) && !wand ? (pc->levels[0]+1)/2 : 1;
    for (int j=0;j<PARTY_CLASSES;++j)
        if (pc->classes[j]==4 && pc->levels[j]) level=pc->levels[j];
    double dx=p->x_fixed/65536.-a->x,dy=p->y_fixed/65536.-a->y;
    double angle=dx || dy ? atan2(dy,dx) : a->yaw;
    double speed=a->classic_travel.discrete ? 65536/fmax(fabs(cos(angle)),fabs(sin(angle))) : 45054;
    SpellFlight shot={a->x,a->y,round(speed*cos(angle))/65536.,round(speed*sin(angle))/65536.,
                      spell,level,a->spell_member,wand,0,0,a->x,a->y};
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

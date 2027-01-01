/* Explicit hand attacks only. Automatic melee keeps its old selection order. */
/* An empty equipped quiver can feed from the archer's own pack. The
   ordinary inventory is the source of truth for these spare arrows. */
static unsigned pack_arrow(CampaignMember *pc,const GameData *game,bool *known) {
    for (unsigned slot=0;slot<PACK_SLOTS;++slot) {
        unsigned id=(unsigned)pc->inventory[slot];
        const uint8_t *item=campaign_item(game,id);
        if (item && item[0x2f]==15) {
            *known=(pc->identified&(1u<<slot))!=0;
            campaign_set_item(pc, slot, -1, false);
            return id;
        }
    }
    return 0;
}

static unsigned take_arrow(Campaign *party,const GameData *game,CampaignMember *pc,bool *known) {
    unsigned id=(unsigned)pc->inventory[BELT_CONTAINER];
    const uint8_t *belt=campaign_item(game,id);
    if (!belt || !campaign_belt_container(id)) return 0;
    unsigned group=belt[0x31];
    int index=campaign_container_index(game,(int)id);
    if (index<0) return 0;
    for (unsigned i=0;i<campaign_container_slots(game,index);++i) {
        int type=campaign_container_item(party,game,index,i);
        if (type<0) continue;
        const uint8_t *item=campaign_item(game,(unsigned)type);
        if (!item || item[0x2f]!=15) return 0;
        *known=campaign_container_known(party,index,i);
        if (party->stored[group][i] || ((unsigned)index<CAMP_CONTAINERS && party->camp_contents_available))
            campaign_clear_container_slot(party,index,i);
        else {
            /* Preserve the legacy prefix count, including any earlier withdrawals. */
            party->quiver_spent[group]=i+1;
            party->container_taken[group]&=~((1u<<(i+1))-1);
        }
        return (unsigned)type;
    }
    return pack_arrow(pc,game,known);
}

static inline unsigned arrow_from_belt(Campaign *party,const GameData *game,CampaignMember *pc) {
    bool known=false;
    return take_arrow(party,game,pc,&known);
}

/* CODE.2 +254d4 searches the opposite hand only. Defer removal until
   the complete shot, including a seeking bearing, has been validated. */
static bool load_sling(App *a,Flight *shot,CampaignMember *pc,unsigned slot) {
    unsigned other=slot==HAND_RIGHT ? HAND_LEFT : HAND_RIGHT;
    int id=pc->inventory[other];
    int pouch=campaign_container_index(&a->game,id);
    unsigned pocket=0;
    if (pouch>=0) {
        const uint8_t *belt=campaign_item(&a->game,id);
        if (a->game.original.container_kind[belt[49]]!=3) return false;
        id=-1;
        for (;pocket<campaign_container_slots(&a->game,pouch);++pocket) {
            id=campaign_container_item(&a->campaign,&a->game,pouch,pocket);
            if (id>=0) break;
        }
    }
    const uint8_t *ammo=campaign_item(&a->game,(unsigned)id);
    if (!ammo || ammo[47]!=13) return false;
    if (pc->inventory[slot]==91) {
        /* +255cf searches the projected actors. Only ordinary visible
           opponents qualify. Do not bend the shot through a wall. */
        bool found=false,opening=opening_encounter(a);
        NpcArea *area=active_npcs(a);
        double best=0x7fff;
        for (unsigned i=0;i<a->map.placement_count;++i) {
            const GdPlacement *p=&a->map.placements[i];
            if (p->kind!=GD_PLACEMENT_NPC || p->hidden || p->type_id>=34 ||
                (opening ? (i!=a->campaign.assassin || a->campaign.assassin_hp<=0)
                         : (!area || i>=area->count || !live_npc_target(a,i)))) continue;
            double x=p->x_fixed/65536.,y=p->y_fixed/65536.;
            if (!line_to_entity(a,x,y,best,true)) continue;
            best=hypot(x-a->x,y-a->y);
            shot->dx=(x-a->x)/best;
            shot->dy=(y-a->y)/best;
            found=true;
        }
        if (!found) { say(a,"NO VISIBLE TARGET"); return false; }
    }
    shot->ammo_known=pouch>=0 ? campaign_container_known(&a->campaign,pouch,pocket)
        : (pc->identified&(1u<<other))!=0;
    if (pouch>=0) campaign_clear_container_slot(&a->campaign,pouch,pocket);
    else campaign_set_item(pc,other,-1,false);
    shot->type=(unsigned)id;
    shot->remaining=0x7fff;
    return true;
}

static bool launch_item(App *a,int selected) {
    Campaign *party=&a->campaign;
    if (selected<0 || (unsigned)selected>=campaign_size(party)*PARTY_HANDS) return false;
    unsigned member=(unsigned)selected/PARTY_HANDS, hand=(unsigned)selected%PARTY_HANDS;
    CampaignMember *pc=&party->party[member];
    if (pc->form) return false;
    unsigned slot=HAND_RIGHT+hand,type=(unsigned)pc->inventory[slot];
    bool sling=type==49 || type==91;
    if (!campaign_projectile(pc->inventory[slot])) return false;
    if (!campaign_can_act(pc) || !(campaign_hand_mask(&a->game,pc)&(1u<<hand))) {
        say(a,"CANNOT USE THIS HAND"); return true;
    }
    if (a->shot.type || pc->hand_ready[hand]>party->combat_tick) {
        say(a,"NOT READY"); return true;
    }
    const uint8_t *item=campaign_item(&a->game,type);
    if (!item) return true;
    Flight shot={.member=member,.hand=hand,.launcher=type,.launcher_known=(pc->identified&(1u<<slot))!=0,.x=a->x,.y=a->y,.dx=cos(a->yaw),.dy=sin(a->yaw),.drop=UINT_MAX,
                 .origin_x=a->x,.origin_y=a->y,.step=a->classic_travel.discrete ? 1 : 0xaffe/65536.};
    if (sling) {
        say(a,"HOLD STONES OR A SLING POUCH IN THE OTHER HAND");
        /* +26ae3 charges recovery even if the ammunition search fails. */
        pc->hand_ready[hand]=party->combat_tick+9*((item[0x35]>>2)&15);
        if (!load_sling(a,&shot,pc,slot)) return true;
        world_sound(a,8,1,1);
    } else if (type==48) {
        shot.type=take_arrow(party,&a->game,pc,&shot.ammo_known);
        if (!shot.type) { say(a,"NO ARROWS IN BELT QUIVER"); return true; }
        pc->hand_ready[hand]=party->combat_tick+9*((item[0x35]>>2)&15);
        shot.remaining=0x7fff;
        world_sound(a,8,1,1);
    } else {
        /* Reserve a recoverable ground record before removing the item.
           Leaving the area in flight keeps the drop on its source map. */
        shot.drop=spawn_campaign_drop(a,type,(pc->identified>>slot)&1,a->x,a->y);
        if (shot.drop==UINT_MAX) return true;
        for (unsigned i=0;i<a->map.placement_count;++i) {
            GdPlacement *p=&a->map.placements[i];
            if (p->player_drop && p->record_offset==UINT_MAX-shot.drop) p->hidden=true;
        }
        campaign_set_item(pc,slot,-1,false);
        /* C+25cac replaces a thrown item from the first matching
           pack slot, carrying the spare's own identification bit. */
        for (unsigned k=0;k<PACK_SLOTS;++k) if ((unsigned)pc->inventory[k]==type) {
            campaign_set_item(pc,slot,(int)type,(pc->identified>>k)&1);
            campaign_set_item(pc,k,-1,false);
            break;
        }
        pc->hand_ready[hand]=party->combat_tick+18;
        shot.ammo_known=shot.launcher_known;
        shot.type=type;
        /* +23c62 bypasses the Strength range for loose ammunition. */
        shot.remaining=campaign_loose_throw((int)type) && (item[0x2f]==13 || item[0x2f]==15) ? 0x7fff :
            ((30-10*(item[0x30]/10))/2*campaign_strength(pc)+9)/18;
        if (campaign_loose_throw((int)type)) world_sound(a,1,1,3);
    }
    campaign_reveal(party);
    pc->divine.hidden_until=0;
    pc->verse_until=0;
    a->shot=shot;
    say(a,sling ? "SLING FIRED" : type==48 ? "ARROW FIRED" : "THROWN");
    return true;
}

static void land_item(App *a) {
    Flight shot=a->shot;
    a->shot=(Flight){0};
    if (shot.drop>=a->dropped_count) return;
    GdPlacement *p=&a->dropped_items[shot.drop].placement;
    if (walkable(a,shot.x,shot.y)) {
        p->x_fixed=(uint32_t)(shot.x*65536);
        p->y_fixed=(uint32_t)(shot.y*65536);
    }
    for (unsigned i=0;i<a->map.placement_count;++i) {
        GdPlacement *q=&a->map.placements[i];
        if (q->player_drop && q->record_offset==p->record_offset) { *q=*p; return; }
    }
    place_dropped_item(&a->map,*p);
}

/* +239f1 reverses a returning item once. +237e4 restores it even when
   the owner can no longer act. The reserved drop protects area changes
   and also covers full packs without allocating on the return path. */
static bool end_throw(App *a) {
    Flight *s=&a->shot;
    if (s->type!=87 && s->type!=89) { land_item(a); return false; }
    CampaignMember *pc=a->campaign.party+s->member;
    if (!s->returning) {
        s->returning=true;
        s->dx=-s->dx;
        s->dy=-s->dy;
        const uint8_t *row=campaign_item(&a->game,s->type);
        s->remaining=((30-10*(row[0x30]/10))/2*campaign_strength(pc)+9)/18;
        return true;
    }
    unsigned slot=HAND_RIGHT;
    if (pc->inventory[slot]>=0) slot=HAND_LEFT;
    if (pc->inventory[slot]>=0) {
        for (slot=0;slot<PACK_SLOTS && pc->inventory[slot]>=0;++slot) {}
        if (slot==PACK_SLOTS) {
            s->x=a->x; s->y=a->y;
            land_item(a);
            return false;
        }
    }
    campaign_set_item(pc,slot,(int)s->type,s->launcher_known);
    if (s->drop<a->dropped_count) a->dropped_items[s->drop].placement.hidden=true;
    *s=(Flight){0};
    return false;
}

static CombatEvent *log_shot(App *a,const Flight *s,int type) {
    if (!logging_combat(a)) return NULL;
    char name[41];
    inventory_title(&a->game,s->launcher,s->launcher_known,name);
    const char *member=a->campaign.party[s->member].name;
    const uint8_t *item=campaign_item(&a->game,s->launcher);
    if (s->launcher_known && item && item[0x37]) {
        size_t used=strlen(name);
        snprintf(name+used,sizeof name-used," +%u",item[0x37]);
    }
    if (type<0) return s->returning ? NULL :
        record_event(a,LOG_INFO,"%.16s / %.34s missed. No contact.",member,name);
    CombatEvent *e=record_event(a,LOG_HIT,"%.16s / %.34s %shits %.20s",member,name,
        s->returning ? "on return " : "",foe_name(a,(unsigned)type));
    if (e) { e->target_id=(unsigned)type+1; e->area=a->level; }
    return e;
}

/* +23994. A stopped flask becomes a stationary kind-8 record on
   collision. Simply exhausting its range leaves a recoverable flask. */
static void break_oil(App *a) {
    Flight shot=a->shot;
    if (shot.drop>=a->dropped_count || a->bolt_count+a->trap.count>=AREA_TRAP_LIMIT) {
        land_item(a);
        return;
    }
    a->dropped_items[shot.drop].placement.hidden=true;
    a->shot=(Flight){0};
    a->bolts[a->bolt_count++]=(SpellFlight){.x=shot.x,.y=shot.y,.spell=SPELL_FIREBALL,
        .origin_x=shot.origin_x,.origin_y=shot.origin_y,
        .caster=shot.member,.oil_ticks=20+campaign_roll(&a->campaign,1,10,0,0)};
    unsigned cell=(unsigned)shot.y*a->map.width+(unsigned)shot.x;
    if (cell<a->map.width*a->map.height && ((a->map.cells[cell]&0x40) ||
        (fabs(shot.x-a->x)<10./65536 && fabs(shot.y-a->y)<10./65536)))
        audio_event(&a->audio,"oil",a->game.spell_sound_base+a->game.original.missile_launch[8],255,0,1);
}

static void step_flight(App *a,double dt) {
    Flight *s=&a->shot;
    s->elapsed+=dt;
    while (s->type && s->elapsed+1e-10>=NPC_TICK_SECONDS) {
        s->elapsed=fmax(0,s->elapsed-NPC_TICK_SECONDS);
        RayHit hit;
        if (s->remaining<=0 || cast_ray_from(a,s->x,s->y,s->dx,s->dy,s->step,false,0,false,&hit)) {
            if (s->type==65 && s->remaining>0) { break_oil(a); return; }
            log_shot(a,s,-1);
            if (end_throw(a)) continue;
            return;
        }
        s->x+=s->dx*s->step;
        s->y+=s->dy*s->step;
        if (s->x<0 || s->y<0 || s->x>=a->map.width || s->y>=a->map.height) {
            log_shot(a,s,-1);
            if (end_throw(a)) continue;
            return;
        }
        NpcArea *area=active_npcs(a);
        bool opening=opening_encounter(a),contact=false;
        unsigned begin=opening ? a->campaign.assassin : 0;
        unsigned end=opening ? begin+1 : area ? area->count : 0;
        /* +8dab iterates all exact overlaps before +23951 ends the leg. */
        for (unsigned i=begin;i<end;++i) {
            if (opening ? a->campaign.assassin_hp<=0 : !live_npc_target(a,i)) continue;
            const GdPlacement *p=&a->map.placements[i];
            unsigned type=p->type_id;
            if (type>=34 && type!=80) continue;
            const uint8_t *npc=campaign_npc(&a->game,type);
            if (!npc) continue;
            double radius=(npc[0x16]+256*npc[0x17])/65536.;
            if (fabs(s->x-p->x_fixed/65536.)>radius || fabs(s->y-p->y_fixed/65536.)>radius) continue;
            contact=true;
            if (s->type==65) { break_oil(a); return; }
            const uint8_t *row=campaign_item(&a->game,s->type);
            CombatEvent *e=log_shot(a,s,(int)type);
            combat_score(a,0);
            /* +8fe5 normally exits for all arrows. A bow supplies exactly
               one die profile. A loose hand throw never borrows it. */
            bool arrow=a->game.improved_archery && s->launcher==48 &&
                       (s->type==57 || s->type==292 || s->type==88);
            const uint8_t *dice=arrow ? campaign_item(&a->game,48) : row;
            if (!row || !dice || !dice[0x38] || !dice[0x39]) {
                if (e) {
                    size_t n=strlen(e->line);
                    snprintf(e->line+n,sizeof e->line-n," - no damage roll.");
                }
                if (!opening) hunt_hit(a,i,s->origin_x,s->origin_y);
                say(a,"NO DAMAGE");
                continue;
            }
            int bonus=s->type==90 ? 0 : row[0x37];
            int damage=campaign_roll(&a->campaign,dice[0x38],dice[0x39],dice[0x3a],bonus);
            bool known=s->ammo_known || !campaign_magical_item(&a->game,s->type);
            if (known)
                log_dice(e,arrow ? "Arrow   " : "Contact   ",dice[0x38],dice[0x39],dice[0x3a],bonus,damage,1);
            else explain(e,0,"Contact   Identify projectile for details");
            if (a->profile==PROFILE_ENHANCED) a->strike=weapon_strike((int)s->type,false,true,i);
            int hp=opening ? a->campaign.assassin_hp : area->actors[i].hp;
            /* Dormant +9012 substitutes current HP on undead contact.
               Also require Death Spell eligibility and keep wound gates. */
            if (arrow && s->type==88 && !opening && type!=8 && type!=15 &&
                (npc[0x3a]&32) && !(npc[0x31]&128)) {
                damage=hp;
                if (known) explain(e,1,"Slay undead replaces the arrow roll.");
            }
            bool live=true;
            if (opening) damage_opening(a,damage);
            else live=wound_npc(a,NULL,i,damage,true,e);
            /* +8f9a and +8fc3 deliver two separate wounds. */
            if (s->type==90 && live && (!opening || a->campaign.assassin_hp>0)) {
                if (npc[0x32]&3) explain(e,1,"Lightning blocked by immunity.");
                else {
                    damage+=20;
                    explain(e,1,"Lightning +20");
                    if (opening) damage_opening(a,20);
                    else live=wound_npc(a,NULL,i,20,false,e);
                }
            }
            log_impact(e,hp,opening ? a->campaign.assassin_hp : area->actors[i].hp,damage);
            if (a->defeated || a->dialogue.stage!=DIALOGUE_CLOSED || (opening && a->campaign.assassin_hp<=0)) break;
            if (live) {
                if (!opening) hunt_hit(a,i,s->origin_x,s->origin_y);
                char message[64];
                int loss=arrow ? hp-(opening ? a->campaign.assassin_hp : area->actors[i].hp) : damage;
                if (loss>0) snprintf(message,sizeof message,"RANGED HIT FOR %d",loss);
                else strcpy(message,"NO DAMAGE");
                say(a,message);
            }
            if (arrow) break; /* One spent arrow, one victim even on overlap. */
        }
        if (contact || --s->remaining<=0) {
            if (!contact) log_shot(a,s,-1);
            if (!end_throw(a) || a->defeated || a->dialogue.stage!=DIALOGUE_CLOSED) return;
        }
    }
}

/* Explicit hand attacks only. Automatic melee keeps its old selection order. */
/* An empty equipped quiver can feed from the archer's own pack. The
   ordinary inventory is the source of truth for these spare arrows. */
static unsigned pack_arrow(CampaignMember *pc,const GameData *game) {
    for (unsigned slot=0;slot<PACK_SLOTS;++slot) {
        unsigned id=(unsigned)pc->inventory[slot];
        const uint8_t *item=campaign_item(game,id);
        if (item && item[0x2f]==15) {
            campaign_set_item(pc, slot, -1, false);
            return id;
        }
    }
    return 0;
}

static unsigned arrow_from_belt(Campaign *party,const GameData *game,CampaignMember *pc) {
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
        if (party->stored[group][i] || ((unsigned)index<CAMP_CONTAINERS && party->camp_contents_available))
            campaign_clear_container_slot(party,index,i);
        else {
            /* Preserve the legacy prefix count, including any earlier withdrawals. */
            party->quiver_spent[group]=i+1;
            party->container_taken[group]&=~((1u<<(i+1))-1);
        }
        return (unsigned)type;
    }
    return pack_arrow(pc,game);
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
                 .step=a->classic_travel.discrete ? 1 : 0xaffe/65536.};
    if (sling) {
        say(a,"HOLD STONES OR A SLING POUCH IN THE OTHER HAND");
        /* +26ae3 charges recovery even if the ammunition search fails. */
        pc->hand_ready[hand]=party->combat_tick+9*((item[0x35]>>2)&15);
        if (!load_sling(a,&shot,pc,slot)) return true;
        world_sound(a,8,1,1);
    } else if (type==48) {
        shot.type=arrow_from_belt(party,&a->game,pc);
        if (!shot.type) { say(a,"NO ARROWS IN BELT QUIVER"); return true; }
        pc->hand_ready[hand]=party->combat_tick+9*((item[0x35]>>2)&15);
        shot.remaining=0x7fff;
        world_sound(a,8,1,1);
    } else {
        /* Reserve a recoverable ground record before removing the item.
           Leaving the area in flight keeps the drop on its source map. */
        if (type!=87 && type!=89) {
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
        }
        pc->hand_ready[hand]=party->combat_tick+18;
        shot.type=type;
        shot.remaining=((30-10*(item[0x30]/10))/2*campaign_strength(pc)+9)/18;
    }
    campaign_reveal(party);
    pc->divine.hidden_until=0;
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

static CombatEvent *log_shot(App *a,const Flight *s,bool hit) {
    if (!logging_combat(a)) return NULL;
    char name[41];
    inventory_title(&a->game,s->launcher,s->launcher_known,name);
    return record_event(a,hit ? LOG_HIT : LOG_INFO,"%.16s %s with %.34s",
        a->campaign.party[s->member].name,hit ? "hits a foe" : "misses",name);
}

static void step_flight(App *a,double dt) {
    Flight *s=&a->shot;
    s->elapsed+=dt;
    while (s->type && s->elapsed>=NPC_TICK_SECONDS) {
        s->elapsed-=NPC_TICK_SECONDS;
        RayHit hit;
        if (cast_ray_from(a,s->x,s->y,s->dx,s->dy,s->step,false,0,false,&hit)) {
            log_shot(a,s,false); land_item(a); return;
        }
        s->x+=s->dx*s->step;
        s->y+=s->dy*s->step;
        if (s->x<0 || s->y<0 || s->x>=a->map.width || s->y>=a->map.height) { log_shot(a,s,false); land_item(a); return; }
        NpcArea *area=active_npcs(a);
        bool opening=opening_encounter(a);
        unsigned begin=opening ? a->campaign.assassin : 0;
        unsigned end=opening ? begin+1 : area ? area->count : 0;
        for (unsigned i=begin;i<end;++i) {
            if (opening ? a->campaign.assassin_hp<=0 : !live_npc_target(a,i)) continue;
            const GdPlacement *p=&a->map.placements[i];
            unsigned type=p->type_id;
            if (type>=34 && type!=80) continue;
            const uint8_t *npc=campaign_npc(&a->game,type);
            if (!npc) continue;
            double radius=(npc[0x16]+256*npc[0x17])/65536.;
            if (fabs(s->x-p->x_fixed/65536.)>radius || fabs(s->y-p->y_fixed/65536.)>radius) continue;
            /* The supplied arrow records have no dice at C+8fe5. Use the
               composite bow's roll only for those records, preserving
               ammunition bonuses and the C+9012 slay-undead flag. */
            const uint8_t *row=campaign_item(&a->game,s->type);
            const uint8_t *dice=row && row[0x2f]==15 && !row[0x38] ? campaign_item(&a->game,48) : row;
            int damage=0,rolled=0;
            if (dice && dice[0x38] && dice[0x39]) {
                damage=rolled=campaign_roll(&a->campaign,dice[0x38],dice[0x39],dice[0x3a],row[0x37]);
                if (s->type==90 && !(npc[0x32]&3)) damage+=20;
                if (s->type==88 && (npc[0x3a]&32)) damage=opening ? a->campaign.assassin_hp : area->actors[i].hp;
            }
            combat_score(a,0);
            if (damage && a->profile==PROFILE_ENHANCED)
                a->strike=weapon_strike((int)s->type,false,true,i);
            CombatEvent *e=log_shot(a,s,true);
            if (rolled) explain(e,0,"Collision    %ud%u (%+d each)    Bonus %+d    Rolled total %d",
                dice[0x38],dice[0x39],dice[0x3a],row[0x37],rolled);
            else explain(e,0,"No damage");
            land_item(a);
            if (!damage) say(a,"NO DAMAGE");
            else {
                int hp=opening ? a->campaign.assassin_hp : area->actors[i].hp;
                bool live=true;
                if (opening) damage_opening(a,damage);
                else live=damage_npc(a,NULL,i,damage);
                log_impact(e,hp,opening ? a->campaign.assassin_hp : area->actors[i].hp,damage);
                if (!live) return;
                if (opening && a->campaign.assassin_hp<=0) return;
                char message[64];
                snprintf(message,sizeof message,"RANGED HIT FOR %d",damage);
                say(a,message);
            }
            return;
        }
        if (--s->remaining<=0) { log_shot(a,s,false); land_item(a); }
    }
}

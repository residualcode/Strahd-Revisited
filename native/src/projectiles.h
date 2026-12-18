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
    if (group==29 && party->camp_contents_available) {
        for (unsigned i=0;i<CAMP_CONTAINER_SLOTS;++i) {
            int16_t *slot=&party->camp_contents[2][i];
            if (*slot<0) continue;
            const uint8_t *item=campaign_item(game,(unsigned)*slot);
            if (!item || item[0x2f]!=15) return 0;
            unsigned type=(unsigned)*slot;
            *slot=-1;
            return type;
        }
        return pack_arrow(pc,game);
    }
    /* Full stock quivers share their original container group even after
       an inventory swap. Groups 6 and 8 start empty. */
    switch (group) {
    case 6: case 8: return pack_arrow(pc,game);
    case 11: case 25: case 29: case 37: case 40: case 41:
    case 47: case 49: case 53: case 58: case 59: break;
    default: return 0;
    }
    if (party->quiver_spent[group]>=8) return pack_arrow(pc,game);
    unsigned slot=party->quiver_spent[group]++;
    return group==25 && slot<4 ? 88 : 57;
}

static bool launch_item(App *a,int selected) {
    Campaign *party=&a->campaign;
    if (selected<0 || (unsigned)selected>=campaign_size(party)*PARTY_HANDS) return false;
    unsigned member=(unsigned)selected/PARTY_HANDS, hand=(unsigned)selected%PARTY_HANDS;
    CampaignMember *pc=&party->party[member];
    unsigned slot=HAND_RIGHT+hand,type=(unsigned)pc->inventory[slot];
    if (type!=MAGIC_STONE && type!=48 && type!=46 && type!=47 && type!=87 && type!=89 && type!=90) return false;
    if (!campaign_can_act(pc) || !(campaign_hand_mask(&a->game,pc)&(1u<<hand))) {
        say(a,"CANNOT USE THIS HAND"); return true;
    }
    if (a->shot.type || pc->hand_ready[hand]>party->combat_tick) {
        say(a,"NOT READY"); return true;
    }
    const uint8_t *item=campaign_item(&a->game,type);
    if (!item) return true;
    Flight shot={.x=a->x,.y=a->y,.dx=cos(a->yaw),.dy=sin(a->yaw),.drop=UINT_MAX,
                 .step=a->classic_travel.discrete ? 1 : 0xaffe/65536.};
    if (type==48) {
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
        shot.remaining=((30-10*(item[0x30]/10))/2*pc->attributes[STRENGTH]+9)/18;
    }
    campaign_reveal(party);
    pc->divine.hidden_until=0;
    a->shot=shot;
    say(a,type==48 ? "ARROW FIRED" : "THROWN");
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

static void step_flight(App *a,double dt) {
    Flight *s=&a->shot;
    s->elapsed+=dt;
    while (s->type && s->elapsed>=NPC_TICK_SECONDS) {
        s->elapsed-=NPC_TICK_SECONDS;
        RayHit hit;
        if (cast_ray_from(a,s->x,s->y,s->dx,s->dy,s->step,false,0,false,&hit)) {
            land_item(a); return;
        }
        s->x+=s->dx*s->step;
        s->y+=s->dy*s->step;
        if (s->x<0 || s->y<0 || s->x>=a->map.width || s->y>=a->map.height) { land_item(a); return; }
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
            int damage=0;
            if (dice && dice[0x38] && dice[0x39]) {
                damage=campaign_roll(&a->campaign,dice[0x38],dice[0x39],dice[0x3a],row[0x37]);
                if (s->type==90 && !(npc[0x32]&3)) damage+=20;
                if (s->type==88 && (npc[0x3a]&32)) damage=opening ? a->campaign.assassin_hp : area->actors[i].hp;
            }
            if (damage && a->profile==PROFILE_ENHANCED)
                a->strike=weapon_strike((int)s->type,false,true,i);
            land_item(a);
            if (!damage) say(a,"NO DAMAGE");
            else {
                if (opening) damage_opening(a,damage);
                else if (!damage_npc(a,NULL,i,damage)) return;
                if (opening && a->campaign.assassin_hp<=0) return;
                char message[64];
                snprintf(message,sizeof message,"RANGED HIT FOR %d",damage);
                say(a,message);
            }
            return;
        }
        if (--s->remaining<=0) land_item(a);
    }
}

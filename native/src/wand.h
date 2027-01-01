/* CODE.2 +2699c, +26e37..27014. A charge belongs to an OBJECTS.DAT
   definition, not to the current bearer. Index zero is the unrelated rod. */
static unsigned wand_spell(int id) {
    switch (id) {
    case 76: case 330: case 331: case 332: case 333: return SPELL_FIREBALL;
    case 77: case 334: case 335: return SPELL_CONE_COLD;
    case 78: return SPELL_MAGIC_MISSILE;
    case 79: return SPELL_HOLD_PERSON;
    default: return 0;
    }
}

static int usable_wand(App *a,unsigned member,unsigned slot) {
    Campaign *party=&a->campaign;
    if (member>=campaign_size(party) || (slot!=HAND_LEFT && slot!=HAND_RIGHT)) return -1;
    CampaignMember *pc=party->party+member;
    int id=pc->inventory[slot];
    const uint8_t *d=campaign_item(&a->game,(unsigned)id);
    unsigned hand=slot-HAND_RIGHT;
    if (!campaign_wand(id) || !d || !d[49] || d[49]>11 || party->wand_spent[d[49]-1]>=12
        || !campaign_can_act(pc) || !(campaign_hand_mask(&a->game,pc)&(1u<<hand))
        || pc->hand_ready[hand]>party->combat_tick) return -1;
    return id;
}

static void spend_wand(App *a,unsigned member,unsigned slot) {
    CampaignMember *pc=a->campaign.party+member;
    const uint8_t *d=campaign_item(&a->game,pc->inventory[slot]);
    if (++a->campaign.wand_spent[d[49]-1]==12) campaign_set_item(pc,slot,-1,false);
    pc->verse_until=0;
    pc->hand_ready[slot-HAND_RIGHT]=a->campaign.combat_tick+18;
}

static bool ready_wand(App *a,SDL_Window *window,unsigned member,unsigned slot) {
    if (a->pending_spell || a->campaign.cursor_item || a->dialogue.stage!=DIALOGUE_CLOSED) return false;
    int id=usable_wand(a,member,slot);
    if (id<0) {
        const char *why="WAND NOT READY";
        if (a->profile==PROFILE_ENHANCED && member<campaign_size(&a->campaign) &&
            (slot==HAND_RIGHT || slot==HAND_LEFT)) {
            const CampaignMember *pc=a->campaign.party+member;
            unsigned h=slot-HAND_RIGHT;
            why=!campaign_can_act(pc) ? "CANNOT ACT NOW" :
                !(campaign_hand_mask(&a->game,pc)&(1u<<h)) ? "FREE THE OTHER HAND FIRST" :
                pc->hand_ready[h]>a->campaign.combat_tick ? "HAND STILL RECOVERING" : "NO CHARGES LEFT";
        }
        say(a,why);
        return true;
    }
    if (id==75) {
        a->campaign.party[member].sense_until[SENSE_ENEMIES]=a->campaign.combat_tick+1800;
        spend_wand(a,member,slot);
        record_event(a,LOG_MAGIC,"%.16s uses a wand to sense enemies.",a->campaign.party[member].name);
        say(a,"YOU SENSE NEARBY ENEMIES");
        return true;
    }
    if (a->inventory_open) close_inventory(a,window);
    a->spell_member=member;
    a->scroll_slot=0;
    a->wand_slot=slot;
    a->pending_spell=wand_spell(id)+1;
    say(a,"AIM AND CLICK. ESC CANCELS");
    return true;
}

static void release_wand(App *a,unsigned index,bool opening) {
    unsigned member=a->spell_member,slot=a->wand_slot;
    int id=usable_wand(a,member,slot);
    unsigned spell=wand_spell(id);
    const GdPlacement *p=&a->map.placements[index];
    unsigned type=p->type_id;
    const uint8_t *npc=campaign_npc(&a->game,type);
    if (!spell || spell+1!=a->pending_spell || !npc
        || !line_to_entity(a,p->x_fixed/65536.,p->y_fixed/65536.,0x7fff,false)) {
        say(a,"NO CLEAR TARGET"); return;
    }
    Campaign *party=&a->campaign;
    CampaignMember *pc=party->party+member;
    if (id!=79 && !can_launch_spell(a,p)) { say(a,"NO CLEAR TARGET"); return; }
    spend_wand(a,member,slot);
    a->wand_slot=a->pending_spell=0;
    combat_score(a,pc->hand_ready[slot-HAND_RIGHT]);
    if (id!=79) {
        launch_spell(a,p,spell,true);
        return;
    }
    unsigned wait=0;
    bool immune=type==8;
    if (!immune) {
        /* The multiplier at +26fbf is zero based. A roll of zero
           does not grant a permanent hold. */
        wait=180*(campaign_roll(party,1,5,0,0)-1);
        NpcActor *enemy=opening ? &a->opening_pose : active_npcs(a)->actors+index;
        enemy->held=wait!=0;
        enemy->wait=wait;
        say_npc(a,type,wait ? "IS HELD" : "BREAKS FREE");
    }
    if (a->profile==PROFILE_ENHANCED) a->spell_fx=(SpellFx){spell,index,0,.52,immune};
    spell_attack_sound(a,spell);
    CombatEvent *e=record_event(a,LOG_MAGIC,"%.16s uses a wand against %.20s%s",pc->name,foe_name(a,type),
        immune ? " (resisted)" : wait ? " (held)" : " (breaks free)");
    if (e) { e->target_id=type+1; e->area=a->level; }
    if (!immune) explain(e,0,"Hold duration %u updates",wait);
    explain(e,1,"Charge spent    Recovery 1 s");
    if (immune) say_npc(a,type,"IS IMMUNE");
}

/* Only classify the already selectable pixel under the crosshair. */
static void nature_lore(App *a,const CampaignMember *pc) {
    if (!druid(pc) || pc->levels[0]<3 || !campaign_participates(pc)) {
        say(a,"NATURE LORE NEEDS AN ACTIVE LEVEL 3 DRUID"); return;
    }
    SceneHit hit=crosshair_at_reach(a,6.0,false).sprite;
    const char *info=NULL;
    if (hit.kind==SCENE_HIT_ORIGINAL && hit.index<a->map.placement_count) {
        const GdPlacement *p=&a->map.placements[hit.index];
        if (!p->hidden && p->in_bounds && p->kind==GD_PLACEMENT_NPC && live_npc_target(a,hit.index)) {
            switch (p->type_id) {
            case 5: info="A WORG. KEEP ITS TEETH AT A DISTANCE WITH A SLING."; break;
            case 13: info="A TREANT. WATCH THE ROOTS. THIS TREE CAN MOVE."; break;
            case NPC_HELLHOUND: info="A HELLHOUND. THIS IS NO ORDINARY PACK HUNTER."; break;
            case NPC_WEREWOLF: info="A WEREWOLF. TRUST NEITHER THE MAN NOR THE BEAST."; break;
            case 32: info="A WERERAT. DO NOT MISTAKE IT FOR A SCAVENGER."; break;
            case 2: info="A WEREBAT. KEEP CLEAR OF ITS REACH."; break;
            }
        }
    }
    if (!info) info="NO CLEAR SIGN. AIM AT A BEAST OR LIVING TREE.";
    say(a,info);
    record_event(a,LOG_INFO,"%.16s / Nature Lore. %s",pc->name,info);
}

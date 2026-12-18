/* Included by campaign.c after the class and spellbook helpers. */
bool campaign_class_power(unsigned spell) {
    return spell==SPELL_LAY_HANDS || spell==SPELL_TURN;
}

bool campaign_self_spell(unsigned spell) {
    return exploration_spell(spell) || campaign_spell_item(spell)>=0 || spell==SPELL_DEATH || spell==SPELL_DRAW_STR || spell==SPELL_DRAW_DEX
        || spell==SPELL_TURN || spell==SPELL_PRAYER || spell==SPELL_FORTIFY
        || spell==SPELL_DISPEL || spell==SPELL_PRIEST_DISPEL;
}

static void divine_member(Campaign *party,unsigned caster,CampaignMember *pc,unsigned spell,SpellResult *result) {
    const CampaignMember *source=party->party+caster;
    DivineState *d=&pc->divine;
    uint64_t six=party->combat_tick+6*1080;
    switch (spell) {
    case SPELL_BLESS: d->bless_until=six; break;
    case SPELL_HIDE_UNDEAD: d->hidden_until=six; break;
    case SPELL_AID:
        d->aid_until=party->combat_tick+(class_level(source,3)+1)*1080;
        result->amount=campaign_roll(party,1,8,0,0);
        d->aid_hp+=(unsigned)result->amount;
        break;
    case SPELL_LAY_HANDS:
        result->amount=2*(int)class_level(source,1);
        if (result->amount>pc->max_hp-pc->hp) result->amount=pc->max_hp-pc->hp;
        pc->hp+=result->amount;
        break;
    }
}

static void divine_self(Campaign *party,unsigned caster,unsigned spell,SpellResult *result) {
    CampaignMember *source=party->party+caster;
    if (spell==SPELL_TURN) {
        /* C+b518 has reversed arguments to C+22e40. Use the actual
           caster's class level, retaining the paladin's two-level offset. */
        result->turn.level=source->classes[0]==1 ? class_level(source,1)-2 : class_level(source,3);
        result->turn.roll=campaign_roll(party,1,20,0,0);
        result->turn.remaining=campaign_roll(party,2,6,0,0);
        return;
    }
    if (spell==SPELL_FORTIFY) {
        source->divine.fortified=true;
        return;
    }
    for (unsigned i=0;i<campaign_size(party);++i) {
        CampaignMember *pc=party->party+i;
        if (spell==SPELL_PRAYER) {
            if (pc->hp>0) pc->divine.prayer_until=party->combat_tick+class_level(source,3)*1080;
        } else {
            /* C+ad24 iterates party effects. Keep poison, disease,
               paralysis, lost levels and physical wounds intact. */
            expire_magic(pc,UINT64_MAX);
            pc->divine=(DivineState){0};
            pc->spell_armor=pc->stoneskin=0;
            pc->haste_until=pc->blur_until=pc->scales_until=pc->shield_until=pc->slow_poison_until=0;
            pc->negative_plane=false;
        }
    }
}

/* Process visible actors in placement order with the shared C+b547 d20
   and C+b58b 2d6 budget. Clamp the table and contain the original -2
   extra-group write to the five valid low-HD entries. */
TurnResult campaign_turn_target(Campaign *party,const GameData *game,TurnAttempt *turn,unsigned type) {
    const uint8_t *npc=campaign_npc(game,type);
    if (!npc || !(npc[0x3a]&32) || !turn->level) return TURN_RESISTED;
    unsigned hd=npc[0x1d];
    if (!hd || hd>turn->level+12) return TURN_RESISTED;
    unsigned index=12+turn->level-hd;
    if (index>23) index=23;
    int target=game->original.turning[index];
    bool extra=hd<=5 && turn->extra[hd-1];
    if (!turn->remaining && !extra) return TURN_RESISTED;
    if (target>=0) {
        if (npc[0x31]&4) turn->roll-=4;
        if (turn->roll<target) return TURN_RESISTED;
    }
    bool extended=!turn->remaining;
    if (extended) --turn->extra[hd-1];
    else --turn->remaining;
    if (target==-2) {
        unsigned more=campaign_roll(party,2,4,0,0);
        if (hd<=5 && !extended) turn->extra[hd-1]=more;
    }
    return target<0 ? TURN_DESTROY : TURN_FLEE;
}

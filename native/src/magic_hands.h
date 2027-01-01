/* Included by campaign.c. The nine virtual items have zero dice and
   speed in OBJECTS.DAT. C+e5cc supplies their actual attack profiles. */
int campaign_spell_item(unsigned spell) {
    switch (spell) {
    case SPELL_CHILL: return HAND_CHILL;
    case SPELL_VAMPIRIC: return HAND_VAMPIRIC;
    case SPELL_CLAWS: return HAND_CLAWS;
    case SPELL_CAUSE_LIGHT: return HAND_LIGHT;
    case SPELL_CAUSE_SERIOUS: return HAND_SERIOUS;
    case SPELL_CAUSE_CRITICAL: return HAND_CRITICAL;
    case SPELL_HARM: return HAND_HARM;
    case SPELL_FLAME_BLADE: return HAND_FLAME;
    case SPELL_LICH: return HAND_LICH;
    case SPELL_MAGICAL_STONE: return MAGIC_STONE;
    default: return -1;
    }
}

static bool single_use(int id) {
    return id==HAND_VAMPIRIC || (id>=HAND_LIGHT && id<=HAND_HARM);
}

static CampaignHand magic_hand(const CampaignMember *pc,int id,unsigned recovery) {
    CampaignHand w={true,1,4,0,recovery,0,0,FOCUS_NONE};
    switch (id) {
    case HAND_VAMPIRIC: w.dice=1+effect_level(pc,4)/2; w.sides=6; break;
    case HAND_CLAWS: w.dice=2; w.sides=6; break;
    case HAND_LIGHT: w.sides=8; break;
    case HAND_SERIOUS: w.dice=2; w.sides=8; w.per_die=1; break;
    case HAND_CRITICAL: w.dice=3; w.sides=8; w.per_die=3; break;
    case HAND_FLAME: w.per_die=4; w.strength_damage=2; break;
    case HAND_LICH: w.sides=10; break;
    }
    return w;
}

static void expire_magic(CampaignMember *pc,uint64_t tick) {
    if (tick==UINT64_MAX) pc->invisible=false;
    if (pc->fire_until<=tick) pc->fire_until=0;
    if (pc->speed_until<=tick) pc->speed_until=0;
    if (pc->giant_until && pc->giant_until<=tick) {
        pc->attributes[STRENGTH]-=pc->giant_bonus;
        pc->giant_bonus=0;
        pc->giant_until=0;
    }
    for (unsigned i=0;i<SENSE_COUNT;++i)
        if (pc->sense_until[i]<=tick) pc->sense_until[i]=0;
    for (unsigned h=0;h<PARTY_HANDS;++h) {
        int id=pc->inventory[HAND_RIGHT+h];
        if (id>=HAND_CHILL && id<=HAND_LICH && (tick==UINT64_MAX ||
            (pc->magic_until[h] && pc->magic_until[h]<=tick))) {
            campaign_set_item(pc,HAND_RIGHT+h,-1,false);
            pc->magic_until[h]=0;
        }
    }
    if (pc->drain_until<=tick) pc->drain_hp=pc->drain_until=0;
    for (unsigned i=0;i<2;++i) {
        if (pc->draw_until[i]>tick) continue;
        pc->attributes[i]-=pc->draw_bonus[i];
        pc->draw_bonus[i]=pc->draw_until[i]=0;
    }
}

/* C+a8a0, aa30. Store the actual gain so expiration preserves other changes. */
static bool draw_ability(Campaign *party,unsigned caster,unsigned spell,SpellResult *result) {
    CampaignMember *pc=party->party+caster;
    unsigned stat=spell==SPELL_DRAW_STR ? STRENGTH : DEXTERITY;
    unsigned limit=stat==STRENGTH ? (pc->race==2 ? 17 : 18) : (pc->race==2 || pc->race==5 ? 19 : 18);
    unsigned level=prayer_level(pc),bonus=1+level/3;
    unsigned current=stat==DEXTERITY ? campaign_dexterity(pc) : pc->attributes[stat];
    if (!level || pc->draw_until[stat] || current>=limit) return false;
    if (current+bonus>limit) bonus=limit-current;
    pc->attributes[stat]+=bonus;
    pc->draw_bonus[stat]=bonus;
    pc->draw_until[stat]=party->combat_tick+level*1080;
    result->amount=(int)bonus;
    return true;
}

/* C+9790 prefers empty hands, then stows equipment in pack order.
   Stage both claw swaps together so a full pack can't lose an item. */
static bool equip_magic(Campaign *party,unsigned caster,unsigned spell,SpellResult *result,
                        PartyTransfer *overflow) {
    CampaignMember *pc=party->party+caster, draft=*pc;
    int id=campaign_spell_item(spell);
    bool available[2];
    unsigned mask=0;
    for (unsigned h=0;h<2;++h) {
        int held=pc->inventory[HAND_RIGHT+h];
        available[h]=held==-1 || campaign_item_movable(held);
        if (id==MAGIC_STONE) {
            if (held==58 || held==164) mask|=1u<<h;
        } else if (held==id && (!single_use(id) || id==HAND_VAMPIRIC)) return false;
    }
    if (id==HAND_CLAWS) {
        if (!available[0] || !available[1]) return false;
        mask=3;
    } else if (id!=MAGIC_STONE) {
        if (!available[0] && !available[1]) return false;
        mask=pc->inventory[HAND_RIGHT]<0 ? 1 : pc->inventory[HAND_LEFT]<0 ? 2 : available[0] ? 1 : 2;
    }
    if (!mask || (id==HAND_VAMPIRIC && pc->drain_until)) return false;
    unsigned units=0,level=effect_level(pc,4);
    if (id==HAND_CHILL) units=3+level;
    if (id==HAND_VAMPIRIC) units=10;
    if (id==HAND_CLAWS || id==HAND_LICH) units=level;
    if (id==HAND_FLAME) units=4+prayer_level(pc)/2;
    for (unsigned h=0;h<2;++h) if (mask&(1u<<h)) {
        unsigned slot=HAND_RIGHT+h;
        int held=pc->inventory[slot];
        if (held>=0 && id!=MAGIC_STONE) {
            unsigned k=0;
            while (k<PACK_SLOTS && draft.inventory[k]!=-1) ++k;
            bool known=(pc->identified>>slot)&1;
            if (k<PACK_SLOTS) campaign_set_item(&draft,k,held,known);
            else {
                /* C+96e0 calls +2195c in right-to-left order. Detached
                   simulations without a world must never discard gear. */
                if (!overflow) return false;
                unsigned n=overflow->count++;
                overflow->items[n]=(unsigned)held;
                overflow->identified[n]=known;
            }
        }
        campaign_set_item(&draft,slot,id,false);
        draft.magic_until[h]=units ? party->combat_tick+units*1080 : 0;
    }
    *pc=draft;
    result->amount=(int)mask;
    return true;
}

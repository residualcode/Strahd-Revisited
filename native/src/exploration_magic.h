/* Included from campaign.c. Sight and light benefit the party, but their
   individual deadlines belong to the caster and survive formation swaps. */
/* C+f324 and C+f32a check enchantment and activation separately. */
bool campaign_magical_item(const GameData *game,int id) {
    const uint8_t *item=campaign_item(game,(unsigned)id);
    return item && (item[0x37] || word(item+0x32));
}

bool campaign_senses(const Campaign *party,Sense sense) {
    if (!party->active || (unsigned)sense>=SENSE_COUNT) return false;
    for (unsigned i=0;i<campaign_size(party);++i)
        if (party->party[i].sense_until[sense]>party->combat_tick) return true;
    return false;
}

bool campaign_invisible(const Campaign *party) {
    for (unsigned i=0;i<campaign_size(party);++i)
        if (party->party[i].invisible) return true;
    return false;
}

/* C+e578 clears every contributor at the start of an attack. */
void campaign_reveal(Campaign *party) {
    for (unsigned i=0;i<campaign_size(party);++i) party->party[i].invisible=false;
}

static bool exploration_spell(unsigned spell) {
    switch (spell) {
    case SPELL_DETECT_UNDEAD: case SPELL_LIGHT: case SPELL_KNOCK: case SPELL_WIZARD_LOCK:
    case SPELL_INVISIBILITY: case SPELL_SCRYING: case SPELL_EYE: case SPELL_TRUE_SEEING:
    case SPELL_DETECT_MAGIC: case SPELL_PRIEST_LIGHT: return true;
    default: return false;
    }
}

static void exploration_cast(Campaign *party,unsigned caster,unsigned spell) {
    CampaignMember *pc=party->party+caster;
    unsigned mage=class_level(pc,4), priest=class_level(pc,3);
    switch (spell) {
    case SPELL_LIGHT: pc->sense_until[MAGE_LIGHT]=party->combat_tick+mage*10800; break;
    case SPELL_PRIEST_LIGHT: pc->sense_until[PRIEST_LIGHT]=party->combat_tick+(priest+10)*10800; break;
    case SPELL_DETECT_UNDEAD: pc->sense_until[SENSE_UNDEAD]=party->combat_tick+1080; break;
    case SPELL_DETECT_MAGIC: pc->sense_until[SENSE_MAGIC]=party->combat_tick+10800; break;
    /* C+c5ac asks for priest level even though this is a mage spell. */
    case SPELL_TRUE_SEEING: pc->sense_until[TRUE_SIGHT]=party->combat_tick+(priest ? priest : 1)*1080; break;
    case SPELL_INVISIBILITY: pc->invisible=true; break;
    /* The other four spells act immediately on the loaded area. */
    }
}

/* Player notes describe cast_effect and the area handlers, not tabletop
   promises. Time below is active play time (1080 combat steps per minute). */
static const char *spell_effect(unsigned id) {
    switch (id) {
    case SPELL_ARMOR: return "Unarmoured AC 6 until damage taken reaches 8 plus target mage level.";
    case SPELL_SHIELD: return "AC of 4 or better for 5 minutes per mage level.";
    case SPELL_BLUR: return "Enemies need 2 more to hit for 3 minutes plus 1 per mage level.";
    case SPELL_HASTE: return "Halves melee delays for 3 minutes plus 1 per mage level.";
    case SPELL_STONESKIN: return "Blocks 1-4 hits plus one per two mage levels.";
    case SPELL_DRAGON_SCALES: return "Improves AC by 2 for 100 minutes per mage level.";
    case SPELL_DETECT_UNDEAD: return "Highlights undead for 1 minute.";
    case SPELL_LIGHT: return "Lights the party for 10 minutes per mage level.";
    case SPELL_PRIEST_LIGHT: return "Lights the party for 100 minutes plus 10 per priest level.";
    case SPELL_DETECT_MAGIC: return "Marks magical gear for 10 minutes without identifying it.";
    case SPELL_TRUE_SEEING: return "Reveals illusions for 1 minute per priest level, at least 1 minute.";
    case SPELL_IMPROVED_IDENTIFY: return "Identifies your carried gear now. Empty containers first.";
    case SPELL_INVISIBILITY: return "Hides the party until an attack breaks concealment.";
    case SPELL_KNOCK: return "Try to open the door ahead now. Special locks still apply.";
    case SPELL_WIZARD_LOCK: return "Seal a suitable door ahead until unlocked.";
    case SPELL_EYE: return "Scout remotely until you leave the eye view.";
    case SPELL_SCRYING: return "Checks for a watcher immediately.";
    case SPELL_BLESS: return "Adds 1 to an ally's attack rolls for 6 minutes.";
    case SPELL_HIDE_UNDEAD: return "Hide from lesser undead for up to 6 minutes.";
    case SPELL_AID: return "Grants 1-8 temporary HP and +1 to hit for 1 minute plus 1 per priest level.";
    case SPELL_PRAYER: return "Party gains +1 to hit and better saves for 1 minute per priest level.";
    case SPELL_FORTIFY: return "Strengthen your next cure wounds spell.";
    case SPELL_LAY_HANDS: return "Paladin only. Heal a living ally for 2 HP per level now.";
    case SPELL_TURN: return "Challenge visible undead now. Cannot turn while hidden.";
    case SPELL_CURE_LIGHT: return "Restore 1-8 HP now.";
    case SPELL_CURE_SERIOUS: return "Restore 3-17 HP now.";
    case SPELL_CURE_CRITICAL: return "Restore 6-27 HP now.";
    case SPELL_HEAL: return "Restore all HP and clear illness, poison and paralysis now.";
    case SPELL_RAISE_DEAD: return "Revives at 1 HP. Costs 1 Constitution. Excludes elves and fatal drain.";
    case SPELL_SLOW_POISON: return "One poison hit in four outside rest for 1 minute per priest level. No cure.";
    case SPELL_NEUTRALIZE_POISON: return "Remove poison from a poisoned ally now.";
    case SPELL_REMOVE_PARALYSIS: return "Free a paralysed ally immediately.";
    case SPELL_CURE_DISEASE: return "Cure a diseased ally immediately.";
    case SPELL_NEGATIVE_PLANE: return "Next undead hit spends the ward, even without drain. Returns 2d6 once.";
    case SPELL_DISPEL: case SPELL_PRIEST_DISPEL: return "Clear removable effects on the party now, including buffs.";
    case SPELL_DRAW_STR: return "Gain 1 Strength plus 1 per three levels for 1 minute per level, up to the cap.";
    case SPELL_DRAW_DEX: return "Gain 1 Dexterity plus 1 per three levels for 1 minute per level, up to the cap.";
    case SPELL_CHILL: return "Touch for 1-4 damage. Lasts 3 minutes plus 1 per mage level.";
    case SPELL_VAMPIRIC: return "One touch drains 1d6 plus 1d6 per two mage levels. Lasts up to 10 min.";
    case SPELL_CLAWS: return "Both hands grow claws for 1 minute per level. Each hits for 2-12.";
    case SPELL_LICH: return "Touch for 1-10 damage. Resists paralysis for 1 minute per mage level.";
    case SPELL_MAGICAL_STONE: return "Enchants a stone or sling bullet already held. Throw it by hand.";
    case SPELL_FLAME_BLADE: return "Blade deals 7-10 damage for 4 minutes plus 1 per two priest levels.";
    case SPELL_CAUSE_LIGHT: return "Charges one touch attack for 1-8 damage.";
    case SPELL_CAUSE_SERIOUS: return "Charges one touch attack for 4-18 damage.";
    case SPELL_CAUSE_CRITICAL: return "Charges one touch attack for 12-33 damage.";
    case SPELL_HARM: return "Charge a hand to leave a foe at 0-3 HP. One use.";
    case SPELL_HOLD_PERSON: case SPELL_PRIEST_HOLD: return "Holds a person up to about 4 min per level. Damage breaks the hold.";
    case SPELL_HOLD_MONSTER: return "Holds a monster up to about 2 min per mage level. Damage ends it.";
    case SPELL_HOLD_UNDEAD: return "Holds undead for about 2 min per level plus 2-8 min. Damage ends it.";
    case SPELL_SLOW: return "Slows enemy actions. Melee needs 4 less to hit. No timed expiry.";
    case SPELL_DEATH: return "Rolls 4d20 for the number of nearby vulnerable foes it can slay.";
    case SPELL_BURNING_HANDS: return "A short fan of fire deals 1-3 damage plus 2 per mage level.";
    case SPELL_SCORCHER: return "A line of fire deals 3-18 damage to foes in its path.";
    case SPELL_FREEZING_SPHERE: return "A line of frost deals 3-18 damage to foes in its path.";
    case SPELL_ICE_STORM: return "Ice strikes the target area for 3-30 cold damage.";
    case SPELL_FLAME_STRIKE: return "Flame strikes one enemy for 6-48 fire damage.";
    case SPELL_FIREBALL: case SPELL_FLAME_ARROW: return "fire";
    case SPELL_LIGHTNING: return "lightning";
    case SPELL_MAGIC_MISSILE: return "magic";
    case SPELL_CONE_COLD: case SPELL_ICE_KNIFE: return "cold";
    default: return NULL;
    }
}

/* The inventory and spellbook read the same spell and missile tables.
   cast_effect multiplies one roll by level, including the per-die bonus. */
static const char *spell_summary(const GameData *game,unsigned spell,char text[128]) {
    const char *effect=spell_effect(spell);
    int kind=campaign_missile_kind(spell);
    if (!effect || kind<0) return effect;
    const uint8_t *d=game->original.missile_dice[kind];
    snprintf(text,128,"Deals %u-%u %s damage%s on impact. Immunities apply.",
             d[0]*(1u+d[2]),d[0]*(d[1]+d[2]),effect,d[3] ? " per mage level" : "");
    return text;
}

static const char *spell_target_hint(unsigned spell) {
    if (campaign_class_power(spell)) return "Class ability";
    if (campaign_aimed_spell(spell)) return "Aim at a foe";
    if (spell==SPELL_KNOCK || spell==SPELL_WIZARD_LOCK) return "Face a door";
    if (spell==SPELL_RAISE_DEAD) return "Fallen ally";
    if (campaign_self_spell(spell) || spell==SPELL_IMPROVED_IDENTIFY) return "Caster";
    return "Choose an ally";
}

static void book_notes(App *a,unsigned book) {
    if (a->pending_spell || a->camp.active) return;
    unsigned row=a->book_hover ? a->book_hover-1 : SPELLS_PER_TIER;
    const CampaignMember *pc=a->campaign.party+a->spell_member;
    const char *first=book==SPELL_MAGE ? "Mage spells    /    Hover over a spell to read its effect." :
                                       "Priest prayers    /    Hover over a prayer to read its effect.";
    const char *second="Choose + to plan, R to rest, then Cast. Only ready spells can be used.";
    char title[144];
    if (row<SPELLS_PER_TIER) {
        unsigned spell=book_spell_at(a,row), state=pc->spellbook[book][spell%SPELLS_PER_BOOK];
        if ((state&15)!=15) {
            bool power=campaign_class_power(spell);
            const char *target=spell_target_hint(spell);
            char summary[128];
            const char *effect=campaign_spell_supported(spell) ? spell_summary(&a->game,spell,summary) : NULL;
            if (effect && ascending_display(a) && ascending_spell(spell)) effect=ascending_spell(spell);
            if (spell==SPELL_IMPROVED_IDENTIFY && a->party_identify) {
                target="Party";
                effect="Identifies party equipment, packs and their contents.";
            }
            if (spell==SPELL_NEGATIVE_PLANE && a->improved_plane)
                effect="Blocks all level drain for 6 minutes. One 2d6 return per cast.";
            if (!effect) {
                first="Unavailable in this build";
                second="This entry has no playable effect. It cannot be prepared or cast.";
            } else {
                if (power) snprintf(title,sizeof title,"%s    /    %s",target,effect);
                else snprintf(title,sizeof title,"Level %u    /    %s    /    %s",a->spell_tier+1,target,effect);
                first=title;
                char limit[40];
                if (power) second=spell==SPELL_LAY_HANDS ? "Choose an ally. Rest to renew this ability." :
                                                          "Cleric or level 4+ paladin. No preparation slot required.";
                else if (book_requirement(a,limit,sizeof limit)) second="This tier is locked. Check the level and attribute requirements above.";
                else if (state>>4) second="Select the name or Cast to use one prepared spell.";
            }
        }
    }
    box(a,56,540,848,56,book==SPELL_MAGE ? 0xff241811u : 0xff181a2cu);
    reading(a,68,543,824,20,1,first,0xffffdfa1u);
    reading(a,68,570,824,19,1,second,0xffffeedbu);
}

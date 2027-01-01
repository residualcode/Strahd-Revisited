/* Included by reading.h. Only the Enhanced inventory calls this panel.
   Keep the identification check ahead of every item-specific branch. */
static const char *spell_summary(const GameData *game,unsigned spell,char text[128]);
static const char *spell_target_hint(unsigned spell);

typedef struct {
    char title[41], type[48], text[144], detail[88], hint[88];
} ItemNotes;

static void scroll_notes(const GameData *game,int id,unsigned spell,ItemNotes *n) {
    bool mage=campaign_mage_scroll(id);
    /* The cleric Hold Person scroll invokes the mage handler (25), but
       belongs to the second prayer tier (92). */
    unsigned entry=id==211 ? SPELL_PRIEST_HOLD : spell;
    unsigned level=1+(entry%SPELLS_PER_BOOK)/SPELLS_PER_TIER;
    snprintf(n->type,sizeof n->type,"%s scroll   /   Level %u",mage ? "Mage" : "Cleric",level);
    char *start=strchr(n->title,'\''),*end=strrchr(n->title,'\'');
    if (start && end>start) {
        *end=0;
        memmove(n->title,start+1,(size_t)(end-start));
    }
    char summary[128];
    const char *effect=campaign_spell_supported(spell) ? spell_summary(game,spell,summary) : NULL;
    if (!effect) {
        strcpy(n->text,"This spell cannot be cast in this version.");
        return;
    }
    snprintf(n->text,sizeof n->text,"%s",effect);
    snprintf(n->detail,sizeof n->detail,"%s   /   %s or level 10+ thief",
             spell_target_hint(spell),mage ? "Mage" : "Cleric");
    strcpy(n->hint,mage ? "Hold and press U to cast. Or learn from it." :
                          "Hold and press U. Casting uses the scroll.");
}

/* Objects which have their own hand, cursor, or story interaction. Give
   the next action without revealing a puzzle solution or document text. */
static const char *object_note(int id) {
    switch (id) {
    case 49: return "Hold a stone or stone pouch opposite the sling. Aim and use the sling hand.";
    case 50: return "A thief can try a lock without its key. A failed attempt can break the picks.";
    case 51: return "A cleric's emblem. Choose prayers in the priest book, including Turn Undead.";
    case 52: return "A paladin's emblem. Use the prayer book for Lay on Hands and other powers.";
    case 53: return "A study of cursed relics. Its diagram can be pieced together from fragments.";
    case 54: case 55: return "This scroll bears no playable spell. It cannot be cast or learned.";
    case 56: return "A message found among the bones. Read it for a clue.";
    case 59: return "A draught of youth. Drinking it to reverse ageing is unavailable.";
    case 60: return "Restores 12-33 HP to the drinker. At full health the dose is kept.";
    case 61: return "Reduces fire trap damage for 50 to 80 minutes.";
    case 62: return "Raises Strength to 20 for 50 to 80 minutes.";
    case 63: return "Restores 6-12 HP to the drinker. At full health the dose is kept.";
    case 64: return "Halves melee recovery for 50 to 80 minutes. Does not stack with Haste.";
    case 65: return "An incendiary oil. Throwing or igniting the oil is unavailable.";
    case 66: return "Use when wounded to heal 9-12 HP and cure illness. Healthy users waste it.";
    case 73: return "A rod used in a rite of rebirth. Face the subject of the rite before using it.";
    case 75: return "Highlights nearby enemies for 100 seconds. Use in hand.";
    case 76: case 330: case 331: case 332: case 333:
        return "Aim a fiery missile at a visible enemy. Fire resistance can stop it.";
    case 77: case 334: case 335: return "Aim a blast of cold at one visible enemy.";
    case 78: return "Aim a magic missile at one visible enemy.";
    case 79: return "May briefly hold one foe. Damage breaks the hold.";
    case 91: return "Seeks a visible foe. Hold a stone or stone pouch in the other hand.";
    case 97: return "One piece of a torn diagram. Look for its companions and the matching tome.";
    case 98: case 99: case 100: return "A torn piece of parchment. Compare it with the diagram in the tome.";
    case FOOTMANS_PICK: return "Use the pick just west of the stump in northeast Barovia. Press F to collect what you dig up.";
    case 110: return "Right-click to carry the seal or select it and press K. Face the rune and click it or press E.";
    case 115: return "A relic to raise against a weakened vampire. Face your foe before using it.";
    case 116: return "A holy emblem entrusted to the party. Keep it safe for the return journey.";
    case 117: return "Local currency. Coins in carried containers count when the party offers payment.";
    case 118: return "A feather from a wereraven. Keep this rare token for the journey home.";
    case 119: return "A fire ruby of exceptional value. Keep the gem for the return journey.";
    case 120: return "A formal summons from the count. Read the invitation before setting out.";
    case 121: return "A catalogue of rare objects. Consult it when the collection is complete.";
    case 122: return "Use the lens with a coded manuscript page in the opposite hand.";
    case 123: return "A Vistani draught tied to the mists. Drinking it advances the party's quest.";
    case 124: return "A small packet of golden dust. Use it in hand while facing a spirit.";
    case 125: return "A seal of elven lineage. Keep it with the party when exploring the tombs.";
    case 135: return "A finger preserved as a relic. It grants no command action in this version.";
    case 136: return "A desiccated heart. It cannot be activated by hand.";
    case 137: return "A ritual seed. Select it and press G to plant it on the ground in the grove.";
    case 138: return "A bound manual. There is no readable page for this volume.";
    case 139: return "A single card from a Vistani deck. Keep it with the other rare objects.";
    case 140: return "The count's own account. Compare his words with Van Richten's.";
    case 141: return "A hunter's account of the count. Read it alongside Strahd's version.";
    case 142: return "A hunter's guide to shapeshifters. Read it for clues about werebeasts.";
    case 143: return "A mage's personal record. Read the entries for clues.";
    case 160: return "A winged emblem of faith. It has no separate hand action.";
    case 166: return "Click or drag a mage scroll onto this book to learn it. Learning uses the scroll.";
    case 229: return "A loose leaf from Sasha's manuscript. Read it alongside the other pages.";
    case 230: case 231: return "A coded manuscript page. Hold the reading glass in the other hand.";
    case 232: return "The count's private notes. Read them for clues to his plans.";
    case 233: return "A parchment carried by the assassin. Read it to trace the attack.";
    case 234: return "An order issued in Strahd's name. Examine the writ for instructions.";
    case 235: return "A letter addressed to the Vistani. Read the count's message.";
    case 275: return "Instructions for consulting the catalogue. Read before using it.";
    case 276: return "A ritual of atonement. It cannot be cast as a cleric or mage spell.";
    case 277: return "A ritual for lifting a curse. It cannot be cast as an ordinary spell.";
    case 296: return "A ritual for disease. It cannot be cast like a Cure Disease prayer.";
    case PALADINS_EYEPATCH: return "A covering for one eye. Equip it in either hand and click that hand to examine it.";
    default: return NULL;
    }
}

static void container_notes(const GameData *game,int id,unsigned index,unsigned group,ItemNotes *n) {
    unsigned kind=game->original.container_kind[group];
    strcpy(n->type,campaign_belt_container(id) ? "Belt or pack" : "Container");
    const char *description=kind==4 ? "Protects spell scrolls. Letters and ordinary parchments do not fit." :
        kind==5 ? "Carry to lock or K holds the ring. Click a lock or press E to try the keys." :
        kind==6 ? "Stores arrows for a composite bow. Equip the quiver on your belt to shoot." :
        kind==3 ? "Carries stones and sling bullets. Arrows belong in a quiver." :
        group==20 ? "Contents add no carried weight. The bag itself still has weight." :
        kind<2 ? "Holds small items. Large gear and containers of the same kind do not fit." :
                  "Stores bulky gear too. Containers of the same kind cannot be nested.";
    strcpy(n->text,description);
    snprintf(n->detail,sizeof n->detail,"%u spaces   /   Limit %u lb",
             campaign_container_slots(game,index),game->original.container_limit[group]);
    strcpy(n->hint,"Enter opens it. Drag items in or out.");
}

static void armour_notes(const GameData *game,const CampaignMember *pc,int id,const uint8_t *d,ItemNotes *n) {
    static const char *const places[]={"Shield","Head","Body armour","Ring","Glove slot","Body accessory","Outer garment"};
    unsigned kind=d[47];
    strcpy(n->type,places[kind-2]);
    const char *text=NULL;
    switch (id) {
    case 67: text="A ring meant to slow a fall. It provides no falling protection in this version."; break;
    case 68: text="Reduces the damage dice of certain area traps. It does not stop all fire."; break;
    case 69: text="Prevents paralysis from monster attacks while worn."; break;
    case 70: text="Improves armour class by 1. Wearing two gives the same benefit as one."; break;
    case 71: text="Wear to recover 1 HP per 1080 ticks. Two rings do not stack."; break;
    case 72: text="Doubles third-level mage planning slots. Two rings do not stack."; break;
    case 81: text="Sets base AC to 5 or better without body armour. Robes are compatible."; break;
    case 83: text="Wear in the accessory slot for +1 Dexterity."; break;
    case 84: text="Adds 3 to melee attack rolls. It does not raise the Strength score."; break;
    case 85: text="A charm against ageing. It has no active longevity effect in this version."; break;
    case 86: text="A talisman of luck. It grants no saving throw bonus in this version."; break;
    case 92: text="An elven crown. It fits the head slot and belongs to a rare collection."; break;
    case 103: text="Lightning traps reroll with smaller dice while held. The save target rises by 2."; break;
    default:
        if (kind==2) text="Occupies one hand. Pair with a one-handed weapon or leave the other hand free.";
        if (kind==3) text="Protects the head. Its armour adjustment combines with body armour.";
        if (kind==4) text=campaign_class_permits(game,pc,id) ?
            "This character can wear it. It replaces a robe or other body armour." :
            "This character's class cannot wear it. Check lighter armour or a robe.";
        if (kind==8) text="Worn in place of body armour. Compatible with the Armor spell.";
        break;
    }
    if (text) strcpy(n->text,text);
    bool heavy=game->improved_equipment && gp_fighter_thief(pc) && gp_body(id)==GP_HEAVY;
    if (heavy) {
        GpDecision fit=gp_decide(game,NULL,pc,GP_WEAR,id);
        strcpy(n->text,fit.allowed ? "Heavy armour. Lock picks still work. You cannot inspect mechanisms." : fit.reason);
    }
    if (kind<=4 || kind==8) {
        snprintf(n->detail,sizeof n->detail,"Armour class %+d   /   Lower is better",(int)(int8_t)d[52]-d[55]);
        if (d[55]) snprintf(n->hint,sizeof n->hint,"Includes enchantment +%u",d[55]);
        else if (heavy) strcpy(n->hint,"Remove before returning to Original.");
        else if (kind==4) strcpy(n->hint,id==12 || id==16 ? "Thieves can wear this armour." : "Unsuitable for thieves or pure mages.");
        else if (kind==2) strcpy(n->hint,"No second shield or two-handed weapon.");
    } else strcpy(n->detail,"Right-click in your pack to equip.");
}

/* Show the equipped rule once, before Strength and target defences. */
static void weapon_notes(const GameData *game,const CampaignMember *pc,int id,const uint8_t *d,ItemNotes *n,bool ascending) {
    bool arrow=d[47]==15, bow=id==48, thrown=id==46 || id==47 || id==87 || id==89 || id==90 || id==MAGIC_STONE;
    bool two=(d[53]&3)==2;
    strcpy(n->type,arrow ? "Arrow" : thrown ? "Thrown weapon" : two ? "Two hands" : "One hand");
    const char *text;
    if (arrow) text=id==88 ? "The original arrow has no damage roll, even against undead." :
                             "Bow ammunition. An empty belt quiver draws spare arrows from your pack.";
    else if (bow) text="Equip a quiver on your belt. Aim and click the bow hand to fire an arrow.";
    else if (thrown) text=id==90 ? "Adds 20 lightning damage unless resisted. Pick it up after throwing." :
        id==87 || id==89 ? "Reverses course once. Can hit on the way back." :
        id==MAGIC_STONE ? "A stone charged with a prayer. Aim and click the holding hand to throw." :
                            "Aim and click the hand to throw. Retrieve it where it lands.";
    else if (id==ROD_OF_SMITING) text="Bypasses normal weapon resistance. Deals 14-28 damage against golems.";
    else if (id==38 || id==248 || id==249)
        text="Two-handed. Reaches from the rear indoors. Mages and clerics can wield it.";
    else if (id==44) text="Two-handed. Reaches from the rear indoors. Clerics cannot wield it.";
    else if (id==45) text="Two-handed. Reaches from the rear indoors. Clerics cannot wield it.";
    else if (id==43 || id==104 || id==159 || id==258 || id==259)
        text="Mages can wield this blade. Clerics cannot. Paired daggers can strike independently.";
    else if (id==37 || id==246 || id==247)
        text="A blunt mace for close combat. A cleric can pair it with a shield.";
    else if (id==42 || id==256 || id==257)
        text="A one-handed hammer. Its blunt head makes it suitable for a cleric.";
    else if (id==36 || id==244 || id==245)
        text="A chopping blade on a short haft. Leaves room for a shield. Unsuitable for clerics.";
    else if (id==39 || id==250 || id==251)
        text="A light blade suited to thieves and warriors. Clerics cannot wield it.";
    else if (id==40 || id==252 || id==253)
        text="A long, one-handed blade. Pair it with a shield. Clerics cannot wield it.";
    else if (id==41 || id==254 || id==255)
        text="A broad cutting blade. Leaves one hand free. Clerics cannot wield it.";
    else text="An edged weapon for close combat. Clerics cannot attack with it.";
    strcpy(n->text,text);
    if (arrow || bow) {
        if (game->improved_archery) {
            unsigned magic=arrow ? d[55] : 0;
            if (id==88) strcpy(n->text,"Bow shots slay susceptible undead. Protected foes take normal arrow damage.");
            snprintf(n->detail,sizeof n->detail,"Bow damage %u-%u%s",1+magic,6+magic,
                     magic ? " including magic" : bow ? " plus arrow magic" : "");
        } else strcpy(n->detail,"Arrows have no damage roll in this game.");
        strcpy(n->hint,arrow ? "Belt quiver   /   One arrow per shot" : "Requires a belt quiver");
        return;
    }
    const uint8_t *dice=d;
    unsigned bonus=thrown ? d[55] : (unsigned)campaign_magic_damage(game,id);
    if (dice && dice[56] && dice[57]) {
        unsigned lo=dice[56]*(1u+dice[58])+bonus,hi=dice[56]*(dice[57]+dice[58])+bonus;
        snprintf(n->detail,sizeof n->detail,"Base damage %u-%u   /   %.1f s delay",lo,hi,
                      (thrown ? 18 : 9*((d[53]>>2)&15))*CAMPAIGN_TICK_SECONDS);
    }
    const char *fit=arrow ? "Belt quiver" : campaign_class_permits(game,pc,id) ? "Can wield" : "Cannot wield";
    if (game->improved_weapons && !thrown && d[55] && d[55]<=3)
        snprintf(n->hint,sizeof n->hint,"%s   /   Hit +%u, damage includes magic",fit,d[55]);
    else if (ascending && !thrown && d[55])
        snprintf(n->hint,sizeof n->hint,"%s   /   Magic attack -%u",fit,d[55]);
    else if (d[55]) snprintf(n->hint,sizeof n->hint,"%s   /   %s +%u",fit,thrown ? "Damage includes" : "Enchantment (hit target)",d[55]);
    else snprintf(n->hint,sizeof n->hint,"%s   /   %s",fit,arrow ? "One arrow per shot" : thrown || bow ?
                  "Aim before firing" : "Strength applies to damage");
}

static void describe_item(const GameData *game,const Campaign *party,const CampaignMember *pc,
                          int id,bool known,bool equipped,ItemNotes *n) {
    const uint8_t *d=campaign_item(game,(unsigned)id);
    *n=(ItemNotes){0};
    inventory_title(game,id,known,n->title);
    if (!d) { strcpy(n->text,"Drag an item here to move it."); return; }
    strcpy(n->type,equipped ? "Equipped" : "Backpack");
    if (!known && id!=166 && campaign_magical_item(game,id)) {
        strcpy(n->text,"Give it to the caster of Improved Identify. Keep it outside containers when casting.");
        if (game->improved_equipment && gp_fighter_thief(pc) && d[47]==4)
            strcpy(n->hint,"Heavy armour blocks inspection. Picks still work.");
        if (campaign_senses(party,SENSE_MAGIC)) strcpy(n->detail,"Detect Magic reveals an aura.");
        return;
    }
    int group=campaign_container_index(game,id),spell=campaign_scroll_spell(game,id);
    unsigned kind=d[47];
    if (spell>=0) scroll_notes(game,id,(unsigned)spell,n);
    else if (group>=0) container_notes(game,id,(unsigned)group,d[49],n);
    else if (id==49 || id==91) {
        strcpy(n->type,"Sling");
        strcpy(n->text,object_note(id));
        strcpy(n->detail,"Damage depends on the loaded stone.");
        strcpy(n->hint,"Aim and use the sling hand.");
    }
    else if (kind==1) strcpy(n->text,"This container has no accessible storage in this version.");
    else if (kind>=2 && kind<=8) armour_notes(game,pc,id,d,n);
    else if ((kind>=9 && kind<=11) || kind==15 || id==48 || id==90 || id==MAGIC_STONE)
        weapon_notes(game,pc,id,d,n,false);
    else if (kind==12 || id==50) {
        strcpy(n->type,id==50 ? "Lock picks" : "Key");
        strcpy(n->text,id==50 ? object_note(id) : "Fits a matching lock. A key ring lets you try its keys together.");
        strcpy(n->detail,"Right-click to carry or select and press K.");
        strcpy(n->hint,"Face the lock and click it or press E.");
    } else if (id==58 || id==164) {
        strcpy(n->type,"Sling ammunition");
        strcpy(n->text,id==58 ? "A sling bullet. A cleric can enchant it with Magical Stones while holding it." :
                               "An ordinary stone. Hold it while casting Magical Stones to make a throwing weapon.");
        strcpy(n->detail,"Fits a sling pouch.");
    } else if (id>=HAND_CHILL && id<=HAND_LICH) {
        static const unsigned spells[]={SPELL_CHILL,SPELL_VAMPIRIC,SPELL_CLAWS,SPELL_CAUSE_LIGHT,
            SPELL_CAUSE_SERIOUS,SPELL_CAUSE_CRITICAL,SPELL_HARM,SPELL_FLAME_BLADE,SPELL_LICH};
        char summary[128];
        strcpy(n->type,"Conjured weapon");
        strcpy(n->text,spell_summary(game,spells[id-HAND_CHILL],summary));
        strcpy(n->detail,"Temporary. Cannot be moved or stored.");
    } else {
        const char *text=object_note(id);
        if (text) strcpy(n->text,text);
        if (campaign_wand(id) && d[49]>=1 && d[49]<=11) {
            strcpy(n->type,"Wand");
            strcpy(n->hint,id==75 ? "Click hand or press Z (right) / X (left)." : "Click hand or Z / X, then click a foe.");
            snprintf(n->detail,sizeof n->detail,"%u charges left. Equip in either hand.",12u-party->wand_spent[d[49]-1]);
        } else if (campaign_document(id) || id==53 || id==PALADINS_EYEPATCH) {
            strcpy(n->type,"Document");
            strcpy(n->detail,"Hold and press U to read.");
            if (id==230 || id==231) strcpy(n->hint,"Z uses the right hand. X uses the left.");
        } else if (id==FOOTMANS_PICK || id==60 || id==63 || campaign_timed_potion(id) || id==66 || id==123 || id==73 || id==115 || id==121 || id==122) {
            strcpy(n->type,"Either hand");
            strcpy(n->detail,"Hold and press U to use.");
            strcpy(n->hint,"Z uses the right hand. X uses the left.");
        } else if (id==276 || id==277 || id==296) strcpy(n->type,"Ritual scroll");
    }
    if (!n->title[0]) {
        strcpy(n->title,"Unnamed object");
        strcpy(n->text,"This entry has no recorded use.");
    }
}

/* The right-click shortcut chooses the destination, validates both slots
   and applies the hand mask. Inventory pauses simulation. Cache the
   result until the hovered slot changes or another input can edit it. */
static const char *armour_comparison(App *a,const Campaign *party,unsigned member,unsigned slot) {
    unsigned key=1+member*CAMPAIGN_SLOTS+slot;
    char *text=a->armour_preview.text;
    if (a->armour_preview.key==key) return text;
    a->armour_preview.key=key;
    const CampaignMember *pc=party->party+member;
    for (unsigned i=PACK_SLOTS;i<CAMPAIGN_SLOTS;++i) {
        int id=pc->inventory[i];
        if (id>=0 && !(pc->identified&(1u<<i)) && campaign_magical_item(&a->game,id)) {
            strcpy(text,"Identify worn gear to compare AC.");
            return text;
        }
    }
    Campaign trial=*party;
    if (!campaign_equip_pack(&trial,&a->game,member,slot)) {
        strcpy(text,"No legal equipment slot.");
        return text;
    }
    int before=ascending_ac(campaign_current_ac(party,&a->game,pc));
    int after=ascending_ac(campaign_current_ac(&trial,&a->game,trial.party+member));
    snprintf(text,sizeof a->armour_preview.text,"AC %d    New AC %d    Change %+d",before,after,after-before);
    return text;
}

static const char *ascending_spell(unsigned id) {
    switch (id) {
    case SPELL_ARMOR: return "Unarmoured AC 14 or better until damage reaches 8 plus target mage level.";
    case SPELL_SHIELD: return "Lasts 5 minutes per mage level. No change to melee AC.";
    case SPELL_BLUR: return "Enemy attacks take -2 for 3 minutes plus 1 per mage level.";
    case SPELL_SLOW: return "Slows enemy actions. Melee against them gains +4. No timed expiry.";
    default: return NULL;
    }
}

static void item_panel(App *a,const Campaign *party,const CampaignMember *pc,int slot) {
    const uint32_t cream=0xffffecd0u,gold=0xffffd689u;
    ItemNotes n;
    bool known=(pc->identified & (1u<<slot))!=0;
    describe_item(&a->game,party,pc,pc->inventory[slot],known,slot>=PACK_SLOTS,&n);
    int id=pc->inventory[slot];
    const uint8_t *item=campaign_item(&a->game,(unsigned)id);
    if (ascending_display(a) && item && (known || !campaign_magical_item(&a->game,id))) {
        int spell=campaign_scroll_spell(&a->game,id);
        unsigned kind=item[47];
        if (spell>=0) {
            const char *effect=ascending_spell((unsigned)spell);
            if (effect && campaign_spell_supported(spell)) strcpy(n.text,effect);
        } else if (kind>=2 && kind<=8) {
            if (id==81) strcpy(n.text,"Sets base AC to 15 or better without body armour. Robes are compatible.");
            if (kind<=4 || kind==8)
                snprintf(n.detail,sizeof n.detail,"Armour class %+d   /   Higher is better",
                         protection_change((int)(int8_t)item[52]-item[55]));
            if (item[55] && (kind<=4 || kind==8))
                snprintf(n.detail,sizeof n.detail,"AC %+d    Armour %+d    Magic +%u",
                    protection_change((int)(int8_t)item[52]-item[55]),-(int)(int8_t)item[52],item[55]);
            if (slot<PACK_SLOTS && !party->cursor_item && !a->drag.active && !a->item_selected) {
                const char *comparison=armour_comparison(a,party,(unsigned)(pc-party->party),(unsigned)slot);
                strcpy(n.hint,comparison);
            }
        } else if (kind>=9 && kind<=11 && id!=49 && id!=91 && item[55])
            weapon_notes(&a->game,pc,id,item,&n,true);
    }
    reading(a,538,99,376,27,1,n.title,gold);
    box(a,559,132,334,1,0xffbb8756u);
    if (item) {
        char line[80];
        snprintf(line,sizeof line,"%s     /     %u%s lb",n.type,item[48]/2,item[48]%2 ? ".5" : "");
        reading(a,540,141,372,20,1,line,cream);
    }
    reading_lines(a,540,172,372,20,3,n.text,cream);
    reading(a,540,243,372,19,0,n.detail,gold);
    bool inactive=(known || !campaign_magical_item(&a->game,pc->inventory[slot]))
        && (slot==HAND_RIGHT || slot==HAND_LEFT)
        && !(campaign_hand_mask(&a->game,pc)&(1u<<(slot-HAND_RIGHT)));
    if (a->game.expanded_warrior && (slot==HAND_RIGHT || slot==HAND_LEFT)) {
        CampaignHand at=campaign_hand(&a->game,pc,slot-HAND_RIGHT);
        if (at.focus) {
            CombatMath math;
            campaign_melee_preview(party,&a->game,pc,at,&math);
            if (math.focus && a->game.expanded_warrior==WARRIOR_REVISED)
                strcpy(n.hint,math.focus==FOCUS_FIGHTER ? "Fighter +1 to hit with one melee weapon" :
                                                         "Ranger +1 to hit with the left weapon");
            else if (!math.focus && a->game.expanded_warrior==WARRIOR_REVISED)
                strcpy(n.hint,"Ranger needs a lighter load");
            else if (math.focus) strcpy(n.hint,math.focus==FOCUS_FIGHTER ?
                "Fighter +1 to hit with one plain weapon" : "Ranger +1 to hit with the left dagger");
        }
        else if (at.usable && a->game.expanded_warrior==WARRIOR_REVISED) {
            for (int k=0;k<PARTY_CLASSES;++k) {
                if (pc->levels[k]<7 || pc->levels[k]>20) continue;
                if (pc->classes[k]==0) strcpy(n.hint,"Fighter needs one melee weapon");
                if (pc->classes[k]==2 && slot==HAND_LEFT) {
                    GpBody body=gp_body(pc->inventory[BODY_ARMOR]);
                    strcpy(n.hint,body==GP_HEAVY || body==GP_ANCIENT_PLATE ?
                           "Ranger needs lighter armour" : "Ranger needs two active melee weapons");
                }
            }
        }
    }
    reading(a,540,268,372,19,0,inactive ? "Inactive hand" : n.hint,gold);
}

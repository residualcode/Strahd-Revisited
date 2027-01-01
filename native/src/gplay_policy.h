#ifndef STRAHD_GPLAY_POLICY_H
#define STRAHD_GPLAY_POLICY_H
#include "campaign.h"

/* WEAR takes a proposed item. Other actions always read the actor's current
   body. Worn permissions never imply casting or skill permissions. */
typedef enum { GP_WEAR=70, GP_PICK, GP_INSPECT, GP_LISTEN, GP_DISARM, GP_HIDE, GP_BACKSTAB, GP_RANGER_LIGHT } GpAction;
typedef struct { bool allowed; const char *reason; unsigned level; int body; } GpDecision;

typedef enum { GP_UNKNOWN, GP_CLOTH, GP_LEATHER, GP_ELVEN_CHAIN, GP_ANCIENT_PLATE, GP_HEAVY } GpBody;
static inline GpBody gp_body(int id) {
    switch (id) {
    case -1: case 8: case 10: case 93: case 266: case 267: case 293: return GP_CLOTH;
    case 12: case 236: case 238: return GP_LEATHER;
    case 16: return GP_ELVEN_CHAIN;
    case 95: return GP_ANCIENT_PLATE;
    case 14: case 22: case 262: case 286: case 18: case 20: case 24: return GP_HEAVY;
    default: return GP_UNKNOWN;
    }
}

static inline bool gp_fighter_thief(const CampaignMember *pc) {
    return pc->classes[2]==255 && ((pc->classes[0]==0 && pc->classes[1]==5)
        || (pc->classes[0]==5 && pc->classes[1]==0));
}

static inline bool gp_requires_improved(const CampaignMember *pc) {
    return gp_fighter_thief(pc) && gp_body(pc->inventory[BODY_ARMOR])==GP_HEAVY;
}

/* Return a static instruction before mutating any session state. Inspect
   retained records too, regardless of HP, current eligibility or XP mode. */
static inline const char *gp_original_error(const Campaign *party) {
    for (unsigned i=0;i<campaign_size(party);i++)
        if (gp_requires_improved(&party->party[i]))
            return "REMOVE HEAVY FIGHTER/THIEF ARMOUR FIRST";
    for (unsigned i=0;i<PARTY_TEMPLATES;i++)
        if (((party->departed_mask|party->waiting_mask)&(1u<<i)) && gp_requires_improved(&party->departed[i]))
            return "REJOIN COMPANION AND REMOVE HEAVY ARMOUR FIRST";
    return NULL;
}

static inline GpDecision gp_decide(const GameData *game, const Campaign *party,
                                   const CampaignMember *pc, GpAction action, int body) {
    bool ranger=action==GP_RANGER_LIGHT, thief=false;
    unsigned level=0;
    for (unsigned k=0;k<PARTY_CLASSES;++k) {
        if (pc->classes[k]==5) thief=true;
        if (pc->classes[k]==(ranger ? 2 : 5)) level=pc->levels[k];
    }
    if (action!=GP_WEAR) body=pc->inventory[BODY_ARMOR];
    GpBody kind=gp_body(body);
    const char *why=NULL;
    if (action==GP_WEAR) {
        const uint8_t *d=campaign_item(game,(unsigned)body);
        if (body!=-1 && (!d || (d[47]!=8 && d[47]!=4))) why="USE A BODY ITEM";
        else if (druid(pc) && kind!=GP_CLOTH && kind!=GP_LEATHER) why="DRUID NEEDS CLOTH OR LEATHER";
        else if (bard(pc) && kind!=GP_CLOTH && kind!=GP_LEATHER) why="BARD NEEDS CLOTH OR LEATHER";
        else if (d && d[47]==4) {
            if (pc->classes[0]==4 && pc->classes[1]==255) why="MAGES NEED A ROBE";
            else if (thief && kind!=GP_LEATHER && kind!=GP_ELVEN_CHAIN && kind!=GP_ANCIENT_PLATE) {
                if (kind!=GP_HEAVY || !gp_fighter_thief(pc)) why="THIEF NEEDS LIGHTER ARMOUR";
                else if (game->game_id!=GD_STRAHD || !game->improved_equipment)
                    why="NEEDS IMPROVED MULTICLASS EQUIPMENT";
                else if (!campaign_founder_valid(game,pc) || !pc->levels[0] || !pc->levels[1]
                         || pc->levels[0]>20 || pc->levels[1]>20 || !campaign_participates(pc))
                    why="FIGHTER/THIEF CANNOT EQUIP THAT NOW";
            }
        }
        return (GpDecision){!why,why,level,body};
    }

    bool active=false;
    if (party) for (unsigned i=0;i<campaign_size(party);i++) if (pc==party->party+i) active=true;
    if (!active || !campaign_participates(pc)) why="CHARACTER CANNOT ACT NOW";
    else if (!level) why=ranger ? "CHOOSE A RANGER" : "Choose a Thief";
    /* The original pick test knows only the first participating Thief's
       level. Its caller supplies no game and keeps all key and RNG checks. */
    else if (action==GP_PICK) return (GpDecision){true,NULL,level,body};
    else if (!game || game->game_id!=GD_STRAHD) why="STRAHD ONLY";
    else if (action==GP_INSPECT && !party->active) why="Ability unavailable";
    else if (action==GP_DISARM) why="CANNOT DISARM THIS MECHANISM";
    else if (action!=GP_INSPECT && action!=GP_LISTEN && action!=GP_HIDE &&
             action!=GP_BACKSTAB && !ranger) why="UNKNOWN ACTION";
    else if (kind==GP_UNKNOWN || (body!=-1 && !campaign_item(game,(unsigned)body))) why="CHECK BODY EQUIPMENT";
    else if (kind==GP_HEAVY) why="Armour prevents inspection";
    else if (campaign_strength(pc)<2 || campaign_strength(pc)>23) why="CHECK STRENGTH";
    else {
        bool mobile=action==GP_HIDE || action==GP_BACKSTAB || ranger;
        if (mobile && kind==GP_ANCIENT_PLATE) why="NEEDS LIGHTER ARMOUR";
        else if (campaign_load_band(party,game,pc)>(mobile ? 1u : 3u)) why="REDUCE CARRIED WEIGHT";
        else if (action==GP_INSPECT &&
                 (pc->hand_ready[0]>party->combat_tick || pc->hand_ready[1]>party->combat_tick))
            why="Hands still recovering";
        else if (mobile) {
            bool dagger=false;
            for (unsigned h=0;h<PARTY_HANDS && !why;h++) {
                int id=pc->inventory[HAND_RIGHT+h];
                const uint8_t *d=campaign_item(game,(unsigned)id);
                if (id!=-1 && !d) why="CHECK HAND EQUIPMENT";
                else if (d && d[47]==2) why="REMOVE SHIELD FIRST";
                else if (d && (d[53]&3)==2) why="PUT AWAY TWO-HANDED WEAPON";
                else if (ranger && (!d || !campaign_hand(game,pc,h).usable || (d[53]&3)!=0))
                    why="NEEDS TWO LIGHT WEAPONS";
                if (id==43 && pc->hand_ready[h]<=party->combat_tick && campaign_hand(game,pc,h).usable) dagger=true;
            }
            if (!why && campaign_hand_mask(game,pc)!=3) why="CHECK HAND PAIRING";
            if (!why && action==GP_BACKSTAB && !dagger) why="NEEDS A READY DAGGER";
        }
    }
    return (GpDecision){!why,why,level,body};
}
#endif

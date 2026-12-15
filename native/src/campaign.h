#ifndef STRAHD_CAMPAIGN_H
#define STRAHD_CAMPAIGN_H

#include "game_data.h"

/* Only the founding pair is authored during character creation. */
enum { CAMPAIGN_FOUNDERS = 2, CAMPAIGN_PARTY = CAMPAIGN_FOUNDERS, PARTY_CAPACITY = 4, PARTY_TEMPLATES = 10, CAMPAIGN_SLOTS = 21, CAMPAIGN_DROPS = 4 };
enum {
    PACK_SLOTS = 12, ACCESSORY_LEFT = 12, ACCESSORY_RIGHT,
    HAND_RIGHT, HAND_LEFT, BODY_ARMOR, HEAD_ARMOR, GLOVES, BELT_CONTAINER, BODY_ACCESSORY
};
enum { CAMP_CONTAINERS = 3, CAMP_CONTAINER_SLOTS = 8 };
enum { PARTY_CLASSES = 3, PARTY_HANDS = 2, ATTACK_AUTO = -1 };
enum { STRENGTH, DEXTERITY, CONSTITUTION, INTELLIGENCE, WISDOM, CHARISMA, ATTRIBUTES };
enum { SPELL_TIERS = 8, SPELLS_PER_TIER = 10, SPELLS_PER_BOOK = SPELL_TIERS*SPELLS_PER_TIER };
enum { SPELL_MAGE, SPELL_PRIEST, SPELL_BOOKS };
enum { SPELL_ARMOR = 0, SPELL_MAGIC_MISSILE = 5, SPELL_BLUR = 11, SPELL_IMPROVED_IDENTIFY = 12,
       SPELL_CURE_LIGHT = 81,
       SPELL_CURE_SERIOUS = 110, SPELL_CURE_CRITICAL = 120, SPELL_HEAL = 130 };
enum { CREATION_RACES = 6, CREATION_ALIGNMENTS = 6, CREATION_FACES = 17, PORTRAIT_SEX_STRIDE = 23 };
typedef enum {
    CREATE_FIGHTER, CREATE_CLERIC, CREATE_MAGE, CREATE_FIGHTER_CLERIC, CREATE_FIGHTER_MAGE,
    CREATION_CLASSES
} CreationClass;
#define CAMPAIGN_SECONDS_PER_HOUR 60.0
#define CAMPAIGN_TICK_SECONDS (CAMPAIGN_SECONDS_PER_HOUR / 1080)

typedef struct {
    unsigned level;
    uint32_t x_fixed, y_fixed;
    double degrees; /* Original heading, measured from positive grid y. */
} AreaArrival;

typedef struct {
    char name[17];
    int hp, max_hp;
    int portrait_offset; /* Relative to the original RES1 portrait group, or -1. */
    uint8_t attributes[ATTRIBUTES], base_attributes[ATTRIBUTES];
    uint8_t classes[PARTY_CLASSES], levels[PARTY_CLASSES], race, sex, alignment;
    unsigned age;
    unsigned exceptional_strength, base_exceptional_strength;
    uint32_t experience[PARTY_CLASSES];
    uint64_t hand_ready[PARTY_HANDS];
    uint8_t spellbook[SPELL_BOOKS][SPELLS_PER_BOOK]; /* Ready high nibble, planned low nibble. */
    unsigned spell_armor;
    uint64_t blur_until;
    int base_armor_class;
    uint32_t identified;
    int16_t inventory[CAMPAIGN_SLOTS];
} CampaignMember;

typedef struct {
    uint32_t x_fixed, y_fixed;
    unsigned heading, wait;
    int hp;
    bool awake;
} AssassinStart;

typedef struct {
    bool active, arrived;
    uint32_t random;
    CampaignMember party[PARTY_CAPACITY];
    /* The occupied prefix has exactly two founders (ID zero).
       Nonzero IDs follow companions through swaps, independent of names.
       Each is the original roster index plus one. */
    uint8_t companion[PARTY_CAPACITY];
    uint16_t departed_mask;
    CampaignMember departed[PARTY_TEMPLATES];
    uint8_t original_flags[32];
    unsigned cursor_item; /* Item ID plus one, or zero. */
    bool cursor_identified;
    unsigned assassin;
    int assassin_hp;
    uint64_t combat_tick;
    uint64_t spell_ready; /* One original spell window for the active party. */
    double combat_remainder;
    unsigned next_hand;
    unsigned loot;
    unsigned hour;
    double hour_elapsed;
    bool camp_contents_available;
    int16_t camp_contents[CAMP_CONTAINERS][CAMP_CONTAINER_SLOTS];
} Campaign;

static inline unsigned campaign_size(const Campaign *campaign) {
    unsigned size = CAMPAIGN_FOUNDERS;
    for (unsigned i = 0; i < PARTY_CAPACITY && size < PARTY_CAPACITY; ++i)
        if (campaign->companion[i]) ++size;
    return size;
}

bool campaign_template(const GameData *game, unsigned id, CampaignMember *out);

typedef struct {
    unsigned count, slot;
    /* At most one extra ground grant can follow a replacement. */
    unsigned items[CAMPAIGN_SLOTS+1];
    bool identified[CAMPAIGN_SLOTS+1];
} PartyTransfer;

/* Apply only to a private campaign until all requested drops have been reserved. */
bool campaign_join(Campaign *draft, const GameData *game, unsigned id, unsigned replace, PartyTransfer *transfer);
bool campaign_leave_maze(Campaign *draft, PartyTransfer *transfer);
bool campaign_supported_companion(unsigned id);
unsigned campaign_decline_flag(unsigned id);
bool campaign_recruit_available(const Campaign *campaign, unsigned id);

typedef struct {
    bool usable;
    unsigned dice, sides, per_die, recovery;
    int strength_damage, weapon_modifier;
} CampaignHand;

typedef enum { ATTACK_UNUSABLE, ATTACK_RECOVERING, ATTACK_MISS, ATTACK_HIT } CampaignAttackStatus;
typedef struct {
    CampaignAttackStatus status;
    unsigned member, hand;
    int damage;
} CampaignAttack;

typedef enum {
    CAST_OK, CAST_UNAVAILABLE, CAST_UNPREPARED, CAST_RECOVERING, CAST_INVALID_TARGET
} CampaignCast;

typedef struct {
    int amount;
    bool immune;
} SpellResult;

typedef enum { SAVE_STATUS, SAVE_PROJECTILE } CampaignSave;

extern const AreaArrival campaign_start, campaign_destination;
extern const unsigned campaign_drop_types[CAMPAIGN_DROPS];
extern const unsigned campaign_drop_aim[CAMPAIGN_DROPS];

bool campaign_begin(Campaign *campaign, GameData *game, uint32_t seed);
bool campaign_begin_fresh(Campaign *campaign, GameData *game,
                          const CampaignMember party[CAMPAIGN_FOUNDERS], uint32_t seed);
bool campaign_creation_class(const GameData *game, unsigned race, CreationClass profession);
bool campaign_create_member(Campaign *random, const GameData *game, CampaignMember *member,
                            unsigned race, CreationClass profession);
bool campaign_creation_face(unsigned sex, unsigned face);
bool campaign_creation_name(CampaignMember *member, const char *name);
void campaign_creation_adjust(const GameData *game, CampaignMember *member, unsigned stat, int change);
bool campaign_load_quick_start_assassin(GameData *game, AssassinStart *saved);
bool campaign_place_opening(Campaign *campaign, GdMap *map, const GameData *game, const AssassinStart *saved);
bool campaign_has_item(const Campaign *campaign, unsigned type);
unsigned campaign_count_item(const Campaign *campaign, unsigned type);
enum { BAROVIAN_COIN = 117 };
bool campaign_carries_item(const Campaign *campaign, const GameData *game, unsigned item);
bool campaign_cursor_contains(const Campaign *campaign, const GameData *game, unsigned item);
/* One visited set spans party, cursor, nested contents and all live drops. */
typedef struct { bool groups[CAMP_CONTAINERS]; } ContainerOwners;
bool campaign_owners(const Campaign *campaign, const GameData *game, ContainerOwners *owners);
bool campaign_ground_owner(const Campaign *campaign, const GameData *game, int type, ContainerOwners *owners);
bool campaign_coin_offer(const Campaign *campaign, const GameData *game, unsigned *count);
bool campaign_take_coin(Campaign *campaign, const GameData *game, unsigned remaining);
bool campaign_take_item(Campaign *campaign, unsigned type);
bool campaign_grant_item(Campaign *campaign, const GameData *game, unsigned type);
bool campaign_flag(const Campaign *campaign, unsigned flag);
void campaign_set_flag(Campaign *campaign, unsigned flag);
void campaign_clear_flag(Campaign *campaign, unsigned flag);
bool campaign_add_item(Campaign *campaign, unsigned type);
bool campaign_stow_item(Campaign *campaign, unsigned type, bool identified);
bool campaign_stow_member(Campaign *campaign, unsigned member, unsigned type, bool identified);
bool campaign_cursor_exchange(const GameData *game, CampaignMember *member, unsigned slot,
                              int *item, bool *identified);
static inline bool tome_join(int held, int target) {
    return target == 53 && held >= 97 && held <= 100;
}
bool campaign_exchange_held(Campaign *campaign, const GameData *game, unsigned member, unsigned slot);
bool campaign_can_use_equipped(const Campaign *campaign, unsigned member, unsigned slot);
typedef enum { USE_UNAVAILABLE, USE_CONSUMED, USE_FULL_HP } CampaignUse;
CampaignUse campaign_use_equipped(Campaign *campaign, unsigned member, unsigned slot);
bool campaign_move_item(Campaign *campaign, const GameData *game,
                        unsigned from_member, unsigned from_slot, unsigned to_member, unsigned to_slot);
void campaign_set_item(CampaignMember *member, unsigned slot, int type, bool identified);
unsigned campaign_hand_mask(const GameData *game, const CampaignMember *member);
int campaign_armor_class(const GameData *game, const CampaignMember *member);
bool campaign_belt_container(unsigned type);
bool campaign_item_movable(int type);
unsigned campaign_item_icon(const uint8_t *definition);
int campaign_camp_container(const Campaign *campaign, const GameData *game, unsigned container);
bool campaign_ready(const Campaign *campaign);
void campaign_finish(Campaign *campaign);
void campaign_advance_time(Campaign *campaign, double seconds);
bool campaign_party_alive(const Campaign *campaign);
unsigned campaign_thac0(const CampaignMember *member);
int campaign_strength_attack(const GameData *game, const CampaignMember *member);
int campaign_strength_damage(const GameData *game, const CampaignMember *member);
uint32_t campaign_next_level_xp(const GameData *game, const CampaignMember *member, unsigned class_slot);
unsigned campaign_award_experience(Campaign *campaign, const GameData *game, unsigned type);
unsigned campaign_save_target(const GameData *game, const CampaignMember *member, CampaignSave kind);
bool campaign_swap_slots(Campaign *campaign, unsigned first, unsigned second);
void campaign_swap_members(Campaign *campaign);
void campaign_advance_combat(Campaign *campaign, double elapsed);
CampaignHand campaign_hand(const GameData *game, const CampaignMember *member, unsigned hand);
int campaign_target(Campaign *campaign, bool indoor, unsigned sector);
int campaign_strike_at(Campaign *campaign, const GameData *game, int type, bool indoor, unsigned sector);
CampaignAttack campaign_attack_from(Campaign *campaign, const GameData *game, unsigned type, int hand, bool indoor);
bool campaign_attack_ready(const Campaign *campaign, const GameData *game);
unsigned campaign_load_band(const Campaign *campaign, const GameData *game, const CampaignMember *member);
int campaign_hit_target(const GameData *game, const CampaignMember *member, CampaignHand weapon, int armor_class);
CampaignAttack campaign_attack(Campaign *campaign, const GameData *game, unsigned type, int hand);
int campaign_roll(Campaign *campaign, unsigned count, unsigned sides, int per_die, int bonus);
int campaign_enemy_strike(Campaign *campaign, const GameData *game, int type);
int campaign_hurt_member(CampaignMember *member, int damage);
int campaign_enemy_hit_target(const GameData *game, const CampaignMember *member, const uint8_t *npc);
const uint8_t *campaign_npc(const GameData *game, unsigned type);
const uint8_t *campaign_item(const GameData *game, unsigned type);
void campaign_item_name(const GameData *game, unsigned type, char name[41]);
unsigned campaign_spell_slots(const GameData *game, const CampaignMember *member, unsigned book, unsigned tier);
unsigned campaign_spell_planned(const GameData *game, const CampaignMember *member, unsigned book, unsigned tier);
bool campaign_spell_supported(unsigned spell);
bool campaign_plan_spell(const GameData *game, CampaignMember *member, unsigned spell, int change);
CampaignCast campaign_spell_status(const GameData *game, const Campaign *campaign, unsigned caster, unsigned spell);
CampaignCast campaign_cast_spell(Campaign *campaign, const GameData *game, unsigned caster,
                                 unsigned spell, int target, SpellResult *result);
unsigned campaign_spell_rest_minutes(const Campaign *campaign);
unsigned campaign_rest_spells(Campaign *campaign, unsigned minutes);

#endif

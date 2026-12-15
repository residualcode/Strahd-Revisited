#include "campaign.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Installed CODE.2 defaults at 0x20608 and the arrival at 0x22366. */
const AreaArrival campaign_start = {22, 0x48000, 0x48000, 270};
const AreaArrival campaign_destination = {23, 0x98000, 0x3a8000, 180};
/* Death-drop order and aiming parameters at 0xe3c9. */
const unsigned campaign_drop_types[CAMPAIGN_DROPS] = {0x88, 0x87, 0xe9, 0x74};
const unsigned campaign_drop_aim[CAMPAIGN_DROPS] = {110, 120, 130, 140};
static const unsigned camp_container_groups[CAMP_CONTAINERS] = {1, 2, 29};

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t dword(const uint8_t *p) { return word(p) | (uint32_t)word(p + 2) << 16; }
static int signed_word(const uint8_t *p) {
    int value = (int)word(p);
    return value < 0x8000 ? value : value - 0x10000;
}
static int signed_byte(uint8_t value) { return value < 128 ? value : (int)value - 256; }

const uint8_t *campaign_npc(const GameData *game, unsigned type) {
    return type < game->npc_definitions.count ? game->npc_definitions.bytes + 4 + (size_t)type * 69 : NULL;
}

const uint8_t *campaign_item(const GameData *game, unsigned type) {
    return type < game->object_definitions.count ? game->object_definitions.bytes + 4 + (size_t)type * 65 : NULL;
}

unsigned campaign_item_icon(const uint8_t *definition) { return word(definition + 0x2d); }

void campaign_item_name(const GameData *game, unsigned type, char name[41]) {
    const uint8_t *definition = campaign_item(game, type);
    if (!definition) { snprintf(name, 41, "ITEM %u", type); return; }
    memcpy(name, definition, 40);
    name[40] = '\0';
}

static bool entry_error(GameData *game, const char *message) {
    snprintf(game->error, sizeof(game->error), "%s", message);
    return false;
}

static bool read_camp_contents(FILE *file, Campaign *campaign, const GameData *game) {
    /* C+0x6df3 reads 22 bytes per saved actor before the container groups.
       C+0x6ed7 uses the slot counts at D+0x7330, followed by one flag byte per group. */
    static const uint8_t slots[] = {
        4,8,8,8,6,6,8,6,8,8,4,8,8,6,8,4,8,4,8,8,8,8,8,8,6,8,8,4,6,8
    };
    uint8_t count[4];
    if (fread(count, 1, sizeof(count), file) != sizeof(count)) return false;
    /* This reader starts after the four stock Quick Start character records. */
    if (dword(count) || fseek(file, 12, SEEK_CUR)) return false;
    unsigned container = 0;
    for (unsigned group = 0; group < sizeof(slots); ++group) {
        uint8_t row[2*CAMP_CONTAINER_SLOTS + 1];
        size_t size = 2*slots[group]+1;
        if (fread(row, 1, size, file) != size) return false;
        if (group != camp_container_groups[container]) continue;
        if (slots[group] != CAMP_CONTAINER_SLOTS || row[size-1]) return false;
        for (unsigned i = 0; i < CAMP_CONTAINER_SLOTS; ++i) {
            int type = signed_word(row+2*i);
            if (type != -1 && !campaign_item(game, (unsigned)type)) return false;
            campaign->camp_contents[container][i] = (int16_t)type;
        }
        if (++container == CAMP_CONTAINERS) return true;
    }
    return false;
}

/* Both installed templates and opening records use the DOS 0x248-byte layout. */
static bool import_record(const GameData *game, const uint8_t *row, CampaignMember *pc) {
    memcpy(pc->name, row, 16);
    pc->hp = signed_word(row + 0x1c);
    pc->max_hp = signed_word(row + 0x1e);
    pc->portrait_offset = row[0x12] < 23 && row[0x13] < 2
        ? row[0x12] + 23 * row[0x13] + ((word(row + 0x10) & 0x100) ? 46 : 0)
        : -1;
    memcpy(pc->classes, row + 0x15, sizeof(pc->classes));
    pc->sex = row[0x13];
    pc->race = row[0x14];
    pc->age = word(row+0x18);
    pc->alignment = row[0x1a];
    for (unsigned attr = 0; attr < ATTRIBUTES; ++attr) {
        pc->base_attributes[attr] = row[0x32+2*attr];
        pc->attributes[attr] = row[0x33+2*attr];
    }
    for (unsigned slot = 0; slot < PARTY_CLASSES; ++slot) {
        int level = signed_word(row+0x20+2*slot);
        if (pc->classes[slot] == 255) continue;
        if (pc->classes[slot] >= 6 || level < 1 || level > 20)
            return false;
        pc->levels[slot] = (uint8_t)level;
        pc->experience[slot] = dword(row+0x26+4*slot);
    }
    pc->base_armor_class = signed_byte(row[0x1b]);
    memcpy(pc->spellbook, row+0x6a, sizeof(pc->spellbook));
    pc->identified = dword(row + 0x12b);
    pc->base_exceptional_strength = row[0x3e];
    pc->exceptional_strength = row[0x3f];
    if (word(row + 0x10) & 0x8000 || pc->hp <= 0 || pc->hp > pc->max_hp
        || !pc->levels[0] || pc->attributes[STRENGTH] > 24 || pc->exceptional_strength > 100)
        return false;
    for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot) {
        int item = signed_word(row + 0x40 + slot * 2);
        if (item != -1 && !campaign_item(game, (unsigned)item))
            return false;
        pc->inventory[slot] = (int16_t)item;
    }
    return true;
}

bool campaign_begin(Campaign *campaign, GameData *game, uint32_t seed) {
    enum { PARTY_OFFSET = 0x77, MEMBER_SIZE = 0x248 };
    char path[8192];
    snprintf(path, sizeof(path), "%s/SAVE01/SAVE.DAT", game->directory);
    FILE *file = gd_open_file(path);
    if (!file) return entry_error(game, "Campaign requires the supplied Quick Start party in SAVE01/SAVE.DAT");
    uint8_t bytes[PARTY_OFFSET + 4 * MEMBER_SIZE];
    size_t length = fread(bytes, 1, sizeof(bytes), file);
    /* Original adventure startup sets the clock to 14:00 at C+0x20573. */
    Campaign next = {.active = true, .random = seed, .hour = 14};
    if (length == sizeof(bytes)) next.camp_contents_available = read_camp_contents(file, &next, game);
    fclose(file);
    if (length != sizeof(bytes) || dword(bytes + 0x52) != campaign_start.level
        || dword(bytes + 0x56) != campaign_start.x_fixed || dword(bytes + 0x5a) != campaign_start.y_fixed
        || dword(bytes + 0x5e) != campaign_start.degrees
        || !(word(bytes + PARTY_OFFSET + 2 * MEMBER_SIZE + 0x10) & 0x8000)
        || !(word(bytes + PARTY_OFFSET + 3 * MEMBER_SIZE + 0x10) & 0x8000))
        return entry_error(game, "Unsupported campaign starting party or entry pose");
    memcpy(next.original_flags, bytes + 0x32, sizeof(next.original_flags));
    for (unsigned i = 0; i < sizeof(next.original_flags); ++i)
        if (next.original_flags[i]) return entry_error(game, "Quick Start campaign flags have already changed");
    for (unsigned member = 0; member < CAMPAIGN_FOUNDERS; ++member) {
        const uint8_t *row = bytes + PARTY_OFFSET + member * MEMBER_SIZE;
        CampaignMember *pc = &next.party[member];
        if (!import_record(game,row,pc)) return entry_error(game, "Invalid Quick Start character or item");
    }
    for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i) {
        if (!campaign_item(game, campaign_drop_types[i]) || campaign_has_item(&next, campaign_drop_types[i]))
            return entry_error(game, "Opening loot definitions missing or already in the party");
    }
    *campaign = next;
    return true;
}

/* The original dice routine takes the upper 15 bits of this LCG. */
int campaign_roll(Campaign *campaign, unsigned count, unsigned sides, int per_die, int bonus) {
    for (unsigned i = 0; i < count && sides; ++i) {
        campaign->random = campaign->random * 0x41c64e6du + 0x3039u;
        unsigned random = campaign->random >> 16 & 0x7fffu;
        bonus += (int)((random * sides) >> 15) + 1 + per_die;
    }
    return bonus < 1 ? 1 : bonus;
}

bool campaign_load_quick_start_assassin(GameData *game, AssassinStart *saved) {
    char path[8192];
    snprintf(path, sizeof(path), "%s/SAVE01/LEV%03u.DAT", game->directory, campaign_start.level);
    FILE *file = gd_open_file(path);
    if (!file) return entry_error(game, "Quick Start requires its saved opening level in SAVE01/LEV022.DAT");
    /* The working-level loader at C+0x18a55 reads expanded 22-byte NPC records. */
    uint8_t header[29], row[22];
    bool valid = fread(header, 1, sizeof(header), file) == sizeof(header);
    if (valid) {
        uint32_t start = dword(header+9), end = dword(header+13);
        valid = dword(header+1) == sizeof(header) && start >= sizeof(header)
            && end >= start && end-start == sizeof(row) && start <= 0x7fffffffu
            && !fseek(file, (long)start, SEEK_SET) && fread(row, 1, sizeof(row), file) == sizeof(row);
    }
    fclose(file);
    if (!valid || word(row+0xe) != 9 || signed_word(row+0x12) <= 0
        || (row[0xb] != 0x10 && row[0xb] != 0x20) || (word(row+0x14) & ~0x38u))
        return entry_error(game, "Unsupported Quick Start Assassin record");
    *saved = (AssassinStart){dword(row+4), dword(row), (word(row+0x14) >> 3) & 7,
                            word(row+0x10), signed_word(row+0x12), row[0xb] == 0x10};
    return true;
}

bool campaign_place_opening(Campaign *campaign, GdMap *map, const GameData *game, const AssassinStart *saved) {
    if (saved && ((saved->x_fixed >> 16) >= map->width || (saved->x_fixed >> 16) > 24
                  || (saved->y_fixed >> 16) >= map->height || (saved->y_fixed >> 16) != 7)) return false;
    for (unsigned i = 0; i < map->placement_count; ++i) {
        GdPlacement *placement = &map->placements[i];
        if (placement->kind != GD_PLACEMENT_NPC || placement->type_id != 9 || !placement->in_bounds)
            continue;
        const uint8_t *npc = campaign_npc(game, placement->type_id);
        if (!npc || !npc[0x1d]) return false;
        GdPlacement *records = realloc(map->placements, (map->placement_count + CAMPAIGN_DROPS) * sizeof(*records));
        if (!records) return false;
        map->placements = records;
        campaign->assassin = i;
        campaign->loot = map->placement_count;
        campaign->assassin_hp = saved ? saved->hp : campaign_roll(campaign, npc[0x1d], 8, 0, 0);
        if (saved) {
            records[i].x_fixed = saved->x_fixed;
            records[i].y_fixed = saved->y_fixed;
        }
        for (unsigned j = 0; j < CAMPAIGN_DROPS; ++j)
            records[map->placement_count++] = (GdPlacement){
                .kind = GD_PLACEMENT_OBJECT, .type_id = (uint16_t)campaign_drop_types[j], .hidden = true};
        return true;
    }
    return false;
}

bool campaign_has_item(const Campaign *campaign, unsigned type) {
    for (unsigned member = 0; member < campaign_size(campaign); ++member)
        for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot)
            if (campaign->party[member].inventory[slot] == (int)type) return true;
    return false;
}

unsigned campaign_count_item(const Campaign *campaign, unsigned type) {
    if (type > INT16_MAX) return 0;
    unsigned count = campaign->cursor_item == type+1;
    for (unsigned member = 0; member < campaign_size(campaign); ++member)
        for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot)
            count += campaign->party[member].inventory[slot] == (int)type;
    return count;
}

bool campaign_take_item(Campaign *campaign, unsigned type) {
    if (type > INT16_MAX) return false;
    if (campaign->cursor_item == type+1) {
        campaign->cursor_item = 0;
        campaign->cursor_identified = false;
        return true;
    }
    for (unsigned member = 0; member < campaign_size(campaign); ++member) {
        CampaignMember *pc = &campaign->party[member];
        for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot) {
            if (pc->inventory[slot] != (int)type) continue;
            campaign_set_item(pc, slot, -1, false);
            return true;
        }
    }
    return false;
}

/* Only the three groups with saved contents can contribute nested coins.
   A group has one owner. Repeated references would double-spend a slot or
   form a cycle, so reject them before changing the dialogue's draft. */
typedef struct {
    ContainerOwners owners;
    unsigned total, cursor, group, slot, sought, half_weight;
    bool nested;
} Purse;

static bool inspect_contents(const Campaign *campaign, const GameData *game, int type, Purse *purse) {
    if (type == -1) return true;
    const uint8_t *item = campaign_item(game, (unsigned)type);
    if (!item) return false;
    purse->half_weight += item[0x30];
    if (type == (int)purse->sought) {
        ++purse->total;
        return true;
    }
    if (!campaign->camp_contents_available || item[0x2f] != 1) return true;
    for (unsigned group = 0; group < CAMP_CONTAINERS; ++group) {
        if (item[0x31] != camp_container_groups[group]) continue;
        if (purse->owners.groups[group]) return false;
        purse->owners.groups[group] = true;
        for (unsigned i = 0; i < CAMP_CONTAINER_SLOTS; ++i) {
            int child = campaign->camp_contents[group][i];
            if (child == (int)purse->sought && !purse->nested) {
                purse->nested = true;
                purse->group = group;
                purse->slot = i;
            }
            if (!inspect_contents(campaign, game, child, purse)) return false;
        }
    }
    return true;
}

static bool inspect_purse(const Campaign *campaign, const GameData *game, Purse *purse) {
    if (!purse->sought) purse->sought = BAROVIAN_COIN;
    if (campaign->cursor_item > INT16_MAX+1u ||
        !inspect_contents(campaign, game, (int)campaign->cursor_item-1, purse)) return false;
    purse->cursor = purse->total;
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        for (unsigned j = 0; j < CAMPAIGN_SLOTS; ++j)
            if (!inspect_contents(campaign, game, campaign->party[i].inventory[j], purse)) return false;
    return true;
}

/* C+f4b0. Include the cursor and reachable container contents, even
   when a present party member is incapacitated. Never scan ground items. */
bool campaign_carries_item(const Campaign *campaign, const GameData *game, unsigned item) {
    Purse purse = {.sought = item};
    return item && item <= INT16_MAX && inspect_purse(campaign,game,&purse) && purse.total;
}

bool campaign_cursor_contains(const Campaign *campaign, const GameData *game, unsigned item) {
    Purse purse = {.sought = item};
    return item && item <= INT16_MAX && inspect_purse(campaign, game, &purse) && purse.cursor;
}

bool campaign_owners(const Campaign *campaign, const GameData *game, ContainerOwners *owners) {
    Purse purse = {0};
    if (!inspect_purse(campaign,game,&purse)) return false;
    *owners = purse.owners;
    return true;
}

bool campaign_ground_owner(const Campaign *campaign, const GameData *game, int type, ContainerOwners *owners) {
    Purse purse = {.owners=*owners, .sought=BAROVIAN_COIN};
    if (!inspect_contents(campaign,game,type,&purse)) return false;
    *owners = purse.owners;
    return true;
}

bool campaign_coin_offer(const Campaign *campaign, const GameData *game, unsigned *count) {
    Purse purse = {0};
    if (!inspect_purse(campaign, game, &purse)) return false;
    /* The original predicate counts a cursor container by presence only. */
    *count = purse.total - purse.cursor + (purse.cursor != 0);
    return true;
}

bool campaign_take_coin(Campaign *campaign, const GameData *game, unsigned remaining) {
    Purse purse = {0};
    /* No stale offers or excess charges, even if a cursor bag counted as one. */
    if (!inspect_purse(campaign, game, &purse) || purse.total != remaining) return false;
    if (campaign_take_item(campaign, BAROVIAN_COIN)) return true;
    if (!purse.nested) return false;
    campaign->camp_contents[purse.group][purse.slot] = -1;
    return true;
}

bool campaign_grant_item(Campaign *campaign, const GameData *game, unsigned type) {
    if (type > INT16_MAX || !campaign_item(game, type) || !campaign_item_movable((int)type)) return false;
    if (campaign->cursor_item) {
        /* C+0x150cd skips vacant records only. Incapacitated members retain their packs. */
        for (unsigned i = 0; i < campaign_size(campaign); ++i) {
            for (unsigned slot = 0; slot < PACK_SLOTS; ++slot) {
                if (campaign->party[i].inventory[slot] != -1) continue;
                campaign_set_item(&campaign->party[i], slot, (int)type, false);
                return true;
            }
        }
        return false;
    }
    campaign->cursor_item = type+1;
    campaign->cursor_identified = false;
    return true;
}

bool campaign_flag(const Campaign *campaign, unsigned flag) {
    return flag/8 < sizeof(campaign->original_flags)
        && (campaign->original_flags[flag/8] & (1u << (flag%8)));
}

void campaign_set_flag(Campaign *campaign, unsigned flag) {
    if (flag/8 < sizeof(campaign->original_flags)) campaign->original_flags[flag/8] |= 1u << (flag%8);
}

void campaign_clear_flag(Campaign *campaign, unsigned flag) {
    if (flag/8 < sizeof(campaign->original_flags)) campaign->original_flags[flag/8] &= ~(1u << (flag%8));
}

void campaign_set_item(CampaignMember *member, unsigned slot, int type, bool identified) {
    member->inventory[slot] = (int16_t)type;
    member->identified &= ~(1u << slot);
    if (type >= 0 && identified) member->identified |= 1u << slot;
}

bool campaign_stow_member(Campaign *campaign, unsigned member, unsigned type, bool identified) {
    if (type > INT16_MAX || member >= campaign_size(campaign) || campaign->party[member].hp <= 0) return false;
    for (unsigned slot = 0; slot < PACK_SLOTS; ++slot) {
        if (campaign->party[member].inventory[slot] != -1) continue;
        campaign_set_item(&campaign->party[member], slot, (int)type, identified);
        return true;
    }
    return false;
}

bool campaign_stow_item(Campaign *campaign, unsigned type, bool identified) {
    for (unsigned member = 0; member < campaign_size(campaign); ++member) {
        if (campaign_stow_member(campaign, member, type, identified)) return true;
    }
    return false;
}

bool campaign_add_item(Campaign *campaign, unsigned type) {
    return campaign_stow_item(campaign, type, false);
}

static bool has_class(const CampaignMember *member, unsigned class_id) {
    return member->classes[0] == class_id || member->classes[1] == class_id
        || member->classes[2] == class_id;
}

/* Original belt container classifier, C+0xf168. Other group-1 objects
   are held in a hand rather than displayed as a worn pouch. */
bool campaign_belt_container(unsigned type) {
    switch (type) {
    case 0x6: case 0x109: case 0x10e: case 0x120: case 0x127: case 0x131:
    case 0x134: case 0x135: case 0x13b: case 0x13d: case 0x141: case 0x146: case 0x147:
        return true;
    default: return false;
    }
}

bool campaign_item_movable(int type) {
    /* C+0x117a0 reserves the mage's spellbook and temporary attack items. */
    return type >= 0 && type != 0xa6 && (type < 0x7e || type > 0x86);
}

static unsigned consumable_flag(int item) {
    /* Compatibility binding between an external object ID and a party status flag. */
    static const struct { int item; unsigned flag; } consumables[] = {{123, 0x3e}};
    for (unsigned i = 0; i < sizeof(consumables)/sizeof(*consumables); ++i)
        if (item == consumables[i].item) return consumables[i].flag;
    return 0;
}

static bool healing_potion(int item) {
    return item == 60 || item == 63;
}

static bool slot_accepts(const GameData *game, const CampaignMember *member, unsigned slot, int type) {
    if (type == -1) return true;
    const uint8_t *item = campaign_item(game, (unsigned)type);
    if (!item) return false;
    unsigned category = item[0x2f];
    if (slot < PACK_SLOTS) return true;
    /* The DOS cursor routes groups 3 through 8 at C+0x121e1. */
    switch (slot) {
    case ACCESSORY_LEFT: case ACCESSORY_RIGHT: return category == 5;
    case HAND_RIGHT: case HAND_LEFT:
        return category == 2 || (category >= 9 && category <= 11) || type == 0x30 || type == 73 || type == 53 || type == 115 || type == 121
            || consumable_flag(type) || healing_potion(type)
            || (category == 1 && (slot == HAND_LEFT || !campaign_belt_container((unsigned)type)));
    case BODY_ARMOR:
        if (category == 8) return true;
        if (category != 4 || (member->classes[0] == 4 && member->classes[1] == 255)) return false;
        return !has_class(member, 5) || type == 0x10 || type == 0x5f || type == 0xc
            || type == 0xec || type == 0xee;
    case HEAD_ARMOR: return category == 3;
    case GLOVES: return category == 6;
    case BELT_CONTAINER: return campaign_belt_container((unsigned)type);
    case BODY_ACCESSORY: return category == 7;
    default: return false;
    }
}

bool campaign_cursor_exchange(const GameData *game, CampaignMember *member, unsigned slot,
                              int *item, bool *identified) {
    if (slot >= CAMPAIGN_SLOTS) return false;
    int previous = member->inventory[slot];
    if ((*item < 0 && previous < 0) || (*item >= 0 && !campaign_item_movable(*item))
        || (previous >= 0 && !campaign_item_movable(previous))
        || !slot_accepts(game, member, slot, *item)) return false;
    bool previous_identified = (member->identified >> slot) & 1;
    campaign_set_item(member, slot, *item, *identified);
    *item = previous;
    *identified = previous >= 0 && previous_identified;
    return true;
}

bool campaign_exchange_held(Campaign *campaign, const GameData *game, unsigned member, unsigned slot) {
    if (!campaign->cursor_item || member >= campaign_size(campaign)) return false;
    int item = (int)campaign->cursor_item-1;
    /* C+0x11857 consumes the page without replacing the tome. */
    if (slot < CAMPAIGN_SLOTS && tome_join(item,campaign->party[member].inventory[slot])) {
        campaign_set_flag(campaign,(unsigned)item-97);
        campaign->cursor_item = 0;
        campaign->cursor_identified = false;
        return true;
    }
    if (!campaign_cursor_exchange(game, &campaign->party[member], slot, &item, &campaign->cursor_identified))
        return false;
    campaign->cursor_item = (unsigned)(item+1);
    return true;
}

bool campaign_can_use_equipped(const Campaign *campaign, unsigned member, unsigned slot) {
    if (member >= campaign_size(campaign) || (slot != HAND_LEFT && slot != HAND_RIGHT)) return false;
    const CampaignMember *pc = &campaign->party[member];
    int item = pc->inventory[slot];
    return pc->hp > 0 && pc->hand_ready[slot-HAND_RIGHT] <= campaign->combat_tick
        && (consumable_flag(item) || healing_potion(item));
}

CampaignUse campaign_use_equipped(Campaign *campaign, unsigned member, unsigned slot) {
    if (!campaign_can_use_equipped(campaign, member, slot)) return USE_UNAVAILABLE;
    CampaignMember *pc = &campaign->party[member];
    int item = pc->inventory[slot];
    if (healing_potion(item)) {
        /* C+0x271be and C+0x271e6 roll before the full-health check at
           C+0x25d3f. Only a consumed dose starts the ten-tick hand delay. */
        int amount = item == 60 ? campaign_roll(campaign, 3, 8, 3, 0)
                                : campaign_roll(campaign, 2, 4, 2, 0);
        int missing = pc->max_hp-pc->hp;
        if (missing <= 0) return USE_FULL_HP;
        pc->hp += amount < missing ? amount : missing;
        pc->hand_ready[slot-HAND_RIGHT] = campaign->combat_tick+10;
    } else campaign_set_flag(campaign, consumable_flag(item));
    campaign_set_item(pc, slot, -1, false);
    return USE_CONSUMED;
}

bool campaign_move_item(Campaign *campaign, const GameData *game,
                        unsigned from_member, unsigned from_slot, unsigned to_member, unsigned to_slot) {
    if (from_member >= campaign_size(campaign) || to_member >= campaign_size(campaign)
        || from_slot >= CAMPAIGN_SLOTS || to_slot >= CAMPAIGN_SLOTS) return false;
    CampaignMember *source = &campaign->party[from_member], *dest = &campaign->party[to_member];
    int item = source->inventory[from_slot], other = dest->inventory[to_slot];
    if (tome_join(item,other)) {
        campaign_set_item(source,from_slot,-1,false);
        campaign_set_flag(campaign,(unsigned)item-97);
        return true;
    }
    if (!campaign_item_movable(item) || (other >= 0 && !campaign_item_movable(other))
        || !slot_accepts(game, dest, to_slot, item)
        || !slot_accepts(game, source, from_slot, other)) return false;
    bool identified = (source->identified >> from_slot) & 1;
    bool other_identified = (dest->identified >> to_slot) & 1;
    campaign_set_item(source, from_slot, other, other_identified);
    campaign_set_item(dest, to_slot, item, identified);
    return true;
}

static bool ranged_only(int type) {
    switch (type) {
    case 0x2e: case 0x2f: case 0x30: case 0x41: case 0x57: case 0x59: case 0x5a: return true;
    default: return type >= 0x7e && type <= 0x86;
    }
}

static bool hand_weapon(int type, const uint8_t *item) {
    return item && ((item[0x2f] >= 9 && item[0x2f] <= 11) || ranged_only(type));
}

static bool paired_weapon(int type) {
    return type == 0x2b || type == 0x59 || type == 0x68 || type == 0x9f
        || type == 0x102 || type == 0x103;
}

unsigned campaign_hand_mask(const GameData *game, const CampaignMember *member) {
    const int right = member->inventory[HAND_RIGHT], left = member->inventory[HAND_LEFT];
    const uint8_t *r = campaign_item(game, (unsigned)right), *l = campaign_item(game, (unsigned)left);
    const bool rw = hand_weapon(right, r), lw = hand_weapon(left, l);
    unsigned mask = 3;
    /* C+0x240a8: the Quick Start cleric restriction applies even with a
       second class. Holding an item and being able to attack with it differ. */
    if (has_class(member, 3)) {
        if (rw && r[0x2f] == 10) mask &= ~1u;
        if (lw && l[0x2f] == 10) mask &= ~2u;
    }
    if (rw && (r[0x35] & 3) == 2) mask &= lw ? 0u : 1u;
    if (lw && (l[0x35] & 3) == 2) mask &= rw ? 0u : 2u;
    /* Both Quick Start members have class 0, selecting the fighter
       compatibility branch for simultaneous weapons at C+0x24765. */
    if (rw && lw && !(paired_weapon(right) && paired_weapon(left))) {
        unsigned rf = r[0x35] & 3, lf = l[0x35] & 3;
        if (rf < lf) { if (r[0x30] == l[0x30]) mask &= ~1u; }
        else if (l[0x30] >= r[0x30]) mask &= ~2u;
        else if (rf == lf) mask &= ~1u;
    }
    return mask;
}

static int armor_adjustment(const uint8_t *item) {
    if (!item) return 0;
    unsigned category = item[0x2f];
    return signed_byte(item[0x34]) - (category >= 2 && category <= 8 ? item[0x37] : 0);
}

int campaign_armor_class(const GameData *game, const CampaignMember *member) {
    /* C+0xefa0 uses the saved base, the worn pieces and D+0x6faf. */
    const uint8_t *armor = campaign_item(game, (unsigned)member->inventory[BODY_ARMOR]);
    int ac = member->base_armor_class + armor_adjustment(armor);
    if (member->inventory[BODY_ACCESSORY] == 0x51 && (!armor || armor[0x2f] != 4)) {
        if (ac > 5) ac = 5;
        if (armor && armor[0x2f] >= 2 && armor[0x2f] <= 8) ac -= armor[0x37];
    }
    ac += armor_adjustment(campaign_item(game, (unsigned)member->inventory[HEAD_ARMOR]));
    unsigned dex = member->attributes[DEXTERITY];
    if (dex < sizeof(game->original.dexterity_armor)) ac += game->original.dexterity_armor[dex];
    unsigned mask = campaign_hand_mask(game, member);
    if (mask & 1) ac += armor_adjustment(campaign_item(game, (unsigned)member->inventory[HAND_RIGHT]));
    if (mask & 2) ac += armor_adjustment(campaign_item(game, (unsigned)member->inventory[HAND_LEFT]));
    if (member->spell_armor && ac > 6 && (!armor || armor[0x2f] != 4)) ac = 6;
    if (member->inventory[ACCESSORY_LEFT] == 0x46 || member->inventory[ACCESSORY_RIGHT] == 0x46) --ac;
    return ac;
}

int campaign_camp_container(const Campaign *campaign, const GameData *game, unsigned container) {
    if (!campaign->camp_contents_available || container >= CAMP_CONTAINERS) return -1;
    for (unsigned member = 0; member < campaign_size(campaign); ++member) {
        const CampaignMember *pc = &campaign->party[member];
        if (pc->hp <= 0) continue;
        for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot) {
            int type = pc->inventory[slot];
            if (type < 0) continue;
            const uint8_t *row = campaign_item(game, (unsigned)type);
            if (row && row[0x2f] == 1 && row[0x31] == camp_container_groups[container]) return type;
        }
    }
    return -1;
}

bool campaign_ready(const Campaign *campaign) {
    if (!campaign->active || campaign->arrived || campaign->assassin_hp > 0) return false;
    for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i)
        if (!campaign_has_item(campaign, campaign_drop_types[i])) return false;
    return true;
}

void campaign_finish(Campaign *campaign) {
    /* The original arrival removes three items and retains the parchment. */
    for (unsigned member = 0; member < campaign_size(campaign); ++member)
        for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot) {
            int item = campaign->party[member].inventory[slot];
            if (item == 0x74 || item == 0x87 || item == 0x88)
                campaign_set_item(&campaign->party[member], slot, -1, false);
        }
    campaign->arrived = true;
}

void campaign_advance_time(Campaign *campaign, double seconds) {
    if (!campaign->arrived || !isfinite(seconds) || seconds <= 0) return;
    /* Honor the original hourly rollover. Wall-clock pacing uses a one-minute hour. */
    double elapsed = campaign->hour_elapsed + fmod(seconds, 24*CAMPAIGN_SECONDS_PER_HOUR);
    unsigned hours = (unsigned)(elapsed / CAMPAIGN_SECONDS_PER_HOUR);
    campaign->hour = (campaign->hour + hours) % 24;
    campaign->hour_elapsed = elapsed - hours * CAMPAIGN_SECONDS_PER_HOUR;
}

bool campaign_party_alive(const Campaign *campaign) {
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        if (campaign->party[i].hp > 0) return true;
    return false;
}

unsigned campaign_thac0(const CampaignMember *member) {
    /* C+0xdbd4 selects the highest level, with ties going to the first class. */
    static const uint8_t progression[6][2] = {{1,1},{1,1},{1,1},{2,3},{1,3},{1,2}};
    unsigned best = 0;
    for (unsigned i = 1; i < PARTY_CLASSES; ++i)
        if (member->levels[i] > member->levels[best]) best = i;
    unsigned kind = member->classes[best];
    return kind < 6 ? 20 - member->levels[best]/progression[kind][1]*progression[kind][0] : 20;
}

int campaign_strength_attack(const GameData *game, const CampaignMember *member) {
    unsigned strength = member->attributes[STRENGTH], percent = member->exceptional_strength;
    if (strength == 18 && percent) return percent <= 50 ? 1 : percent <= 99 ? 2 : 3;
    return strength < sizeof(game->original.strength_attack) ? game->original.strength_attack[strength] : 0;
}

int campaign_strength_damage(const GameData *game, const CampaignMember *member) {
    unsigned strength = member->attributes[STRENGTH], percent = member->exceptional_strength;
    if (strength == 18 && (has_class(member, 0) || has_class(member, 1)
                          || has_class(member, 2) || has_class(member, 5)))
        return percent <= 75 ? 3 : percent <= 90 ? 4 : percent <= 99 ? 5 : 6;
    return strength < sizeof(game->original.strength_damage) ? game->original.strength_damage[strength] : 0;
}

uint32_t campaign_next_level_xp(const GameData *game, const CampaignMember *member, unsigned class_slot) {
    /* Thresholds in thousands at D+0x7d9c. The table index is the current level. */
    if (class_slot >= PARTY_CLASSES) return 0;
    unsigned cls = member->classes[class_slot], level = member->levels[class_slot];
    return cls < 6 && level < 20 ? game->original.xp_thresholds[cls][level]*1000u : 0;
}

static unsigned advance_member(const GameData *game, Campaign *campaign, CampaignMember *member,
                               unsigned classes, unsigned share);

unsigned campaign_award_experience(Campaign *campaign, const GameData *game, unsigned type) {
    const uint8_t *npc = campaign_npc(game, type);
    unsigned living = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        living += campaign->party[i].hp > 0;
    if (!npc || !living) return 0;
    /* C+0xdda4 rounds first across eligible characters, then across classes. */
    unsigned amount = (word(npc+0x23)+living/2)/living;
    unsigned updates = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        CampaignMember *member = &campaign->party[i];
        if (member->hp <= 0) continue;
        unsigned classes = (member->levels[0] != 0) + (member->levels[1] != 0) + (member->levels[2] != 0);
        if (!classes) continue;
        unsigned share = (amount+classes/2)/classes;
        if (!share) share = 1;
        updates += advance_member(game, campaign, member, classes, share);
    }
    return updates;
}

bool campaign_swap_slots(Campaign *campaign, unsigned first, unsigned second) {
    unsigned size = campaign_size(campaign);
    if (first >= size || second >= size || first == second) return false;
    /* C+0x12524 exchanges whole records. Follow the acting hand by owner. */
    CampaignMember saved = campaign->party[first];
    campaign->party[first] = campaign->party[second];
    campaign->party[second] = saved;
    uint8_t id = campaign->companion[first];
    campaign->companion[first] = campaign->companion[second];
    campaign->companion[second] = id;
    unsigned current = campaign->next_hand/PARTY_HANDS;
    if (current == first || current == second)
        campaign->next_hand = (current == first ? second : first)*PARTY_HANDS + campaign->next_hand%PARTY_HANDS;
    return true;
}

void campaign_swap_members(Campaign *campaign) {
    campaign_swap_slots(campaign,0,1);
}

unsigned campaign_save_target(const GameData *game, const CampaignMember *member, CampaignSave kind) {
    /* D+0x6888 and D+0x6ab0, using the first class and its level. The
       warrior rows are identical. Projectile callers can add modifiers. */
    unsigned level = member->levels[0], cls = member->classes[0];
    if (!level || level > 20 || cls > 5 || kind > SAVE_PROJECTILE) return 0;
    return game->original.saving_targets[kind][cls < 3 ? 0 : cls-2][level-1];
}

static void advance_spell_ticks(Campaign *campaign, uint64_t ticks) {
    campaign->combat_tick += ticks;
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        if (campaign->party[i].blur_until <= campaign->combat_tick) campaign->party[i].blur_until = 0;
}

void campaign_advance_combat(Campaign *campaign, double elapsed) {
    if (!isfinite(elapsed) || elapsed <= 0) return;
    double total = campaign->combat_remainder + elapsed;
    unsigned ticks = (unsigned)((total+1e-10)/CAMPAIGN_TICK_SECONDS);
    advance_spell_ticks(campaign, ticks);
    campaign->combat_remainder = fmax(0, total-ticks*CAMPAIGN_TICK_SECONDS);
}

CampaignHand campaign_hand(const GameData *game, const CampaignMember *member, unsigned hand) {
    CampaignHand result = {0};
    if (hand >= PARTY_HANDS || member->hp <= 0 || !(campaign_hand_mask(game, member) & (1u << hand)))
        return result;
    int id = member->inventory[HAND_RIGHT+hand];
    if (id == -1) return (CampaignHand){.usable = true, .dice = 1, .sides = 2, .recovery = 18};
    const uint8_t *weapon = campaign_item(game, (unsigned)id);
    if (!hand_weapon(id, weapon) || ranged_only(id) || !weapon[0x38] || !weapon[0x39]) return result;
    return (CampaignHand){true, weapon[0x38], weapon[0x39], weapon[0x3a],
                          9u*((weapon[0x35] >> 2) & 15u), campaign_strength_damage(game, member), weapon[0x37]};
}

bool campaign_attack_ready(const Campaign *campaign, const GameData *game) {
    for (unsigned member = 0; member < campaign_size(campaign); ++member)
        for (unsigned hand = 0; hand < PARTY_HANDS; ++hand)
            if (campaign->party[member].hand_ready[hand] <= campaign->combat_tick
                && campaign_hand(game, &campaign->party[member], hand).usable) return true;
    return false;
}

/* C+fd84, f5f8 and fe44. Include equipment and reachable pack contents.
   Unlike the payment predicate, a carried cursor belongs to no member.
   Divide only after summing all half units. No rows beyond STR 18/100. */
unsigned campaign_load_band(const Campaign *campaign, const GameData *game, const CampaignMember *member) {
    unsigned strength = member->attributes[STRENGTH], pct = member->exceptional_strength;
    if (strength < 2 || strength > 18) return 0;
    if (strength == 18 && pct)
        strength += pct <= 50 ? 1 : pct <= 75 ? 2 : pct <= 90 ? 3 : pct <= 99 ? 4 : 5;
    Purse load = {.sought = UINT16_MAX};
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i)
        if (!inspect_contents(campaign, game, member->inventory[i], &load)) return 4;
    const uint16_t *limits = game->original.load_limits[strength-2];
    for (unsigned i = 0; i < 4; ++i)
        if (load.half_weight/2 <= limits[i]) return i;
    return 4;
}

int campaign_hit_target(const GameData *game, const CampaignMember *member, CampaignHand weapon, int armor_class) {
    /* In C+0xc80c, the definition's unsigned modifier is added to the
       required roll. Strength is subtracted. Preserve the observed signs. */
    return (int)campaign_thac0(member)-armor_class+weapon.weapon_modifier-campaign_strength_attack(game, member);
}

static bool physical_hit(int roll, int target) {
    return roll >= 20 || (roll != 1 && roll >= target);
}

CampaignAttack campaign_attack(Campaign *campaign, const GameData *game, unsigned type, int selected_hand) {
    return campaign_attack_from(campaign,game,type,selected_hand,false);
}

CampaignAttack campaign_attack_from(Campaign *campaign, const GameData *game, unsigned type,
                                    int selected_hand, bool indoor) {
    int hands = (int)campaign_size(campaign)*PARTY_HANDS;
    const uint8_t *npc = campaign_npc(game, type);
    CampaignAttack outcome = {0};
    if (!npc || selected_hand < ATTACK_AUTO || selected_hand >= hands) return outcome;
    unsigned first = selected_hand == ATTACK_AUTO ? campaign->next_hand : (unsigned)selected_hand;
    unsigned attempts = selected_hand == ATTACK_AUTO ? (unsigned)hands : 1;
    for (unsigned i = 0; i < attempts; ++i) {
        unsigned index = (first+i)%(unsigned)hands, hand = index%PARTY_HANDS;
        CampaignMember *member = &campaign->party[index/PARTY_HANDS];
        CampaignHand weapon = campaign_hand(game, member, hand);
        if (!weapon.usable) continue;
        /* CODE.2+e621: indoors, the rear row needs reach. This is an
           attack predicate, not a restriction on potions or equipment. */
        if (indoor && index/PARTY_HANDS >= 2) {
            const uint8_t *item = campaign_item(game,(unsigned)member->inventory[HAND_RIGHT+hand]);
            if (!item || (item[0x35] & 3) != 2) continue;
        }
        outcome.member = index/PARTY_HANDS;
        outcome.hand = hand;
        if (member->hand_ready[hand] > campaign->combat_tick) {
            outcome.status = ATTACK_RECOVERING;
            continue;
        }
        member->hand_ready[hand] = campaign->combat_tick+weapon.recovery;
        campaign->next_hand = (index+1)%(unsigned)hands;
        /* C+c85b changes the target. C+c8c1 modifies the die itself
           before the automatic hit/miss checks, even for an empty hand. */
        static const int penalty[] = {0, 0, 1, 2, 4};
        int target = campaign_hit_target(game, member, weapon, signed_byte(npc[0x21]))
                   + penalty[campaign_load_band(campaign, game, member)];
        int bonus = member->inventory[BODY_ACCESSORY] == 0x54 ? 3 : 0;
        int roll = campaign_roll(campaign, 1, 20, bonus, 0);
        outcome.status = ATTACK_MISS;
        if (physical_hit(roll, target)) {
            outcome.status = ATTACK_HIT;
            outcome.damage = campaign_roll(campaign, weapon.dice, weapon.sides, weapon.per_die, weapon.strength_damage);
            /* Ordinary physical resistance at C+0xc910 reduces the result to
               the original minimum of one point. */
            int id = member->inventory[HAND_RIGHT+hand];
            const uint8_t *item = campaign_item(game, (unsigned)id);
            unsigned category = item ? item[0x2f] : 9;
            uint32_t flags = dword(npc+0x31);
            if (weapon.weapon_modifier) category = 11;
            if ((category == 9 && (flags & 0x8000)) || (category == 10 && (flags & 0x4000))
                || (category == 11 && (flags & 0x20000))) outcome.damage = 1;
        }
        return outcome;
    }
    return outcome;
}

int campaign_enemy_hit_target(const GameData *game, const CampaignMember *member, const uint8_t *npc) {
    /* Blur subtracts two from ordinary enemy rolls at C+0xca0d. */
    return npc[0x22]-campaign_armor_class(game, member)+(member->blur_until ? 2 : 0);
}

int campaign_enemy_strike(Campaign *campaign, const GameData *game, int type) {
    return campaign_strike_at(campaign,game,type,true,0);
}

/* C+d658 and D+687e. Use the saved simulation RNG rather than reseeding
   with the wall clock on every strike. */
int campaign_target(Campaign *campaign, bool indoor, unsigned sector) {
    sector &= 7;
    unsigned count = campaign_size(campaign);
    unsigned first = sector & 1 ? (sector > 4) : (unsigned)campaign_roll(campaign,1,2,0,0)-1;
    if (indoor && campaign->party[0].hp <= 0 && campaign->party[1].hp <= 0) first += 2;
    for (unsigned i = 0; i < (indoor ? 2u : 4u); ++i) {
        unsigned index = indoor ? (first ^ i) : ((first+4-i) & 3);
        if (index < count && campaign->party[index].hp > 0) return (int)index;
    }
    return -1;
}

int campaign_strike_at(Campaign *campaign, const GameData *game, int type, bool indoor, unsigned sector) {
    const uint8_t *npc = campaign_npc(game, (unsigned)type);
    if (!npc || !campaign_party_alive(campaign)) return 0;
    int member;
    if (campaign_size(campaign) == CAMPAIGN_FOUNDERS) {
        /* Retain the accepted two-hero random stream. */
        member = campaign->party[0].hp > 0 && campaign->party[1].hp > 0
            ? campaign_roll(campaign,1,2,0,0)-1 : campaign->party[0].hp <= 0;
    } else member = campaign_target(campaign,indoor,sector);
    if (member < 0) return 0;
    CampaignMember *pc = &campaign->party[member];
    int roll = campaign_roll(campaign, 1, 20, 0, 0);
    if (!physical_hit(roll, campaign_enemy_hit_target(game, pc, npc))) return 0;
    return campaign_hurt_member(pc, campaign_roll(campaign, npc[0x1e], npc[0x1f], npc[0x20], 0));
}

int campaign_hurt_member(CampaignMember *member, int damage) {
    if (damage <= 0) return 0;
    /* C+0xcd69 uses the damage to wear out Armor independently of HP. */
    member->spell_armor = (unsigned)damage < member->spell_armor ? member->spell_armor-(unsigned)damage : 0;
    member->hp = damage >= member->hp ? 0 : member->hp-damage;
    return damage;
}

static unsigned class_level(const CampaignMember *member, unsigned class_id) {
    for (unsigned i = 0; i < PARTY_CLASSES; ++i)
        if (member->classes[i] == class_id) return member->levels[i];
    return 0;
}

unsigned campaign_spell_slots(const GameData *game, const CampaignMember *member, unsigned book, unsigned tier) {
    /* D+0x6210, D+0x62b0: zero-indexed rows by class level minus one. */
    if (book >= SPELL_BOOKS || tier >= SPELL_TIERS) return 0;
    unsigned level = class_level(member, book == SPELL_MAGE ? 4 : 3);
    if (!level || level > sizeof(game->original.mage_slots)/sizeof(game->original.mage_slots[0])) return 0;
    if (book == SPELL_MAGE) {
        unsigned value = member->attributes[INTELLIGENCE];
        if (value < sizeof(game->original.intelligence_tiers) && game->original.intelligence_tiers[value] && tier >= game->original.intelligence_tiers[value]) return 0;
        return game->original.mage_slots[level-1][tier];
    }
    unsigned base = game->original.priest_slots[level-1][tier];
    unsigned value = member->attributes[WISDOM];
    if (base && value >= 13 && value < 13+sizeof(game->original.wisdom_bonus)/sizeof(game->original.wisdom_bonus[0]))
        base += game->original.wisdom_bonus[value-13][tier];
    return base;
}

unsigned campaign_spell_planned(const GameData *game, const CampaignMember *member, unsigned book, unsigned tier) {
    /* D+0x6420 bounds the preparation UI. Class features such as Turn
       Undead have saved status in the book without using a spell slot. */
    if (book >= SPELL_BOOKS || tier >= SPELL_TIERS) return 0;
    unsigned sum = 0, start = tier*SPELLS_PER_TIER;
    for (unsigned i = start; i < start+game->original.book_entries[book][tier]; ++i) {
        unsigned count = member->spellbook[book][i] & 15;
        if (count != 15) sum += count;
    }
    return sum;
}

bool campaign_spell_supported(unsigned spell) {
    return spell == SPELL_ARMOR || spell == SPELL_MAGIC_MISSILE || spell == SPELL_BLUR
        || spell == SPELL_IMPROVED_IDENTIFY || spell == SPELL_HEAL
        || spell == SPELL_CURE_LIGHT || spell == SPELL_CURE_SERIOUS || spell == SPELL_CURE_CRITICAL;
}

bool campaign_plan_spell(const GameData *game, CampaignMember *member, unsigned spell, int change) {
    if (!campaign_spell_supported(spell) || member->hp <= 0 || (change != 1 && change != -1)) return false;
    unsigned book = spell/SPELLS_PER_BOOK, index = spell%SPELLS_PER_BOOK, tier = index/SPELLS_PER_TIER;
    unsigned slots = campaign_spell_slots(game, member, book, tier);
    uint8_t *count = &member->spellbook[book][index];
    unsigned planned = *count & 15;
    if (!slots || planned == 15 || (change < 0 && !planned)
        || (change > 0 && (planned == 14 || campaign_spell_planned(game, member, book, tier) >= slots))) return false;
    /* C+0x5950 changes the plan. Rest reconciles previously ready copies. */
    *count = (uint8_t)(*count+change);
    return true;
}

CampaignCast campaign_spell_status(const GameData *game, const Campaign *campaign, unsigned caster, unsigned spell) {
    if (caster >= campaign_size(campaign) || !campaign_spell_supported(spell)) return CAST_UNAVAILABLE;
    const CampaignMember *member = &campaign->party[caster];
    unsigned book = spell/SPELLS_PER_BOOK, index = spell%SPELLS_PER_BOOK;
    if (member->hp <= 0 || !campaign_spell_slots(game, member, book, index/SPELLS_PER_TIER))
        return CAST_UNAVAILABLE;
    unsigned state = member->spellbook[book][index];
    if ((state & 15) == 15) return CAST_UNAVAILABLE;
    if (!(state >> 4)) return CAST_UNPREPARED;
    if (campaign->spell_ready > campaign->combat_tick) return CAST_RECOVERING;
    return CAST_OK;
}

CampaignCast campaign_cast_spell(Campaign *campaign, const GameData *game, unsigned caster,
                                 unsigned spell, int target, SpellResult *result) {
    *result = (SpellResult){0};
    CampaignCast status = campaign_spell_status(game, campaign, caster, spell);
    if (status != CAST_OK) return status;
    if (spell == SPELL_MAGIC_MISSILE) {
        const uint8_t *npc = target >= 0 ? campaign_npc(game, (unsigned)target) : NULL;
        if (!npc || (target >= 0x22 && target != 0x50)) return CAST_INVALID_TARGET;
        /* Type 6 projectile at C+0x8ede. D+0x66e0 is {1,4,0,1}. */
        result->immune = (npc[0x32] & 1) != 0;
        if (!result->immune)
            result->amount = campaign_roll(campaign, 1, 4, 0, 0)*(int)class_level(&campaign->party[caster], 4);
    } else {
        if (target < 0 || (unsigned)target >= campaign_size(campaign) || campaign->party[target].hp <= 0)
            return CAST_INVALID_TARGET;
        CampaignMember *member = &campaign->party[target];
        if (spell == SPELL_IMPROVED_IDENTIFY) {
            /* C+bef8 calls f238 for the caster's 21 top-level slots.
               Leave other members, cursor, contents and empty slots alone. */
            if ((unsigned)target != caster) return CAST_INVALID_TARGET;
            for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i) {
                if (member->inventory[i] < 0 || (member->identified & (1u << i))) continue;
                member->identified |= 1u << i;
                ++result->amount;
            }
        } else if (spell == SPELL_HEAL) {
            /* C+a14d. Only the HP portion is represented here. The DOS
               condition word (mask 0x1c0) is distinct from Armor and Blur. */
            result->amount = member->max_hp-member->hp;
            member->hp = member->max_hp;
        } else if (spell == SPELL_ARMOR) {
            unsigned level = class_level(member, 4);
            member->spell_armor = 8+(level ? level : 1);
            result->amount = (int)member->spell_armor;
        } else if (spell == SPELL_BLUR) {
            unsigned duration = (class_level(&campaign->party[caster], 4)+3)*1080;
            member->blur_until = campaign->combat_tick+duration;
            result->amount = (int)duration;
        } else {
            /* Ordinary cure paths at C+0xa011, C+0xa082 and C+0xa0e7.
               Even a full-health target consumes the original dice rolls. */
            unsigned dice = spell == SPELL_CURE_SERIOUS ? 2 : spell == SPELL_CURE_CRITICAL ? 3 : 1;
            int bonus = spell == SPELL_CURE_SERIOUS ? 1 : spell == SPELL_CURE_CRITICAL ? 3 : 0;
            int amount = campaign_roll(campaign, dice, 8, 0, bonus);
            int lost = member->max_hp-member->hp;
            result->amount = amount < lost ? amount : lost;
            member->hp += result->amount;
        }
    }
    campaign->party[caster].spellbook[spell/SPELLS_PER_BOOK][spell%SPELLS_PER_BOOK] -= 0x10;
    campaign->spell_ready = campaign->combat_tick+64;
    return CAST_OK;
}

unsigned campaign_spell_rest_minutes(const Campaign *campaign) {
    unsigned minutes = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        const CampaignMember *member = &campaign->party[i];
        if (member->hp <= 0) continue;
        unsigned mage_minutes = 0;
        for (unsigned spell = 0; spell < SPELLS_PER_BOOK; ++spell) {
            unsigned mage = member->spellbook[SPELL_MAGE][spell];
            unsigned priest = member->spellbook[SPELL_PRIEST][spell];
            /* The priest's strict >720 gate is visited in ten-minute batches. */
            if ((priest & 15) != 15 && (priest & 15) > (priest >> 4) && minutes < 730) minutes = 730;
            if ((mage & 15) != 15 && (mage & 15) > (mage >> 4)) {
                /* C+0x4a3b and C+0x4d07 defer the first copy until minute
                   480. That copy resets this mage's timer at C+0x4f37. */
                unsigned copies = (mage & 15)-(mage >> 4);
                if (!mage_minutes) {
                    mage_minutes = 480;
                    --copies;
                }
                mage_minutes += 10*(spell/SPELLS_PER_TIER+1)*copies;
            }
        }
        if (mage_minutes > minutes) minutes = mage_minutes;
    }
    return minutes;
}

unsigned campaign_rest_spells(Campaign *campaign, unsigned minutes) {
    unsigned restored = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        CampaignMember *member = &campaign->party[i];
        if (member->hp <= 0) continue;
        unsigned mage_minutes = minutes;
        for (unsigned book = 0; book < SPELL_BOOKS; ++book) {
            for (unsigned index = 0; index < SPELLS_PER_BOOK; ++index) {
                uint8_t *state = &member->spellbook[book][index];
                unsigned planned = *state & 15, ready = *state >> 4;
                if (planned == 15) continue;
                if (ready > planned) ready = planned;
                unsigned missing = planned-ready;
                unsigned cost = 10*(index/SPELLS_PER_TIER+1);
                unsigned limit = book == SPELL_MAGE ? mage_minutes/cost : (minutes >= 730 ? missing : 0);
                unsigned copies = missing < limit ? missing : limit;
                *state = (uint8_t)(((ready+copies) << 4) | planned);
                restored += copies;
                if (book == SPELL_MAGE) mage_minutes -= copies*cost;
            }
        }
    }
    advance_spell_ticks(campaign, (uint64_t)minutes*1080);
    double elapsed = campaign->hour_elapsed + minutes;
    campaign->hour = (campaign->hour+(unsigned)(elapsed/60))%24;
    campaign->hour_elapsed = fmod(elapsed, 60);
    return restored;
}

/* CODE.1 D+0x988, indexed there by class combination then race. The first
   four entries are head, body, right hand and left hand. */
static const uint8_t creation_classes[CREATION_CLASSES][PARTY_CLASSES] = {
    {0,255,255}, {3,255,255}, {4,255,255}, {0,3,255}, {0,4,255}
};

static const OriginalStartingKit *starting_kit(const GameData *game, unsigned race, CreationClass profession) {
    for (unsigned i = 0; i < game->original.starting_kit_count; ++i)
        if (game->original.starting_kits[i].race == race && game->original.starting_kits[i].profession == profession) return &game->original.starting_kits[i];
    return NULL;
}

bool campaign_creation_class(const GameData *game, unsigned race, CreationClass profession) {
    return starting_kit(game, race, profession) != NULL;
}

bool campaign_creation_face(unsigned sex, unsigned face) {
    return sex < 2 && face < CREATION_FACES;
}

bool campaign_creation_name(CampaignMember *member, const char *name) {
    /* CODE.1 C+0x2dfc caps input at 15 characters and under 48 pixels
       at C+0x2fbe. Advance widths are from the original RES0 font. */
    static const uint8_t letters[] = {4,4,4,4,4,4,4,4,2,3,4,4,6,5,4,4,4,4,4,4,4,4,6,4,4,4};
    size_t length = strlen(name);
    if (!length || length > 15 || strspn(name, " ") == length
        || strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ") != length) return false;
    unsigned width = 0;
    for (size_t i = 0; i < length; ++i)
        width += name[i] >= 'A' ? letters[name[i]-'A'] : (name[i] == '1' || name[i] == ' ') ? 3 : 4;
    if (width >= 48) return false;
    memcpy(member->name, name, length+1);
    return true;
}

static int creation_constitution(const GameData *game, unsigned cls, unsigned score) {
    /* CODE.1 D+0x4d4. Initial HP uses the raw roll before the bounds
       pass, so a score of 19–21 can read past its own class row. */
    unsigned index = 19*(cls/3)+score;
    return index < sizeof(game->original.creation_constitution)/sizeof(game->original.creation_constitution[0]) ? game->original.creation_constitution[index] : 0;
}

static void constrain_creation(const GameData *game, CampaignMember *member) {
    /* CODE.1 C+0x3404 clamps to the racial bounds with their modifiers,
       then raises any attributes below the selected class minima. */
    unsigned classes = 0, highest = 0, lowest = 20;
    int dice_max = 0;
    for (unsigned i = 0; i < PARTY_CLASSES && member->classes[i] < 6; ++i) {
        unsigned level = member->levels[i];
        dice_max += game->original.creation_dice[member->classes[i]]*level;
        if (level > highest) highest = level;
        if (level < lowest) lowest = level;
        ++classes;
    }
    for (unsigned i = 0; i < ATTRIBUTES; ++i) {
        int value = member->attributes[i];
        const uint8_t *bounds = game->original.creation_bounds[member->race][i];
        int modifier = game->original.creation_modifiers[member->race][i];
        int min = bounds[0]+modifier, max = bounds[1]+modifier;
        if (value < min) value = min;
        if (value > max) value = max;
        for (unsigned j = 0; j < classes; ++j) {
            int minimum = game->original.creation_minima[member->classes[j]][i];
            if (value < minimum) value = minimum;
        }
        member->base_attributes[i] = member->attributes[i] = (uint8_t)value;
    }
    if (member->attributes[STRENGTH] != 18 || !has_class(member, 0)) member->exceptional_strength = 0;
    else if (!member->exceptional_strength) member->exceptional_strength = 1;
    else if (member->exceptional_strength > 100) member->exceptional_strength = 100;
    member->base_exceptional_strength = member->exceptional_strength;
    int con = creation_constitution(game, member->classes[0], member->attributes[CONSTITUTION]);
    int hp_bonus = (con > 0 ? con : 0)*(int)highest;
    int min_hp = (int)lowest+hp_bonus, max_hp = dice_max/(int)classes+hp_bonus;
    if (member->max_hp < min_hp) member->max_hp = min_hp;
    if (member->max_hp > max_hp) member->max_hp = max_hp;
    member->hp = member->max_hp;
}

/* CODE.2 C+0x3de4 reveals the priest choices for every open base tier. */
static void refresh_cleric(const GameData *game, CampaignMember *member, unsigned step_level) {
    CampaignMember capacity = *member;
    for (unsigned slot = 0; slot < PARTY_CLASSES; ++slot)
        if (capacity.classes[slot] == 3) capacity.levels[slot] = (uint8_t)step_level;
    member->spellbook[SPELL_PRIEST][8] = 0x11;
    for (unsigned tier = 0; tier < SPELL_TIERS; ++tier) {
        unsigned slots = campaign_spell_slots(game, &capacity, SPELL_PRIEST, tier);
        for (unsigned i = 0; i < game->original.book_entries[SPELL_PRIEST][tier]; ++i) {
            uint8_t *spell = &member->spellbook[SPELL_PRIEST][tier*SPELLS_PER_TIER+i];
            if (!slots) *spell = 0xff;
            else if ((*spell & 15) == 15) *spell = 0;
        }
    }
}

bool campaign_template(const GameData *game, unsigned id, CampaignMember *out) {
    CampaignMember pc = {0};
    if (!game || !out || id >= PARTY_TEMPLATES || !import_record(game,game->original.roster[id],&pc)
        || !pc.name[0] || pc.portrait_offset < 0) return false;
    /* C+0x148f0 initializes the assigned copy. The template is immutable. */
    pc.identified = 0;
    for (unsigned i = 0; i < PARTY_CLASSES; ++i) {
        if (pc.classes[i] == 3) refresh_cleric(game,&pc,pc.levels[i]);
        if (pc.classes[i] == 4) campaign_set_item(&pc,0,166,false);
    }
    *out = pc;
    return true;
}

static unsigned advance_member(const GameData *game, Campaign *campaign, CampaignMember *member,
                               unsigned classes, unsigned share) {
    unsigned changes = 0;
    for (unsigned slot = 0; slot < classes; ++slot) {
        unsigned previous = member->levels[slot], cls = member->classes[slot];
        if (!previous || cls >= sizeof(game->original.creation_dice)) continue;
        member->experience[slot] += share;
        uint32_t threshold;
        while ((threshold = campaign_next_level_xp(game, member, slot)) && member->experience[slot] >= threshold)
            ++member->levels[slot];
        unsigned level = member->levels[slot];
        if (level == previous) continue;

        /* C+0xdf47 passes the new class level, even for the other class in
           a cleric's record. Mage preparation capacity is read live. */
        if (has_class(member, 3)) refresh_cleric(game, member, level);
        int roll = campaign_roll(campaign, 1, game->original.creation_dice[cls], 0, 0);
        unsigned cap = cls <= 3 ? 10 : 11;
        int fixed = cls < 3 ? 3 : cls == 4 ? 1 : 2;
        int gain = (level < cap ? roll : fixed)+creation_constitution(game, cls, member->attributes[CONSTITUTION]);
        if (gain < 1) gain = 1;
        gain /= (int)classes;
        member->hp += gain;
        member->max_hp += gain;
        ++changes;
    }
    return changes;
}

bool campaign_create_member(Campaign *random, const GameData *game, CampaignMember *member,
                            unsigned race, CreationClass profession) {
    const OriginalStartingKit *kit = starting_kit(game, race, profession);
    if (!kit) return false;
    for (unsigned i = 0; i < kit->count; ++i)
        if (kit->items[i] >= 0 && !campaign_item(game, (unsigned)kit->items[i])) return false;
    CampaignMember next = {.race = (uint8_t)race, .portrait_offset = 0, .base_armor_class = 10};
    memcpy(next.classes, creation_classes[profession], sizeof(next.classes));
    unsigned classes = 1+(next.classes[1] != 255);
    for (unsigned i = 0; i < classes; ++i) {
        next.experience[i] = 35004/classes;
        next.levels[i] = 1;
        uint32_t threshold;
        while ((threshold = campaign_next_level_xp(game, &next, i)) && next.experience[i] >= threshold) ++next.levels[i];
    }
    const uint8_t *age = game->original.creation_ages[race];
    next.age = age[0]+(unsigned)campaign_roll(random, age[1], age[2], 0, 0);
    /* CODE.1 C+0x334c rolls all attributes before assigning initial HP. */
    for (unsigned i = 0; i < ATTRIBUTES; ++i)
        next.attributes[i] = (uint8_t)(3+campaign_roll(random, 3, 6, 0, 0));
    if (race != 2 && next.attributes[STRENGTH] >= 18 && has_class(&next, 0))
        next.exceptional_strength = (unsigned)campaign_roll(random, 1, 100, 0, 0);
    int hp = 0;
    for (unsigned i = 0; i < classes; ++i)
        hp += campaign_roll(random, next.levels[i], game->original.creation_dice[next.classes[i]], 0, 0);
    int original_hp = hp/(int)classes+creation_constitution(game, next.classes[classes-1], next.attributes[CONSTITUTION]);
    next.max_hp = signed_word((const uint8_t[]){(uint8_t)original_hp, (uint8_t)((uint32_t)original_hp >> 8)});
    constrain_creation(game, &next);

    static const unsigned worn[] = {HEAD_ARMOR,BODY_ARMOR,HAND_RIGHT,HAND_LEFT};
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i) next.inventory[i] = -1;
    for (unsigned i = 0; i < kit->count; ++i) next.inventory[i < 4 ? worn[i] : i-4] = kit->items[i];
    memset(next.spellbook, 0xff, sizeof(next.spellbook));
    if (has_class(&next, 4)) {
        static const uint8_t known[] = {0,4,5,6,10,11,12,22,24,27,30,33,41};
        for (unsigned i = 0; i < sizeof(known); ++i) next.spellbook[SPELL_MAGE][known[i]] = 0;
        next.inventory[0] = 0xa6; /* Adventure import puts the book here at C+0x16c27. */
    }
    if (has_class(&next, 3)) refresh_cleric(game, &next, class_level(&next, 3));
    *member = next;
    return true;
}

void campaign_creation_adjust(const GameData *game, CampaignMember *member, unsigned stat, int change) {
    if ((change != -1 && change != 1) || stat > ATTRIBUTES) return;
    if (stat == ATTRIBUTES) member->max_hp += change;
    else if (stat == STRENGTH && member->attributes[STRENGTH] == 18 && has_class(member, 0)
             && (change > 0 || member->exceptional_strength > 1)) {
        member->exceptional_strength = (unsigned)((int)member->exceptional_strength+change);
    } else member->attributes[stat] = (uint8_t)(member->attributes[stat]+change);
    constrain_creation(game, member);
}

/* Original roster index, independent of the current formation, display
   name, HP and portrait. Only these speakers have verified native scripts. */
bool campaign_supported_companion(unsigned id) {
    return id == 8 || id == 9 || id == 1 || id == 5 || id == 2;
}

unsigned campaign_decline_flag(unsigned id) {
    /* The original marks even a living dismissed template 2 with 17. */
    return id == 1 ? 28 : id == 9 ? 14 : id == 2 ? 17 : 0;
}

bool campaign_recruit_available(const Campaign *campaign, unsigned id) {
    if (!campaign_supported_companion(id)) return false;
    if (id == 2 && (!campaign_flag(campaign,48) || campaign_flag(campaign,65))) return false;
    if (campaign_flag(campaign,4+id) || campaign_flag(campaign,15+id)
        || (campaign_decline_flag(id) && campaign_flag(campaign,campaign_decline_flag(id)))) return false;
    for (unsigned i = 0; i < PARTY_CAPACITY; ++i)
        if (campaign->companion[i] == id+1) return false;
    return true;
}

/* C+14adc, C+14e9c and C+2d234. The inactive record owns no items.
   Replacement transfers pack contents first. A forced departure drops
   everything transferable on the destination map. */
static void retire(Campaign *draft, unsigned slot, CampaignMember *incoming, PartyTransfer *transfer) {
    unsigned id = draft->companion[slot]-1;
    CampaignMember *outgoing = &draft->party[slot];
    unsigned free_slot = 0;
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i) {
        int item = outgoing->inventory[i];
        bool known = (outgoing->identified & (1u << i)) != 0;
        campaign_set_item(outgoing,i,-1,false);
        if (item == -1 || item == 166) continue;
        if (incoming && i < PACK_SLOTS) {
            while (free_slot < PACK_SLOTS && incoming->inventory[free_slot] != -1) ++free_slot;
            if (free_slot < PACK_SLOTS) {
                campaign_set_item(incoming,free_slot++,item,known);
                continue;
            }
        }
        transfer->items[transfer->count] = (unsigned)item;
        transfer->identified[transfer->count++] = known;
    }
    outgoing->identified = outgoing->spell_armor = 0;
    outgoing->hand_ready[0] = outgoing->hand_ready[1] = outgoing->blur_until = 0;
    draft->departed[id] = *outgoing;
    draft->departed_mask |= 1u << id;
    campaign_clear_flag(draft,4+id);
    if (incoming) {
        if (outgoing->hp <= 0) campaign_set_flag(draft,15+id);
        if (campaign_decline_flag(id)) campaign_set_flag(draft,campaign_decline_flag(id));
    }
}

bool campaign_join(Campaign *draft, const GameData *game, unsigned id, unsigned replace, PartyTransfer *transfer) {
    if (!draft || !game || !transfer || !draft->active || !draft->arrived
        || !campaign_recruit_available(draft,id)) return false;
    unsigned count = campaign_size(draft), slot = count;
    if (count == PARTY_CAPACITY) {
        if (replace >= count || !draft->companion[replace]
            || draft->party[replace].portrait_offset >= 2*PORTRAIT_SEX_STRIDE
            || draft->companion[replace] > PARTY_TEMPLATES) return false;
        slot = replace;
    } else if (replace != PARTY_CAPACITY) return false;
    CampaignMember incoming;
    if (!campaign_template(game,id,&incoming)) return false;
    if (draft->departed_mask & (1u << id)) {
        const CampaignMember *stored = &draft->departed[id];
        if (memcmp(stored->name,incoming.name,sizeof(incoming.name)) || stored->identified) return false;
        for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i)
            if (stored->inventory[i] != -1) return false;
        incoming = *stored;
        if (has_class(&incoming,4)) campaign_set_item(&incoming,0,166,false);
    }
    Campaign next = *draft;
    PartyTransfer result = {.slot = slot};
    if (slot < count) retire(&next,slot,&incoming,&result);
    next.departed_mask &= ~(1u << id);
    next.departed[id] = (CampaignMember){0};
    next.party[slot] = incoming;
    next.companion[slot] = (uint8_t)(id+1);
    campaign_set_flag(&next,4+id);
    unsigned coins;
    if (!campaign_coin_offer(&next,game,&coins) || !campaign_party_alive(&next)) return false;
    *draft = next;
    *transfer = result;
    return true;
}

bool campaign_leave_maze(Campaign *draft, PartyTransfer *transfer) {
    if (!draft || !transfer || !campaign_flag(draft,12)) return false;
    unsigned count = campaign_size(draft), slot = 0;
    while (slot < count && draft->companion[slot] != 9) ++slot;
    if (slot == count || (draft->departed_mask & (1u << 8))) return false;
    *transfer = (PartyTransfer){.slot = slot};
    retire(draft,slot,NULL,transfer);
    /* Keep the native list dense. Move the entire record and controller
       reference together, never transferring inventories between identities. */
    unsigned last = count-1;
    if (slot != last) {
        draft->party[slot] = draft->party[last];
        draft->companion[slot] = draft->companion[last];
    }
    draft->party[last] = (CampaignMember){0};
    draft->companion[last] = 0;
    if (draft->next_hand/PARTY_HANDS == slot) draft->next_hand = 0;
    else if (draft->next_hand/PARTY_HANDS == last) draft->next_hand = slot*PARTY_HANDS + draft->next_hand%PARTY_HANDS;
    return true;
}

bool campaign_begin_fresh(Campaign *campaign, GameData *game,
                          const CampaignMember party[CAMPAIGN_FOUNDERS], uint32_t seed) {
    Campaign next = {.active = true, .random = seed, .hour = 14};
    for (unsigned i = 0; i < CAMPAIGN_FOUNDERS; ++i) {
        next.party[i] = party[i];
        const CampaignMember *member = &next.party[i];
        bool valid_class = false;
        for (unsigned k = 0; k < CREATION_CLASSES; ++k)
            if (campaign_creation_class(game, member->race, (CreationClass)k)
                && !memcmp(member->classes, creation_classes[k], sizeof(member->classes))) valid_class = true;
        if (!valid_class || !member->name[0] || member->hp <= 0 || member->hp != member->max_hp
            || member->alignment >= CREATION_ALIGNMENTS || member->portrait_offset < 0
            || (unsigned)member->portrait_offset/PORTRAIT_SEX_STRIDE != member->sex
            || !campaign_creation_face(member->sex, (unsigned)member->portrait_offset%PORTRAIT_SEX_STRIDE))
            return entry_error(game, "Incomplete fresh party");
    }
    if (party[0].portrait_offset == party[1].portrait_offset)
        return entry_error(game, "Choose different portraits");
    /* CODE.1 C+0x6019 suppresses the second copy of shared starting
       containers when both starting profiles use the same equipment row. */
    if (party[0].race == party[1].race && !memcmp(party[0].classes, party[1].classes, sizeof(party[0].classes))) {
        for (unsigned i = 0; i < 10; ++i) {
            const uint8_t *item = campaign_item(game, (unsigned)next.party[1].inventory[i]);
            if (item && item[0x2f] == 1) next.party[1].inventory[i] = -1;
        }
    }
    for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i)
        if (!campaign_item(game, campaign_drop_types[i]) || campaign_has_item(&next, campaign_drop_types[i]))
            return entry_error(game, "Opening loot definitions missing or already in the party");
    *campaign = next;
    return true;
}

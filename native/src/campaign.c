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
    const uint8_t *slots = game->original.container_size;
    uint8_t count[4];
    if (fread(count, 1, sizeof(count), file) != sizeof(count)) return false;
    /* This reader starts after the four stock Quick Start character records. */
    if (dword(count) || fseek(file, 12, SEEK_CUR)) return false;
    unsigned container = 0;
    for (unsigned group = 0; group < ORIGINAL_CONTAINERS; ++group) {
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
    pc->conditions = pc->hp > 0 ? word(row+0x10) & 0x1c00 : 0;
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
    return campaign_damage_roll(campaign,count,sides,per_die,bonus,NULL);
}

int campaign_damage_roll(Campaign *campaign, unsigned count, unsigned sides, int per_die, int bonus,
                         DamageDice *record) {
    for (unsigned i = 0; i < count && sides; ++i) {
        campaign->random = campaign->random * 0x41c64e6du + 0x3039u;
        unsigned random = campaign->random >> 16 & 0x7fffu;
        int face=(int)((random * sides) >> 15)+1;
        if (record && i<sizeof record->values) record->values[i]=(unsigned char)face;
        bonus+=face+per_die;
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

/* Keep the original three shortcuts and their saved, mutable rows. Other
   containers use the stock DOS row minus slots already taken or fired. */
static unsigned container_index(unsigned group) {
    for (unsigned i = 0; i < CAMP_CONTAINERS; ++i)
        if (camp_container_groups[i] == group) return i;
    return CAMP_CONTAINERS + group;
}

int campaign_container_index(const GameData *game, int type) {
    const uint8_t *row = campaign_item(game, (unsigned)type);
    if (!row || row[0x2f] != 1 || row[0x31] >= ORIGINAL_CONTAINERS) return -1;
    return (int)container_index(row[0x31]);
}

static unsigned container_group(unsigned index) {
    return index < CAMP_CONTAINERS ? camp_container_groups[index] : index-CAMP_CONTAINERS;
}

unsigned campaign_container_slots(const GameData *game, unsigned index) {
    unsigned group = container_group(index);
    return group < ORIGINAL_CONTAINERS ? game->original.container_size[group] : 0;
}

int campaign_container_item(const Campaign *campaign, const GameData *game, unsigned index, unsigned slot) {
    if (slot >= campaign_container_slots(game,index)) return -1;
    unsigned group = container_group(index);
    unsigned stored = campaign->stored[group][slot];
    if (stored) return (int)(stored & 0x7fff)-1;
    if (index < CAMP_CONTAINERS && campaign->camp_contents_available)
        return campaign->camp_contents[index][slot];
    if (slot < campaign->quiver_spent[group] || (campaign->container_taken[group] & (1u<<slot))) return -1;
    return game->original.container_items[group][slot];
}

void campaign_clear_container_slot(Campaign *campaign, unsigned index, unsigned slot) {
    unsigned group = container_group(index);
    if (group >= ORIGINAL_CONTAINERS || slot >= CAMP_CONTAINER_SLOTS) return;
    if (campaign->stored[group][slot]) campaign->stored[group][slot] = 0;
    else if (index < CAMP_CONTAINERS && campaign->camp_contents_available)
        campaign->camp_contents[index][slot] = -1;
    else campaign->container_taken[group] |= 1u<<slot;
}

bool campaign_container_known(const Campaign *party, unsigned index, unsigned slot) {
    unsigned group = container_group(index);
    return group < ORIGINAL_CONTAINERS && slot < CAMP_CONTAINER_SLOTS && (party->stored[group][slot] & 0x8000);
}

/* C+11cbe..11d9a. Specialized containers, large items and like-kind nesting. */
static bool container_accepts(const GameData *game, unsigned group, int type) {
    const uint8_t *item = campaign_item(game,(unsigned)type);
    if (!item || !campaign_item_movable(type)) return false;
    unsigned kind = game->original.container_kind[group];
    static const unsigned category[] = {13,14,12,15};
    if (kind >= 3) return kind <= 6 && item[0x2f] == category[kind-3];
    if (kind < 2 && (item[0x35] & 3) >= 2) return false;
    return item[0x2f] != 1 || (item[0x31] < ORIGINAL_CONTAINERS &&
        game->original.container_kind[item[0x31]] != kind);
}

/* C+f5f8. Count nested contents once, and reject cycles even inside a
   weightless bag of holding. The outer item contributes its own weight. */
static int contents_weight(const Campaign *party, const GameData *game, unsigned group, uint64_t *visited) {
    uint64_t bit = UINT64_C(1)<<group;
    if (*visited & bit) return -1;
    *visited |= bit;
    unsigned index = container_index(group);
    int weight = 0;
    for (unsigned i=0; i<game->original.container_size[group]; ++i) {
        int type = campaign_container_item(party,game,index,i);
        if (type == -1) continue;
        const uint8_t *item = campaign_item(game,(unsigned)type);
        if (!item) return -1;
        weight += item[0x30];
        if (item[0x2f] == 1) {
            if (item[0x31] >= ORIGINAL_CONTAINERS) return -1;
            int child = contents_weight(party,game,item[0x31],visited);
            if (child < 0) return -1;
            weight += child;
        }
    }
    return group == 20 ? 0 : weight;
}

bool campaign_storage_valid(const Campaign *party, const GameData *game) {
    for (unsigned group=0; group<ORIGINAL_CONTAINERS; ++group) {
        unsigned index = container_index(group);
        bool changed = false;
        for (unsigned i=0; i<CAMP_CONTAINER_SLOTS; ++i) {
            unsigned stored = party->stored[group][i];
            if (!stored) continue;
            if (i >= game->original.container_size[group] ||
                !container_accepts(game,group,(int)(stored & 0x7fff)-1)) return false;
            /* An overlay must never conceal a second copy underneath it. */
            if (index < CAMP_CONTAINERS && party->camp_contents_available) {
                if (party->camp_contents[index][i] >= 0) return false;
            } else if (i >= party->quiver_spent[group] && !(party->container_taken[group] & (1u<<i))
                       && game->original.container_items[group][i] >= 0) return false;
            changed = true;
        }
        if (changed) {
            uint64_t visited = 0;
            int weight = contents_weight(party,game,group,&visited);
            if (weight < 0 || weight > 2*game->original.container_limit[group]) return false;
        }
    }
    return true;
}

bool campaign_store_item(Campaign *party, const GameData *game, unsigned index, unsigned slot, int type, bool known) {
    if (slot >= campaign_container_slots(game,index) || type < 0 || type >= 0x7fff) return false;
    unsigned group = container_group(index);
    if (index != container_index(group)) return false;
    Campaign draft = *party;
    if (campaign_container_item(party,game,index,slot) >= 0) campaign_clear_container_slot(&draft,index,slot);
    draft.stored[group][slot] = (uint16_t)((type+1) | (known ? 0x8000 : 0));
    if (!campaign_storage_valid(&draft,game)) return false;
    *party = draft;
    return true;
}

/* A group has one owner. Repeated references would double-spend a slot or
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
    int group = campaign_container_index(game,type);
    if (group < 0) return true;
    /* Older saves may reference the same stock quiver from two members.
       Count its shared stock once. Mutable imported rows must stay unique. */
    if (purse->owners.groups[group])
        return group >= CAMP_CONTAINERS || !campaign->camp_contents_available;
    purse->owners.groups[group] = true;
    unsigned before = purse->half_weight;
    for (unsigned i = 0; i < campaign_container_slots(game,group); ++i) {
        int child = campaign_container_item(campaign,game,group,i);
        if (child == (int)purse->sought && !purse->total) {
            purse->nested = true;
            purse->group = group;
            purse->slot = i;
        }
        if (!inspect_contents(campaign, game, child, purse)) return false;
    }
    if (item[0x31] == 20) purse->half_weight = before;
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

/* Dialogue op 40 follows the same cursor-first, depth-first order as
   op 8. Stock quest tokens are unique. On an imported duplicate, stop
   after the first match even for a loose token (+f5c6 continues in DOS). */
bool campaign_take_carried_item(Campaign *party, const GameData *game, unsigned item) {
    Purse purse = {.sought = item};
    if (!item || item > INT16_MAX || !inspect_purse(party,game,&purse) || !purse.total) return false;
    if (!purse.nested) return campaign_take_item(party,item);
    campaign_clear_container_slot(party,purse.group,purse.slot);
    return true;
}

bool campaign_cursor_contains(const Campaign *campaign, const GameData *game, unsigned item) {
    Purse purse = {.sought = item};
    return item && item <= INT16_MAX && inspect_purse(campaign, game, &purse) && purse.cursor;
}

bool campaign_owners(const Campaign *campaign, const GameData *game, ContainerOwners *owners) {
    Purse purse = {0};
    if (!inspect_purse(campaign,game,&purse)) return false;
    /* Waiting companions own their containers, but cannot provide
       currency or quest predicates to the travelling party. */
    for (unsigned id=0; id<PARTY_TEMPLATES; ++id)
        if (campaign->waiting_mask & (1u<<id))
            for (unsigned j=0; j<CAMPAIGN_SLOTS; ++j)
                if (!inspect_contents(campaign,game,campaign->departed[id].inventory[j],&purse)) return false;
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
    campaign_clear_container_slot(campaign,purse.group,purse.slot);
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

bool campaign_timed_potion(int item) {
    return item == 61 || item == 62 || item == 64;
}

static bool healing_potion(int item) {
    return item == 60 || item == 63;
}

/* C+26752 dispatches documents to C+251a0. The second argument is
   one-based in T starting at 864. The tome (867) has its own quest check. */
unsigned campaign_document(int item) {
    switch (item) {
    case 56: return 864;
    case 120: return 865;
    case 231: return 866;
    case 232: return 868;
    case 230: return 869;
    case 143: return 870;
    case 229: return 871;
    case 233: return 872;
    case 140: return 873;
    case 141: return 874;
    case 234: return 875;
    case 142: return 876;
    case 235: return 877;
    case 275: return 878;
    default: return 0;
    }
}

/* Stock hand-use jump table C+25dfc. Special ritual scrolls have
   separate quest conditions and must never be treated as spells. */
int campaign_scroll_spell(const GameData *game, int item) {
    static const int priest[] = {
        80,81,82,83,84,85,86,90,91,25,93,94,95,100,101,102,103,104,
        110,111,112,113,120,121,122,130,131
    };
    if (campaign_mage_scroll(item)) return game->original.scroll_spell[item-167];
    if (item>=202 && item<=228) return priest[item-202];
    return item==301 ? SPELL_RAISE_DEAD : -1;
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
        return type == PALADINS_EYEPATCH || type == FOOTMANS_PICK || campaign_wand(type) || category == 2 || category == 13 || (category >= 9 && category <= 11) || type == 0x30 || type == 90 || type == 73 || type == 53 || type == 115 || type == 121
            || consumable_flag(type) || healing_potion(type) || campaign_timed_potion(type) || type == 66 || campaign_document(type)
            || type==122 || type==124 || ritual_flag(type) || campaign_scroll_spell(game,type)>=0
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

/* C+11808 accepts a scroll on the mage book. Never consume a scroll
   that would teach an unimplemented spell or replace a ready copy. */
const char *campaign_scribe_error(const GameData *game, const CampaignMember *pc, int item) {
    if (!campaign_mage_scroll(item)) return "ONLY MAGE SPELL SCROLLS CAN BE COPIED";
    if (!has_class(pc,4)) return "A MAGE MUST OWN THE SPELLBOOK";
    if (!campaign_can_act(pc)) return "THIS MAGE CANNOT STUDY NOW";
    unsigned spell=game->original.scroll_spell[item-167];
    const uint8_t *book=pc->spellbook[SPELL_MAGE];
    if (!campaign_spell_supported(spell)) return "THIS SPELL CANNOT BE LEARNED";
    if ((book[spell]&15)!=15) return "THIS MAGE ALREADY KNOWS THE SPELL";
    unsigned tier=spell/SPELLS_PER_TIER, known=0, intelligence=pc->attributes[INTELLIGENCE];
    for (unsigned i=0;i<SPELLS_PER_TIER;++i)
        if ((book[tier*SPELLS_PER_TIER+i]&15)!=15) ++known;
    if (intelligence>20 || known>=game->original.known_limit[intelligence])
        return "SPELLBOOK LIMIT REACHED AT THIS LEVEL";
    return NULL;
}

static bool scribe_scroll(const GameData *game, CampaignMember *pc, int item) {
    if (campaign_scribe_error(game,pc,item)) return false;
    pc->spellbook[SPELL_MAGE][game->original.scroll_spell[item-167]]=0;
    return true;
}

bool campaign_cursor_exchange(const GameData *game, CampaignMember *member, unsigned slot,
                              int *item, bool *identified) {
    if (slot >= CAMPAIGN_SLOTS) return false;
    int previous = member->inventory[slot];
    if (previous==166 && scribe_scroll(game,member,*item)) {
        *item=-1;
        *identified=false;
        return true;
    }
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
        if (campaign_flag(campaign,(unsigned)item-97)) return false;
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
    return campaign_can_act(pc) && pc->hand_ready[slot-HAND_RIGHT] <= campaign->combat_tick
        && (consumable_flag(item) || healing_potion(item) || campaign_timed_potion(item) || item == 66);
}

CampaignUse campaign_use_equipped(Campaign *campaign, unsigned member, unsigned slot) {
    if (!campaign_can_use_equipped(campaign, member, slot)) return USE_UNAVAILABLE;
    CampaignMember *pc = &campaign->party[member];
    int item = pc->inventory[slot];
    if (campaign_timed_potion(item)) {
        /* C+2701b, +2709f, +2713a. Each potion replaces its own timer.
           +1202c caps Strength at 20. Retain the actual increment across
           a second dose so expiration never leaves a permanent bonus. */
        uint64_t until=campaign->combat_tick+10800u*campaign_roll(campaign,1,4,0,4);
        if (item==61) pc->fire_until=until;
        else if (item==64) pc->speed_until=until;
        else {
            unsigned strength=pc->attributes[STRENGTH];
            if (strength<20) {
                pc->giant_bonus+=20-strength;
                pc->attributes[STRENGTH]=20;
            }
            pc->giant_until=until;
        }
    } else if (item == 66) {
        /* C+2720e -> C+9d90 (-1). No identification or hand delay.
           The original skips a full-health dose only when ill. A
           healthy user still spends the item and makes the roll. */
        if (pc->hp==pc->max_hp && (pc->conditions&(POISONED|DISEASED))) return USE_FULL_HP;
        int amount = campaign_roll(campaign,1,4,0,8);
        pc->hp += amount < pc->max_hp-pc->hp ? amount : pc->max_hp-pc->hp;
        pc->conditions &= ~(POISONED | DISEASED);
        pc->slow_poison_until = 0;
    } else if (healing_potion(item)) {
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
    if (other==166 && scribe_scroll(game,dest,item)) {
        campaign_set_item(source,from_slot,-1,false);
        return true;
    }
    if (tome_join(item,other)) {
        if (campaign_flag(campaign,(unsigned)item-97)) return false;
        campaign_set_item(source,from_slot,-1,false);
        campaign_set_flag(campaign,(unsigned)item-97);
        return true;
    }
    return campaign_swap_item(campaign,game,from_member,from_slot,to_member,to_slot);
}

/* Dragging is a pure exchange, never a request to scribe or bind pages. */
bool campaign_swap_item(Campaign *campaign, const GameData *game,
                        unsigned from_member, unsigned from_slot, unsigned to_member, unsigned to_slot) {
    if (from_member >= campaign_size(campaign) || to_member >= campaign_size(campaign)
        || from_slot >= CAMPAIGN_SLOTS || to_slot >= CAMPAIGN_SLOTS) return false;
    CampaignMember *source = &campaign->party[from_member], *dest = &campaign->party[to_member];
    int item = source->inventory[from_slot], other = dest->inventory[to_slot];
    if (!campaign_item_movable(item) || (other >= 0 && !campaign_item_movable(other))
        || !slot_accepts(game, dest, to_slot, item)
        || !slot_accepts(game, source, from_slot, other)) return false;
    bool identified = (source->identified >> from_slot) & 1;
    bool other_identified = (dest->identified >> to_slot) & 1;
    campaign_set_item(source, from_slot, other, other_identified);
    campaign_set_item(dest, to_slot, item, identified);
    return true;
}

/* Pack shortcuts use the same two-way validation and identification
   transfer as manual placement. Try empty slots before exchanging gear. */
bool campaign_equip_pack(Campaign *party, const GameData *game, unsigned member, unsigned pack) {
    if (member>=campaign_size(party) || pack>=PACK_SLOTS || party->cursor_item) return false;
    CampaignMember *pc=&party->party[member];
    int item=pc->inventory[pack];
    if (!campaign_item_movable(item)) return false;
    static const unsigned slots[] = {HEAD_ARMOR,BODY_ARMOR,GLOVES,BODY_ACCESSORY,
        ACCESSORY_LEFT,ACCESSORY_RIGHT,BELT_CONTAINER,HAND_RIGHT,HAND_LEFT};
    for (int occupied=0;occupied<=1;++occupied) {
        for (unsigned i=0;i<sizeof(slots)/sizeof(*slots);++i) {
            unsigned slot=slots[i];
            if ((pc->inventory[slot]>=0)!=occupied || !slot_accepts(game,pc,slot,item)) continue;
            if (campaign_belt_container((unsigned)item) && slot!=BELT_CONTAINER) continue;
            if (slot==HAND_RIGHT || slot==HAND_LEFT) {
                CampaignMember next=*pc;
                next.inventory[slot]=(int16_t)item;
                if (campaign_equipment_fit(game,pc,&next)!=EQUIP_OK) continue;
                unsigned mask=campaign_hand_mask(game,&next);
                unsigned other=1u<<(1-(slot-HAND_RIGHT));
                if (!(mask & (1u<<(slot-HAND_RIGHT))) ||
                    (campaign_hand_mask(game,pc) & other & ~mask)) continue;
            }
            if (campaign_move_item(party,game,member,pack,member,slot)) return true;
        }
    }
    return false;
}

static bool ranged_only(int type) {
    switch (type) {
    case 0x2e: case 0x2f: case 0x30: case 0x41: case 0x57: case 0x59: case 0x5a: return true;
    default: return false;
    }
}

static bool hand_weapon(int type, const uint8_t *item) {
    return item && ((type>=HAND_CHILL && type<=HAND_LICH) || (item[0x2f] >= 9 && item[0x2f] <= 11) || ranged_only(type));
}

static bool paired_weapon(int type) {
    return type == 0x2b || type == 0x59 || type == 0x68 || type == 0x9f
        || type == 0x102 || type == 0x103;
}

/* C+240a8 applies class permissions before the two-hand checks.
   Scrolls use their own caster and level check. */
static bool weapon_allowed(const CampaignMember *pc, int id, const uint8_t *item) {
    if (has_class(pc,3) && item[0x2f] == 10) return false;
    if (has_class(pc,0) || has_class(pc,1) || has_class(pc,2)) return true;
    if (paired_weapon(id) || id == 38 || id == 248 || id == 249 ||
        (id >= HAND_CHILL && id <= HAND_LICH)) return true;
    if (has_class(pc,5) && (!has_class(pc,3) || has_class(pc,4)))
        return ranged_only(id) || item[0x2f]==13 || (id >= 39 && id <= 41) || (id >= 250 && id <= 255);
    return !has_class(pc,4);
}

/* Inspect class eligibility independently of the current hand pairing. */
bool campaign_class_permits(const GameData *game,const CampaignMember *pc,int type) {
    const uint8_t *item=campaign_item(game,(unsigned)type);
    if (!item) return false;
    if (item[0x2f]==4) return slot_accepts(game,pc,BODY_ARMOR,type);
    return !hand_weapon(type,item) || weapon_allowed(pc,type,item);
}

/* Enhanced guards new assignments. The DOS cursor itself accepts items
   that C+24478 later disables. Preserve that distinction for Classic,
   and let old saves unload either hand without moving anything on load. */
EquipmentFit campaign_equipment_fit(const GameData *game, const CampaignMember *before,
                                    const CampaignMember *after) {
    for (unsigned slot=HAND_RIGHT;slot<=HAND_LEFT;++slot) {
        int id=after->inventory[slot];
        if (id<0 || before->inventory[slot]==id) continue;
        const uint8_t *item=campaign_item(game,(unsigned)id);
        bool weapon=hand_weapon(id,item);
        if (weapon && !weapon_allowed(after,id,item)) return EQUIP_CLASS;
        int other=after->inventory[slot==HAND_RIGHT ? HAND_LEFT : HAND_RIGHT];
        const uint8_t *pair=campaign_item(game,(unsigned)other);
        if (!item || !pair) continue;
        bool shield=item[0x2f]==2, other_shield=pair[0x2f]==2;
        if (shield && other_shield) return EQUIP_SHIELDS;
        if (((shield || campaign_wand(id)) && hand_weapon(other,pair) && (pair[0x35]&3)==2) ||
            ((other_shield || campaign_wand(other)) && weapon && (item[0x35]&3)==2)) return EQUIP_TWO_HANDS;
    }
    return EQUIP_OK;
}

unsigned campaign_hand_mask(const GameData *game, const CampaignMember *member) {
    const int right = member->inventory[HAND_RIGHT], left = member->inventory[HAND_LEFT];
    const uint8_t *r = campaign_item(game, (unsigned)right), *l = campaign_item(game, (unsigned)left);
    /* Loose ammunition participates in the DOS weight comparison. A
       sling has category zero, so it remains independent of its load. */
    const bool rw=hand_weapon(right,r) || (r && r[0x2f]==13);
    const bool lw=hand_weapon(left,l) || (l && l[0x2f]==13);
    unsigned mask = 3;
    if (rw && !weapon_allowed(member,right,r)) mask &= ~1u;
    if (lw && !weapon_allowed(member,left,l)) mask &= ~2u;
    if (rw && (r[0x35] & 3) == 2) mask &= lw ? 0u : 1u;
    if (lw && (l[0x35] & 3) == 2) mask &= rw ? 0u : 2u;
    bool dual=has_class(member,0) || has_class(member,1) || has_class(member,2) || has_class(member,5);
    /* C+247fe, 2490d, 249ec. Without a dual-wield class, even
       two light weapons compete for one active hand. */
    if (rw && lw && !dual) {
        mask &= l[0x30] >= r[0x30] ? 1u : 2u;
    } else if (rw && lw && !(paired_weapon(right) && paired_weapon(left))) {
        unsigned rf = r[0x35] & 3, lf = l[0x35] & 3;
        if (rf < lf) { if (r[0x30] == l[0x30]) mask &= ~1u; }
        else if (l[0x30] >= r[0x30]) mask &= ~2u;
        else if (rf == lf) mask &= ~1u;
    }
    /* Conjurations have empty OBJECTS.DAT weapon fields. They can
       attack independently, including both halves of a claw pair. */
    if (right>=HAND_CHILL && right<=HAND_LICH) mask|=1;
    if (left>=HAND_CHILL && left<=HAND_LICH) mask|=2;
    return mask;
}

static int armor_adjustment(const uint8_t *item) {
    if (!item) return 0;
    unsigned category = item[0x2f];
    return signed_byte(item[0x34]) - (category >= 2 && category <= 8 ? item[0x37] : 0);
}

int campaign_armor_class(const GameData *game,const CampaignMember *member) {
    /* Detached character creation and equipment previews have no carried containers. */
    return campaign_current_ac(NULL,game,member);
}

int campaign_defense(const Campaign *party,const GameData *game,const CampaignMember *member,ArmorParts *parts) {
    /* C+0xefa0 uses the saved base, the worn pieces and D+0x6faf. */
    const uint8_t *armor = campaign_item(game, (unsigned)member->inventory[BODY_ARMOR]);
    int ac = member->base_armor_class + armor_adjustment(armor);
    if (member->inventory[BODY_ACCESSORY] == 0x51 && (!armor || armor[0x2f] != 4)) {
        if (ac > 5) ac = 5;
        if (armor && armor[0x2f] >= 2 && armor[0x2f] <= 8) ac -= armor[0x37];
    }
    parts->body=ac-member->base_armor_class;
    parts->head=armor_adjustment(campaign_item(game,(unsigned)member->inventory[HEAD_ARMOR]));
    ac+=parts->head;
    unsigned dex = campaign_dexterity(member);
    parts->dex=dex<sizeof(game->original.dexterity_armor) ? game->original.dexterity_armor[dex] : 0;
    ac+=parts->dex;
    int equipped=ac;
    unsigned mask = campaign_hand_mask(game, member);
    if (mask & 1) ac += armor_adjustment(campaign_item(game, (unsigned)member->inventory[HAND_RIGHT]));
    if (mask & 2) ac += armor_adjustment(campaign_item(game, (unsigned)member->inventory[HAND_LEFT]));
    parts->hands=ac-equipped;
    /* C+f100..f118. Apply load before the Armor spell cap. */
    unsigned band=party ? campaign_load_band(party,game,member) : 0;
    parts->load=band==4 ? 3 : band==3 ? 1 : 0;
    ac+=parts->load;
    equipped=ac;
    if (member->spell_armor && ac > 6 && (!armor || armor[0x2f] != 4)) ac = 6;
    /* C+efa0 ignores the timed Shield bit (4). Keep its lifetime independent. */
    if (member->scales_until) ac-=2; /* C+f144 */
    parts->effects=ac-equipped;
    parts->ring=(member->inventory[ACCESSORY_LEFT]==0x46 || member->inventory[ACCESSORY_RIGHT]==0x46) ? -1 : 0;
    ac+=parts->ring;
    return ac;
}

int campaign_camp_container(const Campaign *campaign, const GameData *game, unsigned container) {
    if (!campaign_container_slots(game,container)) return -1;
    for (unsigned member = 0; member < campaign_size(campaign); ++member) {
        const CampaignMember *pc = &campaign->party[member];
        if (pc->hp <= 0) continue;
        for (unsigned slot = 0; slot < CAMPAIGN_SLOTS; ++slot) {
            int type = pc->inventory[slot];
            if (type < 0) continue;
            if (campaign_container_index(game,type) == (int)container) return type;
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
    unsigned strength = campaign_strength(member), percent = member->exceptional_strength;
    if (strength == 18 && percent) return percent <= 50 ? 1 : percent <= 99 ? 2 : 3;
    return strength < sizeof(game->original.strength_attack) ? game->original.strength_attack[strength] : 0;
}

int campaign_strength_damage(const GameData *game, const CampaignMember *member) {
    unsigned strength = campaign_strength(member), percent = member->exceptional_strength;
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
    return npc ? campaign_share_experience(campaign,game,word(npc+0x23)) : 0;
}

unsigned campaign_share_experience(Campaign *campaign, const GameData *game, unsigned reward) {
    /* CODE.2 +ddb6 and +de16 use the same exclusion mask for the
       divisor and the recipients. Paralysis excludes a living member. */
    unsigned eligible = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        eligible += campaign_participates(campaign->party+i);
    if (!eligible) return 0;
    unsigned amount = (reward+eligible/2)/eligible;
    unsigned updates = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        CampaignMember *member = &campaign->party[i];
        if (!campaign_participates(member)) continue;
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
    unsigned target=game->original.saving_targets[kind][cls < 3 ? 0 : cls-2][level-1];
    return member->divine.prayer_until && target>1 ? target-1 : target;
}

static unsigned class_level(const CampaignMember *member, unsigned class_id);

/* CODE.2 C+22e40 returns one if none of the three class slots match.
   Use only after eligibility checks, e.g. for a thief using a scroll. */
static unsigned effect_level(const CampaignMember *member, unsigned cls) {
    unsigned level = class_level(member,cls);
    return level ? level : 1;
}

/* Divine effect scaling for the Paladin extension. Keep class checks,
   Turn Undead and scroll eligibility separate from prayer strength. */
static unsigned prayer_level(const CampaignMember *member) {
    unsigned level = class_level(member, 1);
    if (!level) return effect_level(member, 3);
    return level <= 8 ? 0 : level > 17 ? 9 : level-8;
}

#include "magic_hands.h"

static void advance_spell_ticks(Campaign *campaign, uint64_t ticks) {
    /* +89cd restores one point then rolls again only if more is owed.
       Resolve simultaneous deadlines in seat order, including long rests. */
    uint64_t end=campaign->combat_tick+ticks;
    while (ticks) {
        CampaignMember *next=NULL;
        unsigned active=campaign_size(campaign);
        for (unsigned i=0;i<active+(campaign->waiting_mask ? PARTY_TEMPLATES : 0);i++) {
            if (i>=active && !(campaign->waiting_mask & (1u<<(i-active)))) continue;
            CampaignMember *pc=i<active ? campaign->party+i : campaign->departed+(i-active);
            if (pc->strength_recovery && pc->strength_recovery<=end &&
                (!next || pc->strength_recovery<next->strength_recovery)) next=pc;
        }
        if (!next) break;
        if (--next->strength_loss)
            next->strength_recovery+=10800u*campaign_roll(campaign,2,4,0,0);
        else next->strength_recovery=0;
    }
    /* +1e781..1e87b catches up complete 1080-tick periods. Anchor the
       phase to the persisted clock. DOS HP and death are independent,
       whereas native HP zero owns death. Do not revive a dead wearer. */
    uint64_t pulses=(campaign->combat_tick%1080+ticks)/1080;
    campaign->combat_tick += ticks;
    unsigned count=campaign_size(campaign);
    for (unsigned i=0; i<count+(campaign->waiting_mask ? PARTY_TEMPLATES : 0); ++i) {
        if (i>=count && !(campaign->waiting_mask & (1u<<(i-count)))) continue;
        CampaignMember *pc=i<count ? &campaign->party[i] : &campaign->departed[i-count];
        if (pulses && i<count && pc->hp>0 && pc->hp<pc->max_hp
            && (pc->inventory[ACCESSORY_LEFT]==71 || pc->inventory[ACCESSORY_RIGHT]==71)) {
            unsigned room=(unsigned)(pc->max_hp-pc->hp);
            pc->hp+=(int)(pulses<room ? pulses : room);
        }
        expire_magic(pc,campaign->combat_tick);
        DivineState *d=&pc->divine;
        if (d->bless_until<=campaign->combat_tick) d->bless_until=0;
        if (d->hidden_until<=campaign->combat_tick) d->hidden_until=0;
        if (d->prayer_until<=campaign->combat_tick) d->prayer_until=0;
        if (d->aid_until<=campaign->combat_tick) { d->aid_until=0; d->aid_hp=0; }
        if (pc->shield_until <= campaign->combat_tick) pc->shield_until=0;
        if (pc->scales_until <= campaign->combat_tick) pc->scales_until=0;
        if (pc->haste_until <= campaign->combat_tick) pc->haste_until = 0;
        if (pc->blur_until <= campaign->combat_tick) pc->blur_until = 0;
        if (pc->slow_poison_until <= campaign->combat_tick) pc->slow_poison_until = 0;
    }
    for (unsigned i = 0; i < PARTY_TEMPLATES; ++i)
        if (campaign->departed[i].slow_poison_until <= campaign->combat_tick)
            campaign->departed[i].slow_poison_until = 0;
}

void campaign_advance_combat(Campaign *campaign, double elapsed) {
    campaign_advance_combat_observed(campaign,elapsed,NULL);
}

/* Optional last hit per party slot. The caller owns and clears the array. */
void campaign_advance_combat_observed(Campaign *campaign, double elapsed, unsigned *impacts) {
    if (!isfinite(elapsed) || elapsed <= 0) return;
    double total = campaign->combat_remainder + elapsed;
    unsigned ticks = (unsigned)((total+1e-10)/CAMPAIGN_TICK_SECONDS);
    /* C+1e881 and C+1e594. Preserve the DOS early exit on a resisted pulse. */
    for (uint64_t t = 541-campaign->combat_tick%541; t <= ticks; t += 541) {
        for (unsigned i = 0; i < campaign_size(campaign); ++i) {
            CampaignMember *pc = &campaign->party[i];
            if (pc->conditions & POISONED) {
                /* DOS BF58 is a four-pulse counter, not a saving throw.
                   Derive its phase from the persisted clock, first pulse zero. */
                uint64_t pulse = (campaign->combat_tick+t)/541-1;
                if (pc->slow_poison_until > campaign->combat_tick+t && pulse%4) break;
                if (impacts) impacts[i]=1;
                campaign_hurt_member(pc,1);
            }
            if (pc->conditions & DISEASED) {
                if (impacts) impacts[i]=3;
                campaign_hurt_member(pc,3);
            }
        }
    }
    advance_spell_ticks(campaign, ticks);
    campaign->combat_remainder = fmax(0, total-ticks*CAMPAIGN_TICK_SECONDS);
}

CampaignHand campaign_hand(const GameData *game, const CampaignMember *member, unsigned hand) {
    CampaignHand result = {0};
    if (hand >= PARTY_HANDS || !campaign_can_act(member) || !(campaign_hand_mask(game, member) & (1u << hand)))
        return result;
    int id = member->inventory[HAND_RIGHT+hand];
    /* C+ea15 halves melee recovery with integer truncation under Haste. */
    unsigned divisor = (member->haste_until || member->speed_until) ? 2 : 1;
    if (id>=HAND_CHILL && id<=HAND_LICH) return magic_hand(member,id,18/divisor);
    if (id == -1) return (CampaignHand){.usable = true, .dice = 1, .sides = 2, .recovery = 18/divisor};
    const uint8_t *weapon = campaign_item(game, (unsigned)id);
    if (!hand_weapon(id, weapon) || ranged_only(id) || !weapon[0x38] || !weapon[0x39]) return result;
    return (CampaignHand){true, weapon[0x38], weapon[0x39], weapon[0x3a],
                          9u*((weapon[0x35] >> 2) & 15u)/divisor, campaign_strength_damage(game, member), weapon[0x37]};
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
    unsigned strength = campaign_strength(member), pct = member->exceptional_strength;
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

static int melee_target(const GameData *game,const CampaignMember *member,CampaignHand weapon,
                        int ac,CombatMath *m) {
    /* In C+0xc80c, the definition's unsigned modifier is added to the
       required roll. Strength is subtracted. Preserve the observed signs. */
    m->thac=campaign_thac0(member);
    m->ac=ac;
    m->weapon=weapon.weapon_modifier;
    m->str_hit=campaign_strength_attack(game,member);
    return m->thac-m->ac+m->weapon-m->str_hit;
}

int campaign_hit_target(const GameData *game,const CampaignMember *member,CampaignHand weapon,int armor_class) {
    CombatMath scratch;
    return melee_target(game,member,weapon,armor_class,&scratch);
}

static void resolve_melee(const Campaign *campaign,const GameData *game,const CampaignMember *member,
                          CampaignHand weapon,int ac,bool slowed,CombatMath *m) {
    static const int penalty[] = {0,0,1,2,4};
    m->load=penalty[campaign_load_band(campaign,game,member)];
    m->slow=slowed ? -4 : 0;
    m->target=melee_target(game,member,weapon,ac,m)+m->load+m->slow;
    m->accessory=member->inventory[BODY_ACCESSORY]==0x54 ? 3 : 0;
    m->bless=member->divine.bless_until!=0;
    m->aid=member->divine.aid_until!=0;
    m->prayer=member->divine.prayer_until!=0;
    m->bonus=m->accessory+m->bless+m->aid+m->prayer;
}

int campaign_melee_preview(const Campaign *c,const GameData *g,const CampaignMember *pc,
                           CampaignHand weapon,CombatMath *m) {
    *m=(CombatMath){0};
    resolve_melee(c,g,pc,weapon,0,false,m);
    return m->target;
}

static bool physical_hit(int roll, int target) {
    return roll >= 20 || (roll != 1 && roll >= target);
}

CampaignAttack campaign_attack(Campaign *campaign, const GameData *game, unsigned type, int selected_hand) {
    return campaign_attack_from(campaign,game,type,selected_hand,false);
}

CampaignAttack campaign_attack_from(Campaign *campaign, const GameData *game, unsigned type,
                                    int selected_hand, bool indoor) {
    return campaign_attack_against(campaign,game,type,selected_hand,indoor,false,false);
}

CampaignAttack campaign_attack_against(Campaign *campaign,const GameData *game,unsigned type,
                                       int selected_hand,bool indoor,bool held,bool slowed) {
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
        outcome.item = member->inventory[HAND_RIGHT+hand];
        if (member->hand_ready[hand] > campaign->combat_tick) {
            outcome.status = ATTACK_RECOVERING;
            continue;
        }
        member->hand_ready[hand] = campaign->combat_tick+weapon.recovery;
        campaign->next_hand = (index+1)%(unsigned)hands;
        /* C+c85b changes the target. C+c8c1 modifies the die itself
           before the automatic hit/miss checks, even for an empty hand. */
        CombatMath *m=&outcome.math;
        m->recovery=weapon.recovery;
        campaign_reveal(campaign);
        member->divine.hidden_until=0;
        /* CODE.2 +c818 returns success before drawing the d20 for Hold.
           +c898 subtracts four from the threshold against a slowed target. */
        m->automatic=held;
        if (!held) {
            resolve_melee(campaign,game,member,weapon,signed_byte(npc[0x21]),slowed,m);
            m->roll=campaign_roll(campaign,1,20,0,0);
        }
        outcome.status = ATTACK_MISS;
        if (held || physical_hit(m->roll+m->bonus,m->target)) {
            outcome.status = ATTACK_HIT;
            outcome.damage = campaign_damage_roll(campaign, weapon.dice, weapon.sides, weapon.per_die, weapon.strength_damage,&m->rolls);
            m->dice=weapon.dice; m->sides=weapon.sides; m->per_die=weapon.per_die;
            m->raw=outcome.damage; m->strength=weapon.strength_damage;
            /* Ordinary physical resistance at C+0xc910 reduces the result to
               the original minimum of one point. */
            int id = member->inventory[HAND_RIGHT+hand];
            const uint8_t *item = campaign_item(game, (unsigned)id);
            unsigned category = item ? item[0x2f] : 9;
            uint32_t flags = dword(npc+0x31);
            if (weapon.weapon_modifier) category = 11;
            /* C+e8bb branches around the resistance helper for item 74.
               C+c80c returns a boolean. The comparisons with 20 are
               unreachable even on a natural 20. Both golems get a reroll. */
            if (id==ROD_OF_SMITING) {
                if (type==23 || type==31) {
                    m->dice=2; m->sides=8; m->per_die=6; m->strength=0;
                    m->raw=outcome.damage=campaign_damage_roll(campaign,2,8,6,0,&m->rolls);
                }
            } else if ((category == 9 && (flags & 0x8000)) || (category == 10 && (flags & 0x4000))
                || (category == 11 && (flags & 0x20000))) {
                m->resisted=true;
                outcome.weapon_resisted = item && outcome.damage>1 && (id<HAND_CHILL || id>HAND_LICH);
                outcome.damage = 1;
            }
        }
        /* C+268c4 spends these on attempt. C+e978 replaces the
           absorption pool only on a successful Vampiric Touch. */
        if (outcome.item==HAND_VAMPIRIC && outcome.damage) {
            member->drain_hp=(unsigned)outcome.damage;
            member->drain_until=member->magic_until[hand];
        }
        if (single_use(outcome.item)) {
            campaign_set_item(member,HAND_RIGHT+hand,-1,false);
            member->magic_until[hand]=0;
        }
        return outcome;
    }
    return outcome;
}

static int enemy_target(const Campaign *party,const GameData *game,const CampaignMember *member,const uint8_t *npc,CombatMath *m) {
    /* Blur subtracts two from ordinary enemy rolls at C+0xca0d. */
    m->thac=npc[0x22];
    m->ac=campaign_current_ac(party,game,member);
    m->blur=member->blur_until ? 2 : 0;
    return m->thac-m->ac+m->blur;
}

int campaign_enemy_hit_target(const GameData *game,const CampaignMember *member,const uint8_t *npc) {
    CombatMath scratch;
    return enemy_target(NULL,game,member,npc,&scratch);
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

static void drain_level(Campaign *campaign, const GameData *game, CampaignMember *pc);

int campaign_strike_at(Campaign *campaign, const GameData *game, int type, bool indoor, unsigned sector) {
    int reflected;
    return campaign_strike_effects(campaign,game,type,indoor,sector,false,&reflected);
}

static bool failed_status(Campaign *campaign, const GameData *game, const CampaignMember *pc,
                          CombatMath *m,unsigned i) {
    m->saves[i]=campaign_roll(campaign,1,20,0,0);
    m->thresholds[i]=campaign_save_target(game,pc,SAVE_STATUS);
    return m->saves[i]<m->thresholds[i];
}

bool campaign_hidden_from(const CampaignMember *member,const uint8_t *npc) {
    return member->divine.hidden_until && npc && (npc[0x3a]&0x20) && npc[0x1d]<=4;
}

int campaign_strike_effects(Campaign *campaign, const GameData *game, int type, bool indoor,
                            unsigned sector, bool slowed, int *reflected) {
    CombatMath unused;
    return campaign_strike_observed(campaign,game,type,indoor,sector,slowed,reflected,&unused);
}

int campaign_strike_observed(Campaign *campaign,const GameData *game,int type,bool indoor,
                             unsigned sector,bool slowed,int *reflected,CombatMath *m) {
    *m=(CombatMath){.member=-1};
    *reflected = 0;
    const uint8_t *npc = campaign_npc(game, (unsigned)type);
    if (!npc || !campaign_party_alive(campaign) || campaign_invisible(campaign)) return 0;
    int member;
    if (campaign_size(campaign) == CAMPAIGN_FOUNDERS) {
        /* Retain the accepted two-hero random stream. */
        member = campaign->party[0].hp > 0 && campaign->party[1].hp > 0
            ? campaign_roll(campaign,1,2,0,0)-1 : campaign->party[0].hp <= 0;
    } else member = campaign_target(campaign,indoor,sector);
    if (member < 0) return 0;
    /* C+d4e8, d717. Concealment only excludes lesser undead. */
    if (campaign_hidden_from(campaign->party+member,npc)) {
        int first=member;
        member=-1;
        for (int i=1;i<(indoor ? 2 : 4);++i) {
            unsigned next=indoor ? first^1 : (first+4-i)&3;
            if (next<campaign_size(campaign) && campaign->party[next].hp>0
                && !campaign_hidden_from(campaign->party+next,npc)) { member=(int)next; break; }
        }
        if (member<0) return 0;
    }
    CampaignMember *pc = &campaign->party[member];
    int roll = campaign_roll(campaign, 1, 20, 0, 0);
    m->member=member; m->roll=roll;
    /* C+c9b6..ca2b tests the natural extremes first. A normal
       attack spends a skin even when it would miss. Keep the remaining
       skins active instead of clearing the entire flag at C+8748. */
    if (pc->stoneskin && roll!=1 && roll!=20) {
        m->blocked=true;
        --pc->stoneskin;
        return 0;
    }
    m->slow=slowed ? 4 : 0;
    m->target=enemy_target(campaign,game,pc,npc,m)+m->slow;
    if (!physical_hit(roll,m->target)) return 0;
    m->hit=true;
    m->dice=npc[0x1e]; m->sides=npc[0x1f]; m->per_die=npc[0x20];
    int damage = campaign_damage_roll(campaign, npc[0x1e], npc[0x1f], npc[0x20], 0,&m->rolls);
    m->raw=damage;
    /* CODE.2 d78b..d9bb, attack flags in the original creature record. */
    bool reflect=pc->negative_plane && ((npc[0x3a]&0x20) || (npc[0x3a]&6));
    if (!reflect && (npc[0x3a]&2) && failed_status(campaign,game,pc,m,0)) drain_level(campaign,game,pc);
    /* +d7e8..d8a5. Resolve before paralysis and disease. Do not wrap
       an unsigned attribute below zero on pathological repeated hits. */
    if (!reflect && (npc[0x3a]&4) && failed_status(campaign,game,pc,m,4)) {
        if (campaign_strength(pc)) ++pc->strength_loss;
        pc->strength_recovery=campaign->combat_tick+10800u*campaign_roll(campaign,2,4,0,0);
    }
    if ((npc[0x39]&32) && !(type == 17 && pc->race == 5)
        && pc->inventory[HAND_RIGHT] != HAND_LICH && pc->inventory[HAND_LEFT] != HAND_LICH
        && pc->inventory[ACCESSORY_LEFT] != 69 && pc->inventory[ACCESSORY_RIGHT] != 69
        && failed_status(campaign,game,pc,m,1)) pc->conditions |= PARALYZED;
    if ((npc[0x39]&1) && failed_status(campaign,game,pc,m,2)) pc->conditions |= POISONED;
    if ((npc[0x3a]&16) && pc->classes[0] != 1 && failed_status(campaign,game,pc,m,3)) pc->conditions |= DISEASED;
    int dealt=campaign_hurt_member(pc,damage);
    m->absorbed=damage-dealt;
    /* C+d9bb reflects after contact saves and the incoming wound. */
    if (reflect) {
        pc->negative_plane=false;
        *reflected=campaign_roll(campaign,2,6,0,0);
    }
    return dealt;
}

int campaign_hurt_member(CampaignMember *member, int damage) {
    if (damage <= 0) return 0;
    /* C+0xcd69 uses the damage to wear out Armor independently of HP. */
    member->spell_armor = (unsigned)damage < member->spell_armor ? member->spell_armor-(unsigned)damage : 0;
    /* C+cd98 subtracts temporary HP after Armor wear. */
    unsigned absorbed=member->divine.aid_hp<(unsigned)damage ? member->divine.aid_hp : (unsigned)damage;
    member->divine.aid_hp-=absorbed;
    damage-=(int)absorbed;
    absorbed=member->drain_hp<(unsigned)damage ? member->drain_hp : (unsigned)damage;
    member->drain_hp-=absorbed;
    if (!member->drain_hp) member->drain_until=0;
    damage-=(int)absorbed;
    member->hp = damage >= member->hp ? 0 : member->hp-damage;
    if (!member->hp) {
        member->conditions = 0;
        member->slow_poison_until = member->haste_until = 0;
        member->shield_until=member->scales_until=member->stoneskin=0;
        member->negative_plane = false;
        expire_magic(member,UINT64_MAX);
        member->divine=(DivineState){0};
    }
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
    /* C+0x5c1f bypasses the cleric Wisdom adjustment for class 1. */
    if (book == SPELL_PRIEST && member->classes[0] == 1) {
        unsigned level = member->levels[0];
        return level && level <= 20 ? game->original.paladin_slots[level-1][tier] : 0;
    }
    unsigned level = class_level(member, book == SPELL_MAGE ? 4 : 3);
    if (!level || level > sizeof(game->original.mage_slots)/sizeof(game->original.mage_slots[0])) return 0;
    if (book == SPELL_MAGE) {
        unsigned value = member->attributes[INTELLIGENCE];
        if (value < sizeof(game->original.intelligence_tiers) && game->original.intelligence_tiers[value] && tier >= game->original.intelligence_tiers[value]) return 0;
        /* +5d8a uses a Boolean ring check on the planning copy only.
           Removing the ring does not edit the existing book nibbles. */
        unsigned slots=game->original.mage_slots[level-1][tier];
        if (tier==2 && (member->inventory[ACCESSORY_LEFT]==72 || member->inventory[ACCESSORY_RIGHT]==72))
            slots*=2;
        return slots;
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

/* Target checks are shared by the party picker and the commit path. */
bool campaign_spell_target(const CampaignMember *pc, unsigned spell) {
    if (spell == SPELL_RAISE_DEAD)
        return !pc->hp && !pc->drained_fatal && pc->race != 5 && pc->attributes[CONSTITUTION]
            && pc->attributes[CONSTITUTION] < pc->base_attributes[CONSTITUTION]+5;
    if (pc->hp <= 0) return false;
    if (spell == SPELL_CURE_DISEASE) return (pc->conditions & DISEASED) != 0;
    if (spell == SPELL_REMOVE_PARALYSIS) return (pc->conditions & PARALYZED) != 0;
    if (spell == SPELL_NEUTRALIZE_POISON || spell == SPELL_SLOW_POISON) return (pc->conditions & POISONED) != 0;
    return true;
}

/* CODE.2 C+c370..c468 passes these indices to the missile constructor. */
int campaign_missile_kind(unsigned spell) {
    switch (spell) {
    case SPELL_FIREBALL: return 0;
    case SPELL_LIGHTNING: return 1;
    case SPELL_ICE_KNIFE: return 2;
    case SPELL_CONE_COLD: return 3;
    case SPELL_FLAME_ARROW: return 4;
    case SPELL_MAGIC_MISSILE: return 6;
    default: return -1;
    }
}

bool campaign_control_spell(unsigned spell) {
    return spell==SPELL_SLOW || spell==SPELL_HOLD_PERSON || spell==SPELL_HOLD_UNDEAD
        || spell==SPELL_HOLD_MONSTER || spell==SPELL_PRIEST_HOLD;
}

bool campaign_aimed_spell(unsigned spell) {
    if (campaign_control_spell(spell) || spell==SPELL_ICE_STORM) return true;
    return campaign_missile_kind(spell)>=0 || spell==SPELL_FLAME_STRIKE
        || spell==SPELL_SCORCHER || spell==SPELL_FREEZING_SPHERE || spell==SPELL_BURNING_HANDS;
}

#include "exploration_magic.h"
#include "divine.h"

bool campaign_spell_supported(unsigned spell) {
    if (campaign_class_power(spell) || campaign_self_spell(spell) || spell==SPELL_BLESS
        || spell==SPELL_HIDE_UNDEAD || spell==SPELL_AID) return true;
    return spell == SPELL_SLOW_POISON || spell == SPELL_NEUTRALIZE_POISON || spell == SPELL_RAISE_DEAD
        || spell == SPELL_CURE_DISEASE || spell == SPELL_REMOVE_PARALYSIS || spell == SPELL_NEGATIVE_PLANE
        || spell == SPELL_SHIELD || spell == SPELL_STONESKIN || spell == SPELL_DRAGON_SCALES
        || spell == SPELL_ARMOR || campaign_aimed_spell(spell) || spell == SPELL_BLUR || spell == SPELL_HASTE
        || spell == SPELL_IMPROVED_IDENTIFY || spell == SPELL_HEAL
        || spell == SPELL_CURE_LIGHT || spell == SPELL_CURE_SERIOUS || spell == SPELL_CURE_CRITICAL;
}

bool campaign_plan_spell(const GameData *game, CampaignMember *member, unsigned spell, int change) {
    if (campaign_class_power(spell) || !campaign_spell_supported(spell) || !campaign_can_act(member) || (change != 1 && change != -1)) return false;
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
    if (!campaign_can_act(member)) return CAST_UNAVAILABLE;
    if (campaign_class_power(spell)) {
        unsigned paladin=member->classes[0]==1 ? member->levels[0] : 0;
        if (spell==SPELL_LAY_HANDS ? !paladin : (paladin ? paladin<4 : !class_level(member,3))) return CAST_UNAVAILABLE;
        if (spell==SPELL_TURN && member->divine.hidden_until) return CAST_UNAVAILABLE;
    } else if (!campaign_spell_slots(game, member, book, index/SPELLS_PER_TIER)) return CAST_UNAVAILABLE;
    unsigned state = member->spellbook[book][index];
    if ((state & 15) == 15) return CAST_UNAVAILABLE;
    if (!(state >> 4)) return CAST_UNPREPARED;
    if (campaign->spell_ready > campaign->combat_tick) return CAST_RECOVERING;
    return CAST_OK;
}

static int cure_wounds(Campaign *campaign, unsigned caster, CampaignMember *member, unsigned spell) {
    /* Ordinary cure paths at C+0xa011, C+0xa082 and C+0xa0e7.
       Even a full-health target consumes the original dice rolls. */
    unsigned dice = spell == SPELL_CURE_SERIOUS ? 2 : spell == SPELL_CURE_CRITICAL ? 3 : 1;
    int bonus = spell == SPELL_CURE_SERIOUS ? 1 : spell == SPELL_CURE_CRITICAL ? 3 : 0;
    int amount = campaign_roll(campaign, dice, 8, 0, bonus);
    /* C+a029, a094, a0fa consume Fortify on the caster, after
       rolling the ordinary dice, even for an uninjured target. */
    if (campaign->party[caster].divine.fortified) {
        amount=dice==1 ? 8 : dice==2 ? 16 : 27;
        campaign->party[caster].divine.fortified=false;
    }
    int lost = member->max_hp-member->hp;
    amount = amount < lost ? amount : lost;
    member->hp += amount;
    return amount;
}

void campaign_missile_impact(Campaign *campaign, const GameData *game, unsigned spell,
                             unsigned level, unsigned target, SpellResult *result) {
    const uint8_t *npc=campaign_npc(game,target);
    int kind=campaign_missile_kind(spell);
    *result=(SpellResult){0};
    if (!npc || kind<0) return;
    /* C+8e50 checks immunity before rolling. Scale the whole roll
       once, never roll independently for each caster level. */
    static const unsigned masks[]={0x21,3,9,9,0x21,1,1};
    const uint8_t *dice=game->original.missile_dice[kind];
    result->immune=(npc[0x32]&masks[kind])!=0;
    if (!result->immune) {
        result->dice=dice[0]; result->sides=dice[1]; result->per_die=dice[2];
        result->rolled=campaign_damage_roll(campaign,dice[0],dice[1],dice[2],0,&result->rolls);
        result->multiplier=dice[3] ? level : 1;
        result->amount=result->rolled*result->multiplier;
    }
}

static CampaignCast cast_effect(Campaign *campaign, const GameData *game, unsigned caster,
                                unsigned spell, int target, SpellResult *result) {
    if (campaign_self_spell(spell)) {
        if (target!=(int)caster) return CAST_INVALID_TARGET;
        if (campaign_spell_item(spell)>=0) {
            if (!equip_magic(campaign,caster,spell,result)) return CAST_INVALID_TARGET;
        } else if (spell==SPELL_DRAW_STR || spell==SPELL_DRAW_DEX) {
            if (!draw_ability(campaign,caster,spell,result)) return CAST_INVALID_TARGET;
        } else if (spell==SPELL_DEATH) {
            campaign_reveal(campaign);
            campaign->party[caster].divine.hidden_until=0;
            result->amount=campaign_roll(campaign,4,20,0,0);
        } else if (exploration_spell(spell)) {
            exploration_cast(campaign,caster,spell);
        } else divine_self(campaign,caster,spell,result);
    } else if (campaign_aimed_spell(spell)) {
        const uint8_t *npc = target >= 0 ? campaign_npc(game, (unsigned)target) : NULL;
        if (!npc || (target >= 0x22 && target != 0x50)) return CAST_INVALID_TARGET;
        campaign_reveal(campaign);
        campaign->party[caster].divine.hidden_until=0;
        int kind=campaign_missile_kind(spell);
        int level=(int)effect_level(&campaign->party[caster],4);
        if (campaign_control_spell(spell)) {
            /* C+c123..c349. Hold uses the actor's 16-bit wait counter.
               Immunity prevents the only random roll (Hold Undead). */
            unsigned mask=spell==SPELL_SLOW ? 0x100 : spell==SPELL_HOLD_UNDEAD ? 0x102
                : spell==SPELL_HOLD_MONSTER ? 0x110 : 0x108;
            result->immune=(word(npc+0x31)&mask)!=0;
            if (!result->immune && spell!=SPELL_SLOW) {
                unsigned units=spell==SPELL_PRIEST_HOLD ? prayer_level(&campaign->party[caster]) : (unsigned)level;
                if (spell==SPELL_HOLD_UNDEAD) units+=campaign_roll(campaign,1,4,0,0);
                if (spell==SPELL_HOLD_PERSON || spell==SPELL_PRIEST_HOLD) units*=2;
                result->hold_updates=units*1080;
            }
        } else if (kind>=0) {
            campaign_missile_impact(campaign,game,spell,level,target,result);
        } else {
            /* C+b990, b9e6, ba60 and b410 roll before the immunity test. */
            unsigned mask=(spell==SPELL_FREEZING_SPHERE || spell==SPELL_ICE_STORM) ? 9 : 0x21;
            result->dice=spell==SPELL_BURNING_HANDS ? 1 : spell==SPELL_FLAME_STRIKE ? 6 : 3;
            result->sides=spell==SPELL_BURNING_HANDS ? 3 : spell==SPELL_ICE_STORM ? 10 :
                          spell==SPELL_FLAME_STRIKE ? 8 : 6;
            result->bonus=spell==SPELL_BURNING_HANDS ? 2*level : 0;
            result->multiplier=1;
            int roll=result->rolled=campaign_damage_roll(campaign,result->dice,result->sides,0,result->bonus,&result->rolls);
            if (spell!=SPELL_FLAME_STRIKE) result->area_roll=roll;
            result->immune=(npc[0x32]&mask)!=0;
            result->amount=result->immune ? 0 : roll;
        }
    } else {
        if (target < 0 || (unsigned)target >= campaign_size(campaign) || !campaign_spell_target(&campaign->party[target],spell))
            return CAST_INVALID_TARGET;
        CampaignMember *member = &campaign->party[target];
        if (spell==SPELL_BLESS || spell==SPELL_HIDE_UNDEAD || spell==SPELL_AID || spell==SPELL_LAY_HANDS) {
            divine_member(campaign,caster,member,spell,result);
        } else if (spell == SPELL_IMPROVED_IDENTIFY) {
            /* C+bef8 calls f238 for the caster's 21 top-level slots.
               Leave other members, cursor, contents and empty slots alone. */
            if ((unsigned)target != caster) return CAST_INVALID_TARGET;
            for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i) {
                if (member->inventory[i] < 0 || (member->identified & (1u << i))) continue;
                member->identified |= 1u << i;
                ++result->amount;
            }
        } else if (spell == SPELL_RAISE_DEAD) {
            --member->attributes[CONSTITUTION];
            result->amount = member->hp = 1;
        } else if (spell == SPELL_SLOW_POISON) {
            member->slow_poison_until = campaign->combat_tick + prayer_level(&campaign->party[caster])*1080;
        } else if (spell == SPELL_NEGATIVE_PLANE) {
            member->negative_plane = true;
        } else if (spell == SPELL_CURE_DISEASE) {
            member->conditions &= ~DISEASED;
        } else if (spell == SPELL_REMOVE_PARALYSIS) {
            member->conditions &= ~PARALYZED;
        } else if (spell == SPELL_NEUTRALIZE_POISON) {
            member->conditions &= ~POISONED;
            member->slow_poison_until = 0;
        } else if (spell == SPELL_HEAL) {
            /* C+a14d masks the condition word independently of Armor and Blur. */
            member->conditions = 0;
            member->slow_poison_until = 0;
            result->amount = member->max_hp-member->hp;
            member->hp = member->max_hp;
        } else if (spell == SPELL_ARMOR) {
            unsigned level = class_level(member, 4);
            member->spell_armor = 8+(level ? level : 1);
            result->amount = (int)member->spell_armor;
        } else if (spell==SPELL_SHIELD) {
            member->shield_until=campaign->combat_tick+effect_level(&campaign->party[caster],4)*5*1080;
        } else if (spell==SPELL_DRAGON_SCALES) {
            member->scales_until=campaign->combat_tick+effect_level(&campaign->party[caster],4)*10*10800;
        } else if (spell==SPELL_STONESKIN) {
            /* C+a49a. One d4 plus half the caster's mage level. */
            member->stoneskin=campaign_roll(campaign,1,4,0,effect_level(&campaign->party[caster],4)/2);
            result->amount=(int)member->stoneskin;
        } else if (spell == SPELL_HASTE) {
            /* C+bd04 passes flag 0x10 and (mage level + 3) * 1080 to C+a254. */
            result->amount=(int)(effect_level(&campaign->party[caster],4)+3)*1080;
            member->haste_until=campaign->combat_tick+result->amount;
        } else if (spell == SPELL_BLUR) {
            unsigned duration = (effect_level(&campaign->party[caster], 4)+3)*1080;
            member->blur_until = campaign->combat_tick+duration;
            result->amount = (int)duration;
        } else {
            result->amount = cure_wounds(campaign,caster,member,spell);
        }
    }
    campaign->spell_ready = campaign->combat_tick+64;
    return CAST_OK;
}

CampaignCast campaign_cast_spell(Campaign *campaign, const GameData *game, unsigned caster,
                                 unsigned spell, int target, SpellResult *result) {
    *result = (SpellResult){0};
    CampaignCast status = campaign_spell_status(game,campaign,caster,spell);
    if (status != CAST_OK) return status;
    status=cast_effect(campaign,game,caster,spell,target,result);
    /* C+c6a8 returns -2. C+23758 skips copy consumption. */
    if (status==CAST_OK && spell!=SPELL_TURN)
        campaign->party[caster].spellbook[spell/SPELLS_PER_BOOK][spell%SPELLS_PER_BOOK] -= 0x10;
    return status;
}

CampaignCast campaign_scroll_status(const GameData *game, const Campaign *party, unsigned caster,
                                    unsigned slot, unsigned spell) {
    if (caster>=campaign_size(party) || (slot!=HAND_LEFT && slot!=HAND_RIGHT)
        || !campaign_spell_supported(spell)) return CAST_UNAVAILABLE;
    const CampaignMember *pc=&party->party[caster];
    int item=pc->inventory[slot];
    if (!campaign_can_act(pc) || campaign_scroll_spell(game,item)!=(int)spell
        /* C+242d8 and C+24388 also accept a level ten thief. */
        || (!class_level(pc,campaign_mage_scroll(item) ? 4 : 3) && class_level(pc,5)<10)
        || pc->hand_ready[slot-HAND_RIGHT]>party->combat_tick) return CAST_UNAVAILABLE;
    return party->spell_ready>party->combat_tick ? CAST_RECOVERING : CAST_OK;
}

CampaignCast campaign_cast_scroll(Campaign *party, const GameData *game, unsigned caster, unsigned slot,
                                  unsigned spell, int target, SpellResult *result) {
    *result=(SpellResult){0};
    CampaignCast status=campaign_scroll_status(game,party,caster,slot,spell);
    if (status!=CAST_OK) return status;
    /* C+25acc frees the hand before invoking the spell. A failed target
       must preserve the scroll, its identification bit and the pack. */
    Campaign draft=*party;
    campaign_set_item(&draft.party[caster],slot,-1,false);
    status=cast_effect(&draft,game,caster,spell,target,result);
    if (status==CAST_OK && !result->amount &&
        (spell==SPELL_CURE_LIGHT || spell==SPELL_CURE_SERIOUS || spell==SPELL_CURE_CRITICAL
         || spell==SPELL_IMPROVED_IDENTIFY || (spell==SPELL_HEAL && !party->party[target].conditions)))
        return CAST_INVALID_TARGET;
    if (status==CAST_OK) *party=draft;
    return status;
}

enum { DAILY_RECOVERY = 3 };

unsigned campaign_recovery_days(const Campaign *campaign) {
    unsigned days = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        const CampaignMember *pc = &campaign->party[i];
        if (pc->hp <= 0 || pc->hp >= pc->max_hp) continue;
        unsigned needed = 1u + (unsigned)(pc->max_hp-pc->hp-1)/DAILY_RECOVERY;
        if (needed > days) days = needed;
    }
    return days;
}

static unsigned preparation_time(const Campaign *campaign, bool include_prayers) {
    unsigned minutes = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        const CampaignMember *member = &campaign->party[i];
        if (member->hp <= 0) continue;
        unsigned mage_minutes = 0;
        for (unsigned spell = 0; spell < SPELLS_PER_BOOK; ++spell) {
            unsigned mage = member->spellbook[SPELL_MAGE][spell];
            unsigned priest = member->spellbook[SPELL_PRIEST][spell];
            /* The priest's strict >720 gate is visited in ten-minute batches. */
            if (include_prayers && (priest & 15) != 15 && (priest & 15) > (priest >> 4) && minutes < 730) minutes = 730;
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

unsigned campaign_spell_rest_minutes(const Campaign *campaign) {
    return preparation_time(campaign,true);
}

/* C+44d0 and 4bb7. Spend one ready copy per cast in party order,
   preserving the low (planned) nibble. A priest with no pending prayer
   starts a new four-hour timer on first use. */
void campaign_camp_begin(Campaign *c, CampRest *r) {
    *r=(CampRest){.active=true,.mage_end=preparation_time(c,false)};
    for (unsigned i=0;i<campaign_size(c);++i) {
        CampaignMember *p=c->party+i;
        p->conditions &= ~PARALYZED;
        if (p->hp<=0 || !class_level(p,3)) continue;
        for (unsigned j=0;j<SPELLS_PER_BOOK;++j) {
            unsigned state=p->spellbook[SPELL_PRIEST][j];
            if ((state&15)!=15 && (state&15)>(state>>4)) r->prayer[i]=720;
        }
    }
}

void campaign_camp_step(Campaign *c, CampRest *r) {
    static const unsigned spells[]={SPELL_CURE_LIGHT,SPELL_CURE_SERIOUS,SPELL_CURE_CRITICAL};
    r->elapsed+=10;
    bool praying=false;
    for (unsigned i=0;i<campaign_size(c);++i) {
        CampaignMember *caster=c->party+i;
        if (caster->hp<=0) continue;
        uint8_t *book=caster->spellbook[SPELL_PRIEST];
        for (unsigned j=0;class_level(caster,3) && j<sizeof(spells)/sizeof(*spells);++j) {
            unsigned spell=spells[j];
            uint8_t *state=book+spell%SPELLS_PER_BOOK;
            if ((*state&15)==15) continue;
            for (unsigned m=0;m<campaign_size(c) && (*state>>4);++m) {
                CampaignMember *p=c->party+m;
                while (p->hp>0 && p->hp<p->max_hp && (*state>>4)) {
                    cure_wounds(c,i,p,spell);
                    *state-=16;
                    ++r->casts;
                    if (!r->prayer[i]) r->prayer[i]=r->elapsed+240;
                }
            }
        }
        if (r->elapsed>=480 && r->prayer[i] && r->elapsed>r->prayer[i]) {
            for (unsigned j=0;j<SPELLS_PER_BOOK;++j)
                if ((book[j]&15)!=15) book[j]=(uint8_t)((book[j]&15)*17);
            r->prayer[i]=0;
        }
        praying |= r->prayer[i]!=0;
        if (r->elapsed%CAMPAIGN_DAY_MINUTES==0 && caster->hp<caster->max_hp) {
            caster->hp+=DAILY_RECOVERY;
            if (caster->hp>caster->max_hp) caster->hp=caster->max_hp;
        }
    }
    r->active=praying || r->elapsed<r->mage_end || campaign_recovery_days(c)>0;
}

static unsigned restore_spells(Campaign *campaign, unsigned minutes, bool gated, bool automated) {
    /* C+468f clears paralysis before testing whether time must pass. */
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        campaign->party[i].conditions &= ~PARALYZED;
    unsigned restored = 0;
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        CampaignMember *member = &campaign->party[i];
        if (member->hp <= 0) continue;
        /* CODE.2 C+4c94..4cfb. Each complete day of this rest heals the
           living party together. Interrupted short rests do not accumulate. */
        unsigned healing = automated ? 0 : (minutes/CAMPAIGN_DAY_MINUTES)*DAILY_RECOVERY;
        if (member->hp < member->max_hp) {
            unsigned missing = (unsigned)(member->max_hp-member->hp);
            member->hp += (int)(healing < missing ? healing : missing);
        }
        /* The first prepared copy clears the initial eight-hour timer. */
        bool first=gated && minutes>=480;
        unsigned mage_minutes = !gated ? minutes : first ? minutes-480 : 0;
        for (unsigned book = 0; book < SPELL_BOOKS; ++book) {
            if (automated && book==SPELL_PRIEST) continue;
            for (unsigned index = 0; index < SPELLS_PER_BOOK; ++index) {
                uint8_t *state = &member->spellbook[book][index];
                unsigned planned = *state & 15, ready = *state >> 4;
                if (planned == 15) continue;
                if (ready > planned) ready = planned;
                unsigned missing = planned-ready;
                unsigned cost = 10*(index/SPELLS_PER_TIER+1);
                if (book==SPELL_MAGE && missing && first) {
                    mage_minutes+=cost;
                    first=false;
                }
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

unsigned campaign_rest_spells(Campaign *campaign, unsigned minutes) {
    return restore_spells(campaign,minutes,false,false);
}

unsigned campaign_end_rest(Campaign *campaign, unsigned minutes, bool automated) {
    return restore_spells(campaign,minutes,true,automated);
}

/* CODE.1 D+0x988, indexed there by class combination then race. The first
   four entries are head, body, right hand and left hand. */
/* The original keeps selection order for HP rolls, saves and tied
   levels. C+5d90 selects a shared equipment row for each permutation. */
static const struct {
    uint8_t classes[PARTY_CLASSES];
    CreationClass kit;
} profiles[CREATION_CLASSES] = {
    [CREATE_FIGHTER] = {{0,255,255}, CREATE_FIGHTER},
    [CREATE_CLERIC] = {{3,255,255}, CREATE_CLERIC},
    [CREATE_MAGE] = {{4,255,255}, CREATE_MAGE},
    [CREATE_FIGHTER_CLERIC] = {{0,3,255}, CREATE_FIGHTER_CLERIC},
    [CREATE_FIGHTER_MAGE] = {{0,4,255}, CREATE_FIGHTER_MAGE},
    [CREATE_PALADIN] = {{1,255,255}, CREATE_PALADIN},
    [CREATE_RANGER] = {{2,255,255}, CREATE_RANGER},
    [CREATE_THIEF] = {{5,255,255}, CREATE_THIEF},
    [CREATE_FIGHTER_THIEF] = {{0,5,255}, CREATE_FIGHTER_THIEF},
    [CREATE_CLERIC_THIEF] = {{3,5,255}, CREATE_CLERIC_THIEF},
    [CREATE_RANGER_CLERIC] = {{2,3,255}, CREATE_RANGER_CLERIC},
    [CREATE_CLERIC_MAGE] = {{3,4,255}, CREATE_CLERIC_MAGE},
    [CREATE_MAGE_THIEF] = {{4,5,255}, CREATE_MAGE_THIEF},
    [CREATE_FIGHTER_MAGE_THIEF] = {{0,4,5}, CREATE_FIGHTER_MAGE_THIEF},
    [CREATE_FIGHTER_MAGE_CLERIC] = {{0,4,3}, CREATE_FIGHTER_MAGE_CLERIC},
    [CREATE_CLERIC_FIGHTER] = {{3,0,255}, CREATE_FIGHTER_CLERIC},
    [CREATE_MAGE_FIGHTER] = {{4,0,255}, CREATE_FIGHTER_MAGE},
    [CREATE_THIEF_FIGHTER] = {{5,0,255}, CREATE_FIGHTER_THIEF},
    [CREATE_THIEF_CLERIC] = {{5,3,255}, CREATE_CLERIC_THIEF},
    [CREATE_CLERIC_RANGER] = {{3,2,255}, CREATE_RANGER_CLERIC},
    [CREATE_MAGE_CLERIC] = {{4,3,255}, CREATE_CLERIC_MAGE},
    [CREATE_THIEF_MAGE] = {{5,4,255}, CREATE_MAGE_THIEF},
    [CREATE_FIGHTER_THIEF_MAGE] = {{0,5,4}, CREATE_FIGHTER_MAGE_THIEF},
    [CREATE_MAGE_FIGHTER_THIEF] = {{4,0,5}, CREATE_FIGHTER_MAGE_THIEF},
    [CREATE_MAGE_THIEF_FIGHTER] = {{4,5,0}, CREATE_FIGHTER_MAGE_THIEF},
    [CREATE_THIEF_FIGHTER_MAGE] = {{5,0,4}, CREATE_FIGHTER_MAGE_THIEF},
    [CREATE_THIEF_MAGE_FIGHTER] = {{5,4,0}, CREATE_FIGHTER_MAGE_THIEF},
    [CREATE_FIGHTER_CLERIC_MAGE] = {{0,3,4}, CREATE_FIGHTER_MAGE_CLERIC},
    [CREATE_MAGE_FIGHTER_CLERIC] = {{4,0,3}, CREATE_FIGHTER_MAGE_CLERIC},
    [CREATE_MAGE_CLERIC_FIGHTER] = {{4,3,0}, CREATE_FIGHTER_MAGE_CLERIC},
    [CREATE_CLERIC_FIGHTER_MAGE] = {{3,0,4}, CREATE_FIGHTER_MAGE_CLERIC},
    [CREATE_CLERIC_MAGE_FIGHTER] = {{3,4,0}, CREATE_FIGHTER_MAGE_CLERIC},
    [CREATE_THIEF_FIGHTER_CLERIC] = {{5,0,3}, CREATE_FIGHTER_MAGE_THIEF},
};

const uint8_t *campaign_creation_slots(CreationClass profession) {
    return (unsigned)profession < CREATION_CLASSES ? profiles[profession].classes : NULL;
}

/* CODE.1 C+28e4. Good alignments occupy alternating cards. */
bool campaign_creation_alignment(CreationClass profession, unsigned alignment) {
    const uint8_t *ids = campaign_creation_slots(profession);
    if (!ids || alignment >= CREATION_ALIGNMENTS) return false;
    if (ids[0] == 1) return alignment == 0;
    for (unsigned i = 0; i < PARTY_CLASSES; ++i) {
        if (ids[i] == 5 && alignment == 0) return false;
        if (ids[i] == 2 && alignment % 2) return false;
    }
    return true;
}

static const OriginalStartingKit *starting_kit(const GameData *game, unsigned race, CreationClass profession) {
    if ((unsigned)profession >= CREATION_CLASSES || race >= CREATION_RACES) return NULL;
    /* C+244e offers Cleric only after Thief then Fighter for half-elves.
       This unusual route uses the Fighter/Mage/Thief kit. */
    if (profession == CREATE_THIEF_FIGHTER_CLERIC && race != 1) return NULL;
    profession = profiles[profession].kit;
    /* D+6fc forbids this combination for half-elves despite a spare
       equipment row at D+988. Only gnomes can select it. */
    if (profession == CREATE_CLERIC_THIEF && race != 3) return NULL;
    for (unsigned i = 0; i < game->original.starting_kit_count; ++i)
        if (game->original.starting_kits[i].race == race && game->original.starting_kits[i].profession == profession) return &game->original.starting_kits[i];
    return NULL;
}

bool campaign_creation_class(const GameData *game, unsigned race, CreationClass profession) {
    return starting_kit(game, race, profession) != NULL;
}

bool campaign_founder_valid(const GameData *game, const CampaignMember *member) {
    for (unsigned k = 0; k < CREATION_CLASSES; ++k)
        if (!memcmp(member->classes, profiles[k].classes, sizeof(member->classes)))
            return campaign_creation_class(game, member->race, (CreationClass)k)
                && campaign_creation_alignment((CreationClass)k, member->alignment);
    return false;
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

/* C+350f retains exceptional Strength for a Ranger in either slot. */
static bool exceptional_candidate(const CampaignMember *pc) {
    return pc->classes[0] == 1 || has_class(pc, 2) || has_class(pc, 0);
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
    if (member->attributes[STRENGTH] != 18 || !exceptional_candidate(member)) member->exceptional_strength = 0;
    else if (!member->exceptional_strength) member->exceptional_strength = 1;
    else if (member->exceptional_strength > 100) member->exceptional_strength = 100;
    member->base_exceptional_strength = member->exceptional_strength;
    /* C+36ac selects the warrior row even for Cleric/Ranger. */
    unsigned hp_class = member->classes[1] == 2 ? 2 : member->classes[0];
    int con = creation_constitution(game, hp_class, member->attributes[CONSTITUTION]);
    int hp_bonus = (con > 0 ? con : 0)*(int)highest;
    int min_hp = (int)lowest+hp_bonus, max_hp = dice_max/(int)classes+hp_bonus;
    if (member->max_hp < min_hp) member->max_hp = min_hp;
    if (member->max_hp > max_hp) member->max_hp = max_hp;
    member->hp = member->max_hp;
}

/* C+0x3de4 and C+0x3ea4 share the prayer list. The latter compares
   level minus one to three. Never recharge spent healing on level-up. */
static void refresh_prayers(const GameData *game, CampaignMember *member, unsigned step_level) {
    CampaignMember capacity = *member;
    for (unsigned slot = 0; slot < PARTY_CLASSES; ++slot)
        if (capacity.classes[slot] == 3) capacity.levels[slot] = (uint8_t)step_level;
    if (member->classes[0] == 1) {
        if (member->spellbook[SPELL_PRIEST][7] == 0xff) member->spellbook[SPELL_PRIEST][7] = 0x11;
        member->spellbook[SPELL_PRIEST][8] = step_level >= 4 ? 0x11 : 0xff;
    } else member->spellbook[SPELL_PRIEST][8] = 0x11;
    for (unsigned tier = 0; tier < SPELL_TIERS; ++tier) {
        unsigned slots = campaign_spell_slots(game, &capacity, SPELL_PRIEST, tier);
        for (unsigned i = 0; i < game->original.book_entries[SPELL_PRIEST][tier]; ++i) {
            uint8_t *spell = &member->spellbook[SPELL_PRIEST][tier*SPELLS_PER_TIER+i];
            if (!slots) *spell = 0xff;
            else if ((*spell & 15) == 15) *spell = 0;
        }
    }
}

/* C+d1e0. Keep the final class record readable for the legacy save validator.
   A lethal level drain is distinct from an ordinary death for Raise Dead. */
static void drain_level(Campaign *campaign, const GameData *game, CampaignMember *pc) {
    /* C+d20a and C+d249 draw once, even with a unique highest level.
       The three-class branch keeps that draw if two classes tie. */
    unsigned count=pc->levels[2] ? 3 : pc->levels[1] ? 2 : 1;
    unsigned slot=count==1 ? 0 : (unsigned)campaign_roll(campaign,1,count,0,0)-1;
    for (unsigned i=0;i<count;++i) {
        bool highest=true;
        for (unsigned j=0;j<count;++j) if (j!=i && pc->levels[j]>=pc->levels[i]) highest=false;
        if (highest) slot=i;
    }
    unsigned level = pc->levels[slot], cls = pc->classes[slot];
    if (level <= 1) {
        pc->drained_fatal = true;
        campaign_hurt_member(pc,pc->hp+(int)pc->divine.aid_hp+(int)pc->drain_hp);
        return;
    }
    --pc->levels[slot];
    const uint16_t *xp = game->original.xp_thresholds[cls];
    pc->experience[slot] = (xp[level-2]+xp[level-1])*500u;
    /* C+d0b0 rolls against the class die, then clamps maximum HP
       to the C+cf88 ceiling. Current HP is only clipped to that maximum. */
    unsigned con=pc->attributes[CONSTITUTION];
    int ceiling=0;
    for (unsigned i=0;i<count;++i) {
        unsigned id=pc->classes[i];
        int mod=game->original.drain_constitution[19*(id/3)+con];
        for (unsigned n=1;n<=pc->levels[i];++n)
            ceiling+=mod+(n<10 ? game->original.drain_dice[id] : 3);
    }
    ceiling/=(int)count;
    int roll=campaign_roll(campaign,1,game->original.drain_dice[cls],0,0);
    int fixed=cls<3 ? 3 : cls==4 ? 1 : 2;
    int loss=(level<(cls<=3 ? 10u : 11u) ? roll : fixed)+game->original.drain_constitution[19*(cls/3)+con];
    if (loss<1) loss=1;
    pc->max_hp-=loss;
    if (pc->max_hp>ceiling) pc->max_hp=ceiling;
    if (pc->max_hp<1) pc->max_hp=1;
    if (pc->hp>pc->max_hp) pc->hp=pc->max_hp;
    if (cls==3 || cls==1) refresh_prayers(game,pc,level-1);
}

bool campaign_template(const GameData *game, unsigned id, CampaignMember *out) {
    CampaignMember pc = {0};
    if (!game || !out || id >= PARTY_TEMPLATES || !import_record(game,game->original.roster[id],&pc)
        || !pc.name[0] || pc.portrait_offset < 0) return false;
    /* C+0x148f0 initializes the assigned copy. The template is immutable. */
    pc.identified = 0;
    for (unsigned i = 0; i < PARTY_CLASSES; ++i) {
        if (pc.classes[i] == 3 || pc.classes[i] == 1) refresh_prayers(game,&pc,pc.levels[i]);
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
        if (cls == 1 || has_class(member, 3)) refresh_prayers(game, member, level);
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
    memcpy(next.classes, profiles[profession].classes, sizeof(next.classes));
    if (!campaign_creation_alignment(profession, 0)) next.alignment = 1;
    unsigned classes = 1+(next.classes[1] != 255)+(next.classes[2] != 255);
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
    /* C+33af only draws the random exceptional roll for a first-slot
       Ranger, Paladin or a Fighter in any slot. */
    if (race != 2 && next.attributes[STRENGTH] >= 18 && (next.classes[0] <= 2 || has_class(&next, 0)))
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
    if (profession == CREATE_PALADIN) refresh_prayers(game, &next, next.levels[0]);
    if (has_class(&next, 3)) refresh_prayers(game, &next, class_level(&next, 3));
    *member = next;
    return true;
}

void campaign_creation_adjust(const GameData *game, CampaignMember *member, unsigned stat, int change) {
    if ((change != -1 && change != 1) || stat > ATTRIBUTES) return;
    if (stat == ATTRIBUTES) member->max_hp += change;
    else if (stat == STRENGTH && member->attributes[STRENGTH] == 18 && exceptional_candidate(member)
             && (change > 0 || member->exceptional_strength > 1)) {
        member->exceptional_strength = (unsigned)((int)member->exceptional_strength+change);
    } else member->attributes[stat] = (uint8_t)(member->attributes[stat]+change);
    constrain_creation(game, member);
}

/* Original roster index, independent of the current formation, display
   name, HP and portrait. Only these speakers have verified native scripts. */
bool campaign_supported_companion(unsigned id) {
    return id < PARTY_TEMPLATES;
}

unsigned campaign_decline_flag(unsigned id) {
    /* The original marks even a living dismissed template 2 with 17. */
    return id == 1 ? 28 : id == 9 ? 14 : id == 2 ? 17 : 0;
}

bool campaign_recruit_available(const Campaign *campaign, unsigned id) {
    if (!campaign_supported_companion(id) || (campaign->waiting_mask & (1u<<id))) return false;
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
    expire_magic(outgoing,UINT64_MAX);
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
    outgoing->strength_loss=0;
    outgoing->strength_recovery=0;
    outgoing->divine=(DivineState){0};
    outgoing->identified = outgoing->spell_armor = 0;
    outgoing->shield_until=outgoing->scales_until=outgoing->stoneskin=0;
    outgoing->hand_ready[0] = outgoing->hand_ready[1] = outgoing->blur_until = outgoing->haste_until = 0;
    draft->departed[id] = *outgoing;
    draft->departed_mask |= 1u << id;
    campaign_clear_flag(draft,4+id);
    if (incoming) {
        if (outgoing->hp <= 0) campaign_set_flag(draft,15+id);
        /* CODE.2 +14ab4 dispatch by outgoing template. */
        static const uint8_t return_flag[PARTY_TEMPLATES]={25,28,17,33,0,0,35,0,0,14};
        if (return_flag[id]) campaign_set_flag(draft,return_flag[id]);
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

static void compact_party(Campaign *draft, unsigned slot) {
    unsigned count=campaign_size(draft);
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
}

/* Carry keys, the collection, quest tokens and any bag containing one
   as a unit. The ownership scan has already checked the container graph. */
static bool keep_with_party(const Campaign *c, const GameData *game, int type, ContainerOwners *seen) {
    if (type<0) return false;
    if (ritual_flag(type) || type==53 || type==73 || type==ROD_OF_SMITING || type==92 || (type>=97 && type<=100)
        || (type>=106 && type<=125) || type==137 || type==139 || (type>=144 && type<=163)) return true;
    int group=campaign_container_index(game,type);
    if (group<0 || seen->groups[group]) return false;
    seen->groups[group]=true;
    for (unsigned i=0; i<campaign_container_slots(game,group); ++i)
        if (keep_with_party(c,game,campaign_container_item(c,game,group,i),seen)) return true;
    return false;
}

const char *campaign_tavern(Campaign *party, const GameData *game, unsigned slot, unsigned arrival) {
    ContainerOwners owners;
    if (!party || !game || !party->active || !party->arrived || party->cursor_item
        || !campaign_owners(party,game,&owners)) return "Finish handling items first.";
    unsigned n=campaign_size(party);
    bool send=slot!=PARTY_CAPACITY, invite=arrival!=PARTY_TEMPLATES;
    if ((!send && !invite) || (send && slot>=n) || (invite && (arrival>=PARTY_TEMPLATES
        || send!=(n==PARTY_CAPACITY) || !(party->waiting_mask & (1u<<arrival))
        || !(party->departed_mask & (1u<<arrival)) || campaign_flag(party,4+arrival)
        || campaign_flag(party,15+arrival) || party->departed[arrival].hp<=0)))
        return "That companion is unavailable.";
    Campaign draft=*party;
    if (send) {
        if (!draft.companion[slot]) return "The two founders must stay.";
        unsigned id=draft.companion[slot]-1;
        CampaignMember *pc=&draft.party[slot];
        if (id>=PARTY_TEMPLATES || !campaign_flag(&draft,4+id) || campaign_flag(&draft,15+id)
            || (draft.departed_mask & (1u<<id)) || !campaign_can_act(pc)
            || pc->portrait_offset>=2*PORTRAIT_SEX_STRIDE) return "This companion cannot travel.";
        if (id==2 || id==8) return "This companion has a scripted departure.";
        for (unsigned j=0; j<CAMPAIGN_SLOTS; ++j) {
            int type=pc->inventory[j];
            ContainerOwners seen={0};
            if (!keep_with_party(&draft,game,type,&seen)) continue;
            unsigned to=0;
            while (to<n && (to==slot || !campaign_stow_member(&draft,to,type,pc->identified & (1u<<j)))) ++to;
            if (to==n) return "Free pack space for quest items first.";
            campaign_set_item(pc,j,-1,false);
        }
        draft.departed[id]=*pc;
        draft.departed_mask |= 1u<<id;
        draft.waiting_mask |= 1u<<id;
        campaign_clear_flag(&draft,4+id);
        if (!invite) compact_party(&draft,slot);
    }
    if (invite) {
        if (!send) slot=n;
        draft.party[slot]=draft.departed[arrival];
        draft.companion[slot]=arrival+1;
        draft.departed[arrival]=(CampaignMember){0};
        draft.departed_mask &= ~(1u<<arrival);
        draft.waiting_mask &= ~(1u<<arrival);
        campaign_set_flag(&draft,4+arrival);
    }
    if (!campaign_party_alive(&draft) || !campaign_owners(&draft,game,&owners))
        return "Cannot safely change the party.";
    *party=draft;
    return NULL;
}

/* CODE.2 +2cad4 is a separate exit, not the ordinary maze threshold.
   Stage both inventories together, including when a companion is in front. */
bool campaign_ivlis_portal(Campaign *draft, PartyTransfer *transfer, bool *tatian) {
    *transfer=(PartyTransfer){.slot=PARTY_CAPACITY};
    *tatian=false;
    for (unsigned slot=0;slot<campaign_size(draft);) {
        unsigned ref=draft->companion[slot];
        if (ref!=9 && ref!=5 && !(ref==6 && draft->party[slot].hp>0)) {
            ++slot;
            continue;
        }
        unsigned id=ref-1;
        if ((draft->departed_mask & (1u<<id)) || transfer->count>CAMPAIGN_SLOTS) return false;
        if (ref==5) *tatian=true;
        if (ref==9 && campaign_flag(draft,71) && !(draft->waiting_mask & (1u<<4))) {
            campaign_clear_flag(draft,8);
            campaign_set_flag(draft,19);
        }
        transfer->slot=slot;
        retire(draft,slot,NULL,transfer);
        campaign_set_flag(draft,15+id);
        compact_party(draft,slot); /* Retest the member moved into this slot. */
    }
    return true;
}

/* Both ordinary departures retain a stripped record for a later join.
   This differs from the irreversible auxiliary portal above. */
static bool leave_at_arrival(Campaign *draft, unsigned slot, PartyTransfer *transfer) {
    unsigned id=draft->companion[slot]-1;
    if (draft->departed_mask & (1u<<id)) return false;
    *transfer = (PartyTransfer){.slot = slot};
    retire(draft,slot,NULL,transfer);
    compact_party(draft,slot);
    return true;
}

bool campaign_return_irmgarde(Campaign *draft, unsigned slot, PartyTransfer *transfer) {
    return draft && transfer && slot<campaign_size(draft) && draft->companion[slot]==6
        && draft->party[slot].hp>0 && leave_at_arrival(draft,slot,transfer);
}

bool campaign_leave_maze(Campaign *draft, PartyTransfer *transfer) {
    if (!draft || !transfer || !campaign_flag(draft,12)) return false;
    unsigned count = campaign_size(draft), slot = 0;
    while (slot < count && draft->companion[slot] != 9) ++slot;
    return slot<count && leave_at_arrival(draft,slot,transfer);
}

bool campaign_begin_fresh(Campaign *campaign, GameData *game,
                          const CampaignMember party[CAMPAIGN_FOUNDERS], uint32_t seed) {
    Campaign next = {.active = true, .random = seed, .hour = 14};
    for (unsigned i = 0; i < CAMPAIGN_FOUNDERS; ++i) {
        next.party[i] = party[i];
        const CampaignMember *member = &next.party[i];
        if (!campaign_founder_valid(game,member)) return entry_error(game, "Invalid race, class or alignment");
        for (unsigned slot = 0; slot < PARTY_CLASSES && member->classes[slot] < 6; ++slot)
            for (unsigned j = 0; j < ATTRIBUTES; ++j)
                if (member->attributes[j] < game->original.creation_minima[member->classes[slot]][j])
                    return entry_error(game, "Class ability minimum not met");
        if (!member->name[0] || member->hp <= 0 || member->hp != member->max_hp
            || member->alignment >= CREATION_ALIGNMENTS || member->portrait_offset < 0
            || (unsigned)member->portrait_offset/PORTRAIT_SEX_STRIDE != member->sex
            || !campaign_creation_face(member->sex, (unsigned)member->portrait_offset%PORTRAIT_SEX_STRIDE))
            return entry_error(game, "Incomplete fresh party");
    }
    if (party[0].portrait_offset == party[1].portrait_offset)
        return entry_error(game, "Choose different portraits");
    /* CODE.1 C+0x6019 suppresses the second copy of shared starting
       containers when both starting profiles use the same equipment row. */
    unsigned kit[CAMPAIGN_FOUNDERS] = {0};
    for (unsigned i = 0; i < CAMPAIGN_FOUNDERS; ++i)
        for (unsigned k = 0; k < CREATION_CLASSES; ++k)
            if (!memcmp(party[i].classes, profiles[k].classes, sizeof(party[i].classes)))
                kit[i] = profiles[k].kit;
    if (party[0].race == party[1].race && kit[0] == kit[1]) {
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

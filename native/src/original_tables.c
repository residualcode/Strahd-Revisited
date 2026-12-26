#include "original_data.h"

#include "campaign.h"
#include <SDL3/SDL_iostream.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint32_t rotate_right(uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32 - bits));
}

static void sha256_block(uint32_t state[8], const uint8_t block[64]) {
    static const uint32_t constants[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    };
    uint32_t words[64];
    for (unsigned i = 0; i < 16; ++i) words[i] = be32(block + 4*i);
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t x = words[i-15], y = words[i-2];
        uint32_t s0 = rotate_right(x, 7) ^ rotate_right(x, 18) ^ (x >> 3);
        uint32_t s1 = rotate_right(y, 17) ^ rotate_right(y, 19) ^ (y >> 10);
        words[i] = words[i-16] + s0 + words[i-7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t s1 = rotate_right(e, 6) ^ rotate_right(e, 11) ^ rotate_right(e, 25);
        uint32_t choice = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + choice + constants[i] + words[i];
        uint32_t s0 = rotate_right(a, 2) ^ rotate_right(a, 13) ^ rotate_right(a, 22);
        uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + s0 + majority;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

/* One-shot SHA-256 over the bounded input buffer. */
static void sha256(const uint8_t *data, size_t size, char digest[65]) {
    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
    };
    uint64_t bits = (uint64_t)size * 8;
    for (; size >= 64; size -= 64, data += 64) sha256_block(state, data);
    uint8_t padding[128] = {0};
    memcpy(padding, data, size);
    padding[size] = 0x80;
    size_t length = size < 56 ? 64 : 128;
    for (unsigned i = 0; i < 8; ++i) padding[length-1-i] = (uint8_t)(bits >> (8*i));
    sha256_block(state, padding);
    if (length == 128) sha256_block(state, padding+64);
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 8; ++i)
        for (unsigned j = 0; j < 8; ++j) digest[i*8+j] = digits[(state[i] >> (28-4*j)) & 15];
    digest[64] = '\0';
}

typedef struct {
    const char *name;
    size_t size;
    const char *digest;
} OriginalInput;

static uint8_t *read_original(const char *directory, const OriginalInput *input, char *error, size_t size) {
    char path[8192];
    int length = snprintf(path, sizeof(path), "%s/%s", directory, input->name);
    if (length < 0 || (size_t)length >= sizeof(path)) {
        snprintf(error, size, "Original data path is too long");
        return NULL;
    }
#ifdef _WIN32
    for (char *p = path; *p; ++p) if (*p == '/') *p = '\\';
#endif
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    if (!file) {
        snprintf(error, size, "Cannot open %s in the supplied DOS installation", input->name);
        return NULL;
    }
    /* Read at most one byte past the supported length to detect oversized files. */
    size_t limit = input->size + 1;
    uint8_t *bytes = malloc(limit);
    if (!bytes) {
        SDL_CloseIO(file);
        snprintf(error, size, "Out of memory reading %s", input->name);
        return NULL;
    }
    size_t count = 0;
    bool read_ok = true;
    while (count < limit) {
        size_t received = SDL_ReadIO(file, bytes + count, limit - count);
        if (!received) {
            read_ok = SDL_GetIOStatus(file) == SDL_IO_STATUS_EOF;
            break;
        }
        /* A positive short read can leave the Windows stream ready. */
        count += received;
    }
    bool closed = SDL_CloseIO(file);
    if (!closed || !read_ok) {
        snprintf(error, size, "Cannot read %s in the supplied DOS installation", input->name);
    } else {
        char digest[65] = {0};
        if (count == input->size) sha256(bytes, count, digest);
        if (!strcmp(digest, input->digest)) return bytes;
        snprintf(error, size, "%s does not match the supported DOS revision (SHA-256 %s)",
                 input->name, input->digest);
    }
    free(bytes);
    return NULL;
}

uint8_t *original_stone_adventure(const char *directory, char *error, size_t size) {
    static const OriginalInput adventure = {
        "CODE.2", 820497, "00e225ec8f141a8fdb72ff0547fe93b2ea3aabdb4ec3b59d9261a5268de9203e"
    };
    return read_original(directory, &adventure, error, size);
}

uint8_t *original_stone_creator(const char *directory, char *error, size_t size) {
    static const OriginalInput creator = {
        "CODE.1", 313819, "004d042a70c620187ebbf3686d63bdbf7e8d2ffc35e1f20ffbac2f7d6126224a"
    };
    return read_original(directory, &creator, error, size);
}

static uint16_t le16(const uint8_t *p) { return p[0] | (uint16_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t)le16(p+2) << 16; }
static int signed8(unsigned v) { return v < 128 ? (int)v : (int)v - 256; }
static int signed16(const uint8_t *p) { return (int)(le16(p) ^ 0x8000u) - 0x8000; }
static int32_t signed32(const uint8_t *p) {
    uint32_t bits = le32(p);
    return (int32_t)(bits & INT32_MAX) + (bits >> 31 ? INT32_MIN : 0);
}

static void read_creation(OriginalTables *t, const uint8_t *data) {
    static const unsigned groups[] = {0, 3, 4, 7, 8, 1, 2, 5, 6, 9, 10, 11, 12, 13, 14};
    static const CreationClass classes[] = {
        CREATE_FIGHTER, CREATE_CLERIC, CREATE_MAGE,
        CREATE_FIGHTER_CLERIC, CREATE_FIGHTER_MAGE, CREATE_PALADIN,
        CREATE_RANGER, CREATE_THIEF, CREATE_FIGHTER_THIEF,
        CREATE_CLERIC_THIEF, CREATE_RANGER_CLERIC, CREATE_CLERIC_MAGE,
        CREATE_MAGE_THIEF, CREATE_FIGHTER_MAGE_THIEF, CREATE_FIGHTER_MAGE_CLERIC,
    };
    for (unsigned race = 0; race < COUNT(t->creation_bounds); ++race) {
        for (unsigned i = 0; i < COUNT(groups); ++i) {
            const uint8_t *row = data + 0x988 + 28*(6*groups[i] + race);
            OriginalStartingKit kit = {.race = race, .profession = classes[i]};
            for (unsigned j = 0; j < COUNT(kit.items); ++j) {
                int item = signed16(row + 2*j);
                if (j >= 4 && item < 0) break;
                kit.items[kit.count++] = (int16_t)item;
            }
            if (kit.count > 4) t->starting_kits[t->starting_kit_count++] = kit;
        }
        memcpy(t->creation_bounds[race], data+0x66c+12*race, sizeof(t->creation_bounds[race]));
        memcpy(t->creation_ages[race], data + 0x82e + 3*race, sizeof(t->creation_ages[race]));
        for (unsigned stat = 0; stat < COUNT(t->creation_modifiers[race]); ++stat)
            t->creation_modifiers[race][stat] = (int8_t)signed8(data[0x6b4+6*race+stat]);
    }
    for (unsigned cls = 0; cls < COUNT(t->creation_minima); ++cls)
        for (unsigned stat = 0; stat < COUNT(t->creation_minima[cls]); ++stat)
            t->creation_minima[cls][stat] = data[0x7d4+15*stat+cls];
    for (unsigned i = 0; i < COUNT(t->creation_constitution); ++i)
        t->creation_constitution[i] = signed32(data+0x4d4+4*i);
    memcpy(t->creation_dice, data+0x853, sizeof(t->creation_dice));
}

static void read_adventure(OriginalTables *t, const uint8_t *data) {
    /* CODE.2 D+7330. The pointer in each packed descriptor is data-relative.
       These are the initial slots, also used by the stock Quick Start. */
    for (unsigned i = 0; i < COUNT(t->container_size); ++i) {
        const uint8_t *row = data + 0x7330 + 10*i;
        unsigned offset = le32(row+5);
        if (row[0] > ORIGINAL_CONTAINER_SLOTS || offset > 0x7330u - 2*row[0]) continue;
        t->container_size[i] = row[0];
        t->container_limit[i] = row[2];
        t->container_kind[i] = row[4];
        for (unsigned j = 0; j < row[0]; ++j)
            t->container_items[i][j] = (int16_t)signed16(data+offset+2*j);
    }
    for (unsigned i = 0; i < COUNT(t->xp_thresholds); ++i)
        for (unsigned j = 0; j < COUNT(t->xp_thresholds[i]); ++j)
            t->xp_thresholds[i][j] = le16(data+0x7d9c+40*i+2*j);
    for (unsigned i = 1; i < COUNT(t->dexterity_armor); ++i)
        t->dexterity_armor[i] = (int8_t)signed8(data[0x6fb0+i-1]);
    for (unsigned i = 0; i < COUNT(t->load_limits); ++i)
        for (unsigned j = 0; j < COUNT(t->load_limits[i]); ++j)
            t->load_limits[i][j] = le16(data+0x7e8c+10*i+2*j);
    for (unsigned i = 0; i < COUNT(t->strength_attack); ++i) {
        t->strength_attack[i] = (int8_t)signed8(data[0x6832+i]);
        t->strength_damage[i] = (int8_t)signed8(data[0x684b+i]);
    }
    static const unsigned save_base[] = {0x6888, 0x6ab0};
    static const unsigned save_class[] = {0, 3, 4, 5};
    for (unsigned i = 0; i < COUNT(save_base); ++i)
        for (unsigned j = 0; j < COUNT(save_class); ++j)
            for (unsigned k = 0; k < COUNT(t->saving_targets[i][j]); ++k)
                t->saving_targets[i][j][k] = (uint8_t)le32(data+save_base[i]+92*save_class[j]+4+4*k);
    for (unsigned i=0;i<COUNT(t->turning);++i) t->turning[i]=(int8_t)signed8(data[0x67b2+i]);
    for (unsigned i=0;i<COUNT(t->drain_constitution);++i)
        t->drain_constitution[i]=(int8_t)signed8(data[0x67fa+i]);
    memcpy(t->drain_dice,data+0x6821,sizeof(t->drain_dice));
    memcpy(t->known_limit,data+0x6153,sizeof(t->known_limit));
    memcpy(t->missile_dice,data+0x66c8,sizeof(t->missile_dice));
    memcpy(t->mage_slots, data+0x6210, sizeof(t->mage_slots));
    memcpy(t->paladin_slots, data+0x6350, sizeof(t->paladin_slots));
    memcpy(t->priest_slots, data+0x62b0, sizeof(t->priest_slots));
    memcpy(t->wisdom_bonus, data+0x6160+13*8, sizeof(t->wisdom_bonus));
    memcpy(t->intelligence_tiers, data+0x613f, sizeof(t->intelligence_tiers));
    static const unsigned book_base[] = {0x6440, 0x6420};
    for (unsigned i = 0; i < COUNT(book_base); ++i)
        for (unsigned j = 0; j < COUNT(t->book_entries[i]); ++j)
            t->book_entries[i][j] = (uint8_t)le32(data+book_base[i]+4*j);
}

static OriginalRegion read_region(const uint8_t *row) {
    return (OriginalRegion){signed16(row), signed16(row+2), signed16(row+4),
                            signed16(row+6), signed16(row+8), signed16(row+10)};
}

static void read_presentation(OriginalTables *t, const uint8_t *data, const uint8_t *code) {
    /* C+11630 uses six pairs of last/first scroll IDs at C+eeb0. */
    for (unsigned tier=0;tier<6;++tier) {
        const uint8_t *range=code+0xeeb0+tier*8;
        unsigned last=le32(range), first=le32(range+4);
        for (unsigned id=first;id>=167 && id<=201 && id<=last;++id)
            t->scroll_spell[id-167]=(uint8_t)(tier*10+id-first);
    }
    for (unsigned i=0;i<COUNT(t->missile_launch);++i)
        t->missile_launch[i]=(uint8_t)le32(code+0x86a0+4*i);
    /* C+0x1ea38 draws the frame details over the world in raw VGA coordinates. */
    for (unsigned i = 0; i < COUNT(t->hud_trim); ++i)
        t->hud_trim[i] = (OriginalPosition){signed32(data+0xbf8c+4*i), signed32(data+0xbf5c+4*i)};
    for (unsigned i = 0; i < COUNT(t->classic_buttons); ++i)
        t->classic_buttons[i] = read_region(data+0xa6dc+12*i);
    for (unsigned i = 0; i < COUNT(t->classic_steering); ++i)
        t->classic_steering[i] = read_region(data+0xa730+12*i);
    for (unsigned i = 0; i < COUNT(t->switch_bounds); ++i) {
        const uint8_t *row = data+0xd734+6*i;
        t->switch_bounds[i] = (OriginalSwitchBounds){le16(row), row[2], row[3], row[4], row[5]};
    }
    for (unsigned i = 0; i < COUNT(t->map_palettes); ++i) t->map_palettes[i] = data[0x81ac+3*i];
    for (unsigned i = 0; i < COUNT(t->daylight); ++i) {
        t->daylight[i] = (uint8_t)le16(data+0xf924+2*i);
        t->celestial_heading[i] = signed16(data+0xf99a+2*i);
        t->celestial_top[i] = signed16(data+0xf96a+2*i);
    }
    t->celestial_heading[15] = t->celestial_heading[14];
    /* C+ebe2, one heading marker per line in the scrolling credits. */
    memcpy(t->credit_underline, data+0x6cd8, sizeof(t->credit_underline));
    memcpy(t->solid_sky, data+0xbfe4, sizeof(t->solid_sky));

    t->title_positions[1] = (OriginalPosition){code[0x192ff], code[0x19301]};
    t->title_positions[2] = (OriginalPosition){0, code[0x19318]};
    t->title_positions[3] = (OriginalPosition){0, signed32(code+0x1932f)};
    t->title_positions[4] = (OriginalPosition){signed32(code+0x19347), signed32(code+0x1934c)};
    t->title_option_edges[0] = signed32(data+0x8290);
    for (unsigned i = 0; i < COUNT(t->title_entrance); ++i) {
        const uint8_t *hover = data+0x8290+12*i, *start = data+0x8270+8*i;
        t->title_positions[5+i] = (OriginalPosition){signed32(hover+4), signed32(hover)};
        t->title_entrance[i] = (OriginalPosition){signed32(start+4), signed32(start)};
        t->title_option_edges[i+1] = i < 3 ? signed32(hover+8)+1 : signed32(hover)+12;
    }

    t->intro_steps[0] = (IntroStep){INTRO_MOVIE, code[0x1992c], 0, 0, 0, 0, -1};
    t->intro_steps[1] = (IntroStep){INTRO_MOVIE, code[0x1999e], 0, 0, 0, 0, code[0x19994]};
    t->intro_steps[2] = (IntroStep){INTRO_BLACK, 0, 0, 0, 0, code[0x199ea], code[0x199df]};
    t->intro_steps[3] = (IntroStep){INTRO_STILL, code[0x19a22], code[0x19a03], code[0x19a25],
                                   le32(code+0x19a27), code[0x19a19], -1};
    t->intro_steps[4] = (IntroStep){INTRO_STILL, code[0x19aa6], code[0x19a03], code[0x19aa9],
                                   le32(code+0x19aab), code[0x19a9d], -1};
    t->intro_steps[5] = (IntroStep){INTRO_STILL, code[0x19b44], code[0x19b2a], 0, 0, code[0x19b33], -1};
    t->intro_steps[6] = (IntroStep){INTRO_STILL, code[0x19bf8], code[0x19bde], 0, 0, code[0x19be7], -1};
}

static bool read_roland(OriginalTables *t, const uint8_t *driver, size_t size) {
    static const uint16_t operands[][5] = {
        {0x659, 0x657, 0x655, 0x64e, 0x1d4}, {0x672, 0x670, 0x66e, 0x667, 0x1cd},
        {0x69f, 0x69d, 0x69b, 0x694, 0x1c6}, {0x6b8, 0x6b6, 0x6b4, 0x6ad, 0x1bf},
    };
    const uint8_t *data = driver + 0x800;
    size -= 0x800;
    for (unsigned i = 0; i < COUNT(operands); ++i) {
        OriginalRolandMessage *message = &t->roland_setup[i];
        const uint16_t *row = operands[i];
        for (unsigned j = 0; j < COUNT(message->address); ++j) message->address[j] = data[row[j]];
        size_t length = data[row[3]], start = le16(driver+row[4]);
        if (!length || length > sizeof(message->data) || start > size || length > size-start) return false;
        message->length = (unsigned)length;
        memcpy(message->data, data+start, length);
    }
    for (unsigned i = 0; i < COUNT(t->roland_controls); ++i) {
        t->roland_controls[i][0] = data[0x110c+i];
        t->roland_controls[i][1] = data[0x1115+i];
    }
    memcpy(t->roland_programs, data+0x111e, sizeof(t->roland_programs));
    return true;
}

bool original_tables_load(OriginalTables *out, const char *directory, char *error, size_t error_size) {
    static const OriginalInput inputs[] = {
        {"CODE.1", 277787, "fd9b709ceee190e6a70870f9012ebea3bc437cae6bc74e0150d6f922fa750fed"},
        {"CODE.2", 558689, "853e0a4dfcabebcfeecb975cf2a92b92eb4d94806d835ad30a0bab3e265bd314"},
        {"A32MT32.DLL", 14336, "c783b293f1664c248505c6bb0591acb9874cbdfaa55e9086a6abdc313820daf0"},
    };
    uint8_t *images[COUNT(inputs)] = {0};
    bool ok = false;
    for (unsigned i = 0; i < COUNT(inputs); ++i) {
        images[i] = read_original(directory, &inputs[i], error, error_size);
        if (!images[i]) goto done;
    }
    /* Every fixed offset below is within the exact, hash-verified input sizes. */
    OriginalTables next = {0};
    read_creation(&next, images[0]+255780);
    /* CODE.1 card positions at D+0x87c and dealing poses at C+0x45ef. */
    for (unsigned i = 0; i < COUNT(next.cards); ++i) {
        const uint8_t *row = images[0]+255780+0x87c+i*8;
        next.cards[i] = (OriginalPosition){signed32(row+4), signed32(row)};
    }
    memcpy(next.deal, images[0]+199955, sizeof(next.deal));
    read_adventure(&next, images[1]+483108);
    memcpy(next.roster, images[1]+483108+0xa808, sizeof(next.roster));
    read_presentation(&next, images[1]+483108, images[1]+241444);
    if (!read_roland(&next, images[2], inputs[2].size)) {
        snprintf(error, error_size, "Invalid Roland setup data in A32MT32.DLL");
        goto done;
    }
    *out = next;
    if (error_size) error[0] = '\0';
    ok = true;

done:
    for (unsigned i = 0; i < COUNT(images); ++i) free(images[i]);
    return ok;
}

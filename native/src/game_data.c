#include "game_data.h"
#include <limits.h>

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define MAX_FILE (128u * 1024u * 1024u)
#define MAX_PIXELS (16u * 1024u * 1024u)
#define NPC_DEFINITION_SIZE 69u
#define OBJECT_DEFINITION_SIZE 65u

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }
static int sle16(const uint8_t *p) {
    unsigned value = le16(p);
    return value < 0x8000 ? (int)value : (int)value - 0x10000;
}

static bool fail(GameData *game, const char *message) {
    snprintf(game->error, sizeof(game->error), "%s", message);
    return false;
}

FILE *gd_open_file(const char *path) {
#ifdef _WIN32
    wchar_t wide[8192];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 8192)) return NULL;
    /* Extended-length Windows paths do not normalize our resource separators. */
    for (wchar_t *p = wide; *p; ++p) if (*p == L'/') *p = L'\\';
    return _wfopen(wide, L"rb");
#else
    return fopen(path, "rb");
#endif
}

static bool read_file(GameData *game, const char *name, GdArchive *result) {
    if (game->game_id == GD_STONE) {
        GdMedia media = {0};
        if (!gd_open_media(game, name, &media)) {
            snprintf(game->error, sizeof(game->error), "Missing Stone Prophet data: %.150s", name);
            return false;
        }
        uint8_t *data = malloc(media.size);
        bool ok = data && gd_read_media(&media, 0, data, media.size);
        if (ok) *result = (GdArchive){data, media.size, 0};
        else free(data);
        gd_close_media(&media);
        return ok || fail(game,"Cannot read Stone Prophet data");
    }
    char path[8192];
    if (snprintf(path, sizeof(path), "%s/%s", game->directory, name) >= (int)sizeof(path))
        return fail(game, "Game data path is too long");
    FILE *f = gd_open_file(path);
    if (!f) {
        snprintf(game->error, sizeof(game->error), "Cannot open %.180s", name);
        return false;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return fail(game, "Cannot measure data file"); }
    long length = ftell(f);
    if (length <= 0 || (unsigned long)length > MAX_FILE || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f); return fail(game, "Invalid data file size");
    }
    uint8_t *bytes = malloc((size_t)length);
    if (!bytes) { fclose(f); return fail(game, "Out of memory"); }
    if (fread(bytes, 1, (size_t)length, f) != (size_t)length) {
        free(bytes); fclose(f); return fail(game, "Truncated data file");
    }
    fclose(f);
    result->bytes = bytes;
    result->size = (size_t)length;
    return true;
}

static void load_definitions(GameData *game, const char *name, unsigned stride, GdArchive *table) {
    if (read_file(game, name, table)) {
        if (table->size >= 4 && (table->size - 4) % stride == 0
            && le32(table->bytes) == (table->size - 4) / stride) {
            table->count = le32(table->bytes);
        } else {
            free(table->bytes);
            *table = (GdArchive){0};
        }
    }
    /* Definitions are optional for map-only data sets and authored scenes. */
    game->error[0] = '\0';
}

static bool validate_archive(GameData *game, GdArchive *a) {
    if (a->size < 4) return fail(game, "Missing resource directory");
    a->count = le32(a->bytes);
    if (a->count > (a->size - 4) / 4) return fail(game, "Resource directory exceeds file");
    size_t previous = 4 + (size_t)a->count * 4;
    for (unsigned i = 0; i < a->count; ++i) {
        size_t offset = le32(a->bytes + 4 + i * 4);
        if (offset < previous || offset > a->size) return fail(game, "Invalid resource offset");
        previous = offset;
    }
    return true;
}

bool gd_entry(const GdArchive *a, unsigned index, const uint8_t **bytes, size_t *size) {
    if (!a->bytes || index >= a->count) return false;
    size_t start = le32(a->bytes + 4 + index * 4);
    size_t end = index + 1 < a->count ? le32(a->bytes + 8 + index * 4) : a->size;
    if (end < start || end > a->size) return false;
    *bytes = a->bytes + start;
    *size = end - start;
    return true;
}

enum { CD_SECTOR = 2048 };

static bool read_at(FILE *file, uint64_t offset, void *buffer, size_t length) {
    return offset <= LONG_MAX && fseek(file, (long)offset, SEEK_SET) == 0
        && fread(buffer, 1, length, file) == length;
}

static bool cd_root_extent(FILE *file, const char *member, size_t image_size, GdMedia *result) {
    uint8_t descriptor[CD_SECTOR];
    for (unsigned sector = 16; sector < 64; ++sector) {
        if (!read_at(file, (uint64_t)sector * CD_SECTOR, descriptor, sizeof(descriptor))
            || memcmp(descriptor + 1, "CD001", 5) || descriptor[0] == 255)
            return false;
        if (descriptor[0] != 1) continue;
        const uint8_t *root = descriptor + 156;
        uint64_t offset = (uint64_t)le32(root + 2) * CD_SECTOR;
        size_t length = le32(root + 10);
        if (root[0] < 34 || le16(descriptor + 128) != CD_SECTOR || !length || length > MAX_FILE
            || offset > image_size || length > image_size-offset)
            return false;
        bool subdir = false;
    scan_directory:;
        const char *slash = strchr(member, '/');
        size_t name_length = slash ? (size_t)(slash-member) : strlen(member);
        uint8_t directory[CD_SECTOR];
        for (size_t block = 0; block < length; block += CD_SECTOR) {
            size_t remaining = length - block;
            size_t count = remaining < CD_SECTOR ? remaining : CD_SECTOR;
            if (!read_at(file, offset + block, directory, count)) return false;
            for (size_t at = 0; at < count && directory[at];) {
                const uint8_t *entry = directory + at;
                unsigned span = entry[0];
                if (span < 34 || span > count - at || entry[32] > span - 33) return false;
                unsigned size = entry[32];
                const uint8_t *name = entry + 33;
                if (!(entry[25] & 0x80) && !!(entry[25] & 2) == !!slash && size >= name_length && !memcmp(member, name, name_length)
                    && (size == name_length || name[name_length] == ';')) {
                    size_t file_size = le32(entry + 10);
                    uint64_t start = (uint64_t)le32(entry + 2) * CD_SECTOR;
                    if (!file_size || file_size > MAX_FILE || start > image_size || file_size > image_size-start)
                        return false;
                    if (slash) {
                        if (subdir) return false;
                        subdir = true;
                        member = slash+1;
                        offset = start;
                        length = file_size;
                        goto scan_directory;
                    }
                    *result = (GdMedia){.stream = file, .offset = start, .size = file_size};
                    return true;
                }
                at += span;
            }
        }
        return false;
    }
    return false;
}

static bool cd_media(const GameData *game, const char *member, GdMedia *media) {
    static const char *paths[] = {"cd/RLOFT.ISO", "RLOFT.ISO"};
    for (unsigned i = 0; i < (game->disc_name ? 1 : sizeof(paths)/sizeof(*paths)); ++i) {
        char path[8192];
        int length = snprintf(path, sizeof(path), "%s/%s", game->directory, game->disc_name ? game->disc_name : paths[i]);
        if (length < 0 || (size_t)length >= sizeof(path)) return false;
        FILE *file = gd_open_file(path);
        if (!file) continue;
        long end = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
        if (end > 0 && cd_root_extent(file, member, (size_t)end, media)) return true;
        fclose(file);
    }
    return false;
}

bool gd_open_media(const GameData *game, const char *member, GdMedia *media) {
    /* Subdirectories resolve only inside the disc image. */
    if (game->disc_name && strchr(member, '/')) return cd_media(game, member, media);
    if (!member[0] || strpbrk(member, "/\\:") || !strcmp(member, "..")) return false;
    char path[8192];
    int length = snprintf(path, sizeof(path), "%s/%s", game->directory, member);
    if (length < 0 || (size_t)length >= sizeof(path)) return false;
    FILE *file = gd_open_file(path);
    if (!file) return cd_media(game, member, media);
    long end = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    if (end > 0 && (unsigned long)end <= MAX_FILE) {
        *media = (GdMedia){.stream = file, .size = (size_t)end};
        return true;
    }
    fclose(file);
    return false;
}

bool gd_read_media(const GdMedia *media, size_t offset, void *bytes, size_t length) {
    return media->stream && offset <= media->size && length <= media->size-offset
        && read_at(media->stream, media->offset+offset, bytes, length);
}

void gd_close_media(GdMedia *media) {
    if (media->stream) fclose(media->stream);
    *media = (GdMedia){0};
}

static bool open_cd_archive(GameData *game, GdArchive *archive) {
    GdMedia media = {0};
    if (!cd_media(game, "RES9", &media)) return fail(game, "Dialogue requires RES9 or the original RLOFT.ISO");
    uint8_t *data = malloc(media.size);
    bool ok = data && gd_read_media(&media, 0, data, media.size);
    if (ok) *archive = (GdArchive){.bytes = data, .size = media.size};
    else free(data);
    gd_close_media(&media);
    return ok || fail(game, "Cannot read RES9");
}

static bool open_text_archive(GameData *game) {
    if (game->text_archive.bytes) return true;
    GdArchive text = {0};
    if (!read_file(game, "T", &text)) return false;
    if (!validate_archive(game, &text)) { free(text.bytes); return false; }
    game->text_archive = text;
    return true;
}

static bool open_dialogue_archive(GameData *game) {
    if (!game->dialogue_archive.bytes) {
        GdArchive archive = {0};
        if (!read_file(game, "RES9", &archive) && !open_cd_archive(game, &archive)) return false;
        if (!validate_archive(game, &archive)) { free(archive.bytes); return false; }
        game->dialogue_archive = archive;
    }
    return true;
}

bool gd_dialogue_script(GameData *game, unsigned conversation, const uint8_t **bytes, size_t *size) {
    if (!game->dialogue_base_available || conversation > UINT_MAX-game->dialogue_base)
        return fail(game, "Missing dialogue directory in INIT");
    if (!open_text_archive(game)) return false;
    if (!open_dialogue_archive(game)) return false;
    game->error[0] = '\0';
    return gd_entry(&game->dialogue_archive, game->dialogue_base+conversation, bytes, size)
        || fail(game, "Dialogue script entry missing in RES9");
}

bool gd_text(GameData *game, unsigned id, char *text, size_t capacity) {
    const uint8_t *bytes;
    size_t size;
    if (!open_text_archive(game)) return false;
    if (!gd_entry(&game->text_archive, id, &bytes, &size) || size < 2)
        return fail(game, "Missing dialogue text in T");
    size_t length = le16(bytes);
    if (length > size-2 || length >= capacity) return fail(game, "Invalid dialogue text length");
    for (size_t i = 0; i < length; ++i) text[i] = (char)(bytes[i+2] ^ 0xdc);
    text[length] = '\0';
    return true;
}

bool gd_unpack(GameData *game, const uint8_t *source, size_t length, uint8_t *output, size_t expected) {
    uint8_t history[4096];
    memset(history, 0xfe, sizeof(history));
    size_t read = 0, written = 0;
    unsigned at = 0xfee, flags = 0, left = 0;
    while (written < expected) {
        if (!left) {
            if (read == length) return fail(game, "Truncated compression flags");
            flags = source[read++];
            left = 8;
        }
        bool literal = flags & 1;
        flags >>= 1;
        --left;
        if (literal) {
            if (read == length) return fail(game, "Truncated compressed literal");
            uint8_t value = source[read++];
            output[written++] = value;
            history[at] = value;
            at = (at + 1) & 4095;
        } else {
            if (length - read < 2) return fail(game, "Truncated compressed reference");
            unsigned low = source[read++], high = source[read++];
            unsigned offset = low | ((high & 0xf0) << 4), count = (high & 15) + 3;
            if (count > expected - written) return fail(game, "Compression output exceeds declared size");
            for (unsigned i = 0; i < count; ++i) {
                uint8_t value = history[(offset + i) & 4095];
                output[written++] = value;
                history[at] = value;
                at = (at + 1) & 4095;
            }
        }
    }
    return read == length || fail(game, "Unused compressed input");
}

static bool read_environment(GameData *game, const GdArchive *init) {
    game->plane_base = le16(init->bytes + 0xe);
    size_t at = 0x24;
    /* INIT appends counted seven-byte scenery and effect descriptors, then sky lists. */
    if (init->size - at < 2) return true;
    unsigned scenery = le16(init->bytes + at);
    at += 2;
    if (scenery > (init->size-at)/7) return true;
    if (scenery) {
        game->scenery = malloc(scenery*7u);
        if (!game->scenery) return fail(game, "Out of memory for scenery definitions");
        memcpy(game->scenery, init->bytes + at, scenery*7u);
        game->scenery_count = scenery;
    }
    at += scenery*7u;
    if (init->size - at < 2) return true;
    unsigned effects = le16(init->bytes + at);
    at += 2;
    if (effects > (init->size-at)/7) return true;
    at += effects*7u;
    if (init->size - at < 2) return true;
    unsigned skies = le16(init->bytes + at);
    at += 2;
    if (!skies || skies > 255 || skies > (init->size-at)/4) return true;
    game->skies = calloc(skies, sizeof(*game->skies));
    if (!game->skies) return fail(game, "Out of memory for sky definitions");
    for (unsigned i = 0; i < skies && init->size - at >= 4; ++i) {
        unsigned count = le16(init->bytes + at + 2);
        unsigned strip_base = le16(init->bytes + at);
        at += 4;
        if (strip_base > 255 || count > (init->size-at)/8) break;
        GdSky *sky = &game->skies[i];
        if (count) {
            sky->elements = calloc(count, sizeof(*sky->elements));
            if (!sky->elements) return fail(game, "Out of memory for sky elements");
        }
        sky->count = count;
        sky->strip_base = strip_base;
        ++game->sky_count;
        for (unsigned j = 0; j < count; ++j, at += 8) {
            const uint8_t *row = init->bytes + at;
            sky->elements[j] = (GdSkyElement){le16(row), le16(row+4), sle16(row+2), sle16(row+6)};
        }
    }
    return true;
}

bool gd_open(GameData *game, const char *directory) {
    return gd_open_with_original(game, directory, directory);
}

bool gd_open_resources(GameData *game, GdGameId id, const char *directory, const char *disc,
                       unsigned archives, unsigned palettes, unsigned npc_stride) {
    memset(game, 0, sizeof(*game));
    game->game_id = id;
    if (strlen(directory) >= sizeof(game->directory)) return fail(game, "Game directory is too long");
    if (archives > 11 || !npc_stride) return false;
    game->disc_name = disc;
    strcpy(game->directory, directory);
    GdArchive colors = {0};
    if (!read_file(game, "COLORS", &colors)) return false;
    unsigned palette_count = colors.bytes[0];
    if (!palette_count || palette_count > palettes || palettes > 96 || colors.size != 1 + (size_t)palette_count * 768) {
        free(colors.bytes); return fail(game, "Unsupported palette file");
    }
    game->palette_count = palette_count;
    for (unsigned p = 0; p < palette_count; ++p) {
        for (unsigned i = 0; i < 256; ++i) {
            const uint8_t *rgb = colors.bytes + 1 + p * 768 + i * 3;
            if (rgb[0] > 63 || rgb[1] > 63 || rgb[2] > 63) {
                free(colors.bytes); return fail(game, "Invalid VGA palette channel");
            }
            game->palettes[p][i] = 0xff000000u | (rgb[0] * 255 / 63) << 16
                | (rgb[1] * 255 / 63) << 8 | (rgb[2] * 255 / 63);
        }
    }
    free(colors.bytes);
    for (unsigned r = 0; r < archives; ++r) {
        char name[16]; snprintf(name, sizeof(name), "RES%u", r);
        GdArchive *archive = &game->resources[r];
        if (!read_file(game, name, archive)) {
            GdMedia media = {0};
            if (!disc || !cd_media(game, name, &media)) return false;
            archive->bytes = malloc(media.size);
            archive->size = media.size;
            bool ok = archive->bytes && gd_read_media(&media, 0, archive->bytes, media.size);
            gd_close_media(&media);
            if (!ok) return fail(game, "Cannot read disc archive");
            game->error[0] = 0;
        }
        if (!validate_archive(game, archive)) return false;
    }
    if (!read_file(game, "LEVELS.DAT", &game->levels) || !validate_archive(game, &game->levels)) return false;
    unsigned total = 0;
    for (unsigned r = 0; r < archives; ++r) total += game->resources[r].count;
    game->images = calloc(total ? total : 1, sizeof(*game->images));
    if (!game->images) return fail(game, "Out of memory for image index");
    for (unsigned r = 0; r < archives; ++r) {
        for (unsigned i = 0; i < game->resources[r].count; ++i) {
            const uint8_t *bytes; size_t size;
            if (!gd_entry(&game->resources[r], i, &bytes, &size)) return fail(game, "Invalid resource entry");
            if (size < 3 || memcmp(bytes, "EH\1", 3)) continue;
            if (size < 13 || le16(bytes + 3) != 8) return fail(game, "Invalid image header");
            GdImageRef ref = {r, i, bytes[9] * 8u, le16(bytes + 7), le16(bytes + 5), bytes[11]};
            uint64_t length = (uint64_t)ref.width * ref.height * ref.count;
            if (!length || length > MAX_PIXELS) return fail(game, "Invalid image dimensions");
            game->images[game->image_count++] = ref;
        }
    }
    if (!game->image_count) return fail(game, "No supported images found");
    load_definitions(game, "NPCS.DAT", npc_stride, &game->npc_definitions);
    load_definitions(game, "OBJECTS.DAT", OBJECT_DEFINITION_SIZE, &game->object_definitions);
    return true;
}

bool gd_open_stone(GameData *game, const char *directory) {
    if (!gd_open_resources(game, GD_STONE, directory, "gog.game", 9, 94, 88)) return false;
    static const unsigned slots[] = {174,640,255,2542,1373,195,395,62,31};
    for (unsigned i=0; i<9; ++i)
        if (game->resources[i].count != slots[i]) return fail(game,"Unexpected Stone Prophet archive");
    if (game->palette_count != 94 || game->levels.count != 43 || game->npc_definitions.count != 110
        || game->object_definitions.count != 516) return fail(game,"Unexpected Stone Prophet tables");
    if (!read_file(game,"RES9",&game->dialogue_archive)
        || !validate_archive(game,&game->dialogue_archive) || game->dialogue_archive.count != 626)
        return fail(game,"Invalid Stone Prophet RES9");
    GdArchive init = {0};
    if (!read_file(game,"INIT",&init)) return false;
    const uint8_t *b = init.bytes;
    if (init.size < 2454 || le16(b+92) != 236 || le16(b+22) != 1310) {
        free(init.bytes);
        return fail(game,"Invalid Stone Prophet INIT");
    }
    game->equipment_art_base = le16(b+8);
    game->portrait_base = le16(b+10);
    game->npc_sprite_base = le16(b+14);
    game->scenery_sprite_base = le16(b+16);
    game->object_sprite_base = le16(b+18);
    game->plane_base = le16(b+22);
    game->dialogue_base = le16(b+38);
    game->dialogue_art_base = le16(b+36);
    game->dialogue_base_available = game->dialogue_base==566 && game->dialogue_art_base==39;
    for (unsigned i=0; i<11; ++i) game->stone_banks[i] = le16(b+42+2*i);
    game->scenery_count = le16(b+92);
    game->scenery = malloc(game->scenery_count*10);
    if (game->scenery) memcpy(game->scenery,b+94,game->scenery_count*10);
    free(init.bytes);
    game->sprite_bases_available = true;
    return game->scenery || fail(game,"Out of memory for scenery");
}

bool gd_open_with_original(GameData *game, const char *directory, const char *original_directory) {
    if (!gd_open_resources(game, GD_STRAHD, directory, NULL, 9, 32, NPC_DEFINITION_SIZE)) return false;
    GdArchive init = {0};
    if (read_file(game, "INIT", &init) && init.size >= 12) {
        game->interface_base = le16(init.bytes);
        game->equipment_art_base = le16(init.bytes + 2);
        game->portrait_base = le16(init.bytes + 4);
        game->npc_sprite_base = le16(init.bytes + 6);
        game->scenery_sprite_base = le16(init.bytes + 8);
        game->object_sprite_base = le16(init.bytes + 10);
        game->sprite_bases_available = true;
        if (init.size >= 0x12)
            game->roland_music_offset = le16(init.bytes + 0x10); /* CODE.2 C+0x28ea4. */
        if (init.size >= 0x24) {
            /* CODE.2 C+0x16f16, C+0x16f43 and C+0x16f6b. */
            game->cinematic_sound_base = le16(init.bytes + 0x12);
            game->npc_sound_base = le16(init.bytes + 0x14);
            game->world_sound_base = le16(init.bytes + 0x16);
            game->spell_sound_base = le16(init.bytes + 0x18);
            game->sound_bases_available = true;
            /* The original dialogue interpreter adds both INIT words to the conversation ID. */
            game->speech_base = le16(init.bytes + 0x20);
            game->dialogue_art_base = le16(init.bytes + 0x1e);
            game->dialogue_base = game->dialogue_art_base + le16(init.bytes + 0x22);
            game->dialogue_base_available = true;
            if (!read_environment(game, &init)) { free(init.bytes); return false; }
        }
    }
    free(init.bytes);
    return original_tables_load(&game->original, original_directory, game->error, sizeof(game->error));
}

void gd_close(GameData *game) {
    if (game->sprites)
        for (unsigned i = 0; i < game->resources[3].count; ++i) free(game->sprites[i].texels);
    free(game->sprites);
    for (unsigned i = 0; i < game->sky_count; ++i) free(game->skies[i].elements);
    free(game->skies);
    free(game->scenery);
    free(game->npc_definitions.bytes);
    free(game->object_definitions.bytes);
    free(game->dialogue_archive.bytes);
    free(game->text_archive.bytes);
    for (unsigned i = 0; i < 11; ++i) free(game->resources[i].bytes);
    free(game->levels.bytes);
    free(game->images);
    memset(game, 0, sizeof(*game));
}

static bool decode_image(GameData *game, const GdImageRef *ref, const uint8_t *bytes, size_t size,
                         uint8_t **pixels, unsigned *width, unsigned *height) {
    size_t expected = (size_t)ref->width * ref->height * ref->count;
    uint8_t *result = malloc(expected);
    if (!result) return fail(game, "Out of memory for image");
    bool ok = false;
    if (ref->codec == 0) {
        ok = size - 13 == expected;
        if (ok) memcpy(result, bytes + 13, expected);
        else fail(game, "Invalid uncompressed image length");
    } else if (ref->codec == 3) ok = gd_unpack(game, bytes + 13, size - 13, result, expected);
    else fail(game, "Unsupported image compression");
    if (!ok) { free(result); return false; }
    *pixels = result; *width = ref->width; *height = ref->height * ref->count;
    return true;
}

bool gd_decode_image(GameData *game, unsigned image, uint8_t **pixels, unsigned *width, unsigned *height) {
    if (image >= game->image_count) return fail(game, "Invalid image index");
    const GdImageRef *ref = &game->images[image];
    const uint8_t *bytes; size_t size;
    if (!gd_entry(&game->resources[ref->archive], ref->index, &bytes, &size) || size < 13)
        return fail(game, "Missing image data");
    return decode_image(game, ref, bytes, size, pixels, width, height);
}

static bool dialogue_art(GameData *game, unsigned index, unsigned width, unsigned height, uint8_t **out) {
    const uint8_t *bytes; size_t size;
    if (!game->dialogue_archive.bytes || index >= game->dialogue_base
        || !gd_entry(&game->dialogue_archive, index, &bytes, &size)
        || size < 13 || memcmp(bytes, "EH\1", 3) || le16(bytes+3) != 8 || le16(bytes+7) != 1
        || le16(bytes+5) != height || bytes[9]*8u != width || (size_t)width*height > MAX_PIXELS) return false;
    GdImageRef ref = {9, index, width, 1, height, bytes[11]};
    return decode_image(game, &ref, bytes, size, out, &width, &height);
}

bool gd_dialogue_image(GameData *game, unsigned offset, unsigned width, unsigned height, uint8_t **out) {
    return game->dialogue_art_base < game->dialogue_base
        && offset < game->dialogue_base-game->dialogue_art_base
        && dialogue_art(game, game->dialogue_art_base+offset, width, height, out);
}

/* The opening pose can be split across RES9 records. As for the tome,
   index 254 exposes the background. Clip at the portrait, never the HUD. */
bool gd_portrait_layer(GameData *game, unsigned offset, unsigned x, unsigned y, uint8_t *base) {
    const uint8_t *entry;
    size_t size;
    if (!base || x >= 144 || y >= 200 || game->dialogue_art_base >= game->dialogue_base
        || offset >= game->dialogue_base-game->dialogue_art_base
        || !gd_entry(&game->dialogue_archive,game->dialogue_art_base+offset,&entry,&size)
        || size < 13) return false;
    unsigned w = entry[9]*8u, h = le16(entry+5);
    uint8_t *layer = NULL;
    if (!w || !h || w > 144 || h > 200 || !gd_dialogue_image(game,offset,w,h,&layer)) return false;
    for (unsigned j = 0; j < h && j+y < 200; ++j)
        for (unsigned i = 0; i < w && i+x < 144; ++i)
            if (layer[j*w+i] != 254) base[(j+y)*144+i+x] = layer[j*w+i];
    free(layer);
    return true;
}

/* C+252bc overlays only the fragments already joined to the tome. */
/* C+22851 -> 21f1c. Type 82 uses the full RES9 panel, before
   the numbered dialogue illustrations. Never change the resource base. */
bool gd_eyepatch(GameData *game, uint8_t **out) {
    return game->game_id==GD_STRAHD && open_dialogue_archive(game)
        && dialogue_art(game,31,256,257,out);
}

/* C+22be3 passes the type-10 event's panel directly to C+21db4.
   C+21e41 adds the verse to panel 4 only. Its original hard breaks
   fit the 192-pixel column without additional wrapping. */
bool gd_herald(GameData *game, unsigned panel, uint8_t **out) {
    uint8_t *page=NULL;
    if (game->game_id!=GD_STRAHD || (panel!=4 && panel!=10) || !open_dialogue_archive(game)
        || !dialogue_art(game,panel,320,400,&page)) return false;
    if (panel==4) {
        char verse[1024];
        uint8_t *font=NULL, widths[128], key;
        unsigned w,h;
        if (!gd_text(game,879,verse,sizeof verse) || !verse[0] ||
            !gd_decode_font(game,2,&font,widths,&w,&h,&key)) {
            free(page);
            return false;
        }
        unsigned x=64,y=32;
        for (const unsigned char *ch=(const unsigned char *)verse; *ch; ++ch) {
            if (*ch==1) { x=64; y+=18; continue; }
            if (*ch>=128 || x+w>320 || y+h>400) {
                free(font);
                free(page);
                return false;
            }
            const uint8_t *glyph=font+*ch*w*h;
            for (unsigned j=0;j<h;++j) for (unsigned i=0;i<w;++i)
                if (glyph[j*w+i]!=key) page[(y+j)*320+x+i]=glyph[j*w+i];
            x+=widths[*ch];
        }
        free(font);
    }
    *out=page;
    return true;
}

bool gd_barovia_sign(GameData *game, unsigned panel, uint8_t **out) {
    if (game->game_id!=GD_STRAHD || !open_dialogue_archive(game)) return false;
    /* Type 10 wall events select the two trade signs at C+22be3. */
    if (panel==5) return dialogue_art(game,5,320,400,out);
    return (panel==1 || panel==7) && dialogue_art(game,panel,256,256,out);
}

bool gd_tome_page(GameData *game, unsigned fragments, uint8_t **out) {
    uint8_t *page=NULL;
    if (game->game_id!=GD_STRAHD || !open_dialogue_archive(game)
        || !dialogue_art(game,17,320,400,&page)) return false;
    static const unsigned parts[][4] = {
        {38,3,216,128},{92,4,200,188},{27,129,264,178},{55,269,240,126}
    };
    for (unsigned i=0;i<4;++i) {
        if (!(fragments & (1u<<i))) continue;
        unsigned x=parts[i][0],y=parts[i][1],w=parts[i][2],h=parts[i][3];
        uint8_t *piece=NULL;
        if (!dialogue_art(game,27+i,w,h,&piece)) { free(page); return false; }
        for (unsigned v=0;v<h;++v)
            for (unsigned u=0;u<w;++u)
                if (piece[v*w+u]!=254) page[(y+v)*320+x+u]=piece[v*w+u];
        free(piece);
    }
    *out=page;
    return true;
}

bool gd_stone_handout(GameData *game, unsigned index, uint8_t **out) {
    return game->game_id == GD_STONE && index < game->dialogue_art_base && dialogue_art(game,index,320,400,out);
}

bool gd_decode_font(GameData *game, unsigned id, uint8_t **pixels, uint8_t widths[128],
                    unsigned *width, unsigned *height, uint8_t *transparent) {
    const uint8_t *entry;
    size_t length;
    if (!gd_entry(&game->resources[0], id, &entry, &length) || length < 141
        || memcmp(entry, "EH\2", 3) || le16(entry+3) != 136 || le16(entry+133) != 128 || entry[139] != 3)
        return fail(game, "Unsupported cinematic font");
    unsigned w = entry[137]*8u, h = le16(entry+135);
    if (!w || w > 64 || !h || h > 32) return fail(game, "Invalid cinematic font dimensions");
    for (unsigned i = 0; i < 128; ++i)
        if (entry[5+i] > 64) return fail(game, "Invalid cinematic font spacing");
    size_t size = (size_t)128*w*h;
    uint8_t *decoded = malloc(size);
    if (!decoded) return fail(game, "Out of memory for cinematic font");
    if (!gd_unpack(game, entry+141, length-141, decoded, size)) { free(decoded); return false; }
    memcpy(widths, entry+5, 128);
    *width = w;
    *height = h;
    *transparent = entry[138];
    *pixels = decoded;
    return true;
}

bool gd_decode_texture(GameData *game, unsigned index, uint8_t **pixels, unsigned *width, unsigned *height) {
    const uint8_t *bytes; size_t size;
    if (game->game_id == GD_STONE) {
        if (!gd_entry(&game->resources[4], index, &bytes, &size) || size < 10
            || memcmp(bytes,"EH\5\5\0\3",6)) return false;
        unsigned declared = le32(bytes+6);
        if (declared != 12290 && declared != 4098) return false;
        bool wall = declared == 12290;
        uint8_t *data = malloc(declared);
        if (!data) return false;
        if (!gd_unpack(game,bytes+10,size-10,data,wall ? declared : 4096) || (wall && le16(data)!=192)) {
            free(data);
            return false;
        }
        if (wall) memmove(data,data+2,12288);
        *pixels = data;
        *width = 64;
        *height = wall ? 192 : 64;
        return true;
    }
    if (!gd_entry(&game->resources[4], index, &bytes, &size) || size < 7
        || memcmp(bytes, "EH\6", 3) || le16(bytes + 3) != 0)
        return fail(game, "Unsupported wall resource");
    unsigned length = le16(bytes + 5);
    if (length != 8192 && length != 4096) return fail(game, "Unsupported wall dimensions");
    uint8_t *result = malloc(length);
    if (!result) return fail(game, "Out of memory for texture");
    if (!gd_unpack(game, bytes + 7, size - 7, result, length)) { free(result); return false; }
    *pixels = result; *width = 64; *height = length / 64;
    return true;
}

unsigned gd_plane_resource(const GameData *game, int slot) {
    if (slot < 0) return UINT_MAX;
    unsigned index = game->plane_base + (unsigned)slot;
    if (game->game_id == GD_STONE) return slot < 63 ? index : UINT_MAX;
    const uint8_t *bytes;
    size_t size;
    if (!gd_entry(&game->resources[4], index, &bytes, &size) || size < 7
        || memcmp(bytes, "EH\6", 3) || le16(bytes+5) != 4096) return UINT_MAX;
    return index;
}

bool gd_placement_sprite(const GameData *game, const GdPlacement *placement,
                         unsigned *definition, unsigned *resource) {
    if (!game->sprite_bases_available) return false;
    unsigned type = placement->type_id, stride, sprite_offset, base;
    const GdArchive *table;
    switch (placement->kind) {
    case GD_PLACEMENT_NPC:
        /* Definition zero is a desert storm marker, without actor artwork. */
        if (game->game_id == GD_STONE && !type) return false;
        table = &game->npc_definitions;
        stride = game->game_id == GD_STONE ? 88 : NPC_DEFINITION_SIZE;
        sprite_offset = 0x14;
        base = game->npc_sprite_base;
        break;
    case GD_PLACEMENT_OBJECT:
        table = &game->object_definitions;
        stride = OBJECT_DEFINITION_SIZE;
        sprite_offset = 0x28;
        base = game->object_sprite_base;
        /* The archive loader substitutes this definition before rendering. */
        if (game->game_id != GD_STONE && type == 0x54 && !placement->player_drop) type = 0x58;
        break;
    case GD_PLACEMENT_AUXILIARY: {
        if (type >= game->scenery_count) return false;
        const uint8_t *row = game->scenery + type*(game->game_id == GD_STONE ? 10 : 7);
        unsigned index = game->scenery_sprite_base + le16(row);
        if (!row[4] || index >= game->resources[3].count) return false;
        if (placement->frame_offset < game->resources[3].count-index) index += placement->frame_offset;
        if (definition) *definition = type;
        *resource = index;
        return true;
    }
    default:
        return false;
    }
    if (type >= table->count) return false;
    unsigned index = base + le16(table->bytes + 4 + (size_t)type * stride + sprite_offset);
    if (index >= game->resources[3].count) return false;
    if (placement->kind == GD_PLACEMENT_NPC && placement->frame_offset < game->resources[3].count - index)
        index += placement->frame_offset;
    if (definition) *definition = type;
    *resource = index;
    return true;
}

unsigned gd_npc_light_offset(const GameData *game, unsigned definition) {
    if (definition >= game->npc_definitions.count) return 0;
    return le16(game->npc_definitions.bytes + 4 + (size_t)definition*NPC_DEFINITION_SIZE + 0x27);
}

void gd_project_scenery(const GameData *game, GdMap *map, uint64_t ticks) {
    for (unsigned i = 0; i < map->placement_count; ++i) {
        GdPlacement *placement = &map->placements[i];
        unsigned type = placement->type_id;
        if (placement->kind != GD_PLACEMENT_AUXILIARY || type >= game->scenery_count || type == 0x54) continue;
        const uint8_t *def = game->scenery + type*(game->game_id == GD_STONE ? 10 : 7);
        unsigned poses = def[5];
        /* Ordinary one-direction loops from C+0x1befc. Multipose turning
           scenery remains static until its directional modes are verified. */
        if (def[4] != 1 || poses < 2 || poses > 8) continue;
        unsigned base = game->scenery_sprite_base + le16(def);
        unsigned count = game->resources[3].count;
        if (base < count && poses <= count-base) placement->frame_offset = (uint16_t)(ticks % poses);
    }
}

static bool read_sprite_columns(const uint8_t *data, size_t size, GdSprite *result, unsigned rows, bool stone) {
    if (size < 12) return false;
    unsigned anchor = le16(data), left = le16(data + 2), right = le16(data + 4);
    if ((anchor & 1) || !rows || rows > 2048 || anchor / 2 > rows || right < left || right >= rows) return false;
    unsigned width = right - left + 1;
    size_t directory_end = 10 + (size_t)width * 2;
    if (directory_end > size - 2) return false;
    size_t first_column = size;
    for (unsigned x = 0; x < width; ++x) {
        size_t column = le16(data + 10 + x * 2);
        if (column < directory_end || column > size - 2) return false;
        if (column < first_column) first_column = column;
    }
    /* Some EH6 poses extend past the descriptor bottom. Validate against
       the observed canvas limit and retain the actual occupied height. */
    unsigned used = 1;
    uint16_t *texels = calloc((size_t)width * rows, sizeof(*texels));
    if (!texels) return false;
    bool has_pixels = false;
    for (unsigned x = 0; x < width; ++x) {
        size_t column = le16(data + 10 + x * 2);
        unsigned previous_end = 0;
        while (column <= size - 2) {
            unsigned end_twice = le16(data + column);
            if (!end_twice) break;
            if (size - column < 6) { free(texels); return false; }
            int bias = (int)le16(data + column + 2);
            if (bias >= 0x8000) bias -= 0x10000;
            unsigned start_twice = le16(data + column + 4);
            unsigned start = start_twice / 2, end = end_twice / 2;
            int source = bias + (int)start;
            if (((start_twice | end_twice) & 1) || start < previous_end || start >= end
                || end > rows || source < (int)directory_end
                || (size_t)source + end - start > first_column) {
                free(texels);
                return false;
            }
            for (unsigned y = start; y < end; ++y)
                texels[(size_t)y * width + x] = 0x100u | data[source + (int)(y - start)];
            has_pixels = true;
            if (end > used) used = end;
            previous_end = end;
            column += 6;
        }
        if (column > size - 2) { free(texels); return false; }
    }
    if (stone && used < rows) {
        uint16_t *trimmed = realloc(texels,(size_t)width*used*sizeof(*texels));
        if (trimmed) texels = trimmed;
        rows = used;
    }
    result->rows = rows;
    result->texels = texels;
    result->width = width;
    result->anchor_x = (int)(anchor / 2) - (int)left;
    result->has_pixels = has_pixels;
    return true;
}

bool gd_sprite_columns(const uint8_t *data, size_t size, GdSprite *result, unsigned rows) {
    return read_sprite_columns(data, size, result, rows, false);
}

static bool decode_sprite(GameData *game, const GdArchive *archive, unsigned resource, GdSprite *sprite) {
    const uint8_t *bytes;
    size_t size;
    unsigned header = game->game_id == GD_STONE ? 10 : 7;
    if (!gd_entry(archive, resource, &bytes, &size) || size < header) return false;
    if (game->game_id == GD_STONE ? memcmp(bytes,"EH\6\5\0\3",6) : memcmp(bytes,"EH\7\0\0",5)) return false;
    /* The blank final Stone overlay has four DOS EOF markers. */
    if (game->game_id == GD_STONE && archive==&game->resources[4] && resource==1309 && size==25
        && le32(bytes+size-4)==0x1a1a1a1a) size-=4;
    unsigned length = game->game_id == GD_STONE ? le32(bytes+6) : le16(bytes+5);
    if (!length || length > 65536) return false;
    uint8_t *payload = malloc(length);
    if (!payload) return false;
    bool ok = gd_unpack(game, bytes + header, size - header, payload, length)
           && read_sprite_columns(payload, length, sprite, game->game_id == GD_STONE ? 384 : GD_SPRITE_ROWS, game->game_id == GD_STONE);
    free(payload);
    return ok;
}

bool gd_stone_panel(GameData *game, unsigned resource, GdSprite *panel) {
    return game->game_id == GD_STONE && decode_sprite(game,&game->resources[4],resource,panel);
}

const GdSprite *gd_sprite(GameData *game, unsigned resource) {
    const GdArchive *archive = &game->resources[3];
    if (resource >= archive->count) return NULL;
    if (!game->sprites) {
        game->sprites = calloc(archive->count, sizeof(*game->sprites));
        if (!game->sprites) return NULL;
    }
    GdSprite *sprite = &game->sprites[resource];
    if (sprite->loaded) return sprite->texels ? sprite : NULL;
    sprite->loaded = true;
    return decode_sprite(game,archive,resource,sprite) ? sprite : NULL;
}

bool gd_load_placements(GameData *game, GdMap *map, const uint8_t *entry,
                            const size_t section_offsets[7], const unsigned count_offsets[3]) {
    /* Header counts are ordered NPC, object, auxiliary on disk.
       The original loader reads the sections in NPC, auxiliary, object order. */
    unsigned counts[GD_PLACEMENT_KIND_COUNT], total = 0;
    for (unsigned kind = 0; kind < GD_PLACEMENT_KIND_COUNT; ++kind) {
        counts[kind] = le16(entry + section_offsets[0] + count_offsets[kind]);
        size_t span = section_offsets[kind + 3] - section_offsets[kind + 2];
        if (counts[kind] > INT16_MAX || span != (size_t)counts[kind] * sizeof(map->placements->raw))
            return fail(game, "Invalid map placement section size");
        total += counts[kind];
    }
    if (!total) return true;
    map->placements = calloc(total, sizeof(*map->placements));
    if (!map->placements) return fail(game, "Out of memory for map placements");
    for (unsigned kind = 0; kind < GD_PLACEMENT_KIND_COUNT; ++kind) {
        size_t offset = section_offsets[kind + 2];
        for (unsigned i = 0; i < counts[kind]; ++i) {
            GdPlacement *placement = &map->placements[map->placement_count++];
            memcpy(placement->raw, entry + offset, sizeof(placement->raw));
            placement->record_offset = (uint32_t)offset;
            placement->kind = (GdPlacementKind)kind;
            placement->type_id = (uint16_t)le16(placement->raw);
            placement->x_fixed = le16(placement->raw + 4) | (uint32_t)le16(placement->raw + 2) << 16;
            placement->y_fixed = le16(placement->raw + 8) | (uint32_t)le16(placement->raw + 6) << 16;
            placement->in_bounds = (placement->x_fixed >> 16) < map->width
                                && (placement->y_fixed >> 16) < map->height;
            offset += sizeof(placement->raw);
        }
    }
    return true;
}

bool gd_load_map(GameData *game, unsigned index, GdMap *map) {
    const uint8_t *bytes; size_t size;
    memset(map, 0, sizeof(*map));
    if (!gd_entry(&game->levels, index, &bytes, &size) || size < 705)
        return fail(game, "Truncated map header");
    unsigned width = le16(bytes + 30), height = le16(bytes + 32);
    if (!width || !height || width > 512 || height > 512
        || (size_t)width * height > (size - 705) / 2)
        return fail(game, "Invalid map dimensions");
    size_t section_offsets[7], previous = 29;
    for (unsigned i = 0; i < 7; ++i) {
        size_t offset = le32(bytes + 1 + i * 4);
        if (offset < previous || offset > size || (i == 0 && offset != 29)
            || (i == 1 && offset != 705 + (size_t)width * height * 2))
            return fail(game, "Invalid map section directory");
        section_offsets[i] = previous = offset;
    }
    /* Section 1 contains one count plus ten-byte records per grid column.
       Only record type 1 is a door; grid bit 0x80 also marks other entities. */
    size_t door_start = section_offsets[1], door_end = section_offsets[2];
    size_t cursor = door_start;
    unsigned door_count = 0, event_count = 0;
    for (unsigned column = 0; column < width; ++column) {
        if (door_end - cursor < 2) return fail(game, "Truncated map record count");
        unsigned count = le16(bytes + cursor);
        cursor += 2;
        if (count > (door_end - cursor) / 10)
            return fail(game, "Map records exceed their section");
        for (unsigned record = 0; record < count; ++record, cursor += 10) {
            if (bytes[cursor] != 1) { ++event_count; continue; }
            if (bytes[cursor + 5] >= width || bytes[cursor + 4] >= height
                || bytes[cursor + 6] > 8)
                return fail(game, "Invalid original door coordinates or state");
            if (++door_count > width * height)
                return fail(game, "Too many door records for map");
        }
    }
    if (cursor != door_end) return fail(game, "Unused bytes in map record section");
    map->cells = malloc((size_t)width * height * sizeof(*map->cells));
    if (!map->cells) return fail(game, "Out of memory for map");
    map->width = width; map->height = height;
    const uint8_t *header = bytes + section_offsets[0];
    map->ceiling_slot = sle16(header + 5);
    map->floor_slot = sle16(header + 7);
    map->upper_height = header[9];
    map->sky_type = header[0x290];
    for (unsigned i=0;i<3;++i) map->rest_types[i]=sle16(header+0x292+2*i);
    map->sky_color = header[0x298];
    map->floor_color = header[0x299];
    map->sprite_cutoff = le16(header+0x29a);
    map->music_track = header[0x29c]; /* Original level header field at D+0x258b4. */
    for (unsigned i = 0; i < width * height; ++i) map->cells[i] = (uint16_t)le16(bytes + 705 + i * 2);
    for (unsigned table = 0; table < 4; ++table)
        for (unsigned slot = 0; slot < 64; ++slot)
            map->materials[table][slot] = (uint16_t)le16(bytes + 39 + table * 128 + slot * 2);
    map->door_by_cell = malloc((size_t)width * height * sizeof(*map->door_by_cell));
    map->doors = door_count ? calloc(door_count, sizeof(*map->doors)) : NULL;
    map->events = event_count ? calloc(event_count, sizeof(*map->events)) : NULL;
    map->event_columns = calloc(width + 1, sizeof(*map->event_columns));
    if (!map->door_by_cell || (door_count && !map->doors)
        || (event_count && !map->events) || !map->event_columns) {
        gd_free_map(map); return fail(game, "Out of memory for map records");
    }
    for (unsigned cell = 0; cell < width * height; ++cell) map->door_by_cell[cell] = -1;
    cursor = door_start;
    unsigned event_index = 0;
    for (unsigned column = 0; column < width; ++column) {
        map->event_columns[column] = event_index;
        unsigned count = le16(bytes + cursor);
        cursor += 2;
        for (unsigned record = 0; record < count; ++record, cursor += 10) {
            if (bytes[cursor] != 1) {
                GdCellEvent *event = &map->events[event_index++];
                event->record_offset = (uint32_t)cursor;
                memcpy(event->raw, bytes + cursor, sizeof(event->raw));
                continue;
            }
            unsigned x = bytes[cursor + 5], y = bytes[cursor + 4];
            unsigned cell = y * width + x;
            if (map->door_by_cell[cell] != -1) {
                gd_free_map(map); return fail(game, "Duplicate original door coordinates");
            }
            GdDoor *door = &map->doors[map->door_count];
            door->record_offset = (uint32_t)cursor;
            memcpy(door->raw, bytes + cursor, sizeof(door->raw));
            door->x = x; door->y = y; door->initial_closedness = door->raw[6];
            map->door_by_cell[cell] = (int32_t)map->door_count++;
        }
    }
    map->event_columns[width] = event_index;
    map->plane_overrides = calloc((size_t)width*height, sizeof(*map->plane_overrides));
    if (!map->plane_overrides) { gd_free_map(map); return fail(game, "Out of memory for map surfaces"); }
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            const GdCellEvent *event = gd_cell_event(map, (int)x, (int)y);
            const uint8_t *row = event ? event->raw : NULL;
            if (!row || (row[0] == 3 && !(row[1] & 8)) || !(row[1] & 0x10)
                || gd_plane_resource(game, row[9]) == UINT_MAX || gd_door_index(map, x, y) >= 0) continue;
            map->plane_overrides[y*width+x] = (row[1] & 0x20) ? -(row[9]+1) : row[9]+1;
        }
    }
    if (!gd_load_placements(game, map, bytes, section_offsets, (const unsigned[]){0x28a, 0x28e, 0x28c})) {
        gd_free_map(map);
        return false;
    }
    return true;
}

int gd_door_index(const GdMap *map, int x, int y) {
    if (!map->door_by_cell || x < 0 || y < 0 || x >= (int)map->width || y >= (int)map->height)
        return -1;
    return (int)map->door_by_cell[(size_t)y * map->width + (unsigned)x];
}

const GdCellEvent *gd_cell_event(const GdMap *map, int x, int y) {
    if (!map->event_columns || x < 0 || y < 0 || x >= (int)map->width || y >= (int)map->height)
        return NULL;
    for (unsigned i = map->event_columns[x]; i < map->event_columns[x + 1]; ++i) {
        const GdCellEvent *event = &map->events[i];
        if (!event->raw[0] && !(event->raw[1] & 0x10)) break;
        if (event->raw[4] == y) return event;
    }
    return NULL;
}

bool gd_switch_texel(const GameData *game, unsigned texture, unsigned u, unsigned v) {
    /* Inclusive wall texture hit boxes, in UV order (CODE.2 D+0xd734). */
    const OriginalSwitchBounds *bounds = game->original.switch_bounds;
    for (unsigned i = 0; i < sizeof(game->original.switch_bounds)/sizeof(*bounds); ++i) {
        if (texture != bounds[i].base && texture != bounds[i].base+1) continue;
        return u >= bounds[i].u0 && u <= bounds[i].u1 && v >= bounds[i].v0 && v <= bounds[i].v1;
    }
    return false;
}

bool gd_area_actions(const GameData *game, unsigned level, unsigned group,
                     const uint8_t **actions, unsigned *count) {
    const uint8_t *bytes;
    size_t size;
    if (!gd_entry(&game->levels, level, &bytes, &size) || size < 29) return false;
    size_t start = le32(bytes + 21), end = le32(bytes + 25);
    if (start > end || end > size || group >= (end-start)/26) return false;
    const uint8_t *record = bytes + start + group*26;
    if (record[0] > 5) return false;
    *count = record[0];
    *actions = record + 1;
    return true;
}

void gd_free_map(GdMap *map) {
    free(map->cells); free(map->doors); free(map->door_by_cell);
    free(map->plane_overrides);
    free(map->stone_faces);
    free(map->events); free(map->event_columns);
    free(map->placements);
    memset(map, 0, sizeof(*map));
}

unsigned gd_map_palette(const GameData *game, unsigned index) {
    /* Recovered per-level rendering rules from the inspected CODE.2.
       Unknown levels fall back to palette four. */
    return index < sizeof(game->original.map_palettes) ? game->original.map_palettes[index] : 4;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *bytes, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
    }
    return crc;
}

bool gd_verify(GameData *game, FILE *report) {
    uint32_t image_crc = 0xffffffffu, texture_crc = 0xffffffffu, map_crc = 0xffffffffu;
    uint32_t door_crc = 0xffffffffu;
    uint32_t placement_crc = 0xffffffffu;
    uint64_t image_bytes = 0, texture_bytes = 0;
    unsigned doors = 0, active_doors = 0, interactive_doors = 0;
    unsigned placements[GD_PLACEMENT_KIND_COUNT] = {0}, out_of_bounds_placements = 0;
    unsigned references[GD_PLACEMENT_KIND_COUNT] = {0};
    unsigned nonempty[GD_PLACEMENT_KIND_COUNT] = {0};
    unsigned in_bounds[GD_PLACEMENT_KIND_COUNT] = {0};
    for (unsigned i = 0; i < game->image_count; ++i) {
        uint8_t *pixels = NULL; unsigned w, h;
        if (!gd_decode_image(game, i, &pixels, &w, &h)) return false;
        size_t size = (size_t)w * h;
        image_crc = crc32_update(image_crc, pixels, size); image_bytes += size; free(pixels);
    }
    for (unsigned i = 0; i < game->resources[4].count; ++i) {
        uint8_t *pixels = NULL; unsigned w, h;
        if (!gd_decode_texture(game, i, &pixels, &w, &h)) return false;
        size_t size = (size_t)w * h;
        texture_crc = crc32_update(texture_crc, pixels, size); texture_bytes += size; free(pixels);
    }
    for (unsigned i = 0; i < game->levels.count; ++i) {
        GdMap map;
        if (!gd_load_map(game, i, &map)) return false;
        for (unsigned cell = 0; cell < map.width * map.height; ++cell) {
            uint8_t raw[2] = {(uint8_t)map.cells[cell], (uint8_t)(map.cells[cell] >> 8)};
            map_crc = crc32_update(map_crc, raw, 2);
        }
        doors += map.door_count;
        for (unsigned record = 0; record < map.door_count; ++record) {
            const GdDoor *door = &map.doors[record];
            uint8_t identity[8] = {
                (uint8_t)i, (uint8_t)(i >> 8), (uint8_t)(i >> 16), (uint8_t)(i >> 24),
                (uint8_t)door->record_offset, (uint8_t)(door->record_offset >> 8),
                (uint8_t)(door->record_offset >> 16), (uint8_t)(door->record_offset >> 24)
            };
            door_crc = crc32_update(door_crc, identity, sizeof(identity));
            door_crc = crc32_update(door_crc, door->raw, sizeof(door->raw));
            uint16_t cell = map.cells[door->y * map.width + door->x];
            if ((cell & 0x80) && (cell & 63)) {
                ++active_doors;
                if ((door->raw[1] & 3) == 1 && (door->raw[1] & 4)
                    && !(door->raw[1] & 0x40) && door->raw[7] == 0)
                    ++interactive_doors;
            }
        }
        for (unsigned record = 0; record < map.placement_count; ++record) {
            const GdPlacement *placement = &map.placements[record];
            uint32_t offset = placement->record_offset;
            uint8_t identity[9] = {
                (uint8_t)i, (uint8_t)(i >> 8), (uint8_t)(i >> 16), (uint8_t)(i >> 24),
                (uint8_t)offset, (uint8_t)(offset >> 8), (uint8_t)(offset >> 16), (uint8_t)(offset >> 24),
                (uint8_t)placement->kind
            };
            ++placements[placement->kind];
            if (!placement->in_bounds) ++out_of_bounds_placements;
            unsigned resource;
            if (gd_placement_sprite(game, placement, NULL, &resource)) {
                ++references[placement->kind];
                const GdSprite *sprite = gd_sprite(game, resource);
                if (sprite && sprite->has_pixels) {
                    ++nonempty[placement->kind];
                    if (placement->in_bounds) ++in_bounds[placement->kind];
                }
            }
            placement_crc = crc32_update(placement_crc, identity, sizeof(identity));
            placement_crc = crc32_update(placement_crc, placement->raw, sizeof(placement->raw));
        }
        gd_free_map(&map);
    }
    fprintf(report, "{\"images\":%u,\"image_bytes\":%llu,\"image_crc32\":\"%08x\","
            "\"textures\":%u,\"texture_bytes\":%llu,\"texture_crc32\":\"%08x\","
            "\"maps\":%u,\"map_crc32\":\"%08x\",\"palettes\":%u,"
            "\"doors\":%u,\"active_doors\":%u,\"interactive_doors\":%u,"
            "\"door_record_crc32\":\"%08x\",\"placements\":{\"npc\":%u,\"auxiliary\":%u,\"object\":%u},"
            "\"out_of_bounds_placements\":%u,\"placement_record_crc32\":\"%08x\","
            "\"npc_sprites\":{\"references\":%u,\"nonempty\":%u,\"in_bounds\":%u},"
            "\"object_sprites\":{\"references\":%u,\"nonempty\":%u,\"in_bounds\":%u},\"failures\":0}\n",
            game->image_count, (unsigned long long)image_bytes, image_crc ^ 0xffffffffu,
            game->resources[4].count, (unsigned long long)texture_bytes, texture_crc ^ 0xffffffffu,
            game->levels.count, map_crc ^ 0xffffffffu, game->palette_count,
            doors, active_doors, interactive_doors, door_crc ^ 0xffffffffu,
            placements[GD_PLACEMENT_NPC], placements[GD_PLACEMENT_AUXILIARY],
            placements[GD_PLACEMENT_OBJECT], out_of_bounds_placements, placement_crc ^ 0xffffffffu,
            references[GD_PLACEMENT_NPC], nonempty[GD_PLACEMENT_NPC], in_bounds[GD_PLACEMENT_NPC],
            references[GD_PLACEMENT_OBJECT], nonempty[GD_PLACEMENT_OBJECT], in_bounds[GD_PLACEMENT_OBJECT]);
    return true;
}

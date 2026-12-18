#include "stone_map.h"
#include <stdlib.h>
#include <string.h>

/* Stone Prophet retains the seven relative section pointers and placement
   fields. A face now stores four local texture IDs and events are 16 bytes. */
enum { GRID = 2113, RECORD = 16 };

static unsigned word(const uint8_t *p) {
    return p[0] | ((unsigned)p[1] << 8);
}

static bool reject(GameData *game, GdMap *map, const char *why) {
    gd_free_map(map);
    snprintf(game->error, sizeof(game->error), "Stone Prophet level: %s", why);
    return false;
}

static bool load_columns(GdMap *map, const uint8_t *bytes, size_t start, size_t end) {
    size_t cursor = start;
    unsigned events = 0;
    for (unsigned x = 0; x < map->width; ++x) {
        map->event_columns[x] = events;
        if (end - cursor < 2) return false;
        unsigned count = word(bytes + cursor);
        cursor += 2;
        if (count > (end - cursor) / RECORD) return false;
        for (unsigned n = 0; n < count; ++n, cursor += RECORD) {
            const uint8_t *row = bytes + cursor;
            unsigned y = row[4];
            if (row[5] != x || y >= map->height) return false;
            if (row[0] == 1) {
                unsigned cell = y * map->width + x;
                if (map->door_by_cell[cell] != -1 || row[6] > 8) return false;
                map->door_by_cell[cell] = (int32_t)map->door_count;
                GdDoor *door = &map->doors[map->door_count++];
                door->record_offset = (uint32_t)cursor;
                door->x = x;
                door->y = y;
                door->initial_closedness = row[6];
                memcpy(door->raw, row, sizeof(door->raw));
            } else {
                /* Keep the common prefix. record_offset addresses the complete
                   row in the original entry for game-specific scripts. */
                GdCellEvent *event = &map->events[events++];
                event->record_offset = (uint32_t)cursor;
                memcpy(event->raw, row, sizeof(event->raw));
            }
        }
    }
    map->event_columns[map->width] = events;
    return cursor == end;
}

/* CODE.2 object 1 +0x4394c and +0x43cb4. The desert selects bank and
   LEVINFO row by the hit cell's X-major sector, not the camera sector.
   A row contains one height flag then 64 materials x 4 faces x 4 words.
   Object 2 +0x275a8 and +0x275e8 supply banks and reflected Y order. */
enum { PANELS = 1024, SECTOR_WORDS = PANELS + 1, ROW_BYTES = 2*PANELS + 1 };

static bool decode_faces(const GameData *game, GdMap *map, const uint8_t *row,
                         unsigned sector, unsigned bank) {
    static const unsigned disk_face[4] = {0, 3, 2, 1};
    uint16_t *out = map->stone_faces + sector*SECTOR_WORDS;
    out[PANELS] = row[0];
    for (unsigned slot = 0; slot < 64; ++slot) {
        for (unsigned face = 0; face < 4; ++face) {
            unsigned at = 16*slot + 4*face;
            for (unsigned i = 0; i < 4; ++i) {
                unsigned local = word(row + 1 + 32*slot + 8*disk_face[face] + 2*i);
                unsigned texture = game->stone_banks[bank] + local;
                if (texture >= game->plane_base) return false;
                out[at+i] = (uint16_t)texture;
            }
            if (!sector) map->materials[face][slot] = out[at];
        }
    }
    return true;
}

static bool load_faces(const GameData *game, GdMap *map, const uint8_t *bytes, unsigned index) {
    static const unsigned banks[16] = {4,4,4,4, 7,1,1,5, 1,9,1,6, 9,0,8,1};
    unsigned sectors = index == 41 ? 16 : 1;
    map->stone_faces = malloc(sectors * SECTOR_WORDS * sizeof(*map->stone_faces));
    if (!map->stone_faces) return false;
    if (sectors == 1) return decode_faces(game, map, bytes+38, 0, bytes[2094]);
    GdMedia media = {0};
    if (map->width != 256 || map->height != 256 || !gd_open_media(game, "LEVINFO", &media))
        return false;
    bool ok = media.size == 16*ROW_BYTES;
    for (unsigned i = 0; ok && i < sectors; ++i) {
        uint8_t row[ROW_BYTES];
        unsigned disk_sector = i ^ 12;
        ok = gd_read_media(&media, disk_sector*ROW_BYTES, row, sizeof(row))
          && decode_faces(game, map, row, i, banks[i]);
    }
    gd_close_media(&media);
    return ok;
}

static const uint16_t *faces_at(const GdMap *map, int x, int y) {
    if (!map->stone_faces || x < 0 || y < 0 || x >= (int)map->width || y >= (int)map->height)
        return NULL;
    unsigned sector = map->width == 256 && map->height == 256 ? 4*(x/64) + y/64 : 0;
    return map->stone_faces + sector*SECTOR_WORDS;
}

unsigned stone_texture(const GdMap *map, int x, int y, unsigned face, unsigned half, unsigned upper) {
    const uint16_t *panels = faces_at(map, x, y);
    if (!panels || face >= 4 || half > 1 || upper > 1) return 0;
    unsigned slot = map->cells[y*map->width+x] & 63;
    return panels[16*slot + 4*face + 2*upper + half];
}

bool stone_upper(const GdMap *map, int x, int y) {
    const uint16_t *panels = faces_at(map, x, y);
    return panels && !panels[PANELS];
}

bool stone_load_map(GameData *game, unsigned index, GdMap *map) {
    const uint8_t *bytes;
    size_t size, sections[7];
    memset(map, 0, sizeof(*map));
    if (!gd_entry(&game->levels, index, &bytes, &size) || size < GRID)
        return reject(game, map, "missing or truncated header");
    for (unsigned i = 0; i < 7; ++i) {
        const uint8_t *p = bytes + 1 + 4*i;
        sections[i] = word(p) | ((uint32_t)word(p+2) << 16);
        if (sections[i] > size || (i ? sections[i] < sections[i-1] : sections[i] != 29))
            return reject(game, map, "invalid section directory");
    }
    unsigned w = word(bytes + 30), h = word(bytes + 32);
    if (!w || !h || w > 256 || h > 256 || (index != 41 && w*h == 65536)
        || sections[1] != GRID + 2*w*h)
        return reject(game, map, "invalid grid dimensions");
    size_t span = sections[2] - sections[1];
    if (span < 2*w || (span-2*w) % RECORD || (span-2*w)/RECORD > w*h)
        return reject(game, map, "invalid column size");
    size_t records = (span-2*w)/RECORD;
    map->width = w;
    map->height = h;
    map->ceiling_slot = (int16_t)word(bytes + 34);
    map->floor_slot = (int16_t)word(bytes + 36);
    map->upper_height = bytes[38];
    map->sky_type = bytes[2093];
    map->sky_color = bytes[2101];
    map->floor_color = bytes[2102];
    map->music_track = bytes[2105];
    unsigned bank = bytes[2094];
    if (bank >= 11) return reject(game, map, "unknown texture bank");
    if (!load_faces(game, map, bytes, index))
        return reject(game, map, "invalid wall panels or missing LEVINFO");

    map->cells = malloc(w*h*sizeof(*map->cells));
    map->door_by_cell = malloc(w*h*sizeof(*map->door_by_cell));
    map->event_columns = calloc(w+1, sizeof(*map->event_columns));
    map->doors = records ? calloc(records, sizeof(*map->doors)) : NULL;
    map->events = records ? calloc(records, sizeof(*map->events)) : NULL;
    if (!map->cells || !map->door_by_cell || !map->event_columns ||
        (records && (!map->doors || !map->events)))
        return reject(game, map, "out of memory");
    for (unsigned i = 0; i < w*h; ++i) {
        map->cells[i] = (uint16_t)word(bytes + GRID + 2*i);
        map->door_by_cell[i] = -1;
    }
    if (!load_columns(map, bytes, sections[1], sections[2]))
        return reject(game, map, "malformed cell records");
    const unsigned counts[3] = {2058, 2062, 2060};
    if (!gd_load_placements(game, map, bytes, sections, counts)) {
        gd_free_map(map);
        return false;
    }
    return true;
}

bool stone_walkable(const GdMap *map, int x, int y) {
    if (x < 0 || y < 0 || x >= (int)map->width || y >= (int)map->height) return false;
    int door = gd_door_index(map, x, y);
    if (door >= 0) return map->doors[door].initial_closedness == 0;
    unsigned cell = map->cells[y*map->width+x];
    /* CODE.2 +0x3f200 and +0x3f385 let the player pass through 0x800.
       The current cell temporarily loses its material at +0x3f950. */
    return !(cell & 63) || (cell & 0x800);
}

bool stone_transition(const GdMap *map, int x, int y, unsigned *level, int *to_x, int *to_y) {
    const GdCellEvent *event = gd_cell_event(map, x, y);
    if (!event || event->raw[0] != 9 || !(event->raw[1] & 4)) return false;
    *level = event->raw[6];
    *to_x = event->raw[7];
    *to_y = event->raw[8];
    return true;
}

bool stone_can_cross(const GameData *game, const GdMap *map, unsigned index, int x, int y) {
    return stone_crossing_open(game,map,index,x,y,false);
}

bool stone_crossing_open(const GameData *game, const GdMap *map, unsigned index, int x, int y, bool sealed_passage_open) {
    const GdCellEvent *event = gd_cell_event(map, x, y);
    const uint8_t *bytes;
    size_t size;
    if (!event || event->raw[0] != 9 || !(event->raw[1] & 4)
        || !gd_entry(&game->levels, index, &bytes, &size)
        || event->record_offset >= size || size - event->record_offset < RECORD)
        return false;
    /* CODE.2 +0x3efa4 checks flags 0x68 and 0x69 on both sides of
       the first passage, and 0x5b on the third. */
    if (!sealed_passage_open && ((index == 20 && x == 40 && y == 15)
        || (index == 2 && x == 1 && y == 20))) return false;
    if (index == 41 && x == 13 && y == 224) return false;
    /* +0x3fb96: altitude 0xd4 admits modes 0 and 2, 0x180 admits 1 and 2. */
    unsigned mode = bytes[event->record_offset + 10];
    return mode == 0 || mode == 2;
}

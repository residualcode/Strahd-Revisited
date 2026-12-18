#include "men_map.h"
#include <stdlib.h>
#include <string.h>

enum { GRID = 2113, EVENT_SIZE = 16 };
static unsigned u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }

void men_free_map(MenMap *m) {
    gd_free_map(&m->grid);
    memset(m, 0, sizeof(*m));
}

static bool load_columns(MenMap *m, size_t pos, size_t end) {
    const uint8_t *p = m->entry;
    GdMap *g = &m->grid;
    unsigned cells = g->width * g->height;
    if (end - pos < 2 * g->width || (end - pos - 2 * g->width) % EVENT_SIZE) return false;
    size_t count = (end - pos - 2 * g->width) / EVENT_SIZE;
    if (count > 65535) return false;
    g->event_columns = calloc(g->width + 1, sizeof(*g->event_columns));
    g->door_by_cell = malloc(cells * sizeof(*g->door_by_cell));
    if (!g->event_columns || !g->door_by_cell) return false;
    for (unsigned i = 0; i < cells; ++i) g->door_by_cell[i] = -1;
    if (!count) {
        /* Repeated 12x12 unused levels have stale data in the empty column area. */
        for (unsigned i = 0; i < g->width; ++i) if (u16(p + pos + 2*i)) return false;
        return true;
    }
    g->events = calloc(count, sizeof(*g->events));
    g->doors = calloc(count, sizeof(*g->doors));
    if (!g->events || !g->doors) return false;
    unsigned index = 0;
    for (unsigned x = 0; x < g->width; ++x) {
        g->event_columns[x] = index;
        if (end - pos < 2) return false;
        unsigned n = u16(p + pos);
        pos += 2;
        if (n > count - index || n > (end - pos) / EVENT_SIZE) return false;
        for (unsigned j = 0; j < n; ++j, pos += EVENT_SIZE) {
            const uint8_t *r = p + pos;
            unsigned y = r[4];
            if (r[5] != x || y >= g->height) return false;
            GdCellEvent *e = &g->events[index++];
            e->record_offset = (uint32_t)pos;
            memcpy(e->raw, r, sizeof(e->raw));
            if (r[0] != 1) continue;
            unsigned cell = y*g->width + x;
            if (g->door_by_cell[cell] != -1 || r[6] > 8) return false;
            g->door_by_cell[cell] = (int32_t)g->door_count;
            GdDoor *door = &g->doors[g->door_count++];
            door->x = x;
            door->y = y;
            door->record_offset = (uint32_t)pos;
            door->initial_closedness = r[6];
            memcpy(door->raw, r, sizeof(door->raw));
        }
    }
    g->event_columns[g->width] = index;
    return pos == end;
}

bool men_load_map(MenData *d, int level, MenMap *m) {
    const uint8_t *p, *init;
    size_t len, n, s[7];
    memset(m, 0, sizeof(*m));
    if ((unsigned)level >= MEN_LEVELS ||
        !men_file(d, "INIT", &init, &n) || n < 72 ||
        !gd_entry(&men_game(d)->levels, level, &p, &len) || len < GRID) return false;
    for (int i = 0; i < 7; ++i) {
        s[i] = u32(p + 1 + 4*i);
        if (s[i] > len || (i && s[i] < s[i-1])) return false;
    }
    unsigned w = u16(p+30), h = u16(p+32);
    if (!w || !h || w > 512 || h > 512 || s[0] != 29 || s[1] != GRID + w*h*2 ||
        p[2094] >= 14 || s[6] - s[5] != 50 * 26) return false;
    m->actions = p + s[5];
    m->entry = p;
    m->level = level;
    m->altitude = 212;
    m->bank = p[2094];
    m->palette = 9 + m->bank;
    GdMap *g = &m->grid;
    g->width = w;
    g->height = h;
    g->ceiling_slot = (int16_t)u16(p + 34);
    g->floor_slot = (int16_t)u16(p + 36);
    int base = u16(init + 22);
    m->ceiling = g->ceiling_slot < 0 ? -1 : base + g->ceiling_slot;
    m->floor = g->floor_slot < 0 ? -1 : base + g->floor_slot;
    g->upper_height = p[38];
    g->sky_type = p[2093];
    g->sky_color = p[2100];
    g->floor_color = p[2101];
    g->music_track = p[2105];
    base = u16(init + 42 + 2*m->bank);
    m->wall_base=base;
    for (int tile = 0; tile < 64; ++tile)
        for (int side = 0; side < 4; ++side)
            for (int i = 0; i < 4; ++i)
                m->walls[tile][side][i] = base + u16(p + 39 + 32*tile + 8*side + 2*i);
    g->plane_overrides = calloc(w*h, sizeof(*g->plane_overrides));
    g->cells = malloc(w*h*sizeof(*g->cells));
    if (!g->cells || !g->plane_overrides || !load_columns(m, s[1], s[2]) ||
        !gd_load_placements(men_game(d), g, p, s, (const unsigned[]){2058,2062,2060})) {
        men_free_map(m);
        return false;
    }
    for (unsigned i = 0; i < g->event_columns[w]; ++i) {
        const uint8_t *r = g->events[i].raw;
        if (!r[0] && (r[1] & 16) && r[9] < 85)
            g->plane_overrides[r[4]*w + r[5]] = (int16_t)((r[1] & 32 ? -1 : 1)*(1 + u16(init+22) + r[9]));
    }
    for (unsigned i = 0; i < w*h; ++i) g->cells[i] = (uint16_t)u16(p + GRID + 2*i);
    return true;
}

int men_sprite_id(MenData *d, const GdPlacement *p) {
    const uint8_t *init, *def;
    size_t n, size;
    unsigned id = p->type_id;
    if (!men_file(d, "INIT", &init, &n) || n < 94) return -1;
    if (p->kind == GD_PLACEMENT_AUXILIARY) {
        if (id >= u16(init + 92) || n < 94 + (id+1)*10) return -1;
        return u16(init + 16) + u16(init + 94 + id*10) + p->frame_offset;
    }
    bool npc = p->kind == GD_PLACEMENT_NPC;
    unsigned stride = npc ? 88 : 65;
    if (!men_file(d, npc ? "NPCS.DAT" : "OBJECTS.DAT", &def, &size) ||
        size < 4 + (id+1)*stride || id >= u32(def)) return -1;
    return u16(init + (npc ? 14 : 18)) + u16(def + 4 + id*stride + (npc ? 20 : 40))
           + p->frame_offset;
}

static bool inside(const GdMap *g, int x, int y) {
    return (unsigned)x < g->width && (unsigned)y < g->height;
}

bool men_passable(const MenMap *m, int x, int y) {
    const GdMap *g = &m->grid;
    if (!inside(g,x,y)) return false;
    int i = gd_door_index(g,x,y);
    unsigned v = g->cells[y*g->width+x];
    /* The village has four material-less type 1 entries. DOS permits
       both continuous and centered crossing at X 43, Y 38. */
    if (i >= 0 && (v&63)) return !g->doors[i].initial_closedness;
    /* CODE.2 C+3374d restricts level 38 and 16 to event-marked cells. */
    if ((m->level == 38 || m->level == 16) && !(v & 0x1000)) return false;
    /* CODE.2 C+335bc. The web material varies by bank and area. */
    unsigned mat=v&63;
    if (m->passweb) {
        if (m->level==14 && mat==20) return true;
        if ((m->level==33 || m->level==35 || m->level==36) && mat==15) return true;
        if ((m->level==40 || m->level==53 || m->level==54) && mat==13) return true;
    }
    return !mat || (v & 0x800);
}

int men_wall(const MenMap *m, int x, int y, int face, int half, int upper) {
    const GdMap *g = &m->grid;
    if (!inside(g,x,y)) return -1;
    int i = gd_door_index(g,x,y);
    if (i >= 0 && !g->doors[i].initial_closedness) return -1;
    unsigned mat = g->cells[y*g->width+x] & 63;
    if (!mat || mat == 63) return -1;
    return m->walls[mat][face & 3][!!half + 2*!!upper];
}

const uint8_t *men_event(const MenMap *m, int x, int y, int type) {
    const GdMap *g = &m->grid;
    if (!inside(g,x,y)) return NULL;
    for (unsigned i = g->event_columns[x]; i < g->event_columns[x+1]; ++i) {
        const uint8_t *r = m->entry + g->events[i].record_offset;
        if (r[4] == y && r[0] == type) return r;
    }
    return NULL;
}

bool men_portal(const MenMap *m, int x, int y, int *level, int *tx, int *ty, int *degrees) {
    const uint8_t *r = men_event(m,x,y,8);
    /* Ground links only. Destination 99 needs travel logic outside LEVELS.DAT. */
    /* CODE.2 C+1c8ab sets enable on every original type 8 during load. */
    if (!r || r[6] >= MEN_LEVELS || m->altitude!=212) return false;
    if (r[10] && !(m->level==50 && r[6]==50 && r[10]==1)) return false;
    if (m->level==44) {
        for (int group=16;group<=23;group++) {
            const uint8_t *row=m->actions+26*group;
            if ((m->switches&(1ULL<<group)) && row[1]==1 && row[3]==x && row[2]==y)
                return false;
        }
    }
    *level = r[6];
    *tx = r[7];
    *ty = r[8];
    *degrees = (r[9] & 7)*45;
    return true;
}

/* CODE.2 C+3332c, C+29624. Grounded party at height 212 spans 172 units.
   C+1cf13 sets placement heights, C+23637 permits a rise of 172 units.
   Stacking can modify these initial intervals and remains unresolved. */
bool men_scenery_blocks(MenData *d, const MenMap *m, double x, double y) {
    const uint8_t *init;
    size_t n;
    if (!men_file(d,"INIT",&init,&n) || n < 94 + 222*10) return true;
    const GdMap *g=&m->grid;
    for (unsigned i=0;i<g->placement_count;i++) {
        const GdPlacement *p=&g->placements[i];
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->hidden ||
            !p->in_bounds || p->type_id>=222) continue;
        const uint8_t *r=init + 94 + 10*p->type_id;
        int radius=u16(r+2);
        if (radius<=1) continue;
        double dx=x*65536. - p->x_fixed, dy=y*65536. - p->y_fixed;
        if (dx < -radius || dx > radius || dy < -radius || dy > radius) continue;
        int top=u16(r+8)==191 ? (g->upper_height ? 21 : 211) : 0;
        int bottom=top-r[7];
        int high=m->altitude-212, low=high-172;
        if ((high < top && high > bottom) || (low < top && low > bottom) ||
            (top < high && top > low) || (bottom < high && bottom > low)) return true;
    }
    return false;
}

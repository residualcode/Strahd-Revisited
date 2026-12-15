#include "scene.h"
#include "door_geometry.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t colors[] = {
    0xff181925,0xff485269,0xff858eaa,0xffeff3ff,
    0xff9b343d,0xfff17778,0xff7a4c2d,0xffeeb554,
    0xff446446,0xff84b35a,0xff21516a,0xff54b3ce,
    0xff573c82,0xffb783d4,0xffd9d2b6,0xffffffff
};

static bool read_line(FILE *file, char line[256], unsigned *number, char error[160]) {
    size_t length = 0;
    ++*number;
    int ch;
    while ((ch = fgetc(file)) != EOF && ch != '\n') {
        if (ch == 0 || length == 255) {
            snprintf(error, 160, "Line %u contains a NUL or exceeds 255 bytes", *number);
            return false;
        }
        line[length++] = (char)ch;
    }
    if (ferror(file)) { snprintf(error, 160, "Read error at line %u", *number); return false; }
    if (ch == EOF && !length) return false;
    if (length && line[length-1] == '\r') --length;
    line[length] = '\0';
    return true;
}

static bool identifier(const char *word) {
    return *word && strlen(word) < 32 &&
           strspn(word, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == strlen(word);
}

static bool parse_unsigned(const char *word, unsigned max, unsigned *out) {
    if (!*word || strspn(word,"0123456789") != strlen(word)) return false;
    unsigned long n = strtoul(word, NULL, 10);
    if (n > max) return false;
    *out = (unsigned)n;
    return true;
}

static bool parse_real(const char *word, double min, double max, double *out) {
    char *end;
    double n = strtod(word, &end);
    if (end == word || *end || !isfinite(n) || n < min || n > max) return false;
    *out = n;
    return true;
}

static int sprite_index(const Scene *scene, const char *id) {
    for (unsigned i = 0; i < scene->sprite_count; ++i)
        if (!strcmp(scene->sprites[i].id,id)) return (int)i;
    return -1;
}

static int object_index(const Scene *scene, const char *id) {
    for (unsigned i = 0; i < scene->object_count; ++i)
        if (!strcmp(scene->objects[i].id,id)) return (int)i;
    return -1;
}

static bool add_sprite(Scene *scene, FILE *file, char **args, unsigned *number, char error[160]) {
    unsigned width, height;
    if (scene->sprite_count == SCENE_MAX_SPRITES || !identifier(args[1])
        || sprite_index(scene,args[1]) >= 0 || !parse_unsigned(args[2],64,&width) || !width
        || !parse_unsigned(args[3],64,&height) || !height) return false;
    SceneSprite *sprite = &scene->sprites[scene->sprite_count++];
    strcpy(sprite->id,args[1]); sprite->width = width; sprite->height = height;
    sprite->pixels = calloc((size_t)width*height,sizeof(*sprite->pixels));
    if (!sprite->pixels) { snprintf(error,160,"Out of memory for sprite pixels"); return false; }
    for (unsigned y = 0; y < height; ++y) {
        char row[256];
        if (!read_line(file,row,number,error) || strlen(row) != width) return false;
        for (unsigned x = 0; x < width; ++x) {
            const char digits[] = "0123456789abcdef";
            if (row[x] == '.') continue;
            const char *index = strchr(digits,row[x]);
            if (!index) return false;
            sprite->pixels[y*width+x] = colors[index-digits];
        }
    }
    return true;
}

static bool add_object(Scene *scene, char **args) {
    SceneObject object = {0};
    int sprite = sprite_index(scene,args[3]);
    if (scene->object_count == SCENE_MAX_OBJECTS || !identifier(args[1])
        || object_index(scene,args[1]) >= 0 || sprite < 0
        || !parse_unsigned(args[2],65535,&object.area)
        || !parse_real(args[4],0,512,&object.x) || !parse_real(args[5],0,512,&object.y)
        || !parse_real(args[6],0.05,4,&object.height)) return false;
    if (!strcmp(args[7],"item")) object.portable = true;
    else if (strcmp(args[7],"prop")) return false;
    strcpy(object.id,args[1]); object.sprite = (unsigned)sprite;
    scene->objects[scene->object_count++] = object;
    return true;
}

static bool add_lock(Scene *scene, char **args) {
    SceneLock lock;
    int key = object_index(scene,args[4]);
    if (scene->lock_count == SCENE_MAX_LOCKS || key < 0 || !scene->objects[key].portable
        || !parse_unsigned(args[1],65535,&lock.area) || !parse_unsigned(args[2],511,&lock.x)
        || !parse_unsigned(args[3],511,&lock.y)) return false;
    for (unsigned i = 0; i < scene->lock_count; ++i) {
        const SceneLock *existing = &scene->locks[i];
        if (existing->area == lock.area && existing->x == lock.x && existing->y == lock.y)
            return false;
    }
    lock.key = (unsigned)key;
    scene->locks[scene->lock_count++] = lock;
    return true;
}

static bool validate_positions(const Scene *scene, GameData *game, char error[160]) {
    GdMap map = {0};
    unsigned loaded = UINT32_MAX;
    for (unsigned i = 0; i < scene->object_count + scene->lock_count; ++i) {
        bool is_object = i < scene->object_count;
        const SceneObject *object = is_object ? &scene->objects[i] : NULL;
        const SceneLock *lock = is_object ? NULL : &scene->locks[i-scene->object_count];
        unsigned area = is_object ? object->area : lock->area;
        unsigned x = is_object ? (unsigned)object->x : lock->x;
        unsigned y = is_object ? (unsigned)object->y : lock->y;
        if (area != loaded) {
            gd_free_map(&map);
            if (!gd_load_map(game,area,&map)) {
                snprintf(error,160,"Cannot load scene area %u",area);
                return false;
            }
            loaded = area;
        }
        bool valid = x < map.width && y < map.height;
        if (valid) {
            uint16_t cell = map.cells[y*map.width+x];
            int door = gd_door_index(&map,(int)x,(int)y);
            valid = is_object ? !(cell & 63) : door >= 0 && (cell & 0x80) && (cell & 63)
                && door_record_manual(map.doors[door].raw);
        }
        if (!valid) {
            snprintf(error,160,"%s at area %u (%u,%u) must be on %s",
                     is_object ? object->id : "Lock",area,x,y,
                     is_object ? "a floor tile" : "an operable door");
            gd_free_map(&map);
            return false;
        }
    }
    gd_free_map(&map);
    return true;
}

bool scene_load(Scene *scene, GameData *game, const char *path, char error[160]) {
    error[0] = '\0';
    FILE *file = fopen(path,"rb");
    if (!file) { snprintf(error,160,"Cannot open scene file"); return false; }
    Scene next = {0};
    unsigned number = 0;
    bool header = false;
    char line[256];
    while (read_line(file,line,&number,error)) {
        char *comment = strchr(line,'#');
        if (comment) *comment = '\0';
        char *args[9];
        unsigned count = 0;
        for (char *word = strtok(line," \t"); word && count < 9; word = strtok(NULL," \t"))
            args[count++] = word;
        if (!count) continue;
        bool ok = false;
        if (!header) {
            ok = count == 2 && !strcmp(args[0],"scene") && !strcmp(args[1],"1");
            header = ok;
        } else if (count == 4 && !strcmp(args[0],"sprite")) {
            ok = add_sprite(&next,file,args,&number,error);
        } else if (count == 8 && !strcmp(args[0],"object")) {
            ok = add_object(&next,args);
        } else if (count == 5 && !strcmp(args[0],"lock")) {
            ok = add_lock(&next,args);
        }
        if (!ok) {
            if (!*error) snprintf(error,160,"Invalid scene declaration or sprite row at line %u",number);
            break;
        }
    }
    fclose(file);
    if (!header && !*error) snprintf(error,160,"Missing scene 1 header");
    if (*error || !validate_positions(&next,game,error)) {
        scene_free(&next);
        return false;
    }
    *scene = next;
    return true;
}

void scene_free(Scene *scene) {
    for (unsigned i = 0; i < scene->sprite_count; ++i) free(scene->sprites[i].pixels);
    memset(scene,0,sizeof(*scene));
}

bool scene_pickup(Scene *scene, unsigned index, unsigned area) {
    if (index >= scene->object_count || scene->inventory_count >= SCENE_INVENTORY_CAPACITY)
        return false;
    SceneObject *object = &scene->objects[index];
    if (object->held || !object->portable || object->area != area) return false;
    scene->inventory[scene->inventory_count++] = index;
    object->held = true;
    return true;
}

bool scene_drop(Scene *scene, unsigned slot, unsigned area, double x, double y) {
    if (slot >= scene->inventory_count || !isfinite(x) || !isfinite(y)) return false;
    SceneObject *object = &scene->objects[scene->inventory[slot]];
    object->held = false; object->area = area; object->x = x; object->y = y;
    --scene->inventory_count;
    for (unsigned i = slot; i < scene->inventory_count; ++i)
        scene->inventory[i] = scene->inventory[i+1];
    return true;
}

const SceneObject *scene_missing_key(const Scene *scene, unsigned area, unsigned x, unsigned y) {
    for (unsigned i = 0; i < scene->lock_count; ++i) {
        const SceneLock *lock = &scene->locks[i];
        if (lock->area == area && lock->x == x && lock->y == y && !scene->objects[lock->key].held)
            return &scene->objects[lock->key];
    }
    return NULL;
}

typedef struct {
    const SceneSprite *authored;
    const GdSprite *original, *canopy;
    unsigned source_width, source_height;
    unsigned light_offset;
    bool reverse;
    double depth, lateral, anchor, texel_size;
} Billboard;

/* The DOS scaler subtracts 88/128 of the projected height from the
   vertical origin (C+0x36e51). Both draws use the same scale table. */
#define CANOPY_LIFT (88.0/128)

typedef struct {
    double left, step;
    unsigned width;
    const uint16_t *indices;
    const uint32_t *rgba;
    bool reverse;
} BillboardRow;

SceneSlope scene_slope(const SceneCamera *camera, double screen_y) {
    double up = (camera->height * 0.5 - screen_y) / scene_vertical_focal(camera);
    double cosine = cos(camera->pitch), sine = sin(camera->pitch);
    return (SceneSlope){cosine - up*sine, sine + up*cosine};
}

/* Standalone directional scenery. Multi-part groups (C+0x2b300), tree
   pairs and animated definitions have separate pose/heading rules. */
static bool directional_prop(const GameData *game, unsigned type) {
    const uint8_t *row = game->scenery + type*7;
    return (type < 2 || type > 31) && (type < 60 || type > 67)
        && row[5] == 1 && (row[4] == 8 || row[4] == 16);
}

static unsigned prop_frame(const GdPlacement *p, const SceneCamera *camera, unsigned directions) {
    /* C+0x33509, 0x35798 and 0x2b3c2 use the projected centre in the
       original 256-column view. SINTAB focal length 175, eye setback
       0x5700 minus the sprite bias 0x2000, eight columns per degree.
       Native screen-right is DOS screen-left for the same map heading. */
    const double radians = 3.14159265358979323846/180;
    int yaw = (int)lround(remainder(camera->yaw, 360*radians)/radians);
    double c = cos(yaw*radians), s = sin(yaw*radians);
    double x = p->x_fixed/65536.0-camera->x, y = p->y_fixed/65536.0-camera->y;
    double forward = x*c+y*s, lateral = y*c-x*s;
    int heading = yaw-270+45*(p->raw[10]&7);
    if (forward > 0) {
        double offset = 175*lateral/(forward+0x3700/65536.0);
        /* Native pitch can expose the edge of a prop beyond the DOS field. */
        heading += (int)fmax(-128, fmin(127, offset))/8;
    }
    int angle = (heading+720+(directions == 16 ? 11 : 22))%360;
    return directions == 16 ? (unsigned)(angle*10/225)%8 : (unsigned)angle/45;
}

bool scene_resource(const GameData *game, const GdPlacement *placement, const SceneCamera *camera,
                    unsigned *definition, unsigned *selected) {
    unsigned resource;
    if (!gd_placement_sprite(game, placement, definition, &resource)) return false;
    if (placement->kind == GD_PLACEMENT_AUXILIARY && directional_prop(game, placement->type_id)) {
        resource += prop_frame(placement, camera, game->scenery[placement->type_id*7+4]);
    } else if (placement->kind == GD_PLACEMENT_AUXILIARY) {
        double x = placement->x_fixed/65536.0, y = placement->y_fixed/65536.0;
        /* INIT byte 4 is the directional frame count. The placement byte starts at pose zero. */
        unsigned directions = game->scenery[placement->type_id*7+4];
        double pose = atan2(camera->y-y, camera->x-x)/6.283185307179586 - 0.25
            + (placement->raw[10] & 7u)/8.0;
        pose -= floor(pose);
        if (directions == 2) resource += (unsigned)floor(pose*8 + 0.5) & 1u;
        if (directions == 8) resource += (unsigned)floor(pose*8 + 0.5) % 8;
        if (directions == 16) {
            /* C+0x2b437..0x2b528 selects 16 sectors from just eight frames.
               The second half repeats, except for the reflected tree bank. */
            unsigned sector = ((unsigned)(pose*360)+11)%360*10/225;
            bool tree = placement->type_id >= 60 && placement->type_id <= 67;
            resource += tree && sector >= 8 ? 15-sector : sector%8;
        }
    }
    if (resource >= game->resources[3].count) return false;
    *selected = resource;
    return true;
}

static bool billboard_for(const Scene *scene, unsigned area, const SceneCamera *camera,
                          GameData *game, const GdMap *map, unsigned index,
                          double dx, double dy, Billboard *bill) {
    double x, y, height, origin;
    *bill = (Billboard){0};
    if (index < scene->object_count) {
        const SceneObject *object = &scene->objects[index];
        if (object->held || object->area != area) return false;
        x = object->x; y = object->y; height = object->height;
        bill->authored = &scene->sprites[object->sprite];
        bill->source_width = bill->authored->width;
        bill->source_height = bill->authored->height;
        origin = bill->source_width * 0.5;
    } else {
        const GdPlacement *placement = &map->placements[index - scene->object_count];
        if (!placement->in_bounds || placement->hidden) return false;
        x = placement->x_fixed / 65536.0;
        y = placement->y_fixed / 65536.0;
        if ((x-camera->x)*dx+(y-camera->y)*dy <= 0.025) return false;
        unsigned definition, resource;
        if (!scene_resource(game, placement, camera, &definition, &resource)) return false;
        if (placement->kind == GD_PLACEMENT_NPC)
            bill->light_offset = gd_npc_light_offset(game, definition);
        if (placement->kind == GD_PLACEMENT_AUXILIARY) {
            /* Keep chair fronts and table edges facing the same world direction
               as the selected DOS view in our opposite horizontal basis. */
            bill->reverse = directional_prop(game, definition);
            if (placement->type_id >= 60 && placement->type_id <= 67) {
                const GdSprite *canopy = gd_sprite(game, resource+8);
                if (canopy && canopy->has_pixels) bill->canopy = canopy;
            }
        }
        bill->original = gd_sprite(game, resource);
        if (!bill->original || !bill->original->has_pixels) return false;
        bill->source_width = bill->original->width;
        bill->source_height = GD_SPRITE_ROWS;
        origin = bill->original->anchor_x;
        if (bill->reverse) origin = bill->source_width-origin;
        height = 1.5; /* Original 128-row canvas at the native wall height. */
    }
    x -= camera->x; y -= camera->y;
    bill->depth = x*dx+y*dy;
    if (bill->depth <= 0.025) return false;
    bill->texel_size = height / bill->source_height;
    bill->lateral = -x*dy+y*dx;
    bill->anchor = origin;
    return true;
}

static unsigned object_limit(const Scene *scene, const GameData *game, const GdMap *map) {
    return scene->object_count + (game && map && game->sprite_bases_available ? map->placement_count : 0);
}

static double screen_height(const SceneCamera *camera, const Billboard *bill, double z) {
    double relative = z - camera->eye_height;
    double sine = sin(camera->pitch), cosine = cos(camera->pitch);
    double depth = bill->depth*cosine + relative*sine;
    double up = relative*cosine - bill->depth*sine;
    if (depth <= 0) return up > 0 ? -INFINITY : INFINITY;
    return camera->height*0.5 - scene_vertical_focal(camera)*up/depth;
}

static bool billboard_row(const SceneCamera *camera, const Billboard *bill, SceneSlope slope,
                          bool upper, BillboardRow *row) {
    if (slope.forward <= 0) return false;
    double distance = bill->depth / slope.forward;
    double z = camera->eye_height + slope.rise*distance;
    double base_height = bill->source_height*bill->texel_size;
    const GdSprite *original = bill->original;
    double anchor = bill->anchor, texel_height = bill->texel_size;
    unsigned width = bill->source_width;
    if (upper) {
        z -= base_height*CANOPY_LIFT;
        original = bill->canopy;
        anchor = original->anchor_x;
        width = original->width;
    }
    double v = bill->source_height - z/texel_height;
    if (v < 0 || v >= bill->source_height) return false;
    double scale = camera->focal / distance;
    size_t first = (size_t)v*width;
    *row = (BillboardRow){
        camera->width*0.5 + scale*(bill->lateral-anchor*bill->texel_size),
        scale*bill->texel_size, width,
        original ? original->texels+first : NULL,
        original ? NULL : bill->authored->pixels+first, bill->reverse
    };
    return true;
}

static unsigned billboard_texel(const BillboardRow *row, unsigned x) {
    if (row->indices) return row->indices[row->reverse ? row->width-1-x : x];
    uint32_t texel = row->rgba[x];
    return texel >> 24 ? texel : 0;
}

static uint16_t billboard_light(const Billboard *bill, const uint16_t *light) {
    if (!light || !bill->original || bill->depth < 0.46875) return 0;
    /* DOS sprite size at C+0x35850, then the paired shade lookup at C+0x36d63.
       Preserve native projection and apply the original lookup at its depth. */
    unsigned depth_8_8 = (unsigned)((bill->depth-0.125)*256);
    unsigned height = (700u*256) / depth_8_8;
    unsigned index = (height & ~7u)/2 + bill->light_offset;
    if (index > SCENE_LIGHT_MAX) return 0;
    return light[index] > 0x0808 ? 0x0808 : light[index];
}

SceneHit scene_pick_at(const Scene *scene, unsigned area, const SceneCamera *camera,
                       GameData *game, const GdMap *map, double forward_limit, double x, double y) {
    double dx = cos(camera->yaw), dy = sin(camera->yaw);
    SceneSlope slope = scene_slope(camera, y);
    unsigned total = object_limit(scene, game, map);
    SceneHit hit = {SCENE_HIT_NONE, 0};
    double nearest = forward_limit;
    for (unsigned i = 0; i < total; ++i) {
        Billboard bill;
        if (!billboard_for(scene, area, camera, game, map, i, dx, dy, &bill)
            || bill.depth >= forward_limit || bill.depth > nearest) continue;
        bool opaque = false;
        for (int upper = 0; upper <= (bill.canopy != NULL); ++upper) {
            BillboardRow row;
            if (!billboard_row(camera, &bill, slope, upper, &row)) continue;
            double u = (x-row.left)/row.step;
            if (u >= 0 && u < row.width && billboard_texel(&row, (unsigned)u)) {
                opaque = true;
                break;
            }
        }
        if (!opaque) continue;
        hit = i < scene->object_count ? (SceneHit){SCENE_HIT_AUTHORED, i}
                                     : (SceneHit){SCENE_HIT_ORIGINAL, i - scene->object_count};
        nearest = bill.depth;
    }
    return hit;
}

SceneHit scene_pick(const Scene *scene, unsigned area, const SceneCamera *camera,
                    GameData *game, const GdMap *map, double forward_limit) {
    return scene_pick_at(scene, area, camera, game, map, forward_limit,
                         camera->width/2+0.5, camera->height/2+0.5);
}

void scene_draw_frame(const Scene *scene, unsigned area, const SceneCamera *camera,
                uint32_t *pixels, size_t stride, const SceneOccluder *walls,
                const float *pitched_depth, GameData *game, const GdMap *map, unsigned palette,
                const uint16_t light[SCENE_LIGHT_MAX+1],
                SceneWorkspace *workspace, float *surface_depth) {
    unsigned total = object_limit(scene, game, game && palette < game->palette_count ? map : NULL);
    Billboard local[SCENE_MAX_OBJECTS];
    Billboard *sorted = local;
    if (total > SCENE_MAX_OBJECTS) {
        if (workspace && workspace->capacity < total) {
            void *larger = realloc(workspace->storage, (size_t)total*sizeof(*sorted));
            if (larger) {
                workspace->storage = larger;
                workspace->capacity = total;
            }
        }
        if (!workspace) sorted = malloc((size_t)total*sizeof(*sorted));
        else if (workspace->capacity >= total) sorted = workspace->storage;
        else sorted = NULL;
        if (!sorted) { sorted = local; total = SCENE_MAX_OBJECTS; }
    }
    unsigned count = 0;
    double dx = cos(camera->yaw), dy = sin(camera->yaw);
    for (unsigned i = 0; i < total; ++i) {
        Billboard bill;
        if (!billboard_for(scene, area, camera, game, map, i, dx, dy, &bill)) continue;
        if (workspace && workspace->replacement && i>=scene->object_count
            && i-scene->object_count==workspace->placement && bill.original) {
            bill.original=workspace->replacement;
            bill.source_width=bill.original->width;
            bill.source_height*=3;
            bill.anchor=bill.original->anchor_x;
            bill.texel_size/=3;
        }
        unsigned j = count++;
        while (j && sorted[j-1].depth < bill.depth) { sorted[j] = sorted[j-1]; --j; }
        sorted[j] = bill;
    }
    for (unsigned i = 0; i < count; ++i) {
        const Billboard *bill = &sorted[i];
        double height = bill->source_height*bill->texel_size;
        double top = screen_height(camera, bill, height*(bill->canopy ? 1+CANOPY_LIFT : 1));
        double bottom = screen_height(camera, bill, 0);
        if (top >= camera->height || bottom <= 0) continue;
        int y0 = (int)fmax(0, ceil(top-0.5));
        int y1 = (int)fmin(camera->height, ceil(bottom-0.5));
        uint16_t shades = billboard_light(bill, light);
        uint16_t flipped = (uint16_t)((shades << 8) | (shades >> 8));
        /* Upper draw precedes the base, including their transparent overlap. */
        for (int upper = bill->canopy != NULL; upper >= 0; --upper)
        for (int y = y0; y < y1; ++y) {
            BillboardRow row;
            if (!billboard_row(camera, bill, scene_slope(camera, y+0.5), upper, &row)) continue;
            if (row.left >= camera->width || row.left+row.step*row.width <= 0) continue;
            int x0 = (int)fmax(0, ceil(row.left-0.5));
            int x1 = (int)fmin(camera->width, ceil(row.left+row.step*row.width-0.5));
            unsigned shift = ((y*256/camera->height) & 1)*8;
            for (int x = x0; x < x1; ++x) {
                if (pitched_depth && bill->depth >= pitched_depth[(size_t)y*camera->width+x]) continue;
                if (walls && bill->depth >= walls[x].depth && y >= walls[x].top && y < walls[x].bottom)
                    continue;
                double u = (x+0.5-row.left)/row.step;
                if (u < 0 || u >= row.width) continue;
                unsigned texel = billboard_texel(&row, (unsigned)u);
                if (!texel) continue;
                if (row.indices) {
                    /* The SINTAB scaler subtracts both shade bytes from a duplicated
                       index. Odd columns swap the pair before subtraction. */
                    unsigned pair = ((x*256/camera->width) & 1) ? flipped : shades;
                    uint16_t indices = (uint16_t)((texel & 255)*257-pair);
                    unsigned face = texel >> 9;
                    texel = game->palettes[palette][(indices >> shift) & 255];
                    if (face) {
                        unsigned gain = face==1 ? 320 : 204;
                        uint32_t lit = 0xff000000u;
                        for (unsigned b=0;b<=16;b+=8) {
                            unsigned v = ((texel>>b)&255)*gain/256;
                            lit |= (v>255?255:v)<<b;
                        }
                        texel=lit;
                    }
                }
                pixels[y*stride+x] = texel;
                if (surface_depth) surface_depth[(size_t)y*camera->width+x] = (float)bill->depth;
            }
        }
    }
    if (!workspace && sorted != local) free(sorted);
}

void scene_draw(const Scene *scene, unsigned area, const SceneCamera *camera,
                uint32_t *pixels, size_t stride, const SceneOccluder *walls,
                const float *pitched_depth, GameData *game, const GdMap *map, unsigned palette,
                const uint16_t light[SCENE_LIGHT_MAX+1]) {
    scene_draw_frame(scene,area,camera,pixels,stride,walls,pitched_depth,game,map,palette,light,NULL,NULL);
}


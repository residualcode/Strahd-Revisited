#include "scene.h"
#include "campaign.h"
#include "npc.h"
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
    uint32_t aura;
    unsigned phase;
    bool reverse;
    float foliage;
    int first, end;
    uint16_t shades;
    double depth, lateral, anchor, texel_size, width_scale, base;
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

/* Tree pairs and animated definitions have separate pose/heading rules. */
static bool directional_prop(const GameData *game, unsigned type) {
    const uint8_t *row = game->scenery + type*7;
    return (type < 60 || type > 67)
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
    double x = (int32_t)p->x_fixed /65536.0-camera->x, y = (int32_t)p->y_fixed /65536.0-camera->y;
    double forward = x*c+y*s, lateral = y*c-x*s;
    int heading = yaw-270+45*(p->raw[10]&7);
    if (forward > 0) {
        double offset = 175*lateral/(forward-camera->setback+0x3700/65536.0);
        /* Native pitch can expose the edge of a prop beyond the DOS field. */
        heading += (int)fmax(-128, fmin(127, offset))/8;
    }
    int angle = (heading+720+(directions == 16 ? 11 : 22))%360;
    return directions == 16 ? (unsigned)(angle*10/225)%8 : (unsigned)angle/45;
}

bool scene_resource(const GameData *game, const GdMap *map, unsigned index, const SceneCamera *camera,
                    unsigned *definition, unsigned *selected) {
    if (index >= map->placement_count) return false;
    const GdPlacement *placement = &map->placements[index];
    unsigned resource;
    if (!gd_placement_sprite(game, placement, definition, &resource)) return false;
    if (game->game_id == GD_STONE) {
        if (placement->kind==GD_PLACEMENT_AUXILIARY) {
            const uint8_t *row=game->scenery+10*placement->type_id;
            if (row[4]==8 || row[4]==16) {
                double angle=atan2(camera->y-placement->y_fixed/65536.,
                                   camera->x-placement->x_fixed/65536.);
                resource+=((unsigned)lround(angle*4/3.141592653589793)+placement->raw[10])&7;
            }
        }
        *selected = resource;
        return resource<game->resources[3].count;
    }
    if (placement->kind == GD_PLACEMENT_AUXILIARY && directional_prop(game, placement->type_id)) {
        /* C+2b300..2b430 groups types 2..31 in triplets. The middle
           and end pieces reuse the centre column and heading of the
           leader. Keep each piece's own position, art and pick mask. */
        unsigned type = placement->type_id;
        const GdPlacement *leader = placement;
        if (type >= 2 && type <= 31) {
            unsigned first = type - (type-2)%3;
            while (index && type != first) {
                const GdPlacement *part = &map->placements[--index];
                if (part->kind != GD_PLACEMENT_AUXILIARY || part->type_id < first
                    || part->type_id > first+2) break;
                if (part->type_id == first) {
                    leader = part;
                    break;
                }
            }
        }
        resource += prop_frame(leader, camera, game->scenery[type*7+4]);
    } else if (placement->kind == GD_PLACEMENT_AUXILIARY) {
        double x = (int32_t)placement->x_fixed /65536.0, y = (int32_t)placement->y_fixed /65536.0;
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
    unsigned resource=0;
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
        x = (int32_t)placement->x_fixed / 65536.0;
        y = (int32_t)placement->y_fixed / 65536.0;
        if (game->game_id == GD_STONE && hypot(x-camera->x,y-camera->y)>11) return false;
        if ((x-camera->x)*dx+(y-camera->y)*dy <= 0.025) return false;
        unsigned definition;
        if (!scene_resource(game, map, index - scene->object_count, camera, &definition, &resource)) return false;
        if (game->game_id != GD_STONE && placement->kind == GD_PLACEMENT_NPC)
            bill->light_offset = gd_npc_light_offset(game, definition);
        if (game->game_id != GD_STONE && placement->kind == GD_PLACEMENT_AUXILIARY) {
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
        bill->source_height = game->game_id == GD_STONE ? bill->original->rows : GD_SPRITE_ROWS;
        origin = bill->original->anchor_x;
        if (bill->reverse) origin = bill->source_width-origin;
        height = 1.5; /* Original 128-row canvas at the native wall height. */
    }
    x -= camera->x; y -= camera->y;
    bill->depth = x*dx+y*dy;
    if (bill->depth <= 0.025) return false;
    bill->width_scale=1;
    if (game && game->game_id == GD_STONE && bill->original) {
        const GdPlacement *p = &map->placements[index-scene->object_count];
        unsigned foot = p->kind == GD_PLACEMENT_NPC ? 192 : 128;
        height = bill->source_height / 256.0;
        bill->base = foot / 256.0 - height;
        bill->width_scale = 1.55;
        if (p->kind==GD_PLACEMENT_AUXILIARY) {
            /* INIT signed vertical displacement. A floor prop has
               -64 (128 rows) or 0 (192 rows). All +191 props start
               at row zero. Treat these as ceiling attachments. */
            const uint8_t *row=game->scenery+10*p->type_id;
            int lift=(int16_t)(row[8]+256*row[9]);
            bill->base=(lift==191 ? 192 : 192+lift)/256.0-height;
        }
        bill->lateral = x*dy-y*dx;
    } else if (camera->original_scale && bill->original) {
        /* C+357df biases sprite depth. C+36cf1 selects a 4-row step
           per eight height units, then removes one step in eight.
           Each step spans four *columns* too (SINTAB +102h), unlike
           a wall. Keep occlusion and reach at the actual actor plane. */
        SceneSpriteScale canvas=scene_sprite_scale(bill->depth,resource);
        if (!canvas.rows) return false;
        double unit=bill->depth*height/350;
        bill->base=camera->eye_height-(canvas.lift+canvas.rows/2+canvas.rows/8)*unit;
        height=canvas.rows*unit;
        bill->width_scale=2/1.5;
        bill->lateral=(-x*dy+y*dx)*bill->depth/(bill->depth-0.125);
    } else bill->lateral=-x*dy+y*dx;
    bill->texel_size = height / bill->source_height;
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

/* Use the occupied rows of the actual pose, including for low creatures.
   A killing blow still has a contact point after the placement is hidden. */
bool scene_impact(GameData *game, const GdPlacement *target, const SceneCamera *camera,
                  double *x, double *y, double *scale) {
    GdPlacement pose=*target;
    pose.hidden=false;
    GdMap map={.placements=&pose,.placement_count=1};
    Billboard bill;
    if (!billboard_for(&(Scene){0},0,camera,game,&map,0,cos(camera->yaw),sin(camera->yaw),&bill))
        return false;
    const GdSprite *sprite=bill.original;
    unsigned first=0, end=sprite->width*GD_SPRITE_ROWS;
    while (first<end && !sprite->texels[first]) ++first;
    while (end>first && !sprite->texels[end-1]) --end;
    if (first==end) return false;
    /* Aim at the upper torso, one third down the occupied span. */
    double row=(2*(first/sprite->width)+(end-1)/sprite->width+1)/3.;
    *y=screen_height(camera,&bill,bill.base+(GD_SPRITE_ROWS-row)*bill.texel_size);
    if (!isfinite(*y) || *y < -128 || *y > camera->height+128) return false;
    double forward=scene_slope(camera,*y).forward;
    *x=camera->width*.5+camera->focal*bill.lateral*forward/bill.depth;
    *scale=fmin(1.25,fmax(.4,1.35/bill.depth))*camera->height/384.;
    return *x>=-180 && *x<=camera->width+180;
}

static bool billboard_row(const SceneCamera *camera, const Billboard *bill, SceneSlope slope,
                          bool upper, BillboardRow *row) {
    if (slope.forward <= 0) return false;
    double distance = bill->depth / slope.forward;
    double z = camera->eye_height + slope.rise*distance - bill->base;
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
        camera->width*0.5 + scale*(bill->lateral-anchor*bill->texel_size*bill->width_scale),
        scale*bill->texel_size*bill->width_scale, width,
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

typedef struct {
    const Billboard *sorted;
    unsigned count;
    const SceneCamera *camera;
    uint32_t *pixels;
    size_t stride;
    const SceneOccluder *walls;
    const float *pitched_depth, *mist_edge;
    const uint32_t *palette;
    const uint32_t *tree_palette;
    const unsigned char *parity;
    float *surface_depth;
} SceneFrame;

/* Keep the original two integer truncations. Tree colour depends only
   on the palette entry, so the first can be done once per frame. */
static uint32_t tree_color(uint32_t color) {
    return (((color & 0xff0000u)*122 + (color & 0xffu)*150) >> 8 & 0xff00ffu)
         | (((color & 0xff00u)*150) >> 8 & 0xff00u);
}

static uint32_t blend_tree(uint32_t color, uint32_t back, unsigned alpha) {
    unsigned rb = 0xff00ff, g = 0xff00;
    return 0xff000000u | (((color & rb)*alpha + (back & rb)*(256-alpha)) >> 8 & rb)
                       | (((color & g)*alpha + (back & g)*(256-alpha)) >> 8 & g);
}

/* Bound the projected scan to the opaque span, with a guard pixel at
   both ends. The normal sampler still decides exact texel boundaries. */
static void trim_tree(const BillboardRow *row, int *x0, int *x1) {
    unsigned lo = 0, hi = row->width;
    while (lo < hi && !billboard_texel(row, lo)) ++lo;
    if (lo == hi) { *x1 = *x0; return; }
    while (!billboard_texel(row, hi-1)) --hi;
    *x0 = (int)fmax(*x0, floor(row->left+lo*row->step-0.5));
    *x1 = (int)fmin(*x1, ceil(row->left+hi*row->step+0.5));
}

static uint32_t aura_mix(uint32_t color,uint32_t aura,unsigned weight) {
    unsigned rb=((color&0xff00ff)*(256-weight)+(aura&0xff00ff)*weight)>>8;
    unsigned g=((color&0xff00)*(256-weight)+(aura&0xff00)*weight)>>8;
    return 0xff000000u|(rb&0xff00ff)|(g&0xff00);
}

static void draw_rows(const void *input, unsigned first, unsigned end) {
    const SceneFrame *frame = input;
    const SceneCamera *camera = frame->camera;
    const SceneOccluder *walls = frame->walls;
    const float *pitched_depth = frame->pitched_depth;
    float *surface_depth = frame->surface_depth;
    uint32_t *pixels = frame->pixels;
    size_t stride = frame->stride;
    /* The camera slope is shared by all layers crossing this scanline. */
    SceneSlope slopes[16];
    bool cache_slopes = end-first <= sizeof slopes/sizeof slopes[0];
    if (cache_slopes)
        for (unsigned y=first; y<end; ++y) slopes[y-first] = scene_slope(camera,y+0.5);
    for (unsigned i = 0; i < frame->count; ++i) {
        const Billboard *bill = &frame->sorted[i];
        if (bill->first >= (int)end || bill->end <= (int)first) continue;
        int y0 = bill->first > (int)first ? bill->first : (int)first;
        int y1 = bill->end < (int)end ? bill->end : (int)end;
        uint16_t shades = bill->shades;
        const uint32_t *colors = bill->foliage ? frame->tree_palette : frame->palette;
        unsigned near_alpha = (unsigned)(bill->foliage*240);
        unsigned far_alpha = (unsigned)(bill->foliage*112);
        uint16_t flipped = (uint16_t)((shades << 8) | (shades >> 8));
        /* Upper draw precedes the base, including their transparent overlap. */
        for (int upper = bill->canopy != NULL; upper >= 0; --upper)
        for (int y = y0; y < y1; ++y) {
            BillboardRow row;
            SceneSlope slope = cache_slopes ? slopes[y-first] : scene_slope(camera,y+0.5);
            if (!billboard_row(camera, bill, slope, upper, &row)) continue;
            if (row.left >= camera->width || row.left+row.step*row.width <= 0) continue;
            int halo=bill->aura==0x67caff ? 12 : bill->aura ? 6 : 0;
            int x0 = (int)fmax(0, ceil(row.left-0.5)-halo);
            int x1 = (int)fmin(camera->width, ceil(row.left+row.step*row.width-0.5)+halo);
            if (bill->foliage) trim_tree(&row, &x0, &x1);
            unsigned shift = ((y*256/camera->height) & 1)*8;
            const float *edge = bill->foliage ? frame->mist_edge : NULL;
            for (int x = x0; x < x1; ++x) {
                double u = (x+0.5-row.left)/row.step;
                unsigned texel=u>=0 && u<row.width ? billboard_texel(&row,(unsigned)u) : 0;
                if (!texel && !halo) continue;
                bool distant = edge && edge[x]>0 && bill->depth >= edge[x]-.001;
                if (!distant && pitched_depth && bill->depth >= pitched_depth[(size_t)y*camera->width+x]) continue;
                if (!distant && walls && bill->depth >= walls[x].depth && y >= walls[x].top && y < walls[x].bottom)
                    continue;
                if (!texel) {
                    /* Let light spill past the silhouette without writing depth.
                       Nearer sprites still overpaint it in the sorted pass. */
                    for (int d=1;d<=halo;++d) {
                        double left=u-d/row.step,right=u+d/row.step;
                        if ((left>=0 && left<row.width && billboard_texel(&row,(unsigned)left))
                            || (right>=0 && right<row.width && billboard_texel(&row,(unsigned)right))) {
                            unsigned power=(unsigned)(halo+1-d)*10;
                            uint32_t *p=pixels+y*stride+x;
                            *p=aura_mix(*p,bill->aura,power);
                            break;
                        }
                    }
                    continue;
                }
                if (row.indices) {
                    /* The SINTAB scaler subtracts both shade bytes from a duplicated
                       index. Odd columns swap the pair before subtraction. */
                    unsigned odd = frame->parity ? frame->parity[x] : (x*256/camera->width) & 1;
                    unsigned pair = odd ? flipped : shades;
                    uint16_t indices = (uint16_t)((texel & 255)*257-pair);
                    unsigned face = texel >> 9;
                    texel = colors[(indices >> shift) & 255];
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
                /* Tint only the visible silhouette, after wall tests and
                   before nearer billboards. No information through walls. */
                if (bill->aura) {
                    unsigned col=(unsigned)u;
                    bool rim=!col || col+1>=row.width || !billboard_texel(&row,col-1)
                        || !billboard_texel(&row,col+1);
                    unsigned wave=(y+bill->phase)%64;
                    unsigned weight=rim ? 226 : wave<6 ? 130 : 68;
                    if (bill->aura==0xff8526) weight=rim ? 148 : 20+abs((int)(bill->phase%32)-16)*2;
                    if (bill->aura==0x67caff) weight=rim ? 244 : wave<10 ? 200 : 121;
                    texel=aura_mix(texel,bill->aura,weight);
                }
                if (bill->foliage) {
                    texel = blend_tree(texel, pixels[y*stride+x], distant ? far_alpha : near_alpha);
                }
                pixels[y*stride+x] = texel;
                if (surface_depth) surface_depth[(size_t)y*camera->width+x] = (float)bill->depth;
            }
        }
    }
}

void scene_draw_frame(const Scene *scene, unsigned area, const SceneCamera *camera,
                uint32_t *pixels, size_t stride, const SceneOccluder *walls,
                const float *pitched_depth, GameData *game, const GdMap *map, unsigned palette,
                const uint16_t light[SCENE_LIGHT_MAX+1],
                SceneWorkspace *workspace, float *surface_depth) {
    unsigned total = object_limit(scene, game, game && palette < game->palette_count ? map : NULL);
    if (workspace && workspace->resolve && map && game && palette < game->palette_count)
        total = scene->object_count + map->placement_count;
    unsigned original_count = total;
    if (workspace && workspace->grove) total += workspace->grove->placement_count;
    unsigned missile_index=total;
    if (workspace && workspace->missile) ++total;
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
        if (i == missile_index) {
            GdMap flight={.placements=workspace->missile,.placement_count=1};
            if (!billboard_for(scene,area,camera,game,&flight,scene->object_count,dx,dy,&bill)) continue;
            bill.base+=.52;
        } else if (i >= original_count) {
            unsigned k = i-original_count;
            const GdMap *grove = workspace->grove;
            if (!billboard_for(scene,area,camera,game,grove,scene->object_count+k,dx,dy,&bill)) continue;
            const GdPlacement *p=&grove->placements[k];
            double range = hypot(bill.lateral,bill.depth);
            if (range < 2.8 || range > 19) continue;
            bill.foliage = (float)(fmin(1,(range-2.8)*.55)*fmin(1,(19-range)*.2));
            if (!bill.foliage) continue;
            bill.texel_size *= 1.05+(p->record_offset%165)*.01;
        } else if (workspace && workspace->resolve && i >= scene->object_count) {
            const GdPlacement *p=map->placements+i-scene->object_count;
            if (p->hidden || !p->in_bounds) continue;
            double x=p->x_fixed/65536.0-camera->x, y=p->y_fixed/65536.0-camera->y;
            bill=(Billboard){.depth=x*dx+y*dy, .lateral=-x*dy+y*dx};
            if (bill.depth<=0.05 || fabs(bill.lateral)>bill.depth*camera->width/(2*camera->focal)+3) continue;
            if (workspace->reverse_lateral) bill.lateral=-bill.lateral;
            bill.original=workspace->resolve(workspace->context,p,camera,&bill.source_height,
                                             &bill.base,&bill.texel_size,&bill.width_scale);
            if (!bill.original || !bill.original->has_pixels) continue;
            bill.source_width=bill.original->width;
            bill.anchor=bill.original->anchor_x;
        } else if (!billboard_for(scene, area, camera, game, map, i, dx, dy, &bill)) continue;
        if (workspace && workspace->replacement && i>=scene->object_count
            && i-scene->object_count==workspace->placement && bill.original) {
            bill.original=workspace->replacement;
            bill.source_width=bill.original->width;
            bill.source_height*=3;
            bill.anchor=bill.original->anchor_x;
            bill.texel_size/=3;
        }
        if (workspace && i>=scene->object_count && i<original_count) {
            const GdPlacement *p=map->placements+i-scene->object_count;
            /* The pyre carries light (NPCS.DAT +1b). Keep its warm
               edge behind the same occlusion tests as its sprite. */
            if (workspace->enhanced_light && p->kind==GD_PLACEMENT_NPC && p->type_id==NPC_PYRE)
                bill.aura=0xff8526;
            if (workspace->sense_undead && p->kind==GD_PLACEMENT_NPC && p->type_id<34) {
                const uint8_t *npc=campaign_npc(game,p->type_id);
                /* C+2c724 tests bit zero of +31, including the exception
                   to the ordinary undead classification for type 8. */
                if (npc && !(npc[0x31]&1)) bill.aura=0x54ffbc;
            }
            if (workspace->sense_magic && p->kind==GD_PLACEMENT_OBJECT && campaign_magical_item(game,p->type_id))
                bill.aura=0x67caff;
            bill.phase=workspace->aura_phase;
        }
        double height = bill.source_height*bill.texel_size;
        double top = screen_height(camera, &bill, bill.base+height*(bill.canopy ? 1+CANOPY_LIFT : 1));
        double bottom = screen_height(camera, &bill, bill.base);
        if (top >= camera->height || bottom <= 0) continue;
        bill.first = (int)fmax(0, ceil(top-0.5));
        bill.end = (int)fmin(camera->height, ceil(bottom-0.5));
        bill.shades = billboard_light(&bill, light);
        unsigned j = count++;
        while (j && sorted[j-1].depth < bill.depth) { sorted[j] = sorted[j-1]; --j; }
        sorted[j] = bill;
    }
    /* Resource resolution and sorting must finish before workers share the frame. */
    const uint32_t *colors = game && palette < game->palette_count ? game->palettes[palette] : NULL;
    uint32_t trees[256];
    if (workspace && workspace->grove && colors)
        for (unsigned i = 0; i < 256; ++i) trees[i] = tree_color(colors[i]);
    unsigned char parity[1024];
    if (camera->width <= sizeof parity)
        for (unsigned x = 0; x < camera->width; ++x) parity[x] = (x*256/camera->width)&1;
    SceneFrame frame = {sorted, count, camera, pixels, stride, walls, pitched_depth,
        workspace ? workspace->mist_edge : NULL, colors, trees,
        camera->width <= sizeof parity ? parity : NULL, surface_depth};
    if (workspace && workspace->dispatch) workspace->dispatch(workspace->context, draw_rows, &frame);
    else draw_rows(&frame, 0, camera->height);
    if (!workspace && sorted != local) free(sorted);
}

void scene_draw(const Scene *scene, unsigned area, const SceneCamera *camera,
                uint32_t *pixels, size_t stride, const SceneOccluder *walls,
                const float *pitched_depth, GameData *game, const GdMap *map, unsigned palette,
                const uint16_t light[SCENE_LIGHT_MAX+1]) {
    scene_draw_frame(scene,area,camera,pixels,stride,walls,pitched_depth,game,map,palette,light,NULL,NULL);
}

#ifdef MIST_METAL
#include "pack_sprites.h"
#endif

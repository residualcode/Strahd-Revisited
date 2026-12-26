#ifndef MIST_WOODLAND_H
#define MIST_WOODLAND_H

/* Immutable area data. Plane and tree numbers refer to the current map's
   original resources. Nothing here enters the map, simulation or save. */
typedef struct {
    unsigned area, planes[6], count, trees[3];
    unsigned density, variation, fringe;
    float scale, opacity, warmth, shade, mist, haze;
    bool legacy_grove, floor_only;
    uint32_t air, ridge, hills, canopy;
    float heights[3];
} Woodland;

static const Woodland woodlands[] = {
    {.area=22, .planes={55,56,57,58}, .count=4, .trees={62,63,64},
     .density=6,.variation=13,.fringe=61,.scale=.76f,.opacity=.94f,
     .warmth=1,.shade=.11f,.mist=.09f,.haze=.36f,
     .air=0xffffdfaa,.ridge=0xffa69085,.hills=0xff797e54,.canopy=0xff455534,
     .heights={23,5.4f,1.96f}},
    {.area=23, .planes={17,18,19,43,44,45}, .count=6, .trees={60,61,64},
     .density=38,.variation=35,.fringe=94,.scale=1,.opacity=1,
     .warmth=0,.shade=.29f,.mist=.55f,.haze=.83f,.legacy_grove=true,
     .air=0xff899fae,.ridge=0xff5d687c,.hills=0xff364656,.canopy=0xff192f36,
     .heights={30,9,4}}
};

static const Woodland *woodland_for(unsigned area) {
    for (unsigned i=0;i<SDL_arraysize(woodlands);++i)
        if (woodlands[i].area==area) return &woodlands[i];
    return NULL;
}

/* Shared outdoor road art (including the gate and adjoining stretches)
   and interior paving. These are material lists only, never groves. */
/* Exterior Barovia has one painted red paving tile and no road patches. */
static const Woodland western_woods = {
    .area=24, .planes={17,18,19,43,44,45}, .count=6, .trees={60,61,67},
    .density=15,.variation=38,.fringe=90,.scale=1.02f,.opacity=.92f,
    .shade=.38f,.mist=.48f,.haze=.9f,.air=0xff82949c,.ridge=0xff525f70,
    .hills=0xff35444d,.canopy=0xff172d2c,.heights={26,8,4}
};
static const Woodland ivlis_rock = {.planes={34,35}, .count=2, .floor_only=true};
static const Woodland village_floor = {.planes={39}, .count=1, .floor_only=true};
static const Woodland road_floor = {.planes={46,47,48,49,50}, .count=5, .floor_only=true};
static const Woodland stone_floor = {.planes={0,3,6,8,9,60}, .count=6, .floor_only=true};

enum { GROUND_TEXELS=64*64+32*32+16*16+8*8, HORIZON_RES=512, HORIZON_SIZE=4*HORIZON_RES+1 };
typedef struct {
    float top[3], inverse_length, border, undergrowth, crag;
    uint32_t color[3];
} HorizonRay;

typedef struct WoodlandCache {
    const Woodland *profile;
    const uint32_t *palette;
    uint32_t formations[256], growth[256];
    uint32_t trees[256], rock[256], weather[24][256], moss[24][256];
    const Wall *material[6];
    uint8_t verge[6][64*64];
    uint32_t ground[6][9][GROUND_TEXELS];
    uint8_t sheltered[128][128];
    bool cover_ready;
    uint8_t cover[1024][1024];
    uint8_t shade[256][256];
    uint8_t enclosure[129][129];
    bool detailed, refined, baked, horizon_ready, domestic_ready;
    double x,y,yaw;
    unsigned dark;
    HorizonRay horizon[HORIZON_SIZE];
    uint8_t anchor[128][128], facade[128][128], property[128][128];
    uint32_t stock[15][128][96];
} WoodlandCache;

#endif

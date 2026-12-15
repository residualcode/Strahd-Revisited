#ifndef MIST_OUTDOOR_SKY_H
#define MIST_OUTDOOR_SKY_H

/* Enhanced panoramas use the map's own RES8 strips and silhouettes. A
   periodic procedural layer extends the art above the DOS viewport. */
enum { DOME_H = 2*SKY_HEIGHT };
struct OutdoorSky {
    unsigned type, palette;
    uint32_t daytime[DOME_H][SKY_WIDTH], nighttime[DOME_H][SKY_WIDTH];
};

static uint32_t sky_mix(uint32_t a, uint32_t b, unsigned weight) {
    unsigned inverse=256-weight;
    unsigned rb=((a&0xff00ffu)*inverse+(b&0xff00ffu)*weight)>>8;
    unsigned g=((a&0xff00u)*inverse+(b&0xff00u)*weight)>>8;
    return 0xff000000u | (rb&0xff00ffu) | (g&0xff00u);
}

static unsigned sky_hash(unsigned x,unsigned y) {
    uint32_t h=x*0x85ebca6bu+y*0x9e3779b9u;
    h=(h^(h>>16))*0x7feb352du;
    h=(h^(h>>15))*0x846ca68bu;
    return (h^(h>>16))>>24;
}

static float sky_noise(unsigned x,unsigned y,unsigned w,unsigned h) {
    unsigned i=x/w, j=y/h, next=(i+1)%(SKY_WIDTH/w);
    float u=(float)(x%w)/w,v=(float)(y%h)/h;
    u=u*u*(3-2*u);
    v=v*v*(3-2*v);
    float a=(1-u)*sky_hash(i,j)+u*sky_hash(next,j);
    float b=(1-u)*sky_hash(i,j+1)+u*sky_hash(next,j+1);
    return a+(b-a)*v;
}

static OutdoorSky *outdoor_sky(App *a) {
    OutdoorSky *sky=a->outdoor;
    if (sky && sky->type==a->map.sky_type && sky->palette==a->palette) return sky;
    uint8_t *art=malloc(2*SKY_WIDTH*SKY_HEIGHT);
    if (!art) return NULL;
    if (!sky) sky=malloc(sizeof(*sky));
    if (!sky) { free(art); return NULL; }
    sky->type=a->map.sky_type;
    sky->palette=a->palette;
    const uint32_t *pal=a->game.palettes[a->palette];
    uint8_t *night=art+SKY_WIDTH*SKY_HEIGHT;
    compose_sky(a,art,14,0,true);
    compose_sky(a,night,2,10,true);
    for (unsigned y=0;y<DOME_H;++y) {
        unsigned elevation=DOME_H-1-y;
        unsigned fade=elevation>128 ? 256-2*(elevation-128) : 256;
        unsigned high=(unsigned)fmin(256,elevation*2);
        uint32_t day_base=sky_mix(0xffaca69d,0xff344357,high);
        uint32_t night_base=sky_mix(0xff34364c,0xff0d1020,high);
        for (unsigned x=0;x<SKY_WIDTH;++x) {
            unsigned k=(y<SKY_HEIGHT?0:y-SKY_HEIGHT)*SKY_WIDTH+x;
            uint32_t d=sky_mix(day_base,pal[art[k]],fade*13/32);
            uint32_t n=sky_mix(night_base,pal[night[k]],fade*11/16);
            float density=.48f*sky_noise(x,y,160,29)+.30f*sky_noise(x,y,64,14)
                         +.16f*sky_noise(x,y,20,6)+.06f*sky_noise(x,y,5,3);
            unsigned mist=(unsigned)fmax(0,fmin(156,(density-95)*1.8));
            mist=mist*fade/256;
            if (elevation<56) mist=mist*elevation/56;
            sky->daytime[y][x]=sky_mix(d,0xffb5b2af,mist);
            sky->nighttime[y][x]=sky_mix(n,0xff464966,mist*2/3);
        }
    }
    free(art);
    a->outdoor=sky;
    return sky;
}

static uint32_t outdoor_pixel(const Environment *env,const SceneCamera *camera,
                              SceneSlope slope,double offset) {
    /* Use the world ray, including horizontal offset when pitched. Increasing
       DOS heading runs backwards through the indexed panorama. */
    double heading=camera->yaw-PI*.5+atan2(offset,slope.forward);
    int column=(int)floor(-heading*(SKY_WIDTH/(2*PI)));
    unsigned x=(unsigned)((column%SKY_WIDTH+SKY_WIDTH)%SKY_WIDTH);
    double elevation=slope.rise/sqrt(slope.forward*slope.forward+offset*offset+slope.rise*slope.rise);
    unsigned y=(unsigned)fmax(0,fmin(DOME_H-1,DOME_H-1-elevation*302));
    return sky_mix(env->outdoor->daytime[y][x],env->outdoor->nighttime[y][x],env->night);
}
#endif

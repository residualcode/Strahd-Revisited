#ifndef MIST_OUTDOOR_SKY_H
#define MIST_OUTDOOR_SKY_H

/* Enhanced panoramas use the map's own RES8 strips and silhouettes. A
   periodic procedural layer extends the art above the DOS viewport. */
enum { DOME_H = 2*SKY_HEIGHT };
struct OutdoorSky {
    unsigned type, palette, phase;
    bool village, join;
    unsigned valley;
    /* Offsets from the strike bearing, written before raster workers start. */
    unsigned fork_row[3];
    float channel[DOME_H][3];
    uint8_t cover[SKY_HEIGHT*SKY_WIDTH], clouds[DOME_H][SKY_WIDTH];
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

#include "living_air.h"

/* Elevation in panorama rows, sampled at 32 equal bearings. A low
   saddle at column 1120 leaves the original moon visible. The closed
   curve and all the noise periods meet at the panorama seam. */
static void valley_sky(OutdoorSky *s) {
    static const uint8_t rim[32]={
        58,63,51,43,35,29,44,55,67,61,73,55,60,78,101,96,
        85,66,59,48,42,70,88,103,109,91,67,39,34,41,44,59};
    for (unsigned x=0;x<SKY_WIDTH;++x) {
        float f=(x%40)/40.f;
        unsigned i=x/40;
        float ridge=rim[i]+f*(rim[(i+1)%32]-rim[i]);
        float rock=sky_noise(x,61,10,17)*.055f+sky_noise(x,41,4,8)*.026f-9;
        float peak=ridge+rock;
        float far=42+.16f*sky_noise(x,18,80,11)+.046f*sky_noise(x,13,16,5);
        float forest=13+.11f*sky_noise(x,70,64,10)+.03f*sky_noise(x,3,4,5);
        if (x>=1010 && x<=1230) far-=28*(1-fabsf((float)x-1120)/110);
        for (unsigned h=0;h<128;++h) {
            if (h>peak && h>far) break;
            unsigned y=DOME_H-1-h;
            uint32_t day=0xff606878, night=0xff252638;
            if (h<=peak) {
                /* Long diagonal strata, broken at different scales.
                   Tonal bands keep the faces readable in a small viewport. */
                unsigned u=(x+h/3+(unsigned)(.04f*sky_noise(x,h,32,12)))%SKY_WIDTH;
                float ravine=sky_noise(u,h+32,20,43);
                float seam=sky_noise(u,h,5,14);
                float luma=.63f*ravine+.37f*seam;
                if (s->valley==2) luma+=.24f*(sky_noise(u,h,2,6)-127);
                unsigned light=luma<85 ? 16 : luma<129 ? 50 : luma<163 ? 85 : 128;
                if (h<peak*.60f) light/=2;
                day=sky_mix(0xff272e3a,0xff858079,light);
                night=sky_mix(0xff11131f,0xff404055,light);
            }
            if (h<forest && s->valley==2) {
                unsigned trees=sky_hash(x/2,h/6)/5;
                day=sky_mix(0xff192424,0xff48594b,trees);
                night=0xff0c1019;
            }
            unsigned fog=h<65 ? (65-h)*2 : 0;
            uint32_t d=sky_mix(day,0xffa19f99,fog);
            uint32_t n=sky_mix(night,0xff535665,fog);
            unsigned mist=s->clouds[y][x];
            if (mist>142) {
                d=sky_mix(d,0xff959698,mist-142);
                n=sky_mix(n,0xff484758,mist-142);
            }
            s->daytime[y][x]=d;
            s->nighttime[y][x]=n;
            s->cover[(y-SKY_HEIGHT)*SKY_WIDTH+x]=1;
        }
    }
}

/* North of the road (party dialogue 289 and 364). The keep, high tower and
   bridge are drawn back to front in panorama coordinates. A negative tone
   leaves the distant sky or rock visible, including through the arch. */
static int ravenloft_stone(int u,int h) {
    int tone=-1;
    if (u>=-4 && u<=9) {
        int d=abs(u-2);
        if (h<=86 && h>=85-d*d/2) tone=h==86 ? 53 : 6;
    }
    /* Raised courses and parapets overhang the shafts by one texel. */
    static const struct { int axis,radius,top,cap; } tower[]={
        {-5,4,104,0}, {8,2,115,11}, {10,5,89,0}
    };
    for (unsigned i=0;i<SDL_arraysize(tower);i++) {
        int dx=u-tower[i].axis, r=tower[i].radius, v=h-tower[i].top;
        int d=abs(dx);
        if (d>r+1) continue;
        if (d>=r && !tower[i].cap) ++v; /* curve the outer lip */
        if (v>0 && tower[i].cap) {
            if (v<=tower[i].cap && d*3<=tower[i].cap-v)
                tone=dx<0 ? 60 : 1;
        } else if (v>=-2 && v<=(d<=r && !(dx%2))) {
            tone=v==-2 ? 6 : v==0 ? 88 : dx<0 ? 58 : 21;
        } else if (v< -2 && d<=r) {
            tone=dx<0 ? 38-105*dx/r : 9+23*dx*dx/(r*r);
            if (v==-3 || (v<-6 && (-v)%12>=10 && dx==-1)) tone=3;
        }
    }
    /* Outer curtain, square corner towers and the twin gate turrets. */
    if (abs(u)<22 && h<=69+(u%2==0)) tone=h==67 ? 9 : 39;
    if (abs(u-2)<=4 && h<=79-abs(u-2)*2) tone=u<=2 ? 62 : 11;
    if (abs(u-2)<3 && h<=71) tone=h<=67-abs(u-2) ? 0 : 76;
    static const struct { int axis,radius,top; } gate[]={
        {-20,3,77},{20,3,75},{-3,3,74},{7,3,74},{-7,2,66},{11,2,66}
    };
    for (unsigned i=0;i<SDL_arraysize(gate);i++) {
        int dx=u-gate[i].axis, r=gate[i].radius, v=h-gate[i].top;
        if (v>(dx%2==0) || abs(dx)>r+(v>=-2)) continue;
        tone=v==-2 ? 4 : v>=0 ? 65 : dx<=-r+1 ? 76 : dx==r ? 12 : 37;
        if (v<=-4 && v>=-5 && abs(dx)==1) tone=0;
    }
    return tone;
}

static void castle_sky(OutdoorSky *s) {
    for (int u=-40;u<=40;u++) {
        unsigned x=842+u;
        /* A shelf of broken rock drops into the valley, with striations
           continuing below the lowest masonry. Feather into the foothills. */
        int shelf=54+(int)(sky_noise(x,27,5,8)/55);
        int side=SDL_max(0,abs(u)-23);
        int edge=shelf-side-(int)(side*sky_noise(x,49,6,9)/100);
        /* Leave one row above the spire for the lightning rim sample. */
        for (int h=29;h<SKY_HEIGHT-1;h++) {
            unsigned y=DOME_H-1-h;
            bool rock=h<=edge;
            int shade=rock ? -1 : ravenloft_stone(u,h);
            if (!rock && shade<0) continue;
            if (rock) {
                unsigned k=x+(unsigned)(64-h)/5;
                shade=8+((int)sky_noise(k,h,4,15)/55)*23+sky_hash(k,h/8)%13;
            } else shade+=sky_hash(x,h)%8;
            /* Ground fog breaks over the rock, leaving the gate visible. */
            int vapour=(int)sky_noise(x,h,14,7);
            int mist=SDL_clamp((71-h)*3+vapour/3-39,0,112);
            if (rock) mist=mist*(18+vapour/12)/47;
            unsigned veil=26+s->clouds[y][x]/8+mist;
            uint32_t d=sky_mix(0xff202633,0xff899097,shade);
            uint32_t n=sky_mix(0xff030712,0xff42485e,shade);
            d=sky_mix(d,0xff959da7,veil);
            n=sky_mix(n,0xff474c64,veil);
            if (!rock && shade<12 && (h==70 || h==93) && sky_hash(x,h)%4==0)
                n=0xff97704b;
            unsigned weight=rock ? SDL_clamp((h-28)*12-side*15,0,256) : 256;
            s->daytime[y][x]=sky_mix(s->daytime[y][x],d,weight);
            s->nighttime[y][x]=sky_mix(s->nighttime[y][x],n,weight);
            if (weight) s->cover[(y-SKY_HEIGHT)*SKY_WIDTH+x]=rock ? 1 : 2;
        }
    }
}

static OutdoorSky *outdoor_sky(App *a,bool join) {
    bool village=a->game.game_id==GD_STRAHD && a->campaign.active && a->level==11 && effect(a,FX_OUTDOORS)==2;
    unsigned valley=effect(a,FX_DISTANT) ? village_detail(a) : 0;
    OutdoorSky *sky=a->outdoor;
    if (sky && sky->phase==a->dos.moon && sky->type==a->map.sky_type && sky->palette==a->palette && sky->village==village && sky->join==join && sky->valley==valley) return sky;
    uint8_t *art=malloc(2*SKY_WIDTH*SKY_HEIGHT);
    if (!art) return NULL;
    if (!sky) sky=malloc(sizeof(*sky));
    if (!sky) { free(art); return NULL; }
    sky->phase=a->dos.moon;
    sky->type=a->map.sky_type;
    sky->palette=a->palette;
    sky->village=village;
    sky->join=join;
    sky->valley=valley;
    const uint32_t *pal=a->game.palettes[a->palette];
    uint8_t *night=art+SKY_WIDTH*SKY_HEIGHT;
    memset(sky->cover,0,sizeof sky->cover);
    compose_sky(a,art,14,0,true,sky->cover);
    compose_sky(a,night,2,10,true,NULL);
    for (unsigned y=0;y<DOME_H;++y) {
        unsigned elevation=DOME_H-1-y;
        unsigned fade=elevation>128 ? 256-2*(elevation-128) : 256;
        /* The extended dome used to stretch row zero all the way up,
           extruding cloud highlights into vertical lines. Join the art
           to the procedural sky over the top of the original strip. */
        if (village && y<SKY_HEIGHT+12)
            fade=y<=SKY_HEIGHT ? 0 : (y-SKY_HEIGHT)*256/12;
        /* Capped RES8 cloud tops must not repeat above the strip.
           Only taper the art here. Preserve atmospheric density. */
        unsigned art_weight=fade;
        if (join && y<SKY_HEIGHT+12)
            art_weight=y<=SKY_HEIGHT ? 0 : (y-SKY_HEIGHT)*256/12;
        unsigned high=(unsigned)fmin(256,elevation*2);
        uint32_t day_base=sky_mix(0xffaca69d,0xff344357,high);
        uint32_t night_base=sky_mix(0xff34364c,0xff0d1020,high);
        for (unsigned x=0;x<SKY_WIDTH;++x) {
            unsigned k=(y<SKY_HEIGHT?0:y-SKY_HEIGHT)*SKY_WIDTH+x;
            uint32_t d=sky_mix(day_base,pal[art[k]],art_weight*13/32);
            uint32_t n=sky_mix(night_base,pal[night[k]],art_weight*11/16);
            float density=.48f*sky_noise(x,y,160,29)+.30f*sky_noise(x,y,64,14)
                         +.16f*sky_noise(x,y,20,6)+.06f*sky_noise(x,y,5,3);
            sky->clouds[y][x]=(uint8_t)density;
            unsigned mist=(unsigned)fmax(0,fmin(156,(density-95)*1.8));
            mist=mist*fade/256;
            if (elevation<56) mist=mist*elevation/56;
            sky->daytime[y][x]=sky_mix(d,0xffb5b2af,mist);
            sky->nighttime[y][x]=sky_mix(n,0xff464966,mist*2/3);
        }
    }
    if (valley) valley_sky(sky);
    if (village && valley) castle_sky(sky);
    free(art);
    a->outdoor=sky;
    return sky;
}

static double sky_longitude(const SceneCamera *camera,SceneSlope slope,double offset) {
    /* Use the world ray, including horizontal offset when pitched. Increasing
       DOS heading runs backwards through the indexed panorama. */
    double heading=camera->yaw-PI*.5-atan2(offset,slope.forward);
    return -heading*(SKY_WIDTH/(2*PI));
}

static uint32_t outdoor_sample(const Environment *env,SceneSlope slope,double offset,double longitude) {
    int column=(int)floor(longitude);
    unsigned x=(unsigned)((column%SKY_WIDTH+SKY_WIDTH)%SKY_WIDTH);
    double elevation=slope.rise/sqrt(slope.forward*slope.forward+offset*offset+slope.rise*slope.rise);
    unsigned y=(unsigned)fmax(0,fmin(DOME_H-1,DOME_H-1-elevation*302));
    const OutdoorSky *sky=env->outdoor;
    uint32_t base=sky_mix(sky->daytime[y][x],sky->nighttime[y][x],env->night);
    if (!env->air.moving) return base;
    unsigned cover=y>=SKY_HEIGHT ? sky->cover[(y-SKY_HEIGHT)*SKY_WIDTH+x] : 0;
    if (cover) {
        if (cover==2 && env->air.flash) {
            float near=fmaxf(0,1-sky_span(x,env->air.bearing)/265);
            unsigned rim=sky->cover[(y-SKY_HEIGHT-1)*SKY_WIDTH+x]!=2;
            base=sky_mix(base,0xffb8c5ed,(unsigned)((rim?86:17)*near*env->air.flash));
        }
        return base;
    }
    return drifting_sky(sky,&env->air,base,x,y,x+(longitude-column),DOME_H-1-elevation*302);
}

static uint32_t outdoor_pixel(const Environment *env,const SceneCamera *camera,
                              SceneSlope slope,double offset) {
    return outdoor_sample(env,slope,offset,sky_longitude(camera,slope,offset));
}
#endif

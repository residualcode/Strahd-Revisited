#ifndef MIST_WOODLAND_RENDER_H
#define MIST_WOODLAND_RENDER_H

/* Internal to the Strahd surface renderer. All cache writes happen on the
   main thread before any strips are dispatched. */
static uint32_t wood_rgb(float r,float g,float b) {
    return 0xff000000u | (uint32_t)fminf(255,r)<<16 | (uint32_t)fminf(255,g)<<8 | (uint32_t)fminf(255,b);
}

static uint32_t wood_scale(uint32_t c,float k) {
    return wood_rgb(((c>>16)&255)*k,((c>>8)&255)*k,(c&255)*k);
}

#include "decay.h"

static uint32_t wood_average(uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    return sky_mix(sky_mix(a,b,128),sky_mix(c,d,128),128);
}

/* Read the authored grass/dirt distribution from the neutral palette.
   Stone texels retain their own ramp. Filter RGB after DOS light lookup,
   never palette indices. */
static unsigned ground_kind(const WoodlandCache *cache,const Wall *w,unsigned x,unsigned y) {
    uint32_t c=cache->palette[(uint8_t)(w->pixels[(y&63)*64+(x&63)]-2)];
    int r=(c>>16)&255,g=(c>>8)&255,b=c&255;
    return b>30 && r>38 ? 2 : r>g+12 && g>42 ? 1 : 0;
}

static void bake_ground(WoodlandCache *cache,bool detail) {
    const Woodland *region=cache->profile;
    float warm=region->warmth;
    for (unsigned y=0;y<256;++y)
    for (unsigned x=0;x<256;++x) {
        /* A sixteen-tile, seamless field shared by all material patches. */
        float n=0;
        for (unsigned step=32;step>=2;step/=4) {
            unsigned i=x/step,j=y/step,mask=256/step-1;
            float u=(float)(x%step)/step,v=(float)(y%step)/step;
            u=u*u*(3-2*u); v=v*v*(3-2*v);
            float a=sky_hash(i,j)*(1-u)+sky_hash((i+1)&mask,j)*u;
            float b=sky_hash(i,(j+1)&mask)*(1-u)+sky_hash((i+1)&mask,(j+1)&mask)*u;
            n+=(step==32?.53f:step==8?.32f:.15f)*(a+(b-a)*v);
        }
        cache->shade[y][x]=(uint8_t)n;
    }
    for (unsigned m=0;m<region->count;++m) {
        const Wall *w=cache->material[m];
        if (!w || !w->pixels) continue;
        /* Preserve the original paving joints, painted stones and verge
           positions. The road is dirt with grass patches, not a grass base. */
        if (region->floor_only) {
            for (unsigned shade=0;shade<=8;++shade) for (unsigned i=0;i<4096;++i) {
                uint32_t c=cache->palette[(uint8_t)(w->pixels[i]-shade)];
                if (region==&ivlis_rock) {
                    c=cache->rock[(uint8_t)(w->pixels[i]-shade)];
                    float lift=m ? 3 : 7;
                    float k=m ? .83f : 1.12f;
                    c=wood_rgb(((c>>16)&255)*k+lift*.6f,((c>>8)&255)*k+lift*.85f,(c&255)*k+lift);
                } else if (region==&village_floor) {
                    /* Retain the brick ramp and mortar. Weather the red clay
                       after the original palette lookup, before mip filtering. */
                    unsigned r=(c>>16)&255,g=(c>>8)&255,b=c&255;
                    float l=.39f*r+.50f*g+.11f*b;
                    c=sky_mix(c,wood_rgb(l*.91f,l*.97f,l),125);
                } else if (region==&road_floor) {
                    /* Temper the alternating red/green grain without swapping
                       dirt and grass or moving the painted edge. */
                    unsigned r=(c>>16)&255,g=(c>>8)&255,b=c&255;
                    float l=.35f*r+.55f*g+.10f*b;
                    c=sky_mix(c,wood_rgb(l*1.14f,l,l*.78f),84);
                }
                cache->ground[m][shade][i]=c;
            }
        } else for (unsigned y=0;y<64;++y)
        for (unsigned x=0;x<64;++x) {
            unsigned i=y*64+x,kind=ground_kind(cache,w,x,y);
            unsigned random=sky_hash(x,y);
            int dirt=0;
            if (m) for (int j=-2;j<=2;++j) for (int k=-2;k<=2;++k)
                dirt+=ground_kind(cache,w,x+k,y+j)==1;
            float road=fminf(1,dirt*.059f);
            float border=road*(1-road)*4;
            int edge=(int)fmin(fmin(x,y),fmin(63-x,63-y));
            float blend=m && edge<5 ? (5-edge)*.17f : 0;
            /* A painted path may cross the tile edge. Fade only its
               grass fringe, never erase dirt or authored stones. */
            if (cache->refined) {
                road=fminf(1,dirt*.074f);
                road=road*road*(3-2*road);
                border=road*(1-road)*4;
                blend*=kind==2 ? 0 : 1-road;
            }
            /* Small clumps and occasional pebbles only along actual verges. */
            bool tuft=detail && border>.28f && (random<32 || sky_hash(x+1,y+1)<19);
            bool pebble=detail && border>.36f && random>246;
            cache->verge[m][i]=(uint8_t)(border*(tuft || pebble ? 246 : 128));
            if (tuft) road*=.18f;
            for (int shade=0;shade<=8;++shade) {
                uint32_t raw=cache->palette[(uint8_t)(w->pixels[i]-shade)];
                float luma=(((raw>>16)&255)*.35f+((raw>>8)&255)*.55f+(raw&255)*.10f);
                float light=1-.079f*shade;
                float value;
                uint32_t grass,soil,color;
                if (cache->refined) {
                    /* Keep the local shade ramp. Break up large brown
                       patches with the painted grain of the trail. */
                    value=(.78f*luma+28*light)*(1+((int)random-128)*.00135f);
                    if (tuft) value*=1.33f;
                    grass=wood_rgb(value*(.46f+.47f*warm),value*(.97f+.41f*warm),value*(.58f-.19f*warm));
                    soil=wood_rgb(value*(1.59f+.55f*warm),value*(1.20f+.42f*warm),value*(.85f+.14f*warm));
                    color=sky_mix(grass,soil,(unsigned)(road*256));
                    color=sky_mix(color,raw,kind==2 ? 244 : kind==1 ? 64 : 30);
                } else {
                    value=(.54f*luma+43*light)*(1+((int)random-128)*.00095f);
                    if (tuft) value*=1.24f;
                    grass=wood_rgb(value*(.58f+.48f*warm),value*(.94f+.44f*warm),value*(.62f-.10f*warm));
                    soil=wood_rgb(value*(1.25f+.78f*warm),value*(.98f+.60f*warm),value*(.71f+.26f*warm));
                    color=sky_mix(grass,soil,(unsigned)(road*256));
                    color=sky_mix(color,raw,kind==2 ? 214 : 44);
                }
                if (pebble && kind!=2) color=wood_rgb(value*1.35f,value*1.28f,value*1.07f);
                if (blend>0) color=sky_mix(color,cache->ground[0][shade][i],(unsigned)(blend*256));
                cache->ground[m][shade][i]=color;
            }
        }
        for (unsigned shade=0;shade<=8;++shade) {
            uint32_t *p=cache->ground[m][shade];
            for (unsigned size=64;size>(cache->refined ? 8u : 16u);size/=2) {
                uint32_t *next=p+size*size;
                for (unsigned y=0;y<size;y+=2) for (unsigned x=0;x<size;x+=2) {
                    const uint32_t *q=p+y*size+x;
                    next[y/2*(size/2)+x/2]=wood_average(q[0],q[1],q[size],q[size+1]);
                }
                p=next;
            }
        }
    }
    cache->baked=true;
    cache->detailed=detail;
}

/* Sample around texel centres after lighting. The four sizes are
   consecutive in the cache. Interpolate only adjacent levels. */
static inline uint32_t ground_sample(const uint32_t *p, unsigned size, float u, float v) {
    float x=u*size+.5f, y=v*size+.5f;
    unsigned i=(unsigned)x, j=(unsigned)y, mask=size-1;
    unsigned a=(i-1)&mask, b=i&mask, top=((j-1)&mask)*size, bottom=(j&mask)*size;
    unsigned tx=(unsigned)((x-i)*256), ty=(unsigned)((y-j)*256);
    return sky_mix(sky_mix(p[top+a],p[top+b],tx),sky_mix(p[bottom+a],p[bottom+b],tx),ty);
}

static float ground_drift(const Environment *env, unsigned a,unsigned b) {
    if (!env->motion) return 0;
    const WoodlandCache *cache=env->woodland;
    float cloud=cache->shade[(b+29)&255][(a+71)&255]*(1-env->drift)
               +cache->shade[(b+31)&255][(a+73)&255]*env->drift;
    return (cloud-128)*.00055f;
}

/* Local axes run across and out from each mansion gate. The slate
   channel stops at the street, where runoff discolours the mud. */
static uint32_t mansion_court(const Environment *env,double x,double y,double distance,
                              int patch,float shadow,uint32_t street) {
    bool west=x<22;
    float across=west ? y-22.5 : x-34.5;
    float along=west ? 22-x : y-29;
    float half=west ? 4.5f:5.5f, depth=west ? 5:6;
    float rim=fminf(half-fabsf(across),depth-along);
    if (along<0 || rim<-.75f) return street;
    float wet=env->paving_wet;
    if (rim<0) {
        float run=fmaxf(0,1-2*fabsf(fabsf(across)-1.5f));
        return wood_scale(street,1-wet*(.12f+.25f*run)*(1+rim/.75f));
    }

    /* Staggered limestone, a double border and a compass inlay in
       the centre of the main court. Filter narrow seams at distance. */
    float v=along*2, u=(across+half)*1.5f+.5f*((int)v&1);
    float joint=fminf(.5f-fabsf(u-floorf(u)-.5f),.5f-fabsf(v-floorf(v)-.5f));
    unsigned seed=sky_hash((int)u,(int)v);
    float wear=.88f+.0009f*seed+.0009f*patch;
    uint32_t c=0xffac9980;
    if (rim<.34f) c=rim<.08f || rim>.27f ? 0xffc7b385:0xff4c4749;
    if (rim>.34f && fabsf(fabsf(across)-1.5f)<.085f) c=0xff57484a;
    if (!west) {
        float dx=fabsf(across),dy=fabsf(along-3);
        float diamond=dx+dy;
        if (diamond<1.38f) {
            float star=fmaxf(dx,dy)+2.4f*fminf(dx,dy);
            c=diamond>1.28f ? 0xff553938 : diamond>1.18f ? 0xffdfb776 :
              star<1.12f ? (dx>dy ? 0xffd5b16b:0xfff0d7a1) : 0xff464552;
            wear=1+patch*.0008f;
        }
    }
    float seam=fmaxf(0,1-joint*28)*fmaxf(0,1-(float)distance*.12f);
    c=wood_scale(c,shadow*wear*(1-.46f*seam-.20f*wet));
    if (wet>0) {
        float shine=fminf(1,fmaxf(0,.52f+patch*.012f));
        if (rim>.08f && rim<.27f) shine=1;
        c=sky_mix(c,wood_scale(0xffafc6db,1-.70f*env->air.darkness),
                  (unsigned)(wet*shine*80*(1-seam)));
    }
    return c;
}

static uint32_t refined_ground(const Environment *env, const uint32_t *tile,
                               double x,double y,double distance,bool grass) {
    const WoodlandCache *cache=env->woodland;
    float u=(float)(x-floor(x)),v=(float)(y-floor(y));
    if (grass) {
        unsigned flip=sky_hash((unsigned)(int)floor(x),(unsigned)(int)floor(y));
        if (flip&1) u=1-u;
        if (flip&2) v=1-v;
        if (flip&4) { float tmp=u; u=v; v=tmp; }
    }
    const uint32_t *base=tile;
    unsigned size=64;
    float lod=(float)distance;
    while (lod>=4 && size>8) {
        tile+=size*size;
        size/=2;
        lod*=.5f;
    }
    uint32_t color=ground_sample(tile,size,u,v);
    if (lod>2 && size>8)
        color=sky_mix(color,ground_sample(tile+size*size,size/2,u,v),(unsigned)((lod-2)*128));

    /* Continuous world-space light and wear. A second, skewed lookup
       keeps neighbouring repeats of the same art visually distinct. */
    unsigned ix=(unsigned)(int)floor(x*16),iy=(unsigned)(int)floor(y*16);
    int broad=cache->shade[iy&255][ix&255]-128;
    int patch=cache->shade[(3*iy+ix)&255][(3*ix-iy)&255]-128;
    float variation=broad*.0036f+patch*.0014f;
    if (cache->profile->floor_only) {
        if (cache->profile==&village_floor) {
            /* The baked, world-anchored field breaks up repeats without
               rotating the paving. Fade contact within half a cell. */
            int tx=(int)floor(x),ty=(int)floor(y);
            float edge=0;
            if (material(env->app,tx+(u<.5f?-1:1),ty)) edge=fabsf(2*u-1);
            if (material(env->app,tx,ty+(v<.5f?-1:1))) edge=fmaxf(edge,fabsf(2*v-1));
            /* Rain-dark brick and lighter worn patches away from the foot
               of the wall. Moss follows the existing paving joints. */
            float damp=fminf(1,.48f-broad*.006f+.20f*edge);
            float k=1.12f+variation*1.22f-.33f*edge*edge;
            if (edge>.32f && env->app->level==11 && env->app->game.game_id==GD_STRAHD) {
                /* Debris is confined to the paving itself. Ruts collect
                   leaf litter near the foundations and stay clear at doors. */
                k-=.13f*edge*edge;
                unsigned fleck=sky_hash((unsigned)fabs(x*25),(unsigned)fabs(y*31));
                if (patch>12 && fleck<22 && distance<5)
                    color=sky_mix(color,0xff715236u,(unsigned)(edge*(5-distance)*24));
            }
            if (edge>.32f && patch+edge*55>52 && distance<9)
                color=sky_mix(color,0xff35402cu,(unsigned)(145*edge*damp));
            if (broad < -12) {
                unsigned wear=(unsigned)fminf(96,(-12-broad)*1.55f);
                uint32_t wash=wood_scale(0xff62778cu,.94f-env->village_dusk*.0022f);
                color=sky_mix(color,wash,wear);
            }
            if (env->gothic && (unsigned)tx<128 && (unsigned)ty<128) {
                const uint8_t *a=&cache->enclosure[ty][tx], *b=&cache->enclosure[ty+1][tx];
                float cover=(a[0]+u*(a[1]-a[0]))*(1-v)+(b[0]+u*(b[1]-b[0]))*v;
                k*=.89f-fminf(.27f,cover*.00265f);
                float basin=broad;
                if (env->detail) {
                    /* Wheel wear and washed sediment follow the two open
                       approaches, tapering to the original brick in lanes.
                       Near a wall the drainage strip stays below the sill. */
                    float lane=fminf(fabsf((float)y-52.5f)+fmaxf(0,63-(float)x),
                                     fabsf((float)x-62.5f)+fmaxf(0,fabsf((float)y-61)-12));
                    float traffic=fmaxf(0,1-lane*.38f);
                    float shade=fminf(1,cover*.014f);
                    /* Interpolate the wet boundary. Nearest sampling draws
                       conspicuous stair steps right under the camera. */
                    unsigned i=ix&255,j=iy&255,l=(i+1)&255,m=(j+1)&255;
                    float fx=x*16-floor(x*16),fy=y*16-floor(y*16);
                    float top=broad+fx*(cache->shade[j][l]-128-broad);
                    float bottom=cache->shade[m][i]-128+fx*(cache->shade[m][l]-cache->shade[m][i]);
                    basin=top+fy*(bottom-top);
                    float grit=.43f*basin+.065f*patch;
                    float rain=fminf(1,fmaxf(0,(-grit-9+edge*8)*.047f));
                    float silt=fminf(1,fmaxf(0,(grit+16+edge*27)*.026f));
                    k*=1.08f-.20f*shade-.17f*edge*edge+.08f*traffic;
                    float light=.92f-env->village_dusk*.00235f;
                    color=sky_mix(color,wood_scale(0xff866845,light),
                                  (unsigned)(silt*(65+edge*88+traffic*27)));
                    if (env->detail==2) {
                        float rut=fmaxf(0,1-fabsf(lane-.67f+.0017f*broad)*5);
                        k*=1-.14f*rut;
                        /* Rain collects in shallow, uneven depressions.
                           Leave some brick visible through the cool water. */
                        if (rain>.46f) {
                            unsigned weight=(unsigned)((rain-.46f)*231);
                            color=sky_mix(color,wood_scale(0xff64707d,light),weight);
                            if (rain>.86f && patch<-51 && distance<5)
                                color=sky_mix(color,wood_scale(0xffa9b5b4,light),
                                              (unsigned)((5-distance)*5));
                        }
                        if (edge>.28f && distance<4 && silt>.56f) {
                            unsigned leaf=sky_hash(ix+iy/3,iy);
                            if (leaf<13) color=sky_mix(color,wood_scale(leaf<5?0xff513820:0xffae6d29,light),
                                              (unsigned)((4-distance)*edge*54));
                        }
                    }
                }
                /* The strongest corner shadow and the cool wet tint can
                   coincide. Keep all three factors in the unsigned range. */
                if (env->detail) k=fmaxf(k,.085f);
                if (env->paving_wet>0 && (unsigned)tx<128 && (unsigned)ty<128 &&
                !cache->sheltered[ty][tx] && !plane_patch(&env->app->map,tx,ty)) {
                if (env->decay&SUN_PAVING)
                    color=water_surface(env,x,y,color,distance,false,basin);
                /* Match the front's existing drying lag. Only the raised
                   edges of the worn brick catch the sky. */
                float dampness=env->paving_wet*fminf(1,.63f-.004f*broad);
                k*=1-.15f*dampness;
                if (patch>12 && distance<7) {
                    float glint=fminf(1,(patch-12)*.032f)*(7-distance)*dampness;
                    color=sky_mix(color,wood_scale(0xffa3afbf,1-.6f*env->air.darkness),
                                  (unsigned)(glint*11));
                }
            }
            /* Grey the worn crowns. Keep the red brick in the joints. */
                unsigned grey=((color>>16&255)+2*(color>>8&255)+(color&255))/4;
                color=sky_mix(color,0xff000000u+grey*0x010101u,(unsigned)(75+fmaxf(0,damp)*67));
                if (env->gothic==2 && patch+broad<-31)
                    color=sky_mix(color,wood_scale(0xff524b36,.89f-env->village_dusk*.002f),
                                  (unsigned)fminf(92,(-31-patch-broad)*1.8f));
            }
            uint32_t street=wood_rgb(((color>>16)&255)*(k-.085f*damp),((color>>8)&255)*k,
                                     (color&255)*(k+.07f*damp));
            if (env->detail && ((x>=28 && x<41 && y>=29 && y<36) ||
                                (x>=16 && x<22 && y>=17 && y<28)) &&
                !plane_patch(&env->app->map,tx,ty))
                return mansion_court(env,x,y,distance,patch,1-.31f*edge*edge,street);
            return street;
        }
        /* Leave a little of the near-field stone grain in the joints. */
        if (cache->profile==&stone_floor && distance<3) {
            unsigned pixel=((unsigned)(v*64)&63)*64+((unsigned)(u*64)&63);
            color=sky_mix(color,base[pixel],(unsigned)((3-distance)*26));
        }
        return wood_scale(color,1+variation*.68f);
    }
    float k=1-cache->profile->shade*.54f+variation+ground_drift(env,ix,iy);
    if (grass && (env->sunless&(SUN_CANOPY|SUN_LITTER))) {
        int cover=cache->cover[iy&1023][ix&1023];
        if (env->decay)
            color=woodland_decay(env,x,y,distance,color,cover,patch,broad,&k);
        if (!(env->decay&SUN_CANOPY) && (env->sunless&SUN_CANOPY))
            k*=1.f-cover*((env->region_reduced&SUN_CANOPY) ? .00104f : .00165f);
        if (!(env->decay&SUN_LITTER) && (env->sunless&SUN_LITTER) && cover>32 && distance<5) {
            /* Leaf fragments on warm soil, fading before subpixel scale. */
            int warm=patch+broad/2+cover/3;
            if (warm>((env->region_reduced&SUN_LITTER) ? 36 : 8)) {
                unsigned n=sky_hash(ix,iy);
                float fade=fminf(1,(5-distance)*.45f);
                unsigned amount=(unsigned)fminf(64,(warm-8)*.89f);
                uint32_t soil=0xff593925;
                if (n<39) {
                    /* Tapered curled silhouettes within the ground sample.
                       A half-leaf highlight breaks the uniform tile edges. */
                    unsigned u=(unsigned)(int)floor(x*128)&7;
                    unsigned v=(unsigned)(int)floor(y*128)&7;
                    if (n&1) v=7-v;
                    static const uint8_t leaf[8]={0,96,120,124,62,30,6,0};
                    if ((leaf[v]>>u)&1) {
                        soil=n<14 ? 0xffc08742 : 0xff986133;
                        amount=u+v>7 ? 98 : 159;
                    }
                }
                color=sky_mix(color,wood_scale(soil,1-.67f*env->air.darkness),(unsigned)(amount*fade));
            }
        }
    }
    return wood_rgb(((color>>16)&255)*(k+patch*.0006f),((color>>8)&255)*k,(color&255)*(k-patch*.0005f));
}

/* Tint the already lit stone. Keep the shade ramp and contact shadows
   under both the olive tips and the darker, cooler growth. */
static inline unsigned ivlis_tone(uint32_t c) {
    return (((c>>16)&255)+2*((c>>8)&255)+(c&255))/4;
}

static uint32_t ivlis_moss(unsigned l) {
    unsigned olive=l>65 ? 65 : l;
    unsigned r=l*(50+olive/6)/64, g=l*19/16, b=l*(38-olive/5)/64;
    return 0xff000000u | (r<<16) | ((g>255 ? 255 : g)<<8) | b;
}

/* Check the actual side and switch frame. These SSI panels include a
   painted rock surround on the same texture as their controls. */
static inline bool ivlis_stone(unsigned art,unsigned x,unsigned y,unsigned ink) {
    if ((art>=160 && art<=163) || art==169 || art==170) return true;
    switch (art) {
        case 346: /* Wooden exit. Allow the rocky shoulders around the arch. */
            return y<16 || x<6 || x>57 || ink==8 || ink==9 || (ink>=152 && ink<=155);
        case 347: return ink<36 || ink>44;                   /* entrance seal */
        case 348: case 349: case 350:                        /* barrier frame */
            return ink>=203 && ink<=214;
        case 351: return (ink<10 || ink>12) && ink!=204;     /* keyhole */
        case 352: case 353: case 354: case 355:              /* light fittings */
            return ink==8 || ink==9 || (ink>=152 && ink<=155) || (ink>=203 && ink<=214);
        case 445: case 446:                                  /* cord up/down */
            return ink<177 || ink>187;
        default: return false;                               /* magic and unknown art */
    }
}

static inline uint32_t ivlis_wall(const WoodlandCache *w,const RayHit *hit,
                                  unsigned y,unsigned ink,unsigned index) {
    /* The texture column can be mirrored. Use the unflipped intersection
       for growth so consecutive faces of a wall share one field. */
    unsigned u=(hit->side ? hit->x : hit->y)*32u+(unsigned)(hit->texture_u*32);
    unsigned v=(hit->side ? hit->y : hit->x)*17u+y/3;
    unsigned edge=y<12 ? y : y>115 ? (y<128 ? 127-y : 0) : 12;
    int broad=w->shade[v&255][u&255];
    unsigned band=1+edge*2/3+broad/18;
    /* Growth follows the painted greens and shaded fissures, independent
       of distance, current lighting, wall solidity and player position. */
    int wet=w->shade[(v+y/2+u/4)&255][(2*u+137)&255]-119+(128-broad)/2;
    static const uint8_t growth[256]={
        [152]=60,[153]=60,[154]=60,[155]=60,[156]=60,[157]=60,[203]=17,[8]=17
    };
    wet+=growth[ink]+(y>95 ? ((int)y-95)*2 : 0);
    unsigned amount=wet<0 ? 0 : wet>56 ? 224 : wet*4;
    return sky_mix(w->weather[band][index],w->moss[band][index],amount);
}

static uint32_t woodland_floor(const Environment *env,const Wall *w,double x,double y,
                               unsigned shade,double distance,uint32_t original) {
    const WoodlandCache *cache=env->woodland;
    const Woodland *region=cache->profile;
    unsigned m=0;
    while (m<region->count && w!=cache->material[m]) ++m;
    if (m==region->count || (!env->regional && !region->floor_only && !m)) return original;
    const uint32_t *tile=cache->ground[m][shade];
    if (region==&ivlis_rock) {
        /* Start at the prefiltered half-size level. Retain the painted
           grain close up, without a second full bilinear fetch per pixel. */
        unsigned u=(unsigned)(int)floor(x*64),v=(unsigned)(int)floor(y*64);
        unsigned i=(u&63)+64*(v&63);
        uint32_t c=tile[4096+((u>>1)&31)+32*((v>>1)&31)];
        if (distance<3) c=sky_mix(c,tile[i],(unsigned)((3-distance)*44));
        else {
            uint32_t far=tile[5120+((u>>2)&15)+16*((v>>2)&15)];
            c=distance>=6 ? far : sky_mix(c,far,(unsigned)((distance-3)*85));
        }
        int variation=cache->shade[(v>>2)&255][(u>>2)&255]-128;
        unsigned fx=u&63,fy=v&63;
        int tx=(int)floor(x),ty=(int)floor(y);
        int edge=0;
        if ((fx<9 || fx>54) && material(env->app,tx+(fx<9 ? -1 : 1),ty))
            edge=fx<9 ? 9-fx : fx-54;
        if ((fy<9 || fy>54) && material(env->app,tx,ty+(fy<9 ? -1 : 1))) {
            int side=fy<9 ? 9-fy : fy-54;
            if (side>edge) edge=side;
        }
        int wet=cache->shade[(v+43)&255][(u+v/2)&255]-128-variation/2+edge*10;
        if (m) wet-=38;
        unsigned amount=wet<0 ? 0 : wet>64 ? 192 : wet*3;
        c=sky_mix(c,cache->growth[ivlis_tone(c)],amount);
        if (!m && (env->sunless&SUN_SEEP) && wet>5) {
            /* Follow the same fractures as the original moss pass. */
            float soak=fminf(1,(wet-5)*.021f);
            float strength=!(env->region_reduced&SUN_SEEP) && env->interior==2 ? soak : .5f*soak;
            c=wood_scale(c,1-.23f*strength);
            if (variation>14 && distance<4)
                c=sky_mix(c,0xff90886b,(unsigned)(strength*(4-distance)*9));
        }
        return wood_scale(c,1+variation*.0031f-edge*.034f);
    }
    if (cache->refined) return refined_ground(env,tile,x,y,distance,m==0 && !region->floor_only);
    /* Vary only the grass. Rotating a painted road would change its route. */
    unsigned u=(unsigned)(int)floor(x*64),v=(unsigned)(int)floor(y*64);
    if (!m) {
        unsigned flip=sky_hash(u>>6,v>>6);
        if (flip&1) u^=63;
        if (flip&2) v^=63;
    }
    unsigned at=(v&63)*64+(u&63);
    if (!env->regional && !cache->verge[m][at]) return original;
    unsigned half=4096+((v>>1)&31)*32+((u>>1)&31);
    unsigned quarter=5120+((v>>2)&15)*16+((u>>2)&15);
    uint32_t color;
    if (distance<4) color=sky_mix(tile[at],tile[half],(unsigned)(42+distance*53));
    else if (distance<9) color=sky_mix(tile[half],tile[quarter],(unsigned)((distance-4)*51));
    else color=tile[quarter];
    unsigned a=(unsigned)(int)floor(x*16)&255,b=(unsigned)(int)floor(y*16)&255;
    float variation=(cache->shade[b][a]-128.f)*.0025f;
    variation+=ground_drift(env,a,b);
    color=wood_scale(color,1-region->shade*.54f+variation);
    return env->regional ? color : sky_mix(original,color,cache->verge[m][at]);
}

/* Continuous noise on closed rings. Each ring is outside the entire
   playable rectangle. Ray/circle intersections give the ridges fixed world
   positions, natural parallax and a common seam at a full turn. */
static float ridge_noise(double turn,unsigned count,unsigned seed) {
    double u=turn*count;
    int i=(int)floor(u);
    float t=(float)(u-i);
    return (sky_hash((unsigned)i&(count-1),seed)*(1-t)
           +sky_hash((unsigned)(i+1)&(count-1),seed)*t)/255.f;
}

static void prepare_horizon(WoodlandCache *cache,const SceneCamera *camera,
                            const GdMap *map,unsigned dark) {
    if (cache->horizon_ready && cache->x==camera->x && cache->y==camera->y &&
        cache->yaw==camera->yaw && cache->dark==dark) return;
    const Woodland *p=cache->profile;
    double cx=map->width*.5,cy=map->height*.5;
    double x=camera->x-cx,y=camera->y-cy,dx=cos(camera->yaw),dy=sin(camera->yaw);
    double bound=hypot(cx,cy);
    const double radius[]={bound+70,bound+25,bound+5};
    const uint32_t base[]={p->ridge,p->hills,p->canopy};
    for (int j=0;j<HORIZON_SIZE;++j) {
        double side=(j-2*HORIZON_RES)/(double)HORIZON_RES;
        double inv=1/sqrt(1+side*side),rx=(dx+dy*side)*inv,ry=(dy-dx*side)*inv;
        double along=x*rx+y*ry;
        HorizonRay *ray=&cache->horizon[j];
        ray->inverse_length=(float)inv;
        double bx=fabs(rx)<1e-8 ? 1e6 : (copysign(cx-1,rx)-x)/rx;
        double by=fabs(ry)<1e-8 ? 1e6 : (copysign(cy-1,ry)-y)/ry;
        ray->border=(float)fmax(.5,fmin(bx,by));
        for (int k=0;k<3;++k) {
            double dist=sqrt(along*along+radius[k]*radius[k]-x*x-y*y)-along;
            double turn=atan2(y+dist*ry,x+dist*rx)/(2*PI);
            unsigned seed=93+k*19;
            float crest=ridge_noise(turn,16,seed);
            float fold=ridge_noise(turn,64,seed+1);
            float grit=ridge_noise(turn,256,seed+2);
            float fine=ridge_noise(turn,1024,seed+3);
            float h=.34f+.64f*crest+.25f*fold+.12f*grit+.035f*fine;
            if (k==0) ray->crag=.035f*(grit+fine*.48f);
            if (k==2) {
                float needles=ridge_noise(turn,4096,seed+4);
                h+=.24f*grit+.18f*fine+.10f*needles;
                ray->undergrowth=.49f+.32f*fold+.23f*grit+.15f*needles;
            }
            ray->top[k]=(float)((p->heights[k]*h-camera->eye_height)/dist);
            float facing=ridge_noise(turn+.001,64,seed+1)-ridge_noise(turn-.001,64,seed+1);
            float shade=.74f+.22f*fold+.20f*grit+.08f*fine+facing;
            uint32_t color=wood_scale(base[k],shade);
            color=sky_mix(color,p->air,(unsigned)fmin(142,dist*(.58+p->haze*.55)));
            ray->color[k]=sky_mix(color,wood_scale(color,.21f),dark);
        }
    }
    cache->horizon_ready=true;
    cache->x=camera->x;cache->y=camera->y;cache->yaw=camera->yaw;cache->dark=dark;
}

static uint32_t distant_pixel(const WoodlandCache *cache,SceneSlope slope,double offset,
                              uint32_t scene,bool ground) {
    if (slope.forward<=0 || fabs(offset)>2*slope.forward) return scene;
    int index=(int)(2*HORIZON_RES+.5+HORIZON_RES*offset/slope.forward);
    const HorizonRay *ray=&cache->horizon[index];
    float rise=(float)(slope.rise/slope.forward)*ray->inverse_length;
    if (ground && rise*ray->border < -EYE_HEIGHT) return scene;
    for (int k=2;k>=0;--k) {
        if (rise>ray->top[k]) continue;
        uint32_t color=ray->color[k];
        if (k<2) {
            float depth=ray->top[k]-rise;
            if (!k && depth<.095f) {
                /* Coarse sunlit facets follow the crags in world space. */
                unsigned shade=depth<ray->crag ? 0 : depth<2*ray->crag ? 38 : 68;
                color=sky_mix(color,ray->color[1],shade);
            }
            color=sky_mix(color,ray->color[k+1],(unsigned)fminf(136,depth*940));
        }
        if (ground) {
            /* A bank of ground cover breaks up the line where the map
               ends. Keep the original ground between the eye and the edge. */
            float height=1+rise*ray->border/EYE_HEIGHT;
            float t=fminf(1,height*ray->undergrowth*1.14f);
            color=wood_scale(color,.84f+.18f*ray->undergrowth);
            return sky_mix(scene,color,(unsigned)(256*t));
        }
        return color;
    }
    return scene;
}
#endif

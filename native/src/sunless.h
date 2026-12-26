#ifndef MIST_SUNLESS_H
#define MIST_SUNLESS_H

/* Resolve the eight appended preferences once before dispatch. The private
   comparison mask can only suppress effects, never enable a disabled one. */
enum {
    SUN_CANOPY=1, SUN_LITTER=2, SUN_CHAPEL=4, SUN_VAULT=8,
    SUN_SEEP=16, SUN_SPLASH=32, SUN_PAVING=64, SUN_ASH=128
};
static unsigned sunless_mask(const App *a,Environment *env) {
    if (!env->air.enabled || a->profile!=PROFILE_ENHANCED) return 0;
    const char *s=SDL_getenv("MIST_SUNLESS");
    unsigned mask=s ? (unsigned)strtoul(s,NULL,0) : 255;
    env->region_reduced=0;
    for (unsigned i=FX_CANOPY;i<=FX_ASH;i++) {
        unsigned bit=1u<<(i-FX_CANOPY);
        if (effect(a,i)==2) mask&=~bit;
        if (effect(a,i)==1 || !env->air.full) env->region_reduced|=bit;
    }
    switch(a->level) {
    case 23: case 24:
        if (a->hide_original_entities) return 0;
        return mask & (SUN_CANOPY | (env->air.full ? SUN_LITTER : 0));
    case 0: case 1: case 2:
        return effect(a,FX_INTERIOR)==2 ? 0 : mask & SUN_CHAPEL;
    case 3: case 4: case 6: case 7: case 15:
        return effect(a,FX_INTERIOR)==2 ? 0 : mask & SUN_VAULT;
    case 5: return effect(a,FX_INTERIOR)==2 ? 0 : mask & SUN_SEEP;
    case 11:
        return effect(a,FX_WEATHER)==2 ? 0 : mask & (SUN_PAVING|SUN_SPLASH);
    case 16: case 17: return mask & SUN_ASH;
    default: return 0;
    }
}

/* Soft overlapping crowns, including an offset lobe. Cache maximum cover
   instead of summing it, so dense groves retain the painted ground. */
static void crown(WoodlandCache *w,int x,int y,unsigned seed) {
    int radius=17+(seed&7);
    for (int j=-radius;j<=radius;j++) for (int i=-radius;i<=radius;i++) {
        unsigned u=x+i,v=y+j;
        if (u>=1024 || v>=1024) continue;
        int d=i*i+j*j;
        int other=(i-6)*(i-6)+(j+5)*(j+5);
        int falloff=190-(d<other ? d : other)*225/(radius*radius);
        if (falloff<=0) continue;
        int texture=w->shade[(v*2)&255][(u*2)&255]-128;
        int k=falloff*(184+texture)/256+(d<32 ? 32-d : 0);
        if (k>w->cover[v][u]) w->cover[v][u]=(uint8_t)(k>255 ? 255 : k);
    }
}
/* Shared, tile-continuous moisture on ordinary floors. Smooth value
   noise in world space with a finer layer of broken edges. No wall
   adjacency, event or visibility bits enter this sample. */
static inline unsigned damp_field(double x,double y) {
    int u=(int)floor(x*16),v=(int)floor(y*16);
    unsigned a=(unsigned)u>>5,b=(unsigned)v>>5;
    unsigned i=(unsigned)u&31,j=(unsigned)v&31;
    unsigned top=sky_hash(a,b)*(32-i)+sky_hash(a+1,b)*i;
    unsigned bottom=sky_hash(a,b+1)*(32-i)+sky_hash(a+1,b+1)*i;
    return ((top*(32-j)+bottom*j)>>10)+(sky_hash(u/2,v/2)>>4);
}

static inline uint32_t sunless_floor(const Environment *e,double x,double y,uint32_t c) {
    unsigned damp=damp_field(x,y);
    unsigned l=((c>>16&255)+2*(c>>8&255)+(c&255))/4;
    unsigned amount=damp>121 ? damp-121 : 0;
    if ((e->region_reduced&e->sunless) || e->interior==1) amount/=2;
    if (e->sunless&SUN_VAULT) {
        /* Leave dry portions intact. Cool the low ground with a narrow
           band of silt at the edge, with less blue in the ochre crypts. */
        if (damp<80) return c;
        unsigned weight=amount+(damp-80)/4;
        unsigned r=l*53/100,g=l*79/100,b=l*(e->app->level==6 ? 92 : 73)/100;
        return sky_mix(c,0xff000000u|(r<<16)|(g<<8)|b,weight);
    }
    /* Cold flagstones, warm direct lighting applied in the subsequent pass. */
    unsigned r=l*70/100,g=l*86/100,b=l*97/100;
    return sky_mix(c,0xff000000u|(r<<16)|(g<<8)|b,33+amount);
}
#endif

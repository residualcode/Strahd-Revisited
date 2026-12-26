#ifndef MIST_DECAY_H
#define MIST_DECAY_H

/* Private review switch. Reduced settings always keep the Sunless path. */
static unsigned decay_mask(const App *a,const Environment *e) {
    if (!e->sunless || !e->air.full) return 0;
    const char *s=SDL_getenv("MIST_DECAY");
    if (s && !strcmp(s,"0")) return 0;
    if ((e->sunless&(SUN_CHAPEL|SUN_VAULT|SUN_SEEP)) && effect(a,FX_INTERIOR)) return 0;
    if ((e->sunless&(SUN_PAVING|SUN_SPLASH)) && effect(a,FX_WEATHER)) return 0;
    return e->sunless & ~e->region_reduced;
}

/* Two tones along a curled leaf and a forked stick with a dark underside.
   The 1/8-cell stamps never move with the canopy. */
static inline uint32_t litter(double x,double y,uint32_t c,float fade,bool barren) {
    unsigned i=(unsigned)(int)floor(x*128), j=(unsigned)(int)floor(y*128);
    unsigned h=sky_hash(i>>4,j>>4);
    if (h>78 || (barren && h>6)) return c;
    unsigned u=i&15,v=j&15;
    if (h&1) u=15-u;
    if (h&2) v=15-v;
    if (h&4) {unsigned t=u; u=v; v=t;}
    if (h<7) {
        int d=(int)v-(int)(3+u/2+(u>8));
        if (u>0 && u<15 && (d==0 || d==1 || (u>=7 && u<11 && v==15-u)))
            return sky_mix(c,d==1 ? 0xff1d1814 : 0xffaa8961,(unsigned)(183*fade));
    } else {
        static const uint16_t shape[]={0,0,0x10,0x78,0xf8,0x1fc,0x3f8,0xff0,
                                       0x7f0,0x7e0,0xfc0,0xe00,0x1000,0,0,0};
        if ((shape[v]>>u)&1) {
            uint32_t tone=h<44 ? 0xffbc632b : 0xffdfa342;
            if (v>u+1) tone=sky_mix(tone,0xff361b10,152);
            return sky_mix(c,tone,(unsigned)(211*fade));
        }
    }
    return c;
}

static inline uint32_t woodland_decay(const Environment *e,double x,double y,double distance,
                                       uint32_t c,int cover,int patch,int broad,float *scale) {
    float sun=1-e->air.darkness;
    if (e->decay&SUN_CANOPY) {
        unsigned i=(unsigned)(int)floor(x*64),j=(unsigned)(int)floor(y*64);
        int broken=e->woodland->shade[(j+i/4)&255][(i-j/4)&255]-128;
        float gap=atm_unit((broken+patch*.33f+broad*.32f+e->sway-12)*.029f);
        *scale*=1.13f-.00293f*cover+gap*sun*.52f;
        if (gap>0) c=sky_mix(c,0xffd7bf73,(unsigned)(57*sun*gap));
    }
    if ((e->decay&SUN_LITTER) && distance<6 && cover>27) {
        float bed=atm_unit((cover-89-broad+patch*.58f)*.018f);
        float fade=atm_unit((6-distance)*.4f);
        float light=.31f+.69f*sun;
        if (bed>0) {
            c=sky_mix(c,wood_scale(0xff764523,light),(unsigned)(113*bed*fade));
            c=litter(x,y,c,light*fade*bed,false);
        }
    }
    return c;
}

/* Follow the existing ceiling source. The pool centre and falling water
   share the same subcell coordinates, including when motion is disabled. */
static inline void seep_site(unsigned n,double *u,double *v) {
    *u=.19+.01*n;
    *v=.27+.015*(n%29);
}

static inline uint32_t water_surface(const Environment *e,double x,double y,uint32_t c,
                                      double distance,bool cave,float basin) {
    if (distance>=7 || !e->woodland || (!cave && basin>18)) return c;
    int a=(int)floor(x),b=(int)floor(y);
    float depth;
    unsigned i=(unsigned)(int)floor(x*64),j=(unsigned)(int)floor(y*64);
    const uint8_t (*s)[256]=e->woodland->shade;
    int fine=s[(j+i/4)&255][i&255]-128;
    if (cave) {
        unsigned n=sky_hash(a,b);
        if (n>55) return c;
        double u,v;
        seep_site(n,&u,&v);
        float dx=(x-a-u)*(2.4f+.15f*(n%8)),dy=(y-b-v)*(3.f+.18f*(n%7));
        dx+=dy*((int)(n%11)-5)*.084f;
        float margin=fminf(fminf(x-a,1-(x-a)),fminf(y-b,1-(y-b)));
        depth=fminf(1-dx*dx-dy*dy+fine*.010f,margin*11-.36f);
    } else {
        depth=(e->paving_wet-.68f)*1.16f-basin*.022f+fine*.006f-.62f;
    }
    if (depth<-.18f) return c;
    float fade=atm_unit((7-distance)*.37f)*(cave ? 1 : (1-.76f*e->air.darkness)*atm_unit(e->paving_wet*2));
    float pool=atm_unit((depth+.18f)*4);
    float lip=atm_unit(1-fabsf(depth)*11);
    int line=s[(j*3+i/8)&255][(i/2)&255]-128;
    uint32_t hue=cave ? 0xff405664 : 0xff9aacc3;
    c=sky_mix(c,hue,(unsigned)((cave ? 110 : 153)*fade*pool));
    if (line>22 || lip>0)
        c=sky_mix(c,0xffc2d1d1,(unsigned)(fade*pool*(lip*62+atm_unit((line-22)*.023f)*44)));
    return c;
}

/* Wall-local strands. Only plain masonry on surveyed faces, above the
   player's reach. No queries for adjacent or concealed cells. */
static inline uint32_t masonry(const Environment *e,const RayHit *hit,unsigned art,
                                double z,uint32_t c) {
    bool chapel=e->decay&SUN_CHAPEL;
    unsigned level=e->app->level;
    bool rock=level==7 && (art==257 || art==259);
    bool dry=level==3 && (art==270 || art==273 || art==276);
    bool crypt=level==6 && art==310;
    if (!(rock || dry || crypt || (chapel && ((art>=62 && art<=65) || art==499 || art==68)))) return c;
    if (z>.52 && z<1.09) return c;
    unsigned u=(unsigned)(hit->texture_u*128);
    if (z>1 && level==1 && art!=68) return c;
    unsigned seed=sky_hash(hit->x,hit->y);
    if (z<=.52) {
        float seep=(sky_hash(u/8+seed,hit->y)*.0011f+.24f-z)*3;
        float weight=atm_unit(seep)*atm_unit((.52f-z)*6);
        if (weight>0) {
            c=wood_scale(c,1-.48f*weight);
            c=sky_mix(c,dry ? 0xff967043 : 0xff48604f,(unsigned)(weight*(dry ? 43 : 69)));
        }
        return c;
    }
    bool arch=level==1 && hit->x==23 && hit->y==5 && art==68 && hit->side;
    if (arch && e->daybeam>0 && u>42 && u<86 && (c&255)>(c>>16&255)+15) {
        float light=atm_unit(1-abs((int)u-64)*.045f)*atm_unit((z-2.04f)*6);
        c=sky_mix(c,0xff9ec6e0,(unsigned)(light*e->daybeam*138));
    }
    if (hit->distance>5 || !(arch || (dry && hit->side && hit->y==39 && hit->x==15) ||
          (rock && !hit->side && hit->x==41 && hit->y==15))) return c;
    const GdMap *map=&e->app->map;
    if ((map->cells[hit->y*map->width+hit->x]&0x1880) || gd_cell_event(map,hit->x,hit->y)) return c;
    int x=(!dry && (seed&1)) ? 127-(int)u : (int)u;
    int y=(int)(((arch ? 2.625 : WALL_HEIGHT)-z)*128);
    if (x<0 || x>48 || y<0 || y>51) return c;
    /* A low rock overhang has no perpendicular post. Hang a broken
       scallop between two ceiling anchors instead of a triangular fan. */
    if (rock) {
        int sag=x*(48-x)/40;
        if (y==sag || (x<33 && y==sag*2) || (x==17 && y>=sag && y<41) ||
            (x==32 && y>=sag && y<=sag*2))
            c=sky_mix(c,0xffb7afa3,(unsigned)(88*atm_unit((5-hit->distance)*.45f)));
        return c;
    }
    int span=x+y+x*y/24;
    bool radial=span<50 && (x==y || x==y*3 || x*3==y || x==1 || y==1);
    bool loop=span==12 || abs(span-24)<=1 || abs(span-35)<=1 || abs(span-49)<=1;
    bool strand=(x==12 && y>25 && y<47);
    if (loop || radial || strand)
        c=sky_mix(c,0xffb2aca1,(unsigned)((radial ? 119 : 74)*atm_unit((5-hit->distance)*.45f)));
    return c;
}
#endif

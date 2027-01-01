/* A coarse, reusable soil mask. Stamp only stock burial clusters and
   the approaches between real exits. Texture grain stays in world space. */
typedef struct ChurchGround {
    struct ChurchStone *stone;
    unsigned area, orchard, funeral;
    bool yard, polish;
    /* Lower bound on the first possible wall along a narrow fan. */
    float clear[256];
    unsigned char earth[512][640];
    unsigned char shade[512][640];
    uint8_t tile[1024][1280];
} ChurchGround;

#include "church_procession.h"

static void earth_patch(ChurchGround *g,float x,float y,float w,float h,unsigned power) {
    for (int j=SDL_max(0,(int)((y-h)*8));j<512 && j<(y+h)*8;j++) {
        float v=((j+.5f)*.125f-y)/h;
        for (int i=SDL_max(0,(int)((x-w)*8));i<640 && i<(x+w)*8;i++) {
            float u=((i+.5f)*.125f-x)/w;
            int value=(int)((1-u*u-v*v)*power)+((int)sky_hash(i,j)-128)/6;
            if (value>g->earth[j][i]) g->earth[j][i]=(unsigned char)SDL_min(value,255);
        }
    }
}

/* Project occupied unit squares onto the horizontal camera plane.
   Even a closed door or a hidden wall shortens the bound. Fall back
   to normal rays outside the fan and for any near-plane ambiguity. */
static void church_clearance(ChurchGround *g,const App *a,const SceneCamera *c) {
    double dx=cos(c->yaw),dy=sin(c->yaw),radius=(fabs(dx)+fabs(dy))*.5;
    for (int i=0;i<256;i++) g->clear[i]=64;
    for (unsigned y=0;y<a->map.height;y++) for (unsigned x=0;x<a->map.width;x++) {
        if (!(a->map.cells[y*a->map.width+x]&63)) continue;
        double u=x+.5-c->x,v=y+.5-c->y;
        double forward=u*dx+v*dy,side=u*dy-v*dx;
        double hi=forward+radius,lo=forward-radius;
        if (hi<=0 || lo>64 || fabs(side)>radius+2*hi) continue;
        if (lo<=.0001) {
            memset(g->clear,0,sizeof g->clear);
            return;
        }
        /* Bound side/depth over the whole square. A positive maximum
           occurs at the NEAR depth, a negative one at the far depth.
           Underestimating the right edge skips real wall hits on tilt. */
        double left=(side-radius)/(side<radius ? lo : hi);
        double right=(side+radius)/(side> -radius ? lo : hi);
        int start=(int)fmax(0,127+64*left),end=(int)fmin(255,129+64*right);
        for (int i=start;i<=end;i++) if (lo<g->clear[i]) g->clear[i]=(float)(lo-.0001);
    }
}

static void church_ground(App *a,Environment *env) {
    if (!a->soil) a->soil=calloc(1,sizeof(*a->soil));
    if (!a->soil) return;
    ChurchGround *g=a->soil;
    env->soil=g;
    const char *enabled=SDL_getenv("MIST_CHURCHYARD");
    const char *trees=SDL_getenv("MIST_YARD_TREES");
    const char *bier=SDL_getenv("MIST_YARD_BIER");
    bool yard=env->forgotten && (!enabled || strcmp(enabled,"0"));
    const char *switch_value=SDL_getenv("MIST_CHURCH_POLISH");
    bool polish=yard && (!switch_value || strcmp(switch_value,"0"));
    unsigned orchard=trees && !strcmp(trees,"A") ? 1 : trees && !strcmp(trees,"B") ? 2 : 3;
    g->funeral=bier && !strcmp(bier,"B") ? 2 : 1;
    if (polish) g->funeral=bier && !strcmp(bier,"A") ? 1 : bier && !strcmp(bier,"C") ? 3 : 2;
    if (g->area==a->level && g->yard==yard && g->polish==polish && g->orchard==orchard) return;
    g->polish=polish;
    g->yard=yard;
    g->orchard=orchard;
    g->area=a->level;
    memset(g->earth,0,sizeof g->earth);
    memset(g->shade,0,sizeof g->shade);
    if (g->yard) yard_surface(g,a);
    bool cemetery=a->level==8;
    for (unsigned j=0;j<a->map.height;j++)
        for (unsigned i=0;i<a->map.width;i++)
            if (material(a,i,j)) earth_patch(g,i+.5f,j+.5f,1.52f,1.52f,128);
    for (unsigned i=0;i<a->map.placement_count;i++) {
        const GdPlacement *p=&a->map.placements[i];
        if (!p->in_bounds || p->hidden || (p->type_id!=85 && p->type_id!=119)) continue;
        float x=p->x_fixed/65536.f,y=p->y_fixed/65536.f;
        earth_patch(g,x,y+.37f,.55f,1.08f,240);
        for (int row=-5;row<=12;row++) for (int col=-5;col<=5;col++) {
            unsigned u=(int)(x*8)+col,v=(int)(y*8)+row;
            if (u>=640 || v>=512) continue;
            int edge=col*col+(row-3)*(row-3)/3;
            int shadow=128-5*edge;
            if (row<2) shadow+=42;
            if (shadow>0) g->shade[v][u]=(unsigned char)shadow;
        }
    }
    static const int paths[][4]={{78,50,45,52},{45,52,24,51},{24,51,23,46},{24,51,10,55},
        {10,55,6,62},{31,2,31,9},{31,9,21,11},{21,11,18,14},{31,9,35,17},{35,17,31,30}};
    for (int i=cemetery?5:0;i<(cemetery?10:5);i++) {
        const int *p=paths[i];
        for (int step=0;step<=96;step++) {
            float t=step/96.f,s=.24f*sinf(t*8)*sinf(t*PI);
            float x=.5f+p[0]+(p[2]-p[0])*t+s,y=.5f+p[1]+(p[3]-p[1])*t-s;
            earth_patch(g,x,y,1.05f,1.16f,200+sky_hash(step/4,i)/6);
        }
    }
}

static uint32_t church_soil(const Environment *env,float x,float y,uint32_t colour) {
    if (!(x>=0 && y>=0 && x<80 && y<64)) return colour;
    unsigned grit=sky_hash((int)(x*42),(int)(y*42));
    int i=(int)(x*8),j=(int)(y*8);
    unsigned earth=env->soil->earth[j][i];
    unsigned fleck=sky_hash(i+(grit&1),j+((grit>>1)&1));
    unsigned grey=(((colour>>16)&255)+2*((colour>>8)&255)+(colour&255))>>2;
    unsigned v=(grey*6+grit+fleck)>>3;
    unsigned soil=earth>grit ? 0xff644736 : fleck<96 ? 0xff49472d : 0xff7c704c;
    if (grit<7) soil=fleck>160 ? 0xffb49b72 : 0xff352a29;
    unsigned light=env->soil_light+(v>>1);
    uint32_t result=sky_mix(0xff17171c,soil,light);
    if (env->paving_wet>0 && fleck<87 && earth>124)
        result=sky_mix(result,grit>237 ? 0xff9a9392 : 0xff282837,
                       (unsigned)(env->paving_wet*135));
    if (earth<138) result=sky_mix(result,colour,(138-earth)/3);
    if (env->forgotten) {
        unsigned shadow=env->soil->shade[j][i];
        if (shadow) result=sky_mix(result,0xff201a20,shadow);
        if (earth>132 && grit<16) result=sky_mix(result,fleck>136 ? 0xff916534 : 0xff51412d,112);
    }
    return env->soil->yard ? yard_soil(env,x,y,light,result,grit) : result;
}

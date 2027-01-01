/* Strahd exterior roofs. Rectangles are roof wings in map units, not
   collision or visibility cells. Intersecting pitches form their valleys
   in the depth buffer. Style bits 3 and 4 indicate upstairs and timber. */
typedef struct { int16_t x,y; uint8_t w,h,style; } VillageWing;
/* Ryszard's dwelling, western woods (map 24). Both ridges run north-south
   over the existing wall rings. The exterior door is at (46,35). */
static const VillageWing dwelling_wings[] = {
    {46,40,4,3,16}, {46,33,7,7,2}
};
static const VillageWing village_wings[] = {
    {92,8,4,4,16},
    {22,12,15,15,14}, {36,12,19,15,14}, {41,10,14,9,14}, {31,22,12,7,14},
    {84,12,6,6,21},
    {98,14,5,5,20},
    {91,19,6,6,19},
    {76,21,6,6,18}, {82,21,3,3,18},
    {101,21,6,6,17},
    {108,25,5,5,16}, {109,29,3,3,16},
    {93,32,9,5,22}, {93,30,5,3,22},
    {74,31,6,6,21},
    {84,31,7,6,20}, {86,36,5,3,20},
    {103,34,5,5,19},
    {110,37,4,4,18},
    {87,42,6,8,1}, {94,43,4,7,1},
    {99,42,8,8,0},
    {64,47,7,7,6},
    {11,52,8,9,5}, {7,51,7,6,5}, {15,50,5,3,5}, {14,60,5,3,5}, {17,53,3,5,5},
    {75,50,7,8,4},
    {22,52,5,11,3}, {27,57,3,6,3},
    {49,52,5,12,2}, {46,57,8,7,2}, {53,52,3,6,2},
    {34,53,9,5,1}, {34,57,8,7,1},
    {87,55,8,6,0}, {85,58,10,3,0},
    {90,64,9,5,6}, {90,68,5,3,6}, {96,68,3,3,6},
    {106,64,6,8,5}, {104,66,8,4,5},
    {72,65,11,14,12}, {67,72,13,10,12}, {71,69,6,7,12}, {76,76,5,5,12},
    {20,68,5,5,19},
    {47,68,6,7,2}, {53,68,3,4,2},
    {29,69,6,8,1},
    {38,71,5,6,0},
    {57,74,7,5,6}, {59,72,5,3,6},
    {11,73,8,5,5}, {15,77,5,5,5},
    {93,74,6,6,4},
    {105,76,7,8,3},
    {37,80,12,6,2},
    {53,81,5,6,1},
    {88,84,12,8,0}, {88,81,5,3,0},
    {6,82,6,6,22},
    {65,84,5,6,5},
    {76,84,5,5,4}, {73,84,8,3,4},
    {114,84,6,6,3},
    {24,86,5,11,2}, {14,87,5,7,2}, {19,90,3,7,2}, {22,92,7,5,2},
    {33,89,6,6,17},
    {70,91,5,5,16},
    {104,91,6,13,6}, {110,98,6,6,6},
    {45,92,7,10,5}, {52,99,5,3,5}, {42,96,10,4,5},
    {78,98,6,7,4}, {80,95,4,3,4},
    {92,97,7,16,3}, {87,97,12,6,3}, {87,107,12,6,3},
    {28,99,5,5,2}, {25,99,8,3,2},
    {61,99,5,7,1},
    {36,104,5,6,0},
    {67,110,10,6,6}, {70,106,4,4,6}, {77,112,3,4,6},
    {49,107,8,10,5}, {44,107,3,8,5}, {57,107,3,5,5}, {47,109,10,4,5},
    {104,108,8,12,4}, {115,108,7,12,4}, {112,117,10,3,4},
    {75,119,5,5,19},
    {86,119,15,7,2},
};

/* Outlying rooflines are entirely beyond the playable perimeter.
   Upper floors use only surveyed solid wings without event cells. */
static const VillageWing outskirts[] = {
    {-10,30,6,9,10},     {-13,40,9,6,1},     {-9,49,6,6,11},
    {-12,79,8,7,9},     {-10,86,6,10,14},     {-16,98,8,6,2},
    {132,19,6,8,17},     {131,28,8,6,11},     {135,35,6,7,9},
    {132,69,7,6,10},     {131,75,5,8,12},     {134,85,9,6,14},
    {65,-11,7,8,9},     {72,-14,8,7,11},     {86,-12,7,8,18},
    {37,132,7,6,14},     {46,131,9,6,9},     {55,134,6,7,11},
};
static const struct { uint8_t x,y; float height; } lofts[] = {
    {94,43,0.88f},
    {64,47,1.06f},
    {29,69,0.93f},
    {93,74,1.05f},
    {53,81,1.02f},
    {14,87,0.85f},
    {33,89,0.64f},
    {70,91,0.71f},
    {110,98,0.82f},
    {78,98,0.94f},
    {36,104,1.0f},
    {67,110,0.83f},
    {104,108,0.97f},
};

typedef struct { float x,y,z,u,v; } RoofVertex;
/* The original ground floor is always authoritative. Indices below
   identify solid wings in village_wings. The first six also suit Reduced. */
static const struct { unsigned wing; float lift; } upper_bays[] = {
    {31,1.10f},
    {34,1.22f},
    {35,0.92f},
    {50,1.34f},
    {24,1.33f},
    {42,1.20f},
    {56,0.94f},
    {68,1.24f},
    {70,0.81f},
    {76,1.15f},
    {82,1.04f},
    {83,0.81f},
};
static const VillageWing back_row[] = {
    {-10,14,7,9,10},
    {-13,21,6,9,1},
    {-9,100,6,6,13},
    {131,39,6,5,11},
    {131,61,9,8,2},
    {134,96,6,9,13},
    {102,-11,6,8,9},
    {109,-12,8,6,3},
    {79,131,8,7,11},
    {88,132,7,9,8},
};

/* The finish describes a group of joined wings, never the social
   position of a named occupant. The two boarded wings are isolated
   footprints with no actor, event or entrance in the village survey. */
static enum PropertyFinish wing_finish(unsigned i) {
    if (i>=1 && i<=4) return VD_CIVIC;
    if (i>=44 && i<=47) return VD_INN;
    if (i==72 || i==87) return VD_WORN;
    if ((i>=24 && i<=28) || i==35 || i==36 || i==55 || i==56 ||
        i==59 || i==60 || (i>=74 && i<=78)) return VD_PATCHED;
    if ((i>=32 && i<=34) || i==42 || i==43 || i==49 || i==50 ||
        i==61 || i==62) return VD_KEPT;
    return VD_COMMON;
}

static void village_properties(WoodlandCache *c) {
    for (unsigned i=0;i<SDL_arraysize(village_wings);++i) {
        VillageWing w=village_wings[i];
        for (int y=w.y;y<w.y+w.h;++y)
            for (int x=w.x;x<w.x+w.w;++x) c->property[y][x]=wing_finish(i);
    }
}

enum RoofMaterial { TILE, PLASTER, EAVE, BRICK, LOFT, TOWER, METAL, ASHLAR, NAVE, ROSE, MARKER, CAMPANILE, GALLERY, FIRED_CLAY, PEDIMENT, VAULT, PALL, BIER, CRYPT, BARK, RINGER, LUNA };
typedef struct {
    RoofVertex p[5];
    int count, first, end;
    enum RoofMaterial material;
    unsigned colour;
    float shade, width, height, eyes;
    unsigned age;
    float stack, dusk, hinge;
    bool weathered, triple, single;
    unsigned gothic;
    bool boarded, repaired;
    unsigned detail;
    float bay_scale;
    unsigned blank;
    bool mansion, cabin, duchy;
    float glint, gaze[3];
} RoofFace;

/* A clear street edge doesn't guarantee clear slate higher up. These
   surveyed pitches meet another wing. As in upper_bays, the numbers
   index village_wings. The sign selects the slope across the ridge. */
static void joined_dormers(RoofFace *face, unsigned wing, int side, bool raised) {
    switch (side*(int)wing) {
    case 28: case 32: case 65: case 71:
        face->eyes=0; /* The valley occupies the entire usable bay. */
        return;
    case 45: /* Bring the outer tavern vents in from the hips. */
        face->eyes=2.45f;
        return;
    case 81: /* One clear bay between the two cross gables. */
        face->single=true;
        face->triple=false;
        face->eyes=1.22f;
        return;
    /* Only the negative-u half of these slopes has clearance. Distances
       are in map units from the ridge midpoint, not screen offsets. */
    case -25: face->eyes=1.35f; break; /* Clear of the tall gable at x=11. */
    case  33: face->eyes=1.60f; break;
    case -66: face->eyes=2.41f; break;
    case  68: if (raised) return; break;
    case -82: case 83: break;
    case  97: face->eyes=3.43f; break;
    default: return;
    }
    face->single=face->triple=false;
    face->blank=6; /* Keep just the first bay, subject to open_frontage. */
}

/* Project once per frame. Only transparent wisps and small leaf
   fragments use this pool. No world actors or campaign timers. */
typedef struct {
    float x,y,depth,rx,ry,opacity;
    uint32_t colour;
} VillageMote;

typedef struct {
    VillageMote motes[96];
    unsigned visible;
    float dx,dy,sine,cosine,light;
    double seconds;
    struct Air wind;
} MoteBatch;

/* Isolated ridges only. Perch state belongs to this render cache. */
static const unsigned rook_wings[]={8,20,29,35,44,58,66};
typedef struct {
    double start;
    bool away;
    float x,y,depth,scale,flap,opacity;
    int facing;
} RoofBird;

enum { ROOF_FACE_CAPACITY=54+(SDL_arraysize(village_wings)+SDL_arraysize(outskirts)+SDL_arraysize(back_row))*11
                   +(SDL_arraysize(lofts)+SDL_arraysize(outskirts)+SDL_arraysize(upper_bays)+SDL_arraysize(back_row))*5 };
typedef struct RoofFrame {
    /* Four pitches, five eave faces, at most two chimney sides. */
    RoofFace faces[ROOF_FACE_CAPACITY];
    /* Each face is tested only within the 16-line bands it overlaps.
       Indices preserve submission and depth tie order. */
    uint16_t band_count[(VIEW_H+15)/16];
    uint16_t band[(VIEW_H+15)/16][ROOF_FACE_CAPACITY];
    unsigned count;
    float dx,dy,sine,cosine,light;
    bool refined, mist, forgotten, patina, yard, polish;
    const uint32_t *palette;
    float lift, cornice, slope;
    unsigned tile, mosaic;
    struct ChurchStone *stone;
    MoteBatch particles;
    RoofBird birds[SDL_arraysize(rook_wings)];
    unsigned nearby;
} RoofFrame;

static RoofVertex roof_lerp(RoofVertex a, RoofVertex b, float t) {
    return (RoofVertex){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,
                        a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t};
}

/* Clip the convex face at the eye, then interpolate inverse depth and
   perspective-correct material coordinates across each worker's rows. */
static void roof_face(RoofFrame *r, const SceneCamera *c, RoofFace face,
                      RoofVertex a, RoofVertex b, RoofVertex d, RoofVertex e) {
    RoofVertex q[]={a,b,d,e};
    int n = d.x==e.x && d.y==e.y && d.z==e.z ? 3 : 4;
    for (int i=0;i<n;++i) {
        float x=q[i].x-c->x,y=q[i].y-c->y,z=q[i].z-c->eye_height;
        float depth=x*r->dx+y*r->dy;
        q[i].x=x*r->dy-y*r->dx;
        q[i].y=depth*r->sine-z*r->cosine;
        q[i].z=depth*r->cosine+z*r->sine;
    }
    const float near_z=.05f;
    face.count=0;
    for (int i=0;i<n;++i) {
        RoofVertex p=q[i], next=q[(i+1)%n];
        if (p.z>=near_z) face.p[face.count++]=p;
        if ((p.z>=near_z)!=(next.z>=near_z))
            face.p[face.count++]=roof_lerp(p,next,(near_z-p.z)/(next.z-p.z));
    }
    if (face.count<3 || r->count>=SDL_arraysize(r->faces)) return;
    float left=c->width, right=0, top=c->height, bottom=0;
    for (int i=0;i<face.count;++i) {
        RoofVertex *p=&face.p[i];
        p->z=1/p->z;
        p->x=c->width*.5f+c->focal*p->x*p->z;
        p->y=c->height*.5f+scene_vertical_focal(c)*p->y*p->z;
        p->u*=p->z; p->v*=p->z;
        left=fminf(left,p->x); right=fmaxf(right,p->x);
        top=fminf(top,p->y); bottom=fmaxf(bottom,p->y);
    }
    if (r->forgotten) {
        if (right<=0 || left>=c->width || bottom<=0 || top>=c->height) return;
        top=fmaxf(top,0); bottom=fminf(bottom,c->height);
    }
    if (left>=right || top>=bottom) return;
    face.first=(int)top; face.end=(int)ceilf(bottom);
    if (r->forgotten) {
        for (int b=face.first/16;b<=(face.end-1)/16;b++)
            r->band[b][r->band_count[b]++]=(uint16_t)r->count;
    }
    r->faces[r->count++]=face;
}

static RoofVertex roof_point(float x,float y,bool swap,float u,float v,float z,float s,float t) {
    return (RoofVertex){x+(swap?v:u),y+(swap?u:v),z,s,t};
}

/* Short projected upper floors never replace a source wall. */
/* Test the whole opening against the neighbouring street. Never wrap
   shutters round a corner or put a dormer into an adjoining pitch. */
static bool open_frontage(const App *a,float x,float y,float dx,float dy) {
    for (int i=-1;i<=1;++i)
        if (material(a,(int)floorf(x+i*dx),(int)floorf(y+i*dy))) return false;
    return true;
}

static void loft_faces(const App *a,RoofFrame *r,const SceneCamera *c,RoofFace face,
                       float x,float y,float w,float h,float z,float lift) {
    if (face.gothic && z>lift) {
        /* Close the underside of the jetty seen from the street below. */
        face.material=EAVE;
        face.shade=.62f;
        roof_face(r,c,face,(RoofVertex){x-w,y-h,z-lift,0,0},(RoofVertex){x+w,y-h,z-lift,2*w,0},
                  (RoofVertex){x+w,y+h,z-lift,2*w,0},(RoofVertex){x-w,y+h,z-lift,0,0});
    }
    face.material=LOFT;
    face.height=lift;
    for (int n=0;n<4;++n) {
        float u=n<2 ? -w : w, v=n==0 || n==3 ? -h : h;
        float b=n%2 ? -u : u, d=n%2 ? v : -v;
        float span=2*(n%2?w:h);
        /* Fit a whole number of centred bays on every facade. A fixed
           two-cell repeat previously left half a window on odd spans. */
        if (face.detail) {
            unsigned count=(unsigned)floorf(span*.5f+.5f);
            face.bay_scale=2*count/span;
            face.blank=0;
            for (unsigned j=0;a && j<count;++j) {
                float t=(j+.5f)/count;
                if (!open_frontage(a,x+u+(b-u)*t,y+v+(d-v)*t,n%2?.46f:0,n%2?0:.46f))
                    face.blank|=1u<<j;
            }
        }
        face.shade=n%2 ? .91f : .78f;
        roof_face(r,c,face,(RoofVertex){x+u,y+v,z,0,0},(RoofVertex){x+b,y+d,z,span,0},
                  (RoofVertex){x+b,y+d,z-lift,span,lift},(RoofVertex){x+u,y+v,z-lift,0,lift});
    }
}

static void village_mote(MoteBatch *r,const SceneCamera *c,float x,float y,float z,
                         float radius,float aspect,float alpha,uint32_t colour) {
    float dx=x-c->x, dy=y-c->y;
    float forward=dx*r->dx+dy*r->dy, up=z-c->eye_height;
    float d=forward*r->cosine+up*r->sine;
    if (forward<.6f || d<=.3f || alpha<1 || r->visible>=SDL_arraysize(r->motes)) return;
    float px=c->width*.5f+(dx*r->dy-dy*r->dx)*c->focal/d;
    float py=c->height*.5f+(forward*r->sine-up*r->cosine)*scene_vertical_focal(c)/d;
    float rx=radius*c->focal/d, ry=rx*aspect;
    if (px+rx<0 || px-rx>=c->width || py+ry<0 || py-ry>=c->height) return;
    r->motes[r->visible++]=(VillageMote){px,py,forward,rx,ry,alpha,colour};
}

/* A single downwind direction for the hearths and street. Evaluate
   each puff from birth time so pauses do not leave a trail of spawns. */
static void chimney_smoke(MoteBatch *r,const SceneCamera *c,float x,float y,float top,unsigned seed) {
    float dist=hypotf(x-c->x,y-c->y);
    if (dist>=34) return;
    float fade=fminf(1,(34-dist)/13);
    double time=r->seconds*(1.9+.007*(seed%80))+seed;
    unsigned now=(unsigned)fmod(floor(time),65536);
    float phase=time-floor(time);
    unsigned count=r->wind.enabled && !r->wind.full ? 8 : 13;
    for (unsigned j=0;j<count;++j) {
        float t=(j+phase)/count;
        unsigned puff=sky_hash(seed,(now-j)&65535);
        float wobble=sinf(7*t+seed+(float)fmod(r->seconds*1.35,2*PI));
        float dx=t*(.9f+.8f*t+.24f*wobble);
        float dy=t*(.32f+.14f*cosf(8*t+seed)+.001f*puff);
        if (r->wind.moving) {
            dx*=.36f+.75f*r->wind.breeze;
            dy+=t*(r->wind.cross-.32f);
        }
        float opacity=(1-t)*(1-t)*fminf(1,t*17)*fade*(40+.11f*puff);
        village_mote(r,c,x+dx,y+dy,top+t*(2.45f+puff*.001f),.105f+t*.68f,
                     1.33f,opacity*(.77f+.23f*r->light),r->light>.75f?0xffaaa59d:0xff666573);
    }
}

static void street_leaves(MoteBatch *r,const App *a,const SceneCamera *c) {
    if (party_in_combat(a)) return;
    for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
        int gx=(int)c->x/6+i,gy=(int)c->y/6+j;
        unsigned seed=sky_hash(gx,gy);
        double times=r->seconds*(.09+.00045*seed)+seed/256.;
        float t=times-floor(times);
        if (t>.58f) continue;
        t/=.58f;
        float x=gx*6+5*t, y=gy*6+(seed%5)+.6f+1.15f*t;
        float dist=hypotf(x-c->x,y-c->y);
        if (dist<1 || dist>=8 || !map_walkable(&a->map,a->door_open,x,y,false)) continue;
        float wave=sinf(16*t+seed);
        float alpha=fminf(1,8-dist)*fminf(1,dist-1)*sinf(t*PI)*188;
        village_mote(r,c,x,y,.09f+wave*.044f+.16f*sinf(t*PI),.026f,
                     .36f+.48f*fabsf(wave),alpha,r->light>.75f?0xff825338:0xff45362c);
    }
}

/* A startled bird climbs clear of its own ridge before drifting across
   the wind. Returning from a different street can reveal a new perch. */
static void rooftop_bird(RoofFrame *r,const App *a,const SceneCamera *c,unsigned index,
                         float x,float y,float peak, double seconds) {
    RoofBird *b=r->birds+index;
    float dx=x-c->x,dy=y-c->y;
    /* The camera backs away on turns. Only party movement can startle a bird. */
    float distance=hypotf(x-a->x,y-a->y);
    if (distance>=21 || seconds<b->start) b->away=false;
    if (distance>=21) return;
    if (!b->away && distance<7.5f+.31f*(index%4)) {
        b->away=true;
        b->start=seconds;
    }
    float t=b->away ? seconds-b->start : 0;
    if (t>=3.8f) return;
    b->facing=index%2 ? 1 : -1;
    b->flap=sinf(19*t+.4f*index);
    float travel=t*fminf(1,1.8f*t);
    dx+=travel*2.85f;
    dy+=travel*(.96f+.42f*b->facing)+.23f*sinf(t*3);
    float up=peak+.16f-c->eye_height+t*1.48f+fminf(t*3,1)*(.32f+.043f*b->flap);
    float forward=dx*r->dx+dy*r->dy;
    float depth=forward*r->cosine+up*r->sine;
    if (forward<.6f || depth<=.3f) return;
    b->depth=forward;
    b->x=c->width*.5f+(dx*r->dy-dy*r->dx)*c->focal/depth;
    b->y=c->height*.5f+(forward*r->sine-up*r->cosine)*scene_vertical_focal(c)/depth;
    b->scale=c->focal/depth*(b->away?.046f:.023f);
    b->opacity=fminf(1,(21-distance)*.17f)*fminf(1,(3.8f-t)*1.6f);
    if (b->x+14*b->scale>=0 && b->x-14*b->scale<c->width &&
        b->y+9*b->scale>=0 && b->y-9*b->scale<c->height) r->nearby|=1u<<index;
}

static void bird_row(const RoofBird *b,uint32_t *pixels,const float *depth,float line,unsigned width) {
    static const char perch[][21]={
        "      ###           ","     #####          ","  ####+###          ",
        " ######+###         ","     ##++###        ","     ####+++##      ",
        "     #####+++##     ","     ######++###    ","      #######+###   ",
        "       ####### ###  ","        ######  ### ","         #  #    ###",
        "         #  #     ##","        ##  ##      "
    };
    float y=(line-b->y)/b->scale;
    if (fabsf(y)>=9 || (!b->away && fabsf(y)>=7)) return;
    int end=(int)fminf(width,b->x+14*b->scale+1);
    for (int i=(int)fmaxf(0,b->x-14*b->scale);i<end;i++) {
        if (depth[i]<b->depth) continue;
        float x=(i+.5f-b->x)*b->facing/b->scale;
        uint32_t colour=0xff0d0e17;
        if (!b->away) {
            if (fabsf(x)>=10) continue;
            char mark=perch[(int)(y+7)][(int)(x+10)];
            if (mark==' ') continue;
            if (mark=='+') colour=0xff30303b;
        } else {
            float u=fabsf(x);
            float joint=-1.2f-2.7f*b->flap;
            float wing=u<6 ? joint*u/6 : joint+(u-6)*(.25f-.87f*b->flap);
            bool body=u<1.6f && y>-2.25f && y<2.8f;
            bool tail=u<1.1f+.24f*y && y>2 && y<4.2f;
            float fringe=u>8 ? .42f*sinf(5*x) : 0;
            if (!body && !tail && (u>12 || fabsf(y-wing)>1.65f-.114f*u+fringe)) continue;
        }
        pixels[i]=sky_mix(pixels[i],colour,(unsigned)(248*b->opacity));
    }
}

static uint32_t roof_colour(unsigned rgb, float scale);
#include "church_nave.h"
#include "church_art.h"
#include "church_stone.h"
#include "ringer.h"
#include "church_tower.h"
#include "church_yard.h"
#include "church_orchard.h"
#include "church_memorial.h"
#include "church_bier.h"

static RoofFrame *prepare_roofs(App *a,const SceneCamera *c,unsigned dusk,const struct Air *wind) {
    if (!a->roofs) a->roofs=calloc(1,sizeof(*a->roofs));
    RoofFrame *r=a->roofs;
    if (!r) return NULL;
    r->count=0;
    r->forgotten=(a->level==8 || a->level==CHURCH_GROUNDS) && church_refinement();
    r->yard=r->forgotten && a->soil && a->soil->area==a->level && a->soil->yard;
    r->polish=r->yard && a->soil->polish;
    if (r->forgotten) memset(r->band_count,0,sizeof r->band_count);
    r->stone=NULL;
    r->lift=0;
    r->cornice=7.24f;
    if (r->forgotten && a->level==CHURCH_GROUNDS && a->soil) {
        const char *finish=SDL_getenv("MIST_CHURCH_WEATHERING");
        r->patina=!finish || strcmp(finish,"0");
        r->palette=a->game.palettes[a->palette];
        if (!a->soil->stone) a->soil->stone=build_stone(texture_for(a,62));
        r->stone=a->soil->stone;
        const char *slope=SDL_getenv("MIST_PITCH"),*tile=SDL_getenv("MIST_TILE");
        r->slope=slope && !strcmp(slope,"50") ? 1.191754f :
                 slope && !strcmp(slope,"65") ? 2.144507f : 1.600335f;
        const char *image=SDL_getenv("MIST_MOSAIC");
        r->mosaic=image && !strcmp(image,"A") ? 1 : image && !strcmp(image,"C") ? 3 : 2;
        r->tile=tile && !strcmp(tile,"A") ? 0 : tile && !strcmp(tile,"B") ? 1 : 2;
        const char *study=SDL_getenv("MIST_NAVE");
        r->cornice=study && !strcmp(study,"A") ? 7.24f :
                   study && !strcmp(study,"B") ? 8.86f : 9.78f;
    }
    r->nearby=0;
    r->particles=(MoteBatch){.wind=*wind};
    r->dx=cos(c->yaw); r->dy=sin(c->yaw);
    r->sine=sin(c->pitch); r->cosine=cos(c->pitch);
    r->light=1-.063f*fmaxf(0,(float)daylight_at(&a->game,a->campaign.hour)-2);
    r->refined=effect(a,FX_OUTDOORS)==2;
    r->mist=r->refined && effect(a,FX_FOG);
    if (r->refined) r->light=1-.50f*dusk/256;
    if (a->level==8 || a->level==CHURCH_GROUNDS) {
        r->light*=1-.14f*valley_rain(a)+.32f*wind->flash;
        if (wind->moving && wind->full && !a->hide_original_entities) {
            if (a->level==8) rooftop_bird(r,a,c,2,30.5f,r->yard ? 12.12f : 14.5f,r->yard ? 4.20f : 3.3f,wind->seconds);
            else rooftop_bird(r,a,c,3,26.4f,47.04f,r->stone ? 7.61f : 8.21f,wind->seconds);
        }
    }
    if (r->forgotten) neglected_ground(r,c,a);
    if (a->level==8) {
        cemetery_roofs(r,c,WALL_HEIGHT+upper_wall(a,0x200));
        if (r->yard) forgotten_cross(r,c);
        return r;
    }
    if (a->level==CHURCH_GROUNDS) {
        church_roofs(a,r,c);
        if (r->polish) fallen_bier(r,c,a->soil->funeral);
        else if (r->yard) last_funeral(r,c,a->soil->funeral);
        return r;
    }
    bool cabin=a->level==24;
    bool motion=r->refined && effect(a,FX_MOTION) && a->animation;
    if (motion) {
        AnimationClock clock=a->animation[a->level];
        MoteBatch *batch=&r->particles;
        batch->seconds=clock.ticks*NPC_TICK_SECONDS+clock.remainder;
        batch->dx=r->dx; batch->dy=r->dy; batch->sine=r->sine; batch->cosine=r->cosine;
        batch->light=r->light;
        if (!cabin && !wind->enabled) street_leaves(batch,a,c);
    }
    unsigned local=cabin ? SDL_arraysize(dwelling_wings) : SDL_arraysize(village_wings);
    unsigned gothic=gothic_village(a), detail=village_detail(a);
    if (gothic) r->light*=.89f+.06f*dusk/256;
    unsigned total=local;
    if (!cabin && r->refined && effect(a,FX_DISTANT))
        total+=SDL_arraysize(outskirts)+(gothic==2 ? SDL_arraysize(back_row) : 0);
    for (unsigned i=0;i<total;++i) {
        bool far=i>=local;
        VillageWing wing=cabin ? dwelling_wings[i] : !far ? village_wings[i] : i-local<SDL_arraysize(outskirts) ?
                         outskirts[i-local] : back_row[i-local-SDL_arraysize(outskirts)];
        float w=wing.w, h=wing.h;
        float x=wing.x+w*.5f, y=wing.y+h*.5f;
        unsigned style=wing.style, seed=style&7;
        unsigned age=sky_hash(wing.x,wing.y);
        float lift=0;
        if (r->refined && !far && !cabin)
            for (unsigned j=0;j<SDL_arraysize(lofts);++j)
                if (lofts[j].x==wing.x && lofts[j].y==wing.y) lift=lofts[j].height;
        bool raised=false;
        if (gothic && !far)
            for (unsigned j=0;j<(gothic==2 ? SDL_arraysize(upper_bays) : 6);++j)
                if (upper_bays[j].wing==i) {
                    lift=upper_bays[j].lift;
                    raised=true;
                    break;
                }
        bool swap=cabin || h>w || (h==w && (i&1));
        float half=(swap?w:h)*.5f+.13f, length=(swap?h:w)*.5f+.13f;
        float z=WALL_HEIGHT+upper_wall(a,(style&8)?0x200:0);
        float rise=fminf(half*(.65f+.055f*(seed%4)),(style&8)?3.4f:2.55f);
        z+=lift;
        if (r->refined) rise*=.99f+(age%13)*.014f;
        float hip=seed==2 || seed==5 ? .78f*half : seed==4 || seed==6 ? .36f*half : 0;
        if (gothic) {
            /* A steeper pitch on the small wings. Retain the old ridge
               plan on the mansion and tavern, especially over their doors. */
            if (raised) { rise*=1.17f; hip=(age%3==0 ? .43f*half : 0); }
            else if (!(style&8)) rise*=1.02f+.027f*(age%6);
        }
        /* The two map 21 interior links sit under the broad north compound.
           Emphasise its existing entrance gable, without adding a church. */
        if (detail && i==4) {
            swap=true;
            half=w*.5f+.13f; length=h*.5f+.13f;
            rise=6.6f; hip=0;
        }
        if (cabin) {
            rise=(style&16) ? 1.15f : 3.18f;
            hip=0;
        }
        float ridge=length-hip, base=z+.10f, peak=base+rise;
        if (!far && !cabin && detail && wind->moving && wind->full) {
            for (unsigned j=0;j<SDL_arraysize(rook_wings);j++) if (i==rook_wings[j]) {
                float along=ridge*(i%2 ? -.52f : .52f);
                rooftop_bird(r,a,c,j,x+(swap?0:along),y+(swap?along:0),peak,wind->seconds);
            }
        }
        if ((x-c->x)*r->dx+(y-c->y)*r->dy < -2*(detail?fmaxf(length,half):length)-4) continue;
        RoofFace face={.width=half,.height=rise,.colour=(style&16)?3:seed%3};
        face.cabin=cabin;
        face.gothic=cabin ? 1 : gothic;
        face.detail=detail;
        face.mansion=detail && i==4;
        face.duchy=detail==2 && i>=1 && i<=4;
        bool neglected=detail && wing_finish(i)==VD_WORN;
        face.boarded=neglected || (gothic==2 && wing.x==24 && wing.y==86);
        face.repaired=gothic==2 && wing.x==34 && wing.y==53;
        face.weathered=r->refined;
        face.age=age;
        face.dusk=dusk/256.f;
        if (wind->moving && age%7==1)
            face.dusk*=.91f+.058f*sinf(wind->seconds*4.11f+age)+.032f*sinf(wind->seconds*7+seed);
        if (neglected || (detail && face.boarded)) face.dusk=0;
        if (detail==2 && !far && wind->moving && wind->full && !face.boarded && age%3==1) {
            float gust=fmaxf(0,sinf(wind->seconds*.47f+age)-.67f);
            face.hinge=gust*.24f*(.81f+.19f*sinf(2.4f*wind->seconds));
        }
        float shift=ridge*(i%2?.54f:-.45f);
        bool chimney=length>=2.5f && (i%3!=0 || raised);
        face.stack=chimney ? shift : -100;
        if (lift || far) {
            float jetty=raised ? .096f : .045f;
            loft_faces(far?NULL:a,r,c,face,x,y,w*.5f+jetty,h*.5f+jetty,z,far?z:lift);
        }
        for (int sign=-1;sign<=1;sign+=2) {
            float side=sign*half, end=sign*length, tip=sign*ridge;
#define RP(u,v,z,s,t) roof_point(x,y,swap,u,v,z,s,t)
            face.material=TILE;
            /* Wide clay and slate pitches carry eyebrow vents. Keep them
               clear of intersecting hips on the short end faces. */
            face.eyes=length>=3 && !(style&16) && (seed!=0 || (style&8)) ?
                fminf(1.62f,length*.40f) : 0;
            face.triple=r->refined && face.eyes && length>4.4f && (age%3==0 || (style&8));
            if (face.triple) face.eyes=fminf(length*.51f,2.85f);
            face.single=gothic && !(style&16) && !face.triple &&
                        ((length<3 && length>1.92f) || (age%5==1 && length<4.2f));
            if (face.single) face.eyes=1.25f;
            if (detail && face.eyes) {
                float room=length-.63f*hip-.36f;
                if (room<1.38f) face.eyes=0;
                else if (face.eyes+1.35f>room) {
                    face.single=true; face.triple=false; face.eyes=1.22f;
                }
            }
            face.blank=0;
            if (detail && !far && face.eyes) {
                joined_dormers(&face,i,sign,raised);
                for (int j=-1;j<=1;++j) {
                    if (!face.eyes || (face.blank&(1u<<(j+1)))) continue;
                    RoofVertex pt=RP(j*face.eyes,side,base,0,0);
                    if (!open_frontage(a,pt.x,pt.y,swap?0:1,swap?1:0))
                        face.blank|=1u<<(j+1);
                }
            }
            /* A few occupied attics after dark. In roof coordinates the
               party moves along u, regardless of which way it is looking.
               Keep the reflection inside the slit even at grazing angles. */
            face.glint=0;
            if (a->level==11 && r->refined && !far && face.eyes && !face.boarded &&
                dusk>224 && (age%3==2 || age%7==4)) {
                float across=sign*(swap ? c->x-x : c->y-y)-half;
                float along=swap ? c->y-y : c->x-x;
                float night=(dusk-224)/32.f;
                float distance=sqrtf(across*across+along*along);
                float fade=fminf(1,fmaxf(0,(23-distance)*.1f));
                face.glint=night*fade*fminf(1,fmaxf(0,across*.6f))*(.8f+.04f*(age%6));
                for (int j=-1;j<=1;++j) {
                    float delta=along-j*face.eyes;
                    face.gaze[j+1]=motion ? .195f*delta/sqrtf(delta*delta+.40f*across*across+1) : 0;
                }
            }
            face.shade=sign==(swap?-1:1)?1.05f:.74f;
            roof_face(r,c,face,RP(-length,side,base,-length,0),RP(length,side,base,length,0),
                      RP(ridge,0,peak,ridge,rise),RP(-ridge,0,peak,-ridge,rise));
            face.shade=sign==(swap?1:-1)?.95f:.69f;
            face.glint=0;
            face.triple=face.single=false;
            /* Hip triangles and joining valleys are poor sites for a window. */
            face.eyes=!detail && hip && half>=4 && (style&8) ? half*.29f : 0;
            face.material=hip?TILE:PLASTER;
            RoofVertex apex=RP(tip,0,peak,0,rise);
            if (face.duchy && face.mansion && sign==1) {
                /* Eleven brick steps on the existing outer gable plane.
                   Each overlaps the pitch along the entire top edge. */
                for (int bay=-5;bay<=5;bay++) {
                    float l=(bay-.5f)*half/5.5f,h=(bay+.5f)*half/5.5f;
                    float top=rise*(1-fmaxf(0,abs(bay)-.5f)/5.5f)+.21f;
                    roof_face(r,c,face,RP(end,l,base,l,0),RP(end,h,base,h,0),
                            RP(end,h,base+top,h,top),RP(end,l,base+top,l,top));
                    /* Solid copings, short returns and a rear skin against
                       the tile slope. These faces stay inside the eave. */
                    RoofFace back=face;
                    float rear=end-.24f;
                    back.material=BRICK;
                    back.shade=.68f;
                    float low=rise*(1-fmaxf(fabsf(l),fabsf(h))/half)-.03f;
                    roof_face(r,c,back,RP(rear,l,base+low,l,low),RP(rear,h,base+low,h,low),
                            RP(rear,h,base+top,h,top),RP(rear,l,base+top,l,top));
                    for (int j=0;j<2;j++) {
                        float pos=j ? h:l;
                        float z0=rise*(1-fabsf(pos)/half)-.03f;
                        roof_face(r,c,back,RP(rear,pos,base+z0,0,z0),RP(end,pos,base+z0,0,z0),
                                RP(end,pos,base+top,0,top),RP(rear,pos,base+top,0,top));
                    }
                    back.shade=1.04f;
                    roof_face(r,c,back,RP(rear,l,base+top,l,top),RP(rear,h,base+top,h,top),
                            RP(end,h,base+top,h,top),RP(end,l,base+top,l,top));
                }
            } else roof_face(r,c,face,RP(end,-half,base,-half,0),RP(end,half,base,half,0),apex,apex);
            face.material=EAVE;
            roof_face(r,c,face,RP(-length,side,z,-length,0),RP(length,side,z,length,0),
                      RP(length,side,base,length,.1f),RP(-length,side,base,-length,.1f));
            roof_face(r,c,face,RP(end,-half,z,-half,0),RP(end,half,z,half,0),
                      RP(end,half,base,half,.1f),RP(end,-half,base,-half,.1f));
        }
        /* Soffit closes the overhang when looking up from a doorstep. */
        roof_face(r,c,face,RP(-length,-half,z,0,0),RP(length,-half,z,0,0),
                  RP(length,half,z,0,0),RP(-length,half,z,0,0));
#undef RP
        if (!chimney) continue;
        x+=swap?.22f:shift; y+=swap?shift:.22f;
        face.material=BRICK;
        float top=peak+.34f+.09f*(i%5);
        /* Hearth locations are wing origins, independent of draw order. */
        if (motion && ((wing.x==72 && wing.y==65) || (wing.x==34 && wing.y==53) ||
                       (wing.x==37 && wing.y==80) || (wing.x==78 && wing.y==98) ||
                       (wing.x==76 && wing.y==21) || (raised && i==42)))
            chimney_smoke(&r->particles,c,x,y,top,age);
        for (int k=0;k<4;++k) {
            float u=k<2?-.18f:.18f, v=k==0||k==3?-.18f:.18f;
            float b=k%2? -u:u, d=k%2?v:-v;
            if ((k%2?y-c->y+v:x-c->x+u)*(k%2?v:u)>=0) continue;
            face.shade=k%2?.73f:1;
            roof_face(r,c,face,(RoofVertex){x+u,y+v,top,0,0},(RoofVertex){x+b,y+d,top,.36f,0},
                      (RoofVertex){x+b,y+d,base,.36f,top-base},(RoofVertex){x+u,y+v,base,0,top-base});
        }
    }
    return r;
}

static uint32_t roof_colour(unsigned rgb, float scale) {
    unsigned red=((rgb>>16)&255)*scale, green=((rgb>>8)&255)*scale, blue=(rgb&255)*scale;
    return 0xff000000u | red<<16 | green<<8 | blue;
}

/* A boarded loft bay. Bare limewash, a sill and dark braces carry the
   original wall rhythm up into the new wings. No street-level doors. */
static uint32_t loft_colour(const RoofFace *f,float u,float v,float light,float depth) {
    if (f->detail) u*=f->bay_scale;
    unsigned bay=(unsigned)fmaxf(0,u*.5f);
    unsigned patch=sky_hash(bay,f->age);
    float s=u-2*bay,t=v/f->height;
    float x=fabsf(s-1);
    float tone=.82f+.09f*(patch/255.f)+.07f*t;
    if (t>.65f) tone-=.08f;
    if (x>.73f) tone-=.06f;
    unsigned rgb=(f->age&1)?0xb29b83:0xa69b8a;
    if (t<.22f) tone*=.65f+t*1.5f;
    if (t<.10f || t>.86f || x>.94f || (x>.83f && t>.71f))
        rgb=0x472e26;
    else if (!(f->blank&(1u<<(bay&31))) && (patch%3 || bay==1) && x<.36f && t>.19f && t<.79f) {
        rgb=0x241d1c;
        /* Shorten the inside edge about the outer hinge. Leave the
           frame stationary and do not animate boarded bays. */
        float gap=(s>1 && patch%6!=1) ? f->hinge : 0;
        if (x>.026f+gap && x<.30f && t>.235f && t<.73f) {
            rgb=patch%2 ? 0x684639:0x493e37;
            if (fmodf(x-gap*(.30f-x)*3.3f,.095f)<.016f) rgb=0x342925;
            if (fabsf(t-.32f)<.024f || fabsf(t-.64f)<.024f) rgb=0x382824;
        } else if (f->age%7==1 && bay==1 && x<.025f && t>.28f && t<.68f)
            return sky_mix(0xff211914,0xffd18a49,(unsigned)(f->dusk*202));
    } else if (!(patch%3) && fabsf(x-(t-.10f)*1.23f)<.055f) rgb=0x54352a;
    if (depth<18) {
        unsigned flake=sky_hash((unsigned)fabsf(u*26),(unsigned)fabsf(v*43)+f->age);
        tone*=.94f+.12f*(flake/255.f);
    }
    if (f->gothic) {
        if (t>.69f) tone*=1-.76f*(t-.69f);
        if (t>.10f && t<.16f) tone*=.65f;
        if (x>.70f && x<.84f) tone*=.86f;
        if (f->boarded && t<.72f) tone*=.72f;
        if (!(f->blank&(1u<<(bay&31))) && x<.37f && t>.22f && t<.74f && (f->boarded || patch%6==1) &&
            (fabsf(t-.48f-(s-1)*.52f)<.048f || (f->boarded && fabsf(t-.47f+(s-1)*.37f)<.06f)))
            rgb=0x664630;
    }
    return roof_colour(rgb,tone*light*f->shade);
}

/* Low-frequency patches bind the patina to courses, with the most
   contrast in sheltered seams. No frame or simulation seed is used. */
static uint32_t aged_tile(const RoofFace *f,float u,float v,float s,int row,
                          float depth,unsigned rgb,float *relief) {
    unsigned col=(unsigned)(int)floorf(s)+512;
    unsigned tile=sky_hash(col+f->age,row);
    unsigned area=sky_hash(col/4,(unsigned)row/3+f->age);
    float wear=.35f+.65f*(f->age/255.f);
    float distance=fminf(1,9/depth);
    float value=.82f+.00128f*area;
    if (tile<12) rgb=sky_mix(rgb,0x93654b,132);
    if (tile>244) rgb=sky_mix(rgb,0x332c31,124);
    if (area<45 && tile<158 && v<.64f*f->height)
        rgb=sky_mix(rgb,0x484929,(unsigned)(wear*(145-tile/2)));
    if (f->gothic) {
        /* Old tile runs, washed lime and dark streaks in the lee of
           the ridge. Keep the broken lines fixed to the roof courses. */
        value*=.94f+.00036f*tile;
        if (f->gothic==2) {
            unsigned wet=sky_hash(col/2,f->age);
            if (wet<62 && area<155) value*=.81f+wet*.002f;
            if (tile<5) value*=.58f;
            if (f->repaired && row>=3 && row<9 && col>=513 && col<521) {
                rgb=sky_mix(rgb,0x99513a,146);
                value=1;
            }
            if (area<76 && wet<127 && v<f->height*.58f)
                rgb=sky_mix(rgb,0x353622,58+tile/5);
        }
        if (v<.28f) value*=.78f+v*.78f;
    }
    if (v<.17f) value*=.8f;
    float run=fabsf(u-f->stack);
    if (run<.73f) value*=1-.47f*(1-run/.73f)*v/f->height;
    if (sky_hash(col/2,f->age)<50) value*=.79f+.21f*v/f->height;
    *relief*=1+(value-1)*wear*distance;
    return rgb;
}

static uint32_t roof_surface(const RoofFrame *r,const RoofFace *f,float u,float v,float light,float depth,unsigned shade) {
    static const unsigned tiles[]={0x534d51,0x874737,0x424453,0x59483c};
    if (f->material==CRYPT) return crypt_pixel(f,u,v,light);
    if (f->material==BARK) {
        unsigned x=(unsigned)(int)(u*77),y=(unsigned)(int)(v*39);
        float grain=.62f+.0013f*sky_hash(x,y)+.0017f*sky_hash(x+f->age,y/17);
        return roof_colour(v<.29f ? 0x36312a : 0x4a3830,light*grain*f->shade);
    }
    if (f->material==BIER) return bier_pixel(f,u,v,light);
    if (f->material==PALL) return pall_pixel(f,u,v,light);
    if (f->material==VAULT) return vault_relief(u,v,light*f->shade,f->age);
    if (f->material==MARKER) {
        unsigned chip=sky_hash((int)((u+1)*44),(int)(v*50));
        float scale=.73f+.0017f*chip;
        if (v<.18f) scale*=.65f;
        if (fabsf(u-.18f*v+.024f*(chip&1))<.013f) scale*=.48f;
        return roof_colour(v<.13f ? 0x706d4f : 0x898581,scale*light*f->shade);
    }
    if (r && f->material==RINGER) {
        if (u<0 || u>=64 || v<0 || v>=128) return 0;
        unsigned ink=ringer_ink(f->age,(unsigned)u,(unsigned)v);
        return ink ? roof_colour(r->palette[ink],light*f->shade) : 0;
    }
    if (r && f->material==GALLERY) return gallery_pixel(f,u,v,light);
    if (r && f->material==FIRED_CLAY) return spire_tile(r,f,u,v);
    if (r && r->stone && f->material==PEDIMENT) {
        if (f->width<4 && r->mosaic==3) {
            uint32_t p=sacred_roundel(r,-u,v-8.41f,.75f);
            if (p) return p;
        }
        float h=f->width>4 ? r->cornice : 7.58f;
        float edge=f->width*(1-(v-h)/f->height)-fabsf(u);
        float tone=edge<.09f ? 1.15f : edge<.21f ? .52f : .88f;
        if (f->width>4) {
            float slit=blind_lancet(fabsf(u),v-h-2.85f,1.66f);
            tone*=slit;
            if (r->tile && edge>.21f && slit==1) {
                unsigned chip=sky_hash((int)floorf(u*5),(unsigned)(v*6));
                float row=v*6-floorf(v*6);
                float contrast=fminf(1,8/depth);
                return roof_colour(r->tile==2 ? 0x71423c : 0x583f3b,
                          light*(.88f+contrast*(row<.17f ? -.26f : -.12f+.0013f*chip)));
            }
        }
        return block_colour(r,u,v,tone,stock_course(r,u,v,shade));
    }
    if (r && r->stone && f->material==NAVE) return abbey_bay(r,f->age,u,v,1,stock_course(r,u,v,shade));
    if (r && r->stone && f->material==ASHLAR) return block_colour(r,u,v,f->shade,stock_course(r,u,v,shade));
    if (f->material==NAVE) return church_bay(f,u,v,light*f->shade);
    if (r && r->stone && f->material==ROSE && u*u+(v-1.95f)*(v-1.95f)>2.65f)
        return block_colour(r,u,v+f->hinge,1,stock_course(r,u,v+f->hinge,shade));
    if (f->material==ROSE) return rose(u,v-1.95f,light*f->shade,f->dusk);
    if (f->material==ASHLAR) return nave_stone(u,v,light*f->shade);
    if (r && r->stone && f->material==CAMPANILE) return saxon_wall(r,f,u,v,shade);
    if (r && r->stone && f->material==TOWER) return belfry_pixel(r,f,u,v,light*f->shade,shade);
    if (f->material==TOWER) return tower_stone(u,v,light*f->shade,f->single);
    if (f->material==METAL) {
        float exposure=light*f->shade;
        if (r && r->stone) exposure=fminf(1.16f,exposure);
        return roof_colour(f->colour,exposure);
    }
    if (f->material==LOFT) return loft_colour(f,u,v,light,depth);
    unsigned rgb=tiles[f->colour];
    if (r && r->stone && r->tile && f->material==TILE) rgb=r->tile==1 ? 0x644541 : 0x80483b;
    float relief=1;
    if (f->material==TILE) {
        /* Bend the shingle courses over a pair of recessed attic vents.
           The warp fades to zero before the ridge and sides. */
        float course=fmaxf(v,0);
        if (f->eyes) {
            float x=fabsf(fabsf(u)-f->eyes)/fminf(1.12f,f->eyes*.79f);
            float y=v-.27f*f->height;
            float scale=1, offset=0;
            int bay=1;
            if (f->weathered) {
                if (!f->single && !(f->triple && fabsf(u)<f->eyes*.5f)) bay=u<0 ? 0 : 2;
                float center=(bay-1)*f->eyes;
                if (f->blank&(1u<<bay)) center=100;
                center+=center<0 ? -.035f : .024f;
                float width=fminf(1.16f,f->eyes*.78f)*(.92f+.014f*(f->age%13));
                if (f->gothic) width*=1.08f;
                offset=(u-center)/width;
                x=fabsf(offset);
                scale=1.05f+.017f*(f->age%9)+(center>0?.05f:0);
                y-=(center<0?.012f:-.018f)*f->height;
            }
            if (x<1 && y>=0) {
                float arch=scale*(1-x*x)*(1-x*x)*fminf(.52f,f->height*.26f);
                if (f->gothic) arch*=1.16f+.10f*(u<0);
                if (y<arch) {
                    if (y>arch-.075f || y<.042f) rgb=0x301e1a;
                    else if (x<.28f) rgb=0x100f14;
                    else rgb=x<.34f ? 0x50342b : 0xb48c6a;
                    if (f->weathered) {
                        if (x<.30f && y>.042f) rgb=0x0b090c;
                        else if (y<.042f) rgb=0x54332b;
                        else rgb=sky_mix(rgb,0x160f12,(unsigned)(154*y/arch));
                    }
                    if (f->gothic) {
                        if (y<.036f) rgb=0x251d1c;
                        else if (x<.34f || arch-y<.041f) rgb=0x09090d;
                        else if (arch-y<.07f) rgb=0x39211d;
                    }
                    uint32_t colour=roof_colour(rgb,light*f->shade);
                    if (f->glint && x<.28f && y>.042f && arch-y>.075f) {
                        /* Leave the middle of a triple dark. A tiny warm
                           core and soft falloff stay on the original pitch. */
                        if (f->triple && bay==1) return colour;
                        float dx=offset-f->gaze[bay];
                        float dy=y-.45f*scale*fminf(.52f,f->height*.26f);
                        float d2=dx*dx+dy*dy*.64f;
                        float halo=fmaxf(0,1-26*d2);
                        float core=fmaxf(0,1-305*d2);
                        colour=sky_mix(colour,0xffd36229u,(unsigned)(125*f->glint*halo*halo));
                        return sky_mix(colour,0xffffdf93u,(unsigned)(250*f->glint*core));
                    }
                    return colour;
                }
                float fade=fmaxf(0,1-(y-arch)/(.46f*f->height));
                course-=arch*fade*fade;
            }
        }
        int row=(int)(course*8);
        float s=u*5+.5f*(row&1), t=course*8-row;
        unsigned grain=((unsigned)(int)floorf(s)*2654435761u+(unsigned)row*2246822519u);
        relief=.88f+.016f*((grain^(grain>>13))&15);
        relief*=t<.17f?.72f:t>.84f?1.13f:s-floorf(s)<.09f?.82f:1;
        if (f->weathered) rgb=aged_tile(f,u,v,s,row,depth,rgb,&relief);
        if (r && r->stone) {
            unsigned patch=sky_hash((int)floorf((u+20)*1.46f),row/6);
            unsigned streak=sky_hash((int)floorf((u+20)*5),row/24);
            if (r->tile==2) {
                unsigned stain=sky_hash((int)((u+32)*2),row/18);
                if (stain<66 || patch<38) rgb=sky_mix(rgb,0x523839,114);
                else if (patch>207) rgb=0x75463b;
                relief*=1-.20f*fminf(1,1.3f*r->particles.wind.darkness);
            }
            if (v<.31f || patch<52) relief*=r->tile ? .86f : .74f;
            if (streak<39) relief*=r->tile ? .90f : .80f;
            if (patch<53 && v<.8f && streak<146) rgb=0x465043;
            else if (patch>231) rgb=r->tile ? sky_mix(rgb,0x594d4b,120) : 0x594d4b;
            else if ((grain&63)==0) rgb=0x26262c;
            if (v<.08f) rgb=0x26232a;
        }
        if (f->duchy) rgb=sky_mix(rgb,0xff983f2e,136);
        if (f->height-v<.07f) { rgb=0x392c2b; relief=1; }
    } else if (f->material==PLASTER) {
        if (f->duchy && f->mansion) {
            float by=fabsf(u)*5.5f/f->width;
            int bay=(int)(by+.5f);
            float top=f->height*(1-fmaxf(0,bay-.5f)/5.5f)+.21f;
            float d=fabsf(by-bay), head=top-v;
            int ix=(int)((u+8)*28),iy=(int)(v*42);
            uint32_t col=duchy_course(ix,iy,(iy/6+(ix/16)*2)%9==2);
            float arch=d+fmaxf(0,1.14f-head)*.56f;
            if (head<.19f) col=head<.08f?0xffbe8968:0xff693029;
            else if (head<.30f) col=0xff4b2824;
            else if (arch<.39f && v>.51f) {
                bool opening=bay<3 && head<2.8f;
                col=arch>.34f?0xffd48458:arch>.28f?0xff502526:
                    opening ? (d<.04f||iy%11<2?0xff593f34:0xff1a1920) :
                    d<.04f ? 0xff8c4230 : 0xffd2b88e;
                if (bay<3 && head>=2.8f && head<3.0f)col=0xff6d342b;
                if (bay<=2 && v<.96f && v>.7f)col=0xff924834;
            } else if (v<.34f) col=v<.17f?0xff5d3025:0xffd69965;
            return roof_colour(col,light*f->shade);
        }
        float edge=f->width*(1-v/f->height)-fabsf(u);
        float bay=f->width/3, post=fabsf(u)-roundf(fabsf(u)/bay)*bay;
        bool timber=edge<.14f || fabsf(post)<.049f || fabsf(v-.46f*f->height)<.045f ||
            fabsf(fabsf(u)-v*f->width/f->height)<.06f;
        relief=.94f+.01f*(((unsigned)(int)floorf(u*28)*17u+(unsigned)(int)(v*28)*37u)%8);
        rgb=timber?0x562b23:f->cabin?0x806248:f->colour==3?0x8a6743:0xb8a897;
        if (f->mansion) {
            /* Twin louvred lights between the large gable trusses.
               Preserve the central king post and the diagonal bracing. */
            float d=fabsf(fabsf(u)-.92f), h=v-.59f*f->height;
            if (!timber) rgb=0x9b8a78;
            if (d<.41f && h>-.66f && h<.72f-d)
                rgb=d>.335f || h<-.56f || h>.61f-d ? 0x442f26 :
                    fmodf(h+1,.16f)<.052f ? 0x654435 : 0x251e20;
            if (fabsf(v-.48f)<.105f) rgb=0x50342b;
        } else if (fabsf(u)<.20f && v>.52f*f->height && v<.52f*f->height+.32f &&
                   (!f->detail || (edge>.32f && fabsf(u)>.065f && f->width>1.55f)))
            rgb=fabsf(u)<.028f?0x633f32:0x221f21;
    } else if (f->material==EAVE) rgb=v>.065f?0x673e31:0x302427;
    else rgb=v<.11f?0x312626:fmodf(v,.12f)<.024f?0x67493f:0x865848;
    if (f->weathered && f->material==EAVE) {
        unsigned knot=sky_hash((unsigned)(int)floorf(u*12),f->age);
        rgb=v>.065f ? 0x5c4234 : 0x2d2120;
        relief=.73f+.0015f*knot;
    }
    if (f->gothic && f->material==PLASTER)
        relief*=.68f+.31f*fminf(1,(f->width*(1-v/f->height)-fabsf(u))*1.6f);
    float scale=light*f->shade*(1+(relief-1)*fminf(1,6/depth));
    return roof_colour(rgb,scale);
}

/* Draw before sprite composition. Motes never write depth, so cannot
   hide people, missiles or pickups. Test wall, roof and paving depths. */
static void village_motes(const MoteBatch *r,const SceneCamera *c,uint32_t *pixels,
                          const float *depth,float line,SceneSlope slope) {
    for (unsigned i=0;i<r->visible;++i) {
        const VillageMote *m=&r->motes[i];
        if (fabsf(line-m->y)>=m->ry) continue;
        if (slope.rise<0 && m->depth>-c->eye_height*slope.forward/slope.rise) continue;
        float dy=(line-m->y)/m->ry;
        int last=(int)fminf(c->width,m->x+m->rx+1);
        for (int x=(int)fmaxf(0,m->x-m->rx);x<last;++x) {
            if (depth[x]<m->depth) continue;
            float dx=(x+.5f-m->x)/m->rx;
            float f=1-dx*dx-dy*dy;
            if (f>0) pixels[x]=sky_mix(pixels[x],m->colour,(unsigned)(m->opacity*f*f));
        }
    }
}

/* Village material probes keep their original, context-free API. */
static inline uint32_t roof_texel(const RoofFace *f,float u,float v,float light,float depth) {
    return roof_surface(NULL,f,u,v,light,depth,0);
}

#include "peniscola_vault.h"

static void roof_rows(const Environment *env,const SceneCamera *c,uint32_t *pixels,unsigned stride,
                      const SceneOccluder *walls,int first,int end) {
    const RoofFrame *r=env->roofs;
    for (int y=first;y<end;++y) {
        float line=y+.5f;
        SceneSlope slope=scene_slope(c,line);
        float forward=slope.forward;
        /* Behind the cabin even tall forest sprites must respect the roof.
           The level camera normally discards these rows after compositing. */
        bool landmark=env->app->level==24 || env->church || env->luna;
        bool above=slope.rise>0 || env->church || env->luna;
        bool skip=forward<=0 || (!above && !r->particles.visible);
        if (skip && (c->pitch || !landmark)) continue;
        float depths[VIEW_W];
        float *depth=(c->pitch || landmark)?env->app->wall_depth+y*c->width:depths;
        if (!c->pitch)
            for (unsigned x=0;x<c->width;++x)
                depth[x]=y>=walls[x].top && y<walls[x].bottom ? walls[x].depth : INFINITY;
        if (skip) continue;
        unsigned span=r->forgotten ? r->band_count[y/16] : r->count;
        for (unsigned i=0;above && i<span;++i) {
            const RoofFace *f=&r->faces[r->forgotten ? r->band[y/16][i] : i];
            if (y<f->first || y>=f->end) continue;
            RoofVertex ends[2];
            int hits=0;
            for (int j=0;j<f->count && hits<2;++j) {
                RoofVertex a=f->p[j],b=f->p[(j+1)%f->count];
                if ((a.y>line)!=(b.y>line))
                    ends[hits++]=roof_lerp(a,b,(line-a.y)/(b.y-a.y));
            }
            if (hits!=2) continue;
            int left=ends[0].x>ends[1].x;
            RoofVertex l=ends[left], h=ends[1-left];
            if (h.x<=l.x) continue;
            int last=(int)fminf(c->width,ceilf(h.x-.5f));
            for (int x=(int)fmaxf(0,ceilf(l.x-.5f));x<last;++x) {
                RoofVertex p=roof_lerp(l,h,(x+.5f-l.x)/(h.x-l.x));
                float d=forward/p.z;
                /* Coincident surfaces on adjoining wings keep the first
                   material despite perspective interpolation roundoff. */
                if (d>=depth[x]*.99996f) continue;
                bool stone=r->stone && (f->material==NAVE || f->material==ASHLAR ||
                                          f->material==TOWER || f->material==CAMPANILE || f->material==PEDIMENT || f->material==ROSE);
                unsigned shade=0;
                if (stone) {
                    /* Same native light-table lookup, distance and parity
                       as the wall ray at this pixel, including camera tilt. */
                    unsigned lookup=((unsigned)fminf(7963,700*p.z)&~7u)/2;
                    unsigned pair=env->light[SDL_min(lookup,SCENE_LIGHT_MAX)];
                    shade=SDL_min(8u,(pair>>(light_parity(c,x,y)?8:0))&255u);
                }
                uint32_t colour=f->material==LUNA ?
                    luna_voussoir(env->luna,f,p.u/p.z,p.v/p.z,d) : r->stone ?
                    roof_surface(r,f,p.u/p.z,p.v/p.z,r->light,d,shade) :
                    roof_texel(f,p.u/p.z,p.v/p.z,r->light,d);
                if (!colour) continue; /* Open belfry */
                depth[x]=d;
                if (env->surface_depth) env->surface_depth[y*c->width+x]=d;
                if (r->mist && !stone && d>14)
                    colour=sky_mix(colour,roof_colour(0x747680,r->light),(unsigned)fminf(160,(d-14)*3));
                pixels[y*stride+x]=colour;
            }
        }
        if (r->nearby)
            for (unsigned j=0;j<SDL_arraysize(rook_wings);j++)
                if (r->nearby&(1u<<j)) bird_row(r->birds+j,pixels+y*stride,depth,line,c->width);
        if (r->particles.visible) village_motes(&r->particles,c,pixels+y*stride,depth,line,slope);
    }
}

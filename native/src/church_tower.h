/* Old Church Grounds. World-space roof planes over the two intersecting
   wall rings and the square porch. No cells, portals or placements change. */
static uint32_t tower_stone(float u,float z,float light,bool front) {
    z-=3;
    float x=fabsf(u);
    float arch=fmaxf(x-1.22f,z-9.16f+.57f*x+.29f*x*x);
    if (z>5.34f && arch<0) return 0;
    if (z<1.88f) {
        if (!front) return nave_stone(u,z+3,light);
        float arch=fabsf(u-.5f);
        float edge=z+.28f+.77f*arch+.26f*arch*arch;
        if (edge<1.58f) return roof_colour(edge<.78f ? 0x37303b : edge<.9f || edge>1.46f ?
            0xa39a8b : edge<1.12f ? 0x524954 : 0x807875,light);
        return nave_stone(u,z+3,light*(x>2.56f ? .72f : 1));
    }
    int row=(int)(z*4);
    float joint=(u+4)*2+.5f*(row&1), t=z*4-row;
    unsigned brick=sky_hash((int)joint,row);
    float tone=.84f+.0012f*brick;
    unsigned rgb=0x83818a;
    if (t<.12f || joint-floorf(joint)<.058f) tone*=.61f;
    if (x>1.91f || (z>5.14f && arch<.21f)) {
        rgb=0x9b9795;
        if (x>2.32f || arch<.055f) tone*=.63f;
    }
    if (z>9.19f || z<2.04f || fabsf(z-5.13f)<.16f)
        rgb=t<.45f ? 0x383743 : 0xaaa19b;
    /* Tarnished dial. Both hands have long since stopped. */
    float y=z-3.54f, d=u*u+y*y;
    if (d<1.78f) {
        rgb=d>1.57f ? 0x3c393c : d>1.39f ? 0xb09463 : 0x25222a;
        tone=.87f+.00067f*brick;
        if (d<1.33f && d>.79f && fabsf(sinf(6*atan2f(y,u)))<.17f) rgb=0xd6ba80;
        if (d<.016f || (fabsf(u+.54f*y)<.047f && y>0 && y<.88f)
            || (fabsf(y+.29f*u)<.061f && u>0 && u<.66f)) rgb=0xe7be77;
    }
    return roof_colour(rgb,tone*light);
}

/* Tapered square courses, including the slate spire and corner finials. */
static void church_course(RoofFrame *r,const SceneCamera *c,RoofFace f,
                          float x,float y,float z,float h,float base,float top) {
    for (int k=0;k<4;k++) {
        float dx=k==0 ? 1 : k==2 ? -1 : 0, dy=k==1 ? 1 : k==3 ? -1 : 0;
        f.shade=k==0 ? .8f : k==1 ? 1.12f : k==2 ? .98f : .68f;
        f.single=k==1;
        if (r->stone && f.material==TOWER)
            f.boarded=(c->x-x)*dx+(c->y-y)*dy<base;
        f.height=h-z;
#define CORNER(w,s,v) (RoofVertex){x+(dx-s*dy)*w,y+(dy+s*dx)*w,v,s*w,f.material==TOWER?v:v-z}
        roof_face(r,c,f,CORNER(base,-1,z),CORNER(base,1,z),CORNER(top,1,h),CORNER(top,-1,h));
#undef CORNER
    }
}

#include "church_belfry.h"

/* In the crossing the nave wall runs stop at the transept corners.
   Above each lower slope the exposed part of the wall is a triangle.
   Its short end is the exact intercept with the nave cornice. */
static void church_abutment(RoofFrame *r,const SceneCamera *c,bool porch,float plane,
                             float half,float eave,float ridge,float cornice) {
    if (porch ? c->y<=plane : (c->x-plane)*(plane-24)<=0) return;
    float run=porch ? 3 : 6;
    float pitch=(ridge-eave)/half;
    float cut=fmaxf(0,(ridge-cornice)/pitch);
    for (int sign=-1;sign<=1;sign+=2) {
        float end=porch && sign<0 ? 1.5f : run; /* tower return */
        if (end<=cut) continue;
        RoofFace wall={.material=ASHLAR,.shade=porch ? 1.02f : plane<24 ? .8f : .94f};
#define RETURN(u,h) roof_point(porch?24:plane,porch?plane:25,!porch,sign*(u),0,h,sign*(u),h)
        RoofVertex inner=RETURN(cut,fminf(ridge,cornice));
        roof_face(r,c,wall,RETURN(end,ridge-pitch*end),RETURN(end,cornice),
                  RETURN(cut,cornice),inner);
#undef RETURN
    }
}

static void church_pitch(RoofFrame *r,const SceneCamera *c,bool swap,float x,float y,
                         float length,float half,float z,float peak) {
    RoofFace f={.height=peak-z,.width=half,.colour=2,.weathered=true,.age=71,.stack=-100};
    for (int s=-1;s<=1;s+=2) {
        float edge=s*half;
        f.material=TILE;
        f.shade=s>0 ? .93f : .66f;
#define POINT(u,v,h) roof_point(x,y,swap,u,v,h,u,h-z)
        /* Stop the west slope against the tower wall. Only the ridge
           strip continues south over the remaining part of the nave. */
        bool notch=r->stone && swap && half>5 && s<0;
        float end=notch ? 37.5f-y : length;
        if (notch) {
            float join=peak-1.5f*(peak-z)/half;
            roof_face(r,c,f,POINT(end,-1.5f,join),POINT(length,-1.5f,join),
                      POINT(length,0,peak),POINT(end,0,peak));
        }
        if (!swap) {
            /* Stop each transept wing on the nave. The last part above
               the cornice follows the valley to the ridge intersection. */
            float top=r->stone ? r->cornice : 7.24f;
            float slope=r->stone ? r->slope : (13.55f-top)/6.03f;
            float cut=edge*(peak-top)/(peak-z);
            for (int side=-1;side<=1;side+=2) {
                float outer=side*length, wall=24+side*6-x;
                float valley=24+side*(6.03f-(peak-top)/slope)-x;
                roof_face(r,c,f,POINT(outer,edge,z),POINT(wall,edge,z),
                          POINT(wall,cut,top),POINT(outer,cut,top));
                roof_face(r,c,f,POINT(outer,cut,top),POINT(wall,cut,top),
                          POINT(valley,0,peak),POINT(outer,0,peak));
                if (r->stone) {
                    RoofFace lip={.material=METAL,.shade=.82f,.colour=0x302d36};
                    roof_face(r,c,lip,POINT(outer,edge,z),POINT(wall,edge,z),
                              POINT(wall,edge,z-.14f),POINT(outer,edge,z-.14f));
                    roof_face(r,c,lip,POINT(outer,s*.16f,peak-.09f),POINT(valley,s*.16f,peak-.09f),
                              POINT(valley,0,peak+.08f),POINT(outer,0,peak+.08f));
                }
            }
        } else roof_face(r,c,f,POINT(-length,edge,z),POINT(end,edge,z),
                         POINT(end,0,peak),POINT(-length,0,peak));
        if (r->stone && swap) {
            RoofFace lip={.material=METAL,.shade=.82f,.colour=0x302d36};
            roof_face(r,c,lip,POINT(-length,edge,z),POINT(end,edge,z),
                      POINT(end,edge,z-.14f),POINT(-length,edge,z-.14f));
            roof_face(r,c,lip,POINT(-length,s*.16f,peak-.09f),POINT(length,s*.16f,peak-.09f),
                      POINT(length,0,peak+.08f),POINT(-length,0,peak+.08f));
        }
        if (r->stone && swap && s>0) {
            float left=half>5 ? -1.5f : -half;
            float top=peak+(peak-z)*left/half;
            f.material=PEDIMENT;
            roof_face(r,c,f,roof_point(x,y,swap,length,left,z,left,z),
                      roof_point(x,y,swap,length,half,z,half,z),
                      roof_point(x,y,swap,length,0,peak,0,peak),
                      roof_point(x,y,swap,length,left,top,left,top));
            continue;
        }
        f.material=ROSE; f.hinge=z;
        f.dusk=r->particles.wind.darkness;
        roof_face(r,c,f,roof_point(x,y,swap,s*length,-half,z,-half,0),
                  roof_point(x,y,swap,s*length,half,z,half,0),
                  roof_point(x,y,swap,s*length,0,peak,0,peak-z),
                  roof_point(x,y,swap,s*length,0,peak,0,peak-z));
#undef POINT
    }
}

/* Reject only when every corner lies beyond a common frustum plane.
   Use unprojected coordinates even when the box crosses the near plane. */
static bool visible_church_box(const RoofFrame *r,const SceneCamera *c,
                               float x,float y,float z,float w,float l,float h) {
    unsigned outside=31;
    float sx=.5f*c->width/c->focal,sy=.5f*c->height/scene_vertical_focal(c);
    for (unsigned j=0;j<8 && outside;j++) {
        float a=x-c->x+(j&1?w:-w), b=y-c->y+(j&2?l:-l), height=z-c->eye_height+(j&4?h:-h);
        float forward=a*r->dx+b*r->dy, side=a*r->dy-b*r->dx;
        float up=height*r->cosine-forward*r->sine,depth=forward*r->cosine+height*r->sine;
        outside&=(depth<.04f) | ((side>sx*depth+.01f)<<1) | ((side< -sx*depth-.01f)<<2)
                 | ((up>sy*depth+.01f)<<3) | ((up< -sy*depth-.01f)<<4);
    }
    return !outside;
}

/* Revolve a cast profile around the yoke. Rotate both axes about the
   suspension point, allowing the clapper to trail the shell. */
static void church_bronze(RoofFrame *r,const SceneCamera *c,float swing,float clapper) {
    static const float profile[][2]={
        {.09f,0},{.09f,.22f},{.43f,.34f},{.53f,.6f},{.58f,1.04f},
        {.77f,1.34f},{.84f,1.39f},{.84f,1.47f},{.71f,1.48f},
        {.055f,.48f},{.055f,1.50f},{.14f,1.62f},{.12f,1.77f},{0,1.81f}
    };
    if (r->stone && !visible_church_box(r,c,SAXON_X+BELL_OFFSET_X,SAXON_Y+BELL_OFFSET_Y,BELL_PIVOT-.85f,1.3f,1.1f,1.2f)) return;
    ChurchStone *cache=swing==0 && clapper==0 ? r->stone : NULL;
    if (cache && cache->bell_faces) {
        for (unsigned i=0;i<cache->bell_faces;i++) {
            const RoofFace *f=cache->resting_bell+i;
            roof_face(r,c,*f,f->p[0],f->p[1],f->p[2],f->p[3]);
        }
        return;
    }
    RoofVertex last[SDL_arraysize(profile)];
    float cx=r->stone ? SAXON_X+BELL_OFFSET_X : BELL_X;
    float cy=r->stone ? SAXON_Y+BELL_OFFSET_Y : BELL_Y;
    float pivot=r->stone ? BELL_PIVOT : 12.44f+r->lift;
    for (int i=0;i<=16;i++) {
        float phase=i*PI/8, cs=cosf(phase),sn=sinf(phase);
        RoofVertex ring[SDL_arraysize(profile)];
        for (unsigned j=0;j<SDL_arraysize(profile);j++) {
            float angle=j<9 ? swing : clapper;
            float x=cs*profile[j][0],z=profile[j][1];
            ring[j]=(RoofVertex){cx+x*cosf(angle)+z*sinf(angle),cy+sn*profile[j][0],
                                 pivot+x*sinf(angle)-z*cosf(angle),0,0};
            if (!i || !j || j==9) continue;
            RoofFace f={.material=METAL,.colour=j>=9 ? 0x806346 : j==6 || j==8 ? 0xe9bd79 : 0xb28651,
                        .shade=.76f+.27f*sn+.23f*cs+.3f*powf(fmaxf(0,sn),12)};
            if (r->stone) {
                f.colour=j>=9 ? 0x927549 : j==6 || j==8 ? 0xd5a45e : j==3 ? 0x887349 : 0xa37b49;
                f.shade=fminf(1.09f,f.shade);
            }
            if (cache && cache->bell_faces<SDL_arraysize(cache->resting_bell)) {
                f.p[0]=last[j-1]; f.p[1]=last[j]; f.p[2]=ring[j]; f.p[3]=ring[j-1];
                cache->resting_bell[cache->bell_faces++]=f;
            }
            roof_face(r,c,f,last[j-1],last[j],ring[j],ring[j-1]);
        }
        memcpy(last,ring,sizeof ring);
    }
}

static void church_roofs(const App *a,RoofFrame *r,const SceneCamera *c) {
    float z=WALL_HEIGHT+upper_wall(a,0x200);
    if (r->stone && !visible_church_box(r,c,23.5f,30,16,15,18,16.5f)) return;
    church_walls(r,c,z);
    if (r->stone) {
        float peak=r->cornice+6.03f*r->slope;
        church_pitch(r,c,true,24,27.5f,14.5f,6.03f,r->cornice,peak);
        church_pitch(r,c,true,24,44.5f,2.5f,3.02f,7.58f,9.94f);
        RoofFace iron={.material=METAL,.colour=0x443336,.shade=.93f};
        church_course(r,c,iron,24,41.88f,peak,peak+.83f,.037f,.037f);
        roof_face(r,c,iron,(RoofVertex){23.7f,41.88f,peak+.49f,0,0},
                  (RoofVertex){24.3f,41.88f,peak+.49f,0,0},(RoofVertex){24.3f,41.88f,peak+.57f,0,0},
                  (RoofVertex){23.7f,41.88f,peak+.57f,0,0});
    } else church_pitch(r,c,true,24,27.5f,14.52f,6.03f,7.24f,13.55f);
    church_pitch(r,c,false,23.5f,25,14.52f,6.03f,5.85f,10.48f);
    church_abutment(r,c,false,18,6.03f,5.85f,10.48f,r->cornice);
    church_abutment(r,c,false,30,6.03f,5.85f,10.48f,r->cornice);
    if (r->stone) church_abutment(r,c,true,42,3.02f,7.58f,9.94f,r->cornice);
    if (r->stone) {
        belfry(r,c,z);
        if (c->y>47) abbey_portal(r,c);
    }
    else {
    const RoofFace stone={.material=TOWER},slate={.material=TILE,.colour=2};
    RoofFace iron={.material=METAL,.colour=0x35323a};
    RoofFace ridge={.material=METAL,.colour=0x524b46,.shade=1};
    if (!r->stone) for (int i=-1;i<=1;i+=2)
        roof_face(r,c,ridge,(RoofVertex){24+i*.16f,13,13.4f,0,0},(RoofVertex){24+i*.16f,42,13.4f,0,0},
                  (RoofVertex){24,42,13.67f,0,0},(RoofVertex){24,13,13.67f,0,0});
    church_course(r,c,stone,BELL_X,BELL_Y,z,12.450f,3.f,3.f);
    church_course(r,c,iron,BELL_X,BELL_Y,8.060f,8.210f,3.14f,3.14f);
    church_course(r,c,iron,BELL_X,BELL_Y,12.350f,12.600f,3.2f,3.2f);
    church_course(r,c,slate,BELL_X,BELL_Y,12.600f,13.360f,3.23f,2.28f);
    church_course(r,c,slate,BELL_X,BELL_Y,13.360f,17.650f,2.28f,0);
    for (int i=-1;i<=1;i+=2) for (int j=-1;j<=1;j+=2)
        church_course(r,c,slate,BELL_X+i*2.69f,BELL_Y+j*2.69f,12.580f,14.460f,.37f,0);
    church_course(r,c,iron,BELL_X,BELL_Y,17.360f,18.770f,.058f,.058f);
    iron.shade=1;
    roof_face(r,c,iron,(RoofVertex){23.48f,44,18.190f,0,0},(RoofVertex){24.52f,44,18.190f,0,0},
              (RoofVertex){24.52f,44,18.310f,0,0},(RoofVertex){23.48f,44,18.310f,0,0});
    roof_face(r,c,iron,(RoofVertex){21.48f,41.48f,12.420f,0,0},(RoofVertex){26.52f,41.48f,12.420f,0,0},
              (RoofVertex){26.52f,46.52f,12.420f,0,0},(RoofVertex){21.48f,46.52f,12.420f,0,0});
    RoofFace timber={.material=METAL,.colour=0x634733,.shade=.93f};
    roof_face(r,c,timber,(RoofVertex){21,44,12.12f,0,0},(RoofVertex){27,44,12.12f,0,0},
              (RoofVertex){27,44,12.4f,0,0},(RoofVertex){21,44,12.4f,0,0});
    }
    float swing=0,clapper=0;
    const struct Bell *b=&a->audio.bell;
    if (r->stone && midnight_mode(a)==BELL_WATCHER && effect(a,FX_MOTION)) {
        draw_ringer(a,r,c,&swing,&clapper);
    } else if (midnight_mode(a)!=BELL_OFF && b->remaining && effect(a,FX_MOTION)) {
        float t=(b->count-b->remaining)/(float)AUDIO_RATE;
        swing=.105f*sinf(t*4.6f)*expf(-.68f*t);
        clapper=.32f*cosf(t*6.4f)*expf(-1.04f*t);
    }
    church_bronze(r,c,swing,clapper);
}

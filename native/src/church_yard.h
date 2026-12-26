/* Existing solid vault footprints. Low weathered hipped coping and
   crosses have no activation surface. Leave locks, doors and plaques bare. */
static void grave_cross(RoofFrame *r,const SceneCamera *c,float x,float y,float z,float lean) {
    RoofFace stone={.material=MARKER,.colour=0x817e79,.shade=1.16f};
    for (int k=0;k<2;k++) {
        float w=k ? .31f : .082f, b=k ? .49f : 0, t=k ? .612f : .87f;
        if (k) b+=.005f;
        for (int j=0;j<4;j++) {
            float u=j<2 ? -w : w,v=(j==0 || j==3 ? -1 : 1)*(k ? .064f : .067f);
            float a=j%2 ? -u : u,d=j%2 ? v : -v;
            if ((j%2 ? (y+v-c->y)*v : (x+u-c->x)*u)>=0) continue;
            stone.shade=j%2 ? 1.21f : .73f;
#define MARK(s,q,h) (RoofVertex){x+s+lean*h,y+q,z+h,s+q,h}
            roof_face(r,c,stone,MARK(u,v,b),MARK(a,d,b),MARK(a,d,t),MARK(u,v,t));
#undef MARK
        }
        stone.shade=1.35f;
        roof_face(r,c,stone,(RoofVertex){x-w+lean*t,y-.067f,z+t,0,0},(RoofVertex){x+w+lean*t,y-.067f,z+t,1,0},
                  (RoofVertex){x+w+lean*t,y+.067f,z+t,1,1},(RoofVertex){x-w+lean*t,y+.067f,z+t,0,1});
    }
}

/* Thin stems in two fixed world planes. No camera-facing sprites or
   speculative items among the grave objects. */
static void grave_thorns(RoofFrame *r,const SceneCamera *c,float x,float y,unsigned seed) {
    if ((x-c->x)*(x-c->x)+(y-c->y)*(y-c->y)>225) return;
    for (int k=0;k<8;k++) {
        unsigned n=sky_hash(seed,k);
        float dx=(int)(n%11)-5,dy=(int)(n/11%11)-5;
        float u=x+.048f*dx,v=y+.04f*dy;
        float h=.13f+.00083f*n;
        RoofFace f={.material=METAL,.colour=k%3 ? 0x74623f : 0x4a382c,.shade=.94f};
        RoofVertex tip={u+.022f*dx,v+.026f*dy,h,0,0};
        roof_face(r,c,f,(RoofVertex){u-.022f,v,.01f,0,0},(RoofVertex){u+.022f,v,.01f,0,0},tip,tip);
        roof_face(r,c,f,(RoofVertex){u,v-.016f,.01f,0,0},(RoofVertex){u,v+.016f,.01f,0,0},tip,tip);
    }
}

#include "church_vaults.h"

static void cemetery_roofs(RoofFrame *r,const SceneCamera *c) {
    static const int tombs[][2]={{54,3},{28,12},{40,12},{3,28},{48,33},{27,34},
                                 {7,49},{31,50},{17,59}};
    RoofFace coping={.material=ASHLAR}, slate={.material=TILE,.colour=2,.weathered=true,.stack=-100};
    for (unsigned i=0;i<SDL_arraysize(tombs);i++) {
        float x=tombs[i][0]+2.5f,y=tombs[i][1]+2.5f;
        if ((x-c->x)*r->dx+(y-c->y)*r->dy< -5) continue;
        if (r->yard) { family_vault(r,c,x,y,i); continue; }
        church_course(r,c,coping,x,y,1.5f,1.68f,2.52f,2.58f);
        church_course(r,c,slate,x,y,1.68f,2.47f,2.58f,.02f);
        if (i%2) grave_cross(r,c,x,y,2.43f,.04f);
    }
    /* Weathered coping on the stepped central vault and the two gate piers. */
    church_course(r,c,coping,14.5f,14.5f,1.5f,2.18f,3.54f,2.6f);
    church_course(r,c,slate,14.5f,14.5f,2.18f,3.35f,2.6f,0);
    grave_cross(r,c,14.5f,14.5f,3.28f,-.09f);
    for (int i=0;i<2;i++) {
        float x=i ? 37.5f : 24.5f;
        church_course(r,c,coping,x,2.5f,2.625f,3.01f,2.52f,2.24f);
        church_course(r,c,slate,x,2.5f,3.01f,3.85f,2.24f,0);
    }
    /* Low pairs behind the two surviving grave clusters. */
    static const float plots[][2]={{24.42f,21.04f},{28.89f,21.12f},{30.9f,22.64f},
                                    {55.65f,23.21f},{54.6f,20.53f},{53.4f,25.39f}};
    for (unsigned i=0;i<SDL_arraysize(plots);i++) {
        float x=plots[i][0],y=plots[i][1];
        grave_cross(r,c,x,y,-.05f*(i%4),i&1 ? .13f : -.21f);
        grave_thorns(r,c,x+.15f,y,i);
        grave_thorns(r,c,x-.39f,y+.72f,17*i);
        if (i%2) {
            RoofFace f={.material=ASHLAR,.shade=.82f};
            roof_face(r,c,f,(RoofVertex){x-.25f,y,.065f,1,1},(RoofVertex){x+.24f,y,.065f,1,0},
                      (RoofVertex){x+.34f,y+.97f,.01f,0,0},(RoofVertex){x-.14f,y+.97f,.01f,0,1});
        }
    }
}

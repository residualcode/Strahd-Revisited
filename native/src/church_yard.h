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

/* Half-open grid boundaries measured from LEVELS.DAT area 8. The
   outer row is shared with the perimeter on the boundary vaults. */
typedef struct { uint8_t x,y,w,h; } VaultPlan;
static const VaultPlan vaults[]={
    {54,3,7,5}, {28,12,5,5}, {39,12,5,5}, {3,28,5,5},
    {48,33,5,6}, {27,34,5,6}, {7,49,5,6}, {31,50,5,6},
    {17,59,5,5}, {0,2,7,5}, {59,39,5,6}
};

/* The inscribed stepped tomb is star-shaped about its crown. Each
   outside edge supplies one coping facet and a matching slate facet. */
static const uint8_t stepped_rim[][2]={
    {13,10},{17,10},{17,11},{18,11},{18,12},{19,12},{19,17},{18,17},
    {18,18},{17,18},{17,19},{13,19},{13,18},{12,18},{12,17},{9,17},
    {9,12},{12,12},{12,11},{13,11}
};

static void stepped_vault(RoofFrame *r,const SceneCamera *c,RoofFace stone,RoofFace slate) {
    const float x=15,y=14.5f,hip=2.18f,peak=3.35f;
    RoofVertex apex={x,y,peak,0,peak-hip};
    for (unsigned j=0;j<SDL_arraysize(stepped_rim);j++) {
        const uint8_t *a=stepped_rim[j], *b=stepped_rim[(j+1)%SDL_arraysize(stepped_rim)];
        float dx=b[0]-a[0],dy=b[1]-a[1];
        stone.shade=slate.shade=dx>0 ? .68f : dx<0 ? 1.12f : dy>0 ? .8f : .98f;
        RoofVertex l={a[0],a[1],WALL_HEIGHT,dx?a[0]:a[1],0};
        RoofVertex h={b[0],b[1],WALL_HEIGHT,dx?b[0]:b[1],0};
        RoofVertex u={x+.74f*(l.x-x),y+.74f*(l.y-y),hip,l.u,hip-WALL_HEIGHT};
        RoofVertex v={x+.74f*(h.x-x),y+.74f*(h.y-y),hip,h.u,hip-WALL_HEIGHT};
        roof_face(r,c,stone,l,h,v,u);
        u.v=v.v=0;
        apex.u=dx?x:y;
        roof_face(r,c,slate,u,v,apex,apex);
    }
    /* The only sliding doorway in area 8 opens onto a one-cell recess.
       Finish the underside of the roof at the head of that opening. */
    if (c->x>=18) {
        stone.shade=.62f;
        roof_face(r,c,stone,(RoofVertex){18,14,WALL_HEIGHT,0,0},(RoofVertex){19,14,WALL_HEIGHT,1,0},
                  (RoofVertex){19,15,WALL_HEIGHT,1,1},(RoofVertex){18,15,WALL_HEIGHT,0,1});
    }
    grave_cross(r,c,x,y,3.28f,-.09f);
}

static void cemetery_roofs(RoofFrame *r,const SceneCamera *c,float upper) {
    RoofFace coping={.material=ASHLAR}, slate={.material=TILE,.colour=2,.weathered=true,.stack=-100};
    for (unsigned i=0;i<SDL_arraysize(vaults);i++) {
        VaultPlan p=vaults[i];
        float w=p.w*.5f,d=p.h*.5f,x=p.x+w,y=p.y+d;
        if (!visible_church_box(r,c,x,y,2.1f,w+.20f,d+.20f,2.1f)) continue;
        if (r->yard) { family_vault(r,c,x,y,w-2.5f,d-2.5f,i); continue; }
        vault_course(r,c,coping,x,y,w-2.5f,d-2.5f,WALL_HEIGHT,1.68f,2.5f,2.58f);
        vault_course(r,c,slate,x,y,w-2.5f,d-2.5f,1.68f,2.47f,2.58f,0);
        if (i%2 && i<9) grave_cross(r,c,x,y,2.43f,.04f);
    }
    if (visible_church_box(r,c,14,14.5f,2.75f,5,4.5f,1.5f)) stepped_vault(r,c,coping,slate);
    /* The elven crypt and the gate towers have a second wall course.
       The four projecting piers at the entrance are separated by air. */
    if (visible_church_box(r,c,60,59,upper+1,4.2f,5.2f,1.1f)) {
        vault_course(r,c,coping,60,59.5f,0,.5f,upper,upper+.23f,4,4.12f);
        vault_course(r,c,slate,60,59.5f,0,.5f,upper+.23f,upper+2,4.12f,0);
        for (int x=56;x<=62;x+=2)
            church_course(r,c,coping,x+.5f,54.5f,upper,upper+.23f,.5f,0);
    }
    for (int i=0;i<2;i++) {
        float x=i ? 37.5f : 24.5f;
        church_course(r,c,coping,x,2.5f,upper,3.01f,2.52f,2.24f);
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

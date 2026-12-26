/* Low relief in the tympanum. Two bowed penitents flank the foot of
   a high cross. Cut from the wall's own stone, without emissive colour. */
static float tympanum(float u,float z) {
    float x=fabsf(u-.5f),y=z-2.625f;
    if (y<0 || x>.56f || y>1.22f-1.42f*x-1.25f*x*x) return 0;
    float arm=fabsf(y-.673f);
    bool cross=(x<.045f && y>.14f && y<1.01f) ||
               (arm<.048f && x<.238f) || (x<.083f && y>.94f && y<1.02f) ||
               (arm<.075f && x>.184f && x<.238f);
    if (cross) return x<.024f || arm<.026f ? 1.68f : 1.25f;
    if (y<.063f || (y<.12f && x<.37f) || (y<.18f && x<.15f)) return 1.08f;
    float head=(x-.252f)*(x-.252f)+(y-.399f)*(y-.399f);
    if (head<.0048f) return y>.41f ? 1.22f : .79f;
    if (x>.19f && x<.45f-.42f*(y-.13f) && y<.35f && x+y<.69f)
        return x<.24f || x>.33f ? .71f : 1.04f;
    if (x>.114f && x<.25f && fabsf(y+.64f*x-.44f)<.034f) return 1.08f;
    if (x*x+arm*arm<.074f) return .63f;
    return .29f;
}

static float blind_lancet(float x,float y,float height) {
    float d=fmaxf(x-.245f,fmaxf(-y,y-height+1.35f*x+.93f*x*x));
    if (d>.084f) return 1;
    if (d>.024f) return 1.23f;
    if (d>-.05f) return .49f;
    if ((x<.022f && y<height-.33f) ||
        fabsf(y-height+.34f+1.25f*fabsf(x-.092f))<.035f) return .84f;
    return .37f;
}

static uint32_t sacred_roundel(const RoofFrame *r,float u,float v,float radius) {
    if (fabsf(u)>radius || fabsf(v)>radius) return 0;
    float x=u/radius,y=v/radius,d=x*x+y*y;
    if (d>1) return 0;
    if (d>.79f) return roof_colour(d>.93f || d<.84f ? 0x343043 : 0x918b97,r->light);
    uint32_t p=r->stone->art.mosaic[panel_coord(y*1.12f)][panel_coord(x*1.12f)];
    return p ? roof_colour(p,fminf(1,r->light)) : 0;
}

/* The old porch remains a lower, independent mass. Keep its continuous
   depth and the sculpted Calvary over the original panel at x=23.5. */
static uint32_t belfry_pixel(const RoofFrame *r,const RoofFace *f,float u,float z,float light,unsigned shade) {
    float x=fabsf(u);
    light=x>2.47f ? (x>2.85f ? .71f : 1.17f) : 1;
    if (f->single && r->mosaic!=3) {
        uint32_t p=r->mosaic==1 ? sacred_roundel(r,u-.5f,z-5.10f,.66f) :
                                  sacred_roundel(r,u-.5f,z-5.92f,1.20f);
        if (p) return p;
    }
    float icon=f->single ? tympanum(u,z) : 0;
    if (icon) light=icon;
    else if (f->single && x<2.39f && fabsf(u-.5f)<1.17f &&
             z<4.30f-.79f*fabsf(u-.5f)-.59f*(u-.5f)*(u-.5f)) light*=.48f;
    else if (!f->single || u<-.82f || u>1.8f)
        light*=blind_lancet(fabsf(x-2.12f),z-2.83f,3.8f);
    if (z>7.23f) light*=.68f;
    if (z>7.19f && z<7.43f && fabsf(u*2.7f-roundf(u*2.7f))+2*fabsf(z-7.31f)<.32f)
        light*=.38f;
    return block_colour(r,u,z,light,stock_course(r,u,z,shade));
}

static uint32_t saxon_wall(const RoofFrame *r,const RoofFace *f,float u,float z,unsigned shade) {
    float x=fabsf(u);
    float v=x>2.07f ? .76f : x>1.97f ? 1.12f : 1;
    if (f->single && x<1.78f && fabsf(z-11.51f)<1.78f) {
        uint32_t paint=r->stone->art.dial[panel_coord((z-11.51f)/1.78f)][panel_coord(u/1.78f)];
        return roof_colour(paint,fminf(1,r->light));
    }
    if (z>13.53f) {
        v*=blind_lancet(x,z-13.66f,3.12f);
        if (x<.14f && z>13.82f && z<16.48f-x) v=.13f;
    } else if (z<9.3f) {
        /* A narrow stained opening beneath the single painted face. */
        if (x<.96f && z>3.12f && z<8.52f) {
            unsigned col=SDL_min(79,(int)((u+.96f)*41.6667f)),row=(int)((z-3.12f)*30);
            uint32_t pane=row<162 ? r->stone->light[4][row][col] : 0;
            if (pane) return roof_colour(pane,.87f*r->light);
        }
        if (x<1 && z>2.95f && z<3.12f) v*=.56f;
    }
    if (x>1.82f && x<1.93f && z<9.12f) v*=.68f;
    if (z>17.02f || fabsf(z-9.08f)<.12f) v*=.59f;
    return block_colour(r,u,z,v,stock_course(r,u,z,shade));
}

/* Before projection p[] stores immutable world vertices. Detail 1..4
   selects the outward normal for a vertical face. Slopes can be seen
   from beneath and must be retained on the skyline. */
static void shaft_ring(ChurchStone *s,enum RoofMaterial material,unsigned colour,
                       float z,float h,float base,float top) {
    for (unsigned k=0;k<4;k++) {
        float dx=k==0 ? 1 : k==2 ? -1 : 0,dy=k==1 ? 1 : k==3 ? -1 : 0;
        RoofFace f={.material=material,.colour=colour,.single=k==1,.age=k,
                    .height=h-z,.width=base,.shade=k==0 ? .8f : k==1 ? .98f : k==2 ? .89f : .69f};
        if (base==top && material!=GALLERY) f.detail=k+1;
        for (int j=0;j<4;j++) {
            float w=j<2 ? base : top,t=j==0||j==3 ? -w : w;
            float v=j<2 ? z : h;
            f.p[j]=(RoofVertex){SAXON_X+dx*w-dy*t,SAXON_Y+dy*w+dx*t,v,t,v};
        }
        if (s->faces<SDL_arraysize(s->shaft)) s->shaft[s->faces++]=f;
    }
}

static uint32_t gallery_pixel(const RoofFace *f,float u,float z,float light) {
    float x=fabsf(u), y=z-19.35f;
    /* Paired lights, a full-width sound opening and deep corner posts.
       Cut both sides identically so a ray can pass through two arches. */
    float a=fabsf(x-1.406f);
    if (y>.12f && ((x<1.17f && y<4.2f-.49f*x*x) ||
                  (a<.112f && y<3.32f-8*a*a))) return 0;
    float grain=.77f+.0013f*sky_hash((int)((u+2)*32),(int)z);
    return roof_colour(y<.08f || y>4.22f ? 0x251d20 : 0x53392d,grain*light*f->shade);
}

static uint32_t spire_tile(const RoofFrame *r,const RoofFace *f,float u,float z) {
    float x=fabsf(u), v=z-17.45f;
    if (v<1.6f && v>.31f) {
        float a=fabsf(x-.82f);
        if (a<.36f && v<1.1f-.58f*a)
            return roof_colour(a<.27f && v<.86f ? 0x17141b : 0x443335,r->light);
    }
    unsigned row=(int)(v*6);
    float t=u*4+.5f*(row&1);
    float light=f->shade*(.80f+.0013f*sky_hash((int)floorf(t),row));
    if (v*6-row<.16f) light*=.77f;
    if (fabsf(x-f->width)<.04f) light*=1.24f;
    unsigned tile=r->tile==2 ? 0x8c4c39 : r->tile ? 0x63433e : 0x484658;
    return roof_colour(tile,light*r->light);
}

static void build_shaft(ChurchStone *s,float base) {
    shaft_ring(s,CAMPANILE,0,base,17.41f,2.25f,2.25f);
    const float belts[]={2.92f,9.20f,13.38f,17.27f};
    for (int i=0;i<4;i++) {
        float z=belts[i],w=i==3 ? 2.48f : 2.39f;
        shaft_ring(s,ASHLAR,0,z-.13f,z,2.25f,w);
        shaft_ring(s,METAL,0x44404a,z,z+.07f,w,w);
        shaft_ring(s,ASHLAR,0,z+.07f,z+.22f,w,2.25f);
    }
    /* The apron, timber arcade and broken slope make a stepped profile.
       Keep the yoke distinct from the fixed gallery ceiling. */
    shaft_ring(s,FIRED_CLAY,0,17.45f,17.84f,2.58f,2.21f);
    shaft_ring(s,FIRED_CLAY,0,17.84f,19.22f,2.21f,1.66f);
    shaft_ring(s,METAL,0x382625,19.22f,19.35f,1.72f,1.72f);
    shaft_ring(s,GALLERY,0,19.35f,23.74f,1.64f,1.64f);
    shaft_ring(s,METAL,0x261d1e,23.74f,23.88f,1.83f,1.83f);
    shaft_ring(s,FIRED_CLAY,0,23.88f,24.23f,1.94f,1.49f);
    shaft_ring(s,FIRED_CLAY,0,24.23f,24.88f,1.49f,1.04f);
    shaft_ring(s,FIRED_CLAY,0,24.88f,25.69f,1.04f,.71f);
    shaft_ring(s,FIRED_CLAY,0,25.69f,26.67f,.71f,.54f);
    shaft_ring(s,METAL,0x45323a,26.67f,26.83f,.65f,.55f);
    shaft_ring(s,METAL,0x302d38,26.83f,30.64f,.54f,.06f);
    shaft_ring(s,METAL,0xac8245,30.64f,30.91f,.14f,.12f);
    shaft_ring(s,METAL,0x2a252a,30.91f,32.02f,.051f,.051f);
    for (int k=0;k<2;k++) {
        RoofFace iron={.material=METAL,.colour=0x302830,.shade=.96f};
        RoofFace oak={.material=METAL,.colour=0x674832,.shade=.84f};
        for (int j=0;j<4;j++) {
            float t=j==0||j==3 ? -1 : 1;
            iron.p[j]=roof_point(SAXON_X,SAXON_Y,k,t*.39f,0,j<2 ? 31.44f : 31.55f,0,0);
            /* Twin oak ties intersect above the offset hanger. */
            oak.p[j]=roof_point(SAXON_X,SAXON_Y,k,t*1.64f,
                                k ? BELL_OFFSET_X : BELL_OFFSET_Y,j<2 ? 23.45f : 23.74f,0,0);
        }
        s->shaft[s->faces++]=iron;
        s->shaft[s->faces++]=oak;
    }
    RoofFace hanger={.material=METAL,.colour=0x493932,.shade=.86f};
    const float bx=SAXON_X+BELL_OFFSET_X,by=SAXON_Y+BELL_OFFSET_Y;
    for (int k=0;k<2;k++) {
        for (int j=0;j<4;j++) hanger.p[j]=roof_point(bx,by,k,j==0 || j==3 ? -.075f : .075f,
                                                      0,j<2 ? BELL_PIVOT-.04f : 23.49f,0,0);
        s->shaft[s->faces++]=hanger;
    }
    RoofFace ceiling={.material=METAL,.colour=0x211c22,.shade=.66f};
    for (int j=0;j<4;j++) ceiling.p[j]=(RoofVertex){SAXON_X+(j==0||j==3 ? -1.83f : 1.83f),
                                                  SAXON_Y+(j<2 ? -1.83f : 1.83f),23.74f,0,0};
    s->shaft[s->faces++]=ceiling;
}

static void belfry(RoofFrame *r,const SceneCamera *c,float base) {
    ChurchStone *s=r->stone;
    if (!s->faces) build_shaft(s,base);
    float vx=c->x-SAXON_X,vy=c->y-SAXON_Y;
    for (unsigned i=0;i<s->faces;i++) {
        RoofFace f=s->shaft[i];
        if (f.detail && (f.detail==1 ? vx : f.detail==2 ? vy : f.detail==3 ? -vx : -vy)<f.width) continue;
        roof_face(r,c,f,f.p[0],f.p[1],f.p[2],f.p[3]);
    }
    RoofFace wall={.material=TOWER},belt={.material=ASHLAR};
    church_course(r,c,wall,24,44,base,7.58f,3,3);
    church_course(r,c,belt,24,44,7.32f,7.47f,3,3.17f);
    church_course(r,c,belt,24,44,7.47f,7.61f,3.17f,3);
}

/* Each archivolt has a deep reveal facing the opening, a lighter face,
   then an outer return. All projections stay inside wall clearance. */
static void abbey_portal(RoofFrame *r,const SceneCamera *c) {
    for (int n=0;n<3;n++) for (int side=-1;side<=1;side+=2) {
        float reach=.062f+n*.062f;
        RoofFace face={.material=ASHLAR};
        for (int j=-1;j<8;j++) {
            RoofVertex p[2][4];
            for (int i=0;i<2;i++) for (int k=0;k<4;k++) {
                float t=fmaxf(0,(j+i)/8.f);
                float radius=.535f+n*.204f+(k>=2 ? .166f : 0);
                float dx=radius*(1-t*t*.57f-t*.43f);
                float z=j+i<0 ? .006f : 2.64f+t*(.58f+radius*1.14f);
                float y=k==0 || k==3 ? .001f : reach;
                p[i][k]=(RoofVertex){23.5f+side*dx,47+y,z,dx+3*n,z};
            }
            for (int k=0;k<3;k++) {
                face.shade=k==0 ? .42f : k==2 ? .74f : (n==1 ? 1.13f : 1.36f);
                if (j==7 && k==1) face.shade*=1.24f;
                roof_face(r,c,face,p[0][k],p[0][k+1],p[1][k+1],p[1][k]);
            }
        }
        float x=23.5f+side*(.62f+n*.204f);
        RoofFace lip={.material=ASHLAR,.shade=1.28f};
#define LIP(w,h,y) (RoofVertex){x+w,47+y,h,w,h}
        for (int i=0;i<2;i++) {
            float z=i ? 2.58f : .22f;
            roof_face(r,c,lip,LIP(-.105f,z,.196f),LIP(.105f,z,.196f),
                      LIP(.097f,z+.14f,.02f),LIP(-.097f,z+.14f,.02f));
        }
#undef LIP
    }
    RoofFace slab={.material=ASHLAR,.shade=.93f};
    roof_face(r,c,slab,(RoofVertex){22.71f,47,.02f,0,0},(RoofVertex){24.29f,47,.02f,1.58f,0},
              (RoofVertex){24.29f,47.48f,.006f,1.58f,.48f},(RoofVertex){22.71f,47.48f,.006f,0,.48f});
}

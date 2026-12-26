/* Each run follows an outside wall, clockwise in map coordinates. End the
   aisle extensions at the nave, leaving the original door bay empty. */
typedef struct { int x,y,dx,dy,length,bays; } ChurchRun;
static const ChurchRun church_runs[]={
    {18,13,1,0,12,3},{30,13,0,1,6,2},{30,19,1,0,8,2},
    {38,19,0,1,12,3},{38,31,-1,0,8,2},{30,31,0,1,11,3},
    {30,42,-1,0,3,1},{21,42,-1,0,3,1},{18,42,0,-1,11,3},
    {18,31,-1,0,9,2},{9,31,0,-1,12,3},{9,19,1,0,9,2},{18,19,0,-1,6,2}
};

static uint32_t nave_stone(float u,float z,float light) {
    int row=(int)(z*5);
    float v=z*5-row, joint=(u+32)*2.25f+.5f*(row&1);
    unsigned age=sky_hash((int)joint,row);
    float tone=.78f+.0013f*age;
    if (sky_hash((int)(joint*3),row/6)<47) tone*=.84f;
    if (age<26 && fabsf(joint-floorf(joint)-.25f-v*.27f)<.024f) tone*=.35f;
    if (v<.14f || joint-floorf(joint)<.058f) tone*=.65f;
    if (v>.91f) tone*=1.13f;
    return roof_colour(age<24 && z<4 ? 0x585644 : 0x74707a,tone*light);
}

/* Leaded lights and the high rose share one glass palette. Only
   scattered surviving pieces pick up warm candlelight after dusk. */
static uint32_t church_glass(float x,float y,float light,float dusk,unsigned seed) {
    int col=(int)((x+4)*7),row=(int)((y+4)*6);
    float s=(x+4)*7-col,t=(y+4)*6-row;
    unsigned chip=sky_hash(seed+col,row);
    if (fabsf(s-.5f)+fabsf(t-.5f)>.88f || chip<11) return 0xff191922;
    unsigned rgb=chip<65 ? 0x984446 : chip<168 ? 0x425478 : chip<205 ? 0x687a80 : 0xba8047;
    return roof_colour(rgb,.42f+.40f*light+((seed%3 || chip<168) ? .02f : .45f)*dusk);
}

static uint32_t lancet(float u,float z,float width,float height,float light,float dusk,unsigned seed) {
    float x=fabsf(u), y=z-(height-1.6f);
    float edge=fmaxf(x-.84f,fmaxf(2.84f-z,y-1.09f+.68f*x+.75f*x*x));
    if (edge>.24f) {
        float shade=height-z<.27f ? .49f : x>width*.5f-.35f ? .73f : 1;
        if (z<2.8f) shade*=z<2.69f ? .68f : 1.16f;
        return nave_stone(u+seed,z,shade*light);
    }
    if (edge>-.06f) {
        float groove=edge<0 ? .4f : edge<.06f || edge>.17f ? .88f : 1.13f;
        return roof_colour(0x9d9690,light*groove);
    }
    float d=x-.37f;
    if (y>.02f) {
        float rosette=x*x+(y-.45f)*(y-.45f);
        if (rosette<.058f) return church_glass(u,z,light,dusk,seed+7);
        if (rosette<.103f) return roof_colour(0x948778,light);
    }
    if (seed%5==1 && y<-.48f && x>.26f && x<.49f) return 0xff262330;
    if (x<.045f || fabsf(y+.14f+1.84f*fabsf(d))<.063f)
        return roof_colour(0x776b66,light);
    if (y>-.14f-1.84f*fabsf(d) || fabsf(z*2-roundf(z*2))<.042f) return 0xff171825;
    return church_glass(u,z,light,dusk,seed);
}

static uint32_t church_bay(const RoofFace *f,float u,float z,float light) {
    int bay=(int)(u/f->width);
    return lancet(u-(bay+.5f)*f->width,z,f->width,f->height,light,f->dusk,7*f->age+bay);
}

static uint32_t rose(float x,float y,float light,float dusk) {
    float d=x*x+y*y;
    if (d>2.65f) return nave_stone(x,y+5,light);
    if (d>1.92f) return roof_colour(d>2.43f || d<2.07f ? 0x393643 : 0x969195,light);
    float a=atan2f(y,x);
    if (fabsf(cosf(6*a))<.17f || fabsf(d-.37f)<.085f || d<.043f)
        return roof_colour(0x7d777c,light);
    return church_glass(x,y,light,dusk,(unsigned)(13+12*a/PI));
}

static void church_walls(RoofFrame *r,const SceneCamera *c,float base) {
    for (unsigned j=0;j<SDL_arraysize(church_runs);j++) {
        ChurchRun run=church_runs[j];
        if (r->stone && j==7) continue; /* Now the tower front. */
        if (r->stone && j==8) { run.y=37; run.length=6; run.bays=2; }
        float x=run.x,y=run.y,dx=run.dx,dy=run.dy;
        if ((c->x-x)*dy-(c->y-y)*dx<-.32f) continue;
        float length=run.length;
        if (r->stone && j==8) { y=37.5f; length=6.5f; }
        float width=length/run.bays;
        float top=(j==2 || j==3 || j==4 || j==9 || j==10 || j==11) ? 5.85f : 7.24f;
        if (r->stone && top>6) top=r->cornice;
        RoofFace f={.material=NAVE,.shade=dy>0 ? .94f : dx<0 ? 1.02f : .8f,
                    .width=width,.height=top,.age=j,.dusk=r->particles.wind.darkness};
#define BAY(u,v,h) (RoofVertex){x+dx*(u)+dy*(v),y+dy*(u)-dx*(v),h,u,h}
        roof_face(r,c,f,BAY(0,0,base),BAY(length,0,base),
                  BAY(length,0,top),BAY(0,0,top));
        f.material=ASHLAR;
        if (r->stone && top>6) {
            RoofFace belt={.material=ASHLAR,.shade=.62f};
            for (int k=0;k<2;k++) {
                float a=top-(k ? .24f : .76f), w=k ? .23f : .12f;
                belt.shade=.62f;
                roof_face(r,c,belt,BAY(0,0,a),BAY(length,0,a),
                          BAY(length,w,a+.09f),BAY(0,w,a+.09f));
                belt.shade=1.18f;
                roof_face(r,c,belt,BAY(0,w,a+.09f),BAY(length,w,a+.09f),
                          BAY(length,0,a+.21f),BAY(0,0,a+.21f));
            }
        }
        if (r->stone) for (int i=0;i<run.bays;i++) {
            float mid=(i+.5f)*width, l=mid-1.11f,h=mid+1.11f;
            float z=top<6 ? 1.55f : 1.96f;
            RoofFace sill={.material=ASHLAR,.shade=f.shade*.75f};
            roof_face(r,c,sill,BAY(l,.16f,z-.12f),BAY(h,.16f,z-.12f),BAY(h,.16f,z),BAY(l,.16f,z));
            sill.shade=f.shade*1.29f;
            roof_face(r,c,sill,BAY(l,.16f,z),BAY(h,.16f,z),BAY(h,0,z+.11f),BAY(l,0,z+.11f));
            for (int side=-1;side<=1;side+=2) {
                float a=mid+.79f*side, b=mid+.97f*side;
                float high=top-1.74f;
                sill.shade=f.shade*.51f;
                roof_face(r,c,sill,BAY(a,0,z),BAY(a,.09f,z),BAY(a,.09f,high),BAY(a,0,high));
                sill.shade=f.shade*1.27f;
                roof_face(r,c,sill,BAY(a,.09f,z),BAY(b,0,z),BAY(b,0,high),BAY(a,.09f,high));
            }
        }
        for (int i=0;i<=run.bays;i++) {
            float mid=i*width+(i==0 ? .22f : i==run.bays ? -.22f : 0);
            float toe=r->stone ? .32f : .20f;
            if (r->stone && (!i || i==run.bays)) mid=i ? length-toe : toe;
            float l=mid-toe,h=mid+toe;
            float shade=f.shade;
            /* Keep the toe within the player's wall clearance. */
            for (int k=0;k<(r->stone ? 3 : 2);k++) {
                float low=k ? base : .015f, high=k ? top-.46f : base;
                float reach=k ? .116f : .176f;
                if (r->stone) {
                    low=k==0 ? .004f : k==1 ? 1.28f : top-2.89f;
                    high=k==0 ? 1.28f : k==1 ? top-2.89f : top-.38f;
                    reach=.30f-k*.069f;
                    l=mid-toe+.051f*k; h=mid+toe-.051f*k;
                }
                f.shade=shade;
                if (r->stone && k==2) {
                    /* Gabled coping above each slender upper stage. */
                    RoofFace cap={.material=ASHLAR,.shade=shade*1.29f};
                    roof_face(r,c,cap,BAY(l,reach,high),BAY(h,reach,high),
                              BAY(mid,reach,high+.34f),BAY(mid,reach,high+.34f));
                }
                roof_face(r,c,f,BAY(l,reach,low),BAY(h,reach,low),BAY(h,reach,high),BAY(l,reach,high));
                f.shade=shade*.62f;
                float side=(c->x-x)*dx+(c->y-y)*dy>mid ? h : l;
                roof_face(r,c,f,BAY(side,0,low),BAY(side,reach,low),BAY(side,reach,high),BAY(side,0,high));
                f.shade=shade*1.24f;
                roof_face(r,c,f,BAY(l,reach,high),BAY(h,reach,high),BAY(h,0,high+.25f),BAY(l,0,high+.25f));
            }
            f.shade=shade;
        }
#undef BAY
    }
}

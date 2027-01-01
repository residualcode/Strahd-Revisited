/* A low, pointed barrel across the two-cell gallery. West facing doorway
   stays open below its lintel. All polygons end at or below the original
   ceiling plane, where the normal depth comparison remains valid. */
static RoofFrame *luna_vault(App *a,const SceneCamera *c) {
    if (!a->roofs) a->roofs=calloc(1,sizeof *a->roofs);
    RoofFrame *r=a->roofs;
    if (!r) return NULL;
    r->count=r->nearby=r->particles.visible=0;
    r->dx=cos(c->yaw); r->dy=sin(c->yaw);
    r->sine=sin(c->pitch); r->cosine=cos(c->pitch);
    r->stone=NULL; r->mist=false; r->forgotten=true;
    r->light=1;
    memset(r->band_count,0,sizeof r->band_count);
    RoofFace slab={.material=LUNA,.colour=1};
    const float top[]={1.497f,1.461f,1.411f,1.347f,1.275f,1.199f};
    for (int side=-1;side<=1;side+=2) for (int i=0;i<5;i++) {
        float x=11+side*i*.2f,xx=x+side*.2f;
        slab.age=i;
        for (int j=0;j<3;j++) {
            float y=27+2*j;
            /* Leave the last doorway bay free for the heraldic lintel. */
            slab.colour=1;
#define LUNA_V(X,Y,Z) (RoofVertex){(X),(Y),(Z),((Y)-27)*64,((X)-10)*64}
            roof_face(r,c,slab,LUNA_V(x,y,top[i]),LUNA_V(xx,y,top[i+1]),
                      LUNA_V(xx,y+2,top[i+1]),LUNA_V(x,y+2,top[i]));
            slab.colour=2;
            float z=top[i]-.052f,zz=top[i+1]-.052f;
            roof_face(r,c,slab,LUNA_V(x,y,z),LUNA_V(xx,y,zz),
                      LUNA_V(xx,y+.14f,zz),LUNA_V(x,y+.14f,z));
            for (int k=0;k<2;k++) {
                float b=y+.14f*k;
                roof_face(r,c,slab,LUNA_V(x,b,z),LUNA_V(xx,b,zz),
                          LUNA_V(xx,b,top[i+1]),LUNA_V(x,b,top[i]));
            }
            if (j==0 || j==2) {
                float b=j==0?27:33;
                roof_face(r,c,slab,LUNA_V(x,b,top[i]),LUNA_V(xx,b,top[i+1]),
                          LUNA_V(xx,b,1.5f),LUNA_V(x,b,1.5f));
            }
#undef LUNA_V
        }
    }
    /* Shallow, solid returns entirely within the existing wall margin.
       No pier across the opening at row 29. */
    slab.colour=3;
    for (int side=-1;side<=1;side+=2) for (int i=0;i<2;i++) {
        float x=11+side,y=27+i*4;
        for (int j=0;j<3;j++) {
            float w=j==1?.075f:.103f,xx=x-side*w;
            float b=j==0?0:j==1?.136f:1.04f,t=j==0?.136f:j==1?1.04f:1.173f;
            float a=y+.07f-w,d=y+.07f+w;
#define PIER(X,Y,Z) (RoofVertex){(X),(Y),(Z),((Y)-a)*64+((X)-xx)*side*64,((Z)-b)*64}
            roof_face(r,c,slab,PIER(xx,a,b),PIER(xx,d,b),PIER(xx,d,t),PIER(xx,a,t));
            for (int k=0;k<2;k++) {
                float u=k?a:d;
                roof_face(r,c,slab,PIER(x,u,b),PIER(xx,u,b),PIER(xx,u,t),PIER(x,u,t));
                float h=k?t:b;
                roof_face(r,c,slab,PIER(x,a,h),PIER(xx,a,h),PIER(xx,d,h),PIER(x,d,h));
            }
#undef PIER
        }
    }
    slab.colour=0;
    /* Carved stone on the outer face, rough soffit and backing. */
    roof_face(r,c,slab,(RoofVertex){10.018f,32.94f,1.50f,0,0},(RoofVertex){10.018f,34.06f,1.50f,112,0},
              (RoofVertex){10.018f,34.06f,1.22f,112,28},(RoofVertex){10.018f,32.94f,1.22f,0,28});
    slab.colour=2;
    roof_face(r,c,slab,(RoofVertex){10.018f,32.94f,1.22f,0,0},(RoofVertex){10.018f,34.06f,1.22f,72,0},
              (RoofVertex){9.01f,34.06f,1.22f,72,64},(RoofVertex){9.01f,32.94f,1.22f,0,64});
    roof_face(r,c,slab,(RoofVertex){9.01f,33,1.50f,0,0},(RoofVertex){9.01f,34,1.50f,64,0},
              (RoofVertex){9.01f,34,1.22f,64,18},(RoofVertex){9.01f,33,1.22f,0,18});
    return r;
}

static inline uint32_t luna_voussoir(const LunaStone *l,const RoofFace *f,float x,float y,float depth) {
    int u=(int)x,v=(int)y;
    unsigned shade=(unsigned)fminf(8,depth*.77f);
    if (!f->colour)
        return l->tone[shade][l->arms[SDL_clamp(v,0,27)][SDL_clamp(u,0,111)]];
    unsigned a=l->course[(v&127)*5/8][u&255];
    if (f->colour==3) return l->tone[shade][l->course[v&63][u&255]];
    if (f->colour==1) shade=SDL_min(8u,shade+1+f->age/2);
    else a=(v%13==0?2:(a<5?6:a+2));
    return l->tone[shade][a];
}

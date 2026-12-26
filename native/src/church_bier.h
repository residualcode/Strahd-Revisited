/* A six-sided shell resting on its flank. Work in the narrow strip between
   the solid return and the nearest legal player centre at 42.34375. */
static uint32_t bier_pixel(const RoofFace *f,float u,float v,float light) {
    unsigned x=(unsigned)(int)(u*96+384),y=(unsigned)(int)(v*96+96);
    unsigned n=sky_hash(x,y);
    float k=light*f->shade;
    if (f->colour==1) {
        float s=u+.005f*((int)(y%7)-3)*.2f;
        float hem=.017f+.00018f*sky_hash(x,9);
        if (v<hem) return 0;
        bool band=fabsf(v-.127f)<.015f || fabsf(v-.17f)<.006f ||
            (fabsf(s)<.023f && v>.253f && v<.653f) ||
            (fabsf(s)<.118f && fabsf(v-.534f)<.022f);
        if (v<.10f+n*.00014f) k*=.61f;
        k*=.79f+.0013f*n;
        return roof_colour(band && n>21 ? 0x7d3931 : v<.105f ? 0x88715a : 0xb5ab91,k);
    }
    if (f->colour==3) return roof_colour(n>228 ? 0x866043 : 0x292326,k*(.8f+.002f*n));
    if (f->colour==4) return roof_colour(0x1b1113,k);
    unsigned streak=sky_hash(x/18,y+sky_hash(x/37,y/6)/112);
    k*=.68f+.0011f*n+.0014f*streak;
    if (f->colour==2) return roof_colour(0x573722,k);
    float row=v*7+.026f*u,edge=row-floorf(row);
    if (edge<.082f) k*=.4f;
    if (edge>.91f && n>85) k*=1.32f;
    if (fabsf(u-.48f)<.042f || fabsf(u+.73f)<.035f) {
        bool stud=edge>.38f && edge<.53f && (x%7)<3;
        return roof_colour(stud ? 0xa57c56 : n>211 ? 0x664230 : 0x302a29,k);
    }
    return roof_colour(0x5b3b2b,k*(v<.19f ? .71f : .89f));
}

static void fallen_bier(RoofFrame *r,const SceneCamera *c,unsigned option) {
    float dx=19.5f-c->x,dy=42-c->y;
    if (dy>0 || dx*dx+dy*dy>400 || dx*r->dx+dy*r->dy< -1.6f) return;
    RoofFace oak={.material=BIER,.colour=2,.shade=1};
    RoofFace iron={.material=BIER,.colour=3,.shade=1};
    for (int j=-1;j<=1;j+=2) {
        yard_block(r,c,oak,19.5f+j*.67f,42.048f,.057f,.044f,.01f,.804f);
        yard_block(r,c,oak,19.5f,42.029f,1.395f,.024f,.315f+j*.255f,.393f+j*.255f);
        yard_block(r,c,iron,19.5f+j*1.21f,42.031f,.034f,.028f,.561f,.66f);
    }
    /* Raised head, narrow toe. The lid slips down as well as sideways. */
    static const float outline[6][2]={{-1.11f,.217f},{.48f,.048f},{1.03f,.206f},
                                      {1.03f,.804f},{.48f,.997f},{-1.11f,.656f}};
    for (int lid=0;lid<2;lid++) {
        float shift=!lid ? 0 : option==1 ? .047f : option==3 ? .23f : -.153f;
        RoofVertex p[6],q[6],b[6];
        for (int j=0;j<6;j++) {
            float u=outline[j][0],v=outline[j][1];
            float h=v+(lid ? -.044f+(.48f-u)*(option==1 ? .019f : .103f) : .064f);
            float y=lid ? 42.298f-h*.037f : 42.211f;
            p[j]=(RoofVertex){19.5f+u+shift,y,h,u,v};
            q[j]=p[j];q[j].y-=lid ? .038f : .174f;
            b[j]=p[j];b[j].x-=.054f*u;b[j].z+=.126f*(.5f-v);
        }
        RoofFace face=oak;
        face.colour=lid ? 0 : 4;
        RoofVertex mid={19.5f+shift,lid ? 42.28f : 42.084f,lid ? .524f : .564f,0,.5f};
        for (int j=0;j<6;j++) {
            int k=(j+1)%6;
            oak.shade=j==3 || j==4 ? 1.32f : j==2 || j==5 ? .87f : .51f;
            roof_face(r,c,oak,p[j],p[k],q[k],q[j]);
            if (lid) roof_face(r,c,face,mid,p[j],p[k],p[k]);
            else {
                oak.shade=1.28f;
                roof_face(r,c,oak,p[j],p[k],b[k],b[j]);
                RoofVertex s=b[j],t=b[k];s.y=t.y=mid.y;
                roof_face(r,c,face,b[j],b[k],t,s);
                roof_face(r,c,face,mid,s,t,t);
            }
        }
    }
    /* Pleated linen with a short return across the top and uneven hem. */
    RoofFace cloth={.material=BIER,.colour=1};
    float centre=option==1 ? .38f : option==3 ? -.61f : -.24f;
    RoofVertex last[3];
    for (int i=0;i<=10;i++) {
        float u=(i-5)*(option==3 ? .067f : .049f);
        float x=19.5f+centre+u;
        float top=1.065f+.2145f*(centre+u-.48f);
        if (option==1 && centre+u>.48f) top-=.50f*(centre+u-.48f);
        float fold=.007f*(i%3);
        RoofVertex p[3]={{x-.052f+fold,42.323f+fold,.007f+.009f*(i%4),u,0},
                         {x,42.288f+fold,top+.015f,u,top},
                         {x+.02f,42.03f,top+.017f,u,top+.244f}};
        if (i) {
            cloth.shade=i%3==0 ? .68f : i%3==1 ? 1.05f : .87f;
            roof_face(r,c,cloth,last[0],p[0],p[1],last[1]);
            cloth.shade=1.12f;
            roof_face(r,c,cloth,last[1],p[1],p[2],last[2]);
        }
        memcpy(last,p,sizeof p);
    }
    oak.shade=.81f;
    for (int j=-1;j<=1;j+=2)
        yard_block(r,c,oak,19.5f+.55f*j,42.137f,.072f,.064f,.003f,j==1 ? .15f : .24f);
    yard_block(r,c,oak,18.86f,42.294f,.742f,.038f,.007f,.072f);
    yard_block(r,c,iron,18.38f,42.294f,.026f,.044f,.004f,.08f);
}

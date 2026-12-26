/* A fallen board and carrying frame against the west return. The
   outermost pole is at 42.321, short of the player limit 42.34375. */
static uint32_t pall_pixel(const RoofFace *f,float u,float v,float light) {
    unsigned x=(unsigned)((u+2)*80),y=(unsigned)((v+1)*80);
    unsigned n=sky_hash(x,y);
    float tone=.77f+.0013f*n;
    if (f->colour==2) {
        float grain=.8f+.0021f*sky_hash(x/17,y);
        return roof_colour(0x56372b,light*tone*grain);
    }
    if (f->colour==1) {
        float s=u+.036f*sinf(v*11);
        if (v<.05f+.035f*sinf(u*21)+.0001f*n) return 0;
        tone*=.83f+.16f*sinf(s*31)+.12f*sinf(s*68);
        bool band=fabsf(v-.145f)<.024f || fabsf(v-.19f)<.009f || fabsf(s)<.026f ||
                  (fabsf(s)<.13f && fabsf(v-.54f)<.032f);
        return roof_colour(band ? 0x642f2a : 0xb8ab96,tone*light);
    }
    float grain=v+u*.012f+.007f*sinf(u*8+v*6);
    float board=grain*6-floorf(grain*6);
    tone*=.68f+.0021f*sky_hash(x/19,y);
    if (board<.068f) tone*=.42f;
    if (board>.93f) tone*=1.33f;
    if (fabsf(u-.64f)<.038f || fabsf(u+.62f)<.038f)
        return roof_colour(n>208 ? 0x766048 : 0x352f32,light);
    return roof_colour(0x865337,tone*light);
}

static void last_funeral(RoofFrame *r,const SceneCamera *c,unsigned version) {
    float x=19.5f,y=42;
    if (c->y<y || (x-c->x)*(x-c->x)+(y-c->y)*(y-c->y)>400) return;
    RoofFace oak={.material=PALL,.shade=1};
    RoofFace dark={.material=PALL,.colour=2,.shade=1};
    for (int k=-1;k<=1;k+=2) {
        yard_block(r,c,dark,x+.69f*k,y+.079f,.062f,.052f,.015f,.82f);
        yard_block(r,c,dark,x,y+.148f,1.39f,.04f,.36f+k*.29f,.435f+k*.29f);
    }
    if (version==1) {
        /* Hexagonal coffin lid with shoulders tapering to the foot. */
        static const float points[][2]={{-1,.17f},{.48f,.047f},{1,.21f},
                                        {1,.745f},{.48f,.91f},{-1,.59f}};
        RoofVertex mid={x,y+.22f,.44f,0,.44f};
        for (int i=0;i<6;i++) {
            const float *p=points[i],*q=points[(i+1)%6];
            RoofVertex a={x+p[0],y+.22f,p[1],p[0],p[1]},b={x+q[0],y+.22f,q[1],q[0],q[1]};
            roof_face(r,c,oak,mid,a,b,b);
            RoofVertex l=a,h=b;l.y-=.11f;h.y-=.11f;
            roof_face(r,c,dark,a,b,h,l);
        }
    }
    float u=version==1 ? -.29f : .31f,w=version==1 ? .24f : .53f;
    float high=version==1 ? .76f : .726f;
    oak.colour=1;
    roof_face(r,c,oak,(RoofVertex){x+u-w-.09f,y+.318f,0,-w,0},(RoofVertex){x+u+w,y+.318f,0,w,0},
              (RoofVertex){x+u+w,y+.242f,high+.046f,w,high},(RoofVertex){x+u-w,y+.242f,high-.05f,-w,high});
    roof_face(r,c,oak,(RoofVertex){x+u-w,y+.242f,high-.05f,-w,high},(RoofVertex){x+u+w,y+.242f,high+.046f,w,high},
              (RoofVertex){x+u+w,y+.092f,high,w,high+.17f},(RoofVertex){x+u-w,y+.092f,high-.04f,-w,high+.17f});
    yard_block(r,c,dark,x-.17f,y+.275f,1.19f,.046f,.008f,.075f);
}

static void forgotten_cross(RoofFrame *r,const SceneCamera *c) {
    float x=24.5f,y=2.5f;
    RoofFace stone={.material=MARKER,.shade=1};
    church_course(r,c,stone,x,y,3.54f,3.9f,.93f,.59f);
    church_course(r,c,stone,x,y,3.9f,4.14f,.59f,.43f);
    yard_block(r,c,stone,x,y,.245f,.20f,4.14f,5.64f);
    yard_block(r,c,stone,x,y,1.09f,.215f,5.64f,6.11f);
    yard_block(r,c,stone,x,y,.235f,.206f,6.11f,6.91f);
    yard_block(r,c,stone,x,y,.304f,.225f,6.89f,7.04f);
    for (int k=-1;k<=1;k+=2) {
        yard_block(r,c,stone,x+k*1.065f,y,.074f,.23f,5.565f,6.175f);
        yard_block(r,c,stone,x,y+k*.223f,.29f,.033f,5.575f,6.17f);
        /* A weathered quatrefoil in the crossing, without the ruby. */
        for (int j=0;j<4;j++) {
            float u=x+(j==0 ? .114f : j==2 ? -.114f : 0);
            float z=5.865f+(j==1 ? .114f : j==3 ? -.114f : 0);
            yard_block(r,c,stone,u,y+k*.268f,.071f,.021f,z-.07f,z+.07f);
        }
    }
}

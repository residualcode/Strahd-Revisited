/* One weathered coursing pattern for the original ray hits and projected
   faces. Build once on first use, before issuing any worker jobs. */
typedef struct ChurchStone {
    ChurchArt art;
    RoofFace shaft[160];
    unsigned faces, bell_faces;
    RoofFace resting_bell[16*12];
    uint8_t course[96][64];
    uint8_t wear[384][512];
    uint32_t light[8][162][80];
    unsigned char run[47][38][2];
} ChurchStone;

/* Eight stencils in a common stone opening. The upper byte marks
   surviving amber panes eligible for candlelight. */
static uint32_t pointed_light(int i,int j,int style) {
    float x=(i-39.5f)/32, u=fabsf(x), z=(j+.5f)/32;
    float rim=fmaxf(-z+.24f,fmaxf(u-.86f,z-4.73f+.54f*u+.89f*u*u));
    if (rim>.20f) return 0;
    float mottling=.87f+.00083f*sky_hash(i/3,j/6);
    if (rim>-.155f) {
        float v=rim>.155f ? .42f : rim>.092f ? 1.16f : rim>.03f ? .68f :
                rim>-.045f ? 1.03f : rim>-.098f ? .50f : .27f;
        if (j>116 && (i+2*j)%16==0) v*=.66f;
        return roof_colour(0x9d9db2,v*mottling);
    }
    int n=(style%3==1) ? 3 : 2;
    float width=1.42f/n;
    float pane=(x+.71f)/width, d=fabsf(pane-floorf(pane)-.5f);
    float arch=z+(n==3 ? .92f : 1.21f)*d;
    if (z>3.64f) {
        float y=z-4.01f;
        float rose=style%3==2 ? (u-.236f)*(u-.236f)+y*y : u*u+y*y;
        float size=style%3==2 ? .028f : .075f;
        if (rose<size) {
            if (style%3==0 && fabsf(u-fabsf(y))<.035f) return 0xff4a4543;
        } else return rose<size+.048f ? 0xff717191 : 0xff211e24;
    } else {
        if (d>.413f || (arch>3.53f && arch<3.64f))
            return roof_colour(0x8989a1,(d>.475f ? .51f : .89f)*mottling);
        if (arch>=3.64f) return 0xff211e24;
    }
    int row=j/7,col=i/6;
    unsigned chip=sky_hash(col+style*29,row), strip=sky_hash(style,(int)pane);
    if (j%17==0 || i%6==0 || (i+j+style)%11==0) return 0xff242129;
    if (chip<20 || (style==4 && x>.06f && j<51+i/3) ||
        (style==7 && x<-.11f && j>89 && j<108)) return 0xff17171f;
    unsigned colour=chip<68 ? 0x984341 : chip<160 ? 0x395479 : chip<203 ? 0x656175 : 0xb18149;
    float shade=(.58f+.0013f*strip)*mottling;
    if (style==5 || style==3) shade*=.64f;
    uint32_t rgb=roof_colour(colour,shade);
    return chip>=203 && (style==0 || style==6) ? rgb&0x00ffffff : rgb;
}

static ChurchStone *build_stone(const Wall *original) {
    if (!original || original->width!=64 || original->height!=128) return NULL;
    ChurchStone *s=calloc(1,sizeof *s);
    if (!s) return NULL;
    paint_church(&s->art);
    for (unsigned j=0;j<SDL_arraysize(church_runs);j++) {
        ChurchRun b=church_runs[j];
        int x=b.x-(b.dx<0 || b.dy>0),y=b.y-(b.dy<0 || b.dx<0);
        for (int i=0;i<b.length;i++,x+=b.dx,y+=b.dy) s->run[y][x][b.dx!=0]=j+1;
    }
    /* Resource 62 has mortar rows 22/23, 46/47, 70/71, 94/95.
       Copy four whole courses in row order. The stock upper 96 rows
       end at z=2.625 and the next course begins with the same phase. */
    for (int v=0;v<96;v++) for (int u=0;u<64;u++)
        s->course[v][u]=original->pixels[u*128+v];
    for (int y=0;y<384;y++) for (int x=0;x<512;x++) {
        unsigned streak=sky_hash(x/4,y/96), patch=sky_hash(x/22,y/27);
        unsigned grain=sky_hash(x,y);
        int wear=0;
        if (streak<41) wear+=24+grain/16;
        if (patch<63) wear+=18;
        if (patch<35 && grain<39) wear=128+grain;
        s->wear[y][x]=wear;
    }
    for (int k=0;k<8;k++) for (int y=0;y<162;y++) for (int x=0;x<80;x++)
        s->light[k][y][x]=pointed_light(x,y,k);
    return s;
}

static uint32_t stock_course(const RoofFrame *r,float u,float z,unsigned shade) {
    int ty=(int)floorf((2.625f-z)*(128.f/1.5f))%96;
    if (ty<0) ty+=96;
    int tx=(int)floorf(u*64)&63;
    return r->palette[(uint8_t)(r->stone->course[ty][tx]-shade)];
}

static uint32_t block_colour(const RoofFrame *r,float u,float z,float light,uint32_t stone) {
    if (r->patina) {
        unsigned x=(int)floorf(u*32)&511;
        int y=(int)floorf(fabsf(z)*32)%384;
        unsigned wear=r->stone->wear[y][x];
        if (wear>=128) stone=sky_mix(stone,z<1 ? 0xff525834 : 0xff96967c,51);
        else light*=1-.0032f*wear;
        if (z<.38f) light*=.81f+.5f*z;
    }
    return light==1 ? stone : roof_colour(stone,light);
}

static uint32_t abbey_bay(const RoofFrame *r,unsigned j,float u,float z,float light,uint32_t stone) {
    ChurchRun b=church_runs[j];
    float width=b.length/(float)b.bays, x=u-(floorf(u/width)+.5f)*width;
    if (j==8) {
        width=3.25f;
        x=u-(floorf(u/width)+.5f)*width;
    }
    float height=(j>=2 && j<=4) || (j>=9 && j<=11) ? 5.85f : r->cornice;
    float base=height<6 ? 1.53f : 1.94f;
    if (fabsf(x)<1.25f && z>=base) {
        unsigned style=(j*5+(int)(u/width)*3)&7;
        unsigned row=(z-base)*(height<6 ? 39.2f : 162.f/(height-base-.24f));
        unsigned col=SDL_min(79,(int)((x+1.25f)*32));
        uint32_t panel=row<162 ? r->stone->light[style][row][col] : 0;
        if (panel) {
            uint32_t rgb=roof_colour(panel,light*r->light);
            if (!(panel>>24)) rgb=sky_mix(rgb,0xffdb9651,132*r->particles.wind.darkness);
            return rgb;
        }
    }
    if (z<base+.17f && fabsf(x)<1.13f) {
        float runoff=(float)sky_hash((int)((u+8)*24),j)/255;
        if (z>base-.22f) light*=.58f;
        else if (r->patina && z>base-.35f-runoff*1.32f && runoff>.64f) light*=.75f;
    }
    if (fabsf(x)>width*.5f-.44f) light*=.69f;
    if (z>height-.25f) light*=.52f;
    if (height>8 && z>height-.56f && z<height-.29f &&
        fabsf(x*3-roundf(x*3))+.9f*fabsf(height-z-.42f)<.21f) light*=.42f;

    return block_colour(r,u+3*j,z,light,stone);
}

static uint32_t abbey_wall(const Environment *env,const RayHit *h,float z,uint32_t stone) {
    const RoofFrame *r=env->roofs;
    if (!r->stone) return stone;
    /* Vegetation follows the foot of the wall. Keep the treatment
       below the sills and clear of door art, even at grazing angles. */
    if (r->yard && z>=0 && z<1.17f) {
        float s=h->side ? h->x+h->texture_u : h->y+h->texture_u;
        int u=(int)(s*48),v=(int)(z*48);
        unsigned grain=sky_hash(u,v),pocket=sky_hash(u/20,h->x+h->y);
        float toe=.11f+grain*.00061f+pocket*.00063f;
        if (z<toe+.2f)
            stone=sky_mix(stone,0x191925,(unsigned)(275*(toe+.2f-z)));
        if (z<toe && pocket>137 && grain>105)
            stone=sky_mix(stone,grain>187 ? 0x464936 : 0x292f28,120);
        int root=(int)s;
        unsigned seed=sky_hash(root,h->side ? h->y : h->x);
        if (seed<61 && z<.97f && fabsf(s-root-.46f+.035f*((v/5)%4))<(.98f-z)*.23f) {
            unsigned leaf=sky_hash(u/3,v/3);
            if (leaf>79) stone=sky_mix(stone,leaf>178 ? 0x434a36 : 0x222631,grain>207 ? 106 : 167);
        }
    }
    int j=r->stone->run[h->y][h->x][h->side]-1;
    uint32_t colour;
    if (j>=0) {
        ChurchRun b=church_runs[j];
        float u=b.dx ? (h->x+h->texture_u-b.x)*b.dx : (h->y+h->texture_u-b.y)*b.dy;
        if (j==7 || (j==8 && u<4.5f))
            return block_colour(r,u,z,1,stone);
        colour=abbey_bay(r,j,j==8 ? u-4.5f : u,z,1,stone);
    } else {
        float u=h->side ? 24-h->x-h->texture_u : (h->y+h->texture_u-44)*(h->x<24 ? -1 : 1);
        float shade=fabsf(u)>2.47f ? (fabsf(u)>2.85f ? .71f : 1.17f) : 1;
        if (h->y==46 && h->side && fabsf(u-.5f)<1.17f) shade*=.38f;
        colour=block_colour(r,u,z,shade,stone);
    }
    return colour;
}

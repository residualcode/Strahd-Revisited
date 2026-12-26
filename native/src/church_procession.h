/* One byte per sixteenth of a cell. Bake irregular courses once when
   entering the region. All cuts and joints belong to the ground plane. */
static void yard_lane(ChurchGround *g,float x,float y,float a,float b,float w,float end) {
    float dx=a-x,dy=b-y,len=sqrtf(dx*dx+dy*dy);
    dx/=len; dy/=len;
    int x0=SDL_max(0,(int)((fminf(a,x)-3)*16)),x1=SDL_min(1280,(int)((fmaxf(a,x)+3)*16));
    int y0=SDL_max(0,(int)((fminf(b,y)-3)*16)),y1=SDL_min(1024,(int)((fmaxf(b,y)+3)*16));
    bool apron=x==23.5f && a==x;
    for (int j=y0;j<y1;j++) for (int i=x0;i<x1;i++) {
        float u=(i+.5f)/16-x,v=(j+.5f)/16-y;
        float t=dx*u+dy*v,d=dy*u-dx*v;
        float f=SDL_clamp(t/len,0,1);
        d+=sinf(f*PI)*(.19f*sinf(t*1.22f)+.10f*sinf(t*.43f));
        float r=w+(end-w)*f;
        unsigned n=sky_hash(i/3,j/3),q=sky_hash(i,j);
        float edge=r+.19f*sinf(t*2.7f)+n*.0016f-.19f-fabsf(d);
        if (t<0) edge+=t;
        if (t>len) edge-=t-len;
        if (edge<-.22f) continue;
        unsigned char *p=&g->tile[j][i];
        bool flag=apron && t<3.25f;
        int course=(int)((t+8)*16+(n>217)),depth=flag ? 10 : 6;
        int row=course/depth;
        int step=(flag ? 16 : 8)+sky_hash(row,9)%4;
        int along=(int)((d+5)*16)+sky_hash(row,(int)x)%step;
        unsigned key=sky_hash(along/step,row);
        int h=course%depth,l=along%step;
        if (edge<0 || (key<(flag ? 10u : 39u) && t>1) || (edge<.29f && key<116)) {
            if (!*p) *p=q<21 ? 9 : q<34 ? 10 : 1;
            continue;
        }
        if (*p>=3 && !apron) continue;
        int bevel=SDL_min(l,step-1-l)+SDL_min(h,depth-1-h);
        if (!l || !h || bevel<2 || (key%7==1 && l==h+2 && q<194)) *p=q<16 ? 10 : 1;
        else if (h==1 || l==1) *p=2;
        else if (h==depth-1 || l==step-1) *p=7;
        else *p=3+key%4;
    }
}

static void yard_surface(ChurchGround *g,const App *a) {
    memset(g->tile,0,sizeof g->tile);
    if (g->area==18) {
        yard_lane(g,78.5f,50.5f,45.5f,52.5f,.39f,.94f);
        yard_lane(g,45.5f,52.5f,23.5f,51.5f,.94f,1.26f);
        yard_lane(g,23.5f,51.5f,10.5f,55.5f,1.11f,.66f);
        yard_lane(g,10.5f,55.5f,6.5f,62,.66f,.86f);
        yard_lane(g,23.5f,47,23.5f,51.5f,1.92f,1.26f);
    } else {
        yard_lane(g,31.5f,1,31.5f,9,1.12f,1);
        yard_lane(g,31.5f,9,21.5f,11.5f,.92f,.62f);
        yard_lane(g,21.5f,11.5f,18,14.5f,.62f,.72f);
        yard_lane(g,31.5f,9,35.5f,17.5f,.67f,.5f);
        yard_lane(g,35.5f,17.5f,31,30,.5f,.24f);
    }
    /* Map-local contact shadow, moss and fallen chips. Skip the threshold. */
    for (unsigned y=1;y+1<a->map.height;y++) for (unsigned x=1;x+1<a->map.width;x++) {
        if (!material(a,x,y) || (a->level==18 && x==23 && y==46)) continue;
        for (int j=-13;j<=13;j++) for (int i=-13;i<=13;i++) {
            int u=x*8+4+i,v=y*8+4+j;
            if (u<0 || v<0 || u>=640 || v>=512) continue;
            unsigned n=sky_hash(u,v);
            int d=i*i+j*j;
            int shade=184-2*d+n/5;
            if (shade>g->shade[v][u]) g->shade[v][u]=(uint8_t)shade;
            if (d<84 && n>139 && !g->tile[2*v][2*u]) {
                g->tile[2*v][2*u]=n>245 ? 5 : n>218 ? 9 : 8;
                if (n>238) g->tile[2*v+1][2*u]=n>245 ? 2 : 8;
            }
        }
    }
    if (g->area==18) {
        if (g->polish) {
            for (int j=0;j<5;j++) for (int i=-11;i<12;i++)
                g->shade[336+j][156+i]=(uint8_t)(240-j*32-abs(i)*3);
        }
        /* A few petals washed out from under the carrying frame. */
        for (int i=0;i<38;i++) {
            int u=296+sky_hash(i,22)%38,v=677+sky_hash(i,53)%10;
            g->tile[v][u]=(i%4) ? 9 : 15;
        }
    }
    for (unsigned k=0;k<a->map.placement_count;k++) {
        const GdPlacement *p=&a->map.placements[k];
        if (!p->in_bounds || p->hidden || p->kind!=GD_PLACEMENT_AUXILIARY) continue;
        unsigned type=p->type_id;
        bool tree=type>=60 && type<=67;
        if (!tree && type!=85 && type!=119) continue;
        int x=p->x_fixed/4096,y=p->y_fixed/4096;
        if (tree) {
            for (int j=-10;j<=10;j++) for (int i=-11;i<=11;i++) {
                unsigned v=y/2+j,u=x/2+i;
                if (u>=640 || v>=512) continue;
                int value=148-i*i-j*j+sky_hash(u,v)/9;
                if (value>g->shade[v][u]) g->shade[v][u]=(uint8_t)value;
            }
            continue;
        }
        bool torn=type==119;
        if (g->polish) {
            /* Ash, gravel and dry grass break the oval where the turf
               meets the marker. Never stamp over the processional road. */
            for (int j=-3;j<=6;j++) {
                int side=sky_hash(k,j)>126 ? 1 : -1;
                int a=x+side*(6+(int)sky_hash(j,k)%9),b=y+3*j+(int)sky_hash(k+1,j)%3;
                for (int q=-3;q<=3;q++) for (int t=-4;t<=4;t++) {
                    unsigned u=a+t,v=b+q,n=sky_hash(u,v);
                    if (u>=1280 || v>=1024 || g->tile[v][u] || t*t+2*q*q>4+(int)n/17) continue;
                    g->tile[v][u]=n>247 ? 5 : n>217 ? 9 : torn && n>141 ? 13 : 8;
                }
            }
        }
        for (int j=-4;j<=23;j++) for (int i=-10;i<=10;i++) {
            unsigned v=y+j,u=x+i;
            if (u>=1280 || v>=1024) continue;
            unsigned n=sky_hash(u,v),m=sky_hash(u/3,v/3);
            int d=i*i*3+(j-9)*(j-9)+(int)m/4;
            if (g->polish) {
                d+=(int)sky_hash(u/4+k,v/3)/3-41;
                if (torn && j>0 && j<18 && (i==j/4-4 || i==5-j/3)) d/=3;
            }
            if (d>198) continue;
            uint8_t t=torn ? (d<93 ? 11 : n<55 ? 12 : 13) : (d<114 ? 14 : 1);
            if (d>160) t=n<36 ? 9 : 0;
            if (torn && (i==j/3-6 || i==6-j/4) && j>6 && j<19) t=15;
            if (t) g->tile[v][u]=t;
        }
    }
}

static inline uint32_t yard_soil(const Environment *env,float x,float y,unsigned light,
                                 uint32_t base,unsigned grain) {
    static const unsigned palette[]={0,0x413730,0x514f5c,0x7b7980,0x77747a,0x676875,0x847e78,
        0x99949a,0x595842,0x936137,0x595836,0x261d22,0x775137,0x463027,0x514636,0x896445};
    unsigned id=env->soil->tile[(int)(y*16)][(int)(x*16)];
    if (!id) return base;
    unsigned value=SDL_min(249u,light+17+(grain>>3));
    uint32_t tone=sky_mix(0x17151d,palette[id],value);
    if (env->paving_wet>0) tone=sky_mix(tone,0x201e27,(unsigned)(env->paving_wet*89));
    return sky_mix(tone,base,id==1 || id==14 ? 110 : 33);
}

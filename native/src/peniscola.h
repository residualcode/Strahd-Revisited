/* Painted in local texels once per renderer, before any worker dispatch.
   The 160 by 120 niche fills two courses of wall cells at 80 dots/unit.
   Indices 0..15 limestone, 16..31 oak, 32..47 crimson, 48..63 silver,
   64..79 beeswax, 80..95 soot and green-grey damp. */
typedef struct LunaStone {
    uint8_t course[96][256], seat[120][160], arms[28][112];
    uint32_t tone[9][96];
} LunaStone;

static int luna_clamp(int n) { return n<0?0:n>15?15:n; }

static int luna_block(int x,int y) {
    unsigned bed=y/16;
    int a=(x+sky_hash(bed,93)%24)%32,b=y%16;
    unsigned noise=sky_hash(x,y),cloud=sky_hash(x/5,y/4);
    int val=8+sky_hash((x+sky_hash(bed,93)%24)/32,bed)%4;
    val+=(int)(noise%5)/2-1;
    if (cloud<61) val--;
    if (b==0 || a==0) val=1+noise%3;
    else if (a==31 || b==15 || (a<3 && b<3)) val-=3;
    else if (a==1 || b==1) val+=2;
    if (noise<7 && cloud<130) val-=3;
    if (y<5) val-=3;
    if (y>75) {
        val-=(y-75)/4;
        if (sky_hash(x/6,19)+noise/4>215 && y>79+(int)(cloud%9))
            return 80+luna_clamp(val);
    }
    return luna_clamp(val);
}

static void luna_lettering(LunaStone *l) {
    /* NON CEDAM. Cut the grooves first, with reflected light on one lip. */
    static const uint8_t strokes[9][7]={
        {17,25,25,21,19,19,17},{14,17,17,17,17,17,14},{17,25,25,21,19,19,17},
        {0},{15,17,16,16,16,17,15},{31,16,16,30,16,16,31},
        {30,17,17,17,17,17,30},{4,10,17,17,31,17,17},{17,27,21,21,17,17,17}
    };
    for (int i=0;i<9;i++) for (int j=0;j<7;j++) for (int k=0;k<5;k++)
        if (strokes[i][j]&(16>>k)) {
            int x=49+i*7+k,y=100+j;
            l->seat[y+1][x]=12+sky_hash(x,y)%3;
            l->seat[y][x]=1+sky_hash(x,y)%3;
        }
}

static void luna_alcove(LunaStone *l) {
    for (int y=0;y<120;y++) for (int x=0;x<160;x++) {
        int d=x-80,a=abs(d),n=sky_hash(x,y),p=n%3-1;
        int c=luna_block(x,y*96/120);
        /* Segmented arch, recessed shadow and square impost blocks. */
        int r=(int)sqrt((a+21)*(a+21)+(55-y)*(55-y));
        if (y<55 && r<=66) {
            if (r<55) c=1+(n&1);
            else {
                int joint=(int)(atan2(55-y,a+21)*43);
                c=r==55 || r==65 || !(joint%7) ? 2 : r==56 || r==64 ? 12 : 8+p;
            }
        }
        if (y>=55 && a<=44) c=a<35 ? 2+(n&1) : a<37 ? 4 : a<40 ? 11+p : 7+p;
        if (a>=32 && a<=47 && (abs(y-55)<4 || (y>=88 && y<=95)))
            c=y==52 || y==88 ? 13 : y==57 || y==95 ? 2 : 8+p;
        /* Tall oak back, blind tracery and a frayed silk field. */
        if (a<=24 && y>=23 && y<89) {
            c=16+(a==24 || a==18 ? 3 : 6+(int)(sky_hash(x,y/12)%3)+p);
            if (y==23 || y==26 || a==23 || a==19) c=28+p;
            if (y==27 || y==24) c=19+p;
            if (a<17 && y>=29 && y<63-a/3-(int)(sky_hash(x,53)%4)) {
                c=32+((a==15 || y==30)?12:6+(int)(sky_hash(x/4,13)%4))+p;
                if (n<9) c=36;
                int rim=d*d+(y-45)*(y-45),hollow=d*d+(y-51)*(y-51);
                if (rim<145 && hollow>=121)
                    c=48+(rim>120 || hollow<141 ? 8 : 13)+p;
            }
        }
        /* Paired finials. A broad empty seat with a worn leading edge,
           tapered arm rests and end-grain posts. */
        if (abs(a-22)<4 && y>15+abs(a-22)*2 && y<25)
            c=16+(a>=22?6:11)+p;
        if (y>=69 && y<78 && a<=21+(y-69)) c=16+(y==69 ? 4 : 9+p);
        if (y>=78 && y<93 && a<28) c=16+(y==78 ? 12 : y==79 || y==91 ? 7 : y<83 ? 4 : 6)+p;
        if (y>=62 && y<=71 && abs(a-22-(y-62)/2)<5)
            c=16+(y==62 ? 13 : y<67 ? 10 : 4)+p;
        if (a>=22 && a<=30 && y>=69 && y<=92)
            c=16+(y==69 || a==23 ? 12 : a==30 || a==22 || y==77 ? 3 : 7)+p;
        if (abs(a-26)+abs(y-73)<=2) c=64+10+p;
        if (y>=92 && y<98 && a<33) c=y==92 ? 11 : y==96 ? 3 : 7+p;
        if (y>=97 && y<=110 && a<37) c=y==97?12:y==110 || a==36?3:9+p;
        if (y>110 && a<40+(y-111)/2) c=y==111?12:y==114?3:7+p;
        /* Paired sanctuary ledges and dark iron brackets. */
        if (a>=41 && a<=78) {
            if (y>=77 && y<83) c=y==77?12:y==82?2:6+p;
            if (y>=83 && y<94 && abs(a-60)<(97-y)) c=3+p;
            if (y<77 && y>49 && a>=47 && a<76) c=luna_clamp(c-4);
        }
        l->seat[y][x]=(uint8_t)c;
    }
    luna_lettering(l);
    static const int height[]={15,11,18,14,9,16,12,17,10,14,16,11,21};
    for (int i=0;i<13;i++) {
        int x=i<6 ? 6+i*5 : i==12 ? 154 : 126+(i-6)*4;
        int top=75-height[i];
        for (int y=top;y<=75;y++) {
            l->seat[y][x-1]=75+(sky_hash(x,y)%3);
            l->seat[y][x]=74-(y-top)/6;
            l->seat[y][x+1]=y<top+2 ? 74 : 69;
            if (y>top+1 && y<top+3+i%5) l->seat[y][x]=77;
        }
        l->seat[top-2][x]=l->seat[top-1][x]=0;
        l->seat[76][x-1]=l->seat[76][x]=l->seat[76][x+1]=2;
    }
}

static void luna_frieze(LunaStone *l) {
    /* Incise the three thistles, flared cross and horizontal bars.
       Recessed fields are outlined by picking the north-west lip. */
    bool cut[28][112]={{0}};
    static const unsigned bloom[]={0x08,0x2a,0x7f,0x3e,0x3e,0x1c,8,73,107,62,28,8,8,8};
    for (int y=1;y<27;y++) for (int x=1;x<111;x++) {
        int u=abs(x-56),v=abs(y-13);
        bool cross=u<=9 && v<=9 && SDL_min(u,v)<=1+SDL_max(u,v)*SDL_max(u,v)/19;
        bool band=x>=78 && x<=98 && v<=6 && v%5<=1;
        bool bud=false;
        for (int i=0;i<3;i++) {
            int s=x-10-i*10,t=y-8+(i==1?2:0);
            if ((unsigned)s<7 && (unsigned)t<14 && (bloom[t]&(1u<<s))) bud=true;
        }
        cut[y][x]=cross || band || bud;
    }
    for (int y=0;y<28;y++) for (int x=0;x<112;x++) {
        int n=(int)(sky_hash(x,y)%3)-1;
        int c=y==0||y==24?14:y==1||y>=25||y==23?3:7+n;
        if (y>1 && y<23) {
            if (x==4 || x==42 || x==70 || x==106) c=3;
            if (cut[y][x]) c=!cut[y-1][x] || !cut[y][x-1] ? 14+n : 10+n;
            else if (cut[y-1][x] || (x && cut[y][x-1])) c=1+n;
            else if (cut[y+1][x]) c=3+n;
        }
        l->arms[y][x]=c;
    }
}

static LunaStone *luna_build(void) {
    LunaStone *l=malloc(sizeof *l);
    if (!l) return NULL;
    static const unsigned hues[]={0xb8b4a1,0xab7043,0xa32733,0xe6e1d1,0xe8c784,0x757b61};
    for (int shade=0;shade<9;shade++) for (int i=0;i<96;i++)
        l->tone[shade][i]=wood_scale(0xff000000|hues[i>>4],(.13f+.058f*(i%16))*(1-.085f*shade));
    for (int y=0;y<96;y++) for (int x=0;x<256;x++) l->course[y][x]=luna_block(x,y);
    luna_alcove(l);
    luna_frieze(l);
    return l;
}

/* Static relief in an existing solid return, visible only from its
   chamber. Never reinterpret the opposite face of a shared wall. */
static inline uint32_t luna_wall(const LunaStone *l,const RayHit *h,const SceneCamera *c,
                                 double z,unsigned shade,unsigned phase) {
    if (h->y==30 && h->side && (h->x==7 || h->x==8) && c->y>=31) {
        int x=SDL_clamp((int)((9-h->x-h->texture_u)*80),0,159);
        int y=SDL_clamp((int)((WALL_HEIGHT-z)*80),0,119);
        if (x>=151 && x<=157 && y>=43 && y<53) {
            int height=52-y,side=x-154;
            if (height>4) side+=phase==1 ? -1 : phase==3 ? 1 : 0;
            if (height<7+(int)(phase&1) && abs(side)<(height>4?1:2))
                return side||height>4 ? 0xffff962e : height>0 ? 0xffffedaa : 0xfff56329;
        }
        /* Confine the dying light to the wax, bracket and adjacent
           surface. This also works without a scene-wide lighting pass. */
        uint32_t c0=l->tone[shade][l->seat[y][x]];
        int glow=400-(x-154)*(x-154)-(y-50)*(y-50);
        if (glow>0) c0=sky_mix(c0,0xffff8c26,(glow*(64+8*phase))>>9);
        return c0;
    }
    int x=(h->side ? h->x : h->y)*64+(int)(h->texture_u*64);
    int y=SDL_clamp((int)((WALL_HEIGHT-z)*64),0,95);
    uint32_t c0=l->tone[shade][l->course[y][x&255]];
    if (h->y==30 && h->side && h->x==6 && c->y>=31) {
        int u=(int)((9-h->x-h->texture_u)*80)-154;
        int v=(int)((WALL_HEIGHT-z)*80)-50;
        int glow=400-u*u-v*v;
        if (glow>0) c0=sky_mix(c0,0xffff8c26,(glow*(64+8*phase))>>9);
    }
    return c0;
}

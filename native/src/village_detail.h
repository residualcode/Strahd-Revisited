/* Wall-space reliefs. Local x runs along the wall, y up from the sill
   of the street. These are colour samples only, never scene objects. */
enum VillageKit {
    VD_NONE, VD_WOOD, VD_CASKS, VD_WHEEL, VD_SHELF, VD_TIMBER,
    VD_POTS, VD_CLOTH, VD_BENCH, VD_IVY, VD_STRAW, VD_CASK,
    VD_CRATES, VD_ROPE, VD_BUCKET, VD_BRACE, VD_END
};
enum { VD_FEW=18 };
static const struct { uint8_t x,y,kind; } village_stock[]={
    {34,55,VD_WOOD},
    {67,73,VD_CASKS},
    {28,90,VD_WHEEL},
    {55,54,VD_SHELF},
    {108,64,VD_WOOD},
    {42,80,VD_TIMBER},
    {87,47,VD_POTS},
    {38,53,VD_CLOTH},
    {67,76,VD_BENCH},
    {24,87,VD_IVY},
    {19,55,VD_STRAW},
    {29,59,VD_CASK},
    {76,65,VD_SHELF},
    {115,109,VD_CRATES},
    {51,52,VD_ROPE},
    {40,71,VD_BUCKET},
    {39,28,VD_BRACE},
    {82,77,VD_CRATES},
    {54,71,VD_POTS},
    {28,62,VD_WOOD},
    {87,60,VD_SHELF},
    {64,48,VD_BUCKET},
    {18,81,VD_TIMBER},
    {15,73,VD_CASK},
    {75,84,VD_STRAW},
    {105,79,VD_WHEEL},
    {48,92,VD_CLOTH},
    {68,84,VD_BENCH},
    {78,99,VD_WOOD},
    {92,70,VD_ROPE},
    {96,49,VD_BUCKET},
    {11,57,VD_CASK},
    {119,85,VD_IVY},
    {54,107,VD_CLOTH},
    {91,81,VD_CRATES},
    {111,70,VD_TIMBER},
    {19,80,VD_POTS},
    {40,108,VD_WOOD},
    {95,119,VD_WHEEL},
    {22,53,VD_BRACE},
};

static uint32_t cooper(int x,int y,int size,bool open) {
    if (y<0 || y>size+5 || abs(x)>size) return 0;
    float h=(float)y/size, u=2.f*x/size;
    float lip=open ? .73f+.23f*h : .97f-.52f*(h-.52f)*(h-.52f);
    if (fabsf(u)>lip) return 0;
    float end=sqrtf(fmaxf(0,1-u*u/(lip*lip)));
    float a=h+.105f*end;
    if (h>1+.104f*end || a<.11f) return 0;
    if (a>1) {
        if (a<1.035f || h>1+.080f*end) return 0xffb18857;
        return open ? 0xff201919 : (x+80)%7==0 ? 0xff4a3228 : 0xff86603e;
    }
    float light=.49f+.42f*end-.27f*u;
    if (a>.91f || a<.19f || (!open && (fabsf(a-.36f)<.034f || fabsf(a-.74f)<.034f)))
        return wood_scale((x+44)%9==0 ? 0xffb8a987 : 0xff484343,light);
    float stave=asinf(u/lip)*3.6f+6;
    return wood_scale(stave-floorf(stave)<.13f ? 0xff37221a :
                      (int)stave%2 ? 0xff89603d : 0xff745038,light);
}

static uint32_t domestic_sample(int kind,int x,int y) {
    const uint32_t dark=0xff33251f, iron=0xff484240, oak=0xff785036, cut=0xffb08759;
    int a=abs(x);
    switch (kind) {
    case VD_WOOD:
        if (a<38 && y>=2 && y<5) return dark;
        for (int j=0;j<4;++j) for (int k=0;k<7-j;++k) {
            unsigned grain=sky_hash(k,j);
            int dx=x-(2*k+j-6)*5,dy=y-9-8*j-(int)(grain%3);
            int r=dx*dx+dy*dy;
            if (r<30) return r>18 ? (dy>3?oak:dark) :
                wood_scale((dy==dx && dx>0) || r==5 ? oak:cut,.60f+.00175f*grain);
        }
        if (y>4 && y<33 && a+y/3<34) return dark;
        break;
    case VD_CASKS: {
        uint32_t c=cooper(x+16,y-2,38,false);
        return c?c:cooper(x-15,y-4,30,false);
    }
    case VD_CASK: return cooper(x,y-2,45,false);
    case VD_BUCKET:
        if (abs(x*x+(y-21)*(y-21)-121)<16 && y>20) return iron;
        return cooper(x,y-2,23,true);
    case VD_WHEEL: case VD_ROPE: {
        bool wheel=kind==VD_WHEEL;
        int b=y-(wheel?29:61);
        float r=hypotf(x,b*(wheel?1:.78f));
        if (wheel) {
            if (r>27 || (x>15 && b>0 && b<14 && r>20)) break;
            if (r>25 || r<3) return iron;
            if (r>21 || r<7) return r>24 || r<4 ? cut:dark;
            if (a<=1 || abs(b)<=1 || abs(a-abs(b))<2) return oak;
        } else {
            if (a<=3 && b>=7 && b<20) return dark;
            if (r<14 && r>6) return (int)(r+.34f*x)%3 ? 0xffa18057:dark;
            if (b<0 && b>-30 && abs(x-8-b/6)<=1) return cut;
        }
        break;
    }
    case VD_BENCH:
        if (a<37 && y>=20 && y<=25) return y>23 ? cut:oak;
        if (a>=26 && a<32 && y>=2 && y<20) return a==26 ? oak:dark;
        if (a<26 && y>8 && y<20 && (y<=10 || y+a/2>=27)) return dark;
        break;
    case VD_POTS: case VD_SHELF: {
        bool shelf=kind==VD_SHELF;
        int h=y-(shelf?56:3);
        if (shelf && h<=0 && h>=-4 && a<34) return h==0?cut:oak;
        if (shelf && h<-4 && h>-12 && abs(a-22)<3) return dark;
        int u=x+(x<-10?21:x>11?-21:0);
        float size=shelf?.61f:.87f;
        float z=h/size;
        if (z>0 && z<24 && a<32) {
            float w=z>20?6:z>17?4:10-.048f*(z-9)*(z-9);
            if (abs(u)<w*size)
                return wood_scale(z>22 ? dark : z>20 || (z>13 && z<15) ? cut :
                                  x>11?0xff646249:x<-10?0xff814732:0xffa15839,
                                  .92f-.041f*u-.009f*abs((int)z-13));
        }
        break;
    }
    case VD_CLOTH: {
        int b=100-y+a*a/320;
        if (a<41 && b==0) return dark;
        if (a<27 && a>3 && b>=-2 && b< (x>0?32:22)+x%3) {
            if (b<2 && (a==6 || a==24)) return cut;
            return wood_scale(b==17 || b==19 ? 0xff774d41 : x>0?0xffc7b497:0xff746d65,
                              .82f+.15f*sinf(.72f*x-b*.042f));
        }
        break;
    }
    case VD_TIMBER: case VD_BRACE: {
        bool brace=kind==VD_BRACE;
        int bx=brace?a-y/3+9:x+19-y/4;
        if (brace && a<35 && y>95 && y<103) return dark;
        if (y<(brace?36:2) || y>(brace?95:69)) break;
        if (brace && abs(bx)<4) return y%24==18 ? iron:oak;
        if (!brace && bx>-12 && bx<17 && y<67-(bx+12)/10*7)
            return (bx+12)%10==0 ? dark:(bx+12)%10==1 ? cut:oak;
        break;
    }
    case VD_IVY:
        for (int i=0;i<5;++i) {
            int u=y-15-i*7;
            if (u<0 || y>118) continue;
            int dx=x+21-i*10+(int)(3*sinf(u*.15f)+2*sinf(u*.31f));
            if (!dx || (u%13<6 && abs(dx-u%13+3)<2)) return dark;
            if (abs(dx-(u%9<3?2:-2))<=2 && u%7<3) return u%23<10?0xff53502b:0xff786538;
        }
        break;
    case VD_STRAW:
        if (y<3 || y>47) break;
        if (a<7+abs(y-28)/2 && y+sky_hash(x,9)%11<49)
            return abs(y-28)<3 ? dark:sky_hash(x+y/7,4)%3 ? 0xff9f7544:0xff604632;
        break;
    case VD_CRATES: {
        int b=y-3, u=abs(x+(b<29?9:-6));
        if (b>=0 && b<56 && u<17) {
            b%=29;
            if (b<3 || b>=25 || u>13) return b==27 ? cut:dark;
            return abs(b-14-(x+(y<32?9:-6))*3/4)<2 ? cut:u%6==0 ? dark:oak;
        }
        break;
    }
    }
    return 0;
}

/* Render only. Move the two windows with another suitable front bay.
   Close six pinched plaster returns and two timber returns. No transfer,
   item, sign, door panel, interactive wall or upper texture is remapped. */
static const struct { uint8_t x,y,from,to; } house_returns[]={
    {14,77,8,1},{12,77,1,8}, {71,71,10,1},{71,70,1,10},
    {59,73,8,1},{92,47,8,1},{105,66,8,1},
    {23,92,9,1},{28,102,9,1},{45,100,9,1},
    {82,23,17,12},{86,37,17,12}
};

enum PropertyFinish { VD_COMMON, VD_PATCHED, VD_KEPT, VD_WORN, VD_CIVIC, VD_INN };
static void village_properties(WoodlandCache *c);

/* Build a small atlas once per village surface cache. The existing hit,
   depth, exposure and fog still belong to the wall behind the relief. */
static void bake_domestic(WoodlandCache *c,const App *a) {
    SDL_assert(a->map.width==128 && a->map.height==128);
    village_properties(c);
    for (unsigned i=0;i<SDL_arraysize(house_returns);++i) {
        int x=house_returns[i].x,y=house_returns[i].y;
        if (material(a,x,y)==house_returns[i].from && !(a->map.cells[y*a->map.width+x]&0x1880))
            c->facade[y][x]=house_returns[i].to;
    }
    SDL_assert(VD_END-1==SDL_arraysize(c->stock));
    for (unsigned i=0;i<SDL_arraysize(village_stock);++i)
        c->anchor[village_stock[i].y][village_stock[i].x]=i+1;
    for (int k=1;k<VD_END;++k)
        for (int y=0;y<128;++y) for (int x=-48;x<48;++x) {
            uint32_t v=domestic_sample(k,x,y);
            if (v) v=wood_scale(v,.83f+.0013f*sky_hash(x,y/3));
            else if (domestic_sample(k,x-2,y+2)) v=0x70;
            else if (y<4 && abs(x)<32 && domestic_sample(k,x,5)) v=0x96;
            c->stock[k-1][y][x+48]=v;
        }
}

static uint32_t street_relief(const Environment *env,const RayHit *hit,
                              int tx,double z,unsigned shade,uint32_t color) {
    unsigned i=env->woodland->anchor[hit->y][hit->x];
    if (!i || (env->detail==1 && i>VD_FEW)) return color;
    unsigned k=village_stock[i-1].kind;
    double u=hit->texture_u*64;
    if ((int)u!=tx) u=64-u;
    int x=(int)(u*1.5), y=(int)(z*(128/WALL_HEIGHT));
    if (k==VD_CLOTH && y<100)
        x-=(int)(env->cloth[i%3]*fminf(1,(100-y)/30.f)+.5f);
    if ((unsigned)x>=96 || (unsigned)y>=128) return color;
    uint32_t sample=env->woodland->stock[k-1][y][x];
    if (!sample) return color;
    if (sample<256) return sky_mix(color,0xff1c1411,sample);
    return wood_scale(sample,fmaxf(.23f,1.08f-.058f*shade));
}

/* Local surfaces in existing wall coordinates. A small indexed
   design is cut once on the render thread before dispatching rows. */
enum DuchyTile {
    DU_BRICK, DU_DIAMOND, DU_PIER, DU_WINDOW, DU_BLIND, DU_BASE, DU_WARRIOR,
    DU_HALL, DU_LEFT, DU_RIGHT, DU_SENTRY, DU_RUIN, DU_RIDER, DU_GATE, DU_N
};
static uint32_t duchy_tile[DU_N][128][64];

static uint32_t duchy_course(int x,int y,bool dark) {
    int row=y/6,col=x+8*(row&1);
    int dy=y%6,dx=col%16;
    unsigned grain=sky_hash(col/16,row);
    const uint32_t clay[]={0xffa64c38,0xff954532,0xffaf553d,0xff873f32,
                           0xff9d4837,0xff8a4538,0xffa75644,0xffb35d41};
    if (!dx || !dy) return dark?0xff483738:0xff6d4940;
    uint32_t c=dark ? 0xff573337 : clay[grain&7];
    if (sky_hash(x,y)<10) return wood_scale(c,.72f);
    return dy==1 ? wood_scale(c,1.14f) : dy==5 ? wood_scale(c,.80f) : c;
}

typedef struct { uint8_t p[100][100]; } DuchyCut;
static void duchy_polygon(DuchyCut *cut,int ink,const int *pts,int n) {
    int low=99,high=0;
    for(int i=1;i<n;i+=2) { low=SDL_min(low,pts[i]); high=SDL_max(high,pts[i]); }
    for(int y=low;y<high;y++) {
        int edges[32],count=0;
        for(int i=0,j=n-2;i<n;j=i,i+=2) {
            int v=pts[i+1],w=pts[j+1];
            if((v>y)==(w>y)) continue;
            int x=pts[i]+(pts[j]-pts[i])*(y-v)/(w-v),k=count++;
            while(k>0 && edges[k-1]>x) {edges[k]=edges[k-1];k--;}
            edges[k]=x;
        }
        for(int k=0;k+1<count;k+=2)
            for(int x=edges[k];x<=edges[k+1];x++)cut->p[y][x]=ink;
    }
}
#define DU_CUT(i,...) do { const int pts[]={__VA_ARGS__}; duchy_polygon(cut,i,pts,(int)SDL_arraysize(pts)); } while(0)
enum { D_VOID,D_LEAD,D_WINE,D_RED,D_FIRE,D_AMBER,D_GOLD,D_PALE,D_MID,D_BLUE,D_INK,D_GREY,D_SILVER,D_LINEN };
static const uint32_t duchy_glass[]={
    0,0xff211d28,0xff602735,0xff98323c,0xffca5038,0xffbb7435,0xffdead4b,
    0xfff0d788,0xff426685,0xff29507b,0xff252e49,0xff667588,0xffb4bec0,0xffe6e3d2
};
static void duchy_guard(DuchyCut *cut) {
    /* Cloak, greaves, boots, red surcoat, lamellar skirt. */
    DU_CUT(D_WINE,24,30,39,30,47,89,13,89);
    DU_CUT(D_RED,21,36,26,54,18,85,15,85);
    DU_CUT(D_FIRE,22,32,28,30,40,36,41,58,27,54);
    DU_CUT(D_INK,23,53,38,53,42,88,31,86,30,65,27,87,16,87);
    DU_CUT(D_SILVER,21,62,28,61,24,82,19,83);
    DU_CUT(D_GREY,31,62,37,62,39,83,34,81);
    DU_CUT(D_LINEN,22,65,24,64,21,80,20,81);
    DU_CUT(D_MID,25,61,28,62,25,80,23,81);
    DU_CUT(D_LINEN,33,66,34,67,36,80,35,80);
    DU_CUT(D_GREY,20,82,25,82,25,86,14,86);
    DU_CUT(D_SILVER,34,83,38,82,44,86,34,86);
    DU_CUT(D_INK,23,45,36,46,40,61,29,64,18,60);
    DU_CUT(D_MID,24,48,34,48,37,60,29,61,20,59);
    for(int y=50;y<60;y+=3)for(int x=24;x<34;x+=3)cut->p[y][x]=D_SILVER;
    DU_CUT(D_GREY,22,27,32,24,40,30,35,47,24,47,19,33);
    DU_CUT(D_SILVER,21,29,30,28,25,44,21,38);
    DU_CUT(D_LINEN,21,30,27,28,23,33,22,35);
    DU_CUT(D_GOLD,23,44,36,45,36,48,23,47);
    DU_CUT(D_INK,29,28,35,30,30,61,26,60);
    DU_CUT(D_RED,30,29,34,31,30,59,27,58);
    /* Sallet, aventail and visor. */
    DU_CUT(D_INK,24,16,32,10,37,18,36,24,39,28,30,32,21,26);
    DU_CUT(D_SILVER,23,19,25,15,31,11,35,15,36,20);
    DU_CUT(D_LINEN,23,18,31,12,27,18);
    DU_CUT(D_GREY,32,14,35,16,36,20,33,19);
    DU_CUT(D_GOLD,22,19,36,18,36,20,22,21);
    DU_CUT(D_GREY,23,23,33,22,30,29,25,27);
    DU_CUT(D_LINEN,25,22,27,21,26,26,24,26);
    /* Sword pointing up, knuckles across grip. */
    DU_CUT(D_INK,9,38,13,11,16,18,14,40);
    DU_CUT(D_LINEN,11,38,13,14,14,17,12,39);
    DU_CUT(D_GREY,12,38,15,17,14,39);
    DU_CUT(D_GOLD,6,36,17,38,19,41,6,39);
    DU_CUT(D_AMBER,10,38,13,39,12,52,9,52);
    DU_CUT(D_PALE,9,49,12,49,12,52,9,52);
    DU_CUT(D_INK,20,30,24,37,17,49,8,45,9,40,15,41);
    DU_CUT(D_SILVER,20,31,23,36,18,45,15,42);
    DU_CUT(D_LINEN,10,40,14,41,14,45,9,44);
    DU_CUT(D_GREY,14,42,21,46,18,48,13,45);
    /* Shield with double cross. */
    DU_CUT(D_LEAD,32,36,43,33,53,36,52,54,44,66,33,57);
    DU_CUT(D_GOLD,33,37,43,34,52,37,51,54,44,64,34,56);
    DU_CUT(D_BLUE,35,39,43,36,50,38,49,53,44,61,36,55);
    DU_CUT(D_INK,44,36,50,39,49,53,44,60);
    DU_CUT(D_PALE,42,39,44,39,45,57,43,57);
    DU_CUT(D_GOLD,38,42,48,42,48,44,38,44);
    DU_CUT(D_GOLD,38,48,48,48,48,50,38,50);
}
static void duchy_mount(DuchyCut *cut) {
    /* Raised sword, vermilion mantle, blue tack and pale horse. */
    DU_CUT(D_WINE,46,28,61,23,83,31,71,32,84,38,57,39);
    DU_CUT(D_FIRE,50,25,62,25,77,30,67,30,74,35,55,33);
    DU_CUT(D_SILVER,67,46,76,45,84,49,88,62,95,57,91,67,83,68,77,53,70,53);
    DU_CUT(D_LINEN,70,48,77,47,82,50,86,62,82,58,77,51,72,52);
    DU_CUT(D_GREY,58,56,71,59,69,67,60,75,64,86,59,87,54,74);
    DU_CUT(D_GREY,38,57,22,60,10,73,6,69,20,52,32,50);
    DU_CUT(D_SILVER,24,42,38,48,55,46,67,43,77,49,76,61,87,74,78,87,72,87,80,75,62,65,48,67,34,63,29,59,13,50,6,58,3,56,9,44,23,49);
    DU_CUT(D_LINEN,20,49,28,39,33,44,44,51,62,48,71,46,75,53,64,55,58,61,35,57,27,54,29,58,12,49,5,55,10,46);
    DU_CUT(D_GREY,62,59,67,54,70,62,81,73,75,70);
    DU_CUT(D_INK,4,54,8,56,5,61,1,59);
    DU_CUT(D_INK,6,69,11,71,7,76,2,73);
    DU_CUT(D_INK,58,85,63,84,64,90,54,90);
    DU_CUT(D_INK,73,84,79,85,76,90,68,90);
    DU_CUT(D_GOLD,73,81,80,83,79,85,73,83);
    /* Forelock, muzzle, reins. */
    DU_CUT(D_GREY,21,29,29,26,40,31,32,32,42,38,34,38,41,44,32,43,34,50,23,48);
    DU_CUT(D_SILVER,14,29,14,21,20,27,25,22,25,27,29,30,31,44,37,50,27,56,23,52,21,39,9,46,4,43);
    DU_CUT(D_LINEN,16,29,16,25,19,29,23,26,29,31,24,33,29,42,30,46,26,50,22,36,7,43);
    DU_CUT(D_INK,14,33,19,31,17,34,14,35);
    DU_CUT(D_INK,5,41,9,40,10,44,6,45);
    DU_CUT(D_BLUE,11,34,14,33,17,40,14,42);
    DU_CUT(D_AMBER,14,39,18,40,33,43,46,36,35,45,14,42);
    DU_CUT(D_BLUE,34,45,41,48,64,43,61,58,49,65,39,59);
    DU_CUT(D_GOLD,38,46,41,47,42,57,49,62,59,55,60,49,63,47,61,57,49,65,39,59);
    /* Armoured rider. */
    DU_CUT(D_INK,41,23,52,21,58,29,56,42,61,47,48,47,43,55,46,65,37,68,40,61,38,52,45,43);
    DU_CUT(D_GREY,43,25,55,24,55,43,46,45);
    DU_CUT(D_LINEN,43,25,50,25,47,40,44,39);
    DU_CUT(D_SILVER,50,44,56,45,44,54,46,61,42,62,40,52);
    DU_CUT(D_INK,41,61,46,60,46,65,35,66);
    DU_CUT(D_GOLD,45,39,55,39,55,42,45,42);
    DU_CUT(D_GREY,42,13,49,9,54,15,53,24,44,26,40,21);
    DU_CUT(D_LINEN,40,16,47,10,51,12,47,16);
    DU_CUT(D_INK,39,16,51,15,48,18,39,19);
    DU_CUT(D_SILVER,41,20,47,19,46,24,42,23);
    DU_CUT(D_SILVER,43,26,38,32,31,24,26,14,29,13,35,21,43,22);
    DU_CUT(D_LINEN,44,23,40,26,34,23,29,14,31,14,37,21);
    DU_CUT(D_LINEN,27,12,81,2,73,7,30,15);
    DU_CUT(D_GOLD,29,8,32,8,34,19,31,19);
    DU_CUT(D_AMBER,21,13,28,12,28,15,20,17);
    DU_CUT(D_GOLD,50,24,60,22,68,24,66,38,59,44,51,39);
    DU_CUT(D_BLUE,52,26,60,24,66,26,64,37,59,42,53,38);
    DU_CUT(D_PALE,58,26,60,26,60,39,58,39);
    DU_CUT(D_GOLD,55,28,63,28,63,30,55,30);
    DU_CUT(D_GOLD,55,33,63,33,63,35,55,35);
}
#undef DU_CUT

static uint32_t duchy_figure(const DuchyCut *cut,int x,int y,bool horse) {
    unsigned i=cut->p[y][x];
    if(!i && x && x<99 && y && y<99 &&
       (cut->p[y-1][x]||cut->p[y+1][x]||cut->p[y][x-1]||cut->p[y][x+1])) i=D_LEAD;
    if(!i) {
        int u=(x+y+4)%12,v=(x-y+112)%12;
        i=horse ? (sky_hash(x/4,y/5)<96?D_WINE:D_RED) :
            (!u||!v ? D_LEAD : (y<19 || (x+y)/12%4==0)?D_RED : D_BLUE);
        if(!horse && !u && !v)i=D_GOLD;
    }
    return duchy_glass[i];
}
static uint32_t duchy_age(uint32_t c,int x,int y,int k) {
    unsigned h=sky_hash(x/5+k,y/6), chip=sky_hash(x/2,y/2+k);
    if(h+chip/4<(unsigned)(49+abs(x-32)+k))return 0;
    if((x+3*y/14+k)%39==0 && h<167)return 0;
    int l=((c>>16&255)+2*(c>>8&255)+(c&255))/4;
    return wood_scale(sky_mix(c,0xff000000u+l*0x010101u,115),.56f+.00175f*chip);
}

static void duchy_prepare(void) {
    static bool ready;
    if(ready)return;
    DuchyCut guard={0},horse={0};
    duchy_guard(&guard); duchy_mount(&horse);
    for(int y=0;y<128;y++) for(int x=0;x<64;x++) {
        int u=abs(2*x-63)/2;
        unsigned n=sky_hash(x,y);
        uint32_t brick=duchy_course(x,y,false);
        int row=y/6,col=(x+8*(row&1))/16;
        int center=16*col+8-8*(row&1);
        bool cross=abs(abs(center-32)-8*abs(4-(row+1)%8))==0;
        uint32_t band=duchy_course(x,y,cross);
        if(y<5 || (y>=91 && y<95))band=y==1||y==91?0xffbe9170:0xff5a362d;
        duchy_tile[DU_BRICK][y][x]=brick;
        duchy_tile[DU_DIAMOND][y][x]=band;
        uint32_t stone=(y%12<1 || (x+16*((y/12)&1))%32==0) ? 0xff383135 :
            wood_scale(0xff867468,.82f+.001f*sky_hash(x/4,y/3)+.0004f*n);
        duchy_tile[DU_BASE][y][x]=y<99 ? band : y==99?0xffb29474 : y<104?0xff473230:stone;
        int w=y<20?12:y<77?17:21;
        uint32_t pier=u>w+3?brick:u>w ? 0xff502c27:
            (y==20||y==77||y>=99) ? stone : wood_scale(brick,x<32-w/2?.65f:1.12f);
        duchy_tile[DU_PIER][y][x]=pier;
        int point=SDL_max(0,42-y);
        int arch=u+(point*point/56)+point/3;
        uint32_t border=arch>28?band:arch>25?0xff652f27:arch>22?0xffce8061:
                        arch>20?0xff4a2926:arch>18?0xff996245:0xff2e2429;
        /* Diamond leadwork, a brass boss and cool, uneven reflections
           above the warm lower panes. Cut every pane in wall space. */
        uint32_t light=border;
        if (arch<=15) {
            int left=(x*2+y+4)%20, right=(x*2+128-y)%20;
            int pane=sky_hash((2*x+y+4)/20,(2*x+128-y)/20);
            light=sky_mix(0xffb7793e,0xff49627c,(unsigned)SDL_clamp(340-4*y,0,255));
            light=wood_scale(light,.76f+pane*.0019f);
            if ((x+y/3)%26<4) light=sky_mix(light,0xffdbe5e4,71);
            if (left<2 || right<2 || u<1 || y==53) light=0xff241f29;
            if (left<2 && right<2) light=0xffba904f;
            if (abs(y-53)+u<4) light=u+abs(y-53)<2 ? 0xfff8d180:0xff704a2b;
        }
        if(y>83)light=y<=88 && u<24 ? (y==84 ? 0xffbc9572:0xff59403a) : band;
        duchy_tile[DU_WINDOW][y][x]=light;
        duchy_tile[DU_BLIND][y][x]=y>83 ? band : arch>16 ? border :
            wood_scale(0xffc7aa86,.73f+.0008f*n);
        int apex=u+(SDL_max(0,31-y)*SDL_max(0,31-y))/39+SDL_max(0,31-y)/3;
        uint32_t hall=y<6||y>115?0xff43302a:u>=28?stone:brick;
        if(y>7 && y<114 && apex<26)hall=apex>23 ? 0xff74433a :
            (y<92 && sky_hash(x/5,y/5)>17 ? wood_scale(0xffb29a79,.80f+.0007f*n) : brick);
        duchy_tile[DU_HALL][y][x]=hall;
        uint32_t glass=hall;
        uint32_t gate=brick;
        int pointed=u+(SDL_max(0,51-y)*SDL_max(0,51-y))/96+SDL_max(0,51-y)/6;
        if(pointed<34)gate=pointed>=31?0xff542625:pointed>=28?0xffbf7150:
            pointed>=26?0xff382021:pointed>=23?0xff91412e:
            pointed>=21?0xff2a1b22:wood_scale(0xff9f7150,.85f+.0008f*n);
        if(y>=35 && y<78) {
            int edge=u+SDL_max(0,y-57)*3/4;
            if(edge<=15)gate=edge>=13||y<38 ? 0xffc59552 : 0xff324460;
            if((y>=42&&y<=65&&u<=1)||(u<=8&&(abs(y-47)<=1||abs(y-54)<=1)))
                gate=0xffd6a960;
        }
        if(y>82)gate=y>90 ? 0xff342422 : y>85 ? 0xff623626 : 0xffbd9269;
        duchy_tile[DU_GATE][y][x]=gate;
        if(y>=7&&y<=110&&apex<=26){
            glass=apex>=24?0xff36252b:apex>=22||y>=107?0xffc28c43:
                  y==106?0xff302127:duchy_figure(&guard,((x-6)*5)/4,y-7,false);
            if(y==34||y==69||y==96)glass=sky_mix(glass,0xff14111d,104);
        }
        duchy_tile[DU_WARRIOR][y][x]=glass;
        duchy_tile[DU_SENTRY][y][x]=duchy_age(glass,x,y,2);
        duchy_tile[DU_RUIN][y][x]=duchy_age(glass,63-x,y,24);
        for(int k=0;k<2;k++){
            int t=x+64*k;
            uint32_t c=brick;
            int edge=SDL_max(abs(t-64),abs(y-64));
            if(edge<60)c=edge>56?0xff483235:edge>54?0xffd5a855:
                edge>49?((t+y)%7<4?0xff814e30:0xffb28243):
                duchy_figure(&horse,t-14,y-14,true);
            if(edge<=56){
                unsigned grit=sky_hash(t/3,y/3);
                c=grit<7 ? 0xff775445 : wood_scale(c,
                    (x%3==0 || y%3==0?.86f:1.f)*(.92f+.0005f*grit));
            }
            duchy_tile[DU_LEFT+k][y][x]=c;
        }
        uint32_t rider=y>=15 && y<107 ? duchy_figure(&horse,x*96/64,y-15,true):stone;
        duchy_tile[DU_RIDER][y][x]=duchy_age(rider,x,y,9);
    }
    ready=true;
}

/* Return zero for unassigned panels and lost sections of the mosaics. */
static uint32_t duchy_wall(const Environment *e,const RayHit *h,int x,int y,
                           bool high,unsigned shade,unsigned source) {
    int i=h->x,j=h->y,t=-1;
    int axis=h->side?i:j;
    const App *a=e->app;
    if(h->door>=0 || h->variant || (unsigned)x>=64 || (unsigned)y>=128)return 0;
    if(a->level==11) {
        if(i<22||i>54||j<10||j>28||!e->woodland)return 0;
        /* The transfer panel and its handles remain entirely native. Only
           the opaque upper-storey infill above each gate is heraldic. */
        if(high && source==263 && ((i==22&&j==22)||(i==34&&j==28)))
            return sky_mix(duchy_tile[DU_GATE][y][x],0xff141119,shade*16);
        if(source<48||source>59)return 0;
        if(e->woodland->property[j][i]!=VD_CIVIC)return 0;
        bool flank=(!h->side && i==22 && abs(j-22)==1) ||
            (h->side && j==28 && abs(i-34)==1);
        bool window=h->material==8||h->material==10;
        if(flank || (!high && axis%6==0 && !window))t=DU_PIER;
        else if(window)t=DU_WINDOW;
        else if(high)t=axis%3==0 ? DU_BLIND:DU_DIAMOND;
        else t=DU_BASE;
    } else if(a->level==21 && !high) {
        if(!h->side&&i==1&&j==9&&source==227)t=DU_WARRIOR;
        else if(h->side&&j==6&&i>=15&&i<=16&&source==226)t=DU_LEFT+16-i;
        else if((source==225||source==226) && i<=18 && j>=6 && j<=16) {
            int along=h->side?i:j;
            if(along%4==0 || (j<9 && j!=6 && !h->side))return 0;
            t=along%4==2 ? DU_PIER : DU_HALL;
        } else return 0;
    } else if(a->level==7 && !high) {
        if(i==13 && !h->side && j>=14&&j<=17)t=j==15?DU_SENTRY:j==16?DU_RUIN:DU_PIER;
        else if(h->side && j==25 && i==11)t=DU_RIDER;
        else return 0;
    } else return 0;
    if(a->map.cells[j*a->map.width+i]&0x1880)return 0;
    uint32_t c=duchy_tile[t][y][x];
    if(!c)return 0;
    if (a->level==11) {
        /* Continuous dressed plinth below the brick and window bays.
           The projecting cap and the glazing catch the rain first. */
        if (!high && y>=94) {
            int row=(y-98)/10, edge=(x+16*(row&1))%32;
            int lip=(y-98)%10;
            c=y==94 ? 0xffe1c59a : y<98 ? 0xff5d4640 :
              !edge || !lip ? 0xff433c3d :
              wood_scale(0xffa19989,.75f+.001f*sky_hash((x+16*(row&1))/32+axis*4,row)
                         +.0004f*sky_hash(x,y)+(lip==1?.18f:lip==9?-.14f:0));
            if (e->paving_wet>0) c=y==94 ? sky_mix(c,0xffdbe5ec,(unsigned)(90*e->paving_wet)) :
                wood_scale(c,1-e->paving_wet*(y>118?.32f:.16f));
        } else if (t==DU_WINDOW && e->paving_wet>0 && y>=35 && y<83 &&
                   x>=17 && x<=46 && sky_hash(x,axis)<52 && (c&255)>48) {
            c=sky_mix(c,0xffb6d2e3,(unsigned)(e->paving_wet*(18+sky_hash(x,y/9)/5)));
        }
    }
    unsigned dim=shade*16;
    if(a->level==7 && t==DU_PIER)dim+=83;
    if(t==DU_WARRIOR)dim+=SDL_min(86u,daylight_at(&a->game,a->campaign.hour)*9);
    return sky_mix(c,0xff141119,dim);
}

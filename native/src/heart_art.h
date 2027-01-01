/* The Heart of Darkness. Private plates are decoded locally, never embedded.
   Art coordinates use square display pixels in the 320 x 153.6 picture.
   Sampling and the final VGA palette pass operate on all 256 scanlines. */
enum { HEART_FRAMES=104, HEART_STEP=3, HEART_CUT=76, HEART_TOP=51 };
typedef uint32_t HeartInk;
typedef struct {
    HeartInk canvas[320*256],hall[CINE_PIXELS], blink[CINE_PIXELS], hurt[CINE_PIXELS], fury[CINE_PIXELS];
    HeartInk hills[CINE_PIXELS], coat[128*128], frame[CINE_PIXELS], lut[32768];
    uint8_t weave[144*200];
    float relief[256*320];
    unsigned char material[256*320];
} HeartFilm;

static int heart_bound(int a,int hi) { return a<0?0:a>hi?hi:a; }
static double heart_sat(double v) { return v<0?0:v>1?1:v; }
static double heart_ease(double a,double b,double v) {
    v=heart_sat((v-a)/(b-a)); return v*v*(3-2*v);
}
static unsigned heart_hash(int x,int y) {
    unsigned v=(unsigned)x*2971215073u+(unsigned)y*1831565813u;
    v=(v^(v>>16))*2246822519u;
    return v^(v>>13);
}
static int heart_grain(int x,int y) { return (int)(heart_hash(x,y)&15)-8; }
static HeartInk heart_rgb(int r,int g,int b) {
    return 0xff000000u|(heart_bound(r,255)<<16)|(heart_bound(g,255)<<8)|heart_bound(b,255);
}
static int heart_luma(HeartInk c) { return (3*((c>>16)&255)+5*((c>>8)&255)+2*(c&255))/10; }
static HeartInk heart_shade(HeartInk c,double v) {
    return heart_rgb((c>>16&255)*v,(c>>8&255)*v,(c&255)*v);
}
static HeartInk heart_mix(HeartInk a,HeartInk b,double t) {
    double u=1-t;
    return heart_rgb((a>>16&255)*u+(b>>16&255)*t,(a>>8&255)*u+(b>>8&255)*t,(a&255)*u+(b&255)*t);
}
static int heart_index(HeartInk c) { return (c>>9&31744)|(c>>6&992)|(c>>3&31); }
static HeartInk heart_dac(HeartInk c) {
    return heart_rgb((((c>>16)&255)*63+127)/255*255/63,(((c>>8)&255)*63+127)/255*255/63,
                     ((c&255)*63+127)/255*255/63);
}
static void heart_palette(HeartFilm *film) {
    /* Preserve the most frequent source pigments and reserve ramps for
       the night exterior, brocade, silver, gold, fingers and the blood. */
    static const HeartInk extra[]={
        0x000000,0x040408,0x080810,0x0c0c18,0x101020,0x14182c,0x1c2038,0x242c44,
        0x2c3850,0x34445c,0x445470,0x586884,0x6c80a0,0x8094b0,0xa0b0c8,0xc0cce0,0xdce0ec,0xf4f0e0,
        0x080408,0x100c10,0x181418,0x201c24,0x282430,0x302c3c,0x38344c,0x444058,0x544c64,0x605870,
        0x746c80,0x807890,0x948ca0,0xb0a0a8,0xc4b0b0,0xe8c8bc,0xf8e8d0,
        0x180810,0x240c18,0x300c18,0x441020,0x581424,0x70182c,0x8c1c30,0x9c2030,0xc02834,0xe44848,
        0x1c0008,0x38000c,0x540010,0x700010,0x900014,0xb40818,0xc81824,0xf89074,
        0x201018,0x301420,0x401c28,0x50202c,0x642830,0x783034,0x903838,0xa44438,0xc05838,
        0xdc703c,0xf08c50,0xf8ac60,0xfcd090,0x2c1408,0x482008,0x6c340c,0xa45410,0xd88820,
        0xfcac28,0xfce480,0x281c24,0x403038,0x503c40,0x604848,0x785454,0x906060,0xac7868,
        0xcc9478,0xf0b080,0xfcd098,0x14202c,0x182838,0x203448,0x304c64,0x507090
    };
    HeartInk colors[256]; int n=0;
    for (unsigned j=0;j<SDL_arraysize(extra);++j) colors[n++]=heart_dac(extra[j]);
    unsigned count[256]={0};
    HeartInk pigment[256]; int used=0;
    for (int y=51;y<=306;y++) for (int x=94;x<=227;x++) {
        HeartInk c=film->hurt[y*320+x];
        int i=0;
        while (i<used && pigment[i]!=c) ++i;
        if (i==used && used<256) pigment[used++]=c;
        if (i<256) count[i]++;
    }
    while (n<256) {
        int best=0;
        for (int j=1;j<used;j++) if (count[j]>count[best]) best=j;
        if (!count[best]) break;
        colors[n++]=pigment[best]; count[best]=0;
    }
    for (int i=0;i<32768;i++) {
        int min=INT_MAX;
        for (int j=0;j<n;j++) {
            HeartInk c=colors[j];
            int r=(i>>10)*8+3-(int)(c>>16&255),g=(i>>5&31)*8+3-(int)(c>>8&255),b=(i&31)*8+3-(int)(c&255);
            int err=r*r*2+g*g*3+b*b*2;
            if (err<min) { min=err;film->lut[i]=c; }
        }
    }
    film->lut[0]=0xff000000;
}
static bool heart_plates(const GameData *game,unsigned id,const unsigned *at,HeartInk **dst,unsigned n) {
    Cinematic c;
    if (!cinematic_open(&c,game,id)) return false;
    CineFrame f;
    while (n && cinematic_next(&c,&f)==CINE_FRAME) {
        if (c.next!=*at+1) continue;
        for (int i=0;i<CINE_PIXELS;i++) (*dst)[i]=cinematic_rgb(c.palette+3*c.pixels[i]);
        ++dst; ++at; --n;
    }
    cinematic_close(&c);
    return !n;
}
static bool heart_decode(HeartFilm *film,GameData *game) {
    unsigned shots[]={65,90,101,445},valley[]={10};
    HeartInk *face[]={film->hall,film->blink,film->hurt,film->fury},*land[]={film->hills};
    if (!heart_plates(game,7,shots,face,4) || !heart_plates(game,9,valley,land,1)) return false;
    /* RES3 upper drawing, front view of creature 8. */
    const GdSprite *s=gd_sprite(game,298);
    if (!s || !s->texels) return false;
    for (int y=0;y<128;y++) for (int x=0;x<128;x++) {
        unsigned u=x+s->anchor_x-64;
        unsigned k=u<s->width ? s->texels[y*s->width+u]:0;
        film->coat[y*128+x]=k ? game->palettes[0][k&255]:0;
    }
    /* RES9 blouse. Retain the sprite weave alone if the portrait is unavailable. */
    const uint8_t *script;
    size_t size;
    uint8_t *pixels=NULL;
    if (gd_dialogue_script(game,28,&script,&size) && gd_dialogue_image(game,332,144,200,&pixels)) {
        for (size_t i=0;i<sizeof film->weave;i++)
            film->weave[i]=(uint8_t)heart_luma(game->palettes[0][pixels[i]]);
        free(pixels);
    } else memset(film->weave,106,sizeof film->weave);
    heart_palette(film);
    return true;
}

static double heart_noise(double x,double y) {
    int i=(int)floor(x),j=(int)floor(y);
    double a=heart_ease(0,1,x-i),b=heart_ease(0,1,y-j);
    return ((1-a)*heart_grain(i,j)+a*heart_grain(i+1,j))*(1-b)+
           ((1-a)*heart_grain(i,j+1)+a*heart_grain(i+1,j+1))*b;
}
static HeartInk heart_sky(HeartFilm *f,int x,double y,int t) {
    double u=x-79,v=y-54, r=sqrt(u*u+v*v);
    double cloud=heart_noise((x+t*.29)/24.,y/4.)*.52+heart_noise((x+t*.17)/10.,y/2.)*.26;
    double haze=heart_sat((38-r)*.032);
    double tone=22+y*.34+cloud*3+52*haze*haze+heart_grain(x,y*2)*.45;
    HeartInk color=heart_rgb(tone*.74,tone*.94,tone+30);
    if (r<13.2) {
        double dust=heart_noise(x*.23,y*.26)+heart_noise(x*.71,y*.8)*.55;
        int w=213+3*dust+u*.9+v*.45-8*fmax(0,cloud);
        color=heart_rgb(w-9,w,w+12);
    }
    if (y>57) {
        int sy=51+heart_bound((y-57)*1.44,122);
        int n=heart_luma(f->hills[sy*320+(x+13)%320]);
        double k=heart_ease(57,78,y);
        double fog=heart_noise((x+t*.19)/26,y*.18);
        double b=n*.86+8*fog*.24+12*heart_ease(89,133,y);
        color=heart_mix(color,heart_rgb(b*.6,b*.93,b+17),k);
    }
    return color;
}
static HeartInk heart_chamber(HeartFilm *f,int x,int row,int t) {
    double y=row*.6,d=fabs(x-57.),g=heart_grain(x,row);
    /* Two recessed lancets, the dividing shaft, voussoirs and sill. */
    double edge=45-d;
    double arch=y-(-15+.63*d+.011*d*d);
    double cut=fmin(fmin(edge,arch*.78),128-y);
    double inner=fabs(d-22.5);
    double cusp=y-(10+.60*inner+.032*inner*inner);
    if (cut>0 && (hypot(d,y-8)<8 || (d>2 && cusp>0))) return heart_sky(f,x,y,t);
    if (cut>0 && d>=2 && cusp<0 && (hypot(d-26,y-11)<5)) return heart_sky(f,x,y,t);
    int sx=247+(x*2/3)%68,sy=55+row*2/3%72;
    double a=heart_luma(f->hall[sy*320+sx]);
    double light=10+a*.65+g*.43+heart_noise(x/6.,y/5.)*.9;
    if (cut>-15) {
        double m=-cut;
        if (cut>0) m=fmin(2-d,-cusp);
        double k=m<0?0:m<1?51:m<2?27:m<5?2:m<6?38:m<10?18:m<11?6:m<13?10:0;
        if (cut>0) {
            k=d<2 ? (d>1?40:4) : (cusp>-1.2?31:2);
            if (fabs(hypot(d,y-8)-9)<1.1) k=43;
            if (fabs(hypot(d-26,y-11)-6)<1) k=23;
        }
        light=light*.66+k*(x<57?.76:1.04);
        if (y>128) light+=y<130?31:y>134?-11:1;
        if (cut<=0 && y<128 && (int)(y+d*.12)%19==0) light*=.45;
    } else if (x>115) {
        int u=226+(x-116)%91;
        double stone=heart_luma(f->hurt[(51+row%166)*320+u]);
        light=stone*.49+g*.25;
    }
    if (y>135) light*=.63;
    return heart_rgb(light*.77,light*.87,light+7);
}
/* The head dips independently of the collar. The eyelids are from the
   original blink. Only the eye band changes, never the speaking mouth. */
static HeartInk heart_blood(HeartInk ink,int x,int y,int t) {
    if (t<50 || y<187 || x<127 || x>155) return ink;
    static const int end[]={189,189,190,190,190,191,191,192,192,193,193,
        194,195,196,197,198,200,202,205,208,211,213,215,217,220,224,229,234,240,245,
        249,252,255,257,259,260,261};
    int j=heart_bound(t-50,(int)SDL_arraysize(end)-1),tip=end[j];
    if (y>tip+6) return ink;
    /* Runnel bends around the cheek bone. Its head remains suspended. */
    double u=heart_bound(y-189,76);
    double center=144-9*sin(u*.032)+.038*u+.5*sin(u*.23);
    double dx=x-center;
    double width=(t<HEART_CUT?1.64:1.28)+.32*sin(u*.43)+.4*cos(u*.14)+.46*(u<7);
    if (y<=tip && fabs(dx)<width+.68) {
        ink=fabs(dx)>width?heart_shade(ink,.55):dx<-.23?0xff900014:0xff48000c;
        if (dx<-.55 && y%9<3) ink=0xffac0818;
    }
    double v=(y-tip)/1.64,scale=.64+.36*heart_ease(50,60,t);
    double speed=j>0?(tip-end[j-1])/6.:0;
    double r=hypot(dx/((3.28-.46*speed)*scale),v/((v<0?4.5+speed:3.1)*scale));
    if (r<1.17) {
        ink=r>1?heart_shade(ink,.47):dx>.85 || v>1.8?0xff340008:dx<-.4?0xffb40818:0xff700010;
        if (t<HEART_CUT && r<.94 && dx<.95) ink=j<2?0xff900014:0xffc81824;
        if (j>=2 && t>=HEART_CUT && (int)round(dx)==-1 && (y==tip-1 || y==tip-2)) ink=0xfff89074;
        if (j>=4 && (int)round(dx)==0 && y==tip+3) ink=0xffc81824;
    }
    /* Keep one wet facet in the coarse plate until the cut. */
    if (t<HEART_CUT && j>=6 && dx>=-2.2 && dx<0 && y<=tip && y>tip-3 && r<.94) ink=0xffe44848;
    return ink;
}
static HeartInk heart_face(HeartFilm *f,int x,int y,int t) {
    double grief=heart_ease(15,31,t)*(1-heart_ease(74,88,t));
    double rage=heart_ease(78,89,t);
    double close=heart_ease(20,36,t)*(1-heart_ease(70,87,t));
    double listen=heart_ease(10,13,t)*(1-heart_ease(17,21,t));
    double dx=fabs(x-168.),eyeline=x<168?184:179;
    double inner=heart_sat((49-dx)/31)*heart_sat((dx-2)/11);
    int sy=y;
    if (y>=112 && y<=194) {
        double mask=heart_sat((y-112)/39.)*heart_sat((eyeline-7-y)/16.);
        sy+=(int)round(inner*mask*(grief*14-rage*3+listen*4));
    }
    if (y>226 && y<285) {
        double edge=heart_ease(3,18,fabs(x-174.))*heart_sat((29-fabs(x-174.))/7);
        sy-=(int)round(edge*heart_sat(1-fabs(y-255.)/28)*(3+grief*4));
    }
    HeartInk ink=f->hurt[sy*320+x];
    if (y>=226 && y<282 && x>=144 && x<=201)
        ink=heart_mix(ink,f->fury[sy*320+x],rage);
    if (listen>0 && dx>15 && dx<33 && y>=eyeline-5 && y<=eyeline+3)
        ink=f->hurt[(y+(int)round(listen))*320+x+(int)round(3*listen)];
    if (x>=128 && x<=206 && dx>7 && y>=eyeline-7 && y<=eyeline+6) {
        double lid=eyeline-4+close*9+rage*1.35;
        double amount=heart_sat((lid-y+1)*.86)*heart_sat((close+rage)*3);
        if (close>.94) amount=1;
        if (y>=eyeline-3 && y<=eyeline+3 && close>0 && close<.9 && dx>16 && dx<32)
            ink=f->hurt[(y-(int)round(close*2))*320+x];
        ink=heart_mix(ink,f->blink[y*320+x],amount);
    }
    if (y>195 && y<248 && x<151 && x>122)
        ink=heart_shade(ink,1-.15*grief*heart_sat(1-fabs(y-217.)/22));
    if (y>228 && x>181) ink=heart_shade(ink,1-.10*rage);
    return heart_blood(ink,x,y,t);
}

#include "heart_hand.h"
#include "heart_mantle.h"

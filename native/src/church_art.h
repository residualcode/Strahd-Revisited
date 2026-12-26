/* Painted in local elevation coordinates, positive Y up. Work at four
   times the typical projected diameter and cache the finished panel. */
enum { PANEL_SIZE=192 };
typedef struct {
    uint32_t mosaic[PANEL_SIZE][PANEL_SIZE];
    uint32_t dial[PANEL_SIZE][PANEL_SIZE];
} ChurchArt;

static bool dial_numeral(float a,float radius) {
    static const char *numbers[]={"XII","I","II","III","IV","V","VI","VII","VIII","IX","X","XI"};
    int k=(int)roundf(a*(6.f/PI));
    const char *s=numbers[(k+12)%12];
    float arc=a-k*(PI/6.f),y=(radius*cosf(arc)-.779f)*11.f;
    if (fabsf(y)>1) return false;
    float x=radius*sinf(arc)+.035f*(strlen(s)-1);
    for (;*s;s++,x-=.07f) {
        if (fabsf(x)>.034f) continue;
        if (fabsf(y)>.84f || (*s=='I' ? fabsf(x)<.016f :
            fabsf(fabsf(x)-(*s=='X' ? .026f*fabsf(y) : .014f*(1+y)))<.013f)) return true;
    }
    return false;
}

static uint32_t painted_dial(float x,float y,unsigned i,unsigned j) {
    float ax=fabsf(x),ay=fabsf(y),edge=fmaxf(ax,ay);
    float d=hypotf(x,y),a=atan2f(x,y);
    uint32_t gold=0xd4ae65,blue=0x29365e,ink=0x211c29;
    uint32_t rgb=0x792f35;
    if (edge>.966f) rgb=ink;
    else if (edge>.936f) rgb=0xa87a57;
    else if (d>.909f) {
        float p=fabsf(ax-.766f),q=fabsf(ay-.766f);
        if (p+q<.098f || (p<.023f && q<.14f) || (p<.14f && q<.023f)) rgb=gold;
    } else if (d>.875f || fabsf(d-.656f)<.024f) rgb=gold;
    else if (d>.66f) rgb=dial_numeral(a,d) ? 0xf1dfae : 0x412132;
    else {
        rgb=blue;
        if (d>.587f && fabsf(sinf(30*a))<.32f) rgb=gold;
        if (d<.54f && d>.36f) {
            float p=fabsf(remainderf(a,PI/6))*.45f,q=fabsf(d-.45f);
            if (p+q<.043f || (p<.012f && q<.076f)) rgb=0xd6c4a0;
        }
        if (d<.19f+.15f*powf(fabsf(cosf(a*6)),7)) rgb=0x9c6636;
        /* Minute hand at 330 degrees. Hour hand at 357.5 degrees. */
        for (int h=0;h<2;h++) {
            float sn=h ? -.0436194f : -.5f,cs=h ? .9990482f : .8660254f;
            float t=sn*x+cs*y,u=fabsf(cs*x-sn*y);
            float limit=h ? .448f : .628f;
            float w=(h ? .034f : .025f)+(fabsf(t-limit+.07f)<.053f ? .019f : 0);
            if (t>-.11f && t<limit && u<w+.019f) rgb=u<w ? 0xe9c575 : ink;
        }
        if (d<.09f) rgb=d<.058f ? 0xe3b868 : ink;
    }
    unsigned loss=sky_hash(i/5,j/5),fleck=sky_hash(i,j);
    if (loss<9 && fleck<110 && d>.18f) rgb=0x817475;
    return roof_colour(rgb,.83f+.00086f*fleck);
}

/* A carmine cabochon and pairs of swept feathers, bedded in blue
   tesserae. Zero pigment reveals the stone underneath a missing piece. */
static uint32_t raven_medallion(float x,float y,unsigned i,unsigned j) {
    float ax=fabsf(x),d=hypotf(x,y),a=atan2f(y,x);
    unsigned cx=(i+(j/4%2)*2)/4,cy=j/4;
    unsigned chip=sky_hash(cx,cy),grain=sky_hash(i,j);
    if ((chip<6 || (x>.48f && y<-.22f && chip<36)) && d>.26f) return 0;
    uint32_t colour=0x293456;
    if (d>.95f) colour=0x393241;
    else if (d>.85f) colour=fabsf(sinf(18*a))<.42f ? 0x7d343e : 0xbc915b;
    else if (d>.814f || fabsf(d-.764f)<.016f) colour=0xe1b568;
    else {
        float ray=cosf(16*a);
        bool sun=d<.33f+.38f*powf(fmaxf(0,ray),1.6f);
        if (sun) colour=chip<93 ? 0xb98038 : 0xe9bc63;
        float back=.51f-.90f*ax,tip=.28f+.24f*ax;
        if (ax>.16f && y<tip && y>back-.27f && d<.756f) {
            float plume=(y+.72f*ax)*5;
            float line=plume-floorf(plume);
            if (y<back+.28f || ax<.36f+(int)plume*.084f)
                colour=line<.24f || y>tip-.048f ? 0xd5a45d : line<.56f ? 0x505583 : 0x131320;
        }
        if (d<.30f) colour=d<.271f ? 0xf3cb72 : 0x542619;
        if (d<.212f) colour=d>.177f ? 0x4c1222 : y>x ? 0xc32a3c : 0x881425;
        if (hypotf(x+.057f,y-.069f)<.044f) colour=0xff9681;
    }
    bool joint=((i+(j/4%2)*2)%4==0 || j%4==0) && grain<178;
    if (fabsf(y+.52f+.18f*x+.034f*sinf(31*x))<.01f && x<-.11f) return 0;
    return roof_colour(colour,(joint ? .68f : .89f)+.00058f*chip);
}

static void paint_church(ChurchArt *art) {
    for (unsigned j=0;j<PANEL_SIZE;j++) for (unsigned i=0;i<PANEL_SIZE;i++) {
        float x=(i+.5f)*(2.f/PANEL_SIZE)-1,y=(j+.5f)*(2.f/PANEL_SIZE)-1;
        art->mosaic[j][i]=raven_medallion(x,y,i,j);
        art->dial[j][i]=painted_dial(x,y,i,j);
    }
}

static unsigned panel_coord(float x) {
    return (unsigned)SDL_clamp((int)((1+x)*(PANEL_SIZE/2)),0,PANEL_SIZE-1);
}

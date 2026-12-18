/* Transient Enhanced feedback. No campaign state, clocks or random rolls. */
typedef enum { CUT, CLEAVE, THRUST, CRUSH, PUNCH, PIERCE, TALONS, BLAZE, FROST_TOUCH, DRAIN, DECAY, WOUND, STONE_HIT } StrikeStyle;

typedef struct {
    StrikeStyle style;
    bool hit, left;
    unsigned target;
    double age, duration;
} Strike;

static StrikeStyle weapon_style(int id) {
    switch (id) {
    case -1: return PUNCH;
    case HAND_CLAWS: return TALONS;
    case HAND_FLAME: return BLAZE;
    case HAND_CHILL: return FROST_TOUCH;
    case HAND_VAMPIRIC: return DRAIN;
    case HAND_HARM: case HAND_LICH: return DECAY;
    case HAND_LIGHT: case HAND_SERIOUS: case HAND_CRITICAL: return WOUND;
    case MAGIC_STONE: return STONE_HIT;
    case 36: case 44: case 45: case 87: case 244: case 245: return CLEAVE;
    case 37: case 38: case 42: case 74: case 246: case 247: case 248: case 249:
    case 256: case 257: return CRUSH;
    case 43: case 46: case 47: case 89: case 104: case 159: case 258: case 259: return THRUST;
    case 57: case 88: case 90: case 292: return PIERCE;
    default: return CUT;
    }
}

static Strike weapon_strike(int id, bool left, bool hit, unsigned target) {
    StrikeStyle style = weapon_style(id);
    double duration = style == CLEAVE || style == CRUSH ? .38 : style == CUT ? .30 : .23;
    if (style>=TALONS) duration=style==DRAIN ? .55 : .4;
    return (Strike){style,hit,left,target,0,duration};
}

typedef struct {
    uint32_t *pixels;
    unsigned stride, width, height;
    double x, y, scale, side;
} StrikeCanvas;

/* A small, antialiased capsule in local coordinates. Clip each stroke to
   the 3D viewport, including when a target is partly outside the view. */
static void strike_line(const StrikeCanvas *v, double x, double y, double u, double w,
                        double radius, uint32_t color, double opacity) {
    if (opacity <= 0) return;
    double dx = (u-x)*v->scale*v->side, dy = (w-y)*v->scale;
    x = v->x+x*v->scale*v->side;
    y = v->y+y*v->scale;
    double r = radius*v->scale+.5;
    int x0 = (int)fmax(0,floor(x+fmin(0,dx)-r)), x1 = (int)fmin(v->width,ceil(x+fmax(0,dx)+r));
    int y0 = (int)fmax(0,floor(y+fmin(0,dy)-r)), y1 = (int)fmin(v->height,ceil(y+fmax(0,dy)+r));
    double inv = 1/fmax(.0001,dx*dx+dy*dy);
    for (int j=y0; j<y1; ++j) for (int i=x0; i<x1; ++i) {
        double a=i+.5-x, b=j+.5-y;
        double t=fmin(1,fmax(0,(a*dx+b*dy)*inv));
        a-=t*dx; b-=t*dy;
        double d2=a*a+b*b;
        if (d2>=r*r) continue;
        unsigned alpha=(unsigned)(256*opacity*fmin(1,r-sqrt(d2)));
        uint32_t *p=v->pixels+j*v->stride+i;
        uint32_t rb=(*p&0xff00ff)*(256-alpha)+(color&0xff00ff)*alpha;
        uint32_t g=(*p&0xff00)*(256-alpha)+(color&0xff00)*alpha;
        *p=0xff000000u|((rb>>8)&0xff00ff)|((g>>8)&0xff00);
    }
}

static void draw_strike(StrikeCanvas v, Strike s) {
    if (s.duration<=0 || s.age<0 || s.age>=s.duration) return;
    double t=s.age/s.duration;
    bool heavy=s.style==CLEAVE, blunt=s.style==CRUSH || s.style==PUNCH;
    uint32_t glow=blunt ? 0xff993b : heavy ? 0xf45c30 : 0x62beff;
    if (s.style==BLAZE) glow=0xff4a0b;
    if (s.style==TALONS) glow=0xffb03a;
    if (s.style==DRAIN || s.style==WOUND) glow=0xfe2154;
    if (s.style==DECAY) glow=0xac55ff;
    if (s.style==STONE_HIT) glow=0xffdb52;
    double fade=(1-t)*(s.hit ? 1 : .45);
    if (!s.hit) v.y-=v.scale*24;
    if (s.style>=FROST_TOUCH) {
        /* Frost needles radiate, necrotic threads close in, and stolen
           vitality streams back toward the attacking hand. */
        for (int j=0;j<16;++j) {
            double a=2.4*j+t, u=fmod(t+j*.31,1), k=sin(PI*u);
            double r=18+62*(s.style==DECAY ? 1-u : u);
            double x=r*cos(a), y=r*sin(a), dx=cos(a)*14, dy=sin(a)*14;
            if (s.style==DRAIN && s.hit) {
                x=45*cos(a)+135*u*u;
                y=32*sin(a)+190*u*u;
                dx=12*u; dy=20*u;
            }
            if (s.style==DRAIN && s.hit) {
                double arc=sin(PI*u);
                strike_line(&v,x,y,x-13*arc,y-24*arc,6*k,0xc50047,.54*fade);
                strike_line(&v,x,y,x-9*arc,y-17*arc,2*k,0xff3060,fade);
            }
            if (s.style==WOUND) { dx=-15; dy=23; }
            strike_line(&v,x,y,x+dx,y+dy,5*k,glow,fade*.56);
            strike_line(&v,x,y,x+dx,y+dy,1.3*k,0xfffcff,fade);
        }
    } else if (s.style==CUT || heavy || s.style==BLAZE || s.style==TALONS) {
        /* Curved blade ribbon. Grow the leading edge and taper the tail. */
        double head=fmin(1,.50+1.65*t), tail=fmax(0,1.7*t-.45);
        for (int claw=s.style==TALONS ? -1 : 0; claw<=(s.style==TALONS ? 1 : 0); ++claw)
        for (int layer=0; layer<3 && head>tail; ++layer) {
            double px=0, py=0;
            for (int i=0;i<=36;++i) {
                double f=i/36., q=2*(tail+(head-tail)*f)-1;
                double x=(heavy ? -53 : -117)*q-(heavy ? 39 : 24)*q*q;
                double y=(heavy ? 115 : 68)*q-28*q*q;
                x+=10*claw; y+=19*claw;
                if (s.style==BLAZE && layer==0) {
                    double heat=sin(PI*f)*(27+45*pow(sin(i*12.7+t*16),2))*fade;
                    strike_line(&v,x,y,x-9,y-heat,6,0xff3910,.46*fade);
                    strike_line(&v,x,y,x-6,y-heat*.7,2,0xffb217,.94*fade);
                }
                double width=4*f*(1-f)*(heavy ? 1.4 : 1);
                if (i) strike_line(&v,px,py,x,y,width*(layer==0 ? 8 : layer==1 ? 4 : 1.55),
                                   layer==2 ? 0xfffbe6 : glow,fade*(layer==0 ? .14 : layer==1 ? .5 : 1));
                px=x; py=y;
            }
        }
    } else if (s.style!=PIERCE) {
        double reach=(s.style==PUNCH ? 45 : 88)*(1-t);
        for (int i=-1;i<=1;++i) {
            double x=blunt ? reach*.46 : reach, y=blunt ? -reach : reach*.42;
            if (s.style==PUNCH) y=-y;
            strike_line(&v,x+i*10,y-i*5,x*.08+i*5,y*.08-i*3,i ? 1 : 3,glow,fade*.56);
            if (!i) strike_line(&v,x,y,x*.08,y*.08,1.1,0xfffae7,fade);
        }
    }
    if (!s.hit) return;
    double burst=fmax(0,1-2*t);
    strike_line(&v,0,0,0,0,18*burst,glow,.38*burst);
    strike_line(&v,-17*burst,0,17*burst,0,1.6,0xfff6d5,burst);
    strike_line(&v,0,-23*burst,0,23*burst,1.8,0xffffff,burst);
    if (blunt) {
        double r=6+42*(2*t-t*t);
        for (int i=0;i<32;++i) {
            double a=2*PI*i/32, b=a+2*PI/32;
            strike_line(&v,r*cos(a),.78*r*sin(a),r*cos(b),.78*r*sin(b),
                        2*(1-t),0xffcf80,fade*fade*.76);
        }
    }
    int count=s.style==PUNCH ? 5 : heavy || blunt ? 14 : 9;
    for (int i=0;i<count;++i) {
        double angle=i*2.4+.3, dx=cos(angle), dy=sin(angle);
        double d=4+(28+(i*29)%59)*(2*t-t*t), end=d+(5+i%6)*(1-t);
        double fall=36*t*t;
        strike_line(&v,d*dx,d*dy+fall,end*dx,end*dy+fall,1.8,glow,fade*.66);
        strike_line(&v,d*dx,d*dy+fall,end*dx,end*dy+fall,.85,0xffefd0,fade);
    }
}

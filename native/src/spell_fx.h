/* Enhanced feedback for resolved spells. All coordinates are local to
   the viewport or a single portrait. Drawing never consumes a dice roll. */
typedef struct {
    unsigned spell, target;
    double age, duration;
    bool immune;
} SpellFx;

static void spell_ring(StrikeCanvas v, double r, double aspect, uint32_t color, double alpha) {
    for (unsigned j=0;j<40;++j) {
        double a=PI*j/20, b=PI*(j+1)/20;
        strike_line(&v,r*cos(a),aspect*r*sin(a),r*cos(b),aspect*r*sin(b),1.2,color,alpha);
    }
}

static void spell_portrait(uint32_t *frame,unsigned stride,SpellFx fx) {
    bool healing=fx.spell==SPELL_HEAL || fx.spell==SPELL_CURE_LIGHT ||
        fx.spell==SPELL_CURE_SERIOUS || fx.spell==SPELL_CURE_CRITICAL || fx.spell==SPELL_RAISE_DEAD;
    uint32_t tint=healing ? 0x55ffc1 : fx.spell==SPELL_HASTE ? 0xffc653 : 0x91bcff;
    if (fx.spell==SPELL_AID || fx.spell==SPELL_PRAYER || fx.spell==SPELL_TURN ||
        fx.spell==SPELL_BLESS || fx.spell==SPELL_FORTIFY || fx.spell==SPELL_LAY_HANDS) tint=0xffdb69;
    if (fx.spell==SPELL_HIDE_UNDEAD) tint=0xbe9dff;
    double t=fx.age/fx.duration, alpha=sin(PI*t);
    StrikeCanvas v={frame,stride,120,120,60,60,1,1};
    if (fx.spell==SPELL_STONESKIN) {
        for (int j=0;j<10;++j) {
            double a=PI*j/5+.14*t,b=a+.52;
            strike_line(&v,51*cos(a),51*sin(a),51*cos(b),51*sin(b),6,0x596275,.92*alpha);
            strike_line(&v,46*cos(a),46*sin(a),46*cos(b),46*sin(b),1.4,0xe6e1d3,alpha);
        }
        return;
    }
    if (fx.spell==SPELL_SHIELD) {
        for (int side=-1;side<=1;side+=2) {
            strike_line(&v,0,-37,37*side,-25,2,0xa0efff,alpha);
            strike_line(&v,37*side,-25,29*side,16,2,0xa0efff,alpha);
            strike_line(&v,29*side,16,0,43,2,0xa0efff,alpha);
        }
    }
    if (fx.spell==SPELL_DRAGON_SCALES) tint=0x65ef98;
    spell_ring(v,44+10*t,1,tint,.65*alpha);
    for (unsigned j=0;j<14;++j) {
        double phase=fmod(t+j*.317,1);
        double x=healing ? (int)(j*31%96)-48 : 46*cos(2*PI*phase);
        double y=healing ? 54-108*phase : 46*sin(2*PI*phase);
        double s=sin(PI*phase)*alpha;
        strike_line(&v,x,y,x,y,6,tint,.30*s);
        strike_line(&v,x-4*s,y,x+4*s,y,.83,tint,s);
        strike_line(&v,x,y-6*s,x,y+6*s,1,0xfffcd9,s);
    }
}

static void spell_impact(StrikeCanvas v, SpellFx fx) {
    double t=fx.age/fx.duration, travel=fmin(1,t/.32), fade=1-t;
    if (fx.spell==SPELL_ICE_STORM) {
        double alpha=sin(PI*t);
        for (int j=0;j<72;++j) {
            double u=fmod(t*2.7+j*.618,1), k=alpha*sin(PI*u);
            double x=(j*137%351)-173+40*(.5-u),y=305*u-198+27*sin(j);
            strike_line(&v,x,y,x+9,y-38,5.3,0x297fff,.35*k);
            strike_line(&v,x,y,x+7,y-29,2.4,0x66e8ff,k);
            strike_line(&v,x,y,x+4,y-15,1.1,0xf6ffff,k);
        }
        for (int j=0;j<6;++j) {
            double u=fmod(t*2+j*.37,1);
            StrikeCanvas frost=v;
            frost.x+=v.scale*107*cos(j*2.4);
            frost.y+=v.scale*(54+31*sin(j*2.4));
            spell_ring(frost,37*u,.27,0x90faff,alpha*(1-u));
        }
        return;
    }
    if (campaign_control_spell(fx.spell)) {
        uint32_t color=fx.immune ? 0xb7d4ff : fx.spell==SPELL_SLOW ? 0xffc268 : 0x56ffef;
        spell_ring(v,15+64*t,1,color,fade);
        spell_ring(v,17+64*t,1,0xffffef,.6*fade);
        for (int j=0;j<12;++j) {
            double a=PI*j/6+t*(fx.immune ? 1 : -2),r=fx.immune ? 20+95*t : 18+66*fade;
            strike_line(&v,r*cos(a),r*sin(a),(r+11)*cos(a),(r+11)*sin(a),2,color,fade);
        }
        return;
    }
    bool frost=fx.spell==SPELL_ICE_KNIFE || fx.spell==SPELL_CONE_COLD || fx.spell==SPELL_FREEZING_SPHERE;
    bool lightning=fx.spell==SPELL_LIGHTNING;
    bool fire=!lightning && !frost && fx.spell!=SPELL_MAGIC_MISSILE;
    bool wide=fx.spell==SPELL_CONE_COLD || fx.spell==SPELL_BURNING_HANDS;
    bool vertical=fx.spell==SPELL_FLAME_STRIKE;
    uint32_t edge=frost ? 0x48ceff : lightning ? 0x7867ff : fire ? 0xff5218 : 0xd043ff;
    uint32_t core=frost ? 0xe2ffff : fire ? 0xffdb63 : 0xffe6ff;
    double sx=(v.width*.5-v.x)/v.scale, sy=(v.height-v.y)/v.scale;
    if (vertical) { sx=0; sy=-v.y/v.scale; }
    /* Subdivide each streak so glows stay narrow even at steep angles. */
    unsigned rays=wide ? 9 : lightning ? 3 : 1;
    for (unsigned ray=0;ray<rays && t<.61;++ray) {
        double px=0,py=0;
        for (int j=0;j<=24;++j) {
            double q=j/24., f=travel*q+(1-q)*fmax(0,(t-.22)/.39);
            double x=sx*(1-f),y=sy*(1-f);
            if (wide) x+=((int)ray-4)*16*f;
            if (lightning) x+=sin(PI*f)*(sin(j*41+ray*31+floor(t*18))*33+((int)ray-1)*17);
            if (j) {
                double a=(1-t/.61)*(.3+.7*q);
                strike_line(&v,px,py,x,y,lightning ? 4 : 9,edge,.24*a);
                strike_line(&v,px,py,x,y,lightning ? 1 : 3,core,a);
            }
            px=x; py=y;
        }
    }
    if (t<.32) {
        double x=sx*(1-travel),y=sy*(1-travel);
        strike_line(&v,x,y,x,y,19,edge,.44);
        strike_line(&v,x,y,x,y,8,core,1);
        return;
    }
    double u=(t-.32)/.68;
    fade=1-u;
    if (fx.immune) {
        spell_ring(v,32+u*18,1,0xb7d4ff,fade);
        spell_ring(v,37+u*18,1,0xffffff,fade*.56);
        return;
    }
    double size=(fx.spell==SPELL_FIREBALL || vertical || fx.spell==SPELL_FREEZING_SPHERE) ? 1.5 : 1;
    double radius=size*(6+46*(2*u-u*u));
    spell_ring(v,radius,.85,edge,fade*.62);
    for (unsigned i=0;i<20;++i) {
        double angle=i*2.4, dx=cos(angle),dy=sin(angle);
        double r=radius*(.6+(i*19%14)/14.);
        double x=r*dx,y=r*dy-(fire ? u*u*45 : -u*u*15);
        double width=fire ? 3+(i%6)*1.8 : 2;
        strike_line(&v,x,y,x+dx*8,y+dy*8,width*fade,edge,fade*.76);
        strike_line(&v,x,y,x+dx*6,y+dy*6,1.3,core,fade);
    }
    strike_line(&v,0,0,0,0,28*fade,edge,.6*fade);
    strike_line(&v,-24*fade,0,24*fade,0,2,core,fade);
    strike_line(&v,0,-36*fade,0,36*fade,2,0xffffff,fade);
}

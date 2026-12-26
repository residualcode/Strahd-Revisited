#ifndef MIST_LIVING_AIR_H
#define MIST_LIVING_AIR_H

/* The same scenery clock schedules both the flash and its delayed roll. */
static double storm_phase(double seconds,unsigned level,unsigned *strike) {
    *strike=(unsigned)(seconds/25.75);
    return fmod(seconds,25.75)-6-.046*sky_hash(*strike,level);
}

/* Frame snapshot. The existing per-area scenery clock stops with exploration.
   Evaluate paths analytically, without persistent emitters or random draws. */
static struct Air living_air(const App *a) {
    struct Air w={0};
    if (!a->campaign.active || a->game.game_id!=GD_STRAHD ||
        effect(a,FX_OUTDOORS)!=2 || effect(a,FX_AIR)==2) return w;
    w.enabled=true;
    w.full=effect(a,FX_AIR)==0;
    w.moving=effect(a,FX_MOTION) && a->animation;
    double t=0;
    if (w.moving) {
        AnimationClock clk=a->animation[a->level];
        t=clk.ticks*NPC_TICK_SECONDS+clk.remainder;
    }
    w.seconds=t;
    double phase=.61*a->level, gust=sin(.57*t+phase)*.31+sin(.217*t)*.34;
    w.breeze=.78+gust+.08*sin(1.7*t);
    w.cross=.32+.27*sin(.128*t+phase);
    /* Integrate rather than multiplying accumulated time by the latest gust. */
    w.drift_x=.13*t-.093*cos(.57*t+phase)-.26*cos(.217*t);
    w.drift_y=.055*t-.29*cos(.128*t+phase);
    unsigned h=a->campaign.hour%24;
    double f=fmax(0,fmin(1,a->campaign.hour_elapsed/CAMPAIGN_SECONDS_PER_HOUR));
    double dark=(1-f)*daylight_at(&a->game,h)+f*daylight_at(&a->game,(h+1)%24);
    w.darkness=fmax(0,fmin(1,(dark-2)/8));
    if (!w.moving || a->map.sky_type==255) return w;
    if (a->level==11)
        for (int i=0;i<5;++i)
            w.candle[i]=.94+.045*sin(t*4.23+i)+.015*sin(t*8.15-i);
    w.cloud_colour=sky_mix(0xffa4a19e,0xff484958,(unsigned)(256*w.darkness));
    w.cloud=fmod(2.15*t+.7*sin(.12*t),SKY_WIDTH);
    if (effect(a,FX_LIGHTNING) && effect(a,FX_SKY)) {
        /* Four separated opportunities per 103 seconds of active scenery.
           A passing shower only catches the distant night glow. Heavier
           fronts illuminate the clouds and briefly expose the channel. */
        float rain=valley_rain(a);
        float strength=fminf(1,fmaxf(0,(rain-.44f)*5));
        unsigned strike;
        double p=storm_phase(t,a->level,&strike);
        if (p>0 && p<1.6) {
            double pulse=sin(p*PI/1.6);
            float distant=strike%4==0 ? fmaxf(0,(w.darkness-.75f)*4)*fminf(1,rain*3) : 0;
            w.flash=pulse*pulse*distant*(1-strength);
            if (strength && p<1.25) {
                /* One soft attack and a longer afterglow, never a strobe. */
                float rise=fminf(1,p/.18);
                float tail=(1.25-p)/1.07;
                w.flash+=strength*rise*fminf(1,tail*tail);
                w.bolt=strength*rise*fminf(1,fmaxf(0,(.49-p)/.31));
            }
            w.strike=strike+73*a->level;
            w.bearing=5*sky_hash(a->level+19,strike);
        }
    }
    /* A distant fly-by at the sky layer. A new course and an empty interval
       between flights. Bank and glide between short runs of wing beats. */
    unsigned cycle=(unsigned)(t/52), seed=sky_hash(a->level,cycle);
    double p=(fmod(t,52)-3-.124*seed)/10;
    if (w.full && p>0 && p<1 && (a->level==11 || (a->level>=23 && a->level<=26))) {
        w.bird_x=fmod(5*sky_hash(cycle+77,a->level)+SKY_WIDTH+(seed%2?1:-1)*234*(p-.5),SKY_WIDTH);
        w.bird_y=143+seed%34-12*sin(p*PI)+2*sin(t*1.6);
        w.wings=.24+.69*sin(21*t)*fmin(1,fmax(0,1.6*sin(2*t)));
        w.silhouette=sin(PI*p)*(1-.68*w.darkness);
    }
    return w;
}

static float sky_span(float x,float centre) {
    float d=fabsf(x-centre);
    return d>SKY_WIDTH*.5f ? SKY_WIDTH-d : d;
}

/* Trace in panorama coordinates. The two fainter leaders share an exact
   junction with the main channel and gradually peter out below the fork. */
static void trace_lightning(OutdoorSky *sky,unsigned seed) {
    for (unsigned arm=0;arm<3;arm++) {
        unsigned root=arm ? 88+arm*29+sky_hash(seed,arm)%25 : 0;
        sky->fork_row[arm]=root;
        float slope=arm ? (arm==1 ? -.61f : .52f) : (sky_hash(seed,4)-128.f)*.0018f;
        float x=arm ? sky->channel[root][0] : 0;
        for (unsigned y=0;y<DOME_H;y++) {
            if (y>root) {
                float kink=(sky_hash(seed+arm,y/9)-128.f)*.005f;
                x+=slope+kink+(sky_hash(y,seed+arm)-128.f)*.009f;
            }
            sky->channel[y][arm]=x;
        }
    }
}

static uint32_t storm_sky(const OutdoorSky *sky,const struct Air *w,uint32_t base,
                          float x,float y,float layer) {
    if (y<0 || y>=DOME_H) return base;
    x-=w->bearing;
    if (x>SKY_WIDTH*.5f) x-=SKY_WIDTH;
    if (x<-SKY_WIDTH*.5f) x+=SKY_WIDTH;
    if (fabsf(x)>=245) return base;
    float falloff=1-fabsf(x)/245;
    float veil=falloff*falloff*fminf(1,y*.025f)*(.32f+.68f*layer);
    base=sky_mix(base,0xffc7d4ff,(unsigned)(111*w->flash*veil));
    if (!w->bolt) return base;
    unsigned row=y>=DOME_H-1 ? DOME_H-2 : (unsigned)y;
    float f=y-row, light=0;
    for (unsigned arm=0;arm<3;arm++) {
        float fade;
        if (arm) {
            float branch=y-sky->fork_row[arm];
            if (branch<0 || branch>58) continue;
            fade=.65f*(1-branch/58);
        } else fade=fminf(1,fmaxf(0,(y-55)*.018f));
        float dx=fabsf(x-((1-f)*sky->channel[row][arm]+f*sky->channel[row+1][arm]));
        float core=fmaxf(0,1-dx*(arm ? 1.15f : .85f));
        float halo=fmaxf(0,1-dx*.116f);
        light=fmaxf(light,fade*(.82f*core+.18f*halo*halo));
    }
    return sky_mix(base,0xfff0f5ff,(unsigned)(255*w->bolt*light));
}

static uint32_t drifting_sky(const OutdoorSky *sky,const struct Air *w,uint32_t base,unsigned x,unsigned y,float ray_x,float ray_y) {
    float u=x+w->cloud;
    unsigned i=(unsigned)u;
    float f=u-i;
    if (i>=SKY_WIDTH) i-=SKY_WIDTH;
    float density=sky->clouds[y][i]*(1-f)+sky->clouds[y][i+1==SKY_WIDTH ? 0:i+1]*f;
    float layer=fminf(1,fmaxf(0,(density-79)*.0105f));
    float edge=fminf(1,fminf(y,DOME_H-1-y)*.036f);
    uint32_t cloud=w->cloud_colour;
    if (w->flash>0) {
        float falloff=fmaxf(0,1-sky_span(x,w->bearing)/178);
        cloud=sky_mix(cloud,0xffb3aeca,(unsigned)(154*w->flash*falloff*falloff));
    }
    /* The moon is already present in the RES8 composite, below the veil. */
    base=sky_mix(base,cloud,(unsigned)(layer*edge*(57+76*w->darkness)));
    if (w->flash>0) base=storm_sky(sky,w,base,ray_x,ray_y,layer);
    if (w->silhouette && fabsf(ray_y-w->bird_y)<7) {
        float span=sky_span(ray_x,w->bird_x), v=ray_y-w->bird_y;
        if ((span<1.35f && fabsf(v)<1.9f) ||
            (span<6 && fabsf(v+span*w->wings-.105f*span*span)<1.35f-.105f*span))
            base=sky_mix(base,0xff17161b,(unsigned)(247*w->silhouette));
    }
    return base;
}
#endif

/* Deterministic valley-wide fronts. Adjacent areas use the same campaign
   hour. Wet ground lags behind the front, including after a rest or reload. */
static float rain_at(double hour) {
    static const float front[24]={.18f,0,0,0,0,.14f,.38f,0,0,0,0,0,
                                   0,.22f,.62f,.96f,.45f,.08f,0,0,.29f,.67f,.54f,.38f};
    unsigned i=(unsigned)hour;
    float t=hour-i;
    return front[i%24]+(front[(i+1)%24]-front[i%24])*t*t*(3-2*t);
}

static bool valley_outside(const App *a) {
    return refined_option(a,FX_WEATHER) && effect(a,FX_AIR)!=2 && a->map.sky_type!=255 &&
        (a->level==11 || (a->level>=22 && a->level<=26) ||
         ((a->level==8 || a->level==CHURCH_GROUNDS) && church_enabled(a))) && plane_patch(&a->map,a->x,a->y)>=0;
}

static float valley_rain(const App *a) {
    if (!valley_outside(a)) return 0;
    double hour=24+a->campaign.hour+a->campaign.hour_elapsed/CAMPAIGN_SECONDS_PER_HOUR;
    return rain_at(hour)*(refined_option(a,FX_WEATHER)==1 ? .58f : 1.f);
}

static void valley_weather(const App *a,const Environment *env,Atmosphere *f) {
    if (!env->air.enabled || !valley_outside(a)) return;
    double hour=24+a->campaign.hour+a->campaign.hour_elapsed/CAMPAIGN_SECONDS_PER_HOUR;
    f->rain=valley_rain(a);
    f->wet=.29f*rain_at(hour)+.45f*rain_at(hour-.55)+.26f*rain_at(hour-1.4);
    if (refined_option(a,FX_WEATHER)==1) f->wet*=.7f;
}

/* Cull eaves once per camera neighbourhood, not per pixel. Each wing
   extends .13 beyond its supporting walls. */
static void rain_streaks(const App *a,const Environment *env,const Atmosphere *field,
                         const SceneCamera *c,uint32_t *pixels,unsigned stride) {
    const VillageWing *nearby[SDL_arraysize(village_wings)];
    unsigned count=0;
    double time=env->air.seconds;
    bool full=refined_option(a,FX_WEATHER)==2 && env->air.full;
    bool spray=full && !(env->region_reduced&SUN_SPLASH);
    bool cabin=a->level==24;
    const VillageWing *wings=cabin ? dwelling_wings : village_wings;
    unsigned n=cabin ? SDL_arraysize(dwelling_wings) : SDL_arraysize(village_wings);
    if (env->roofs && !env->church) for (unsigned i=0;i<n;i++) {
        const VillageWing *w=&wings[i];
        if (w->x>c->x+9 || w->x+w->w<c->x-9 || w->y>c->y+9 || w->y+w->h<c->y-9) continue;
        nearby[count++]=w;
        if (cabin || !full || w->style&8 || w->h>w->w || field->rain<.22f) continue;
        double x=w->x+.71*w->w,y=w->y+w->h+.16;
        if (blocked(a,(int)x,(int)y) || plane_patch(&a->map,x,y)<0) continue;
        double t=fmod(time+.137*i,.69);
        if (t<.55) water_glint(a,c,pixels,stride,x,y,1.52-4.9*t*t,92*field->rain,5);
    }
    if (env->church && a->level==CHURCH_GROUNDS && env->roofs && full) {
        /* Drops along both eaves, off the real wall faces. */
        for (int j=0;j<20;j++) {
            float x=j&1 ? 30.15f : 17.85f,y=31.6f+.49f*j;
            float t=fmod(time+.137*j,1.58);
            if (env->forgotten && x<18 && y>37.5f) continue;
            float high=env->forgotten ? env->roofs->cornice-.01f : 7.23f;
            if (t<1.17f) water_glint(a,c,pixels,stride,x,y,high-5.22*t*t,124*field->rain,6);
        }
    }
    /* Fade the highlight out before night, between clock ticks too. */
    unsigned daylight=(unsigned)(256*atm_unit(1-2*env->air.darkness));
    float contrast=1+.18f*(daylight/256.f)*atm_unit((.6f-field->rain)*2.5f);
    int radius=full ? 8 : 5;
    for (int j=-radius;j<=radius;j++) for (int i=-radius;i<=radius;i++) {
        int x=(int)c->x+i,y=(int)c->y+j;
        if ((unsigned)x>=a->map.width || (unsigned)y>=a->map.height ||
            blocked(a,x,y) || plane_patch(&a->map,x,y)<0) continue;
        float fade=atm_unit((radius-hypot(x+.5-c->x,y+.5-c->y))*.5);
        if (!fade) continue;
        for (unsigned k=0;k<(full ? 10u : 5u);k++) {
            unsigned seed=sky_hash(17*x+k,y);
            float weight=atm_unit((field->rain*268-seed)*.065f);
            if (!weight) continue;
            double cycle=time*(1.63+.0019*seed)+seed*.137;
            double t=cycle-floor(cycle);
            /* Reconstruct the end of the last streak during the first
               fraction of its successor. Preserve streak density and phase. */
            if (env->church && cycle>=1 && t<.16 && (spray || !(seed&1))) {
                unsigned prev=sky_hash((unsigned)cycle-1+seed,k+29*y);
                float u=x+.04f+.00267f*prev+.18f*env->air.breeze;
                float v=y+.07f+.00317f*sky_hash(x+seed,prev)+.06f*env->air.cross;
                water_glint(a,c,pixels,stride,u,v,.019+1.6*t*(.16-t),weight*fade*(1-6*t)*105,3);
            }
            if ((env->sunless&SUN_SPLASH) && cycle>=1 && t<.195 && (spray || !(seed&1)) &&
                env->woodland && env->woodland->profile==&village_floor && x<128 && y<128 &&
                !env->woodland->sheltered[y][x] && !plane_patch(&a->map,x,y)) {
                unsigned prev=sky_hash((unsigned)cycle-1+seed,k+29*y);
                double u=x+.04+.00267*prev+.18*env->air.breeze;
                double v=y+.07+.00317*sky_hash(x+seed,prev)+.06*env->air.cross;
                double age=t/.195;
                unsigned opacity=(unsigned)(130*fade*weight*(1-age)*(1-.55f*field->night));
                if ((env->decay&SUN_SPLASH) && u<x+.95 && v<y+.95 && opacity>5) {
                    for (int q=-3;q<=3;q++) {
                        double r=.022*q*age;
                        water_glint(a,c,pixels,stride,u+r,v+.6*r,.014+.16*age*(1-age)*(q&1),
                                    opacity+opacity/2,(q&1) ? 5 : 2);
                    }
                } else if (u<x+.95 && v<y+.95 && opacity>5)
                    for (int d=-1;d<=1;d+=2)
                        water_glint(a,c,pixels,stride,u+.037*d*age,v+.023*d*age,
                                    .009+.11*age*(1-age),opacity,spray ? 3 : 2);
            }
            unsigned salt=sky_hash((unsigned)cycle+seed,k+29*y);
            double u=x+.04+.00267*salt+.18*t*env->air.breeze;
            double v=y+.07+.00317*sky_hash(x+seed,salt)+.06*t*env->air.cross;
            bool covered=false;
            for (unsigned m=0;m<count;m++) {
                const VillageWing *w=nearby[m];
                if (u>w->x-.14 && u<w->x+w->w+.14 && v>w->y-.14 && v<w->y+w->h+.14) {
                    covered=true;break;
                }
            }
            if (covered) continue;
            float alpha=weight*fade*(99+seed*.13f)*(1-.43f*field->night);
            water_streak(a,c,pixels,stride,u,v,3.8*(1-t),alpha*contrast*atm_unit(8*t),7+seed%9,daylight);
        }
    }
}

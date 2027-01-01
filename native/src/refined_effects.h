/* Frame-local light sources for the Strahd software scene. No handles
   to actors or clocks survive the call to render_view. */
static unsigned refined_option(const App *a,unsigned option) {
    return a->campaign.active && a->game.game_id==GD_STRAHD &&
           a->profile==PROFILE_ENHANCED && effect(a,FX_OUTDOORS)==2 ?
           2-effect(a,option) : 0;
}

static void local_source(const App *a,const SceneCamera *c,Atmosphere *field,
                         float x,float y,float height,float energy,uint32_t hue) {
    if (field->count>=SDL_arraysize(field->lights) || energy<=0 || blocked(a,(int)x,(int)y)) return;
    double u=x-c->x,v=y-c->y,d=hypot(u,v);
    if (d>=8) return;
    RayHit hit;
    if (d>.01 && cast_ray_from(a,c->x,c->y,u/d,v/d,d,false,0,false,&hit) &&
        hit.distance<d-.001) return;
    double dx=cos(c->yaw),dy=sin(c->yaw);
    AtmosLight *l=&field->lights[field->count++];
    *l=(AtmosLight){.forward=u*dx+v*dy,.right=u*dy-v*dx,.up=height-c->eye_height,
                    .strength=energy*atm_unit((8-d)*.5),.hue=hue,
                    .x0=(int)x-ATM_RADIUS,.y0=(int)y-ATM_RADIUS};
    for (int j=0;j<ATM_CELLS;++j) for (int k=0;k<ATM_CELLS;++k)
        l->visible[j][k]=light_cell(a,x,y,l->x0+k,l->y0+j,true);
}

static unsigned spell_lighting(const App *a) {
    if (!effect(a,FX_LIGHT) || !refined_option(a,FX_WEAVE)) return 0;
    unsigned setting=effect(a,FX_SPELL);
    return setting==2 ? 0 : setting+1;
}

static void magic_source(const App *a,const SceneCamera *c,Atmosphere *f,float x,float y,
                         float z,Radiance r,float energy,float vx,float vy) {
    float dx=x-c->x,dy=y-c->y;
    if (dx*dx+dy*dy>=64 || dx*cos(c->yaw)+dy*sin(c->yaw)<-r.radius || energy<.01f) return;
    unsigned index=f->count;
    local_source(a,c,f,x,y,z,energy,r.colour);
    if (f->count==index) return;
    AtmosLight *l=&f->lights[index];
    l->radius2=r.radius*r.radius;
    if (r.directional) {
        l->axis_f=vx*cos(c->yaw)+vy*sin(c->yaw);
        l->axis_r=vx*sin(c->yaw)-vy*cos(c->yaw);
    }
}

static void weave_sources(App *a,const SceneCamera *c,Atmosphere *f,struct Air air) {
    unsigned level=spell_lighting(a);
    if (a->dialogue.stage!=DIALOGUE_CLOSED) return;
    float gain=level==2 ? 1.f:.64f;
    unsigned limit=f->count+(level==2 ? 6 : 3);
    float clock=(a->campaign.combat_tick%36000)*CAMPAIGN_TICK_SECONDS;
    if (level) {
        for (unsigned i=a->weave.count;i && f->count<limit;i--) {
            LightPulse p=a->weave.pulse[i-1];
            Radiance r=radiance(p.spell);
            float strength=atm_unit(p.age/r.attack+.22f)*atm_unit(1-(p.age-r.attack-r.sustain)/r.decay);
            strength*=1+r.variation*sinf(clock*37+p.x);
            magic_source(a,c,f,p.x,p.y,p.spell==SPELL_FLAME_STRIKE?1.12f:.72f,r,
                         gain*p.gain*r.peak*strength,p.dx,p.dy);
        }
        for (unsigned i=0;i<a->bolt_count+a->trap.count && f->count<limit;i++) {
            const SpellFlight *b=i<a->bolt_count ? a->bolts+i : NULL;
            unsigned j=b ? 0 : i-a->bolt_count;
            unsigned id=b ? b->spell : a->trap.lightning[j] ? SPELL_LIGHTNING : SPELL_FIREBALL;
            Radiance r=radiance(id);
            float x=b ? b->x : (a->level==0 ? TOWER_TRAP_X : a->level==6 && !a->trap.timed[j] ? AREA_TRAP_X : a->trap.x[j])/65536.f;
            float y=b ? b->y : a->trap.y[j]/65536.f;
            float variation=1+r.variation*sinf(41*clock+i*17);
            float d=b ? hypotf(b->vx,b->vy) : 0;
            magic_source(a,c,f,x,y,EYE_HEIGHT,r,gain*r.flight*variation,
                         d ? b->vx/d:0,d ? b->vy/d:0);
        }
    }
    unsigned detail=refined_option(a,FX_WEAVE);
    if (!detail) return;
    gain=detail==2 ? .91f : .42f;
    /* Only the visible Ivlis exit artwork. No coordinates of unseen
       destinations, invisible teleporters or unexplored puzzle cells. */
    if (a->level==5) for (unsigned i=0;i<a->map.placement_count;++i) {
        const GdPlacement *p=&a->map.placements[i];
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=122 || p->hidden || !p->in_bounds) continue;
        float x=p->x_fixed/65536.f,y=p->y_fixed/65536.f;
        double sx,sy,scale;
        if (scene_impact(&a->game,p,c,&sx,&sy,&scale) && sx>=0 && sx<c->width && sy>=0 && sy<c->height)
            local_source(a,c,f,x,y,.63f,gain*(1.15f+.18f*sinf(air.seconds*2)),0x70ff88);
    }
}

static void weave_sparks(StrikeCanvas v,SpellFx fx) {
    uint32_t rgb=radiance(fx.spell).colour;
    if (!rgb || !campaign_aimed_spell(fx.spell)) return;
    double t=fx.age/fx.duration;
    if (t<.32) {
        if (fx.spell==SPELL_FIREBALL || fx.spell==SPELL_MAGIC_MISSILE) {
            double u=(v.width*.5-v.x)/v.scale, h=(v.height-v.y)/v.scale;
            for (int j=0;j<12;++j) {
                double k=1-t/.32+j*.014;
                double x=k*u+sin(j*3.1)*j*1.6,y=k*h+cos(j*2.7)*j;
                strike_line(&v,x,y,x+2,y+5,1.5,rgb,.86-.06*j);
            }
        }
        return;
    }
    for (int j=0;j<17;++j) {
        double q=(t-.32)*1.72-j*.009;
        if (q<0 || q>1) continue;
        double x=sin(j*3.86)*q*78,y=-q*(45+j*5)+q*q*58;
        strike_line(&v,x,y,x+1,y+4,1.3,rgb,.88*(1-q));
    }
}

/* Scene depth is camera-forward distance, before pitch. Reproject
   droplets in world space, including when the player looks up. */
static void water_streak(const App *a,const SceneCamera *c,uint32_t *pixels,unsigned stride,
                        double x,double y,double z,unsigned alpha,int length,unsigned daylight) {
    double dx=cos(c->yaw),dy=sin(c->yaw),u=x-c->x,v=y-c->y;
    double f=u*dx+v*dy, r=u*dy-v*dx, h=z-c->eye_height;
    double sn=sin(c->pitch),cs=cos(c->pitch),d=f*cs+h*sn;
    if (f<.47 || d<.24 || fabs(r)>d) return;
    int px=(int)(c->width*.5+r*c->focal/d);
    int py=(int)(c->height*.5+(f*sn-h*cs)*scene_vertical_focal(c)/d);
    if ((unsigned)px>=c->width) return;
    for (int j=0;j<length;j++,py--) {
        int col=px-(a->map.sky_type==255 ? 0 : (int)round(j*.11*dy));
        if ((unsigned)col>=c->width || (unsigned)py>=c->height ||
            a->surface_depth[py*c->width+col]<=f) continue;
        uint32_t *p=&pixels[py*stride+col];
        /* A fixed grey drop vanishes into daylight mist. Lift the
           reflection smoothly with the brightness behind this pixel. */
        uint32_t glint=0xffa4b4bf;
        if (daylight) {
            unsigned luma=((*p>>16&255)+2*(*p>>8&255)+(*p&255))/4;
            unsigned lift=luma<=36 ? 0 : luma>=136 ? daylight : (luma-36)*daylight/100;
            glint=sky_mix(glint,0xffedf6ff,lift);
        }
        *p=sky_mix(*p,glint,alpha*(length-j)/length);
    }
}

static void water_glint(const App *a,const SceneCamera *c,uint32_t *pixels,unsigned stride,
                        double x,double y,double z,unsigned alpha,int length) {
    water_streak(a,c,pixels,stride,x,y,z,alpha,length,0);
}

static void ceiling_drips(const App *a,const SceneCamera *c,uint32_t *pixels,unsigned stride,double now,bool splash,bool decay) {
    for (int j=-6;j<=6;j++) for (int i=-6;i<=6;i++) {
        int x=(int)c->x+i,y=(int)c->y+j;
        unsigned n=sky_hash(x,y);
        if (n>55 || blocked(a,x,y)) continue;
        double age=fmod(now+n*.79,decay ? 1.8+.021*n : 3.8+.047*n);
        if (age>(decay ? 1.23 : splash ? .76 : .6)) continue;
        double u,v;
        seep_site(n,&u,&v);
        u+=x; v+=y;
        double fade=atm_unit((6-hypot(u-c->x,v-c->y))*.5);
        if (age>.6) {
            if (decay && fade>0) {
                double phase=(age-.6)/.63;
                for (int ring=0;ring<2;ring++) {
                    double p=phase-ring*.24;
                    if (p<=0) continue;
                    for (int q=0;q<44;q++) {
                        double angle=q*(2*PI/44);
                        water_glint(a,c,pixels,stride,u+.19*p*cos(angle),v+.19*p*sin(angle),
                                    .014,164*fade*(1-phase),2);
                    }
                }
            }
            if (age>.76) continue;
            double t=(age-.6)/.16;
            for (int d=-1;d<=1;d+=2)
                water_glint(a,c,pixels,stride,u+d*.066*t,v+d*.05*t,.011+.15*t*(1-t),(decay ? 192 : 74)*fade*(1-t),decay ? 4 : 2);
        } else if (fade>0) water_glint(a,c,pixels,stride,u,v,1.494-4.1*age*age,(decay ? 193 : 97)*fade,(decay ? 5 : 2)+(int)(age*7));
    }
}

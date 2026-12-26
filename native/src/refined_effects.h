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

static uint32_t weave_colour(unsigned spell) {
    switch (spell) {
    case SPELL_FIREBALL: case SPELL_BURNING_HANDS: case SPELL_SCORCHER:
    case SPELL_FLAME_ARROW: case SPELL_FLAME_STRIKE: return 0xff7321;
    case SPELL_ICE_KNIFE: case SPELL_CONE_COLD: case SPELL_ICE_STORM:
    case SPELL_FREEZING_SPHERE: return 0x64d6ff;
    case SPELL_LIGHTNING: return 0x908eff;
    case SPELL_MAGIC_MISSILE: return 0xbd71ff;
    case SPELL_CURE_LIGHT: case SPELL_CURE_SERIOUS: case SPELL_CURE_CRITICAL:
    case SPELL_HEAL: case SPELL_LAY_HANDS: case SPELL_TURN: case SPELL_BLESS:
    case SPELL_PRAYER: case SPELL_AID: return 0xffc054;
    default: return 0;
    }
}

static void weave_sources(App *a,const SceneCamera *c,Atmosphere *f,struct Air air) {
    unsigned level=refined_option(a,FX_WEAVE);
    if (!level || a->dialogue.stage!=DIALOGUE_CLOSED) return;
    float gain=level==2 ? .91f:.42f;
    SpellFx fx=a->spell_fx;
    uint32_t hue=weave_colour(fx.spell);
    if (fx.duration && hue && !fx.immune) {
        float t=atm_unit(fx.age/fx.duration);
        if (!campaign_aimed_spell(fx.spell)) {
            /* Let the pool rise into view under the party, without
               claiming a heal amount or confirming a turning result. */
            local_source(a,c,f,a->x+.38*cos(c->yaw),a->y+.38*sin(c->yaw),
                         .36f,1.53f*gain*sinf(PI*t),hue);
        } else if (fx.target<a->map.placement_count) {
            const GdPlacement *p=&a->map.placements[fx.target];
            float x=p->x_fixed/65536.f,y=p->y_fixed/65536.f;
            double sx,sy,scale;
            if (p->in_bounds && !p->hidden && scene_impact(&a->game,p,c,&sx,&sy,&scale) &&
                sx>=0 && sx<c->width && sy>=0 && sy<c->height && line_to_entity(a,x,y,16,false)) {
                /* spell_impact draws the resolved cast over a .32 flight.
                   Reproject its on-screen interpolation into view depth. */
                bool vertical=fx.spell==SPELL_FLAME_STRIKE || fx.spell==SPELL_ICE_STORM;
                float k=vertical ? 1 : atm_unit(t/.32f);
                float distance=hypotf(x-a->x,y-a->y);
                float q=k/(k+(1-k)*fmaxf(1,distance*.68f));
                float pulse=atm_unit(t*11)*atm_unit((1-t)*1.75f);
                float energy=(fx.spell==SPELL_FIREBALL?2.45f:1.55f)*gain*pulse;
                local_source(a,c,f,a->x+(x-a->x)*q,a->y+(y-a->y)*q,
                             vertical ? 1.24f : .45f+.32f*q,energy,hue);
            }
        }
    }
    if (a->enemy_fx.duration && a->enemy_fx.spell==SPELL_FIREBALL)
        local_source(a,c,f,a->x,a->y,.51f,gain*atm_unit(1-a->enemy_fx.age/a->enemy_fx.duration),0xff6321);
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
    uint32_t rgb=weave_colour(fx.spell);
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
static void water_glint(const App *a,const SceneCamera *c,uint32_t *pixels,unsigned stride,
                        double x,double y,double z,unsigned alpha,int length) {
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
        *p=sky_mix(*p,0xffa4b4bf,alpha*(length-j)/length);
    }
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

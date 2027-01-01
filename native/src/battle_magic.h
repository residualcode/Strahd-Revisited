/* Branches follow the visible bolt head. Each redraw uses the simulation
   clock only. The core stays steadily lit while the elbows change. */
static void arc_head(StrikeCanvas v,double time) {
    double phase=floor(time*13),x=0,y=0;
    for (int j=1;j<=13;j++) {
        double u=sin(phase*13+j*47)*(6+j*1.1)+sin(j*.32)*15;
        double h=j*8+4*sin(phase+j*17);
        strike_line(&v,x,y,u,h,6,0x528eff,.13);
        strike_line(&v,x,y,u,h,2.4,0x95c6ff,.58);
        strike_line(&v,x,y,u,h,.9,0xf6fdff,.98);
        if (j==3 || j==6 || j==10) {
            double b=u,k=h;
            for (int l=1;l<6;l++) {
                double tip=b+(j==6?-1:1)*(9+4*sin(l+phase));
                double z=k+7*sin(phase+l*12+j)+4;
                strike_line(&v,b,k,tip,z,2,0x5698ff,.28);
                strike_line(&v,b,k,tip,z,.7,0xe2f8ff,1-.13*l);
                b=tip;k=z;
            }
        }
        x=u;y=h;
    }
    strike_line(&v,-6,0,6,0,2,0xf2ffff,1);
}

/* The wave originates below the reticle. All sparks are deterministic,
   including the columns left behind when the actor is no longer visible. */
static void holy_wave(StrikeCanvas v,double t) {
    v.x=v.width*.5;
    v.y=v.height*.80;
    v.scale=v.height/384.;
    double alpha=sin(PI*t),r=28+520*t;
    for (unsigned j=1;j<=6;++j)
        spell_ring(v,r-4*j,.85,0xffad31,alpha*.3*(1-j/7.));
    spell_ring(v,r,.85,0xffdb72,alpha);
    spell_ring(v,r-6,.85,0xffef99,.6*alpha);
    for (unsigned j=0;j<39;++j) {
        double angle=PI*(1+(j+.5)/39),x=cos(angle),y=.85*sin(angle);
        double h=r*(.60+.34*((17*j)%19)/19.);
        strike_line(&v,x*h,y*h,x*r,y*r,1.3,0xffcf61,.6*alpha);
    }
    spell_ring(v,42,1,0xffd675,alpha);
    spell_ring(v,47,1,0xffe6a3,.65*alpha);
    for (unsigned j=0;j<16;++j) {
        double a=PI*j/8,x=cos(a),y=sin(a),h=j%2 ? 31 : 39;
        strike_line(&v,x*15,y*15,x*h,y*h,j%2 ? 1:2,0xffe499,alpha);
    }
    strike_line(&v,0,0,0,0,27,0xffb835,.42*alpha);
    strike_line(&v,0,0,0,0,13,0xfff9cd,alpha);
}

static void holy_sparks(StrikeCanvas v,double t) {
    double alpha=sin(PI*t);
    v.scale=fmax(.83,v.scale);
    strike_line(&v,0,-28,0,24,18,0xffaa15,.19*alpha);
    strike_line(&v,0,-54,0,35,2.1,0xffed94,.85*alpha);
    strike_line(&v,-18,0,18,0,1.8,0xfff3bd,.9*alpha);
    for (int j=0;j<32;++j) {
        double u=fmod(t+j*.414,1),x=sin(j*3.93)*(14+38*t),y=60-178*u;
        double k=sin(PI*u)*alpha;
        strike_line(&v,x,y,x,y+20,3.8,0xffa634,.27*k);
        strike_line(&v,x,y,x,y+10,1,0xffec8d,k);
        strike_line(&v,x-3,y,x+3,y,.9,0xffffff,k);
    }
    spell_ring(v,22+60*t,.3,0xffd158,alpha);
}

static void render_flights(App *a,StrikeCanvas v,const SceneCamera *camera,double time,bool classic) {
    unsigned lanes=a->trap.count;
    for (unsigned i=0;i<lanes+(classic ? 0 : a->bolt_count);++i) {
        if (i<lanes && !a->trap.timed[i] && (a->level==0 || a->level==6)) continue;
        const SpellFlight *shot=i<lanes ? NULL : &a->bolts[i-lanes];
        bool bolt=shot ? shot->spell!=SPELL_FIREBALL && shot->spell!=SPELL_FLAME_ARROW : a->trap.lightning[i];
        double x=shot ? shot->x : a->trap.x[i]/65536.,y=shot ? shot->y : a->trap.y[i]/65536.;
        bool catacomb_fire=!shot && !bolt && a->level==7 && a->game.game_id==GD_STRAHD;
        if (classic && !catacomb_fire) continue;
        if (!line_to_entity(a,x,y,catacomb_fire ? hypot(a->map.width,a->map.height) : 32,false)) continue;
        double dx=x-camera->x,dy=y-camera->y;
        double d=(dx*cos(camera->yaw)+dy*sin(camera->yaw)+camera->setback)*cos(camera->pitch);
        if (d<.1) continue;
        v.x=v.width*.5+camera->focal*(dx*sin(camera->yaw)-dy*cos(camera->yaw))/d;
        v.y=v.height*.5+scene_vertical_focal(camera)*tan(camera->pitch);
        if (classic) {
            /* The classic viewport doubles VGA rows. Draw a compact
               two-tone core without Enhanced trails or other spell FX. */
            v.scale=fmin(1.0,fmax(.08,1.15/d));
            strike_line(&v,0,-12,0,12,16,0xff5108,1);
            strike_line(&v,0,-6,0,6,9,0xffed81,1);
            continue;
        }
        v.scale=fmax(.3,fmin(2,2.1/d));
        unsigned kind=shot ? shot->spell : bolt ? SPELL_LIGHTNING : SPELL_FIREBALL;
        if (refined_option(a,FX_WEAVE) && kind==SPELL_LIGHTNING) {
            arc_head(v,effect(a,FX_MOTION) ? time : 0);
            continue;
        }
        if (refined_option(a,FX_WEAVE) && kind==SPELL_MAGIC_MISSILE) {
            strike_line(&v,0,0,0,0,17,0x9463f2,.29);
            strike_line(&v,0,0,0,0,8,0xd398ff,.83);
            strike_line(&v,0,0,0,0,4,0xffeeff,1);
            continue;
        }
        strike_line(&v,0,0,0,0,34,bolt ? 0x324fbd : 0xff3108,.24);
        strike_line(&v,0,0,0,0,21,bolt ? 0x70aaff : 0xff6515,.8);
        strike_line(&v,0,0,0,0,12,bolt ? 0xe1faff : 0xffed81,1);
        for (int j=0;j<11;++j) {
            double a=2*PI*j/11+time*5,r=22+6*sin(time*13+j);
            strike_line(&v,15*cos(a),15*sin(a),r*cos(a+.32),r*sin(a+.32),2,bolt ? 0x8edaff : 0xffb025,.85);
        }
    }
}

 /* Persistent bindings track the current sprite. Hostile shots use the
   actual projectile positions so that strafing moves them off the reticle. */
static void render_battle_magic(App *a,StrikeCanvas v,const SceneCamera *camera) {
    const NpcArea *area=active_npcs(a);
    bool opening=opening_encounter(a) && a->campaign.assassin_hp>0;
    unsigned count=opening ? 1 : area ? area->count : 0;
    double time=a->campaign.combat_tick*CAMPAIGN_TICK_SECONDS;
    if (a->eye.active) {
        StrikeCanvas iris=v;
        iris.x=v.width*.5; iris.y=v.height*.5;
        double r=v.height*.43;
        for (int j=0;j<28;++j) {
            double q=j*PI/14;
            double x=1.5*r*cos(q),y=r*sin(q);
            strike_line(&iris,x,y,x*1.04,y*1.04,1.3,0xbcfaff,.68);
        }
        spell_ring(iris,1.5*r,.667,0x68dfff,.52);
        spell_ring(iris,1.5*r+6,.667,0x9494ff,.36);
    }
    if (campaign_senses(&a->campaign,MAGE_LIGHT) || campaign_senses(&a->campaign,PRIEST_LIGHT)) {
        for (int i=0;i<32;++i) {
            double u=fmod(i*.618+time*.22,1),k=sin(PI*u);
            double x=v.width*(.5+.48*sin(2.4*i)) + 15*sin(time+i);
            double y=v.height*(1-.63*u);
            strike_line(&v,x,y,x,y,5*k,0xffab39,k*.24);
            strike_line(&v,x,y-2*k,x,y+2*k,1,0xffeda4,k*.85);
        }
    }
    bool wave=a->spell_fx.duration && a->spell_fx.spell==SPELL_TURN;
    double phase=wave ? a->spell_fx.age/a->spell_fx.duration : 0;
    if (a->spell_fx.duration && a->spell_fx.spell==SPELL_DEATH) {
        StrikeCanvas circle=v;
        circle.x=v.width*.5; circle.y=v.height*.58;
        double t=a->spell_fx.age/a->spell_fx.duration,alpha=sin(PI*t);
        for (int i=0;i<36;++i) {
            double angle=i*PI/18+t,r=(1-t)*310+20;
            double x=r*cos(angle),y=.62*r*sin(angle);
            strike_line(&circle,x,y,x*.75,y*.75,6,0x491885,.55*alpha);
            strike_line(&circle,x,y,x*.91,y*.91,1.5,0xe29aff,alpha);
        }
        spell_ring(circle,(1-t)*310+20,.62,0x9560ed,alpha);
        spell_ring(circle,(1-t)*310+25,.62,0xf3cbff,.68*alpha);
    }
    if (wave) {
        holy_wave(v,phase);
        for (unsigned j=0;j<a->banished_count;++j) {
            unsigned index=a->banished[j];
            if (index>=a->map.placement_count) continue;
            const GdPlacement *p=a->map.placements+index;
            if (line_to_entity(a,p->x_fixed/65536.,p->y_fixed/65536.,16,false)
                && scene_impact(&a->game,p,camera,&v.x,&v.y,&v.scale)) holy_sparks(v,phase);
        }
    }
    for (unsigned i=0;i<count;++i) {
        const NpcActor *actor=opening ? &a->opening_pose : area->actors+i;
        const GdPlacement *p=&a->map.placements[opening ? a->campaign.assassin : i];
        bool wail=p->type_id==15 && actor->phase==NPC_WINDUP;
        bool fire=actor->phase==NPC_RANGED_WINDUP;
        if ((!actor->turned && !actor->held && !actor->slowed && !wail && !fire) || p->hidden
            || !line_to_entity(a,p->x_fixed/65536.,p->y_fixed/65536.,16,false)
            || !scene_impact(&a->game,p,camera,&v.x,&v.y,&v.scale)) continue;
        if (actor->turned) {
            if (wave) holy_sparks(v,phase);
            StrikeCanvas mark=v;
            mark.scale=fmax(.68,v.scale);
            mark.y-=(56+4*sin(4*time))*mark.scale;
            for (int j=0;j<2;++j) {
                double y=j*10;
                strike_line(&mark,-11,y,0,y-8,2,0xffcf59,.95);
                strike_line(&mark,0,y-8,11,y,2,0xffef9e,.95);
            }
        }
        if (actor->held) {
            v.scale=fmax(.63,v.scale);
            for (int k=-1;k<=1;++k) {
                StrikeCanvas band=v;
                band.y+=(24*k+6*sin(3*time+k))*v.scale;
                spell_ring(band,48,.25,0x68f7e5,.82);
                spell_ring(band,51,.25,0x8abcff,.5);
                for (int j=0;j<4;++j) {
                    double a=j*PI/2+time+k;
                    double x=48*cos(a),y=12*sin(a);
                    strike_line(&band,x,y-5,x,y+5,1.5,0xeaffff,.95);
                }
            }
        }
        if (actor->slowed) {
            StrikeCanvas dial=v;
            dial.scale=fmax(.68,dial.scale);
            dial.y-=60*dial.scale;
            strike_line(&dial,0,0,0,0,21,0x231629,.68);
            spell_ring(dial,20,1,0xffbb52,.95);
            for (int j=0;j<12;++j) {
                double a=j*PI/6;
                strike_line(&dial,16*cos(a),16*sin(a),19*cos(a),19*sin(a),1.2,0xffdd94,1);
            }
            strike_line(&dial,0,0,0,-12,1,0xffef99,1);
            strike_line(&dial,0,0,13*cos(time),13*sin(time),1.6,0xffef99,1);
        }
        if (wail || fire) {
            v.scale=fmax(.9,v.scale);
            for (int j=0;j<3;++j) {
                double t=fmod(2*time+j/3.,1.);
                spell_ring(v,12+60*t,1,fire ? 0xff9631 : 0x82fff0,1-t);
            }
        }
    }
    render_flights(a,v,camera,time,false);
    if (a->enemy_fx.duration) {
        double t=a->enemy_fx.age/a->enemy_fx.duration;
        v.x=v.width*.5; v.y=v.height*.5; v.scale=1;
        for (int j=0;j<3;++j) {
            double r=t-j*.12;
            if (r>0) spell_ring(v,r*v.width*.76,.65,
                a->enemy_fx.spell==SPELL_FIREBALL ? 0xff7730 : 0x8fffea,1-t);
        }
    }
}

#ifndef MIST_FALLING_MOTES_H
#define MIST_FALLING_MOTES_H

/* Same projection and kernels as chimney smoke. Leaves and sparks can
   cross nearer sprites, so composite these against the finished depth. */
static MoteBatch air_particles(const App *a,const struct Air *air,const SceneCamera *c,
                               const Atmosphere *field) {
    MoteBatch r={.dx=cos(c->yaw),.dy=sin(c->yaw),.sine=sin(c->pitch),.cosine=cos(c->pitch)};
    if (!field->particles) return r;
    if (field->daybeam && air->dust) {
        for (unsigned k=0;k<19;k++) {
            float t=fmodf(.11f*air->seconds+k*.317f,1);
            float x=23.5f+.51f*t+.093f*sinf(k+6*t);
            float y=6.01f+1.79f*t;
            village_mote(&r,c,x,y,2.29f-1.68f*t+.102f*cosf(k*17),.012f,1.1f,
                         191*field->daybeam*sinf(t*PI),0xffe6decb);
        }
    }
    for (unsigned j=0;j<field->count;++j) {
        const AtmosLight *l=&field->lights[j];
        if (!field->lighting || l->radius2) continue;
        float x=c->x+l->forward*r.dx+l->right*r.dy;
        float y=c->y+l->forward*r.dy-l->right*r.dx;
        if (air->dust) {
            /* The source slot can change as the nearest lights reorder.
               Anchor phase to the actual fixture instead. */
            unsigned seed=sky_hash((unsigned)(x*8+.5f),(unsigned)(y*8+.5f));
            for (int i=0;i<6;i++) {
                unsigned h=sky_hash(seed,i);
                double age=air->seconds/(5.2+.013*h)+h*.009;
                float t=age-floor(age);
                float u=x+.24f*sinf(t*5+h),v=y+.23f*cosf(t*3+seed+i);
                if (u<0 || v<0 || blocked(a,(int)u,(int)v) ||
                    !light_cell(a,x,y,(int)u,(int)v,true)) continue;
                float alpha=88*sinf(t*PI)*atm_unit((6-l->forward)*.4f);
                village_mote(&r,c,u,v,.32f+.98f*t,.010f,1.3f,alpha,0xffe6c490);
            }
        }
        if (!l->fire) continue;
        double time=air->seconds*2.35;
        for (unsigned k=0;k<4;++k) {
            unsigned seed=sky_hash(((unsigned)time-k),a->level);
            if (seed<101) continue;
            float t=(time-floor(time)+k)*.25f;
            float side=.09f*sinf(t*8+seed);
            village_mote(&r,c,x+.38f*t*air->breeze+side,y+.12f*t+side,
                         (field->outside ? .29f : c->eye_height+l->up-.05f)+t*(.57f+.002f*seed),.025f,.79f+seed*.003f,
                         248*t*(1-t)*4*atm_unit((9-l->forward)*.35f),0xffffad55);
        }
    }
    if (!field->outside || party_in_combat(a) || a->level==25) return r;
    if (field->fall&SUN_ASH) {
        for (int j=-2;j<=2;j++) for (int i=-2;i<=2;i++) {
            int gx=(int)c->x/3+i,gy=(int)c->y/3+j;
            unsigned h=sky_hash(gx,gy);
            double age=air->seconds/(8+.017*h)+h*.19;
            float t=age-floor(age);
            float x=3*gx+2*t+.25f*sinf(t*13+h), y=3*gy+.35f+.008f*h;
            float fade=atm_unit((7-hypotf(x-c->x,y-c->y))*.5f);
            if (fade && x>=0 && y>=0 && map_walkable(&a->map,a->door_open,x,y,false))
                village_mote(&r,c,x,y,1.8f*(1-t),.012f,.63f,151*fade*sinf(t*PI),0xffb5ada4);
        }
        return r;
    }
    static const unsigned leaf[]={0x915b35,0x856139,0x695231,0x716631};
    for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
        int gx=(int)c->x/5+i,gy=(int)c->y/5+j;
        unsigned seed=sky_hash(gx+a->level,gy);
        double time=air->seconds/((field->fall&SUN_LITTER ? 8 : 11)+seed%9)+seed/256.;
        unsigned h=sky_hash(seed,(unsigned)time);
        float t=(time-floor(time))*(field->fall&SUN_LITTER ? 2.45 : 3.6);
        if (t>=1 || h<60) continue;
        float wave=sinf(15*t+h);
        float x=gx*5+.75f+(h%12)*.15f+2.35f*t*(.65f+.43f*air->breeze)+.11f*wave;
        float y=gy*5+.52f+(h%5)*.8f+t*air->cross+.13f*wave;
        float d=hypotf(x-c->x,y-c->y);
        if (d<1 || d>=10 || plane_patch(&a->map,(int)x,(int)y)<0 ||
            !map_walkable(&a->map,a->door_open,x,y,false)) continue;
        float alpha=atm_unit((10-d)*.5f)*atm_unit(d-1)*sinf(t*PI)*220;
        village_mote(&r,c,x,y,.06f+(1-t)*(1.56f+.002f*h)+wave*.04f,.039f,
                     .32f+.56f*fabsf(wave),alpha,roof_colour(leaf[h%4],1-.6f*air->darkness));
    }
    return r;
}

static void drifting_motes(const App *a,const struct Air *air,const SceneCamera *camera,
                           const Atmosphere *field,uint32_t *pixels,unsigned stride) {
    MoteBatch batch=air_particles(a,air,camera,field);
    if (!batch.visible) return;
    for (unsigned y=0;y<camera->height;++y)
        village_motes(&batch,camera,pixels+y*stride,a->surface_depth+y*camera->width,
                      y+.5f,scene_slope(camera,y+.5));
}
#endif

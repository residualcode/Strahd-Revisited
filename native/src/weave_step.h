static void light_pulse(App *a,unsigned spell,double x,double y,float gain) {
    if (a->profile!=PROFILE_ENHANCED || !radiance(spell).colour) return;
    Weave *w=&a->weave;
    if (w->count==WEAVE_PULSES) {
        memmove(w->pulse,w->pulse+1,(WEAVE_PULSES-1)*sizeof(*w->pulse));
        --w->count;
    }
    double dx=x-a->x,dy=y-a->y,d=hypot(dx,dy);
    w->pulse[w->count++]=(LightPulse){x,y,d>.01?dx/d:0,d>.01?dy/d:0,0,gain,spell};
}
static void age_lights(Weave *w,double dt) {
    unsigned n=0;
    for (unsigned i=0;i<w->count;i++) {
        LightPulse p=w->pulse[i];
        Radiance r=radiance(p.spell);
        p.age+=dt;
        if (p.age<r.attack+r.sustain+r.decay) w->pulse[n++]=p;
    }
    w->count=n;
}

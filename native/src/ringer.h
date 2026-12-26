#include "ringer_pixels.h"

/* A thin haft crosses a pixel footprint at an oblique angle. Look
   one native texel either side on the arm only. Retain the old index
   ramp without blending the face or filling holes in the wheels. */
static unsigned ringer_ink(unsigned pose,unsigned u,unsigned v) {
    unsigned ink=ringer_pixels[pose][v][u];
    if (u>=37 && v>=8 && v<=42) {
        unsigned across=SDL_max(ringer_pixels[pose][v-1][u],ringer_pixels[pose][v+1][u]);
        if (u<63) across=SDL_max(across,ringer_pixels[pose][v][u+1]);
        if (!ink && across>=9 && across<=19) ink=across-1;
        if (ink>=8 && ink<=19 && across>=10 && across<=19) ink=SDL_max(ink,across);
    }
    if (!ink) return 0;
    if (v>=11 && v<27 && u>=17 && u<32) {
        if (v<17) return ink>=11 ? ink+2 : ink;
        /* The mask rotates out of the stack's shadow. Exposed cheek
           planes broaden toward the road, with the sockets recessed. */
        if (pose<8) return ink>8 ? ink-3 : ink;
        unsigned turn=pose-7;
        unsigned edge=turn==1 ? 27 : turn==2 ? 24 : turn==3 ? 22 : 21;
        if (u<edge || v<19 || v>25) return ink;
        if (v<=20 && ink<10) return ink; /* visor and eye slits */
        /* Sample within a cheek instead of letting one dark casting
           seam erase it at a steep angle. Keep the native index ramp. */
        if (v>=21 && v<=24 && u<31 && ink>=8) {
            unsigned near=ringer_pixels[pose][v][u+1];
            if (near>ink && near<=21) ink=(ink+near+1)/2;
        }
        if (ink<9) return ink;
        unsigned step=turn==1 ? 1 : turn==2 ? 4 : 6;
        return SDL_min(22u,ink+step);
    }
    bool tool=u>=37 && v<=42;
    if (tool && ink>=8 && ink<10) return ink+4;
    if (ink>=5 && ink<=10 && v>33) return ink-3;
    if (ink<10 || ink>21) return ink;
    bool high=v<34 || (v>=59 && v<76);
    return SDL_min(19u,ink+(tool ? 6 : high ? 3 : 1));
}

/* Arm keyed to contact, with an extended hold at the top. */
static unsigned ringer_pose(double t,int gaze) {
    if (t>=RINGER_TURN && gaze) {
        unsigned step=1+(unsigned)((t-RINGER_TURN)*(gaze-1)/(RINGER_HOLD-RINGER_TURN));
        return 7+SDL_min(step,(unsigned)gaze);
    }
    if (t>=44.75) return 0;
    double phase=t<0 ? 4+t : fmod(t,4);
    if (phase<.14) return 6;
    if (phase<.40) return 7;
    if (phase<.75) return 1;
    if (phase<3.03) return 0;
    if (phase<3.25) return 1;
    if (phase<3.44) return 2;
    if (phase<3.75) return 3;
    return phase<3.90 ? 4 : 5;
}

static void draw_ringer(const App *a,RoofFrame *r,const SceneCamera *c,float *swing,float *clapper) {
    double t=a->campaign.hour_elapsed;
    if (a->campaign.hour==23 && t>=59) t-=60;
    else if (a->campaign.hour || !a->ringer.active || t>=RINGER_END) return;
    if (t>=0 && t<RINGER_TURN) {
        float s=fmod(t,4);
        /* Preserve the contact point until the tool begins to recoil.
           Two slow, damped swings about the hanger. */
        s=fmaxf(0,s-.14f);
        float stop=t>=44 ? RINGER_TURN-44-.14f : 3.86f;
        float envelope=expf(-.85f*s)*fminf(1,(stop-s)*3);
        *swing=-.18f*sinf(s*3.25f)*envelope;
        float lag=fmaxf(0,s-.095f);
        *clapper=-.265f*sinf(lag*4.9f)*envelope;
    }
    if (c->y<=RINGER_Y) return;
    double retreat=a->ringer.gaze ? RINGER_RETREAT : RINGER_TURN;
    float cover=t<0 ? fmaxf(0,-t*1.6f-.6f) : fmaxf(0,(t-retreat)/(RINGER_END-RINGER_RETREAT));
    if (cover>=1) return;
    /* Roll back toward the east jamb. Travel in whole native pixels
       and sink into the recess shade. The tyres stay on the sill. */
    float x=SAXON_X+RINGER_UNIT*(62.5f+floorf(6*cover));
    float z=19.47f+121*RINGER_UNIT;
    RoofFace figure={.material=RINGER,.shade=.93f*(1-cover),.age=ringer_pose(t,a->ringer.gaze)};
#define RINGER_VERTEX(u,v) (RoofVertex){x-(u)*RINGER_UNIT,RINGER_Y+(25-(u))*RINGER_SKEW-.16f*cover,z-(v)*RINGER_UNIT,u,v}
    roof_face(r,c,figure,RINGER_VERTEX(0,0),RINGER_VERTEX(64,0),
              RINGER_VERTEX(64,121),RINGER_VERTEX(0,121));
#undef RINGER_VERTEX
}

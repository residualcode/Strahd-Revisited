/* The square porch on Old Church Grounds spans x=21..26, y=41..46.
   Its door at (23,46) leads to the main floor on map 1. */
/* The facade is viewed along -Y. Screen right is -X. The shaft occupies
   the final 4.5 cells of the west wall, entirely over original masonry. */
#define SAXON_X 20.25f
#define SAXON_Y 39.75f
enum { CHURCH_GROUNDS=18, BELL_X=24, BELL_Y=44 };

static bool church_refinement(void) {
    const char *v=SDL_getenv("MIST_CHURCH_REFINEMENT");
    return !v || strcmp(v,"0");
}

static bool church_enabled(const App *a) {
    if (!a->campaign.active || a->game.game_id!=GD_STRAHD ||
        effect(a,FX_OUTDOORS)!=2 || effect(a,FX_CHAPEL)==2) return false;
    const char *switch_value=SDL_getenv("MIST_CHURCH");
    return !switch_value || strcmp(switch_value,"0");
}

/* Presentation only. The clock always advances exactly once, including
   when playback is disabled. A change of mode cancels the old sequence. */
static unsigned midnight_mode(const App *a) {
    return church_enabled(a) && effect(a,FX_AIR)!=2 ? effect(a,FX_BELL) : BELL_OFF;
}

static void midnight_cancel(App *a) {
    a->ringer=(struct Ringer){0};
    a->audio.bell.ticks=0;
    a->audio.bell.remaining=0;
    a->audio.bell.tails=0;
}

static void midnight_sync(App *a) {
    unsigned mode=midnight_mode(a);
    if (mode==BELL_OFF || a->ringer.mode!=mode) midnight_cancel(a);
    if (!effect(a,FX_MOTION) || a->level!=CHURCH_GROUNDS)
        a->audio.bell.ticks=0;
}

/* Only the two outdoor maps have a common bearing. Their reciprocal
   east-west exits are (78,50) and (1,116), with zero heading rotation.
   Use area sends for interiors with separate coordinate systems. */
static void midnight_sound(App *a,bool strike) {
    Audio *audio=&a->audio;
    struct Bell *b=&audio->bell;
    if (!b->count || !audio->enabled || !audio->enhanced || !audio->effects_volume ||
        audio->effects_muted || midnight_mode(a)==BELL_OFF) {
        b->remaining=0;
        return;
    }
    float gain=0,pan=0,filter=.14f;
    switch (a->level) {
    case CHURCH_GROUNDS:
    case 11: {
        bool offset=church_refinement();
        double x=offset ? SAXON_X : BELL_X,y=offset ? SAXON_Y : BELL_Y;
        if (a->level==11) { x+=1-78; y+=116-50; }
        double distance=hypot(x-a->x,y-a->y);
        gain=.44f/sqrt(1+distance*distance/(31*31));
        filter=.87f/(1+.012f*distance);
        pan=.0032f*lateral(a,x,y)*SDL_min(audio->stereo_width,100u)/100;
        break;
    }
    case 1: gain=.25f; filter=.26f; break; /* Church nave */
    case 8: gain=.12f; filter=.38f; break; /* Adjoining cemetery */
    case 10: gain=.047f; break;            /* Village houses */
    case VISTANI_TAVERN_LEVEL: gain=.036f; break;
    case 21: gain=.031f; break;            /* Mansion */
    default: break;
    }
    b->target=gain*(effect(a,FX_AIR)==1 ? .7f : 1.f);
    b->direction=pan;
    b->cutoff=filter;
    if (strike && gain>0) {
        b->tails=midnight_mode(a)==BELL_WATCHER && b->remaining ? SDL_min(3u,(unsigned)(a->campaign.hour_elapsed/4)) : 0;
        b->remaining=b->count;
        b->gain=b->target;
        b->pan=pan;
        b->filter=filter;
        b->low=0;
    }
}

/* The sound bow and the blunt edge meet at the outer edge of column 63, row 28.
   Keep the axle grounded and the same projection for every observer. */
#define RINGER_UNIT .024f
#define RINGER_TURN 47.15
#define RINGER_HOLD 49.05
#define RINGER_RETREAT 53.45
#define RINGER_END 56.0
#define RINGER_SKEW .0078f
#define RINGER_Y (SAXON_Y+1.03f+37.5f*RINGER_SKEW)
#define RINGER_X (SAXON_X+37.5f*RINGER_UNIT)
#define RINGER_Z (19.47f+100*RINGER_UNIT)
#define BELL_OFFSET_X (-.4439f)
#define BELL_OFFSET_Y .30f
#define BELL_PIVOT (19.47f+93*RINGER_UNIT+1.43f)

/* At the end of the pause only, project the mask into the last world
   depth buffer. Require a positive match, including through the arch.
   A missing frame, remote eye or hidden face cannot elicit a turn. */
static int ringer_observer(const App *a) {
    if (a->level!=CHURCH_GROUNDS || !a->wall_depth || a->eye.active ||
        !church_enabled(a) || !church_refinement() || !effect(a,FX_MOTION) ||
        a->y<=SAXON_Y+1.64 || hypot(a->x-RINGER_X,a->y-RINGER_Y)>23) return 0;
    SceneCamera c=world_camera(a);
    double x=RINGER_X-c.x, y=RINGER_Y-c.y, z=RINGER_Z-c.eye_height;
    double dx=cos(c.yaw), dy=sin(c.yaw), f=x*dx+y*dy;
    double d=f*cos(c.pitch)+z*sin(c.pitch);
    if (d<=0 || f<=0 || fabs(x)>-.65*y) return 0;
    int u=(int)(c.width*.5+c.focal*(x*dy-y*dx)/d);
    int v=(int)(c.height*.5-scene_vertical_focal(&c)*(z*cos(c.pitch)-f*sin(c.pitch))/d);
    if (u<1 || u+1>=(int)c.width || v<1 || v+1>=(int)c.height) return 0;
    int hits=0;
    for (int j=v-1;j<=v+1;j++) {
        double forward=scene_slope(&c,j+.5).forward;
        for (int i=u-1;i<=u+1;i++) {
            double across=(i+.5-c.width*.5)/(c.focal*forward);
            double tilt=RINGER_SKEW/RINGER_UNIT;
            double ray=dy-dx*across-tilt*(dx+dy*across);
            float actual=a->wall_depth[j*c.width+i];
            if (ray<-.1 && fabs(actual-(y-tilt*x)/ray)<.018) hits++;
        }
    }
    return hits<2 ? 0 : x>3 ? 2 : x< -1.5 ? 4 : 3;
}

static void advance_exploration_clock(App *a,double seconds) {
    unsigned before=a->campaign.hour;
    double prev=a->campaign.hour_elapsed;
    campaign_advance_time(&a->campaign,seconds);
    observe_moon(a);
    struct Ringer *r=&a->ringer;
    double t=a->campaign.hour_elapsed;
    bool ordinary=seconds>0 && seconds<=.05 && !a->camp.active && !a->scene_enabled &&
                  a->profile==PROFILE_ENHANCED && a->campaign.arrived;
    midnight_sync(a);
    unsigned mode=midnight_mode(a);
    if (!ordinary || mode==BELL_OFF) {
        midnight_cancel(a);
        return;
    }
    if (mode==BELL_SOLITARY) {
        if (before==23 && !a->campaign.hour) {
            r->mode=mode;
            midnight_sound(a,true);
        }
        return;
    }
    if (a->campaign.hour) {
        r->active=false;
        if (ordinary && a->campaign.hour==23 && before==23 && prev<59 && t>=59 &&
            a->level==CHURCH_GROUNDS && effect(a,FX_MOTION) && a->audio.enabled && church_enabled(a) &&
            church_refinement() && effect(a,FX_AIR)!=2) {
            double distance=hypot(a->x-RINGER_X,a->y-RINGER_Y);
            if (distance<24) {
                a->audio.bell.detent=false;
                a->audio.bell.ticks=AUDIO_RATE;
                a->audio.bell.mechanism=(24-distance)*.061f;
            }
        }
        return;
    }
    /* Rest and load have no ordinary 23 -> 0 edge. Discard discontinuities
       instead of replaying missed strokes, even within the same hour. */
    if (before==23) {
        *r=(struct Ringer){.active=true,.clock=t};
        midnight_sound(a,true);
    } else if (r->active) {
        if (fabs(r->clock-prev)>1e-6) { midnight_cancel(a); return; }
        if (t>=RINGER_END) { r->active=false; return; }
        if (t<48 && (int)(prev/4)!=(int)(t/4)) midnight_sound(a,true);
        if (prev<RINGER_TURN && t>=RINGER_TURN) {
            r->gaze=ringer_observer(a);
            /* Only the committed turn works the neck detent. */
            if (r->gaze && a->audio.enabled && effect(a,FX_AIR)!=2) {
                struct Bell *bell=&a->audio.bell;
                double distance=hypot(a->x-RINGER_X,a->y-RINGER_Y);
                bell->mechanism=SDL_clamp((24-distance)*.095,0.,.78);
                bell->ticks=AUDIO_RATE/3;
                bell->detent=true;
            }
        }
        r->clock=t;
    }
}

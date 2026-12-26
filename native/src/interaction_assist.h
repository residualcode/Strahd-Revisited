/* Enhanced only. DOS wall switches are type 2 event cells. There can
   be just one candidate on a given wall face. Never snap to another
   cell, the back of a corner, or another layer of the scene. */
static bool improved_controls(const App *a) {
    return a->profile==PROFILE_ENHANCED && a->graphics.value[FX_ASSIST]!=ASSIST_ORIGINAL
        && !a->campaign.cursor_item && !a->pending_spell && !a->eye.active
        && a->campaign.active && a->view==EXPLORE && !a->inventory_open
        && !a->spellbook_open && !a->help && a->pause.mode==PAUSE_CLOSED
        && a->dialogue.stage==DIALOGUE_CLOSED && a->slots.mode==SLOTS_CLOSED
        && campaign_party_alive(&a->campaign);
}

typedef struct {
    const GdCellEvent *event;
    int side;
    bool exact;
} ControlFace;

static ControlFace control_face(App *a, const SceneCamera *c, double x, double y) {
    if (x<0 || y<0 || x>=c->width || y>=c->height) return (ControlFace){0};
    SceneSlope slope=scene_slope(c,y);
    if (slope.forward<=0) return (ControlFace){0};
    double off=(x-c->width/2)/c->focal, dx=cos(c->yaw), dy=sin(c->yaw);
    double rx=dx*slope.forward+dy*off, ry=dy*slope.forward-dx*off;
    double reach=SWITCH_REACH+c->setback;
    RayHit hit;
    if (!cast_ray_from(a,c->x,c->y,rx,ry,wall_ray_limit(c,slope,reach/slope.forward),
                       false,0,false,&hit) || hit.door>=0 || hit.distance*slope.forward>=reach ||
        (a->map.cells[hit.y*a->map.width+hit.x]&0x800)) return (ControlFace){0};
    const GdCellEvent *event=gd_cell_event(&a->map,hit.x,hit.y);
    double z=c->eye_height+slope.rise*hit.distance;
    if (!event || event->raw[0]!=2 || !(event->raw[1]&4) || z<=0 || z>WALL_HEIGHT)
        return (ControlFace){0};
    return (ControlFace){event,hit.side,switch_hit(a,event,wall_resource(a,&hit,false),
            wall_column(&hit,rx,ry),(unsigned)((WALL_HEIGHT-z)*128/WALL_HEIGHT))};
}

static const GdCellEvent *control_at(App *a,double x,double y,bool centered,bool allow_margin) {
    if (!improved_controls(a)) return NULL;
    SceneCamera c=world_camera(a);
    ControlFace face=control_face(a,&c,x,y);
    if (!face.event || ((!allow_margin || a->graphics.value[FX_ASSIST]==ASSIST_EXACT) && !face.exact)) return NULL;
    CrosshairTarget direct=point_target(a,c,x,y,INTERACT_REACH,true,centered);
    if (direct.sprite.kind!=SCENE_HIT_NONE || direct.door>=0 || direct.sign) return NULL;
    if (face.exact || direct.wall_switch)
        return direct.wall_switch==face.event ? face.event : NULL;
    /* Three original logical pixels. Only on a deliberate activation.
       Sample inside out. The original picker rechecks depth and opaque
       sprite pixels at the candidate. A miss cannot cross a face seam. */
    if (scene_pick_at(&a->scene,a->level,&c,&a->game,a->hide_original_entities ? NULL : &a->map,
                      SWITCH_REACH+c.setback,x,y).kind!=SCENE_HIT_NONE) return NULL;
    int radius=(int)round(3*c.width/256.0);
    for (int r=1;r<=radius;r++) {
        for (int j=-r;j<=r;j++) {
            int k=(int)floor(sqrt((double)(r*r-j*j)));
            for (int i=-k;i<=k;i+=k ? 2*k : 1) {
                double u=x+i,v=y+j;
                ControlFace near=control_face(a,&c,u,v);
                if (near.event!=face.event || near.side!=face.side || !near.exact) continue;
                CrosshairTarget hit=point_target(a,c,u,v,INTERACT_REACH,true,false);
                if (hit.wall_switch==face.event && hit.door<0 && hit.sprite.kind==SCENE_HIT_NONE)
                    return face.event;
            }
        }
    }
    return NULL;
}

static const GdCellEvent *center_control(App *a,CrosshairTarget exact) {
    if (exact.wall_switch || exact.door>=0 || exact.sprite.kind!=SCENE_HIT_NONE || exact.sign)
        return exact.wall_switch;
    Viewport v=world_viewport(a);
    return control_at(a,v.w/2+.5,v.h/2+.5,true,true);
}

static void control_hover(App *a) {
    if (a->captured || a->pointer_outside || !improved_controls(a)) return;
    Viewport v=world_viewport(a);
    int x=(int)a->pointer_x,y=(int)a->pointer_y;
    if (control_at(a,x-v.x+.5,y-v.y+.5,false,false)) {
        /* Same muted gold as the interactive crosshair. No halo on a miss. */
        box(a,x-3,y,7,1,0xffeeb554u);
        box(a,x,y-3,1,7,0xffeeb554u);
    }
}

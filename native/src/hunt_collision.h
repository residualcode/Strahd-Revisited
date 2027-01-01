/* Side-effect free equivalent of the solid actors used by npc_occupies.
   The final step is still admitted by move_npc_to. Never probe a switch
   or ask a door to open while planning. */
static unsigned hunt_blocks(App *a,unsigned self,double x,double y,bool visible) {
    NpcArea *area=active_npcs(a);
    unsigned count=0;
    for (unsigned i=0;i<area->count;i++) {
        if (i==self) continue;
        const NpcActor *n=area->actors+i;
        const GdPlacement *p=a->map.placements+i;
        bool barrier=a->level==12 && p->type_id==78;
        bool solid=(barrier || (a->level==5 && p->type_id==61)) && !p->hidden && p->in_bounds;
        if (!solid && !live_npc_target(a,i)) continue;
        double u=(solid?p->x_fixed:n->x_fixed)/65536.,v=(solid?p->y_fixed:n->y_fixed)/65536.;
        if (fabs(x-u)>8 || fabs(y-v)>8) continue;
        double r=((solid && barrier ? 65535:n->def.radius)+1000u)/65536.;
        a->hunt.blocks[count++]=(HuntBox){u,v,r};
    }
    if (visible) a->hunt.blocks[count++]=(HuntBox){a->x,a->y,DOOR_PLAYER_CLEARANCE};
    return count;
}

/* Cardinal swept square. For diagonal native headings require the full
   bounding rectangle too, including both orthogonal corner clearances. */
static bool hunt_clear(const HuntState *h,unsigned count,double x,double y,double u,double v) {
    double left=fmin(x,u),right=fmax(x,u),top=fmin(y,v),bottom=fmax(y,v);
    for (unsigned i=0;i<count;i++) {
        const HuntBox *b=h->blocks+i;
        if (b->x>=left-b->r && b->x<=right+b->r && b->y>=top-b->r && b->y<=bottom+b->r) return false;
    }
    return true;
}

static bool hunt_segment(const App *a,unsigned count,double x,double y,double u,double v) {
    if (!map_walkable(&a->map,a->door_open,u,v,false)) return false;
    /* Each component spans at most one tile. For a cardinal edge the
       walkable start and end cover every cell touched by the footprint. */
    if (x!=u && y!=v && (!map_walkable(&a->map,a->door_open,x,v,false) ||
                          !map_walkable(&a->map,a->door_open,u,y,false))) return false;
    return hunt_clear(&a->hunt,count,x,y,u,v);
}

/* No attack through a creature between the two combatants. */
static bool hunt_melee_lane(const App *a,unsigned self,double x,double y) {
    NpcArea *area=active_npcs(a);
    double dx=a->x-x,dy=a->y-y,d=dx*dx+dy*dy;
    if (d==0) return true;
    for (unsigned i=0;i<area->count;i++) {
        if (i==self || !live_npc_target(a,i)) continue;
        const NpcActor *n=area->actors+i;
        double u=n->x_fixed/65536.-x,v=n->y_fixed/65536.-y,t=(u*dx+v*dy)/d;
        if (t>0 && t<1 && hypot(u-t*dx,v-t*dy)<=n->def.radius/65536.) return false;
    }
    return true;
}

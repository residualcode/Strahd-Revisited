/* Private to the existing shared melee movement opportunity. */
#include "hunt_eligible.h"
#include "hunt_collision.h"
#include "hunt_perception.h"

static const int hunt_dx[4]={0,1,0,-1},hunt_dy[4]={1,0,-1,0};

/* All eligible stock moving poses have the same cardinal distance.
   Breadth-first search on that exact lattice preserves off-centre
   starting positions, narrow lanes and the original gait. */
static bool hunt_plan(App *a,HuntTrack *t,unsigned count,double x,double y,double step) {
    HuntState *h=&a->hunt;
    if (t->retry) return false;
    if (!t->reserved) {
        if (!h->remaining) { t->pending=true; return false; }
        --h->remaining;
    }
    t->reserved=t->pending=false;
    t->retry=4;
    int start=HUNT_CELLS/2,head=0,tail=1,best=start;
    double gx=t->x/65536.,gy=t->y/65536.,initial=fabs(gx-x)+fabs(gy-y),score=initial;
    int radius=t->grid?6:HUNT_RADIUS;
    int limit=(int)ceil((initial+6)/step);
    if (limit>HUNT_PATH) limit=HUNT_PATH;
    memset(h->back,0,sizeof h->back);
    h->back[start]=255;
    h->queue[0]=start;
    int depth=0,end=1;
    while (head<tail && head<HUNT_LIMIT) {
        if (head==end) { end=tail; ++depth; }
        int cell=h->queue[head++];
        int col=cell%HUNT_SIDE-HUNT_RADIUS,row=cell/HUNT_SIDE-HUNT_RADIUS;
        double u=x+col*step,v=y+row*step;
        double distance=fabs(gx-u)+fabs(gy-v);
        if (distance<score) { score=distance; best=cell; }
        double near=t->visible ? 1.15 : .5;
        if (cell!=start && fabs(gx-u)<=near && fabs(gy-v)<=near &&
            (!t->visible || (line_to_entity(a,u,v,2,false) && hunt_clear(h,count-1,u,v,gx,gy)))) {
            best=cell;
            break;
        }
        if (depth>=limit) continue;
        for (int j=0;j<4;j++) {
            /* Stable preference toward the target, then both sides. */
            int first=fabs(gx-u)>=fabs(gy-v) ? (gx>u?1:3) : (gy>v?0:2);
            int k=(first+(int[]){0,1,3,2}[j])&3;
            int dc=hunt_dx[k],dr=hunt_dy[k];
            if (abs(col+dc)>radius || abs(row+dr)>radius) continue;
            int next=cell+dr*HUNT_SIDE+dc;
            if (h->back[next]) continue;
            if (!hunt_segment(a,count,u,v,u+dc*step,v+dr*step)) continue;
            h->back[next]=k+1;
            h->queue[tail++]=next;
        }
    }
#ifdef HUNT_DIAGNOSTICS
    ++h->searches; h->visited+=head;
    if ((unsigned)head>h->largest) h->largest=head;
#endif
    t->next=t->length=0;
    if (best==start) {
        t->retry=10;
#ifdef HUNT_DIAGNOSTICS
        ++h->failed;
#endif
        return false;
    }
    while (best!=start) {
        int k=h->back[best]-1;
        t->path[t->length++]=2*k;
        best-=hunt_dy[k]*HUNT_SIDE+hunt_dx[k];
    }
    t->next=t->length;
    return true;
}

static bool hunt_turn(NpcActor *n,unsigned heading) {
    unsigned turn=(heading+8-n->heading)&7;
    if (!turn) return false;
    n->heading=(n->heading+(turn<=4?1:7))&7;
    return true;
}

static bool hunt_step(App *a,NpcActor *n,unsigned i,HuntTrack *t,unsigned count,
                      unsigned dir,double x,double y,bool planned) {
    int dx,dy;
    encounter_vector(dir,n->def.step[n->gait],t->grid,&dx,&dy);
    double u=x+dx/65536.,v=y+dy/65536.;
    if (!hunt_segment(a,count,x,y,u,v)) {
        /* Only the original forward attempt may probe a manual door.
           The native blocked branch cannot translate the actor. */
        if (!planned && dir==n->heading && (n->def.movement_flags&0x40) &&
            !map_walkable(&a->map,a->door_open,u,v,false))
            pursuit_stride(a,n,i,dir);
        return false;
    }
    if (!planned) {
        double gx=t->x/65536.,gy=t->y/65536.;
        if (fabs(u-gx)+fabs(v-gy)>=fabs(x-gx)+fabs(y-gy)) return false;
    }
    /* A hidden party is never a route input. Check physical clearance at
       commit, including the complete swept segment for grid strides. */
    HuntBox party={a->x,a->y,DOOR_PLAYER_CLEARANCE};
    if (!t->visible) {
        a->hunt.blocks[count]=party;
        if (!hunt_clear(&a->hunt,count+1,x,y,u,v)) return false;
    }
    return pursuit_stride(a,n,i,dir);
}

/* A step parallel to a wall preserves any overlap at the starting
   edge. Pull that edge just inside the current tile, then let normal
   pursuit resume on the next action. The upper edge is exclusive.
   Moving inward never adds a new tile to the starting footprint. */
static double hunt_inset(double axis) {
    double lo=floor(axis)+PLAYER_RADIUS;
    double hi=floor(axis)+1-PLAYER_RADIUS-1./65536.;
    return fmax(lo,fmin(hi,axis));
}

static void hunt_recover(App *a,NpcActor *n,unsigned i,unsigned count,
                         double x,double y,double stride) {
    double u=hunt_inset(x),v=hunt_inset(y);
    /* Prefer a single axis. At a corner both may need clearance. */
    if (map_walkable(&a->map,a->door_open,u,y,false)) v=y;
    else if (map_walkable(&a->map,a->door_open,x,v,false)) u=x;
    if (hypot(u-x,v-y)>stride || !map_walkable(&a->map,a->door_open,u,v,false)
        || !hunt_clear(&a->hunt,count,x,y,u,v)) return;
    move_npc_to(a,n,i,n->heading,u,v);
}

static void hunt_move(App *a,NpcActor *n,unsigned i,HuntTrack *t,double x,double y) {
    int dx=(t->x>>16)-(int)x,dy=(t->y>>16)-(int)y;
    unsigned heading=npc_pursuit_heading(dx,dy,n->heading,0);
    bool adjacent=t->visible && abs(dx)<=1 && abs(dy)<=1 && hunt_melee_lane(a,i,x,y);
    bool pose=t->grid ? (n->gait&1)!=0 : !n->def.step[n->gait];
    /* Some saved placements have a clear centre but overlap a wall
       at the rear (crypt 4, Pyre). Never plan from an invalid footprint.
       Keep normal facing and melee checks for a visible party. */
    bool clipped=!map_walkable(&a->map,a->door_open,x,y,false);
    if (clipped) {
        t->next=t->stalled=0;
        t->pending=false;
        if (!t->visible || blocked(a,(int)x,(int)y)) return;
        /* The first aligned rank normally preserves facing. Here we
           need the rank along the open corridor, even after a turn. */
        if (!dx || !dy) heading=npc_pursuit_heading(dx,dy,n->heading,1);
    }
    bool in_range=adjacent && fabs(a->x-x)<=NPC_MELEE_RANGE && fabs(a->y-y)<=NPC_MELEE_RANGE;
    if (in_range) { t->next=t->stalled=0; t->pending=false; }
    if (!t->next && hunt_turn(n,heading)) return;
    if (in_range) n->phase=NPC_WINDUP;
    if (clipped) {
        /* Prefer an ordinary straight stride. Never use an obstruction
           from another actor or the party as a reason to sidestep. */
        if (pose) {
            n->gait=(n->gait+1)%n->def.walk_frames;
            return;
        }
        if ((heading&1) || (!dx && !dy)) return;
        int sx,sy;
        encounter_vector(heading,n->def.step[n->gait],t->grid,&sx,&sy);
        double u=x+sx/65536.,v=y+sy/65536.;
        unsigned count=hunt_blocks(a,i,x,y,true);
        if (!map_walkable(&a->map,a->door_open,u,v,false)) {
            hunt_recover(a,n,i,count,x,y,(abs(sx)+abs(sy))/65536.);
        } else if (hunt_clear(&a->hunt,count,x,y,u,v) && pursuit_stride(a,n,i,heading) && adjacent) {
            n->phase=NPC_WINDUP;
        }
        return;
    }
    if (pose) {
        if (adjacent) n->phase=NPC_WINDUP;
        pursuit_stride(a,n,i,n->heading);
        return;
    }
    unsigned count=hunt_blocks(a,i,x,y,t->visible);
    if (!t->next) {
        for (unsigned rank=0;rank<4;rank++) {
            unsigned dir=rank ? npc_pursuit_heading(dx,dy,heading,rank) : heading;
            if (hunt_step(a,n,i,t,count,dir,x,y,false)) {
                if (adjacent) n->phase=NPC_WINDUP;
                t->stalled=0; t->pending=false;
                return;
            }
        }
        if (in_range || ++t->stalled<2) return;
        t->stalled=2;
        double step=t->grid?1.:(n->def.step[n->gait]-1)/65536.;
        if (!hunt_plan(a,t,count,x,y,step)) return;
    }
    unsigned dir=t->path[t->next-1];
    if (hunt_turn(n,dir)) return;
    if (!hunt_step(a,n,i,t,count,dir,x,y,true)) {
        t->next=0;
        return;
    }
#ifdef HUNT_DIAGNOSTICS
    if (t->next<t->length) ++a->hunt.reused;
    ++a->hunt.strides;
#endif
    if (!--t->next) t->stalled=0;
}

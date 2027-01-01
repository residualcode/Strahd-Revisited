/* Do not serialize awareness of a destination. Age it in encounter ticks,
   including attack and recovery waits, never in presentation frames. */
static void hunt_tick(App *a,const NpcArea *area) {
    HuntState *h=&a->hunt;
    h->remaining=HUNT_BUDGET;
    unsigned start=h->cursor, count=area->count;
    if (!count || count>HUNT_ACTORS) return;
    for (unsigned k=0;k<count;k++) {
        unsigned i=(start+k)%count;
        HuntTrack *t=h->tracks+i;
        if (!t->life) continue;
        const NpcActor *n=area->actors+i;
        if (!--t->life || !live_npc_target(a,i) || !n->awake || n->turned ||
            t->record!=n->record_offset || t->type!=a->map.placements[i].type_id ||
            t->grid!=a->classic_travel.discrete) {
            *t=(HuntTrack){0};
            continue;
        }
        if (t->retry) --t->retry;
        t->reserved=false;
        if (t->pending && !n->wait && h->remaining) {
            t->reserved=true;
            --h->remaining;
            h->cursor=(i+1)%count;
        }
    }
}

/* Both sight and a hit give the monster a specific destination. Only
   sight can update that destination as the party moves out of cover. */
static void hunt_remember(App *a,HuntTrack *t,const NpcActor *n,unsigned type,double x,double y) {
    int32_t u=(int32_t)llround(x*65536),v=(int32_t)llround(y*65536);
    if (!t->life || (t->x>>16)!=(u>>16) || (t->y>>16)!=(v>>16)) {
        t->next=t->length=t->retry=t->stalled=0;
        t->pending=false;
    }
    t->x=u; t->y=v;
    t->record=n->record_offset; t->type=type;
    t->life=HUNT_MEMORY;
    t->grid=a->classic_travel.discrete;
}

/* Party attacks only. Keep the launch point through flight and hit
   recovery. Traps, misses and attacks on other creatures give no lead. */
static void hunt_hit(App *a,unsigned i,double x,double y) {
    if (!hunt_enabled(a) || !live_npc_target(a,i)) return;
    NpcArea *area=active_npcs(a);
    if (area->count>HUNT_ACTORS) return;
    NpcActor *n=area->actors+i;
    unsigned type=a->map.placements[i].type_id;
    if (n->turned || !hunt_eligible(a->level,type,n)) return;
    HuntTrack *t=a->hunt.tracks+i;
    n->awake=true;
    hunt_remember(a,t,n,type,x,y);
    t->visible=false;
    t->provoked=true;
}

static bool hunt_observe(App *a,HuntTrack *t,const NpcActor *n,unsigned type,double x,double y) {
    t->visible=line_to_entity(a,x,y,19,false);
    if (t->visible) {
        hunt_remember(a,t,n,type,a->x,a->y);
    } else if (t->life && fabs(t->x/65536.-x)<=.5 && fabs(t->y/65536.-y)<=.5) {
        *t=(HuntTrack){0};
    }
    return t->life!=0;
}

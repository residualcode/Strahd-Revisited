/* Type 3 arrival groups. C+2a8 overloads ops 0..2 by target record
   type. Never interpret an event enable/disable as a door command. */
static bool floor_door_busy(const App *a, unsigned index) {
    const GdDoor *d=&a->map.doors[index];
    double x=d->x+.5, y=d->y+.5;
    if (doorway_occupied(a,index) || npc_occupies(a,x,y,UINT32_MAX,true)) return true;
    /* C+2c8e4 also tests the original occupied radius for types
       below 34 and 80, including non-combatants. */
    const NpcArea *area=active_npcs(a);
    for (unsigned i=0;area && i<area->count;++i) {
        const GdPlacement *p=&a->map.placements[i];
        const NpcActor *n=&area->actors[i];
        if ((p->type_id>=34 && p->type_id!=80) || p->hidden || !p->in_bounds ||
            (n->def.supported && !npc_present(n,a->level,p->type_id,area->entry_hour))) continue;
        const uint8_t *def=campaign_npc(&a->game,p->type_id);
        if (!def) continue;
        unsigned r=def[0x16]+256u*def[0x17];
        if (fabs(x*65536-n->x_fixed)<=r && fabs(y*65536-n->y_fixed)<=r) return true;
    }
    return false;
}

static bool floor_doors(App *a, const uint8_t *ops, unsigned count) {
    if (!count || count>5) return false;
    int targets[5];
    for (unsigned i=0;i<count;++i) {
        const uint8_t *op=ops+5*i;
        if (op[0]>2 || (targets[i]=gd_door_index(&a->map,op[2],op[1]))<0) return false;
    }
    /* Resolve each state just before its operation. The world door array
       can grow, and an earlier command may already be moving this door. */
    for (unsigned i=0;i<count;++i) {
        int j=targets[i];
        const GdDoor *d=&a->map.doors[j];
        unsigned mode=d->raw[1]&3;
        if (active_door(a,d->x,d->y)!=j || (d->raw[1]&0x40) || (mode!=1 && mode!=2)
            || floor_door_busy(a,j)) continue;
        WorldDoor *state=door_state(a,j);
        if (!state || state->moving) continue;
        unsigned command=ops[5*i];
        bool open=state->fraction<1;
        if ((command==0 && !open) || (command==1 && open)) continue;
        command_door(a,state,mode==2 || open);
    }
    return true;
}

/* C+444 replaces only the material index. Commit first so the active
   collision grid and the next visit always agree. */
static bool floor_material(App *a, const uint8_t *op) {
    if (op[2]>=a->map.width || op[1]>=a->map.height) return false;
    WorldChange change={a->level,op[1]*a->map.width+op[2],WORLD_CELL_MATERIAL,op[3]&63};
    if (!world_state_commit(&a->world,&change,1)) return false;
    apply_world_change(&a->map,&change);
    a->map_generation=0;
    return true;
}

/* +48d passes (kind, (8-dir)*45, 4, x+.5, y+.5). encounter_vector
   numbers the eight headings clockwise from increasing world Y. */
static bool floor_launches(App *a, const uint8_t *ops, unsigned count, bool timed) {
    if (!count || count>5) return false;
    bool shot=false;
    for (unsigned i=0;i<count;++i) {
        const uint8_t *op=ops+5*i;
        if (op[0]==5) continue;
        if (op[2]>=a->map.width || op[1]>=a->map.height) return false;
        if (op[0]==4) continue;
        if (op[0]!=3 || op[3]>1 || op[4]>7) return false;
        shot=true;
    }
    if (!shot) return false;
    for (unsigned i=0;i<count;++i) {
        const uint8_t *op=ops+5*i;
        if (op[0]==4) {
            if (!floor_material(a,op)) return true;
        } else if (op[0]==5) audio_request(&a->audio,op[3],255,0,0);
        else {
            AreaTrap *t=&a->trap;
            unsigned n=t->count;
            if (n+a->bolt_count>=AREA_TRAP_LIMIT) continue;
            unsigned x=op[2]*65536u+32768,y=op[1]*65536u+32768;
            if (a->game.sound_bases_available && ((a->map.cells[op[1]*a->map.width+op[2]]&0x40)
                || (fabs(a->x*65536-x)<10 && fabs(a->y*65536-y)<10)))
                audio_event(&a->audio,"trap",a->game.spell_sound_base+(op[3]?54:27),255,0,1);
            /* Area 7 uses the same DOS launch for plates and timers.
               Move just this shot clear of an overlapping party. */
            bool catacomb_fire=a->game.game_id==GD_STRAHD && a->level==7 && !op[3];
            if (!catacomb_fire && trap_origin_hit(a,op[2],op[1],op[3]!=0,timed)) {
                if (a->defeated) return true;
                continue;
            }
            if (!area_trap_launch_at(t,y)) continue;
            t->timed[n]=timed;
            t->x[n]=x;
            t->heading[n]=op[4];
            t->lightning[n]=op[3]!=0;
            if (timed || catacomb_fire) cavern_clear_origin(a,n);
        }
    }
    return true;
}

/* C+1f86c uses the gated BIOS clock, sampled once per world update. The
   campaign clock stores 1080 ticks per minute. Convert its elapsed time
   to BIOS units without advancing a second clock during pauses. */
static void cavern_traps(App *a) {
    if (!a->campaign.active || !campaign_party_alive(&a->campaign)) return;
    double seconds=a->campaign.combat_tick*CAMPAIGN_TICK_SECONDS+a->campaign.combat_remainder;
    uint64_t now=(uint64_t)(seconds*(2.0/ENCOUNTER_SECONDS)+1e-9);
    CavernTimer *timer=&a->cavern_timer;
    if (now<=timer->last+180) return;

    /* Each case falls through to group 49. Empty groups still count.
       Even after rest, DOS performs a single pass then records now. */
    unsigned first=49-timer->phase;
    timer->phase=(timer->phase+1)%5;
    timer->last=now;
    for (unsigned group=first;group<=49;++group) {
        const uint8_t *ops;
        unsigned count;
        if (!gd_area_actions(&a->game,a->level,group,&ops,&count) || !count) continue;
        for (unsigned i=0;i<count;++i)
            if (ops[5*i]!=3) return;
        floor_launches(a,ops,count,true);
        if (a->defeated) return;
    }
}

/* Loaded after the original area action handlers. C+20cf4 accepts only
   these ten key types. Other locks still need their actual key. */
static bool knock_key(unsigned key) {
    switch (key) {
    case 106: case 144: case 145: case 149: case 151:
    case 154: case 156: case 161: case 162: case 163: return true;
    default: return false;
    }
}

static bool cast_door_spell(App *a,unsigned spell,const char **feedback) {
    RayHit hit;
    if (!cast_ray(a,cos(a->yaw),sin(a->yaw),1.75,true,&hit)) {
        say(a,"FACE A NEARBY DOOR OR LOCK");
        return false;
    }
    if (hit.door<0) {
        const GdCellEvent *lock=gd_cell_event(&a->map,hit.x,hit.y);
        if (spell!=SPELL_KNOCK || !key_area(a->level) || !lock ||
            lock->raw[0]!=4 || !(lock->raw[1]&4) || !knock_key(lock->raw[6])) {
            say(a,"NO LOCK HERE RESPONDS TO THIS SPELL");
            return false;
        }
        *feedback="KNOCK RELEASES THE LOCK";
        apply_wall_switch(a,lock,true);
        if (lock->raw[1]&4) { say(a,"THE LOCK RESISTS"); return false; }
        return true;
    }
    unsigned index=(unsigned)hit.door;
    GdDoor *door=a->map.doors+index;
    WorldDoor *state=door_state(a,index);
    if (!state || state->moving || doorway_occupied(a,index)) {
        say(a,"WAIT FOR A CLEAR, STILL DOOR");
        return false;
    }
    bool sealed=door->raw[1]&0x40;
    *feedback=sealed ? "SEAL BROKEN. THE DOOR IS STILL CLOSED" : "WIZARD LOCK SEALS THE DOOR";
    if (spell==SPELL_WIZARD_LOCK) {
        if (sealed || state->fraction>0 || !door_record_manual(door->raw)) {
            say(a,"NEED A CLOSED MANUAL DOOR");
            return false;
        }
    } else if (!sealed) {
        unsigned mode=door->raw[1]&3;
        if (state->fraction>=1 || door->raw[7] || (mode!=1 && mode!=2)
            || scene_missing_key(&a->scene,a->level,door->x,door->y)) {
            say(a,"THE DOOR RESISTS KNOCK");
            return false;
        }
        if (npc_occupies(a,door->x+.5,door->y+.5,UINT_MAX,false)) {
            say(a,"THE DOOR IS BLOCKED");
            return false;
        }
        *feedback="KNOCK OPENS THE DOOR";
        command_door(a,state,true);
        return true;
    }
    /* C+ac25 and C+ac9d. Breaking a seal is a separate action. */
    door->raw[1]^=0x40;
    state->seal_changed=!state->seal_changed;
    return true;
}

static void end_eye(App *a) {
    a->eye=(WizardEye){0};
    say(a,"SIGHT RETURNS TO THE PARTY");
}

static void step_eye(App *a,double dt) {
    WizardEye *eye=&a->eye;
    eye->elapsed+=fmin(.1,dt);
    if (eye->blocked) {
        if (eye->elapsed>=.65) end_eye(a);
        return;
    }
    /* C+ae65 uses 0x5000 in 16.16 units per advance. Keep the
       party stationary and use a separate render origin until return. */
    while (eye->elapsed>=.075) {
        eye->elapsed-=.075;
        double dx=cos(a->yaw),dy=sin(a->yaw);
        double x=eye->x+dx*.3125,y=eye->y+dy*.3125;
        RayHit hit;
        if (x<0 || y<0 || x>=a->map.width || y>=a->map.height ||
            cast_ray_from(a,eye->x,eye->y,dx,dy,.3125,false,0,false,&hit)) {
            eye->blocked=true;
            eye->elapsed=0;
            break;
        }
        eye->x=x;
        eye->y=y;
    }
}

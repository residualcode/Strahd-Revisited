/* Area 0 controls. Dispatch the installed five-byte action rows. Group 6
   uses the shared trap dispatcher in interact_wall_switch. */
static bool tower_door_control(App *a, const GdCellEvent *trigger, const uint8_t *actions, unsigned count) {
    unsigned group = trigger->raw[2];
    bool plate = trigger->raw[0] == 3;
    if (a->level || !(trigger->raw[1] & 4) || (plate ? group != 12 :
        (trigger->raw[0] != 2 || group >= 39 || group == 6))) return false;
    unsigned doors = group == 37 ? 2 : 1;
    if (count != doors + (group == 5 || group == 37)) return false;
    WorldChange updates[2];
    unsigned used = 0;
    if (!plate) updates[used++] = (WorldChange){0,trigger->record_offset,WORLD_EVENT_FLAGS,trigger->raw[1]^1u};
    WorldDoor *pending[2] = {NULL,NULL};
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *op = actions+i*5;
        unsigned x = op[2], y = op[1];
        if (i < doors) {
            int index = active_door(a,x,y);
            if (op[0]!=2 || index < 0) return false;
            WorldDoor *door = door_state(a,(unsigned)index);
            if (!door || door->moving || (i && door == pending[0])) return false;
            if (!doorway_occupied(a,(unsigned)index)) pending[i]=door;
        } else {
            const GdCellEvent *event = gd_cell_event(&a->map,x,y);
            if (op[0]!=1 || !event || event->raw[0]!=3 || event->raw[2]!=42) return false;
            updates[used++] = (WorldChange){0,event->record_offset,WORLD_EVENT_FLAGS,event->raw[1]&~4u};
        }
    }
    if (used && !world_state_commit(&a->world,updates,used)) return false;
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,updates+i);
    for (unsigned i = 0; i < doors; ++i) if (pending[i]) toggle_door(a,pending[i]);
    if (!plate) {
        unsigned texture = a->map.materials[0][material(a,trigger->raw[5],trigger->raw[4])];
        world_sound(a,audio_switch_offset(texture),1,2);
    }
    return true;
}

static void tower_plate(App *a, const GdCellEvent *event, const uint8_t *actions, unsigned count) {
    unsigned group = event->raw[2];
    if (group == 12) {
        tower_door_control(a,event,actions,count);
        return;
    }
    if (group == 45 && count == 3 && actions[0] == 8 && actions[3] == 85) {
        WorldChange updates[2];
        for (unsigned i=0;i<2;++i) {
            const uint8_t *op = actions+5*(i+1);
            const GdCellEvent *e = gd_cell_event(&a->map,op[2],op[1]);
            if (op[0]!=1 || !e || e->raw[0]!=3 || e->raw[2]!=45) return;
            updates[i]=(WorldChange){0,e->record_offset,WORLD_EVENT_FLAGS,e->raw[1]&~4u};
        }
        if (!world_state_commit(&a->world,updates,2)) return;
        for (unsigned i=0;i<2;++i) apply_world_change(&a->map,updates+i);
        campaign_set_flag(&a->campaign,85);
        return;
    }
    if (count != 1 || actions[0]!=12) return;
    unsigned text = 0, seen = 128+actions[3];
    switch (actions[3]) {
    case 20:
        campaign_set_flag(&a->campaign,85);
        if (!campaign_flag(&a->campaign,76) || campaign_flag(&a->campaign,48)) return;
        text=699;
        break;
    case 36:
        for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
            const CampaignMember *member = &a->campaign.party[i];
            if (member->hp>0 && memchr(member->classes,0,sizeof(member->classes))) {
                offer_party_notice(a,721,seen);
                return;
            }
        }
        campaign_set_flag(&a->campaign,seen);
        return;
    case 49:
        text=740;
        break;
    case 79:
        if (notice_church_key(a)) {
            campaign_set_flag(&a->campaign,seen);
            return;
        }
        text=774;
        break;
    default: return;
    }
    if (offer_party_notice(a,text,seen)) campaign_roll(&a->campaign,1,4,0,0);
}

/* Original rays mark crossed cells at C+32c46 and clear the temporary
   bit at C+334ec. Reconstruct the visible cells from the gameplay camera
   when a quest item is used, independent of render resolution or timing. */
static bool aperture_from(const App *a, unsigned x, unsigned y, unsigned columns,
                          double tangent, double ox, double oy, bool sight) {
    if (x >= a->map.width || y >= a->map.height) return false;
    double dx = cos(a->yaw), dy = sin(a->yaw);
    const double origin[] = {ox,oy}, cell[] = {x,y};
    for (unsigned column = 0; column < columns; ++column) {
        double offset = ((column+0.5)/(columns*.5)-1)*tangent;
        double ray[] = {dx+dy*offset,dy-dx*offset};
        double ray_entry = 0, ray_exit = INFINITY;
        for (unsigned axis=0;axis<2;++axis) {
            double minimum = cell[axis]-origin[axis];
            if (fabs(ray[axis])<1e-12) {
                if (minimum>0 || minimum<=-1) ray_exit=-1;
            } else {
                double first=minimum/ray[axis], last=(minimum+1)/ray[axis];
                ray_entry=fmax(ray_entry,fmin(first,last));
                ray_exit=fmin(ray_exit,fmax(first,last));
            }
        }
        if (ray_exit <= ray_entry) continue;
        RayHit hit;
        if (!cast_ray_from(a,ox,oy,ray[0],ray[1],ray_entry+1e-8,false,0,sight,&hit)
            || (hit.x==(int)x && hit.y==(int)y)) return true;
    }
    return false;
}

static bool cell_in_aperture(const App *a,unsigned x,unsigned y,unsigned columns,double tangent) {
    return aperture_from(a,x,y,columns,tangent,a->x,a->y,false);
}

/* C+1b785 reads the renderer's 0040 bit for the occupied tile. Use
   the DOS optical center and 256 columns even in a wider Enhanced view.
   No sprite-center test, targeting range or automap side effects. */
static bool banshee_visible(const App *a,const NpcActor *p) {
    SceneCamera cam=viewport_camera(a,classic_viewport(),true);
    return aperture_from(a,p->x_fixed>>16,p->y_fixed>>16,256,128./175,cam.x,cam.y,true);
}

static bool quest_cell_visible(const App *a,unsigned x,unsigned y) {
    return cell_in_aperture(a,x,y,320,tan(VIEW_HALF_FOV));
}

/* C+26018 -> 26a82 -> 256c4. The rod stays in its hand. A successful
   activation removes scenery 155 and reveals the speaker on this level. */
static bool activate_rod(App *a, unsigned member, unsigned slot) {
    if (!a->campaign.active || member >= campaign_size(&a->campaign)
        || (slot != HAND_RIGHT && slot != HAND_LEFT)) return false;
    const CampaignMember *pc = &a->campaign.party[member];
    if (pc->inventory[slot] != 73 || pc->hp <= 0 ||
        pc->hand_ready[slot-HAND_RIGHT] > a->campaign.combat_tick) return false;
    if (a->level || campaign_flag(&a->campaign,48)) return false;
    for (unsigned i=0;i<a->map.placement_count;++i) {
        GdPlacement *p=&a->map.placements[i];
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=155 || !p->in_bounds || p->hidden
            || !quest_cell_visible(a,p->x_fixed>>16,p->y_fixed>>16)) continue;
        p->hidden=true;
        campaign_set_flag(&a->campaign,48);
        for (unsigned j=0;j<a->map.placement_count;++j) {
            GdPlacement *actor=&a->map.placements[j];
            if (actor->kind!=GD_PLACEMENT_NPC) continue;
            if (actor->type_id==44 || actor->type_id==42) actor->hidden=false;
            if (actor->type_id==41) actor->hidden=true;
        }
        return true;
    }
    return false;
}

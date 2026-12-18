#include "stone.h"
#include <math.h>
#include <stdlib.h>

/* The temple stores its action groups in section 5. Coordinates in
   each five-byte action put Y first, as in the switch records. */
static unsigned word(const uint8_t *p) {return p[0]+256u*p[1];}
static const uint8_t *level(Stone *s,size_t *size) {
    const uint8_t *p;
    if (!stone_controls(s->state.level) || !gd_entry(&s->game.levels,s->state.level,&p,size) || *size<29) return NULL;
    return p;
}

const uint8_t *stone_plate(Stone *s,int x,int y,int face) {
    static const int disk_face[]={0,3,2,1};
    const GdCellEvent *e=gd_cell_event(&s->map,x,y);
    if (!e || !(e->raw[1]&4) || (e->raw[0]!=2 && e->raw[0]!=4) || e->raw[2]>=(s->state.level==30 ? 45 : !s->state.level || s->state.level==20 || s->state.level==2 ? 31 : 16)) return NULL;
    size_t size;
    const uint8_t *data=level(s,&size);
    if (!data || e->record_offset>size-16) return NULL;
    const uint8_t *p=data+e->record_offset;
    return p[14]==disk_face[face] ? p : NULL;
}

void stone_doors(GdMap *map,unsigned open,unsigned passages) {
    if (map->width==32 && map->height==32) {
        if (passages&1) map->cells[11*32+11]&=~63u;
        if (passages&32) map->cells[25*32+13]&=~63u;
        if (passages&64) map->cells[21*32+1]&=~63u;
    }
    for (unsigned i=0;i<map->door_count && i<32;i++)
        map->doors[i].initial_closedness=(open&(1u<<i)) ? 0 : map->doors[i].raw[6];
}

/* LEVELS 14 and 15, section 5 opcode 4. The controls only remove
   material. Restore each cleared cell on entry before collision checks. */
void stone_set_walls(GdMap *map,unsigned n,const Expedition *e) {
    if (n==13 && map->width==40 && map->height==40) {
        stone_doors(map,e->lower_doors,0);
        /* Action 4 changes only the low six material bits. Group 2
           restores material 4 after the group 1 entry plate. */
        static const unsigned cells[][3]={
            {1,29,11},{3,29,3},{4,37,2},{4,37,3},{9,18,27},{10,17,30}
        };
        for (unsigned i=0;i<sizeof cells/sizeof cells[0];i++) {
            const unsigned *p=cells[i];
            unsigned at=40*p[2]+p[1];
            if (e->lower_groups&(1u<<p[0])) map->cells[at]&=~63u;
            else if (p[0]==1) map->cells[at]=(map->cells[at]&~63u)|4;
        }
        return;
    }
    if (map->width!=36 || map->height!=36) return;
    if (n==14) {
        stone_doors(map,e->set_doors,0);
        if (e->set_switches&4) map->cells[27*36+21]&=~63u;
    } else if (n==15) {
        if (e->maze_switches&1) map->cells[8*36+21]&=~63u;
        if (e->maze_switches&2) map->cells[18*36+19]&=~63u;
        if (e->maze_switches&4) map->cells[29*36+15]&=~63u;
    }
}

/* Action 21 searches first the 3x3 then 5x5 square around the speaker.
   Each Set watcher has one adjacent door marked with bit 0x80. */
bool stone_watcher_door(Stone *s,unsigned npc) {
    bool lower=s->state.level==13;
    if (lower ? npc<85 || npc>90 : s->state.level!=14 || npc<98 || npc>106) return false;
    for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        if (p->kind!=GD_PLACEMENT_NPC || p->type_id!=npc) continue;
        int x=p->x_fixed>>16,y=p->y_fixed>>16;
        for (int r=1;r<=2;r++) for (int u=x-r;u<=x+r;u++) for (int v=y-r;v<=y+r;v++) {
            int k=gd_door_index(&s->map,u,v);
            if (k<0 || k>=11 || !(s->map.cells[v*s->map.width+u]&0x80)) continue;
            unsigned *doors=lower ? &s->state.lower_doors : &s->state.set_doors;
            *doors|=1u<<k;
            stone_doors(&s->map,*doors,0);
            return true;
        }
    }
    return false;
}

/* LEVELS 30 uses high group numbers to arm a second set of switches.
   Reapply only the persistent effects when instantiating the map. */
void stone_royal_restore(Stone *s,GdMap *map,const Expedition *e) {
    const uint8_t *data;
    size_t size;
    if (!gd_entry(&s->game.levels,30,&data,&size) || size<29) return;
    size_t start=word(data+21)+65536u*word(data+23);
    size_t end=word(data+25)+65536u*word(data+27);
    if (start>end || end>size || end-start<45*26) return;
    stone_doors(map,e->royal_doors,0);
    /* Rebuild enables and pit positions from LEVELS, even when called
       repeatedly on the live map (group 34 toggles in both directions). */
    for (unsigned i=0;i<map->event_columns[map->width];i++) {
        GdCellEvent *ev=map->events+i;
        if (ev->record_offset<size-1) ev->raw[1]=data[ev->record_offset+1];
    }
    for (unsigned j=0;j<45;j++) if (e->royal_groups&(UINT64_C(1)<<j)) {
        const uint8_t *group=data+start+26*j;
        if (*group>5) continue;
        for (unsigned k=0;k<*group;k++) {
            const uint8_t *op=group+1+5*k;
            unsigned x=op[2],y=op[1];
            if (x>=map->width || y>=map->height) continue;
            if (*op==4) {
                unsigned at=y*map->width+x;
                map->cells[at]=(map->cells[at]&~63u)|(op[3]&63);
            } else if (*op<=2) {
                for (unsigned i=map->event_columns[x];i<map->event_columns[x+1];i++) {
                    GdCellEvent *ev=map->events+i;
                    if (ev->raw[4]!=y) continue;
                    if (ev->raw[0]==8) {
                        /* +46b toggles the pit's open bit. All start open. */
                        if (*op==0) ev->raw[1]|=1;
                        else ev->raw[1]&=~1u;
                    } else if (*op==0) ev->raw[1]|=4;
                    else if (*op==1) ev->raw[1]&=~4u;
                }
            }
        }
    }
}

static bool royal_action(Stone *s,const uint8_t *p,const uint8_t *a) {
    Expedition *e=&s->state;
    unsigned group=p[2];
    if (group>=45 || !*a || *a>5 || group==4) return false;
    if (p[0]==4 && e->held!=word(p+6)) {
        stone_notice(s,"THE LOCK REQUIRES A KEY");
        return true;
    }
    uint64_t bit=UINT64_C(1)<<group;
    for (unsigned i=0;i<*a;i++) {
        const uint8_t *op=a+1+5*i;
        int door=gd_door_index(&s->map,op[2],op[1]);
        if (door>=0 && door<12 && *op<=2) {
            unsigned mask=1u<<door;
            if (*op==0) e->royal_doors|=mask;
            else if (*op==1) e->royal_doors&=~mask;
            else e->royal_doors^=mask;
        } else if (*op==3 && op[3]==1) stone_lightning_trap(s,op[2],op[1],op[4]);
    }
    if (p[0]==2) e->royal_switches^=bit;
    if (group==34) e->royal_groups^=bit;
    else e->royal_groups|=bit;
    stone_royal_restore(s,&s->map,e);
    return true;
}

/* Well and lower catacombs. Door bits represent open doors. The few
   material removals are permanent, including those from entry plates. */
void stone_side_restore(GdMap *map,unsigned n,const Expedition *e) {
    static const unsigned cleared[][4]={
        {0,0,13,12},{0,0,13,14},{0,0,3,24},{0,18,27,9},{0,19,23,5},
        {11,0,9,10},{11,3,11,13},{11,4,5,14}
    };
    stone_doors(map,n ? e->excavation_doors : e->shrine_doors,0);
    unsigned bits=n ? e->excavation_switches : e->shrine_switches;
    for (unsigned j=0;j<sizeof cleared/sizeof *cleared;j++) {
        const unsigned *a=cleared[j];
        if (n==a[0] && (bits&(1u<<a[1])) && a[2]<map->width && a[3]<map->height)
            map->cells[a[3]*map->width+a[2]]&=~63u;
    }
}

static bool side_action(Stone *s,const uint8_t *p,const uint8_t *a) {
    Expedition *e=&s->state;
    unsigned *doors=e->level ? &e->excavation_doors : &e->shrine_doors;
    unsigned *switches=e->level ? &e->excavation_switches : &e->shrine_switches;
    if (p[2]>=(e->level ? 8 : 30) || !a[0] || a[0]>5) return false;
    if (p[0]==4 && e->held!=word(p+6)) {
        stone_notice(s,"THE LOCK REQUIRES A KEY");
        return true;
    }
    unsigned open=*doors,bit=1u<<p[2];
    for (unsigned j=0;j<a[0];j++) {
        const uint8_t *op=a+1+j*5;
        int k=gd_door_index(&s->map,op[2],op[1]);
        if (op[0]==4 || op[0]==3) continue;
        /* Some groups target a pit, a current or another plate. */
        if (k<0 || k>=32 || op[0]>2) return false;
        unsigned mask=1u<<k;
        if (op[0]==2) open^=mask;
        else if (!op[0]) open|=mask;
        else open&=~mask;
        if (!(open&mask) && (int)e->x==op[2] && (int)e->y==op[1]) return false;
    }
    *doors=open;
    if (a[1]==4) *switches|=bit;
    else if (p[0]==2) *switches^=bit;
    stone_side_restore(&s->map,e->level,e);
    for (unsigned j=0;j<a[0];j++) {
        const uint8_t *op=a+1+j*5;
        if (op[0]==3) stone_set_trap(s,op[2],op[1],op[4]);
    }
    return true;
}

static bool dispatch(Stone *s,const uint8_t *p) {
    unsigned group=p[2];
    size_t size;
    const uint8_t *data=level(s,&size);
    if (!data) return false;
    size_t start=word(data+21)+65536u*word(data+23);
    size_t end=word(data+25)+65536u*word(data+27);
    if (end>size || end<start || (group+1)*26>end-start) return false;
    const uint8_t *a=data+start+group*26;
    if (!s->state.level || s->state.level==11) return side_action(s,p,a);
    if (s->state.level==30) return royal_action(s,p,a);
    /* C+1b19a, +1b1ed. The two sides accept different complete seals. */
    bool tomb=s->state.level==20;
    if ((tomb && group==27) || s->state.level==2) {
        unsigned flag=tomb ? 104 : 105;
        if (p[0]!=4 || a[0]!=1 || a[1]!=11 || a[4]!=(tomb ? 27 : 28) ||
            p[5]!=(tomb ? 40 : 1) || p[4]!=(tomb ? 14 : 19) ||
            stone_flag(&s->state,flag)) return false;
        if (s->state.held!=(tomb ? 493u : 497u)) {
            stone_notice(s,"A COMPLETE SEAL IS REQUIRED");
            return true;
        }
        s->state.held=65535;
        stone_set_flag(&s->state,flag,true);
        stone_seal_restore(&s->map,&s->state,s->state.level);
        return true;
    }
    if (tomb || s->state.level==18) return stone_ra_action(s,p,a);
    if (s->state.level==13) {
        Expedition *e=&s->state;
        if (group>=12 || !a[0] || a[0]>5) return false;
        /* CODE.2 +31b and +39b open and close doors. For other
           records these actions set and clear the enabled bit. */
        if (group==6 || group==7) {
            unsigned mask=0;
            for (unsigned j=0;j<a[0];j++) {
                const uint8_t *op=a+1+5*j;
                int k=gd_door_index(&s->map,op[2],op[1]);
                if (k<0 || k>=10 || op[0]!=group-6) return false;
                mask|=1u<<k;
            }
            if (group==6) e->lower_doors|=mask;
            else e->lower_doors&=~mask;
        } else if (group==2) e->lower_groups&=~2u;
        else e->lower_groups|=1u<<group;
        if (p[0]==2) e->lower_switches^=1u<<group;
        stone_set_walls(&s->map,13,e);
        if (group==10 && a[0]==2 && a[6]==3 && !a[9])
            stone_set_trap(s,a[8],a[7],a[10]);
        return true;
    }
    if (s->state.level==12 && a[0]==1 && a[1]==4 && !a[4] && (group==0 || group==5 || group==6)) {
        s->state.passages|=1u<<group;
        s->state.buttons^=1u<<group;
        stone_doors(&s->map,s->state.open_doors,s->state.passages);
        return true;
    }
    if (s->state.level==14 || s->state.level==15) {
        bool hall=s->state.level==14;
        if (a[0]!=1 || group>2) return false;
        if (p[0]==2 && a[1]==4 && !a[4] && (!hall || group==2)) {
            unsigned *bits=hall ? &s->state.set_switches : &s->state.maze_switches;
            *bits|=1u<<group;
            stone_set_walls(&s->map,s->state.level,&s->state);
            return true;
        }
        if (!hall || p[0]!=4 || a[1]!=0) return false;
        int k=gd_door_index(&s->map,a[3],a[2]);
        if (k<0 || k>=11) return false;
        if (s->state.held!=word(p+6)) {
            stone_notice(s,"THE LOCK REQUIRES A KEY");
            return true;
        }
        s->state.set_doors|=1u<<k;
        stone_doors(&s->map,s->state.set_doors,0);
        stone_notice(s,"THE DOOR OPENS");
        return true;
    }
    unsigned *open=s->state.level==10 ? &s->state.cat_doors : &s->state.open_doors;
    unsigned *buttons=s->state.level==10 ? &s->state.cat_buttons : &s->state.buttons;
    if (s->state.level==10 && (group==9 || group==11 || group==13) && a[0]==1 && a[1]==2) {
        const GdCellEvent *pit=gd_cell_event(&s->map,a[3],a[2]);
        if (!pit || pit->raw[0]!=8) return false;
        *buttons^=1u<<group;
        stone_notice(s,(*buttons&(1u<<group)) ? "THE PIT CLOSES" : "THE PIT OPENS");
        return true;
    }
    if (s->state.level==10 && group==12 && a[0]==2) {
        unsigned both=0;
        for (int j=0;j<2;j++) {
            const uint8_t *op=a+1+j*5;
            int k=gd_door_index(&s->map,op[2],op[1]);
            if (op[0]!=0 || k<0 || k>=32) return false;
            both|=1u<<k;
        }
        *open|=both;
        *buttons^=1u<<group;
        stone_doors(&s->map,*open,0);
        return true;
    }
    if (a[0]!=1 || (a[1]!=0 && a[1]!=2)) return false;
    int door=gd_door_index(&s->map,a[3],a[2]);
    if (door<0 || door>=32) return false;
    if (p[0]==4 && s->state.held!=word(p+6)) {
        stone_notice(s,"THE LOCK REQUIRES A KEY");
        return true;
    }
    unsigned bit=1u<<door;
    if (a[1]==2 && (*open&bit)) {
        if ((int)s->state.x==a[3] && (int)s->state.y==a[2]) return false;
        for (unsigned i=0;i<s->map.placement_count;i++) {
            GdPlacement *q=s->map.placements+i;
            if (q->kind==GD_PLACEMENT_NPC && !q->hidden && q->x_fixed>>16==a[3]
                && q->y_fixed>>16==a[2]) return false;
        }
        *open&=~bit;
    } else *open|=bit;
    if (p[0]==2) *buttons^=1u<<group;
    stone_doors(&s->map,*open,s->state.passages);
    stone_notice(s,*open&bit ? "THE DOOR OPENS" : "THE DOOR CLOSES");
    return true;
}

void stone_side_floor(Stone *s,const GdCellEvent *event) {
    if (event && event->raw[0]==3 && (event->raw[1]&4)) dispatch(s,event->raw);
}

bool stone_royal_floor(Stone *s,const GdCellEvent *event) {
    if (!event || !(event->raw[1]&4)) return false;
    const uint8_t *p=event->raw;
    if (p[0]==3 && p[2]!=4) dispatch(s,p);
    if (p[0]!=8 || !(p[1]&3) || p[6]!=31) return false;
    if (!stone_enter(s,p[6],p[7]+.5,p[8]+.5)) return false;
    stone_notice(s,"THE PARTY FALLS THROUGH A PIT");
    return true;
}

/* Return true only for active currents. Entry plates run immediately.
   A disabled plate at (32,6) is armed by group 5. */
bool stone_lower_event(Stone *s,const GdCellEvent *event) {
    if (!event) return false;
    const uint8_t *p=event->raw;
    unsigned groups=s->state.lower_groups;
    if (p[0]==3) {
        if (p[2]==4 ? (groups&32) : ((p[1]&4) && !(p[2]==7 && (groups&256))))
            dispatch(s,p);
    }
    if (p[0]!=7 || !(p[1]&4)) return false;
    if (p[5]==7 && p[4]==15) return !(groups&1);
    if (p[5]==7 && p[4]==9) return !(groups&2048);
    if (p[5]==19 && p[4]==28) return !(groups&512);
    return true;
}

/* C+46b toggles the low pit bit. Keep the original event intact and
   derive state from its switch, including after a saved game is loaded. */
bool stone_cat_floor(Stone *s,int x,int y) {
    const GdCellEvent *event=gd_cell_event(&s->map,x,y);
    if (!event || !(event->raw[1]&4)) return false;
    const uint8_t *p=event->raw;
    if (p[0]==3 && (p[2]==10 || p[2]==14)) dispatch(s,p);
    if (p[0]!=8 || !(p[1]&3)) return false;
    unsigned control=x==11 && y==6 ? 11 : x==8 && y==19 ? 13 : x==20 && y==19 ? 9 : 0;
    if (control && (s->state.cat_buttons&(1u<<control))) return false;
    size_t size;
    const uint8_t *data=level(s,&size);
    if (!data || event->record_offset>size-16) return false;
    p=data+event->record_offset;
    if (p[6]!=11 || !stone_enter(s,p[6],p[7]+.5,p[8]+.5)) return false;
    stone_notice(s,"THE PARTY FALLS THROUGH A PIT");
    return true;
}

bool stone_wall_use(Stone *s,int col,int row) {
    if (!stone_controls(s->state.level)) return false;
    double angle=s->state.heading*SP_PI/180;
    double dx=-cos(angle),dy=sin(angle);
    int x,y,face;
    double u=0,v=0;
    if (col<0) {
        /* Keyboard interaction with the adjacent facing wall. */
        if (fabs(dx)<.8 && fabs(dy)<.8) return false;
        x=(int)s->state.x+(int)round(dx);
        y=(int)s->state.y+(int)round(dy);
        face=fabs(dx)>.8 ? (dx>0 ? 0 : 2) : (dy>0 ? 1 : 3);
    } else {
        if (col>=SP_VIEW || row<0 || row>=SP_VIEW) return false;
        double depth=s->walls[col].depth;
        if (!(depth>0 && depth<=2)) return false;
        double lateral=(col-127.5)/s->camera.focal;
        double rx=dx+dy*lateral,ry=dy-dx*lateral;
        double hit_x=s->camera.x+depth*rx,hit_y=s->camera.y+depth*ry;
        x=(int)floor(hit_x+.00001*rx);
        y=(int)floor(hit_y+.00001*ry);
        int side=fabs(hit_y-round(hit_y))<fabs(hit_x-round(hit_x));
        face=side ? (ry>0 ? 1 : 3) : (rx>0 ? 0 : 2);
        u=side ? hit_x-floor(hit_x) : hit_y-floor(hit_y);
        u=(face==0 || face==3 ? 1-u : u)*128;
        v=191-floor(256*(s->camera.eye_height+(127.5-row)*depth/s->camera.vertical_focal));
    }
    const uint8_t *p=stone_plate(s,x,y,face);
    if (!p) return false;
    if (col>=0) {
        u-=64*((int)p[15]-2);
        if (u<p[11] || u>=p[11]+p[13]+1 || v<p[10] || v>p[10]+p[12]) return false;
    }
    return dispatch(s,p);
}

static unsigned roll(Expedition *e,unsigned sides) {
    e->rng=e->rng*UINT32_C(0x41c64e6d)+12345u;
    return 1+(((e->rng>>16)&32767)*sides>>15);
}

static bool carries(const Expedition *e,const StoneHero *h,unsigned item) {
    if (e->held==item) return true;
    for (unsigned j=0;j<18;j++) if (h->items[j]==item) return true;
    return false;
}

bool stone_resisted(Stone *s,StoneHero *h) {
    Expedition *e=&s->state;
    if (!h->hp || h->classes[0]>=6 || h->levels[0]>20) return true;
    /* +347f4 and +11b94. Saving throw against poison or a shadow strike. */
    uint8_t *image=original_stone_adventure(s->game.directory,s->game.error,sizeof s->game.error);
    if (!image) {stone_notice(s,"MISSING ADVENTURE TABLES");return true;}
    const uint8_t *data=image+0x9d924;
    unsigned bonus=carries(e,h,164);
    static const unsigned saves[]={204,203,202,181};
    for (unsigned j=0;j<4;j++) if (carries(e,h,saves[j])) {bonus+=4-j;break;}
    if (h->race==4 && h->stats[2]<20) bonus+=data[0x138bc+4*h->stats[2]];
    unsigned target=data[0x1346c+4*(23*h->classes[0]+h->levels[0])];
    free(image);
    return roll(e,20)+bonus>=target;
}

void stone_hazard(Stone *s) {
    Expedition *e=&s->state;
    unsigned x=(unsigned)e->x,y=(unsigned)e->y;
    if (!(s->map.cells[y*s->map.width+x]&0x2000) || stone_flag(e,100)) return;
    for (unsigned i=0;i<3;i++) if (!stone_resisted(s,e->party+i)) {
        e->affliction[i]=1;
        stone_notice(s,"POISONED");
    }
}

/* CODE.2 +12c0b..+12ca9 applies a saving throw on the shadow's
   successful hit. +a414 restores one point at a time after 2d4 hours. */
void stone_shadow_hit(Stone *s,unsigned i) {
    Expedition *e=&s->state;
    StoneHero *h=e->party+i;
    if (!h->stats[0] || stone_resisted(s,h)) return;
    if (!--h->stats[0]) {h->hp=0;e->invisible&=~(1u<<i);return;}
    e->drain[i]++;
    e->recovery[i]=(roll(e,4)+roll(e,4))*10800;
}

void stone_recover(Expedition *e) {
    for (unsigned i=0;i<3;i++) {
        if (!e->drain[i] || !e->party[i].water || !e->party[i].hp) continue;
        if (e->recovery[i] && --e->recovery[i]) continue;
        e->party[i].stats[0]++;
        if (--e->drain[i]) e->recovery[i]=(roll(e,4)+roll(e,4))*10800;
    }
}

/* Shipped quick-start container 71 also supplies the contents of
   item 366 in a new adventure (CODE.2 D+13c82). */
bool stone_supplies(Stone *s) {
    GdMedia file={0};
    uint8_t bytes[16];
    if (!gd_open_media(&s->game,"QUICK.DAT",&file)) return false;
    bool ok=file.size==39002 && gd_read_media(&file,0x70ff,bytes,sizeof bytes);
    gd_close_media(&file);
    if (!ok) return false;
    for (unsigned i=0;i<8;i++) {
        unsigned id=word(bytes+2*i);
        if (id!=(i<5 ? 205u : 52u)) return false;
        s->supplies[i]=id;
    }
    return true;
}

/* CODE.2 +29ed0 adds one bonus inside each roll and the other once
   after rolling. Potions and Cure Wounds use opposite bonus fields. */
static void heal(Expedition *e,StoneHero *h,unsigned count,unsigned sides,unsigned bonus) {
    for (unsigned j=0;j<count;j++) h->hp+=roll(e,sides);
    h->hp+=bonus;
    if (h->hp>h->maximum) h->hp=h->maximum;
}

/* C+37d92, +37e06 and +36630. The potion is still spent at full HP. */
bool stone_potion(Stone *s,unsigned hero) {
    Expedition *e=&s->state;
    bool extra=e->held==46;
    if ((!extra && e->held!=49) || hero>=3 || !e->party[hero].hp) return false;
    if (extra) heal(e,e->party+hero,3,8,3*3);
    else heal(e,e->party+hero,2,4,2*2);
    e->held=65535;
    stone_notice(s,extra ? "POTION OF EXTRA HEALING" : "POTION OF HEALING");
    return true;
}

/* C+35047 checks all three classes. The separate high-level thief
   miscast path at +36948 is outside this cleric subset. */
bool stone_scroll_user(const StoneHero *h) {
    return h->hp && (h->classes[0]==3 || h->classes[1]==3 || h->classes[2]==3);
}

/* C+34f93 uses the same class search for mage scrolls. */
bool stone_mage_scroll_user(const StoneHero *h) {
    return h->hp && (h->classes[0]==4 || h->classes[1]==4 || h->classes[2]==4);
}

/* C+f62d and +d568 set bit 0x20 in each party member's effect word.
   There is no countdown. An attack can reveal the whole group. */
bool stone_invisibility(Stone *s,unsigned caster) {
    Expedition *e=&s->state;
    if (caster>=2 || !stone_mage_scroll_user(e->party+caster)) return false;
    for (unsigned j=0;j<3;j++)
        if (e->party[j].hp) e->invisible|=1u<<j;
    stone_notice(s,"INVISIBILITY 10' RAD");
    return true;
}

/* Create Water, spell 146. C+fb8a and +d48c set the reserve of
   every eligible party member. No waterskin changes hands. */
bool stone_create_water(Stone *s,unsigned caster) {
    Expedition *e=&s->state;
    if (caster>=2 || !stone_scroll_user(e->party+caster)) return false;
    for (unsigned j=0;j<3;j++) {
        StoneHero *h=e->party+j;
        if (h->hp && h->race!=9 && h->race!=10) h->water=48;
    }
    stone_notice(s,"CREATE WATER");
    return true;
}

/* C+34b30 maps each scroll range to a spell block. Only the supported
   single-target effects enter the portrait selector. */
bool stone_scroll_targeted(unsigned item) {
    return item==278 || item==302 || item==305 || item==308 || item==313;
}

/* The caller has already consumed the equipped scroll (C+36485).
   C+c664 checks target eligibility and C+bde8 resolves the spell. */
bool stone_scroll(Stone *s,unsigned caster,unsigned item,unsigned target) {
    Expedition *e=&s->state;
    if (caster>=2 || target>=3 || !stone_scroll_user(e->party+caster) ||
        !stone_scroll_targeted(item)) return false;
    StoneHero *h=e->party+target;
    if (!h->hp || (item==305 && !e->affliction[target])) {
        stone_notice(s,"NO EFFECT");
        return true;
    }
    switch (item) {
    case 278: /* 147, +c28c */
        heal(e,h,1,8,0);
        stone_notice(s,"CURE LIGHT WOUNDS");
        break;
    case 302: /* 199, +c2f6 */
        heal(e,h,2,8,1);
        stone_notice(s,"CURE SERIOUS WOUNDS");
        break;
    case 305: /* 202, +c437 */
        e->affliction[target]=0;
        stone_notice(s,"NEUTRALIZE POISON");
        break;
    case 308: /* 217, +c354 */
        heal(e,h,3,8,3);
        stone_notice(s,"CURE CRITICAL WOUNDS");
        break;
    case 313: /* 235, +c3b2 */
        h->hp=h->maximum;
        h->blind=0;
        e->affliction[target]=0;
        stone_notice(s,"HEAL");
        break;
    }
    return true;
}

bool stone_ointment(Stone *s,unsigned hero) {
    Expedition *e=&s->state;
    if (e->held!=52 || hero>=3 || !e->party[hero].hp) return false;
    StoneHero *h=e->party+hero;
    if (h->hp==h->maximum && !e->affliction[hero] && !h->blind) return false;
    /* CODE.2 +37e7a and +bf45. */
    h->hp+=roll(e,4)+8;
    if (h->hp>h->maximum) h->hp=h->maximum;
    e->affliction[hero]=0;
    h->blind=0;
    e->held=65535;
    stone_notice(s,"OINTMENT APPLIED");
    return true;
}

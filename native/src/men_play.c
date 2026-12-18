#include "men_events.h"
#include "men_patrol.h"
#include "men_final.h"
#include "men_underdark.h"
#include "campaign.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const double rad=0.017453292519943295;
static void say(MenPlay *g,const char *s) {
    SDL_strlcpy(g->state.ui.message,s,sizeof g->state.ui.message);
}
static int roll(MenState *s,int n,int sides) {
    Campaign rng={.random=s->ui.seed};
    int v=campaign_roll(&rng,n,sides,0,0);
    s->ui.seed=rng.random;
    return v;
}

static int object_index(const GdMap *m,unsigned i) {
    unsigned end=i;
    while (i && m->placements[i-1].kind==GD_PLACEMENT_OBJECT) i--;
    return (int)(end-i);
}

enum { AMBUSH=1u<<16, LAKE_MORPH=1u<<17 };

/* C+659 forwards the type and both coordinates to C+10. Insert immediately
   after the original actors to keep existing object and actor indices stable. */
static bool ambush(MenMap *map) {
    GdMap *m=&map->grid;
    unsigned first=0;
    while (first<m->placement_count && m->placements[first].kind==GD_PLACEMENT_NPC) first++;
    const uint8_t *group=map->actions+26;
    if (first+3>64 || group[0]!=4) return false;
    for (int j=0;j<3;j++) {
        const uint8_t *r=group+5*j;
        if (r[1]!=13 || r[4]!=25 || r[3]>=m->width || r[2]>=m->height) return false;
    }
    GdPlacement *p=realloc(m->placements,(m->placement_count+3)*sizeof *p);
    if (!p) return false;
    m->placements=p;
    memmove(p+first+3,p+first,(m->placement_count-first)*sizeof *p);
    m->placement_count+=3;
    for (int j=0;j<3;j++) {
        const uint8_t *r=group+5*j;
        p[first+j]=(GdPlacement){.kind=GD_PLACEMENT_NPC,.type_id=r[4],.in_bounds=true,
            .x_fixed=r[3]*65536u+32768,.y_fixed=r[2]*65536u+32768};
    }
    return true;
}

/* The second LE object contains both the ferry track and the
   destination table. Only use these offsets on the supported CD image. */
static const uint8_t *tables(MenData *data) {
    const uint8_t *code;
    size_t size;
    if (!men_file(data,"CODE.2",&code,&size) || size!=650385) return NULL;
    return code+0x83324;
}

static unsigned word16(const uint8_t *p) { return p[0]+256u*p[1]; }

static bool waypoint(MenData *data,unsigned step,double *x,double *y) {
    const uint8_t *d=tables(data);
    if (!d || step<1 || step>428) return false;
    const uint8_t *row=d+0x17048+8*(step-1);
    *x=word16(row)+word16(row+2)/65536.;
    *y=word16(row+4)+word16(row+6)/65536.;
    return true;
}

static int jump_height(MenData *data,unsigned frame) {
    const uint8_t *d=tables(data);
    if (!d || !frame || frame>12) return 212;
    int altitude=word16(d+0x7018+4*(frame-1));
    return SDL_clamp(altitude,212,384);
}

/* C+32f80. Only the exact scripted position may bypass the river's
   normal dry-land restriction on load. */
static bool landing(MenPlay *g,MenState *s,MenMap *m,double x,double y) {
    if (s->river_phase>=1000 || s->jump_frame>12 || s->jump_phase>=1000) return false;
    if (s->jump_frame) {
        if (m->level!=9 || s->jump_dx < -65536 || s->jump_dx>65536 ||
            s->jump_dy < -65536 || s->jump_dy>65536) return false;
        m->altitude=jump_height(g->data,s->jump_frame);
    }
    if (!s->river_step) return men_passable(m,(int)x,(int)y);
    double tx,ty;
    return m->level==38 && (s->quest&MEN_FARE) &&
           waypoint(g->data,s->river_step,&tx,&ty) && tx==x && ty==y;
}

static bool enter(MenPlay *g,MenState *s,int level,double x,double y,double angle) {
    MenMap next;
    if (!men_load_map(g->data,level,&next)) return false;
    for (int j=0;j<4;j++) if (s->web_ms[j]) next.passweb=true;
    MenLevel *a=&s->areas[level];
    GdMap *m=&next.grid;
    if (m->door_count>64) goto fail;
    for (unsigned i=0;i<m->door_count;i++) if (a->open[i]) m->doors[i].initial_closedness=0;
    if (s->raised && (s->flight_ms || s->levitation_ms)) next.altitude=384;
    if (!men_patrol_prepare(&next,s) || !men_event_restore(&next,s) || !men_underdark_restore(&next,s)) goto fail;
    if (!isfinite(x) || !isfinite(y) || !isfinite(angle) || fabs(angle)>360 ||
        x<0 || y<0 || x>=m->width || y>=m->height || !landing(g,s,&next,x,y)) goto fail;
    if (level==14 && (s->story.flags&AMBUSH) && !ambush(&next)) goto fail;
    unsigned obj=0;
    for (unsigned i=0;i<m->placement_count;i++) {
        GdPlacement *p=m->placements+i;
        if (s->river_step && p->kind==GD_PLACEMENT_AUXILIARY && p->type_id==212)
            p->hidden=true;
        if (p->kind==GD_PLACEMENT_OBJECT) {
            if (obj>=64) goto fail;
            p->hidden=a->taken[obj++];
        }
        if (p->kind!=GD_PLACEMENT_NPC) continue;
        if (i>=64) {
            if (i!=64 || level!=35 || p->type_id!=13) goto fail;
            if (s->crawler_hp<0) p->hidden=true;
            if (s->crawler_x && s->crawler_y) {
                p->x_fixed=s->crawler_x*256u;
                p->y_fixed=s->crawler_y*256u;
            }
            continue;
        }
        if (p->type_id>=98) goto fail;
        if (level==16 && p->type_id==36 && (s->story.flags&LAKE_MORPH)) p->type_id=11;
        if (a->hp[i]<0) p->hidden=true;
        if (a->x[i] && a->y[i]) {
            p->x_fixed=a->x[i]*256u;
            p->y_fixed=a->y[i]*256u;
        }
    }
    men_patrol_restore(&next,s);
    if (!men_final_restore(&next,s)) goto fail;
    if (level!=s->level) s->count=s->phase=0;
    men_free_map(&g->map);
    g->map=next;
    s->x=x; s->y=y; s->angle=remainder(angle,360); s->level=level;
    men_story(&s->story,&s->ui,g->data,&g->map,(int)x,(int)y,5,-1);
    GameData *data=men_game(g->data);
    unsigned track=m->music_track, count=0;
    if (audio_music_sequences(data,track,&count))
        audio_select_sequence(&g->audio,data,track,count>1?1:0);
    g->next_enemy=g->now+1200;
    return true;
fail:
    men_free_map(&next);
    return false;
}

/* CODE.2 C+bbc0 tests the list of cells ahead for (6,32). Use
   the approach directly in front of the plate. C+177bd sets the landing. */
bool men_spider(MenPlay *g) {
    MenState *s=&g->state;
    int *scroll=men_carried(&s->ui,264);
    if (!scroll) { say(g,"No scroll of Spider Shape"); return false; }
    if (s->level!=35 || (int)s->x!=8 || (int)s->y!=32 ||
        fabs(s->angle-90)>22.5 || !enter(g,s,35,5.5,34.5,90)) {
        say(g,"Face the chasm to use Spider Shape");
        return false;
    }
    *scroll=-1;
    return true;
}

bool men_start(MenPlay *g) {
    MenState *s=&g->state;
    s->gate_clock=s->poison=s->quest=0;
    s->crawler_hp=s->crawler_x=s->crawler_y=0;
    s->river_step=s->river_phase=0;
    s->jump_frame=s->jump_phase=s->jump_dx=s->jump_dy=0;
    s->house=0;
    memset(s->jump_wait,0,sizeof s->jump_wait);
    memset(s->areas,0,sizeof s->areas);
    memset(s->triggers,0,sizeof s->triggers);
    s->count=s->phase=0;
    memset(s->armor,0,sizeof s->armor);
    memset(s->web_ms,0,sizeof s->web_ms);
    s->flight_ms=s->levitation_ms=s->raised=0;
    memset(g->ready,0,sizeof g->ready);
    s->story=(MenStory){0};
    if (!enter(g,s,1,6.5,4.5,180)) return false;
    men_begin(&s->story,&s->ui,g->data);
    return true;
}

/* Local checkpoint, tied to this layout. No original save is opened for writing. */
static uint32_t checksum(const MenState *s,size_t size) {
    const uint8_t *p=(const uint8_t *)s;
    uint32_t h=2166136261u;
    for (size_t i=0;i<size;i++) h=(h^p[i])*16777619u;
    return h;
}

bool men_save(MenPlay *g,const char *path) {
    if (!g->map.entry || g->state.ui.mode!=MEN_PLAY) return false;
    char tmp[4096];
    if (snprintf(tmp,sizeof tmp,"%s.tmp",path)>=(int)sizeof tmp) return false;
    uint32_t header[]={0x314e454d,9,sizeof(MenState),checksum(&g->state,sizeof(MenState))};
    SDL_IOStream *file=SDL_IOFromFile(tmp,"wb");
    if (!file) return false;
    bool ok=SDL_WriteIO(file,header,sizeof header)==sizeof header &&
            SDL_WriteIO(file,&g->state,sizeof g->state)==sizeof g->state;
    return SDL_CloseIO(file) && ok && SDL_RenamePath(tmp,path);
}

bool men_load(MenPlay *g,const char *path) {
    uint32_t h[4];
    MenState *s=SDL_calloc(1,sizeof *s);
    SDL_IOStream *file=SDL_IOFromFile(path,"rb");
    bool ok=s && file &&
        SDL_ReadIO(file,h,sizeof h)==sizeof h && h[0]==0x314e454d && SDL_GetIOSize(file)==(Sint64)(sizeof h+h[2]) &&
        ((h[1]==1 && h[2]==offsetof(MenState,armor)) || (h[1]==2 && h[2]==offsetof(MenState,web_ms)) ||
         (h[1]==3 && h[2]==offsetof(MenState,flight_ms)) || (h[1]==4 && h[2]==offsetof(MenState,triggers)) ||
         (h[1]==5 && h[2]==offsetof(MenState,gate_clock)) ||
         (h[1]==6 && h[2]==offsetof(MenState,crawler_hp)) ||
         (h[1]==7 && h[2]==offsetof(MenState,jump_frame)) ||
         (h[1]==8 && h[2]==offsetof(MenState,house)) ||
         (h[1]==9 && h[2]==sizeof *s)) &&
        SDL_ReadIO(file,s,h[2])==h[2] && checksum(s,h[2])==h[3] &&
        men_ui_valid(&s->ui) && s->ui.mode==MEN_PLAY && (unsigned)s->story.count<=3 &&
        enter(g,s,s->level,s->x,s->y,s->angle);
    if (file) SDL_CloseIO(file);
    if (ok) { g->state=*s; g->last_effect=g->now; memset(g->ready,0,sizeof g->ready); }
    SDL_free(s);
    return ok;
}

static bool clear(MenPlay *g,double x,double y) {
    const double r=0x5800/65536.;
    for (int j=(int)floor(y-r);j<=floor(y+r);j++)
        for (int i=(int)floor(x-r);i<=floor(x+r);i++)
            if (!men_passable(&g->map,i,j)) return false;
    if (men_scenery_blocks(g->data,&g->map,x,y)) return false;
    for (unsigned i=0;i<g->map.grid.placement_count;i++) {
        GdPlacement *p=g->map.grid.placements+i;
        if (p->hidden || !p->in_bounds || p->kind!=GD_PLACEMENT_NPC) continue;
        const uint8_t *npc=men_game(g->data)->npc_definitions.bytes+4+88*p->type_id;
        double radius=(1000+npc[24]+256*npc[25])/65536.;
        if (fabs(p->x_fixed/65536.-x)<radius && fabs(p->y_fixed/65536.-y)<radius) return false;
    }
    return true;
}

/* Destination 99 opens the city overview. D+7044 stores ten rows
   of nine little-endian dwords with half-open screen rectangles. */
void men_city_draw(MenPlay *g,uint32_t *frame) {
    men_blit(g->data,frame,0,174,25,0,0,-1);
    if (g->state.story.text) {
        men_speech(g,frame);
        return;
    }
    if (*g->state.ui.message)
        men_text(g->data,frame,12,366,290,0xffffffff,g->state.ui.message);
}

void men_city_select(MenPlay *g,int key,int x,int y) {
    MenState *s=&g->state;
    const uint8_t *data=tables(g->data);
    if (!data || !(s->quest&MEN_CITY)) return;
    for (int i=0;i<10;i++) {
        const uint8_t *r=data+0x7044+i*36;
        if (key ? key!="1234567890"[i] :
            (y<(int)word16(r) || x<(int)word16(r+4) ||
             y>=(int)word16(r+8) || x>=(int)word16(r+12))) continue;
        /* C+e9ae dispatches CINEM8 and conversation 26 in place.
           The House Baenre row does not load the level in the table. */
        if (i==7) {
            int *wish=men_carried(&s->ui,318);
            if (!wish || (s->quest&MEN_FREED)) {
                say(g,"A Drider Wish scroll is required");
                return;
            }
            *wish=-1;
            s->quest|=MEN_FREED;
            s->story.speaker=75;
            s->story.text=741;
            return;
        }
        /* C+e780..e7c8. Jarlaxle grants Mantle access. The House
           requires four actual insignia, independent of party size. */
        if (((i==1 || i==2) && !(s->house&MEN_MANTLE)) ||
            (i==4 && men_insignia(&s->ui)<4)) {
            say(g,"Access denied");
            return;
        }
        if (enter(g,s,word16(r+16),word16(r+20)+.5,word16(r+24)+.5,word16(r+28))) {
            s->quest&=~MEN_CITY;
            unsigned label=word16(r+32);
            snprintf(s->ui.message,sizeof s->ui.message,"%.32s",(const char *)data+label);
        } else say(g,"Passage unavailable");
        return;
    }
}

static bool board(MenPlay *g,double x,double y) {
    MenState *s=&g->state;
    if (s->level!=38 || !(s->quest&MEN_FARE) || s->raised) return false;
    /* C+333d4 checks contact with scenery 212. Sample the swept
       movement to avoid stepping over the boat in a full-cell move. */
    for (unsigned i=0;i<g->map.grid.placement_count;i++) {
        GdPlacement *p=g->map.grid.placements+i;
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=212) continue;
        for (int j=1;j<=8;j++) {
            double px=s->x+(x-s->x)*j/8,py=s->y+(y-s->y)*j/8;
            if (fabs(px*65536-p->x_fixed)>20000 || fabs(py*65536-p->y_fixed)>20000) continue;
            if (!waypoint(g->data,1,&s->x,&s->y)) return false;
            s->river_step=1;
            s->river_phase=0;
            p->hidden=true;
            return true;
        }
    }
    return false;
}

static void ferry(MenPlay *g,uint64_t elapsed) {
    MenState *s=&g->state;
    if (!s->river_step) return;
    s->river_phase+=18*(elapsed>25000?25000:elapsed);
    while (s->river_phase>=1000) {
        s->river_phase-=1000;
        if (s->river_step==428) {
            s->river_step=s->river_phase=0;
            s->x=4+(s->x-floor(s->x));
            s->y=112+(s->y-floor(s->y));
            say(g,"The ferry reaches the far shore");
            break;
        }
        waypoint(g->data,++s->river_step,&s->x,&s->y);
    }
}

void men_walk(MenPlay *g,double forward,double right) {
    if (g->state.jump_frame || g->state.river_step || (g->state.quest&MEN_CITY)) return;
    MenState *s=&g->state;
    if (s->raised && !s->flight_ms) { say(g,"Lower levitation to move"); return; }
    double c=cos(s->angle*rad),b=sin(s->angle*rad);
    double dx=right*c-forward*b,dy=forward*c+right*b;
    double x=s->x+dx,y=s->y+dy;
    if (!g->free_move) { x=floor(x)+.5; y=floor(y)+.5; }
    int level,tx,ty,turn;
    double extent=g->free_move?.345:0;
    int ix=(int)floor(x+extent*(dx>.001?1:dx<-.001?-1:0));
    int iy=(int)floor(y+extent*(dy>.001?1:dy<-.001?-1:0));
    /* C+33832, C+33e94. Solid portals react on contact, open
       floor portals on entry. Don't step onto stairs from the next cell. */
    if (s->level>=49 && s->level<=51 && men_passable(&g->map,ix,iy)) {
        ix=(int)x;
        iy=(int)y;
    }
    const uint8_t *link=men_event(&g->map,ix,iy,8);
    if (link && link[6]==99 && !link[10] && g->map.altitude==212) {
        s->quest|=MEN_CITY;
        say(g,"Choose a destination");
        return;
    }
    if (board(g,x,y)) return;
    if ((ix!=(int)s->x || iy!=(int)s->y) && men_portal(&g->map,ix,iy,&level,&tx,&ty,&turn)) {
        double heading=remainder(s->angle+turn,360);
        if (!g->free_move && level==51) heading=90*floor(heading/90+.5);
        if (level==s->level && (level==50 || level==51)) {
            /* C+33458, C+1d708. Local transfer preserves live actors,
               projectiles and the current altitude, including L50's
               type 1 destination. Run the arrival plate once. */
            if (!men_passable(&g->map,tx,ty)) { say(g,"Passage unavailable"); return; }
            s->x=tx+.5;
            s->y=ty+.5;
            s->angle=heading;
            men_cross(g,tx,ty,2);
        } else if (!enter(g,s,level,tx+.5,ty+.5,heading)) say(g,"Passage unavailable");
        return;
    }
    /* C+333f1 dispatches CINEM6 on contact with scenery 211.
       C+178bb gives the destination and heading change. */
    if (s->level==18 && !s->raised) {
        const GdMap *map=&g->map.grid;
        for (unsigned i=0;i<map->placement_count;i++) {
            const GdPlacement *p=map->placements+i;
            if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=211 || p->hidden) continue;
            if (fabs(x*65536-p->x_fixed)>20000 || fabs(y*65536-p->y_fixed)>20000) continue;
            if (!enter(g,s,30,1.5,62.5,s->angle+180)) say(g,"Passage unavailable");
            return;
        }
    }
    if (!clear(g,x,y)) {
        if (!g->free_move) { say(g,"Blocked"); return; }
        if (clear(g,s->x,y)) x=s->x;
        else if (clear(g,x,s->y)) y=s->y;
        else return;
    }
    bool moved=(int)s->x!=(int)x || (int)s->y!=(int)y;
    if (moved) men_cross(g,(int)s->x,(int)s->y,3);
    s->x=x; s->y=y;
    if (moved && men_descent(&s->ui,&g->map,(int)x,(int)y)) {
        if (!enter(g,s,13,7.5,46.5,s->angle)) say(g,"Descent unavailable");
        return;
    }
    if (!moved) return;
    men_story(&s->story,&s->ui,g->data,&g->map,(int)x,(int)y,0,-1);
    /* C+33b89 branches on either axis, even across a wall. */
    if (s->level==33 && (s->quest&MEN_RESCUED) && !(s->quest&MEN_CHEST)) {
        bool alive=false;
        for (int j=2;j<4;j++)
            if (!strcmp(s->ui.hero[j].name,"VLAKVERDLING") && s->ui.hero[j].hp>0) alive=true;
        for (unsigned i=0;alive && i<g->map.grid.placement_count;i++) {
            const GdPlacement *p=g->map.grid.placements+i;
            if (p->kind!=GD_PLACEMENT_OBJECT || p->type_id!=379 || p->hidden) continue;
            if (abs((int)x-(int)(p->x_fixed>>16))<=10 || abs((int)y-(int)(p->y_fixed>>16))<=10) {
                s->story.text=555;
                s->story.speaker=57;
                s->quest|=MEN_CHEST;
            }
        }
    }
    if (s->story.text==994 && (s->quest&MEN_BOOK)) s->story.text=995;
    if (s->level==8 && s->story.text==445) {
        s->angle=180;
        s->x=floor(x)+.5;
        s->y=27.5;
    }
    men_cross(g,(int)x,(int)y,2);
    const uint8_t *ev=men_event(&g->map,(int)x,(int)y,3);
    if (!ev || !(ev[1]&4) || ev[2]>=50) return;
    if (s->level==43 && !(s->house&MEN_RAID) &&
        (s->quest&(MEN_TRADE|MEN_FREED))==(MEN_TRADE|MEN_FREED)) {
        /* C+16e68, completed trade branch (66 and 28). Only the
           three marked squares at the shop trigger CINEM9. Other
           Bazaar entrances remain usable before or after the attack. */
        const uint8_t *group=g->map.actions+26*ev[2];
        if (group[0]==1 && group[1]==11 && group[4]==13 &&
            enter(g,s,42,10.5,8.5,90)) {
            s->house|=MEN_RAID;
            men_underdark_restore(&g->map,s);
            int *spider=men_carried(&s->ui,122);
            if (spider) {
                *spider=-1;
                s->story.text=1004;
                s->story.speaker=-1;
                s->story.count=0;
            }
            for (int id=163;id<=165;id++) {
                int *helm=men_carried(&s->ui,id);
                if (helm) *helm=-1;
            }
            s->quest|=MEN_CITY;
        }
        return;
    }
    if (s->level==33) {
        /* CINEM4 landing from C+177ee. Only the original active
           cinematic plate sends the party to the Drider caverns. */
        const uint8_t *group=g->map.actions+26*ev[2];
        if (group[0]==1 && group[1]==11 && group[4]==4 &&
            !enter(g,s,35,62.5,2.5,s->angle)) say(g,"Passage unavailable");
        return;
    }
    if (s->level==14 && ev[2]==1 && !(s->story.flags&AMBUSH) && ambush(&g->map))
        s->story.flags|=AMBUSH;
    if (s->level==16 && !(s->story.flags&LAKE_MORPH)) {
        const uint8_t *group=g->map.actions+26*ev[2];
        if (group[1]!=11 || group[4]!=26) return;
        /* CODE.2 C+167e4 searches for the disguised actor. C+16528
           changes type via 38 to 11, C+1661d overrides the HP roll. */
        for (unsigned i=0;i<g->map.grid.placement_count && i<=64;i++) {
            GdPlacement *p=g->map.grid.placements+i;
            if (p->kind!=GD_PLACEMENT_NPC || p->type_id!=36) continue;
            p->type_id=11;
            s->areas[16].hp[i]=65;
            s->story.flags|=LAKE_MORPH;
            g->next_enemy=g->now+1400;
            say(g,"Aboleth!");
            break;
        }
    }
}

static bool visible(MenPlay *g,double x,double y) {
    MenState *s=&g->state;
    int n=(int)ceil(hypot(x-s->x,y-s->y)*8);
    for (int i=1;i<n;i++)
        if (((int)(s->x+(x-s->x)*i/n)!=(int)x || (int)(s->y+(y-s->y)*i/n)!=(int)y) &&
            !men_passable(&g->map,(int)(s->x+(x-s->x)*i/n),(int)(s->y+(y-s->y)*i/n))) return false;
    return true;
}

static int target(MenPlay *g,GdPlacementKind kind,double reach) {
    MenState *s=&g->state;
    double c=cos(s->angle*rad),b=sin(s->angle*rad);
    int best=-1;
    for (unsigned i=0;i<g->map.grid.placement_count;i++) {
        GdPlacement *p=g->map.grid.placements+i;
        if (p->hidden || !p->in_bounds || p->kind!=kind) continue;
        double x=p->x_fixed/65536.,y=p->y_fixed/65536.;
        double depth=(y-s->y)*c-(x-s->x)*b, distance=hypot(x-s->x,y-s->y);
        if (distance<reach && (depth>distance*.70 || distance<.5) && visible(g,x,y)) {
            reach=distance; best=(int)i;
        }
    }
    return best;
}

/* Only attackable bestiary records. Named actors require their own events. */
static bool hostile(unsigned id) {
    return id<32 && id!=2 && id!=20;
}

static CampaignMember member(const MenHero *h) {
    CampaignMember pc={.hp=h->hp,.max_hp=h->max_hp,.levels={h->level,h->secondary_level},
        .classes={h->job>=6?0:h->job,h->job==6?4:h->job==7?3:255,255},
        .experience={h->xp,h->xp},.exceptional_strength=h->exceptional};
    for (int i=0;i<6;i++) pc.attributes[i]=h->stat[i];
    return pc;
}

static unsigned experience(MenState *s,GameData *d,const uint8_t *npc) {
    Campaign party={.random=s->ui.seed};
    for (int j=0;j<4;j++) {
        party.party[j]=member(&s->ui.hero[j]);
        if (j>=2 && s->ui.hero[j].name[0]) party.companion[j]=j-1;
    }
    unsigned levels=campaign_share_experience(&party,d,npc[52]+256*npc[53]);
    for (unsigned j=0;j<campaign_size(&party);j++) {
        MenHero *h=s->ui.hero+j;
        CampaignMember *pc=party.party+j;
        h->level=pc->levels[0];
        h->secondary_level=pc->levels[1];
        h->xp=pc->experience[0];
        h->hp=pc->hp;
        h->max_hp=pc->max_hp;
    }
    s->ui.seed=party.random;
    return levels;
}

static void attack(MenPlay *g,int action) {
    bool magic=action!=7;
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    MenHero *h=&u->hero[u->selected];
    GameData *d=men_game(g->data);
    uint64_t now=g->now;
    if (h->hp<=0 || now<g->ready[u->selected] || (magic && s->jump_wait[u->selected])) { say(g,"Not ready"); return; }
    bool heal=magic && (h->job==3 || h->job==7);
    int spell=action==9?0:heal?81:5;
    if (magic && (h->spells[spell]==255 || h->spells[spell]<16)) { say(g,"No spell prepared"); return; }
    if (action==9) {
        s->armor[u->selected]=8+(h->job==6?h->secondary_level:h->level);
        h->spells[0]-=16;
        say(g,"Armor");
        g->ready[u->selected]=now+1200;
        return;
    }
    if (heal) {
        int n=roll(s,1,8);
        h->hp=(int)fmin(h->hp+n,h->max_hp);
        h->spells[spell]-=16;
        say(g,"Cure Light Wounds");
        g->ready[u->selected]=now+1200;
        return;
    }
    bool bow=h->items[0]==48;
    int i=target(g,GD_PLACEMENT_NPC,magic || bow?8:1.55);
    if (i<0 || i>64) { say(g,"No target in reach"); return; }
    GdPlacement *p=g->map.grid.placements+i;
    if (!hostile(p->type_id)) { say(g,"No hostile creature in reach"); return; }
    const uint8_t *npc=d->npc_definitions.bytes+4+88*p->type_id;
    MenLevel *a=&s->areas[s->level];
    int16_t *hp=i==64?&s->crawler_hp:&a->hp[i];
    if (!*hp) *hp=roll(s,npc[48],8);
    int damage=0;
    if (magic) {
        int level=h->job==6?h->secondary_level:h->level;
        int count=(int)fmin(5,(level+1)/2);
        damage=roll(s,count,4)+count;
        h->spells[spell]-=16;
    } else {
        const uint8_t *w=campaign_item(d,h->items[0]);
        if (w && (!w[56] || !w[57])) { say(g,"Equip a weapon"); return; }
        if (bow) {
            int k=1;
            while (k<24 && h->items[k]!=57) k++;
            if (k==24) { say(g,"No arrows"); return; }
            h->items[k]=-1;
        }
        CampaignMember pc=member(h);
        int hit=roll(s,1,20);
        int score=campaign_hit_target(d,&pc,(CampaignHand){.weapon_modifier=w?w[55]:0},(int8_t)npc[49]);
        if (hit==20 || (hit>1 && hit>=score))
            damage=(w?roll(s,w[56],w[57])+w[58]:roll(s,1,2))+(bow?0:campaign_strength_damage(d,&pc));
    }
    g->ready[u->selected]=now+1000;
    if (damage<=0) { say(g,"Miss"); return; }
    *hp-=damage;
    snprintf(u->message,sizeof u->message,"%.19s takes %d damage",(const char *)npc,damage);
    if (*hp<=0) {
        *hp=-1; p->hidden=true;
        men_patrol_death(g,i);
        men_final_kill(g,p->type_id);
        /* C+1059e checks creature 1 and flag 88 at the time of death. */
        if (s->level==30 && p->type_id==1 && (s->quest&MEN_HUNT))
            s->quest|=MEN_HULK;
        bool up=experience(s,d,npc)>0;
        snprintf(u->message,sizeof u->message,"%.19s slain%s",(const char *)npc,up?". Level gained":"");
    }
    audio_request(&g->audio,npc[82],65,0,1);
}

/* CODE.2 C+33f10. Reproduce the sign-magnitude sine table without
   requiring an extra copy of SINTAB. Its half-scale values truncate. */
static int component(int angle) {
    int a=angle%180;
    int magnitude=(a==30 || a==150)?32767:(int)(fabs(sin(angle*rad))*65536.);
    int delta=(0x5555*SDL_min(magnitude,65535))>>16;
    return angle%360>=180?-delta:delta;
}

/* Mode -2, C+33664 and C+3393f. The four corners test wall flags.
   Scenery and actors do not obstruct the seven airborne substeps. */
static bool jump_clear(const GdMap *map,double x,double y) {
    const double r=0x5800/65536.;
    for (int j=(int)floor(y-r);j<=floor(y+r);j++)
        for (int i=(int)floor(x-r);i<=floor(x+r);i++) {
            if ((unsigned)i>=map->width || (unsigned)j>=map->height) return false;
            uint16_t cell=map->cells[j*map->width+i];
            if ((cell&63) && (cell&0xa00)!=0xa00) return false;
        }
    return true;
}

static void jump_tick(MenPlay *g,uint64_t elapsed) {
    MenState *s=&g->state;
    for (int i=0;i<4;i++) s->jump_wait[i]=s->jump_wait[i]>elapsed?s->jump_wait[i]-elapsed:0;
    if (!s->jump_frame) return;
    s->jump_phase+=70*SDL_min(elapsed,200);
    while (s->jump_phase>=1000) {
        s->jump_phase-=1000;
        if (++s->jump_frame>12) {
            s->jump_phase=s->jump_frame=0;
            break;
        }
        g->map.altitude=jump_height(g->data,s->jump_frame);
        if (s->jump_frame<3 || s->jump_frame>9) continue;
        double x=s->x+s->jump_dx/65536.,y=s->y+s->jump_dy/65536.;
        if (jump_clear(&g->map.grid,x,y)) { s->x=x; s->y=y; }
        else if (jump_clear(&g->map.grid,s->x,y)) s->y=y;
        else if (jump_clear(&g->map.grid,x,s->y)) s->x=x;
    }
}

static void jump(MenPlay *g) {
    MenState *s=&g->state;
    int hero=s->ui.selected;
    if (s->ui.hero[hero].hp<=0 || s->jump_wait[hero] || s->jump_frame ||
        g->map.altitude!=212) { say(g,"Not ready"); return; }
    const uint8_t *d=tables(g->data);
    if (!d || s->level!=9) { say(g,"Jump is only available in the lair"); return; }
    men_story(&s->story,&s->ui,g->data,&g->map,(int)s->x,(int)s->y,6,-1);
    if (s->story.text) return;
    int angle=((int)lround(s->angle)+360)%360;
    if (g->free_move) {
        s->jump_dx=-component(angle);
        s->jump_dy=component(angle+90);
    } else {
        const uint8_t *vector=d+0x17008+8*(angle/45);
        s->jump_dx=(int16_t)word16(vector+6)*65536;
        s->jump_dy=(int16_t)word16(vector+2)*65536;
    }
    /* C+0c3b8 presents 12 frames. C+2826f sets a 64-tick cooldown. */
    s->jump_wait[hero]=3516+172; /* Begin recovery after the animation. */
    s->jump_frame=1;
    g->map.altitude=jump_height(g->data,1);
    say(g,"Jump");
}

/* Only model uninterrupted rest. These interior areas have sky 255
   (C+525a). The disguise protects each party member from C+531f.
   Conservatively refuse visible monsters without relying on automap bits. */
void men_rest(MenPlay *g) {
    MenState *s=&g->state;
    if (s->level!=1) {
        if (s->level<42 || s->level>54 || s->level==48 || s->level==52 ||
            !(s->house&MEN_DISGUISE) || s->poison || s->raised || s->count) {
            say(g,"Cannot rest safely here");
            return;
        }
        for (unsigned i=0;i<g->map.grid.placement_count;i++) {
            const GdPlacement *p=g->map.grid.placements+i;
            if (p->kind!=GD_PLACEMENT_NPC || p->hidden || !p->in_bounds || p->type_id>=32) continue;
            if (visible(g,p->x_fixed/65536.,p->y_fixed/65536.)) {
                say(g,"Enemies nearby");
                return;
            }
        }
    }
    if (!men_rest_unlocked(&s->story)) { say(g,"Help the innkeeper first"); return; }
    men_ui_rest(&s->ui);
    memset(s->armor,0,sizeof s->armor);
    memset(s->web_ms,0,sizeof s->web_ms);
    s->flight_ms=s->levitation_ms=s->raised=0;
    g->map.passweb=false;
}

void men_use(MenPlay *g,int action) {
    MenState *s=&g->state;
    int x=(int)s->x-(int)lround(sin(s->angle*rad)),y=(int)s->y+(int)lround(cos(s->angle*rad));
    if (action==13) {
        MenHero *h=&s->ui.hero[s->ui.selected];
        if (h->hp<=0 || h->hp==h->max_hp) { say(g,"No healing possible"); return; }
        /* C+2ca19 and C+2ca41 call C+20818 with bonuses per die. */
        for (int id=63;id>=60;id-=3) for (int k=0;k<24;k++) if (h->items[k]==id) {
            h->items[k]=-1;
            int n=id==63?roll(s,2,4)+4:roll(s,3,8)+9;
            h->hp=(int)fmin(h->hp+n,h->max_hp);
            say(g,id==63?"Healing":"Extra healing");
            return;
        }
        say(g,"No healing potion in this pack");
        return;
    }
    if (action==11 || action==12) {
        MenHero *h=&s->ui.hero[s->ui.selected];
        bool fly=action==11;
        if (h->hp<=0 || g->map.grid.upper_height || g->map.altitude!=212 || s->level==9) {
            say(g,"No clearance"); return;
        }
        for (int k=0;k<24;k++) if (h->items[k]==(fly?73:59)) {
            /* C+2bb42 and C+2bb2c. Both use C+20818 (1d4 + 4)
               multiplied by 10800, with different mobility flags. */
            h->items[k]=-1;
            uint32_t ms=(roll(s,1,4)+4)*600000u;
            if (fly) s->flight_ms=ms; else s->levitation_ms=ms;
            say(g,fly?"Flying - J raises or lowers":"Levitation - J raises or lowers");
            return;
        }
        say(g,fly?"No Potion of Flying":"No Potion of Levitation");
        return;
    }
    if (action==10) {
        int j=s->ui.selected;
        MenHero *h=&s->ui.hero[j];
        if (h->hp<=0) return;
        for (int k=0;k<24;k++) if (h->items[k]==342) {
            /* C+2c99c adds 10800 ticks at D+12ea8. C+2105e advances
               the hour every 1080 ticks. Use MistEngine's 18 Hz clock. */
            h->items[k]=-1;
            s->web_ms[j]=600000;
            g->map.passweb=true;
            say(g,"Passweb");
            return;
        }
        say(g,"No Potion of Passweb in this pack");
        return;
    }
    if (action>=7 && action<=9) { attack(g,action); return; }
    if (action==6) {
        if (s->level!=9 && (s->flight_ms || s->levitation_ms)) {
            int prior=g->map.altitude;
            g->map.altitude=s->raised?212:384;
            if (g->map.grid.upper_height || men_scenery_blocks(g->data,&g->map,s->x,s->y)) {
                g->map.altitude=prior;
                say(g,"No clearance");
            } else {
                s->raised=!s->raised;
                say(g,s->raised?"Raised":"Lowered");
            }
            return;
        }
        jump(g);
        return;
    }
    if (action!=4 && men_story(&s->story,&s->ui,g->data,&g->map,x,y,2,-1)) return;
    int i=target(g,GD_PLACEMENT_NPC,2.1);
    if (action!=4 && i>=0 && men_converse(g,i)) return;
    if (action!=4 && i>=0 && men_story(&s->story,&s->ui,g->data,&g->map,x,y,1,i)) return;
    if (action!=4 && men_rock(g,x,y)) return;
    if (action!=4 && men_switch(g,x,y)) return;
    int door=gd_door_index(&g->map.grid,x,y);
    if (action!=4 && door>=0) {
        GdDoor *p=&g->map.grid.doors[door];
        if (men_controls(s->level)) { say(g,"Look for a switch or pressure plate"); return; }
        bool tavern=(s->level==45 || s->level==46) && p->raw[1]==5;
        if ((!tavern && p->raw[1]!=1) || p->raw[2] || p->raw[3]) { say(g,"Locked or controlled elsewhere"); return; }
        p->initial_closedness=p->initial_closedness?0:8;
        s->areas[s->level].open[door]=!p->initial_closedness;
        return;
    }
    i=target(g,GD_PLACEMENT_OBJECT,1.7);
    if (i<0) { say(g,"Nothing within reach"); return; }
    GdPlacement *p=g->map.grid.placements+i;
    MenHero *h=&s->ui.hero[s->ui.selected];
    for (int j=4;j<24;j++) if (h->items[j]<0) {
        h->items[j]=p->type_id;
        p->hidden=true;
        s->areas[s->level].taken[object_index(&g->map.grid,i)]=1;
        char name[41];
        campaign_item_name(men_game(g->data),p->type_id,name);
        snprintf(s->ui.message,sizeof s->ui.message,"Picked up %.40s",name);
        /* C+26428 and C+2646a. */
        if (p->type_id==321) s->quest|=MEN_BOOK;
        if (p->type_id==122) {
            s->story.text=1002;
            s->story.speaker=-1;
        } else men_story(&s->story,&s->ui,g->data,&g->map,x,y,4,i);
        return;
    }
    say(g,"Pack full");
}

void men_enemies(MenPlay *g) {
    MenState *s=&g->state;
    uint64_t elapsed=g->now-g->last_effect;
    g->last_effect=g->now;
    if (s->quest&MEN_CITY) return;
    if (s->ui.mode==MEN_PLAY && !s->story.text) {
        jump_tick(g,elapsed);
        ferry(g,elapsed);
        men_projectiles(g,elapsed);
        men_gate_tick(g,elapsed);
        s->flight_ms=s->flight_ms>elapsed?s->flight_ms-elapsed:0;
        s->levitation_ms=s->levitation_ms>elapsed?s->levitation_ms-elapsed:0;
        if (s->raised && !s->levitation_ms && !s->flight_ms) {
            g->map.altitude=212;
            s->raised=0;
            say(g,"Returned to ground");
        }
    }
    if (s->ui.mode==MEN_PLAY && !s->story.text && g->map.passweb) {
        g->map.passweb=false;
        for (int i=0;i<4;i++) {
            s->web_ms[i]=s->web_ms[i]>elapsed?s->web_ms[i]-elapsed:0;
            if (s->web_ms[i]) g->map.passweb=true;
        }
        if (!g->map.passweb) say(g,"Passweb expires");
    }
    if (g->now<g->next_enemy || s->story.text || s->ui.mode!=MEN_PLAY) return;
    g->next_enemy=g->now+1400;
    MenLevel *a=&s->areas[s->level];
    for (unsigned i=0;i<g->map.grid.placement_count && i<=64;i++) {
        GdPlacement *p=g->map.grid.placements+i;
        if (p->kind!=GD_PLACEMENT_NPC || !hostile(p->type_id) || p->hidden) continue;
        double x=p->x_fixed/65536.,y=p->y_fixed/65536.,r=hypot(s->x-x,s->y-y);
        if (r>5 || !visible(g,x,y)) continue;
        const uint8_t *npc=men_game(g->data)->npc_definitions.bytes+4+88*p->type_id;
        if (p->type_id==15 || (p->type_id==14 && r>1.3)) continue;
        if (r>1.3) {
            x+=(s->x-x)*.55/r; y+=(s->y-y)*.55/r;
            if (!men_passable(&g->map,(int)x,(int)y)) continue;
            uint16_t *px=i==64?&s->crawler_x:&a->x[i], *py=i==64?&s->crawler_y:&a->y[i];
            *px=(uint16_t)(x*256);
            *py=(uint16_t)(y*256);
            p->x_fixed=*px*256u;
            p->y_fixed=*py*256u;
        } else {
            MenHero *h=NULL;
            for (int j=0;j<4;j++) if (s->ui.hero[j].hp>0) { h=&s->ui.hero[j]; break; }
            if (!h) { say(g,"Party defeated. F9 to restore"); return; }
            int hit=roll(s,1,20);
            unsigned j=(unsigned)(h-s->ui.hero);
            int ac=s->armor[j] && h->ac>6 && h->items[2]<0?6:h->ac;
            if (hit==20 || (hit>1 && hit>=npc[50]-ac)) {
                int n=roll(s,npc[30],npc[31])+npc[32];
                CampaignMember pc=member(h);
                pc.spell_armor=s->armor[j];
                campaign_hurt_member(&pc,n);
                h->hp=pc.hp;
                s->armor[j]=pc.spell_armor;
                snprintf(s->ui.message,sizeof s->ui.message,"%.19s hits %.15s for %d",(const char *)npc,h->name,n);
                audio_request(&g->audio,npc[82],65,0,1);
            }
        }
    }
}

static void party_text(MenData *d,int id,char *buf,size_t capacity) {
    char text[2048];
    buf[0]=0;
    if (!gd_text(men_game(d),id,text,sizeof text)) return;
    bool skip=false;
    size_t n=0;
    for (const char *p=text;*p && n+1<capacity;p++) {
        if (*p=='[' || *p==']') { skip=false; continue; }
        if (*p=='|') { skip=true; continue; }
        if (!skip) buf[n++]=*p;
    }
    buf[n]=0;
}

/* RES2/20 is a strip of 65 tiles. DOS 320x400 dialogue captures
   locate the four corner pieces at columns 72 and 240, rows 16 and 222. */
static void trim(uint32_t *frame,const uint32_t *pal,const uint8_t *tiles,
                 int id,int x,int y,int count) {
    for (int j=0;j<16;j++) for (int i=0;i<8*count;i++) {
        unsigned index=tiles[(id+i/8)*128+j*8+i%8];
        if (index!=1) frame[(y+j)*320+x+i]=pal[index];
    }
}

static void panel(MenData *d,uint32_t *frame,int left,int bottom) {
    int w,h;
    const uint8_t *tiles=men_image(d,2,20,&w,&h);
    if (!tiles || w!=8 || h!=1040) return;
    const uint32_t *pal=men_game(d)->palettes[2];
    int right=312-left, y=bottom-32;
    for (int j=16;j<y+16;j+=16) {
        for (int i=left+8;i<right;i+=8)
            trim(frame,pal,tiles,(i/8+j/16)%4,i,j,1);
        trim(frame,pal,tiles,5,left,j,1);
        trim(frame,pal,tiles,6,right,j,1);
    }
    for (int i=left+8;i<right;i+=8) {
        trim(frame,pal,tiles,40,i,16,1);
        trim(frame,pal,tiles,14,i,y,1);
    }
    trim(frame,pal,tiles,26,left,16,1);
    trim(frame,pal,tiles,52,right,16,1);
    trim(frame,pal,tiles,13,left,y,1);
    trim(frame,pal,tiles,39,right,y,1);
    for (int row=0;row<4;row++)
        trim(frame,pal,tiles,15+row*13,140,row<2?row*16:y+(row-2)*16,5);
    for (int row=0;row<5;row++) {
        int top=bottom/2-40+16*row;
        trim(frame,pal,tiles,7+row*13,left-16,top,3);
        trim(frame,pal,tiles,10+row*13,right,top,3);
    }
}

void men_speech(MenPlay *g,uint32_t *frame) {
    MenStory *story=&g->state.story;
    char text[2048];
    text[0]=0;
    if (story->text>0) party_text(g->data,story->text,text,sizeof text);
    bool wide=story->count || strlen(text)>220 || story->speaker>=57;
    int width=wide?272:176, left=(320-width)/2;
    panel(g->data,frame,left,wide?396:254);
    int portrait=story->speaker==12?924:story->speaker==22?764:720+g->state.ui.hero[0].portrait;
    /* The rescued companion speaks from the party, using his current
       poisoned or cured portrait instead of his captivity scene. */
    if (story->text==555)
        for (int j=2;j<4;j++) if (!strcmp(g->state.ui.hero[j].name,"VLAKVERDLING"))
            portrait=720+g->state.ui.hero[j].portrait;
    static const unsigned art[84]={
        [57]=175,[58]=178,[60]=195,[61]=207,[62]=229,[64]=229,
        [71]=249,[72]=273,[75]=325,[76]=341,[80]=365,[83]=400
    };
    bool illustrated=story->text!=555 && (unsigned)story->speaker<84 && art[story->speaker];
    if (illustrated) {
        men_blit(g->data,frame,9,art[story->speaker],19,88,26,-1);
    } else if (story->speaker==28 || (story->speaker>=68 && story->speaker<=70)) {
        int face=story->speaker==28?916:story->speaker==68?930:story->speaker==69?929:931;
        men_blit(g->data,frame,1,face,2,134,36,-1);
    } else if (story->speaker==34) {
        men_text(g->data,frame,116,68,110,0xffffbf60,"Maznafein");
    } else if (story->speaker==59) {
        men_text(g->data,frame,102,68,146,0xffffbf60,"Skeletal Ferryman");
    } else if (story->speaker==63) {
        men_text(g->data,frame,116,68,110,0xffffbf60,"Myconid Guard");
    } else if (story->speaker==31) {
        men_text(g->data,frame,126,69,100,0xffffbf60,"Vermulean");
    } else {
        if (story->speaker==44) portrait=720+47;
        men_blit(g->data,frame,1,portrait,2,134,36,-1);
    }
    int y=illustrated?232:124;
    if (*text) y=men_text(g->data,frame,left+12,y,width-24,0xffffffff,text)+12;
    if (story->text==MEN_REPLACE) {
        char choices[160];
        snprintf(choices,sizeof choices,"Choose a companion to leave\n1  %.15s\n2  %.15s\n3  Cancel",
                 g->state.ui.hero[2].name,g->state.ui.hero[3].name);
        men_text(g->data,frame,left+12,y,width-24,0xffffbf60,choices);
        for (int i=0;i<3;i++) {
            g->reply_top[i]=y+(i+1)*12;
            g->reply_bottom[i]=y+(i+2)*12;
        }
        return;
    }
    for (int i=0;i<story->count;i++) {
        char label[256];
        party_text(g->data,story->choice[i],text,sizeof text);
        snprintf(label,sizeof label,"%d %.240s",i+1,text);
        g->reply_top[i]=y;
        y=men_text(g->data,frame,left+12,y,width-24,0xffffbf60,label);
        g->reply_bottom[i]=y;
        y+=story->count==3?4:8;
    }
}

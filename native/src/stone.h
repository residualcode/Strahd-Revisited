#ifndef MIST_STONE_H
#define MIST_STONE_H
#include "stone_map.h"
#include "stone_movie.h"
#include "scene.h"

enum { SP_LEVELS=43, SP_VIEW=256, SP_STRIDE=320, SP_HEIGHT=400, SP_SKY=1280,
       SP_INVENTORY=14, SP_MAX_ITEMS=1024 };
#define SP_PI 3.14159265358979323846

typedef struct StoneHero {
    unsigned race,sex,classes[3],levels[3],stats[7],alignment,age,xp[3];
    char name[19];
    unsigned portrait, hp, maximum, items[18], water, blind;
} StoneHero;

typedef struct {
    uint32_t x,y;
    unsigned hp,wait,frame;
    bool active;
} StoneFoe;

typedef enum { PLAY, FORESEE, SEX, RACE, CLASS, ALIGN, FACE, ROLL, KEEP, NAME } StoneStep;
typedef struct {
    StoneStep step;
    unsigned slot, page;
    uint8_t *image;
    bool ready[2];
} StoneCreation;

enum { SP_GIFTS=18, SP_CHOICES=12 };
typedef struct {
    unsigned level,x,y,count,items[SP_GIFTS];
} StoneGifts;

typedef struct {
    unsigned npc,pc,reply,voice,local,ask,page,menu[SP_CHOICES];
} StoneVillage;

enum { SP_BOLTS=150 };
typedef struct {unsigned type,x,y,angle;} StoneBolt;

typedef struct {
    StoneBolt bolts[SP_BOLTS];
    unsigned open_doors,buttons,force,affliction[3],poison_ticks,sack_taken,drain[3],recovery[3],passages;
    uint32_t shriek[5];
    unsigned royal_doors,invisible;
    unsigned ra_doors,ra_groups,ra_switches,crypt_doors;
    unsigned battle,battle_ticks,ending;
    unsigned rays_x,rays_y;
    unsigned shrine_doors,shrine_switches,excavation_doors,excavation_switches;
    uint64_t royal_groups,royal_switches;
    unsigned lower_doors,lower_switches,lower_groups;
    unsigned set_doors,set_switches,maze_switches;
    unsigned cat_doors,cat_buttons,troll_down[63],ghost_ticks,lute_ticks;
    StoneGifts returned;
    StoneGifts gifts;
    StoneVillage village;
    unsigned hour_ticks,hours,heat_ticks;
    unsigned speaker;
    uint8_t flags[32];
    uint32_t rng;
    unsigned cooldown[4];
    StoneFoe foes[SP_MAX_ITEMS]; /* Indexed by original placement within each supported level. */
    unsigned level;
    double x,y,heading;
    StoneHero party[3]; /* Founders, then the left-hand companion. */
    uint8_t seen[SP_LEVELS][8192], taken[SP_LEVELS][SP_MAX_ITEMS/8];
    unsigned line, seer, held, woman;
} Expedition;

typedef struct {
    uint8_t *pixels;
    unsigned width,height;
    bool masked;
} StoneImage;

typedef struct {
    StoneCreation create;
    double ticks;
    GameData game;
    GdMap map;
    Expedition state;
    StoneImage textures[1373], *images;
    uint8_t sky[SP_SKY*145];
    uint32_t pixels[SP_STRIDE*SP_HEIGHT];
    SceneWorkspace workspace;
    SceneCamera camera;
    SceneOccluder walls[SP_VIEW];
    Scene scene;
    StoneScore *score;
    StoneVoice *voice;
    Uint64 drawing;
    unsigned scroll_item,scroll_caster;
    unsigned supplies[8],handout,spoken,choice_y,choice_bottom[SP_CHOICES];
    unsigned battle_movie;
    bool rays_movie;
    bool slab_movie,ship_movie,water_movie,sack_open,more,enhanced, automap, music, diagnostics, smooth, interactive;
    int pan_x, pan_y;
    int inventory, selected, cursor_x, cursor_y;
    char message[128];
    Uint64 until;
} Stone;

/* v11 fills free ranges in the fixed save table. Each range starts at
   offset[level] and holds count[level] original NPC placements. */
static inline StoneFoe *stone_actors(Expedition *e) {
    static const unsigned offset[SP_LEVELS]={
        [30]=248,[20]=336,[37]=366,[18]=421,[19]=429,[0]=450,[11]=995,
        [12]=512,[38]=576,[10]=608,[14]=672,[15]=752,[16]=800,[13]=864
    };
    return e->foes+(e->level<SP_LEVELS ? offset[e->level] : 0);
}
static inline unsigned stone_actor_count(unsigned level) {
    static const unsigned count[SP_LEVELS]={
        [0]=58,[41]=248,[30]=88,[20]=30,[37]=55,[18]=8,[19]=8,[11]=23,
        [12]=45,[38]=30,[10]=33,[14]=67,[15]=44,[16]=51,[13]=131
    };
    return level<SP_LEVELS ? count[level] : 0;
}
void stone_side_restore(GdMap *map,unsigned level,const Expedition *e);
void stone_side_floor(Stone *s,const GdCellEvent *event);
void stone_seal_restore(GdMap *map,const Expedition *e,unsigned level);
void stone_ra_restore(Stone *s,GdMap *map,const Expedition *e);
bool stone_ra_event(Stone *s,const GdCellEvent *event);
bool stone_ra_action(Stone *s,const uint8_t *p,const uint8_t *a);
bool stone_ra_key(Stone *s,unsigned hand);
bool stone_rays(Stone *s,unsigned hand);
void stone_prepare_tomb(GdMap *map,const Expedition *e);
bool stone_awaken(Stone *s,unsigned hand);
void stone_remark(Expedition *e,unsigned flag,unsigned line);
bool stone_battle_gate(Stone *s);
void stone_battle_step(Stone *s,unsigned previous_level);
void stone_battle_pickup(Stone *s);
bool stone_return_scroll(Stone *s,unsigned hand);
void stone_battle_tick(Stone *s);
bool stone_finale(Stone *s,SDL_Renderer *renderer,bool *quit);
bool stone_can_see_watchers(const Expedition *e);
void stone_set_walls(GdMap *map,unsigned level,const Expedition *e);
bool stone_chain(Stone *s);
void stone_lightning_trap(Stone *s,unsigned x,unsigned y,unsigned direction);
void stone_set_trap(Stone *s,unsigned x,unsigned y,unsigned direction);
void stone_royal_restore(Stone *s,GdMap *map,const Expedition *e);
bool stone_royal_floor(Stone *s,const GdCellEvent *event);
bool stone_lower_event(Stone *s,const GdCellEvent *event);
bool stone_watcher_door(Stone *s,unsigned npc);
static inline bool stone_controls(unsigned level) {return level==0 || level==11 || level==20 || level==18 || level==2 || level==30 || level==12 || level==13 || level==10 || level==14 || level==15;}
static inline unsigned stone_buttons(const Expedition *e) {
    if (!e->level) return e->shrine_switches;
    if (e->level==11) return e->excavation_switches;
    if (e->level==20) return e->ra_switches;
    if (e->level==30) return (unsigned)e->royal_switches;
    if (e->level==13) return e->lower_switches;
    if (e->level==14) return e->set_switches;
    if (e->level==15) return e->maze_switches;
    return e->level==10 ? e->cat_buttons : e->buttons;
}
static inline bool stone_flag(const Expedition *e,unsigned id) {
    return id<256 && (e->flags[id/8]&(1u<<(id%8)));
}
static inline void stone_set_flag(Expedition *e,unsigned id,bool on) {
    if (id>=256) return;
    if (on) e->flags[id/8]|=1u<<(id%8);
    else e->flags[id/8]&=~(1u<<(id%8));
}
bool stone_village_valid(const GameData *game,const Expedition *e);
bool stone_village_start(Stone *s,unsigned npc,bool council);
unsigned stone_verse_delay(const Stone *s);
bool stone_village_choose(Stone *s,unsigned choice);
bool stone_village_draw(Stone *s);
bool stone_council(const GdPlacement *p);
bool stone_supplies(Stone *s);
bool stone_resisted(Stone *s,StoneHero *hero);
void stone_shadow_hit(Stone *s,unsigned hero);
void stone_recover(Expedition *e);
bool stone_mage_scroll_user(const StoneHero *h);
bool stone_invisibility(Stone *s,unsigned caster);
bool stone_create_water(Stone *s,unsigned caster);
bool stone_scroll_targeted(unsigned item);
bool stone_scroll_user(const StoneHero *h);
bool stone_scroll(Stone *s,unsigned caster,unsigned item,unsigned target);
bool stone_potion(Stone *s,unsigned hero);
bool stone_ointment(Stone *s,unsigned hero);
void stone_hazard(Stone *s);
bool stone_cat_floor(Stone *s,int x,int y);
bool stone_wall_use(Stone *s,int x,int y);
void stone_doors(GdMap *map,unsigned open,unsigned passages);
const uint8_t *stone_plate(Stone *s,int x,int y,int face);
void stone_desert_tick(Stone *s);
bool stone_lute(Stone *s);
void stone_escort(Stone *s,bool transition);
void stone_dismiss(Stone *s);
bool stone_create(Stone *s);
bool stone_choose(Stone *s,unsigned choice);
bool stone_available(const Stone *s,unsigned choice);
void stone_name(Stone *s,const char *text);
unsigned stone_heat(const Stone *s);
void stone_environment(Stone *s,bool entered);
void stone_tick(Stone *s,unsigned ticks);
void stone_attack(Stone *s,unsigned hand);
void stone_restore_foes(Stone *s);
void stone_restore_items(Stone *s);
bool stone_quick_party(Stone *s,StoneHero *party);
bool stone_well_event(const Stone *s,int x,int y);
StoneScore *stone_world_score(Stone *s);
bool stone_enter(Stone *s,unsigned level,double x,double y);
bool stone_start(Stone *s);
bool stone_walk(Stone *s,double forward,double strafe);
bool stone_move(Stone *s,int forward,int strafe);
void stone_turn(Stone *s,double degrees);
bool stone_save(Stone *s,const char *path);
bool stone_resume(Stone *s,const char *path);
enum { LOST_MENU=1, LOST_INJURY, LOST_DIRECTIONS, LOST_MAP, LOST_OFFER, LOST_REPLY, LOST_DECIDE,
       LOST_STAY, LOST_RECONSIDER, LOST_ACCEPT, LOST_TRAVEL };
bool stone_recruit(Stone *s);
bool stone_gloriantha(const GameData *game,Expedition *e);
bool stone_kineta(const GameData *game,Expedition *e);
void stone_restore_companion(Stone *s);
bool stone_lost_draw(Stone *s);
void stone_lost_choose(Stone *s,unsigned choice);
bool stone_contact(Stone *s);
void stone_use(Stone *s,int x,int y,bool pickup);
void stone_notice(Stone *s,const char *message);
bool stone_read(Stone *s,unsigned id);
void stone_render(Stone *s);
bool stone_prepare(Stone *s);
void stone_close(Stone *s);
#endif

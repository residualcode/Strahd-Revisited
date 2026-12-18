#ifndef MEN_PLAY_H
#define MEN_PLAY_H
#include "men_story.h"
#include "audio.h"
typedef struct {
    uint8_t open[64],taken[64];
    int16_t hp[64];
    uint16_t x[64],y[64]; /* moving actors, 8.8 */
} MenLevel;
enum { MEN_MAX_SHOTS=150 };
typedef struct {
    int32_t x,y;
    uint8_t kind,direction,frame,reserved;
} MenShot;
typedef struct {
    uint64_t disabled,changed;
} MenTriggers;
typedef struct {
    MenUI ui;
    MenStory story;
    int level;
    double x,y,angle;
    MenLevel areas[56];
    uint32_t armor[4];
    uint32_t web_ms[4];
    uint32_t flight_ms,levitation_ms,raised;
    MenTriggers triggers[MEN_LEVELS];
    MenShot shots[MEN_MAX_SHOTS];
    uint32_t count,phase;
    /* Version 6. Keep the previous payload intact for older saves. */
    uint64_t gate_clock;
    uint32_t quest,poison;
    /* Version 7. Area 35 has 63 initial actors and two crawler plates.
       The final actor cannot fit the 64 slots of a legacy MenLevel. */
    int16_t crawler_hp;
    uint16_t crawler_x,crawler_y;
    uint16_t river_step;
    uint32_t river_phase;
    uint32_t padding;
    /* Version 8. Fractional frame clock, fixed-point delta and
       separate spell cooldowns survive a save during the leap. */
    uint32_t jump_frame,jump_phase,jump_wait[4];
    int32_t jump_dx,jump_dy;
    /* Version 9. City conversations and House encounters. */
    uint64_t house;
} MenState;
typedef struct {
    MenData *data;
    MenMap map;
    Audio audio;
    MenState state;
    uint64_t now,last_effect,ready[4],next_enemy;
    bool free_move;
    int reply_top[3],reply_bottom[3];
} MenPlay;
bool men_start(MenPlay *g);
bool men_save(MenPlay *g,const char *path);
bool men_load(MenPlay *g,const char *path);
void men_city_draw(MenPlay *g,uint32_t *frame);
void men_city_select(MenPlay *g,int key,int x,int y);
void men_walk(MenPlay *g,double forward,double right);
void men_rest(MenPlay *g);
void men_use(MenPlay *g,int action);
void men_enemies(MenPlay *g);
void men_speech(MenPlay *g,uint32_t *frame);
#endif

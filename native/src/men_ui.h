#ifndef MEN_UI_H
#define MEN_UI_H

#include "men_map.h"

enum { MEN_MENU, MEN_CREATE, MEN_PLAY, MEN_INVENTORY, MEN_AUTOMAP };
typedef struct {
    char name[16];
    int portrait, race, sex, job, alignment, stat[6], hp, max_hp, ac, level, xp, items[24];
    int exceptional, secondary_level;
    uint8_t spells[160];
} MenHero;

typedef struct {
    int mode, selected, cursor, slot, stage, field, map_x, map_y;
    unsigned seed;
    MenHero hero[4];
    char message[80];
    uint8_t seen[56][2048];
} MenUI;

void men_ui_init(MenUI *ui,unsigned seed);
bool men_ui_quick(MenUI *ui,MenData *d);
bool men_ui_companion(MenUI *ui,MenData *d,int slot,int companion);
void men_ui_rest(MenUI *ui);
bool men_ui_tables(MenData *d);
bool men_ui_valid(const MenUI *ui);
int men_ui_input(MenUI *ui,MenData *d,int key,int x,int y);
void men_ui_draw(MenUI *u,bool disguised,MenData *d,uint32_t *frame,int level,int x,int y,int facing,const MenMap *map);
int men_text(MenData *d,uint32_t *frame,int x,int y,int width,uint32_t argb,const char *msg);
#endif

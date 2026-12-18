#ifndef MEN_EVENTS_H
#define MEN_EVENTS_H
#include "men_play.h"

bool men_controls(int level);
bool men_event_restore(MenMap *m,MenState *s);
bool men_switch(MenPlay *g,int x,int y);
void men_horn(MenPlay *g);
void men_cross(MenPlay *g,int x,int y,int field);
void men_projectiles(MenPlay *g,uint64_t elapsed);
void men_show_projectiles(MenPlay *g);
#endif

#ifndef MEN_PATROL_H
#define MEN_PATROL_H

#include "men_play.h"

/* Reserve positions before restoring ordinary map state. Apply the patrol
   visibility rules after restoring the saved actor and object positions. */
bool men_patrol_prepare(MenMap *m,MenState *s);
void men_patrol_restore(MenMap *m,MenState *s);
void men_patrol_start(MenPlay *g);
void men_patrol_death(MenPlay *g,int index);

#endif

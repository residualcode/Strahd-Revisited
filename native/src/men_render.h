#ifndef MEN_RENDER_H
#define MEN_RENDER_H
#include "men_map.h"
#include "scene.h"
void men_render(MenData *d,MenMap *map,SceneWorkspace *workspace,uint32_t *frame,
                double x,double y,double degrees,uint64_t ticks);
void men_boat(MenData *d,const MenMap *map,uint32_t *frame,double angle);
#endif

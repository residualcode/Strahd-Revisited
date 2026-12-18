#ifndef MEN_UNDERDARK_H
#define MEN_UNDERDARK_H
#include "men_play.h"

enum {
    MEN_AUDIENCE=1, MEN_HUNT=2, MEN_HULK=4, MEN_FUNGUS=8,
    MEN_RESCUED=16, MEN_OFFERED=32, MEN_BOOK=64, MEN_CHEST=128,
    MEN_SEARCH=256, MEN_NECKLACE=512, MEN_STONE=1024,
    MEN_SCROLL=2048, MEN_CHASM=4096, MEN_FARE=8192, MEN_CITY=16384,
    MEN_TRADE=32768, MEN_WISH=65536, MEN_FREED=131072
};
enum {
    MEN_PROMISE=1, MEN_GUIDE=2, MEN_DISGUISE=4, MEN_MAP_GIVEN=8,
    MEN_PASSWORD=16, MEN_MANTLE=32, MEN_RETURNED=64, MEN_PATROL=128,
    MEN_ADMITTED=256, MEN_OPENED=512, MEN_INQUIRY=1024, MEN_GREETED=2048,
    MEN_CONTACT=4096, MEN_VERMULEAN=8192, MEN_RAID=16384
};
int men_insignia(const MenUI *u);
bool men_underdark_restore(MenMap *m,MenState *s);
void men_gate_begin(MenPlay *g);
void men_gate_tick(MenPlay *g,uint64_t elapsed);
enum { MEN_TOPICS=-1, MEN_REPLACE=-2 };
bool men_rock(MenPlay *g,int x,int y);
bool men_converse(MenPlay *g,int index);
bool men_answer(MenPlay *g,int choice);
void men_chest(MenPlay *g);
void men_antidote(MenPlay *g);
int *men_carried(MenUI *u,int item);
bool men_spider(MenPlay *g);
#endif

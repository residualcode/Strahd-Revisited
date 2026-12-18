#ifndef MEN_STORY_H
#define MEN_STORY_H
#include "men_ui.h"

typedef struct {
    int text, speaker;
    unsigned flags, fires;
    int choice[3], count;
} MenStory;

bool men_rest_unlocked(const MenStory *story);
bool men_matches(const MenUI *u,int test);
bool men_descent(const MenUI *u, const MenMap *m, int x, int y);
void men_begin(MenStory *, MenUI *, MenData *);
bool men_story(MenStory *, MenUI *, MenData *, MenMap *, int x, int y, int action, int index);
#endif

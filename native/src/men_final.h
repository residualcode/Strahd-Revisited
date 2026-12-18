#ifndef MEN_FINAL_H
#define MEN_FINAL_H
#include "men_play.h"

/* In MenState.house. A single bit records each once-only effect. */
#define MEN_RIZZEN      (UINT64_C(1)<<20)
#define MEN_RITUAL      (UINT64_C(1)<<21)
#define MEN_MALICE_DEAD (UINT64_C(1)<<22)
#define MEN_END         (UINT64_C(1)<<23)
#define MEN_BLACK_KEY   (UINT64_C(1)<<24)
#define MEN_HELM_TAKEN  (UINT64_C(1)<<25)
#define MEN_PRISONERS   (UINT64_C(1)<<26)
#define MEN_ANTECHAMBER (UINT64_C(1)<<27)

bool men_final_restore(MenMap *m,MenState *s);
void men_final_group(MenPlay *g,int param);
bool men_final_answer(MenPlay *g,int choice);
bool men_final_converse(MenPlay *g,int index);
bool men_final_chest(MenPlay *g);
/* Called after a lethal hit. True when the two closing films are due. */
bool men_final_kill(MenPlay *g,int type_id);
#endif

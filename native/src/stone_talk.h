#ifndef STONE_TALK_H
#define STONE_TALK_H

#include "game_data.h"

/* Compose a party remark on the current 320 x 400 exploration screen.
   IDs address T and RES1 directly. */
bool stone_talk_draw(GameData *game, uint32_t *pixels, unsigned text_id, unsigned portrait_resource);

/* First contact with the blind seer with two founding characters.
   T/373..380 are the active lines. 381 marks the end of the exchange. */
bool stone_seer_draw(GameData *game, uint32_t *pixels, unsigned line,
                     const char *first_name, const char *second_name,
                     unsigned portrait_a, unsigned portrait_b);
/* Word 510 in the opening exchange calls 42 original presentation frames. */
bool stone_drawing(GameData *game,uint32_t *pixels,unsigned step);
bool stone_seer_next(GameData *game, unsigned *line);

#endif

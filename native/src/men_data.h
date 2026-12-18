#ifndef MEN_DATA_H
#define MEN_DATA_H
#include "game_data.h"
typedef struct MenData MenData;
MenData *men_open(const char *directory);
void men_close(MenData *d);
GameData *men_game(MenData *d);
bool men_record(MenData *d,int archive,int slot,const unsigned char **bytes,size_t *len);
bool men_file(MenData *d,const char *name,const unsigned char **bytes,size_t *len);
void men_blit(MenData *d,uint32_t *frame,int archive,int slot,int pal,int x,int y,int key);
const uint8_t *men_image(MenData *d,int archive,int slot,int *w,int *h);
const GdSprite *men_sprite(MenData *d,int archive,int slot);
const uint8_t *men_texture(MenData *d,int slot,int height);
enum { MEN_ROWS=384 };
#endif

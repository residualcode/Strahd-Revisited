#ifndef STRAHD_MENU_H
#define STRAHD_MENU_H

#include "game_data.h"

enum { MENU_WIDTH = 320, MENU_HEIGHT = 400, MENU_DISPLAY_HEIGHT = 240, MENU_ENTRANCE = 14 };
typedef enum {
    MENU_NONE = -1, MENU_REPLAY, MENU_CONTINUE, MENU_CREATE, MENU_QUIT, MENU_QUICK, MENU_SETTINGS, MENU_CHOICES
} MenuChoice;

typedef struct {
    uint8_t *pixels;
    unsigned width, height;
    int transparent;
} MenuImage;

typedef struct {
    MenuImage images[9];
    uint32_t *frame;
    uint8_t *font;
    uint8_t widths[128], transparent;
    unsigned glyph_width, glyph_height;
} MainMenu;

bool menu_open(MainMenu *menu, GameData *game);
void menu_close(MainMenu *menu);
void menu_draw(MainMenu *menu, const GameData *game, MenuChoice selected, unsigned entrance);
void menu_shortcuts(MainMenu *menu, MenuChoice selected, const char *notice);
MenuChoice menu_hit(const GameData *game, float x, float y);
MenuChoice menu_navigate(MenuChoice selected, int direction);

#endif

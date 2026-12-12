#include "menu.h"

#include <stdlib.h>

static const unsigned dimensions[][2] = {
    {320,400}, {168,70}, {240,114}, {208,191}, {168,55},
    {144,12}, {112,10}, {128,12}, {80,12}
};

void menu_close(MainMenu *menu) {
    for (unsigned i = 0; i < sizeof(menu->images)/sizeof(*menu->images); ++i) free(menu->images[i].pixels);
    free(menu->frame);
    free(menu->font);
    *menu = (MainMenu){0};
}

bool menu_open(MainMenu *menu, GameData *game) {
    unsigned asset = 0;
    for (; asset < sizeof(dimensions)/sizeof(*dimensions); ++asset) {
        unsigned id = game->interface_base+0x52+asset, image = 0;
        const uint8_t *raw;
        size_t size;
        for (; image < game->image_count; ++image)
            if (game->images[image].archive == 0 && game->images[image].index == id) break;
        MenuImage *art = &menu->images[asset];
        if (!gd_entry(&game->resources[0], id, &raw, &size) || size < 13
            || !gd_decode_image(game, image, &art->pixels, &art->width, &art->height)
            || art->width != dimensions[asset][0] || art->height != dimensions[asset][1]) break;
        art->transparent = raw[12] ? raw[10] : -1;
    }
    if (asset == sizeof(dimensions)/sizeof(*dimensions) && game->palette_count > 12) {
        menu->frame = malloc(MENU_WIDTH*MENU_HEIGHT*sizeof(*menu->frame));
        if (menu->frame && gd_decode_font(game, 5, &menu->font, menu->widths,
                                        &menu->glyph_width, &menu->glyph_height, &menu->transparent)) return true;
    }
    menu_close(menu);
    snprintf(game->error, sizeof(game->error), "Cannot load original title menu art (component %u)", asset);
    return false;
}

static void blit(MainMenu *menu, unsigned asset, const uint32_t *palette, int x, int y) {
    const MenuImage *image = &menu->images[asset];
    for (int j = 0; j < (int)image->height; ++j) {
        if (y+j < 0 || y+j >= MENU_HEIGHT) continue;
        for (int i = 0; i < (int)image->width; ++i) {
            if (x+i < 0 || x+i >= MENU_WIDTH) continue;
            unsigned index = image->pixels[j*image->width+i];
            if ((int)index != image->transparent) menu->frame[(y+j)*MENU_WIDTH+x+i] = palette[index];
        }
    }
}

void menu_draw(MainMenu *menu, const GameData *game, MenuChoice selected, unsigned entrance) {
    const uint32_t *palette = game->palettes[12];
    const OriginalPosition *placements = game->original.title_positions;
    const OriginalPosition *starts = game->original.title_entrance;
    blit(menu, 0, palette, 0, 0);
    for (unsigned i = 1; i < 5; ++i) {
        OriginalPosition p = placements[i];
        int x = p.x, y = p.y;
        if (entrance < MENU_ENTRANCE) {
            /* The DOS title entrance rounds travel per moving element, then paints the final layout. */
            OriginalPosition start = starts[i-1];
            int dx = x-start.x, dy = y-start.y;
            int step = (int)entrance;
            x = start.x+(dx < 0 ? -1 : 1)*(abs(dx)*step+7)/MENU_ENTRANCE;
            y = start.y+(dy < 0 ? -1 : 1)*(abs(dy)*step+7)/MENU_ENTRANCE;
        }
        blit(menu, i, palette, x, y);
    }
    if (entrance >= MENU_ENTRANCE && selected >= MENU_REPLAY && selected <= MENU_QUIT) {
        unsigned asset = 5+(unsigned)selected;
        blit(menu, asset, palette, placements[asset].x, placements[asset].y);
    }
}

MenuChoice menu_hit(const GameData *game, float x, float y) {
    /* Avoid accidental actions over title art or the letterbox margins. */
    const int *edges = game->original.title_option_edges;
    if (!(x >= 0 && x < MENU_WIDTH && y >= 0 && y < MENU_HEIGHT)) return MENU_NONE;
    for (unsigned i = 0; i < 4; ++i)
        if (x >= 27 && x < 183 && y >= edges[i] && y < edges[i+1]) return (MenuChoice)i;
    if (x >= 214 && x < 315) {
        if (y >= 270 && y < 291) return MENU_QUICK;
        if (y >= 294 && y < 315) return MENU_SETTINGS;
    }
    return MENU_NONE;
}

static void shortcut(MainMenu *menu, const char *name, int top, bool selected) {
    uint32_t color = selected ? 0xfff9d989u : 0xffe6d4b8u;
    for (int y = top; y < top+21; ++y)
        for (int x = 214; x < 315; ++x)
            menu->frame[y*MENU_WIDTH+x] = (y == top || y == top+20 || x == 214 || x == 314)
                ? (selected ? 0xffb2874bu : 0xff726052u) : 0xff211c21u;
    unsigned x = 220;
    for (; *name && x < 305; ++name) {
        unsigned ch = (unsigned char)*name;
        if (ch >= 128) continue;
        const uint8_t *glyph = menu->font+(size_t)ch*menu->glyph_height*menu->glyph_width;
        for (unsigned y = 0; y < menu->glyph_height && y < 17; ++y)
            for (unsigned i = 0; i < menu->glyph_width && x+i < 311; ++i)
                if (glyph[y*menu->glyph_width+i] != menu->transparent)
                    menu->frame[(top+3+y)*MENU_WIDTH+x+i] = color;
        x += menu->widths[ch];
    }
}

void menu_shortcuts(MainMenu *menu, MenuChoice selected, const char *notice) {
    shortcut(menu, "Quick Start", 270, selected == MENU_QUICK);
    shortcut(menu, "Settings", 294, selected == MENU_SETTINGS);
    if (notice) shortcut(menu, notice, 318, false);
}

MenuChoice menu_navigate(MenuChoice selected, int direction) {
    if (selected == MENU_NONE) return direction < 0 ? MENU_SETTINGS : MENU_REPLAY;
    return (MenuChoice)((selected+MENU_CHOICES+(direction < 0 ? -1 : 1))%MENU_CHOICES);
}

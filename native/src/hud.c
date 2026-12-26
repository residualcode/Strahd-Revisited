#include "hud.h"
#include "profile.h"

#include <stdlib.h>
#include <math.h>

static uint8_t *load_art(GameData *game, unsigned archive, unsigned resource,
                         unsigned width, unsigned height) {
    for (unsigned i = 0; i < game->image_count; ++i) {
        const GdImageRef *ref = &game->images[i];
        if (ref->archive != archive || ref->index != resource) continue;
        if (ref->width != width || ref->height * ref->count != height) break;
        uint8_t *pixels = NULL;
        unsigned decoded_width, decoded_height;
        if (gd_decode_image(game, i, &pixels, &decoded_width, &decoded_height)) return pixels;
        break;
    }
    return NULL;
}

bool hud_load(Hud *hud, GameData *game, const Campaign *campaign, unsigned theme) {
    if (!game->sprite_bases_available) return false;
    Hud next = {.theme = theme};
    /* C+0x1f90c selects three RES0 entries per level palette. */
    unsigned frame_base = game->interface_base + 3*theme + 1;
    for (unsigned half = 0; half < 2; ++half) {
        next.frame[half] = load_art(game, 0, frame_base + half, HUD_WIDTH, HUD_HEIGHT);
        if (!next.frame[half]) {
            hud_free(&next);
            return false;
        }
    }
    /* The third RES0 entry supplies the twelve pieces that project into
       the viewport. Assemble once at VGA resolution before either scaling
       pass, so odd y origins keep their phase across the two frame halves. */
    enum { W = 32, H = 21, PIECES = sizeof(game->original.hud_trim)/sizeof(OriginalPosition) };
    uint8_t *trim = load_art(game, 0, frame_base+2, W, H*PIECES);
    if (!trim) {
        hud_free(&next);
        return false;
    }
    for (unsigned i = 0; i < PIECES; ++i) {
        OriginalPosition p = game->original.hud_trim[i];
        for (int j = 0; j < W*H; ++j) {
            int x = p.x+j%W, y = p.y+j/W;
            uint8_t color = trim[i*W*H+j];
            if (color == 254 || x < 0 || x >= HUD_WIDTH || y < 0 || y >= 2*HUD_HEIGHT) continue;
            next.frame[y/HUD_HEIGHT][(y%HUD_HEIGHT)*HUD_WIDTH+x] = color;
        }
    }
    free(trim);
    unsigned base = game->interface_base;
    next.compass = load_art(game,0,base+44,232,14);
    next.hands = load_art(game,0,base+45,16,64);
    next.books = load_art(game,0,base+31+theme,16,128);
    next.recovering = load_art(game,0,base+92,16,32);
    next.inactive = load_art(game,0,base+16+theme,56,120);
    next.portrait_frame = load_art(game,0,base+36+theme,56,85);
    if (!next.compass || !next.hands || !next.books || !next.recovering || !next.inactive || !next.portrait_frame) {
        hud_free(&next);
        return false;
    }
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        int offset = campaign->party[i].portrait_offset;
        if (offset >= 0)
            next.portraits[i] = load_art(game, 1, game->portrait_base + (unsigned)offset,
                                         HUD_PORTRAIT_W, HUD_PORTRAIT_H * 2);
        if (campaign->companion[i] && !next.portraits[i]) {
            hud_free(&next);
            return false;
        }
    }
    hud_free(hud);
    *hud = next;
    return true;
}

void hud_free(Hud *hud) {
    for (unsigned half = 0; half < 2; ++half) free(hud->frame[half]);
    for (unsigned i = 0; i < PARTY_CAPACITY; ++i) free(hud->portraits[i]);
    free(hud->compass);
    free(hud->hands);
    free(hud->books);
    free(hud->recovering);
    free(hud->inactive);
    free(hud->portrait_frame);
    *hud = (Hud){0};
}

static void draw_scanlines(uint32_t *dest, unsigned stride, const uint8_t *source,
                           unsigned w, unsigned h, const uint32_t *palette, bool transparent,
                           unsigned source_step, unsigned scale) {
    /* Map both VGA rows onto three Enhanced rows. Classic stays one to one. */
    for (unsigned y = 0; y < h*scale; ++y) {
        const uint8_t *row = source + y*source_step/scale*w;
        for (unsigned x = 0; x < w; ++x) {
            unsigned index = row[x];
            if (transparent && index == 254) continue;
            for (unsigned sx = 0; sx < scale; ++sx)
                dest[y*stride+x*scale+sx] = palette[index];
        }
    }
}

/* Keep the lower VGA scanlines identical in both presentations. */
void hud_draw_panel(const Hud *hud, const Campaign *campaign, uint32_t *frame, const uint32_t *palette) {
    draw_scanlines(frame+260*HUD_WIDTH,HUD_WIDTH,hud->frame[1]+60*HUD_WIDTH,
                   HUD_WIDTH,140,palette,true,1,1);
    const unsigned stride = HUD_WIDTH;
    for (unsigned i = 0; i < PARTY_CAPACITY; ++i) {
        if (!hud->portraits[i]) continue;
        if (hud->portrait_frame) {
            unsigned left = 1+hud_party_offset(i);
            for (unsigned y = 0; y < 85; ++y) for (unsigned j = 0; j < 56 && left+j < stride; ++j) {
                unsigned ink = hud->portrait_frame[y*56+j];
                if (ink != 254) frame[(310+y)*stride+left+j] = palette[ink];
            }
        }
        unsigned x = HUD_PORTRAIT_X + hud_party_offset(i);
        unsigned y = 2*HUD_PORTRAIT_Y;
        draw_scanlines(frame + y*stride + x, stride, hud->portraits[i],
                       HUD_PORTRAIT_W, 2*HUD_PORTRAIT_H, palette, false, 1, 1);
    }
    for (unsigned i = 0; i < campaign_size(campaign); ++i) {
        unsigned x = HUD_METER_X+hud_party_offset(i);
        unsigned rows = hud_health_rows(&campaign->party[i]);
        unsigned first = 2*HUD_PORTRAIT_Y, end = first+2*HUD_PORTRAIT_H;
        for (unsigned y = end-rows; y < end; ++y)
            for (unsigned j = 0; j < 4; ++j)
                frame[y*HUD_WIDTH+x+j] = palette[rows > 20 ? 0x43 : 0x57];
    }
}

void hud_draw_art(const Hud *hud, uint32_t *frame, unsigned stride, const uint32_t *palette) {
    /* The lower panel is composited separately with live instruments. */
    draw_scanlines(frame,stride,hud->frame[0],HUD_WIDTH,100,palette,true,2,HUD_SCALE);
    draw_scanlines(frame+300*stride,stride,hud->frame[1],HUD_WIDTH,30,palette,true,2,HUD_SCALE);
}

/* RES0 interface +44 is a repeating 192-column strip with a 40-column
   overrun. DOS heading 0 (positive map y) centers E, 90 centers N. */
unsigned hud_heading(double yaw) {
    long column = lround(168 - remainder(yaw,6.283185307179586)*192/6.283185307179586);
    return (unsigned)((column+192)%192);
}

static void compass(const Hud *hud, uint32_t *frame, const uint32_t *palette, double yaw) {
    unsigned start = hud_heading(yaw);
    /* Keep the original frame as the aperture mask. */
    for (unsigned y = 273; y < 292; ++y) for (unsigned x = 137; x < 183; ++x) {
        unsigned color = hud->frame[1][(y-200)*320+x];
        if (color == 254 && x >= 140 && x < 180 && y >= 276 && y < 290) {
            unsigned edge = x < 160 ? x-140 : 179-x;
            static const unsigned shade[] = {7,6,5,4,3,2,2,1,1,1};
            color = hud->compass[(y-276)*232+start+x-140];
            if (edge < 10 && color >= 8 && color <= 24) color -= shade[edge];
        }
        if (color == 254) continue;
        frame[y*320+x] = palette[color];
    }
}

static void outline(uint32_t *p, unsigned w, unsigned h, uint32_t color) {
    for (unsigned x = 0; x < w; ++x) p[x] = p[(h-1)*320+x] = color;
    for (unsigned y = 0; y < h; ++y) p[y*320] = p[y*320+w-1] = color;
}

void hud_instruments(const Hud *hud, InventoryArt *art, GameData *game, const Campaign *party,
                     uint32_t *frame, unsigned palette, double yaw) {
    if (!hud->compass) return;
    const uint32_t *pal = game->palettes[palette];
    compass(hud,frame,pal,yaw);
    for (unsigned i = 0; i < PARTY_CAPACITY; ++i) {
        unsigned left = hud_party_offset(i);
        if (i >= campaign_size(party)) {
            for (unsigned y = 0; y < 120; ++y) for (unsigned j = 0; j < 56 && left+2+j < 320; ++j) {
                unsigned ink = hud->inactive[y*56+j];
                if (ink != 254) frame[(275+y)*320+left+2+j] = pal[ink];
            }
            continue;
        }
        const CampaignMember *pc = &party->party[i];
        unsigned x = left+4;
        uint32_t *portrait = frame+312*320+x;
        if (pc->conditions) outline(portrait+321,46,78,pal[0x53]);
        if (!campaign_can_act(pc)) {
            for (unsigned y = 0; y < 80; ++y) for (unsigned j = 0; j < 44; ++j) {
                uint32_t rgb = portrait[y*320+j];
                unsigned gray = ((rgb>>16&255)*3+(rgb>>8&255)*6+(rgb&255))/10;
                portrait[y*320+j] = pal[8+gray*17/256];
            }
        }
        for (unsigned hand = 0; hand < PARTY_HANDS; ++hand) {
            int id = pc->inventory[HAND_RIGHT+hand];
            unsigned col = x+33*hand;
            uint32_t *p = frame+276*320+col;
            for (unsigned y = 0; y < 32; ++y) for (unsigned j = 0; j < 16; ++j) p[y*320+j] = pal[0];
            if (id < 0) draw_scanlines(p,320,hud->hands+512*hand,16,32,pal,true,1,1);
            else hud_classic_item(art,game,frame,palette,(unsigned)id,col,276);
            if (pc->hand_ready[hand] > party->combat_tick)
                draw_scanlines(p,320,hud->recovering,16,32,pal,true,1,1);
            if (i*2+hand == party->next_hand) outline(p,16,32,pal[0x43]);
        }
        bool priest = campaign_spell_slots(game,pc,SPELL_PRIEST,0) != 0;
        bool mage = campaign_spell_slots(game,pc,SPELL_MAGE,0) != 0;
        if (priest || mage) {
            unsigned book = (mage ? 0 : 1) + (party->spell_ready > party->combat_tick ? 2 : 0);
            draw_scanlines(frame+276*320+x+17,320,hud->books+512*book,16,32,pal,true,1,1);
        }
    }
}

void hud_draw_classic(const Hud *hud, const Campaign *campaign, uint32_t *frame, const uint32_t *palette) {
    draw_scanlines(frame, HUD_WIDTH, hud->frame[0], HUD_WIDTH, HUD_HEIGHT, palette, true, 1, 1);
    draw_scanlines(frame+HUD_HEIGHT*HUD_WIDTH, HUD_WIDTH, hud->frame[1], HUD_WIDTH, 60, palette, true, 1, 1);
    hud_draw_panel(hud,campaign,frame,palette);
}

int hud_party_member_at(float x, float y) {
    if (y < 137*HUD_SCALE || y >= (HUD_PORTRAIT_Y + HUD_PORTRAIT_H)*HUD_SCALE) return -1;
    for (unsigned i = 0; i < PARTY_CAPACITY; ++i) {
        int left = (HUD_PORTRAIT_X - 1 + (int)hud_party_offset(i))*HUD_SCALE;
        if (x >= left && x < left + (HUD_PORTRAIT_W+1)*HUD_SCALE) return (int)i;
    }
    return -1;
}

bool hud_party_at(float x, float y) { return hud_party_member_at(x, y) >= 0; }

unsigned hud_health_rows(const CampaignMember *member) {
    if (member->hp <= 0 || member->max_hp <= 0) return 0;
    if (member->hp >= member->max_hp) return HUD_PORTRAIT_H*2;
    return (unsigned)((member->hp * HUD_PORTRAIT_H*2 + member->max_hp/2)/member->max_hp);
}

static bool shorter_body(const CampaignMember *member) {
    return member->race >= 2 && member->race <= 4;
}

InventoryRect inventory_slot_rect(const CampaignMember *member, unsigned slot) {
    if (slot < PACK_SLOTS) return (InventoryRect){5+18*(int)(slot%4), 148+17*(int)(slot/4), 16, 17};
    /* C+0x12334 uses two body-specific rectangles, with small digitization
       adjustments here to make the visible equipment and empty targets usable. */
    static const InventoryRect equipment[] = {
        {3,124,16,16}, {61,124,16,16},
        {3,57,24,66}, {53,57,24,66}, {27,86,26,34}, {30,64,20,13},
        {34,77,11,9}, {17,65,15,17}, {16,89,12,10},
    };
    if (slot >= CAMPAIGN_SLOTS) return (InventoryRect){0};
    InventoryRect rect = equipment[slot-PACK_SLOTS];
    if (slot >= HAND_RIGHT && shorter_body(member)) rect.y += 9;
    return rect;
}

int inventory_slot_at(const CampaignMember *member, int x, int y) {
    /* Small equipment regions take precedence over the torso and hands. */
    static const unsigned priority[] = {
        HEAD_ARMOR, GLOVES, BELT_CONTAINER, BODY_ACCESSORY, BODY_ARMOR,
        HAND_RIGHT, HAND_LEFT, ACCESSORY_LEFT, ACCESSORY_RIGHT
    };
    for (unsigned i = 0; i < CAMPAIGN_SLOTS; ++i) {
        unsigned slot = i < PACK_SLOTS ? i : priority[i-PACK_SLOTS];
        InventoryRect r = inventory_slot_rect(member, slot);
        if (x >= r.x && x < r.x+r.w && y >= r.y && y < r.y+r.h) return (int)slot;
    }
    return -1;
}

void inventory_art_free(InventoryArt *art) {
    for (unsigned i = 0; i < art->count; ++i) free(art->pixels[i]);
    free(art->pixels);
    *art = (InventoryArt){0};
}

static bool inventory_cache(InventoryArt *art, const GameData *game) {
    if (!art->pixels && game->image_count) {
        art->pixels = calloc(game->image_count, sizeof(*art->pixels));
        if (art->pixels) art->count = game->image_count;
    }
    return art->pixels != NULL;
}

static bool draw_item_cursor(InventoryArt *art, GameData *game, uint32_t *frame, unsigned palette,
                             unsigned type, int x, int y, bool inventory) {
    const uint8_t *item = campaign_item(game, type);
    if (!item || palette >= game->palette_count || !inventory_cache(art, game)) return false;
    unsigned id = campaign_item_icon(item);
    for (unsigned i = 0; i < art->count; ++i) {
        const GdImageRef *ref = &game->images[i];
        if (ref->archive != 1 || ref->index != id) continue;
        unsigned w = ref->width, h = ref->height*ref->count;
        if (!art->pixels[i] && !gd_decode_image(game, i, &art->pixels[i], &w, &h)) return false;
        int sx = inventory ? HUD_SCALE : 1, sy = sx;
        int row_step = inventory ? 2 : 1;
        int width = inventory ? HUD_WIDTH*HUD_SCALE : CLASSIC_W;
        int height = inventory ? HUD_HEIGHT*HUD_SCALE : CLASSIC_H;
        for (int dy = 0; dy < (int)h && dy < 32; dy += row_step)
            for (int dx = 0; dx < (int)w && dx < 16; ++dx) {
                unsigned index = art->pixels[i][dy*w+dx];
                if (index == 254) continue;
                for (int row = y+dy/row_step*sy; row < y+dy/row_step*sy+sy && row < height; ++row)
                    for (int col = x+dx*sx; col < x+dx*sx+sx && col < width; ++col)
                        if (row >= 0 && col >= 0) frame[row*width+col] = game->palettes[palette][index];
            }
        return true;
    }
    return false;
}

bool hud_classic_item(InventoryArt *art, GameData *game, uint32_t *frame, unsigned palette,
                      unsigned type, int x, int y) {
    return draw_item_cursor(art, game, frame, palette, type, x, y, false);
}

bool hud_inventory_cursor(InventoryArt *art, GameData *game, uint32_t *frame, unsigned palette,
                          unsigned type, int x, int y) {
    return draw_item_cursor(art, game, frame, palette, type, x, y, true);
}

typedef struct {
    InventoryArt *art;
    bool classic;
    GameData *game;
    uint32_t *frame;
    unsigned stride;
    const uint32_t *palette;
} InventoryCanvas;

static void inventory_layer(const InventoryCanvas *canvas, unsigned archive, unsigned id,
                            int x, int raw_y, bool mask, bool reflected, unsigned frame) {
    GameData *game = canvas->game;
    for (unsigned i = 0; i < game->image_count; ++i) {
        const GdImageRef *ref = &game->images[i];
        if (ref->archive != archive || ref->index != id) continue;
        uint8_t **pixels = &canvas->art->pixels[i];
        unsigned w = ref->width, h = ref->height * ref->count;
        if (!*pixels && !gd_decode_image(game, i, pixels, &w, &h)) {
            game->error[0] = '\0';
            return;
        }
        if (archive==2 && id==17) {
            if (frame>=ref->count) return;
            h=ref->height;
        }
        /* Preserve every VGA scanline on Classic inventory pages. */
        for (unsigned y=canvas->classic ? 0 : (unsigned)raw_y%2; y<h; y+=canvas->classic ? 1 : 2) {
            unsigned line=raw_y+y;
            unsigned top=canvas->classic ? line*HUD_SCALE/2 : line/2*HUD_SCALE;
            unsigned end=canvas->classic ? (line+1)*HUD_SCALE/2 : top+HUD_SCALE;
            if (end>HUD_HEIGHT*HUD_SCALE) break;
            for (unsigned col = 0; col < w; ++col) {
                int screen_x = x+(int)(reflected ? w-1-col : col);
                if (screen_x < 0 || screen_x >= HUD_WIDTH) continue;
                unsigned index = (*pixels)[(frame*h+y)*w+col];
                if (mask && index == 254) continue;
                for (unsigned dy=top;dy<end;++dy)
                    for (unsigned dx = 0; dx < HUD_SCALE; ++dx)
                        canvas->frame[dy*canvas->stride + screen_x*HUD_SCALE+dx] =
                            canvas->palette[index];
            }
        }
        return;
    }
}

static void inventory_blit(const InventoryCanvas *canvas,unsigned archive,unsigned id,
                           int x,int raw_y,bool mask) {
    inventory_layer(canvas,archive,id,x,raw_y,mask,false,0);
}

static unsigned equipment_width(const GameData *game, unsigned id) {
    for (unsigned i = 0; i < game->image_count; ++i)
        if (game->images[i].archive == 1 && game->images[i].index == id) return game->images[i].width;
    return 0;
}

static void inventory_draw_member(const InventoryCanvas *canvas, const CampaignMember *member, int x, bool sheet) {
    const GameData *game = canvas->game;
    inventory_blit(canvas, 2, 0, x, 0, true);
    if (member->portrait_offset >= 0)
        inventory_blit(canvas, 1, game->portrait_base + (unsigned)member->portrait_offset, x+3, 16, false);
    inventory_blit(canvas, 2, sheet ? 0x24 : 1, x+56, 69, false);
    if (sheet) return;
    inventory_blit(canvas, 2, 4, x, 296, false);
    bool short_body = shorter_body(member);
    inventory_blit(canvas, 2, 5+2*short_body+member->sex, x, 114, false);

    for (unsigned slot = 0; slot < PACK_SLOTS; ++slot) {
        int type = member->inventory[slot];
        const uint8_t *item = campaign_item(game, (unsigned)type);
        if (!item) continue;
        int px = type == 0xa6 ? x : x+5+(int)(slot%4)*18;
        int y = type == 0xa6 ? 295 : 297+(int)(slot/4)*34;
        inventory_blit(canvas, 1, campaign_item_icon(item), px, y, true);
    }
    for (unsigned slot = ACCESSORY_LEFT; slot <= ACCESSORY_RIGHT; ++slot) {
        const uint8_t *item = campaign_item(game, (unsigned)member->inventory[slot]);
        if (!item) continue;
        int ring_x = x+(slot == ACCESSORY_LEFT ? 3 : 61);
        /* C+0x10dc4 and C+0x10e20 clear the occupied ring cell. */
        for (int row = 124*HUD_SCALE; row < 140*HUD_SCALE; ++row)
            for (int col = ring_x*HUD_SCALE; col < (ring_x+16)*HUD_SCALE; ++col)
                canvas->frame[row*canvas->stride+col] = canvas->palette[0];
        inventory_blit(canvas, 1, campaign_item_icon(item), ring_x, 248, true);
    }
    /* Original body draw order and overlay positions at C+0x10bbc. */
    static const unsigned body_order[] = {
        BELT_CONTAINER, BODY_ARMOR, GLOVES, HEAD_ARMOR, BODY_ACCESSORY, HAND_RIGHT, HAND_LEFT
    };
    for (unsigned i = 0; i < sizeof(body_order)/sizeof(*body_order); ++i) {
        unsigned slot = body_order[i];
        int type = member->inventory[slot];
        const uint8_t *item = campaign_item(game, (unsigned)type);
        if (!item) continue;
        unsigned icon = campaign_item_icon(item);
        int raw_y = 114+18*short_body;
        if (slot == BELT_CONTAINER || ((slot == HAND_RIGHT || slot == HAND_LEFT)
                                     && campaign_belt_container((unsigned)type))) {
            icon = campaign_item_icon(campaign_item(game, 6)) + (slot != BELT_CONTAINER);
        }
        if (slot == BODY_ARMOR) { icon += short_body; raw_y = 114; }
        if (slot == GLOVES) raw_y = 114+19*short_body;
        if (slot == HEAD_ARMOR) raw_y = 114+20*short_body;
        if (slot == BELT_CONTAINER) raw_y = 114+21*short_body;
        icon += game->equipment_art_base;
        if (slot == BODY_ACCESSORY) inventory_blit(canvas, 1, icon, x, raw_y, true);
        int px = slot == HAND_LEFT || slot == BODY_ACCESSORY
            ? x + (slot == HAND_LEFT ? 79 : 80) - (int)equipment_width(game, icon) : x;
        /* C+10f7a right-aligns the original right-hand image at column
           79. Its transparent grip is off-centre. Reflect about the body
           axis (column 39) to put the gap over the opposite fist. */
        bool mirror=!canvas->classic && slot==HAND_LEFT && item[0x2f]!=2
                    && !campaign_belt_container((unsigned)type);
        inventory_layer(canvas,1,icon,px,raw_y,true,mirror,0);
    }
}

void inventory_draw_art(InventoryArt *art, GameData *game, const Campaign *campaign,
                        uint32_t *frame, unsigned stride, const uint32_t *palette, unsigned sheets, unsigned first, bool classic) {
    if (!inventory_cache(art, game)) return;
    InventoryCanvas canvas = {art, classic, game, frame, stride, palette};
    for (unsigned panel = 0; panel < 4; ++panel) {
        unsigned i = first+panel;
        if ((classic || panel < 2) && i < campaign_size(campaign))
            inventory_draw_member(&canvas, &campaign->party[i], 80*(int)panel, (sheets & (1u << i)) != 0);
        else inventory_blit(&canvas, 2, 2, 80*(int)panel, 0, false);
        if (classic && i<campaign_size(campaign) && !(sheets & (1u<<i))) {
            /* C+FED0. The balance tracks burden, including container contents. */
            unsigned band=campaign_load_band(campaign,game,&campaign->party[i]);
            inventory_layer(&canvas,2,17,80*(int)panel+68,16,true,false,band);
            inventory_blit(&canvas,2,16,80*(int)panel+56,16,true);
        }
    }
}

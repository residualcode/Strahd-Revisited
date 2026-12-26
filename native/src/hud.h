#ifndef STRAHD_HUD_H
#define STRAHD_HUD_H

#include "campaign.h"

/* Original adventure window in 320x200 display coordinates. The artwork
   stores two VGA scanlines for each of these vertical units. */
enum {
    HUD_SCALE = 3,
    HUD_WIDTH = 320, HUD_HEIGHT = 200,
    HUD_VIEW_X = 32, HUD_VIEW_Y = 2, HUD_VIEW_W = 256, HUD_VIEW_H = 128,
    HUD_PARTY_SPACING = 53, HUD_PORTRAIT_X = 4, HUD_PORTRAIT_Y = 156,
    HUD_PORTRAIT_W = 48, HUD_PORTRAIT_H = 40,
    HUD_METER_X = 48
};

/* CODE.2 +1f4bc places the second pair to the right of the motion controls. */
static inline unsigned hud_party_offset(unsigned slot) {
    return 211*(slot/2) + HUD_PARTY_SPACING*(slot%2);
}

typedef struct {
    uint8_t *frame[2];
    uint8_t *compass, *hands, *books, *recovering, *inactive, *portrait_frame;
    uint8_t *portraits[PARTY_CAPACITY];
    unsigned theme;
} Hud;

typedef struct {
    uint8_t **pixels; /* Indexed by the shared image directory. */
    unsigned count;
} InventoryArt;

typedef struct { int x, y, w, h; } InventoryRect; /* In 320x200 display pixels. */

bool hud_load(Hud *hud, GameData *game, const Campaign *campaign, unsigned theme);
void hud_free(Hud *hud);
void hud_draw_art(const Hud *hud, uint32_t *frame, unsigned stride, const uint32_t *palette);
unsigned hud_heading(double yaw);
void hud_instruments(const Hud *hud, InventoryArt *art, GameData *game, const Campaign *party,
                     uint32_t *frame, unsigned palette, double yaw);
void hud_draw_panel(const Hud *hud, const Campaign *campaign, uint32_t *frame, const uint32_t *palette);
void hud_draw_classic(const Hud *hud, const Campaign *campaign, uint32_t *frame, const uint32_t *palette);
bool hud_party_at(float x, float y);
int hud_party_member_at(float x, float y);
unsigned hud_health_rows(const CampaignMember *member);
void inventory_art_free(InventoryArt *art);
bool hud_classic_item(InventoryArt *art, GameData *game, uint32_t *frame, unsigned palette,
                      unsigned type, int x, int y);
bool hud_inventory_cursor(InventoryArt *art, GameData *game, uint32_t *frame, unsigned palette,
                          unsigned type, int x, int y);
void inventory_draw_art(InventoryArt *art, GameData *game, const Campaign *campaign,
                        uint32_t *frame, unsigned stride, const uint32_t *palette, unsigned sheets, unsigned first, bool classic);
InventoryRect inventory_slot_rect(const CampaignMember *member, unsigned slot);
int inventory_slot_at(const CampaignMember *member, int x, int y);

#endif

/* Native exploration milestone. Original game assets are read at runtime.
   This is an engine prototype, not a complete game or an emulator wrapper. */
#include "area_trap.h"
#include "game_data.h"
#include "world_state.h"
#include "door_geometry.h"
#include "scene.h"
#include "sprite_batch.h"
#include "campaign.h"
#include "gplay_policy.h"
#include "dialogue.h"
#include "hud.h"
#include "npc.h"
#include "hunt_state.h"
#include "save.h"
#include "audio.h"
#include "intro.h"
#include "menu.h"
#include "profile.h"
#include "classic_input.h"
#include "unified.h"
#include "ui_font.h"
#include "branding.h"
#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "graphics_menu.h"

#define SCREEN_W (HUD_WIDTH * HUD_SCALE)
#define SCREEN_H (HUD_HEIGHT * HUD_SCALE)
#define PI 3.14159265358979323846
#define VIEW_HALF_FOV (35 * PI / 180)
#define VIEW_X 20
#define VIEW_Y 84
#define VIEW_W 920
#define VIEW_H 430
#define MOUSE_RADIANS 0.0025
#define MAX_PITCH (65 * PI / 180)
#define INTERACT_REACH 1.75
/* C+0x22aa1 requires a DOS wall column of at least 360 raw scanlines.
   The last eligible 8.8 forward depth is 497 (C+0x3577d). */
#define SWITCH_REACH (498.0 / 256)
#define PLAYER_RADIUS (0x5800 / 65536.0)
#define DOOR_PLAYER_CLEARANCE (0x8fa0 / 65536.0)
/* Native animation pacing. Original full travel is eight adventure updates;
   its wall-clock timing is not established. Fractions interpolate those steps. */
#define DOOR_TRAVEL_SECONDS 0.64
#define WALL_HEIGHT 1.5
#define EYE_HEIGHT (WALL_HEIGHT * 5 / 8)
enum { SKY_WIDTH = 1280, SKY_HEIGHT = 128 };
enum { BRIGAND_LEVEL = 25, BRIGAND_TYPE = 24, BRIGAND_MET = 0x3b, BRIGAND_DIALOGUE = 1 };
enum { VISTANI_ROAD_LEVEL = 25, VISTANI_ROAD_TYPE = 36, VISTANI_ROAD_DIALOGUE = 2,
       VISTANI_TAVERN_LEVEL = 20, VISTANI_TAVERN_TYPE = 66, VISTANI_TAVERN_DIALOGUE = 32,
       HOUSE_DIALOGUE = 20, HOUSE_TRANSFER_FLAG = 38 };

typedef struct { uint8_t *pixels; unsigned width, height; } Wall;
#include "classic_options.h"
typedef struct { int x, y, w, h; } Viewport;
typedef enum { EXPLORE, MAP, ART } View;
typedef enum { SLOTS_CLOSED, SLOTS_SAVE, SLOTS_LOAD } SlotMode;
typedef struct {
    SlotMode mode;
    SaveSlot entries[SAVE_SLOTS];
    bool resume_capture, confirm;
    unsigned selected;
    const char *status;
} SlotMenu;
typedef enum { CREATION_CLOSED, CREATION_RACE, CREATION_CLASS, CREATION_DETAILS, CREATION_NAME, CREATION_REVIEW,
               CREATION_DEAL, CREATION_SEX, CREATION_ALIGNMENT }
    CreationStage;
typedef struct {
    CreationStage stage;
    Campaign draft;
    unsigned member, race;
    CreationClass profession;
    unsigned class_page;
    unsigned class_focus; /* one-based visible slot, zero for none */
    bool accepted[CAMPAIGN_FOUNDERS];
    char name[17];
    Wall backgrounds[2][2];
    Wall cards[62];
    char prompts[4][48];
    uint64_t deal_start;
    unsigned sex, alignment;
    bool table;
    Wall portraits[2*PORTRAIT_SEX_STRIDE];
} CharacterCreation;

typedef struct {
    CampaignMember party[PARTY_CAPACITY];
    int item;
    bool active, identified;
} ClassicItems;

#include "opening_scene.h"
#include "strike.h"
#include <stdarg.h>
enum { LOG_LIMIT=384 };
typedef enum { LOG_HIT, LOG_MAGIC, LOG_CURE, LOG_ALERT, LOG_INFO } EventKind;
typedef struct {
    uint64_t tick;
    EventKind kind;
    char line[116], detail[3][110], ascending[2][110];
    unsigned char party_name[116];
    uint64_t deadline;
    unsigned hand_key, attempts, target_id, area;
    bool protected_target, renewed;
} CombatEvent;
typedef struct {
    CombatEvent *events;
    uint64_t total, origin;
    int first;
    bool disabled, open, direct, detailed;
    char notice[100];
} CombatJournal;
typedef struct {
    bool open,direct,confirm;
    int cursor,mark,scroll;
    char *undo;
    const char *message;
} PageEditor;
static void reset_journal(CombatJournal *j) {
    free(j->events);
    *j=(CombatJournal){.disabled=j->disabled};
}
#include "spell_fx.h"
#include "weave.h"

typedef enum { PAUSE_CLOSED, PAUSE_KEY, PAUSE_BAR } PauseMode;
typedef enum { RESUME_GAME, SAVE_GAME, LOAD_GAME, OPTIONS, RETURN_TITLE, QUIT_GAME, LOG_GAME, WRITE_GAME, ACTIONS } PauseAction;
typedef struct {
    PauseMode mode;
    PauseAction selected;
    GraphicsEditor editor;
    bool graphics_open;
    bool options, has_title, saved, loaded, resumed_by_click;
    bool transition, restore_capture, restore_relative, bar_needs_exit;
    bool held_keys[SDL_SCANCODE_COUNT];
    SDL_MouseButtonFlags held_buttons;
} AdventurePause;

typedef struct {
    unsigned type, drop, member, hand, launcher;
    bool launcher_known, returning, ammo_known;
    double x,y,dx,dy,elapsed,step,origin_x,origin_y;
    int remaining;
} Flight;

typedef struct {
    bool enabled;
    Uint64 previous, elapsed, longest;
    unsigned frames;
    char text[64];
} FrameStats;

typedef struct OutdoorSky OutdoorSky;
typedef struct { bool active, blocked; double x,y,elapsed; } WizardEye;
typedef struct { double x,y,vx,vy; unsigned spell,level,caster; bool wand;
                 unsigned oil_ticks,oil_phase; double origin_x,origin_y; } SpellFlight;
typedef struct AssassinModel AssassinModel;
#include "whispers.h"
typedef enum { TALK_ORIGINAL, TALK_SPACED, TALK_CLEAR } DialogueStyle;

typedef struct { int member, slot; } InventoryTarget; /* -1 open row, -2 container shortcut. */
typedef struct {
    bool pending, active;
    float x, y;
    InventoryTarget from;
    int item;
} InventoryDrag;

/* Transient HUD state. A later combat message must not erase a promotion. */
typedef struct {
    int portrait;
    uint8_t levels[PARTY_CLASSES];
} LevelGain;

typedef struct {
    int amount;
    double remaining;
} PortraitHit;

typedef struct {
    unsigned stage, member, generation, map, offset, companion;
    int portrait, x, y;
    bool link;
} InspectPrompt;

typedef struct {
    CombatJournal journal;
    Notebook book;
    PageEditor editor;
    GameData game;
    GdMap map;
    WorldState world;
    double *door_open;
    Wall *walls;
    uint8_t *sky;
    OutdoorSky *outdoor;
    struct WoodlandCache *woodland;
    struct RoofFrame *roofs;
    struct ChurchGround *soil;
    unsigned sky_type, sky_daylight, sky_hour, sky_phase;
    unsigned level, palette, image, area_generation;
    InspectPrompt thief_prompt;
    uint8_t *art;
    unsigned art_w, art_h;
    double x, y, yaw, pitch, mouse_sensitivity;
    /* Presentation only. Never copy into SavedAdventure. */
    double observation;
    bool observing;
    View view;
    bool captured, help, minimap, running;
    Exploration history;
    uint8_t *chart_edge[CHART_AREAS];
    Flight shot;
    SpellFlight bolts[AREA_TRAP_LIMIT];
    unsigned bolt_count;
    char map_result[96], note_text[CHART_LABEL+1];
    bool note_edit;
    int map_x, map_y, map_zoom, note_col, note_row;
    int chart_hover_x, chart_hover_y;
    unsigned map_heading, map_generation;
    bool map_capture, map_relative, hud_shortcuts;
    WizardEye eye;
    Strike strike;
    Weave weave;
    SpellFx spell_fx, enemy_fx;
    unsigned storm_hits[32], storm_count;
    unsigned banished[32], banished_count; /* Transient sparks from the last turn. */
    uint8_t *map_art[12];
    bool developer, god;
    unsigned inspect;
    uint32_t *frame;
    ExperienceProfile profile;
    bool old_ways;
    DialogueStyle dialogue_style;
    VillageChat village_chat;
    uint32_t *classic_frame;
    Wall classic_font, map_font;
    uint8_t map_widths[128], map_key;
    uint8_t classic_widths[128], classic_transparent;
    ClassicPointer classic_pointer;
    ClassicHit enhanced_pad;
    ClassicCursor classic_cursor;
    ClassicTravel classic_travel;
    Uint64 grid_motion_ns;
    bool grid_swiped;
    bool spinner_brake;
    bool classic_continuous, enhanced_grid; /* Session preferences, independent of saved pose. */
    ClassicItems classic_items;
    float classic_mouse_x, classic_mouse_y;
    bool enhanced_capture;
    FrameStats stats;
    SceneWorkspace scene_workspace;
    struct ForestPool *forest;
    MetalSprites *gpu;
    bool gpu_frame, display_accelerated;
    AssassinModel *model;
    bool crt_fractional, crt_reduced;
    float *wall_depth, *surface_depth;
    struct LunaStone *luna;
    bool depth_unavailable;
    char message[96];
    LevelGain gains[PARTY_CAPACITY];
    PortraitHit hits[PARTY_CAPACITY];
    double level_time;
    double message_time;
    Scene scene;
    Campaign campaign;
    struct Ringer {
        unsigned mode;
        double clock;
        int gaze;
        bool active;
    } ringer; /* Transient scenery, never serialized. */
    Hud hud;
    InventoryArt inventory_art;
    Wall magic_art[SPELL_BOOKS][2];
    Wall magic_tabs[SPELL_BOOKS];
    DroppedItem *dropped_items;
    unsigned dropped_count;
    NpcWorld npcs;
    HuntState hunt;
    AreaTrap trap;
    CavernTimer cavern_timer;
    NpcActor opening_pose;
    AnimationClock opening_clock;
    AnimationClock *animation;
    Mist mist;
    bool mist_resume_capture;
    unsigned voice;
    uint32_t voice_random, speaker_deck;
    bool haunting_pending;
    uint8_t *mist_image;
    unsigned mist_cached;
    uint8_t *notice_art[3];
    bool tried_notice_art;
    Dialogue dialogue;
    struct {
        uint8_t *panel[4], *portrait, *glyphs;
        uint8_t widths[128], key;
        unsigned portrait_id, overlay, overlay_x, overlay_y, tome_frame;
        uint64_t tome_start;
        unsigned font_id;
        float pointer_x, pointer_y;
        bool tried_panel;
    } talk;
    unsigned dialogue_speaker, dialogue_level;
    Dialogue joining_reply; /* Resume the verified response after the departing member speaks. */
    enum { CLOSED_PARTY, PARTY_LIST, PARTY_REPLACE, PARTY_CONFIRM } meeting;
    unsigned invite_id, send_slot, confirm_replace;
    unsigned replacement_choice, replacement_slot; /* One-based, zero if none. */
    bool heart_pending, irmgarde_pending, defeated;
    unsigned pending_cinematic; /* Cinematic ID plus one, or zero. */
    bool scene_enabled, inventory_open, hide_original_entities, invert_mouse_y, no_hud;
    unsigned inventory_slot, open_container;
    unsigned inventory_member, selected_member, selected_slot, character_sheets;
    bool inventory_resume_capture, item_selected, inventory_item_cursor;
    bool carry_resume_capture, pointer_outside;
    unsigned carry_aim_item;
    float pointer_x, pointer_y;
    float inventory_mouse_x, inventory_mouse_y;
    InventoryDrag drag;
    bool spellbook_open, spellbook_resume_capture, prayer_page, planning;
    CampRest camp;
    unsigned wake_hour; /* Enhanced timed camp only. Zero means ordinary rest. */
    unsigned spell_member, spell_tier, book_hover;
    unsigned wand_slot; /* Pending only. The actual hand is checked again on release. */
    unsigned scroll_slot; /* Only meaningful during a pending cast. */
    uint8_t *tome_page, *herald, *village_sign, *inn_sign, *warehouse_sign;
    unsigned reading_panel;
    uint8_t *eyepatch;
    bool checked_sign;
    unsigned pending_spell; /* Spell ID plus one, or zero. */
    CharacterCreation creation;
    bool shape_menu;
    char save_path[SAVE_PATH_SIZE];
    char settings_path[SAVE_PATH_SIZE];
    SlotMenu slots;
    AdventurePause pause;
    ClassicOptions dos;
    GraphicsSettings graphics;
    bool party_identify, improved_plane, improved_archery, improved_weapons, improved_pursuit;
    bool ascending_ac, improved_multiclass, improved_saves, improved_companions;
    bool expanded_thief;
    WarriorMode expanded_warrior;
    bool improved_equipment, improved_lockpicking;
    struct { unsigned key; char text[80]; } armour_preview;
    Audio audio;
    struct {
        unsigned conversation, line, score, next, area;
        unsigned track, sequence, gain, tempo;
        bool active;
    } talk_sound;
    uint32_t sound_random;
    double sound_elapsed;
    uint64_t combat_score_until;
    uint64_t resistance_until; /* HUD only. Re-arm after combat, even with music disabled. */
} App;
#include "weave_step.h"

static void capture(App *a, SDL_Window *window, bool enabled);
static int classic_item_type(const App *a, unsigned target);
static bool ending_ready(const App *a, unsigned member, unsigned slot);

static bool quest_hand(const App *a, const CampaignMember *pc, unsigned slot) {
    int type = pc->inventory[slot];
    return type==PALADINS_EYEPATCH || type==FOOTMANS_PICK || campaign_wand(type) || type==49 || type==91 || ritual_flag(type) || type==124 || type == 53 || campaign_fragment(type) || campaign_loose_throw(type) || campaign_timed_potion(type) || type == 66 || type == 73 || type == 121 || (type == 115 && a->level == 29)
        || type==122 || campaign_document(type) || campaign_scroll_spell(&a->game,type)>=0;
}

static void classic_cancel_items(App *a) {
    a->classic_pointer.item = 0;
    a->classic_items.active = false;
}

static void classic_apply_items(Campaign *party, const ClassicItems *items) {
    for (unsigned i = 0; i < campaign_size(party); ++i) {
        CampaignMember *member = &party->party[i];
        /* The adventure clock can expire a conjuration while the
           Classic cursor still owns a draft of the inventory. */
        for (unsigned slot=0;slot<CAMPAIGN_SLOTS;++slot) {
            int id=items->party[i].inventory[slot];
            if (id>=HAND_CHILL && id<=HAND_LICH && member->inventory[slot]!=id) continue;
            campaign_set_item(member,slot,id,(items->party[i].identified>>slot)&1);
        }
    }
}

static void classic_stop_travel(App *a) {
    a->grid_motion_ns = 0;
    a->grid_swiped = false;
    a->classic_pointer.held = a->classic_pointer.steering = false;
    a->classic_travel.dx = a->classic_travel.dy = a->classic_travel.repeat = 0;
    a->classic_travel.yaw_remainder = a->classic_travel.advance_delta = 0;
    a->classic_travel.advance = false;
}

static void classic_leave_relative(App *a, SDL_Window *window) {
    classic_stop_travel(a);
    if (a->classic_travel.relative) {
        a->classic_travel.relative = false;
        if (window) SDL_WarpMouseInWindow(window, a->classic_mouse_x, a->classic_mouse_y);
        capture(a, window, false);
    }
}

static bool show_hud(const App *a) {
    return a->view == EXPLORE && a->campaign.active && a->hud.frame[0] && !a->no_hud;
}

static bool classic_adventure(const App *a) {
    return a->profile == PROFILE_CLASSIC && a->classic_frame && show_hud(a)
        && !a->pause.options && !a->help && !a->inventory_open && !a->spellbook_open
        && a->creation.stage == CREATION_CLOSED && a->dialogue.stage == DIALOGUE_CLOSED
        && a->slots.mode == SLOTS_CLOSED;
}

#include "classic_panel.h"

static bool classic_display(const App *a) {
    return dos_menu(a) || (a->campaign.active && a->view == MAP && a->classic_frame) || classic_adventure(a) || (a->profile == PROFILE_CLASSIC && a->classic_frame
        && a->dialogue.stage != DIALOGUE_CLOSED);
}

static void refresh_reunions(App *a);
static void say(App *a, const char *message);

#include "armour_display.h"

static bool ascending_display(const App *a) {
    return a->ascending_ac && a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD;
}

static int shown_ac(const App *a,int value) {
    return ascending_display(a) ? ascending_ac(value) : value;
}

static bool hunt_enabled(const App *a) {
    return a->improved_pursuit && a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD;
}

static void hunt_reset(App *a) {
    memset(&a->hunt,0,sizeof a->hunt);
}

static void apply_weapon_options(App *a) {
    bool enabled=a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD;
    a->game.bard_mode=a->game.druid_mode=enabled && a->old_ways;
    a->game.improved_archery=enabled && a->improved_archery;
    a->game.improved_weapons=enabled && a->improved_weapons;
    a->game.improved_multiclass=enabled && a->improved_multiclass;
    a->game.improved_saves=enabled && a->improved_saves;
    a->game.improved_companions=enabled && a->improved_companions;
    a->game.expanded_thief=enabled && a->expanded_thief;
    a->game.improved_lockpicking=enabled && a->improved_lockpicking;
    if (!a->game.expanded_thief) a->thief_prompt.stage=0;
    a->game.expanded_warrior=enabled && a->expanded_warrior<=WARRIOR_REVISED ?
        a->expanded_warrior : WARRIOR_ORIGINAL;
    a->game.improved_equipment=enabled && a->improved_equipment;
}

static const char *equipment_transition(const App *a) {
    if (a->old_ways) return "RETURN TO SETUP FOR CLASSIC";
    if (a->campaign.active && druid_party(&a->campaign)) return "DRUID REQUIRES THE OLD WAYS";
    if (a->campaign.active && bard_party(&a->campaign)) return "BARD REQUIRES THE OLD WAYS";
    return a->game.game_id==GD_STRAHD ? gp_original_error(&a->campaign) : NULL;
}

static bool select_profile(App *a, ExperienceProfile profile) {
    if (profile==PROFILE_CLASSIC && equipment_transition(a)) return false;
    if (profile != a->profile) {
        a->observing=false;
        a->observation=0;
        a->planning=false;
        a->meeting=CLOSED_PARTY;
        a->confirm_replace=0;
        a->strike=(Strike){0};
        a->spell_fx=a->enemy_fx=(SpellFx){0}; a->weave.count=0;
        a->level_time = 0; memset(a->hits,0,sizeof a->hits);
        a->mist_resume_capture = false;
        a->carry_resume_capture = false;
        a->carry_aim_item = 0;
        a->dialogue.page = 0;
        a->talk.pointer_x = a->talk.pointer_y = -1;
    }
    if (profile == PROFILE_CLASSIC && !a->classic_frame) {
        a->classic_frame = calloc(CLASSIC_W*CLASSIC_H, sizeof(*a->classic_frame));
        if (!a->classic_frame) return false;
    }
    classic_stop_travel(a);
    a->spinner_brake=false;
    a->classic_travel.discrete = profile == PROFILE_CLASSIC ? !a->classic_continuous : a->enhanced_grid;
    if (profile==PROFILE_CLASSIC && (!a->dos.ready || a->profile!=profile)) {
        a->dos.old_music=a->audio.music_muted;
        a->dos.old_sound=a->audio.effects_muted;
    } else if (profile!=PROFILE_CLASSIC && a->profile!=profile && a->dos.audio_override) {
        a->audio.music_muted=a->dos.old_music;
        audio_mute_effects(&a->audio,a->dos.old_sound);
    }
    if (profile!=a->profile) hunt_reset(a);
    a->profile = profile;
    apply_weapon_options(a);
    dos_apply(a,profile==PROFILE_CLASSIC);
    if (a->campaign.waiting_mask) refresh_reunions(a);
    audio_profile(&a->audio,profile == PROFILE_ENHANCED);
    return true;
}

static Viewport classic_viewport(void) {
    return (Viewport){HUD_VIEW_X, HUD_VIEW_Y*2, HUD_VIEW_W, HUD_VIEW_H*2};
}

static Viewport world_viewport(const App *a) {
    if (show_hud(a))
        return (Viewport){HUD_VIEW_X*HUD_SCALE, HUD_VIEW_Y*HUD_SCALE,
                          HUD_VIEW_W*HUD_SCALE, HUD_VIEW_H*HUD_SCALE};
    return (Viewport){VIEW_X, VIEW_Y, VIEW_W, VIEW_H};
}

static void box(App *a, int x, int y, int w, int h, uint32_t c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SCREEN_W ? SCREEN_W : x + w, y1 = y + h > SCREEN_H ? SCREEN_H : y + h;
    for (int j = y0; j < y1; ++j)
        for (int i = x0; i < x1; ++i) a->frame[j * SCREEN_W + i] = c;
}

static void label(App *a, int x, int y, const char *s, int scale, uint32_t c) {
    for (; *s; ++s, x += 6 * scale) {
        char ch = *s >= 'a' && *s <= 'z' ? (char)(*s - 'a' + 'A') : *s;
        for (unsigned i = 0; i < sizeof(font) / sizeof(font[0]); ++i) {
            if (font[i].c != ch) continue;
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 5; ++col)
                    if (font[i].rows[row] & (16 >> col)) box(a, x + col * scale, y + row * scale, scale, scale, c);
            break;
        }
    }
}

#include "reading.h"

static unsigned material(const App *a, int x, int y) {
    if (x < 0 || y < 0 || x >= (int)a->map.width || y >= (int)a->map.height) return 63;
    return a->map.cells[y * a->map.width + x] & 63;
}

static int active_door(const App *a, int x, int y) {
    int index = gd_door_index(&a->map, x, y);
    if (index < 0) return -1;
    uint16_t cell = a->map.cells[y*a->map.width+x];
    return (cell & 0x80) && (cell & 63) ? index : -1;
}

static WorldDoor *door_state(App *a, unsigned index) {
    if (index >= a->map.door_count) return NULL;
    const GdDoor *door = &a->map.doors[index];
    return world_state_door(&a->world, a->level, door->record_offset,
                            1.0 - door->initial_closedness/8.0);
}

static bool blocked(const App *a, int x, int y) {
    int door = active_door(a, x, y);
    /* The original player collision rejects every nonzero closedness step. */
    if (door >= 0 && a->door_open) return a->door_open[door] < 1;
    return material(a, x, y) != 0;
}

static bool map_walkable(const GdMap *map, const double *open, double x, double y, bool secrets) {
    const double r = PLAYER_RADIUS;
    if (!isfinite(x) || !isfinite(y) || x-r < 0 || y-r < 0 || x+r >= map->width || y+r >= map->height)
        return false;
    for (unsigned corner = 0; corner < 4; ++corner) {
        unsigned column = (unsigned)floor(x + ((corner & 1) ? r : -r));
        unsigned row = (unsigned)floor(y + ((corner & 2) ? r : -r));
        uint16_t cell = map->cells[row * map->width + column];
        /* C+0x2d92d allows the player through a concealed wall. */
        if (!(cell & 63) || (secrets && (cell & 0x1800) == 0x0800)) continue;
        int door = gd_door_index(map, (int)column, (int)row);
        if (!(cell & 0x80) || door < 0 || !open || open[door] < 1) return false;
    }
    return true;
}

static bool secret_passage(unsigned level) {
    /* CODE.2 +2d828/+2d92d consult the cell flag for player collision
       on every original map. Actors and projectiles still pass false. */
    return level < CHART_AREAS;
}

static bool walkable(const App *a, double x, double y) {
    return map_walkable(&a->map,a->door_open,x,y,secret_passage(a->level) && a->campaign.active);
}

static void spawn(App *a) {
    double best = -1e30;
    for (unsigned y = 1; y + 1 < a->map.height; ++y) {
        for (unsigned x = 1; x + 1 < a->map.width; ++x) {
            if (material(a, (int)x, (int)y)) continue;
            double score = 0;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx) score += material(a, (int)x+dx, (int)y+dy) ? 0 : 100;
            double cx = x - a->map.width * 0.5, cy = y - a->map.height * 0.5;
            score -= cx*cx + cy*cy;
            if (score > best) { best = score; a->x = x + 0.5; a->y = y + 0.5; }
        }
    }
    /* Choose an open view for exploration, not an invented original spawn. */
    double best_view = -1;
    for (int direction = 0; direction < 16; ++direction) {
        double angle = direction * PI / 8, score = 0;
        for (int ray = -1; ray <= 1; ++ray) {
            double test_angle = angle + ray * 0.25, length = 0;
            for (; length < 40; length += 0.2)
                if (material(a, (int)floor(a->x+cos(test_angle)*length),
                             (int)floor(a->y+sin(test_angle)*length))) break;
            score += length * (ray == 0 ? 1.0 : 0.4);
        }
        if (score > best_view) { best_view = score; a->yaw = angle; }
    }
}

static bool spawn_at_manual_door(App *a) {
    const int offsets[4][2] = {{0,-1},{0,1},{-1,0},{1,0}};
    for (unsigned i = 0; i < a->map.door_count; ++i) {
        const GdDoor *door = &a->map.doors[i];
        if (!door_record_manual(door->raw) || active_door(a, door->x, door->y) < 0) continue;
        for (unsigned side = 0; side < 4; ++side) {
            int dx = offsets[side][0], dy = offsets[side][1];
            int x = (int)door->x+dx, y = (int)door->y+dy;
            if (material(a, x, y) || material(a, (int)door->x-dx, (int)door->y-dy)) continue;
            if (!walkable(a, x+0.5, y+0.5)) continue;
            a->x = x+0.5; a->y = y+0.5;
            a->yaw = atan2(door->y+0.5-a->y, door->x+0.5-a->x);
            return true;
        }
    }
    return false;
}

static void apply_world_change(GdMap *map, const WorldChange *change) {
    uint32_t key = change->cell_or_record;
    if (change->kind == WORLD_CELL_MATERIAL) {
        if (key < map->width*map->height)
            map->cells[key] = (uint16_t)((map->cells[key] & ~63u) | change->value);
        return;
    }
    if (change->kind == WORLD_OBJECT_TAKEN) {
        for (unsigned i = 0; i < map->placement_count; ++i) {
            GdPlacement *object = &map->placements[i];
            if (object->kind != GD_PLACEMENT_OBJECT || object->record_offset != key) continue;
            object->hidden = true;
            break;
        }
        return;
    }
    if (!map->event_columns) return;
    for (unsigned i = 0; i < map->event_columns[map->width]; ++i) {
        if (map->events[i].record_offset != key) continue;
        map->events[i].raw[1] = (uint8_t)change->value;
        return;
    }
}

static bool place_dropped_item(GdMap *map, GdPlacement placement) {
    /* Keep equal-depth draw and pickup order stable when a drop ID is reused. */
    unsigned start = map->placement_count;
    while (start && map->placements[start-1].player_drop) --start;
    unsigned end = start;
    for (unsigned i = start; i < map->placement_count; ++i)
        if (!map->placements[i].hidden) map->placements[end++] = map->placements[i];
    if (end == map->placement_count) {
        GdPlacement *placements = realloc(map->placements, ((size_t)end+1)*sizeof(*placements));
        if (!placements) return false;
        map->placements = placements;
    }
    unsigned at = end;
    while (at > start && map->placements[at-1].record_offset < placement.record_offset) {
        map->placements[at] = map->placements[at-1];
        --at;
    }
    map->placements[at] = placement;
    map->placement_count = end+1;
    return true;
}

static bool add_area_drops(GdMap *map, unsigned index, const DroppedItem *items, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        const DroppedItem *item = &items[i];
        if (item->area == index && !item->placement.hidden && !place_dropped_item(map, item->placement))
            return false;
    }
    return true;
}

/* Auxiliary 84 uses a persistent frame bit, unlike animated scenery. */
static GdPlacement *hatch_at(GdMap *map, unsigned x, unsigned y) {
    for (unsigned i = 0; i < map->placement_count; ++i) {
        GdPlacement *p = &map->placements[i];
        if (p->kind == GD_PLACEMENT_AUXILIARY && p->type_id == 84
            && p->x_fixed>>16 == x && p->y_fixed>>16 == y
            && p->in_bounds && !p->hidden) return p;
    }
    return NULL;
}

static GdPlacement *cellar_hatch(GdMap *map) {
    return hatch_at(map,49,94);
}

/* Stage all owner changes, ground records and portraits before publishing
   either side of the transfer. No borrowed map or live inventory is freed
   on failure. */
typedef struct {
    Hud hud;
    DroppedItem *drops;
    GdPlacement *placements;
    unsigned count, placement_count, removed;
} RosterPlan;

static void discard_roster(RosterPlan *plan) {
    hud_free(&plan->hud);
    free(plan->drops);
    free(plan->placements);
}

static bool stage_roster(App *a, RosterPlan *plan, const Campaign *draft, const PartyTransfer *transfer,
                         GdMap *map, double *open, unsigned level, double x, double y, double yaw);
static bool key_area(unsigned level);
static bool offer_party_notice(App *a, unsigned text, unsigned seen);
static void party_remark(App *a, unsigned id);
static void pickup_remark(App *a, int item);

static void publish_roster(App *a, RosterPlan *plan, GdMap *map, bool leaving) {
    hud_free(&a->hud);
    a->hud = plan->hud;
    if (plan->placements) {
        free(map->placements);
        free(a->dropped_items);
        map->placements = plan->placements;
        map->placement_count = plan->placement_count;
        a->dropped_items = plan->drops;
        a->dropped_count = plan->count;
    }
    memset(a->hits,0,sizeof a->hits);
    unsigned old_size = campaign_size(&a->campaign);
    if (a->inventory_member == plan->removed) a->inventory_member = 0;
    else if (leaving && a->inventory_member == old_size-1) a->inventory_member = plan->removed;
    if (a->spell_member == plan->removed) a->spell_member = 0;
    else if (leaving && a->spell_member == old_size-1) a->spell_member = plan->removed;
    classic_cancel_items(a);
    a->selected_member = a->selected_slot = a->character_sheets = a->open_container = 0;
    a->drag=(InventoryDrag){0};
    a->item_selected = a->inventory_item_cursor = false;
    a->pending_spell = a->spell_tier = 0;
}

/* C+0x2584a switches every matching original record, including both
   records for type 42. A single shared flag controls both grant menus. */
static void tome_actors(App *a) {
    if (a->level != 1 || !a->campaign.active) return;
    bool changed = campaign_flag(&a->campaign,44);
    for (unsigned i = 0; i < a->map.placement_count; ++i) {
        GdPlacement *p = &a->map.placements[i];
        if (p->kind != GD_PLACEMENT_NPC) continue;
        if (p->type_id == 41 || p->type_id == 57) p->hidden = changed;
        if (p->type_id == 42 || p->type_id == 58) p->hidden = !changed;
    }
}

/* CODE.2 +17ab1 and +17c3d..1819c. The return actors are distinct
   placements. Presence depends on the story and on the template, never
   on the party slot or on knowledge of a name. */
static int person_template(unsigned type) {
    switch (type) {
    case 45: case 67: return 0;
    case 63: case 69: return 1;
    case 44: return 2;
    case 46: case 47: return 3;
    case 38: return 4;
    case 48: case 82: return 5;
    case 49: case 68: return 6;
    case 64: return 7;
    case 61: return 8;
    case 39: case 40: return 9;
    default: return -1;
    }
}

/* Use an existing actor for a reunion where possible. Type zero at the
   tavern means the guest is invited through the Companions panel. */
static const struct { unsigned level,type; const char *place; } reunion[PARTY_TEMPLATES]={
    {20,67,"Blood o' the Vine"}, {10,69,"her home east of the tavern"},
    {20,44,"Blood o' the Vine"}, {20,47,"Blood o' the Vine"}, {10,38,"her home in Barovia"},
    {20,0,"Blood o' the Vine"}, {24,68,"the woods west of Barovia"},
    {27,64,"the wizard's dwelling"}, {0,0,""}, {10,40,"his home in Barovia"}
};

static bool reunion_actor(const App *a,unsigned level,unsigned type) {
    int id=person_template(type);
    return id>=0 && a->profile==PROFILE_ENHANCED && (a->campaign.waiting_mask&(1u<<id))
        && !campaign_flag(&a->campaign,15+id) && !campaign_flag(&a->campaign,4+id)
        && reunion[id].level==level && reunion[id].type==type;
}

/* Mischa has no second map record. Keep his tavern sprite outside the
   saved actor prefix and ahead of movable drops. Reserve it even when
   hidden so dismissing him inside the tavern works immediately. */
static bool place_tavern_guest(GdMap *map) {
    GdPlacement *p = realloc(map->placements, (map->placement_count+1u)*sizeof(*p));
    if (!p) return false;
    map->placements = p;
    p[map->placement_count++] = (GdPlacement){
        .kind=GD_PLACEMENT_NPC, .type_id=44, .hidden=true, .in_bounds=true,
        .x_fixed=0x98000, .y_fixed=0x98000
    };
    return true;
}

static void refresh_reunions(App *a) {
    for (unsigned i=0;i<a->map.placement_count;++i) {
        GdPlacement *p=a->map.placements+i;
        int id=person_template(p->type_id);
        if (p->kind!=GD_PLACEMENT_NPC || id<0) continue;
        if (a->campaign.waiting_mask&(1u<<id)) p->hidden=!reunion_actor(a,a->level,p->type_id);
        else if (a->profile==PROFILE_ENHANCED && campaign_flag(&a->campaign,4+id)) p->hidden=true;
    }
}

static bool absent_person(const Campaign *c,unsigned level,unsigned type) {
    int id=person_template(type);
    if (id>=0 && ((c->waiting_mask & (1u<<id)) || campaign_flag(c,4+id) || campaign_flag(c,15+id))) return true;
    switch (type) {
    case 34: return campaign_flag(c,29);
    case 36: return campaign_flag(c,30);
    case 39: return campaign_flag(c,14);
    case 40: return !campaign_flag(c,14);
    case 44: return !campaign_flag(c,48);
    case 45: return campaign_flag(c,25);
    case 46: return campaign_flag(c,27);
    case 47: return !campaign_flag(c,27);
    case 48: return campaign_flag(c,69);
    case 49: return campaign_flag(c,35);
    case 51: return campaign_flag(c,45);
    case 52: return campaign_flag(c,47);
    case 53: return campaign_flag(c,46);
    case 54: case 71:
        return campaign_flag(c,47) || (level==10 && !campaign_flag(c,57));
    case 55: return campaign_flag(c,39);
    case 63: return campaign_flag(c,28);
    case 66: return !campaign_flag(c,30);
    case 67: return !campaign_flag(c,25);
    case 68: return !campaign_flag(c,35);
    case 69: return !campaign_flag(c,28);
    case 70: return !campaign_flag(c,29);
    default: return false;
    }
}

/* CODE.2 +1830d stores the destination before +18abc calls +17a68.
   +17838 clears 0040 even on a quiet map. The portrait bank retains
   0100 across death, swaps and native saves. Rebuild only the mask on load. */
static bool haunting_area(unsigned level, bool flag55) {
    switch (level) {
    case 8: case 10: case 11: case 15: case 18: case 20: case 21: return false;
    case 6: case 7: return !flag55;
    case 5: case 12: case 24: return flag55;
    default: return true;
    }
}

static void haunting_state(Campaign *c, unsigned level) {
    bool active = campaign_flag(c,60) && !campaign_flag(c,61)
        && haunting_area(level,campaign_flag(c,55));
    for (unsigned i=0; i<campaign_size(c); ++i) {
        c->party[i].haunted = active && c->party[i].portrait_offset >= 2*PORTRAIT_SEX_STRIDE;
        if (c->party[i].haunted) c->party[i].form=0;
    }
}

static void haunting_notice(App *a) {
    if (!a->haunting_pending || a->dialogue.stage != DIALOGUE_CLOSED) return;
    a->haunting_pending = false;
    for (unsigned i=0; i<campaign_size(&a->campaign); ++i) {
        if (!a->campaign.party[i].haunted) continue;
        /* +17961 uses a single draw for both text and RES10 speech. */
        unsigned cue = campaign_roll(&a->campaign,1,4,0,0)-1;
        if (offer_party_notice(a,351+cue,0)) {
            a->voice = i;
            a->dialogue.party_portrait = true;
            a->dialogue.voices[0] = a->game.speech_base+50+cue;
            a->dialogue.voice_count = 1;
            a->message_time = 0;
        }
        break;
    }
}

/* The sixteen type-33 placements in area 7 face away from a single
   material-10 panel. Use the original placement, not the actor position
   after a combat stride. Defeat is already persisted in the NPC record. */
static bool open_wall_panel(GdMap *map, const GdPlacement *p, const NpcActor *actor) {
    if (p->kind!=GD_PLACEMENT_NPC || p->type_id!=NPC_LIVING_WALL ||
        p->record_offset!=actor->record_offset || !actor->def.supported ||
        actor->disposition!=NPC_HOSTILE || actor->hp!=0) return false;
    int x=p->raw[2]+256*p->raw[3], y=p->raw[6]+256*p->raw[7];
    int dx=0,dy=0;
    switch (p->raw[10]&7) {
        case 0: dy=-1; break;
        case 2: dx=-1; break;
        case 4: dy=1; break;
        case 6: dx=1; break;
        default: return false;
    }
    if ((unsigned)x>=map->width || (unsigned)y>=map->height ||
        (unsigned)(x+2*dx)>=map->width || (unsigned)(y+2*dy)>=map->height) return false;
    unsigned panel=(y+dy)*map->width+x+dx;
    if (map->cells[panel]!=10 || (map->cells[(y+2*dy)*map->width+x+2*dx]&63) ||
        gd_door_index(map,x+dx,y+dy)>=0) return false;
    map->cells[panel]=0;
    return true;
}

/* CODE.2 +166a5..166c9: after conversation 31, flag 63 clears the
   material at 113 * width + 73. The quest referral alone sets only 56.
   Derive the opening from the saved flag without recreating any loot. */
static void open_paladin_chamber(const App *a, unsigned level, GdMap *map) {
    if (level != 10 || a->game.game_id != GD_STRAHD || !a->campaign.active ||
        !campaign_flag(&a->campaign,63) || map->width <= 73 || map->height <= 113) return;
    map->cells[113 * map->width + 73] &= ~0x3fu;
}

typedef enum { ARRIVAL_NORMAL, ARRIVAL_IVLIS, ARRIVAL_AUDIENCE } ArrivalKind;

static bool load_area_at(App *a, unsigned index, const AreaArrival *arrival, bool restoring, ArrivalKind kind) {
    bool portal = kind == ARRIVAL_IVLIS;
    bool audience = kind == ARRIVAL_AUDIENCE;
    GdMap next;
    if (!gd_load_map(&a->game, index, &next)) return false;
    /* +18cf5 opens the hatch on return from area 6. Bit 194 is also
       the upstairs remark. Hearing it alone cannot open a shortcut. */
    bool cellar_visited=a->npcs.areas && a->npcs.count>6 && a->npcs.areas[6].initialized;
    if (index == 10 && a->campaign.active && ((cellar_visited && campaign_flag(&a->campaign,194))
        || (!restoring && a->level == 6))) {
        GdPlacement *hatch = cellar_hatch(&next);
        if (!hatch) { gd_free_map(&next); return false; }
        hatch->frame_offset = 1;
    }
    for (size_t i = 0; i < a->world.change_count; ++i)
        if (a->world.changes[i].area_id == index) apply_world_change(&next, &a->world.changes[i]);
    /* Repair old saves before testing arrivals, including a party
       saved in the opening. Never change the on-disk campaign here. */
    open_paladin_chamber(a,index,&next);
    if (index==7 && a->game.game_id==GD_STRAHD && a->campaign.active &&
        a->npcs.areas && a->npcs.count>index) {
        const NpcArea *area=&a->npcs.areas[index];
        for (unsigned i=0;i<area->count && i<next.placement_count;++i)
            open_wall_panel(&next,&next.placements[i],&area->actors[i]);
    }
    /* The Woods lever is one-shot. Its saved flags also encode the
       auxiliary hatch frame, so old saves need no extra record. */
    if (index == 23) {
        const GdCellEvent *lever = gd_cell_event(&next,12,42);
        if (lever && lever->raw[0] == 2 && (lever->raw[1] & 5) == 1) {
            GdPlacement *hatch = hatch_at(&next,11,43);
            if (!hatch) { gd_free_map(&next); return false; }
            hatch->frame_offset = 1;
        }
    }
    if (index==20 && a->campaign.active && a->game.game_id==GD_STRAHD && !place_tavern_guest(&next)) {
        gd_free_map(&next);
        return false;
    }
    if (!restoring && !add_area_drops(&next, index, a->dropped_items, a->dropped_count)) {
        gd_free_map(&next);
        return false;
    }
    if (!a->animation) a->animation = calloc(a->game.levels.count, sizeof(*a->animation));
    if (!a->animation) { gd_free_map(&next); return false; }
    double *open = next.door_count ? calloc(next.door_count, sizeof(*open)) : NULL;
    if (next.door_count && !open) { gd_free_map(&next); return false; }
    size_t previous_door_count = a->world.count;
    for (unsigned i = 0; i < next.door_count; ++i) {
        const GdDoor *door = &next.doors[i];
        WorldDoor *state = world_state_door(&a->world, index, door->record_offset,
                                           1.0 - door->initial_closedness/8.0);
        if (!state) {
            a->world.count = previous_door_count;
            free(open); gd_free_map(&next); return false;
        }
        if (state->seal_changed) next.doors[i].raw[1]^=0x40;
        open[i] = state->fraction;
    }
    double x = 0, y = 0;
    if (arrival) {
        x = arrival->x_fixed / 65536.0;
        y = arrival->y_fixed / 65536.0;
        if (arrival->level != index || !map_walkable(&next, open, x, y, secret_passage(index) && a->campaign.active)) {
            a->world.count = previous_door_count;
            free(open); gd_free_map(&next);
            snprintf(a->game.error, sizeof(a->game.error), "Invalid arrival in area %u", index);
            return false;
        }
    }
    /* +2d58c calls +2d2f4 on crossing into Barovia. It tests life,
       not ability to act. Loading an existing save is never an arrival. */
    unsigned camp=PARTY_CAPACITY;
    if (!restoring && arrival && index==11 && a->level!=11 && a->campaign.active)
        for (unsigned i=0;i<campaign_size(&a->campaign);++i)
            if (a->campaign.companion[i]==6 && a->campaign.party[i].hp>0) camp=i;
    bool returning=camp<PARTY_CAPACITY;
    bool leaving = returning || portal || (!restoring && a->campaign.active && a->level == 5 && index != 5
        && campaign_flag(&a->campaign,12));
    bool tatian=false, announce=portal && !campaign_flag(&a->campaign,146);
    Campaign draft;
    RosterPlan plan = {0};
    if (leaving) {
        /* C+2d234 places the departing member's belongings on the far side. */
        draft = a->campaign;
        PartyTransfer transfer;
        char notice[sizeof(a->dialogue.text)];
        bool prepared=returning ? campaign_return_irmgarde(&draft,camp,&transfer)
            : portal ? campaign_ivlis_portal(&draft,&transfer,&tatian)
                     : campaign_leave_maze(&draft,&transfer);
        if (!arrival || !prepared
            || !gd_text(&a->game,returning ? 762 : portal ? 695 : 763,notice,sizeof(notice))
            || (tatian && !gd_text(&a->game,696,notice,sizeof(notice)))
            || !stage_roster(a,&plan,&draft,&transfer,&next,open,index,x,y,(arrival->degrees+90)*PI/180)) {
            a->world.count = previous_door_count;
            free(open); gd_free_map(&next);
            return false;
        }
    }
    /* C+13db5 grants the seal to the party left after arrival at 11.
       Reserve it on that roster before publishing anything. Never restore
       pre-travel members over the destination's compacted or haunted party. */
    if (audience) {
        if (!leaving) draft = a->campaign;
        campaign_set_flag(&draft,37);
        if (!campaign_grant_item(&draft,&a->game,110)) {
            if (leaving) discard_roster(&plan);
            a->world.count = previous_door_count;
            free(open); gd_free_map(&next);
            say(a,"FREE PACK SPACE AND STEP ON THE PLATE AGAIN");
            return false;
        }
    }
    if (a->campaign.active && index != campaign_start.level
        && !npc_enter(&a->npcs, &a->game, &next, (leaving || audience) ? &draft : &a->campaign, index)) {
        if (leaving) discard_roster(&plan);
        a->world.count = previous_door_count;
        free(open); gd_free_map(&next);
        snprintf(a->game.error, sizeof(a->game.error), "Cannot initialize NPC state for area %u", index);
        return false;
    }
    if (leaving) {
        publish_roster(a,&plan,&next,true);
        if (portal) {
            a->inventory_member=a->spell_member=0;
            a->shape_menu=false;
            campaign_set_flag(&draft,146);
        }
    }
    if (leaving || audience) a->campaign = draft;
    gd_free_map(&a->map);
    free(a->door_open); a->door_open = open;
    if (!restoring && a->npcs.areas && a->npcs.areas[index].initialized && index != a->level)
        a->npcs.areas[index].entry_hour = a->campaign.hour;
    a->spinner_brake=false;
    hunt_reset(a);
    a->map = next; a->level = index; a->palette = gd_map_palette(&a->game, index);
    classic_cancel_items(a);
    classic_stop_travel(a);
    a->pending_spell = 0;
    a->message_time = 0;
    if (!restoring) a->pitch = 0;
    if (a->palette >= a->game.palette_count) a->palette = 0;
    if (a->campaign.active && !a->no_hud && a->game.sprite_bases_available
        && (!a->hud.frame[0] || a->hud.theme != a->palette)) {
        if (!hud_load(&a->hud, &a->game, &a->campaign, a->palette)) {
            hud_free(&a->hud);
            fprintf(stderr, "Original adventure frame unavailable. Using the exploration interface.\n");
        }
        a->game.error[0] = '\0';
    }
    if (arrival) {
        a->x = x; a->y = y;
        double heading = fmod(arrival->degrees + 90, 360);
        a->yaw = (heading < 0 ? heading + 360 : heading) * PI / 180;
    } else if (!restoring) {
        spawn(a);
        spawn_at_manual_door(a);
    }
    if (a->npcs.areas && a->npcs.areas[index].initialized)
        npc_project_to_map(&a->npcs.areas[index], &a->map, index, a->x, a->y);
    tome_actors(a);
    if (index == 3 && a->campaign.active && campaign_flag(&a->campaign,46)) {
        for (unsigned i = 0; i < a->map.placement_count; ++i) {
            GdPlacement *p = &a->map.placements[i];
            if ((p->kind == GD_PLACEMENT_NPC && p->type_id == 53)
                || (p->kind == GD_PLACEMENT_AUXILIARY && p->type_id == 78 && p->record_offset == 8335))
                p->hidden = true;
        }
    }
    /* Supported noncombatant departures have persistent script flags.
       Keep the inert actor records intact for old saves. */
    if (a->campaign.active) {
        for (unsigned i = 0; i < a->map.placement_count; ++i) {
            GdPlacement *p = &a->map.placements[i];
            if (p->kind != GD_PLACEMENT_NPC) continue;
            if (reunion_actor(a,index,p->type_id)) p->hidden=false;
            else if (absent_person(&a->campaign,index,p->type_id)) p->hidden = true;
        }
    }
    if (index == 0 && campaign_flag(&a->campaign,48)) {
        for (unsigned i = 0; i < a->map.placement_count; ++i) {
            GdPlacement *p = &a->map.placements[i];
            if (p->kind == GD_PLACEMENT_AUXILIARY && p->type_id == 155) p->hidden = true;
        }
    }
    npc_project_idle(&a->game, &a->map, a->animation[index], a->x, a->y);
    gd_project_scenery(&a->game, &a->map, a->animation[index].ticks);
    if (a->campaign.active && !restoring) {
        /* Original level loader at C+0x181c9 and C+0x181da. */
        if (index == 26) campaign_set_flag(&a->campaign, 0x1d);
        if (index == 11) campaign_set_flag(&a->campaign, 0x1e);
    }
    if (a->campaign.active) haunting_state(&a->campaign,index);
    if (campaign_defeated(&a->campaign)) return true;
    if (announce) {
        if (tatian && offer_party_notice(a,696,0)) a->joining_reply=a->dialogue;
        offer_party_notice(a,695,0);
    } else if (returning) party_remark(a,73);
    else if (leaving && !portal) offer_party_notice(a,763,0);
    return true;
}

static void chapel_arrival(App *a);

static bool terminal_hit(App *a);

static bool travel_area(App *a, unsigned index, const AreaArrival *arrival, ArrivalKind kind) {
    bool changed = a->level != index;
    if (!load_area_at(a, index, arrival, false, kind)) return false;
    a->combat_score_until=0;
    a->resistance_until=0;
    a->shot=(Flight){0};
    a->eye=(WizardEye){0};
    a->strike=(Strike){0};
    a->spell_fx=a->enemy_fx=(SpellFx){0}; a->weave.count=0;
    a->observing=false;
    a->observation=0;
    a->thief_prompt.stage=0;
    stop_verse(&a->campaign);
    ++a->area_generation; /* An in-area portal also terminates the current motion segment. */
    if (changed) {
        audio_clear(&a->audio);
        area_trap_clear(&a->trap);
        a->cavern_timer=(CavernTimer){0};
        a->bolt_count=0;
    }
    if (terminal_hit(a)) return true;
    if (changed && arrival && a->campaign.active) {
        chapel_arrival(a);
        a->haunting_pending = campaign_flag(&a->campaign,60);
        haunting_notice(a);
    }
    if (a->campaign.active) audio_select_music(&a->audio, &a->game, a->map.music_track);
    return true;
}

static bool load_area(App *a, unsigned index, const AreaArrival *arrival) {
    return travel_area(a,index,arrival,ARRIVAL_NORMAL);
}

static bool load_level(App *a, unsigned index) { return load_area(a, index, NULL); }

static void clear_chart(App *a) {
    for (unsigned i=0;i<CHART_AREAS;i++) {
        free(a->chart_edge[i]);
        a->chart_edge[i]=NULL;
    }
    exploration_free(&a->history);
    a->speaker_deck=0;
    book_clear(&a->book);
    free(a->editor.undo);
    a->editor=(PageEditor){0};
}

static bool start_opening(App *a, const AssassinStart *saved) {
    a->ringer=(struct Ringer){0};
    a->audio.bell.remaining=a->audio.bell.ticks=0;
    clear_chart(a);
    if (!load_area(a, campaign_start.level, &campaign_start)) return false;
    if (!campaign_place_opening(&a->campaign, &a->map, &a->game, saved)) {
        snprintf(a->game.error, sizeof(a->game.error), "Cannot initialize the opening encounter");
        return false;
    }
    a->level_time = 0; memset(a->hits,0,sizeof a->hits);
    reset_journal(&a->journal);
    unsigned index = a->campaign.assassin;
    GdPlacement *assassin = &a->map.placements[index];
    a->opening_pose = npc_actor_for_placement(&a->game, assassin, index);
    if (saved) {
        a->opening_pose.heading = saved->heading;
        a->opening_pose.wait = saved->wait;
        a->opening_pose.awake = saved->awake;
    }
    a->opening_clock = (AnimationClock){0};
    npc_project_pose(&a->opening_pose, assassin);
    return true;
}

static bool start_campaign(App *a, uint32_t seed) {
    AssassinStart saved;
    return campaign_begin(&a->campaign, &a->game, seed)
        && campaign_load_quick_start_assassin(&a->game, &saved) && start_opening(a, &saved);
}

static void init_creation(App *a, uint32_t seed) {
    a->view = EXPLORE;
    a->creation.stage = CREATION_RACE;
    a->creation.draft.random = seed;
}

#include "heart.h"

/* +ce6a queues the companion event before +ce93 transfers control.
   Consume edges as a group so the victim order cannot spend the marker. */
static void collect_deaths(App *a) {
    Campaign *c=&a->campaign;
    if (!c->active || a->defeated) return;
    bool tatian=false;
    for (unsigned i=0;i<campaign_size(c);i++) {
        CampaignMember *pc=c->party+i;
        if (!pc->just_died) continue;
        pc->just_died=false;
        if (pc->hp) continue;
        if (c->companion[i]==6 && !campaign_flag(c,70)) a->irmgarde_pending=true;
        if (c->companion[i]==5) tatian=true;
    }
    if (campaign_defeated(c)) {
        a->defeated=true;
        a->heart_pending=false;
    } else if (tatian && a->profile==PROFILE_ENHANCED && !c->strahd_wrath_awakened) {
        c->strahd_wrath_awakened=a->heart_pending=true;
    }
}

static bool terminal_hit(App *a) {
    if (campaign_defeated(&a->campaign)) {
        if (hunt_enabled(a)) hunt_reset(a);
        collect_deaths(a);
    }
    return a->defeated;
}

static void dispatch_death_remark(App *a) {
    if (a->irmgarde_pending && !a->defeated && !a->pending_cinematic && a->dialogue.stage==DIALOGUE_CLOSED) {
        a->irmgarde_pending=false;
        party_remark(a,106);
    }
}

static bool save_available(const App *a) {
    /* Finish the current modal action before creating a checkpoint. */
    return !a->defeated && !a->camp.active && !a->eye.active && !a->shot.type && !a->bolt_count && !area_trap_active(&a->trap) && a->campaign.active && !a->scene_enabled && a->creation.stage == CREATION_CLOSED
        && a->dialogue.stage == DIALOGUE_CLOSED && !a->pending_spell && !a->pending_cinematic;
}

static SaveResult save_adventure(App *a, unsigned slot, bool overwrite) {
    if (!save_available(a)) return SAVE_INVALID;
    classic_cancel_items(a);
    classic_stop_travel(a);
    SavedAdventure state = {
        .history = a->history, .campaign = a->campaign, .level = a->level, .member = a->inventory_member,
        .x = a->x, .y = a->y, .yaw = a->yaw, .pitch = a->pitch, .world = a->world,
        .npcs = a->npcs, .drops = a->dropped_items, .drop_count = a->dropped_count,
        .opening = a->opening_pose, .opening_clock = a->opening_clock, .animation = a->animation
    };
    for (unsigned i=0;i<campaign_size(&state.campaign);i++)
        if (!campaign_participates(&state.campaign.party[i])) state.campaign.party[i].verse_until=0;
    if (!state.campaign.arrived)
        for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i) state.loot[i] = a->map.placements[a->campaign.loot+i];
    char directory[SAVE_PATH_SIZE];
    SaveResult result = save_directory(a->save_path, a->game.directory, true, directory);
    a->book.speakers=a->speaker_deck;
    state.writing=&a->book;
    return result == SAVE_OK ? save_write(directory, slot, overwrite, &a->game, &state) : result;
}

static void free_adventure(App *a) {
    reset_journal(&a->journal);
    clear_chart(a);
    gd_free_map(&a->map);
    world_state_free(&a->world);
    npc_world_free(&a->npcs);
    hud_free(&a->hud);
    free(a->door_open);
    free(a->animation);
    free(a->dropped_items);
}

static SaveResult load_adventure(App *a, unsigned slot) {
    if (a->scene_enabled || a->dialogue.stage != DIALOGUE_CLOSED || a->pending_spell || a->pending_cinematic)
        return SAVE_INVALID;
    char directory[SAVE_PATH_SIZE];
    SaveResult result = save_directory(a->save_path, a->game.directory, false, directory);
    if (result != SAVE_OK) return result;
    GameData game = a->game; /* Read-only resource ownership is shared during reconstruction. */
    SavedAdventure state = {0};
    Notebook writing={0};
    result = save_read_book(directory,slot,&game,&state,&writing);
    if (result != SAVE_OK) return result;
    if (game.game_id==GD_STRAHD && (a->profile==PROFILE_CLASSIC || !game.improved_equipment)
        && gp_original_error(&state.campaign)) {
        book_clear(&writing);
        save_free(&state);
        return SAVE_EQUIPMENT;
    }
    App next = {
        .profile = a->profile,
        .history = state.history, .game = game, .campaign = state.campaign, .world = state.world, .npcs = state.npcs,
        .animation = state.animation, .dropped_items = state.drops, .dropped_count = state.drop_count,
        .opening_pose = state.opening, .opening_clock = state.opening_clock,
        .x = state.x, .y = state.y, .yaw = state.yaw, .pitch = state.pitch, .no_hud = a->no_hud
    };
    bool built = load_area_at(&next, state.level, NULL, true, ARRIVAL_NORMAL);
    if (built && !next.campaign.arrived) {
        const NpcActor *actor = &next.opening_pose;
        AssassinStart saved = {actor->x_fixed, actor->y_fixed, actor->heading,
                               actor->wait, next.campaign.assassin_hp, actor->awake};
        built = campaign_place_opening(&next.campaign, &next.map, &next.game, &saved);
        if (built) {
            GdPlacement *assassin = &next.map.placements[next.campaign.assassin];
            assassin->hidden = next.campaign.assassin_hp <= 0;
            npc_project_pose(actor, assassin);
            for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i) next.map.placements[next.campaign.loot+i] = state.loot[i];
        }
    }
    if (built) built = add_area_drops(&next.map, next.level, next.dropped_items, next.dropped_count);
    if (!built) {
        book_clear(&writing);
        free_adventure(&next);
        return SAVE_INVALID;
    }
    a->observing=false;
    a->observation=0;
    free_adventure(a);
    a->cavern_timer=(CavernTimer){0};
    area_trap_clear(&a->trap); a->bolt_count=0;
    a->combat_score_until=0;
    a->resistance_until=0;
    a->shot=(Flight){0};
    a->eye=(WizardEye){0};
    a->strike=(Strike){0};
    a->spell_fx=a->enemy_fx=(SpellFx){0}; a->weave.count=0;
    a->thief_prompt.stage=0;
    a->history = next.history;
    a->map_generation = 0;
    a->carry_aim_item=0;
    a->carry_resume_capture=false;
    a->heart_pending=a->irmgarde_pending=a->defeated=false;
    hunt_reset(a);
    a->campaign = next.campaign;
    a->haunting_pending = false;
    a->ringer=(struct Ringer){0};
    a->audio.bell.ticks=0;
    a->world = next.world;
    a->npcs = next.npcs;
    a->animation = next.animation;
    a->opening_pose = next.opening_pose;
    a->opening_clock = next.opening_clock;
    a->dropped_items = next.dropped_items;
    a->dropped_count = next.dropped_count;
    a->map = next.map;
    a->door_open = next.door_open;
    a->hud = next.hud;
    a->book=writing;
    a->speaker_deck=writing.speakers;
    a->level = next.level; a->palette = next.palette;
    a->x = next.x; a->y = next.y; a->yaw = next.yaw; a->pitch = next.pitch;
    a->inventory_member = state.member;
    a->shape_menu=false;
    a->selected_member = a->selected_slot = a->spell_member = a->spell_tier = 0;
    a->inventory_item_cursor = false;
    a->classic_pointer = (ClassicPointer){0};
    classic_cancel_items(a);
    classic_stop_travel(a);
    a->view = EXPLORE;
    a->creation.stage = CREATION_CLOSED;
    a->inventory_open = a->spellbook_open = a->item_selected = a->help = false;
    a->open_container = a->character_sheets = 0;
    a->drag=(InventoryDrag){0};
    a->level_time = 0; memset(a->hits,0,sizeof a->hits);
    a->message_time = 0;
    a->audio.bell.remaining=0;
    audio_clear(&a->audio);
    audio_select_music(&a->audio, &a->game, a->map.music_track);
    return SAVE_OK;
}

static Wall *texture_for(App *a, unsigned index) {
    if (index >= a->game.resources[4].count) return NULL;
    Wall *wall = &a->walls[index];
    if (!wall->pixels && !gd_decode_texture(&a->game, index, &wall->pixels, &wall->width, &wall->height)) return NULL;
    return wall;
}

static double upper_wall(const App *a, uint16_t cell) {
    return (cell & 0x200) ? WALL_HEIGHT*a->map.upper_height/128.0 : 0;
}

typedef struct {
    int x, y, side, door;
    unsigned material, variant;
    double distance, texture_u;
} RayHit;

static unsigned switch_variant(const GdMap *map, int x, int y) {
    const GdCellEvent *event = gd_cell_event(map, x, y);
    return event && event->raw[0] == 2 ? event->raw[1] & 3u : 0;
}

static unsigned wall_resource(const App *a, const RayHit *hit, bool upper) {
    unsigned axis = hit->door < 0 ? hit->side*2u : 0;
    return a->map.materials[axis+upper][hit->material] + hit->variant;
}

static int wall_column(const RayHit *hit, double rx, double ry);

static bool cast_ray_from(const App *a, double ox, double oy, double rx, double ry,
                          double reach, bool interaction, double rise, bool render, RayHit *hit) {
    int x=(int)floor(ox), y=(int)floor(oy);
    double ddx = fabs(rx) < 1e-12 ? 1e30 : fabs(1/rx);
    double ddy = fabs(ry) < 1e-12 ? 1e30 : fabs(1/ry);
    int sx = rx < 0 ? -1 : 1, sy = ry < 0 ? -1 : 1;
    double next_x = (rx < 0 ? ox-x : x+1-ox)*ddx;
    double next_y = (ry < 0 ? oy-y : y+1-oy)*ddy;
    double entered = 0;
    int side = fabs(rx) >= fabs(ry) ? 0 : 1;
    for (unsigned step = 0; step < 1024 && entered <= reach; ++step) {
        if (x < 0 || y < 0 || x >= (int)a->map.width || y >= (int)a->map.height) break;
        unsigned cell = (unsigned)y*a->map.width + (unsigned)x;
        uint16_t flags = a->map.cells[cell];
        unsigned mat = flags & 63;
        /* C+32c89 and C+32d73 skip illusion cells only for sight.
           Collision, targeting for melee and projectile travel stay physical. */
        if (mat && !(render && (flags&0x800) && campaign_senses(&a->campaign,TRUE_SIGHT))) {
            int door = (flags & 0x80) && a->map.door_by_cell ? a->map.door_by_cell[cell] : -1;
            double distance = entered, u = 0;
            bool found = step != 0;
            if (door >= 0) {
                /* Original ray code samples a tile-midpoint plane on its entry axis. */
                double component = side ? ry : rx;
                distance = fabs(component) < 1e-12 ? -1
                    : ((side ? y+0.5-oy : x+0.5-ox) / component);
                double along = side ? ox+distance*rx-x : oy+distance*ry-y;
                found = distance >= entered-1e-9 && distance <= fmin(next_x,next_y)+1e-9
                    && distance <= reach && along >= 0 && along < 1;
                if (found) {
                    if (interaction) u = along;
                    else found = a->door_open && door_panel_hit(a->door_open[door], along, &u);
                }
            } else if (found) {
                u = side ? ox+distance*rx : oy+distance*ry;
                u -= floor(u);
            }
            if (found && render && rise > 0)
                found = EYE_HEIGHT + rise*distance < WALL_HEIGHT + upper_wall(a, flags);
            if (found) {
                unsigned variant = door < 0 && (flags & 0x1000) ? switch_variant(&a->map, x, y) : 0;
                *hit = (RayHit){x,y,side,door,mat,variant,distance,u};
                return true;
            }
        }
        if (next_x < next_y) { entered = next_x; next_x += ddx; x += sx; side = 0; }
        else { entered = next_y; next_y += ddy; y += sy; side = 1; }
    }
    return false;
}

static bool cast_ray(const App *a, double rx, double ry, double reach, bool interaction, RayHit *hit) {
    return cast_ray_from(a, a->x, a->y, rx, ry, reach, interaction, 0, false, hit);
}

static int target_door(const App *a) {
    RayHit hit;
    return cast_ray(a, cos(a->yaw), sin(a->yaw), 1.75, true, &hit) ? hit.door : -1;
}

/* Multiply both focal lengths, equivalent to dividing tan(FOV/2)
   by the optical factor. Recompute from the unmodified view each time. */
static double observation_scale(const App *a) {
    return a->profile==PROFILE_ENHANCED ? 1.0+1.5*a->observation : 1.0;
}

static SceneCamera viewport_camera(const App *a, Viewport view, bool double_scanlines) {
    /* SINTAB +172c..1737, C+33509, 3577d and 32680. A wall at unit
       optical depth spans 350 VGA rows. Enhanced keeps the same vertical
       coverage and converts 5:3 pixels to square pixels before widening. */
    double sy = view.h/256.0, sx = double_scanlines ? 1 : sy*5/3;
    double zoom=double_scanlines ? 1.0 : observation_scale(a);
    double back = 0x5700/65536.0;
    double origin_x=a->eye.active ? a->eye.x : a->x, origin_y=a->eye.active ? a->eye.y : a->y;
    double x=origin_x-back*cos(a->yaw), y=origin_y-back*sin(a->yaw);
    if (blocked(a,(int)floor(x),(int)floor(y))) { x=origin_x; y=origin_y; back=0; }
    return (SceneCamera){
        .x=x, .y=y, .yaw=a->yaw, .pitch=a->pitch,
        .focal=175*sx*zoom, .eye_height=EYE_HEIGHT, .width=view.w, .height=view.h,
        .vertical_focal=350*sy/WALL_HEIGHT*zoom, .setback=back, .original_scale=true
    };
}

static SceneCamera world_camera(const App *a) {
    /* Keep the native interaction rays independent of render resolution. */
    return viewport_camera(a, world_viewport(a), false);
}

typedef struct {
    int door;
    SceneHit sprite;
    const GdCellEvent *wall_switch;
    unsigned sign;
} CrosshairTarget;

static unsigned gothic_village(const App *a);

static bool castle_key_area(unsigned level) {
    return level == 9 || level == 14 || level == 31;
}

static bool switch_hit(App *a, const GdCellEvent *event, unsigned texture, unsigned u, unsigned v) {
    if (!event || !(event->raw[1] & 4)) return false;
    /* C+0x20e08 receives row first, then column. */
    if (event->raw[0] == 4) {
        if (castle_key_area(a->level)) {
            bool lock = (a->level == 9 && (texture == 331 || texture == 332))
                     || (a->level == 14 && texture == 338) || (a->level == 31 && texture == 417);
            return lock && u >= 29 && u <= 40 && v >= 29 && v <= 53;
        }
        if ((a->level == 3 && texture == 474) || (a->level == 4 && texture == 475))
            return u >= 29 && u <= 40 && v >= 29 && v <= 53;
        if (a->level == 1 && texture == 395) return u >= 25 && u <= 41 && v >= 28 && v <= 53;
        if (a->level == 18 && texture == 386) return u >= 23 && u <= 41 && v >= 38 && v <= 66;
        /* C+20ec7 scans the standard lock list at D+d828. */
        if ((a->level == 2 && texture == 472)
            || (a->level == 7 && (texture == 375 || texture == 476 || texture == 477))
            || (a->level == 0 && (texture == 396 || texture == 472)) || (a->level == 8 && texture == 473) || (a->level == 10 && (texture == 374 || texture == 470)))
            return u >= 29 && u <= 40 && v >= 29 && v <= 53;
    }
    if (event->raw[0] == 4 && a->level == 5) {
        if (texture == 347) return u >= 21 && u <= 41 && v >= 18 && v <= 51;
        return texture >= 352 && texture <= 355 && u >= 29 && u <= 40 && v >= 29 && v <= 53;
    }
    if (event->raw[0] == 4 && a->level == 6)
        return texture >= 378 && texture <= 381 && u >= 29 && u <= 40 && v >= 29 && v <= 53;
    return event->raw[0] == 2 && gd_switch_texel(&a->game,texture,u,v);
}

static double wall_ray_limit(const SceneCamera *camera, SceneSlope slope, double reach) {
    if (slope.rise > 0) return fmin(reach, (WALL_HEIGHT-camera->eye_height)/slope.rise);
    if (slope.rise < 0) return fmin(reach, -camera->eye_height/slope.rise);
    return reach;
}

static CrosshairTarget point_target(App *a, SceneCamera camera, double x, double y, double max_reach,
                                    bool include_switches, bool centered) {
    double offset = (x-camera.width/2)/camera.focal;
    double vertical = (y-camera.height/2)/scene_vertical_focal(&camera);
    SceneSlope slope = scene_slope(&camera, y);
    double dx = cos(a->yaw), dy = sin(a->yaw);
    double rx = dx*slope.forward + dy*offset, ry = dy*slope.forward - dx*offset;
    double reach = max_reach/sqrt(centered ? 1+2*offset*offset : 1+offset*offset+vertical*vertical);
    reach += camera.setback;
    double wall_reach = wall_ray_limit(&camera, slope, reach);
    bool can_use_switch = include_switches && a->campaign.active && campaign_party_alive(&a->campaign)
        && slope.forward > 0;
    double probe_reach = can_use_switch
        ? wall_ray_limit(&camera, slope, (SWITCH_REACH+camera.setback)/slope.forward) : wall_reach;
    RayHit hit;
    double wall_limit = reach;
    unsigned sign=0;
    const GdCellEvent *wall_switch = NULL;
    const GdMap *sprites = a->hide_original_entities ? NULL : &a->map;
    if (cast_ray_from(a,camera.x,camera.y,rx,ry,fmax(wall_reach,probe_reach),false,0,false,&hit)) {
        wall_limit = fmin(reach, hit.distance);
        if (can_use_switch && hit.door < 0 && hit.distance*slope.forward < SWITCH_REACH+camera.setback) {
            double z = camera.eye_height + slope.rise*hit.distance;
            const GdCellEvent *event = gd_cell_event(&a->map, hit.x, hit.y);
            /* The entire type-10 wall is readable. Its adjacent warning
               plate is independent and can already be spent on reload. */
            if (a->level==8 && event && event->raw[0]==10 && z>0 && z<=WALL_HEIGHT &&
                (event->raw[9]==4 || event->raw[9]==10)) sign=event->raw[9];
            if (event && event->raw[0]==10 && gothic_village(a) && z>0 && z<=WALL_HEIGHT &&
                hit.distance<=wall_reach) {
                unsigned panel=event->raw[9], col=wall_column(&hit,rx,ry);
                unsigned row=(unsigned)((WALL_HEIGHT-z)*128/WALL_HEIGHT);
                if (panel==5 && a->inn_sign && col>=15 && col<52 && row>=17 && row<67) sign=5;
                if (panel==7 && a->warehouse_sign && col>=3 && col<60 && row>=6 && row<61) sign=7;
            }
            if (z > 0 && z <= WALL_HEIGHT
                && switch_hit(a, event, wall_resource(a, &hit, false), (unsigned)wall_column(&hit, rx, ry),
                                   (unsigned)((WALL_HEIGHT-z)*128/WALL_HEIGHT))
                && scene_pick_at(&a->scene, a->level, &camera, &a->game, sprites,
                                 hit.distance*slope.forward, x, y).kind == SCENE_HIT_NONE)
                wall_switch = event;
        }
    }
    SceneHit sprite = scene_pick_at(&a->scene, a->level, &camera, &a->game, sprites, wall_limit*slope.forward, x, y);
    /* Aim through an open doorway to close its panels. */
    int door = cast_ray_from(a,camera.x,camera.y,rx,ry,wall_reach,true,0,false,&hit) ? hit.door : -1;
    return (CrosshairTarget){door, sprite, wall_switch, sprite.kind==SCENE_HIT_NONE && door<0 ? sign : 0};
}

static CrosshairTarget crosshair_at_reach(App *a, double max_reach, bool include_switches) {
    SceneCamera camera = world_camera(a);
    return point_target(a, camera, camera.width/2+0.5, camera.height/2+0.5, max_reach, include_switches, true);
}

static CrosshairTarget classic_target(App *a, int x, int y, double reach, bool switches) {
    Viewport view = classic_viewport();
    return point_target(a, viewport_camera(a, view, true), x-view.x+0.5, y-view.y+0.5, reach, switches, false);
}

static CrosshairTarget crosshair_target(App *a) {
    return crosshair_at_reach(a, INTERACT_REACH, true);
}

#include "interaction_assist.h"

static bool doorway_occupied(const App *a, unsigned index) {
    const GdDoor *door = &a->map.doors[index];
    /* Keep the original activation clearance and conservatively protect the
       entire native collision tile so a closing door cannot trap the player. */
    double clearance = fmax(DOOR_PLAYER_CLEARANCE, 0.5+PLAYER_RADIUS);
    return fabs(a->x-(door->x+0.5)) <= clearance
        && fabs(a->y-(door->y+0.5)) <= clearance;
}

static void say(App *a, const char *message) {
    snprintf(a->message, sizeof(a->message), "%s", message);
    a->message_time = 2.5;
}

static void world_sound(App *a, unsigned offset, unsigned lane, unsigned priority) {
    if (a->game.sound_bases_available)
        audio_event(&a->audio, "world", a->game.world_sound_base+offset, 255, lane, priority);
}

/* Right vector in map coordinates. Attenuate only the far ear. */
static int lateral(const App *a, double x, double y) {
    if (!a->audio.enhanced || !a->audio.stereo_width) return 0;
    double dx = x-a->x, dy = y-a->y;
    double side = dx*sin(a->yaw)-dy*cos(a->yaw);
    return (int)round(100*side/fmax(1,hypot(dx,dy)));
}

static unsigned sound_draw(App *a, unsigned range) {
    a->sound_random = a->sound_random*UINT32_C(0x41c64e6d)+12345;
    return (((a->sound_random >> 16)&32767)*range) >> 15;
}

static void creature_sound(App *a, unsigned type, unsigned field, const GdPlacement *p) {
    if (!a->audio.enabled || !a->game.sound_bases_available) return;
    const uint8_t *npc = campaign_npc(&a->game, type);
    if (!npc) return;
    unsigned offset = npc[field] | (unsigned)npc[field+1] << 8;
    unsigned base = field == 0x43 ? a->game.world_sound_base : a->game.npc_sound_base;
    int pan = p ? lateral(a,p->x_fixed/65536.0,p->y_fixed/65536.0) : 0;
    const char *source = field == 0x43 ? "death" : field == 0x41 ? "hurt" :
                         field == 0x3d ? "pursuit" : "strike";
    audio_direction(&a->audio,source,
                    base+offset,255,1,pan);
}

/* C+186c3 copies definition +35h to actor +8. C+1b93d uses
   integer tile deltas before the ordinary awareness sound draw. */
static void pursuit_sound(App *a, const GdPlacement *p, int dx, int dy) {
    if (!a->audio.enabled || abs(dx) > 10 || abs(dy) > 10) return;
    const uint8_t *def = campaign_npc(&a->game,p->type_id);
    if (def && !(def[0x35]&0x10) && sound_draw(a,1000) > 990)
        creature_sound(a,p->type_id,0x3d,p);
}

static void npc_sound(App *a, unsigned type, unsigned field) {
    creature_sound(a,type,field,NULL);
}

/* A valid attack can reach beyond the rounded DOS proximity threshold.
   Hold through recovery without changing targeting, AI or saved state. */
#define RESISTANCE_HOLD_TICKS ((uint64_t)(3.0/CAMPAIGN_TICK_SECONDS))
/* C+CD44 stores the incoming argument before temporary HP or lethal
   clipping. One expiry per member, reset only on a new positive hit. */
static void portrait_impact(App *a, unsigned slot, int amount) {
    if (slot<campaign_size(&a->campaign) && amount>0)
        a->hits[slot]=(PortraitHit){amount,cinematic_ns(54)/1.e9};
}

#include "combat_history.h"

static void combat_score(App *a, uint64_t ready) {
    if (a->resistance_until)
        a->resistance_until=a->campaign.combat_tick+RESISTANCE_HOLD_TICKS;
    if (!a->audio.enabled || a->audio.music_track!=a->map.music_track) return;
    uint64_t recovery=a->campaign.combat_tick+(uint64_t)ceil(NPC_RECOVERY_TICKS*ENCOUNTER_SECONDS/CAMPAIGN_TICK_SECONDS);
    if (ready<recovery) ready=recovery;
    if (ready>a->combat_score_until) a->combat_score_until=ready;
}

static void advance_impacts(App *a, double dt) {
    for (unsigned i=0;i<PARTY_CAPACITY;++i)
        if (a->hits[i].remaining>0) a->hits[i].remaining=fmax(0,a->hits[i].remaining-dt);
}

static int actor_strike(App *a, unsigned type, unsigned heading, bool slowed, int *reflected, unsigned actor_id) {
    combat_score(a,0);
    int hp[PARTY_CAPACITY];
    bool protected = a->developer && a->god;
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) hp[i] = a->campaign.party[i].hp;
    double degrees = fmod(a->yaw*180/PI-90,360);
    if (degrees < 0) degrees += 360;
    unsigned skins[PARTY_CAPACITY];
    for (unsigned i=0;i<campaign_size(&a->campaign);++i) skins[i]=a->campaign.party[i].stoneskin;
    unsigned conditions[PARTY_CAPACITY];
    for (unsigned i=0;i<campaign_size(&a->campaign);++i) conditions[i]=a->campaign.party[i].conditions;
    CombatMath m;
    int damage = campaign_strike_observed(&a->campaign,&a->game,(int)type,a->map.sky_type == 255,
                                    (unsigned)(degrees/45)+heading,slowed,reflected,&m);
    for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
        const CampaignMember *pc=a->campaign.party+i;
        if (!damage && pc->stoneskin<skins[i]) {
            if (a->profile==PROFILE_ENHANCED) a->spell_fx=(SpellFx){SPELL_STONESKIN,i,0,.4,false};
            say(a,pc->stoneskin ? "STONESKIN BLOCKS THE ATTACK" : "STONESKIN WEARS OFF");
        }
    }
    /* Preserve target choice, rolls, armor wear, sounds and attack timing. */
    if (protected)
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) a->campaign.party[i].hp = hp[i];
    if (m.plane_block || *reflected)
        light_pulse(a,SPELL_NEGATIVE_PLANE,a->x,a->y,1);
    if (!protected && m.hit && !m.contact_protected && m.member>=0) portrait_impact(a,(unsigned)m.member,m.raw);
    if (m.member>=0) {
        log_incoming(a,&m,hp[m.member],*reflected,type,actor_id);
        log_changes(a,m.member,a->campaign.party[m.member].hp,conditions[m.member],"contact");
    }
    if (a->profile==PROFILE_ENHANCED && m.plane_block)
        say(a,m.plane_discharge ? "LEVEL DRAIN BLOCKED / WARD DISCHARGED" :
            a->campaign.party[m.member].negative_plane ? "LEVEL DRAIN BLOCKED / WARD ACTIVE" : "LEVEL DRAIN BLOCKED");
    if (m.old_level && a->profile==PROFILE_ENHANCED)
        drain_notice(a,&m,type);
    if (campaign_defeated(&a->campaign) && m.member>=0 && !a->campaign.party[m.member].hp) return damage;
    if (damage) npc_sound(a, type, 0x3f); /* C+0xda15. */
    else world_sound(a, 9, 0, 1);         /* C+0xdabc. */
    return damage;
}

static int strike_with_return(App *a,unsigned type,unsigned heading,bool slowed,int *reflected) {
    return actor_strike(a,type,heading,slowed,reflected,0);
}

static int enemy_strike_from(App *a, unsigned type, unsigned heading, bool slowed) {
    int reflected;
    return strike_with_return(a,type,heading,slowed,&reflected);
}

static int enemy_strike(App *a, unsigned type) {
    return enemy_strike_from(a,type,a->opening_pose.heading,a->opening_pose.slowed);
}

static bool opening_encounter(const App *a) {
    return a->campaign.active && !a->campaign.arrived && a->level == campaign_start.level;
}

static bool opening_actor_blocks(const App *a, double x, double y) {
    if (!opening_encounter(a) || a->campaign.assassin_hp <= 0) return false;
    const GdPlacement *actor = &a->map.placements[a->campaign.assassin];
    const uint8_t *npc = campaign_npc(&a->game, actor->type_id);
    if (!npc) return false;
    double radius = (npc[0x16] + 256u*npc[0x17] + 0x3e8) / 65536.0;
    return fabs(x - actor->x_fixed/65536.0) <= radius
        && fabs(y - actor->y_fixed/65536.0) <= radius;
}

static bool line_to_entity(const App *a, double x, double y, double reach, bool aimed) {
    x -= a->x; y -= a->y;
    double distance = hypot(x, y);
    if (distance > reach) return false;
    if (distance < 0.025) return !aimed;
    if (aimed && x*cos(a->yaw)+y*sin(a->yaw) < 0.85*distance) return false;
    RayHit hit;
    return !cast_ray(a, x/distance, y/distance, distance, false, &hit) || hit.distance >= distance;
}

static void opening_drop_loot(App *a, GdPlacement *actor) {
    actor->hidden = true;
    double x = actor->x_fixed / 65536.0, y = actor->y_fixed / 65536.0;
    for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i) {
        GdPlacement *loot = &a->map.placements[a->campaign.loot + i];
        double angle = a->yaw + ((160 - (int)campaign_drop_aim[i]) / 3) * PI / 180;
        double drop_x = x + 1.5*cos(angle), drop_y = y + 1.5*sin(angle);
        if (!walkable(a, drop_x, drop_y)) { drop_x = x; drop_y = y; }
        loot->x_fixed = (uint32_t)llround(drop_x * 65536);
        loot->y_fixed = (uint32_t)llround(drop_y * 65536);
        loot->in_bounds = true;
        loot->hidden = false;
    }
}

/* C+e825 caps current HP at d4 before the minimum one-point hit
   at C+c993. Route the total through the usual boss and quest gates. */
static void resolve_harm(CampaignAttack *attack,int hp) {
    if (attack->item==HAND_HARM && attack->status==ATTACK_HIT)
        attack->damage=1+(hp>attack->damage ? hp-attack->damage : 0);
}

static void show_swing(App *a, unsigned target, CampaignAttack attack) {
    if (attack.status<ATTACK_MISS) return;
    combat_score(a,a->campaign.party[attack.member].hand_ready[attack.hand]);
    if (a->profile!=PROFILE_ENHANCED) return;
    int id=attack.item;
    a->strike=weapon_strike(id,attack.hand,attack.status==ATTACK_HIT,target);
}

static const char resistance_notice[]="Your weapon barely harms this creature.";

static bool showing_resistance(const App *a) {
    return a->profile==PROFILE_ENHANCED && a->resistance_until && a->message_time>0 && !strcmp(a->message,resistance_notice);
}

static void report_attack(App *a, CampaignAttack attack) {
    if (attack.status==ATTACK_MISS) world_sound(a,9,1,1); /* C+0xe9c8. */
    if (a->profile==PROFILE_ENHANCED && attack.weapon_resisted && !a->resistance_until) {
        a->resistance_until=a->campaign.combat_tick+RESISTANCE_HOLD_TICKS;
        say(a,resistance_notice);
        return;
    }
    if (showing_resistance(a)) return;
    if (attack.status == ATTACK_UNUSABLE) { say(a, "NO USABLE MELEE ATTACK"); return; }
    if (attack.status == ATTACK_RECOVERING) { say(a, "HAND RECOVERING"); return; }
    const CampaignMember *member = &a->campaign.party[attack.member];
    char name[41] = "UNARMED", message[96];
    int item = attack.item;
    if (member->form) strcpy(name,shape_name(member->form));
    if (item >= 0) inventory_title(&a->game,item,member->identified&(1u<<(HAND_RIGHT+attack.hand)),name);
    if (attack.status == ATTACK_HIT)
        snprintf(message, sizeof(message), "%s %s: %.30s HITS FOR %d", member->name,
                 attack.hand ? "LEFT" : "RIGHT", name, attack.damage);
    else snprintf(message, sizeof(message), "%s %s: %.30s MISSES", member->name,
                  attack.hand ? "LEFT" : "RIGHT", name);
    say(a, message);
}

/* CODE.2 1d2e8 / 1d2ff. The speakers are party members, not the Assassin.
   These events have irreversible native triggers. Do not spend combat RNG
   or add redundant seen bits to the campaign save. */
static bool opening_class(const CampaignMember *m, unsigned id) {
    for (unsigned j = 0; j < PARTY_CLASSES; ++j)
        if (m->classes[j] == id) return true;
    return false;
}

static unsigned opening_line(const Campaign *c, bool defeat) {
    unsigned line = defeat ? 664 : 660;
    for (unsigned i = 0; i < campaign_size(c); ++i) {
        const CampaignMember *m = &c->party[i];
        if (m->hp <= 0) continue;
        if (defeat) {
            if (opening_class(m,3)) return 661;
            if (!m->alignment) line = 662;
            else if (line == 664 && opening_class(m,4)) line = 663;
        } else {
            if (opening_class(m,2)) return 658;
            if (m->race == 5) line = 659;
        }
    }
    return line;
}

/* CODE.2 +1ca2c takes the first matching seat. +1c924 begins at
   a random seat and scans cyclically. Mirror the DOS generator separately
   so presenting a remark never advances the campaign's combat sequence. */
/* A shuffled pair for generic presentation only. The low bit records
   the second draw owed. Rebuild eligibility from the current formation. */
static unsigned generic_voice(App *a) {
    Campaign *c=&a->campaign;
    unsigned seats[PARTY_CAPACITY],count=0;
    for (unsigned pass=0;pass<2 && !count;pass++)
        for (unsigned i=0;i<campaign_size(c);i++)
            if ((pass || !c->companion[i]) && campaign_participates(&c->party[i])) seats[count++]=i;
    if (!count) return PARTY_CAPACITY;
    if (count==1) return seats[0];
    uint32_t deck=a->speaker_deck;
    if (!(deck&1)) deck=((deck?deck:UINT32_C(0x56b9491a))*1664525u+1013904223u)|1u;
    else deck&=~1u;
    a->speaker_deck=deck;
    return seats[(deck>>31)^(deck&1)];
}

static unsigned opening_voice(App *a, unsigned id) {
    const Campaign *c = &a->campaign;
    bool random = id == 660 || id >= 664;
    if (random && a->profile==PROFILE_ENHANCED) return generic_voice(a);
    unsigned first = 0;
    if (random) {
        if (id != 667) a->voice_random = c->random;
        a->voice_random = a->voice_random*UINT32_C(0x41c64e6d)+12345;
        first = (a->voice_random >> 29)&3;
    }
    for (unsigned pass = 0; pass <= (unsigned)random; ++pass)
        for (unsigned j = 0; j < PARTY_CAPACITY; ++j) {
            unsigned i = (first+j)%PARTY_CAPACITY;
            if (i >= campaign_size(c) || c->party[i].hp <= 0) continue;
            const CampaignMember *m = &c->party[i];
            if (random && !pass && c->companion[i]) continue;
            if (random || (id == 658 && opening_class(m,2)) || (id == 659 && m->race == 5)
                || (id == 661 && opening_class(m,3)) || (id == 662 && !m->alignment)
                || (id == 663 && opening_class(m,4))) return i;
        }
    return PARTY_CAPACITY;
}

static bool opening_reply(App *a, unsigned id) {
    if (a->dialogue.stage != DIALOGUE_CLOSED || !offer_party_notice(a,id,0)) return false;
    a->voice = opening_voice(a,id);
    if (id == 665) {
        int h = (int)lround(remainder(a->yaw,2*PI)*180/PI);
        a->mist = (Mist){.stage=MIST_WALK,.x=a->x,.y=a->y,.hour=a->campaign.hour,.heading=(h+270)%360};
    }
    a->message_time = 0;
    return true;
}

static unsigned award_experience(App *a, unsigned type) {
    Campaign *campaign = &a->campaign;
    uint8_t before[PARTY_CAPACITY][PARTY_CLASSES];
    unsigned count = campaign_size(campaign);
    for (unsigned i=0; i<count; ++i)
        memcpy(before[i],campaign->party[i].levels,sizeof before[i]);
    uint32_t xp[PARTY_CAPACITY][PARTY_CLASSES];
    for (unsigned i=0;i<count;++i) memcpy(xp[i],campaign->party[i].experience,sizeof xp[i]);
    unsigned changes = campaign_award_experience(campaign,&a->game,type);
    for (unsigned i=0;i<count;++i) {
        const CampaignMember *pc=campaign->party+i;
        unsigned gained=0;
        for (int j=0;j<PARTY_CLASSES;++j) gained+=pc->experience[j]-xp[i][j];
        if (gained) record_event(a,LOG_INFO,"%.16s gains %u experience.",pc->name,gained);
        for (int j=0;j<PARTY_CLASSES;++j) if (pc->levels[j]>before[i][j])
            record_event(a,LOG_CURE,"%.16s advances to level %u.",pc->name,pc->levels[j]);
    }
    if (!changes || a->profile != PROFILE_ENHANCED) return changes;
    /* Merge successive awards but never carry a departed companion's levels
       over to a replacement. Keep the actual new level, even after a drain. */
    for (unsigned i=0; i<PARTY_CAPACITY; ++i) {
        LevelGain *gain = &a->gains[i];
        const CampaignMember *pc = &campaign->party[i];
        if (a->level_time<=0 || i>=count || gain->portrait!=pc->portrait_offset)
            *gain = (LevelGain){.portrait=pc->portrait_offset};
        if (i<count) for (unsigned j=0; j<PARTY_CLASSES; ++j)
            if (pc->levels[j]>before[i][j]) gain->levels[j]=pc->levels[j];
    }
    a->level_time = 6;
    return changes;
}

static void damage_opening(App *a, int damage) {
    GdPlacement *actor = &a->map.placements[a->campaign.assassin];
    if (a->campaign.assassin_hp<=0) return;
    a->campaign.assassin_hp -= damage;
    if (a->campaign.assassin_hp <= 0) {
        creature_sound(a,actor->type_id,0x43,actor);
        unsigned levels = award_experience(a, actor->type_id);
        opening_drop_loot(a, actor);
        if (!opening_reply(a,opening_line(&a->campaign,true)))
            say(a, levels ? "PARTY ADVANCED" : "ASSASSIN DEFEATED");
    } else if (damage) {
        creature_sound(a,actor->type_id,0x41,actor);
        a->opening_pose.held=false;
        a->opening_pose.phase = NPC_HIT;
        a->opening_pose.wait = 2; /* Weapon and projectile paths pass mode 0 to C+0xe284. */
        npc_project_pose(&a->opening_pose, actor);
    }
}

static bool launch_item(App *a,int hand);

static void attack_opening(App *a, int hand) {
    if (!opening_encounter(a) || a->campaign.assassin_hp <= 0
        || !campaign_party_alive(&a->campaign)) return;
    if (launch_item(a,hand)) return;
    const GdPlacement *actor = &a->map.placements[a->campaign.assassin];
    if (!line_to_entity(a, actor->x_fixed/65536.0, actor->y_fixed/65536.0, 1.65, true)) {
        say(a, "ASSASSIN OUT OF REACH");
        return;
    }
    CampaignAttack attack=campaign_attack_against(&a->campaign,&a->game,actor->type_id,hand,
                                                   false,a->opening_pose.held,a->opening_pose.slowed);
    resolve_harm(&attack,a->campaign.assassin_hp);
    show_swing(a,a->campaign.assassin,attack);
    int before=a->campaign.assassin_hp;
    CombatEvent *e=log_swing(a,&attack,actor->type_id);
    damage_opening(a, attack.damage);
    log_impact(e,before,a->campaign.assassin_hp,attack.damage);
    if (a->campaign.assassin_hp > 0) report_attack(a, attack);
}

static void step_spell_flights(App *a);

static void step_opening(App *a, double dt) {
    if (!opening_encounter(a) || a->dialogue.stage != DIALOGUE_CLOSED) return;
    dt = fmax(0, fmin(dt, 0.05));
    step_journal_clock(a,dt);
    if (terminal_hit(a)) return;
    if (a->campaign.assassin_hp <= 0 || !campaign_party_alive(&a->campaign)) return;
    if (campaign_invisible(&a->campaign)) return;
    GdPlacement *actor = &a->map.placements[a->campaign.assassin];
    uint64_t previous_tick = a->opening_clock.ticks;
    animation_advance(&a->opening_clock, dt * (NPC_TICK_SECONDS / ENCOUNTER_SECONDS));
    if (a->opening_clock.ticks != previous_tick && !a->opening_pose.wait
        && a->opening_pose.phase != NPC_WINDUP && a->opening_pose.phase != NPC_COMMITTED)
        pursuit_sound(a,actor,(int)a->x-(int)(actor->x_fixed>>16),(int)a->y-(int)(actor->y_fixed>>16));
    if (a->opening_clock.ticks != previous_tick
        && npc_step_assassin(&a->opening_pose, (uint32_t)llround(a->x*65536), (uint32_t)llround(a->y*65536))) {
        int damage = enemy_strike(a, actor->type_id);
        if (terminal_hit(a)) return;
        if (damage) say(a, "ASSASSIN STRIKES");
    }
    actor->x_fixed = a->opening_pose.x_fixed;
    actor->y_fixed = a->opening_pose.y_fixed;
    npc_project_pose(&a->opening_pose, actor);
}

static bool enter_woods(App *a) {
    if (!opening_encounter(a) || !campaign_ready(&a->campaign)) return false;
    unsigned previous_hour = a->campaign.hour;
    a->campaign.hour = 2; /* Original fog sequence at CODE.2+0x222c0. */
    if (!load_area(a, campaign_destination.level, &campaign_destination)) {
        a->campaign.hour = previous_hour;
        say(a, "CANNOT ENTER SVALICH WOODS");
        return false;
    }
    campaign_finish(&a->campaign);
    a->campaign.hour_elapsed = 0;
    if (!opening_reply(a,666)) say(a, "SVALICH WOODS");
    return true;
}

static bool mist_playing(const App *a) {
    return a->mist.stage != MIST_IDLE && a->mist.stage != MIST_WAIT;
}

/* The BIOS/display waits have no portable wall-time equivalent. Advance
   one original display step per update at most, including on slow hosts. */
static void step_mist(App *a, double dt) {
    Mist *m = &a->mist;
    if (!mist_playing(a)) return;
    m->elapsed += fmin(dt,0.12);
    double hold = m->stage == MIST_FILM ? 0.09 : 0.06;
    if (m->elapsed < hold) return;
    m->elapsed = 0;
    if (m->stage == MIST_WALK) mist_walk(m);
    else if (m->stage == MIST_NIGHT) {
        if (m->hour == 2) m->stage = MIST_FILM;
        else m->hour = (m->hour+1)%24;
    } else {
        if (m->frame == MIST_LOAD) {
            a->dialogue = (Dialogue){0};
            if (!enter_woods(a)) { m->stage = MIST_IDLE; return; }
        }
        if (++m->frame == MIST_STILLS) {
            m->stage = MIST_IDLE;
            free(a->mist_image);
            a->mist_image = NULL;
            a->mist_cached = 0;
        }
    }
}

static void skip_mist(App *a) {
    /* Never skip an inventory transaction or cross the next reply. */
    while (mist_playing(a)) step_mist(a,0.12);
}

static bool transfer_opening(App *a) {
    if (!opening_encounter(a) || !campaign_ready(&a->campaign)
        || a->dialogue.stage != DIALOGUE_CLOSED) return false;
    /* 222b8 precedes both the clock change and level load. */
    return opening_reply(a,665) || enter_woods(a);
}

static int target_opening_loot(const App *a) {
    if (!opening_encounter(a) || a->campaign.assassin_hp > 0 || !campaign_party_alive(&a->campaign)) return -1;
    int best = -1;
    double distance = 1.75;
    for (unsigned i = 0; i < CAMPAIGN_DROPS; ++i) {
        const GdPlacement *loot = &a->map.placements[a->campaign.loot + i];
        double x = loot->x_fixed / 65536.0, y = loot->y_fixed / 65536.0;
        if (!loot->hidden && line_to_entity(a, x, y, distance, false)) {
            best = (int)(a->campaign.loot + i);
            distance = hypot(x - a->x, y - a->y);
        }
    }
    return best;
}

static bool opening_pickable(const App *a, unsigned target) {
    return opening_encounter(a) && a->campaign.assassin_hp <= 0 && campaign_party_alive(&a->campaign)
        && target < a->map.placement_count && target >= a->campaign.loot
        && target - a->campaign.loot < CAMPAIGN_DROPS
        && !a->map.placements[target].hidden;
}

static bool stow_world_item(Campaign *party, int member, unsigned type, bool identified) {
    return member < 0 ? campaign_stow_item(party, type, identified)
                      : campaign_stow_member(party, (unsigned)member, type, identified);
}

static bool pickup_opening_for(App *a, unsigned target, int member) {
    if (!opening_pickable(a, target)) return false;
    GdPlacement *loot = &a->map.placements[target];
    if (!stow_world_item(&a->campaign, member, loot->type_id, false)) { say(a, "INVENTORY IS FULL"); return false; }
    loot->hidden = true;
    char name[41], message[96];
    inventory_title(&a->game,loot->type_id,false,name);
    snprintf(message, sizeof(message), "PICKED UP %s", name);
    say(a, message);
    if (campaign_ready(&a->campaign)) transfer_opening(a);
    return true;
}

static void pickup_opening_at(App *a, unsigned target) { pickup_opening_for(a, target, -1); }

static void pickup_opening(App *a) {
    if (campaign_ready(&a->campaign)) { transfer_opening(a); return; }
    int target = target_opening_loot(a);
    if (target < 0) { say(a, "NO ITEM IN REACH"); return; }
    pickup_opening_at(a, (unsigned)target);
}

static int camp_ground_type(const App *a, unsigned target) {
    if (!a->campaign.active || !campaign_party_alive(&a->campaign) || target >= a->map.placement_count) return -1;
    const GdPlacement *object = &a->map.placements[target];
    if (object->kind != GD_PLACEMENT_OBJECT || !object->in_bounds || object->hidden) return -1;
    if (object->player_drop) return object->type_id;
    /* CODE.2 +224e6 selects an object hit, +21704 takes its loaded
       definition regardless of map. gd_placement_sprite applies the
       original loader substitution (84 -> 88, +1888f). Scenery and
       the opening assassin's loot have separate ownership. */
    unsigned definition, resource;
    if (!a->campaign.arrived || !gd_placement_sprite(&a->game,object,&definition,&resource)
        || !campaign_item_movable((int)definition)) return -1;
    return definition;
}

static bool detach_ground_item(App *a, unsigned target) {
    if (opening_pickable(a, target)) {
        a->map.placements[target].hidden = true;
        return true;
    }
    if (camp_ground_type(a, target) < 0) return false;
    GdPlacement *item = &a->map.placements[target];
    if (item->player_drop) {
        unsigned id = UINT32_MAX-item->record_offset;
        if (id >= a->dropped_count || a->dropped_items[id].area != a->level
            || a->dropped_items[id].placement.hidden) return false;
        a->dropped_items[id].placement.hidden = true;
    } else {
        WorldChange change = {a->level, item->record_offset, WORLD_OBJECT_TAKEN, 1};
        if (!world_state_commit(&a->world, &change, 1)) { say(a, "CANNOT PICK UP ITEM"); return false; }
    }
    item->hidden = true;
    return true;
}

static bool pickup_camp_for(App *a, unsigned target, int member) {
    int type = camp_ground_type(a, target);
    if (type < 0) return false;
    const GdPlacement *item = &a->map.placements[target];
    Campaign next = a->campaign;
    if (!stow_world_item(&next, member, (unsigned)type, item->identified)) { say(a, "INVENTORY IS FULL"); return false; }
    if (!detach_ground_item(a, target)) return false;
    a->heart_pending=a->irmgarde_pending=a->defeated=false;
    a->campaign = next;
    char name[41], message[96];
    inventory_title(&a->game,type,item->identified,name);
    snprintf(message, sizeof(message), "YOU PICK UP %s", name);
    say(a, message);
    if (campaign_ready(&a->campaign)) transfer_opening(a);
    else pickup_remark(a,type);
    return true;
}

static void pickup_camp_at(App *a, unsigned target) { pickup_camp_for(a, target, -1); }

static int target_dropped_item(const App *a) {
    double reach = INTERACT_REACH;
    int best = -1;
    for (unsigned i = 0; i < a->map.placement_count; ++i) {
        const GdPlacement *item = &a->map.placements[i];
        if (!item->player_drop || item->hidden) continue;
        double x = item->x_fixed/65536.0, y = item->y_fixed/65536.0;
        if (!line_to_entity(a, x, y, reach, false)) continue;
        best = (int)i;
        reach = hypot(x-a->x, y-a->y);
    }
    return best;
}

static int target_item(const App *a) {
    double dx = cos(a->yaw), dy = sin(a->yaw), closest = 1.75;
    int target = -1;
    for (unsigned i = 0; i < a->scene.object_count; ++i) {
        const SceneObject *object = &a->scene.objects[i];
        if (!object->portable || object->held || object->area != a->level) continue;
        double x = object->x-a->x, y = object->y-a->y, distance = hypot(x,y);
        double forward = x*dx+y*dy;
        if (distance >= closest || forward < 0.025 || forward < 0.9*distance) continue;
        RayHit occluder;
        if (cast_ray(a,x/distance,y/distance,distance,false,&occluder) && occluder.distance < distance)
            continue;
        target = (int)i; closest = distance;
    }
    return target;
}

static void pickup_item_at(App *a, unsigned index) {
    if (!scene_pickup(&a->scene,index,a->level)) { say(a,"INVENTORY IS FULL"); return; }
    char message[96];
    snprintf(message,sizeof(message),"PICKED UP %s",a->scene.objects[index].id);
    say(a,message);
}

static void pickup_item(App *a) {
    int index = target_item(a);
    if (index < 0) { say(a,"NO ITEM IN REACH"); return; }
    pickup_item_at(a, (unsigned)index);
}

static void drop_item(App *a) {
    if (a->inventory_slot >= a->scene.inventory_count) { say(a,"INVENTORY IS EMPTY"); return; }
    double dx = cos(a->yaw), dy = sin(a->yaw), distance = 0.75;
    double x = a->x+distance*dx, y = a->y+distance*dy;
    RayHit hit;
    if (material(a,(int)floor(x),(int)floor(y)) || cast_ray(a,dx,dy,distance,true,&hit)) {
        x = a->x; y = a->y;
    }
    if (material(a,(int)floor(x),(int)floor(y))) { say(a,"STEP ONTO CLEAR FLOOR TO DROP"); return; }
    const SceneObject *object = &a->scene.objects[a->scene.inventory[a->inventory_slot]];
    if (!scene_drop(&a->scene,a->inventory_slot,a->level,x,y)) return;
    if (a->inventory_slot && a->inventory_slot >= a->scene.inventory_count) --a->inventory_slot;
    char message[96];
    snprintf(message,sizeof(message),"DROPPED %s",object->id);
    say(a,message);
}

static unsigned spawn_campaign_drop(App *a, unsigned item, bool identified, double x, double y) {
    unsigned id = 0;
    while (id < a->dropped_count && !a->dropped_items[id].placement.hidden) ++id;
    if (id == SAVE_MAX_DROPS) { say(a, "TOO MANY ITEMS ON THE GROUND"); return UINT_MAX; }
    GdPlacement drop = {
        .record_offset = UINT32_MAX-id, .x_fixed = (uint32_t)(x*65536), .y_fixed = (uint32_t)(y*65536),
        .type_id = (uint16_t)item, .kind = GD_PLACEMENT_OBJECT, .in_bounds = true,
        .player_drop = true, .identified = identified
    };
    unsigned sprite;
    const GdSprite *art = gd_placement_sprite(&a->game, &drop, NULL, &sprite) ? gd_sprite(&a->game, sprite) : NULL;
    if (!art || !art->has_pixels) { say(a, "THIS ITEM CANNOT BE DROPPED HERE"); return UINT_MAX; }
    if (id == a->dropped_count) {
        DroppedItem *items = realloc(a->dropped_items, ((size_t)id+1)*sizeof(*items));
        if (!items) { say(a, "CANNOT DROP ITEM"); return UINT_MAX; }
        a->dropped_items = items;
    }
    if (!place_dropped_item(&a->map, drop)) { say(a, "CANNOT DROP ITEM"); return UINT_MAX; }
    a->dropped_items[id] = (DroppedItem){a->level, drop};
    if (id == a->dropped_count) ++a->dropped_count;
    return id;
}

static void drop_position(App *a, int pointer_x, double *out_x, double *out_y) {
    double heading = a->yaw - ((pointer_x-160)/3)*PI/180;
    if (a->profile == PROFILE_CLASSIC && a->classic_travel.discrete) {
        double dos_angle = fmod(heading-PI/2+4*PI, 2*PI);
        heading = floor(dos_angle/(PI/4)+1e-10)*(PI/4)+PI/2;
    }
    double dx = cos(heading), dy = sin(heading);
    /* The 0x18000 request bypasses the vector helper's sub-tile cap. */
    double x = a->x+1.5*dx, y = a->y+1.5*dy;
    if (a->profile == PROFILE_CLASSIC && a->classic_travel.discrete) {
        x = floor(a->x+round(dx))+0.5;
        y = floor(a->y+round(dy))+0.5;
    }
    RayHit hit;
    double distance = hypot(x-a->x, y-a->y);
    if (!walkable(a, x, y) || (distance > 0
        && cast_ray(a, (x-a->x)/distance, (y-a->y)/distance, distance, true, &hit))) {
        x = a->x;
        y = a->y;
    }
    *out_x = x;
    *out_y = y;
}

/* Reserve all scripted drops on private arrays. No committed object, cursor
   or quest flag may survive a failure partway through a multi-item grant. */
static bool place_items_atomically(App *a, const unsigned *items, const bool *known, unsigned count,
                                   bool dialogue) {
    unsigned old_count = a->dropped_count, old_size = a->map.placement_count;
    unsigned cache = old_size;
    /* C+0x163a3 invokes C+0x1624c. The five rewards share the exact
       coordinates of scenery 78. Reserve and hide it in the same draft. */
    if (dialogue && a->dialogue.conversation == 19) {
        if (a->level != 3 || campaign_flag(&a->campaign,46)) return false;
        for (unsigned i = 0; i < old_size; ++i) {
            const GdPlacement *p = &a->map.placements[i];
            if (p->kind == GD_PLACEMENT_AUXILIARY && p->record_offset == 8335
                && p->type_id == 78 && p->in_bounds && !p->hidden) cache = i;
        }
        if (cache == old_size) return false;
    }
    DroppedItem *old_items = a->dropped_items;
    GdPlacement *old_map = a->map.placements;
    GdPlacement *map = malloc(old_size * sizeof(*map));
    DroppedItem *copy = old_count ? malloc(old_count * sizeof(*copy)) : NULL;
    if (!map || (old_count && !copy)) { free(map); free(copy); return false; }
    memcpy(map, old_map, old_size * sizeof(*map));
    if (old_count) memcpy(copy, old_items, old_count * sizeof(*copy));
    a->dropped_items = copy;
    a->map.placements = map;
    double x, y;
    if (cache < old_size) {
        x = map[cache].x_fixed/65536.0;
        y = map[cache].y_fixed/65536.0;
        map[cache].hidden = true;
    } else drop_position(a, 128, &x, &y);
    for (unsigned i = 0; i < count; ++i) {
        if (spawn_campaign_drop(a, items[i], known && known[i], x, y) != UINT_MAX) continue;
        free(a->dropped_items);
        free(a->map.placements);
        a->map.placements = old_map;
        a->map.placement_count = old_size;
        a->dropped_items = old_items;
        a->dropped_count = old_count;
        return false;
    }
    free(old_items);
    free(old_map);
    return true;
}

static bool place_dialogue_items(void *context, const unsigned *items, unsigned count) {
    return place_items_atomically(context,items,NULL,count,true);
}

/* CODE.2+0x21ac7 checks the four occupied tiles after committing
   a drop of item 137. Other items on those tiles do not contribute. */
static bool ritual_ready(const App *a) {
    if (a->level != 16 || campaign_flag(&a->campaign,68) || a->pending_cinematic) return false;
    static const unsigned cells[4][2] = {{13,19},{11,21},{13,23},{15,21}};
    unsigned mask = 0;
    for (unsigned i = 0; i < a->map.placement_count; ++i) {
        const GdPlacement *p = &a->map.placements[i];
        if (p->kind != GD_PLACEMENT_OBJECT || p->hidden || !p->in_bounds || p->type_id != 137) continue;
        for (unsigned j = 0; j < 4; ++j)
            if ((p->x_fixed >> 16) == cells[j][0] && (p->y_fixed >> 16) == cells[j][1]) mask |= 1u << j;
    }
    return mask == 15;
}

static void report_campaign_drop(App *a, unsigned item) {
    if (item == 137 && ritual_ready(a)) a->pending_cinematic = 8+1;
    world_sound(a, 8, 1, 2); /* C+0x25457 queues before the spatial placement helper. */
    world_sound(a, 1, 1, 3); /* C+0x23d78 loses to the inventory request above. */
    char name[41], message[96];
    inventory_title(&a->game,item,false,name);
    snprintf(message, sizeof(message), "DROPPED %s", name);
    say(a, message);
}

static void drop_campaign_item(App *a) {
    if (!a->item_selected) return;
    CampaignMember *member = &a->campaign.party[a->selected_member];
    if (member->form) { say(a,"RETURN BEFORE DROPPING ITEMS"); return; }
    unsigned slot = a->selected_slot;
    int item = member->inventory[slot];
    if (item < 0) return;
    if (!campaign_item_movable(item)) { say(a,"THIS ITEM STAYS WITH THE CHARACTER"); return; }
    double dx = cos(a->yaw), dy = sin(a->yaw);
    double x = a->x + 0.75*dx, y = a->y + 0.75*dy;
    RayHit hit;
    if (!walkable(a, x, y) || cast_ray(a, dx, dy, 0.75, true, &hit)) {
        say(a, "FACE CLEAR FLOOR TO DROP AN ITEM");
        return;
    }
    if (spawn_campaign_drop(a, (unsigned)item, (member->identified >> slot) & 1, x, y) == UINT_MAX) return;
    campaign_set_item(member, slot, -1, false);
    a->item_selected = false;
    report_campaign_drop(a, (unsigned)item);
}

/* C+20a24. Scripted and manual commands share one endpoint trigger.
   A repeated command or a reversal in the middle of travel is silent. */
static void command_door(App *a, WorldDoor *state, bool open) {
    if (!state) return;
    bool started = !state->moving && state->fraction == (open ? 0 : 1);
    world_door_set_open(state,open);
    if (!started || !a->audio.enabled || !a->game.sound_bases_available || state->area_id != a->level) return;
    for (unsigned i = 0; i < a->map.door_count; ++i) {
        const GdDoor *original = &a->map.doors[i];
        if (state->original_record_id != original->record_offset) continue;
        unsigned dx = (unsigned)abs((int)a->x-(int)original->x);
        unsigned dy = (unsigned)abs((int)a->y-(int)original->y);
        unsigned distance = dx > dy ? dx : dy;
        unsigned cell = original->y*a->map.width+original->x;
        unsigned texture = a->map.materials[0][a->map.cells[cell] & 63], offset, volume;
        if (audio_door_request(texture, distance, &offset, &volume))
            audio_direction(&a->audio,"door",a->game.world_sound_base+offset,volume,distance,
                            lateral(a,original->x+.5,original->y+.5));
        break;
    }
}

static void toggle_door(App *a, WorldDoor *state) {
    if (state) command_door(a,state,!state->target_open);
}

static bool interact_door_at(App *a, int index) {
    if (a->view != EXPLORE || a->help || a->inventory_open) return false;
    if (index < 0) { say(a, "NOTHING WITHIN REACH"); return false; }
    const GdDoor *original = &a->map.doors[index];
    if (original->raw[1]&0x40) { say(a,"MAGICALLY SEALED. USE KNOCK"); return false; }
    if (!door_record_manual(original->raw)) { say(a, "THE DOOR DOES NOT RESPOND"); return false; }
    WorldDoor *state = door_state(a, (unsigned)index);
    if (!state) { say(a, "CANNOT CHANGE DOOR STATE"); return false; }
    if (state->moving) { say(a, "THE DOOR IS MOVING"); return false; }
    if (doorway_occupied(a, (unsigned)index)) { say(a, "STEP CLEAR OF THE DOORWAY"); return false; }
    /* Original mode 1 closes at step 0; every other stationary step opens. */
    bool open = state->fraction < 1;
    const SceneObject *key = open ? scene_missing_key(&a->scene,a->level,original->x,original->y) : NULL;
    if (key) {
        char message[96];
        snprintf(message,sizeof(message),"NEEDS %s",key->id);
        say(a,message);
        return false;
    }
    if (open) state->fraction = 0;
    command_door(a,state, open);
    a->door_open[index] = state->fraction;
    say(a, open ? "OPENING DOOR" : "CLOSING DOOR");
    return true;
}

static bool interact_door(App *a) { return interact_door_at(a, target_door(a)); }

static void step_doors(App *a, double dt) {
    if (!isfinite(dt) || dt <= 0) return;
    if (dt > 0.05) dt = 0.05;
    for (unsigned i = 0; i < a->map.door_count; ++i) {
        WorldDoor *state = door_state(a, i);
        if (!state) continue;
        bool obstructed = doorway_occupied(a, i);
        /* Area 29 plates close immediately behind the party. Defer closure
           until the player's trailing edge clears the native collision tile. */
        if (a->level == 29 && state->moving && !state->target_open && obstructed
            && a->map.doors[i].y == 52 && a->map.doors[i].x >= 57 && a->x >= a->map.doors[i].x+1)
            continue;
        if (state->moving && !state->target_open && obstructed) say(a, "DOORWAY BLOCKED - OPENING");
        world_door_step(state, dt, DOOR_TRAVEL_SECONDS, obstructed);
        /* Refresh the view through a newly opened door even while stationary. */
        if (a->door_open[i]<1 && state->fraction>=1) a->map_generation=0;
        a->door_open[i] = state->fraction;
    }
    if (a->message_time > 0) a->message_time -= dt;
}

static NpcArea *active_npcs(const App *a) {
    return a->npcs.areas && a->campaign.active ? &a->npcs.areas[a->level] : NULL;
}

static bool live_npc_target(const App *a, unsigned index) {
    const NpcArea *area = active_npcs(a);
    return area && index < area->count && campaign_party_alive(&a->campaign)
        && area->actors[index].disposition == NPC_HOSTILE
        && npc_present(&area->actors[index], a->level, a->map.placements[index].type_id, area->entry_hour);
}

static bool mobile_overlap(const App *a,const NpcActor *actor,unsigned type);

/* Movement probes call C+2c800 for both party and monster steps.
   It adds 1000 fixed units to the other actor's radius. */
static bool npc_occupies(const App *a, double x, double y, unsigned ignore, bool movement) {
    const NpcArea *area = active_npcs(a);
    if (!area) return false;
    for (unsigned i = 0; i < area->count; ++i) {
        /* C+0x18121 retains the area 12 barrier actors until the return
           after movie 7. Their radius is 0xffff, even while inert. */
        const GdPlacement *p = &a->map.placements[i];
        if (i != ignore && a->level == 12 && p->type_id == 78 && !p->hidden && p->in_bounds) {
            double radius = (65535u + (movement ? 1000u : 0u))/65536.0;
            if (fabs(x-p->x_fixed/65536.0) <= radius && fabs(y-p->y_fixed/65536.0) <= radius) return true;
        }
        /* C+0x2c800 checks this speaker's radius before the party can pass. */
        if (i != ignore && a->level == 5 && p->type_id == 61 && p->in_bounds && !p->hidden) {
            double radius = (area->actors[i].def.radius + (movement ? 1000u : 0u))/65536.0;
            if (fabs(x-p->x_fixed/65536.0) <= radius && fabs(y-p->y_fixed/65536.0) <= radius) return true;
        }
        /* Ambient navigation must never strand a party at a door. */
        if (movement && ignore<area->count && i!=ignore && !p->hidden && p->in_bounds &&
            village_walker(a->level,a->map.placements[ignore].type_id,&area->actors[ignore]) &&
            village_walker(a->level,p->type_id,&area->actors[i])) {
            const NpcActor *other=&area->actors[i];
            double radius=(other->def.radius+1000u)/65536.0;
            if (fabs(x-other->x_fixed/65536.0)<=radius && fabs(y-other->y_fixed/65536.0)<=radius) return true;
        }
        if (i == ignore || !live_npc_target(a, i)) continue;
        const NpcActor *actor = &area->actors[i];
        double radius = (actor->def.radius + (movement ? 0x3e8u : 0u))/65536.0;
        double dx=x-actor->x_fixed/65536.,dy=y-actor->y_fixed/65536.;
        if (fabs(dx)>radius || fabs(dy)>radius) continue;
        /* In a blocked recess, permit only a step out of an existing
           overlap. Never admit a step into or through a new actor. */
        /* Legacy saves can overlap the guard in the one-cell stair
           recess. Retreat toward the open room, even from its far lip.
           walkable() still checks both jambs on every player step. */
        if (p->type_id==15 && a->level==15 && movement && ignore==UINT32_MAX &&
            y<a->y && fabs(a->x-actor->x_fixed/65536.)<=radius &&
            fabs(a->y-actor->y_fixed/65536.)<=radius) continue;
        if (movement && ignore==UINT32_MAX && mobile_overlap(a,actor,p->type_id)) {
            double ux=x-a->x,uy=y-a->y;
            if ((ux!=0 || uy!=0) && (dx-ux)*ux+(dy-uy)*uy>=0) continue;
        }
        return true;
    }
    return false;
}

static void say_npc(App *a, unsigned type, const char *action) {
    if ((showing_resistance(a) || (a->profile==PROFILE_ENHANCED && a->message_time>0 &&
         !strncmp(a->message,"LEVEL DRAIN",11))) && !strcmp(action,"STRIKES")) return;
    const char *name = foe_name(a,type);
    char message[96];
    snprintf(message, sizeof(message), "%.20s %s", name, action);
    say(a, message);
}

static bool last_brigand(const App *a, unsigned index) {
    if (a->level != BRIGAND_LEVEL || a->map.placements[index].type_id != BRIGAND_TYPE
        || campaign_flag(&a->campaign, BRIGAND_MET)) return false;
    const NpcArea *area = active_npcs(a);
    for (unsigned i = 0; i < area->count; ++i)
        if (i != index && a->map.placements[i].type_id == BRIGAND_TYPE
            && npc_present(&area->actors[i], a->level, BRIGAND_TYPE, area->entry_hour)) return false;
    return true;
}

static bool start_surrender(App *a, SDL_Window *window, unsigned index) {
    if (!dialogue_open(&a->dialogue, &a->game, BRIGAND_DIALOGUE)) {
        say(a, "BRIGAND DIALOGUE UNAVAILABLE. CHECK T AND RES9 OR CD IMAGE");
        return false;
    }
    NpcActor *actor = &active_npcs(a)->actors[index];
    actor->hp = campaign_roll(&a->campaign, 1, 3, 0, 0);
    actor->disposition = NPC_SURRENDERED;
    a->talk.pointer_x = a->talk.pointer_y = -1;
    a->dialogue_speaker = index;
    a->dialogue_level = a->level;
    a->message_time = 0;
    campaign_set_flag(&a->campaign, BRIGAND_MET);
    capture(a, window, false);
    return true;
}

/* CODE.2 C+0x21adc and C+0x2ad18. Zero is a real conversation. */
static int speaker_script(unsigned level, unsigned type) {
    static const struct { unsigned level,type,script; } direct[]={
        /* +21adc dispatches type minus 34. +2ad99 rejects only the broken mirror (58). */
        {1,41,7},{1,57,23},{8,46,12},{9,49,15},{10,38,4},{10,40,6},{10,56,22},
        {10,65,31},{10,69,35},{10,70,36},{20,37,3},{20,47,13},{27,64,30},{30,55,21},
        {20,48,14},{20,67,33},{21,45,11}
    };
    for (unsigned i=0;i<sizeof direct/sizeof *direct;++i)
        if (direct[i].level==level && direct[i].type==type) return (int)direct[i].script;
    if (level==8 && (type==59 || type==60)) return type-34;
    if (level == 1 && type == 42) return 8;
    if (level == 0 && type == 44) return 10;
    if (level == 9 && type == 51) return 17;
    if (level == 3 && type == 53) return 19;
    if (level == 5 && type == 61) return 27;
    if (level == 21 && type == 50) return 16;
    if (level == 6 && type == 52) return 18;
    if ((level == 10 || level == 6) && type == 54) return HOUSE_DIALOGUE;
    if (level == 23 && (type == 34 || type == 39)) return (int)type-34;
    if (level == 24 && type == 82) return 37;
    if (level == 24 && type == 68) return 34;
    if (level == 25 && type == 63) return 29;
    if (level == VISTANI_ROAD_LEVEL && type == VISTANI_ROAD_TYPE) return VISTANI_ROAD_DIALOGUE;
    if (level == VISTANI_TAVERN_LEVEL && type == VISTANI_TAVERN_TYPE) return VISTANI_TAVERN_DIALOGUE;
    return -1;
}

static int available_script(const App *a, unsigned index) {
    const NpcArea *area = active_npcs(a);
    if (!area || index >= a->map.placement_count || !campaign_party_alive(&a->campaign))
        return -1;
    const GdPlacement *npc = &a->map.placements[index];
    if (npc->hidden || npc->kind != GD_PLACEMENT_NPC) return -1;
    if (index >= area->count)
        return a->level==20 && npc->type_id==44 && reunion_actor(a,20,44) ? 10 : -1;
    if (area->actors[index].disposition != NPC_NONCOMBATANT) return -1;
    /* Support the verified house arrival and prevent stale repeat grants. */
    if (reunion_actor(a,a->level,a->map.placements[index].type_id))
        return speaker_script(a->level,a->map.placements[index].type_id);
    if (absent_person(&a->campaign,a->level,a->map.placements[index].type_id)) return -1;
    /* +2ad24/63. The two spirits only answer after the dust. */
    unsigned type=a->map.placements[index].type_id;
    if (a->level==8 && (type==59 || type==60)
        && (campaign_flag(&a->campaign,72) || !campaign_flag(&a->campaign,type-6))) return -1;
    if (a->level == 6 && campaign_flag(&a->campaign, 47)) return -1;
    if (a->level == 6 && !campaign_flag(&a->campaign, HOUSE_TRANSFER_FLAG)) return -1;
    return speaker_script(a->level, a->map.placements[index].type_id);
}

static void format_party_dialogue(App *a) {
    unsigned living = 0;
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) living += a->campaign.party[i].hp > 0;
    bool multiple = living > 1;
    dialogue_party_text(a->dialogue.text, multiple);
    for (unsigned i = 0; i < a->dialogue.choice_count; ++i)
        dialogue_party_text(a->dialogue.choices[i].text, multiple);
}

static bool stage_roster(App *a, RosterPlan *plan, const Campaign *draft, const PartyTransfer *transfer,
                         GdMap *map, double *open, unsigned level, double x, double y, double yaw) {
    ContainerOwners owners;
    if (!campaign_owners(draft,&a->game,&owners)) return false;
    for (unsigned i = 0; i < a->dropped_count; ++i) {
        GdPlacement *p = &a->dropped_items[i].placement;
        if (!p->hidden && !campaign_ground_owner(draft,&a->game,p->type_id,&owners)) return false;
    }
    for (unsigned i = 0; i < transfer->count; ++i)
        if (!campaign_ground_owner(draft,&a->game,transfer->items[i],&owners)) return false;
    plan->removed = transfer->slot;
    if (!a->no_hud && !hud_load(&plan->hud,&a->game,draft,gd_map_palette(&a->game,level))) return false;
    if (!transfer->count) return true;
    /* Borrow read-only level data but isolate both arrays which may grow. */
    App stage = {.map=*map, .game=a->game, .level=level, .door_open=open,
                 .profile=a->profile, .x=x, .y=y, .yaw=yaw, .dropped_count=a->dropped_count};
    stage.classic_travel.discrete = a->classic_travel.discrete;
    stage.map.placements = malloc(map->placement_count*sizeof(GdPlacement));
    if (a->dropped_count) stage.dropped_items = malloc(a->dropped_count*sizeof(DroppedItem));
    if (!stage.map.placements || (a->dropped_count && !stage.dropped_items)) goto failed;
    memcpy(stage.map.placements,map->placements,map->placement_count*sizeof(GdPlacement));
    if (a->dropped_count) memcpy(stage.dropped_items,a->dropped_items,a->dropped_count*sizeof(DroppedItem));
    double dx, dy;
    drop_position(&stage,128,&dx,&dy);
    for (unsigned i = 0; i < transfer->count; ++i)
        if (spawn_campaign_drop(&stage,transfer->items[i],transfer->identified[i],dx,dy) == UINT_MAX)
            goto failed;
    plan->drops = stage.dropped_items;
    plan->count = stage.dropped_count;
    plan->placements = stage.map.placements;
    plan->placement_count = stage.map.placement_count;
    return true;
failed:
    free(stage.map.placements);
    free(stage.dropped_items);
    hud_free(&plan->hud);
    return false;
}

/* The rest exclusion covers sleeping enemies up to 14 tiles away.
   Roster changes instead check the actual encounter and incoming fire. */
static bool party_in_combat(const App *a) {
    if (a->campaign.combat_tick<a->combat_score_until || a->shot.type || a->bolt_count || area_trap_active(&a->trap)) return true;
    const NpcArea *area=active_npcs(a);
    for (unsigned i=0;area && i<area->count;++i) {
        const NpcActor *actor=&area->actors[i];
        if (actor->awake && live_npc_target(a,i) && !actor->turned
            && line_to_entity(a,actor->x_fixed/65536.,actor->y_fixed/65536.,15,false)) return true;
    }
    return false;
}

static bool join_speaker(void *context, Campaign *draft, unsigned id, unsigned reward) {
    App *a = context;
    unsigned speaker = a->dialogue_speaker;
    if (a->dialogue_level != a->level || a->dialogue.party != &a->campaign
        || available_script(a,speaker) != (int)a->dialogue.conversation) return false;
    PartyTransfer transfer;
    unsigned replace = a->replacement_slot ? a->replacement_slot-1 : PARTY_CAPACITY;
    unsigned type=a->map.placements[speaker].type_id;
    if ((type==40 && id==9) || (type==69 && id==1))
        campaign_clear_flag(draft,campaign_decline_flag(id));
    if (a->profile==PROFILE_ENHANCED && replace<PARTY_CAPACITY) {
        const char *reason = party_in_combat(a) ? "Move clear of danger first."
            : campaign_tavern(draft,&a->game,replace,PARTY_TEMPLATES);
        if (reason) {
            say(a,reason);
            return false;
        }
        if (!campaign_join(draft,&a->game,id,PARTY_CAPACITY,&transfer)) return false;
        unsigned last=PARTY_CAPACITY-1;
        if (replace!=last) {
            CampaignMember moved=draft->party[replace];
            draft->party[replace]=draft->party[last];
            draft->party[last]=moved;
            draft->companion[last]=draft->companion[replace];
            draft->companion[replace]=id+1;
            if (draft->next_hand/PARTY_HANDS==replace)
                draft->next_hand=last*PARTY_HANDS+draft->next_hand%PARTY_HANDS;
            transfer.slot=replace;
        }
    } else if (!campaign_join(draft,&a->game,id,replace,&transfer)) return false;
    /* Include any post-join overflow in the single staged ground batch. */
    if (reward && !campaign_grant_item(draft,&a->game,reward)) {
        if (transfer.count > CAMPAIGN_SLOTS) return false;
        transfer.items[transfer.count] = reward;
        transfer.identified[transfer.count++] = false;
    }
    RosterPlan plan = {0};
    if (!stage_roster(a,&plan,draft,&transfer,&a->map,a->door_open,a->level,a->x,a->y,a->yaw)) return false;
    publish_roster(a,&plan,&a->map,false);
    return true;
}

static void open_inventory(App *,SDL_Window *,unsigned);
static void party_answer(App *,SDL_Keycode);
static void open_mischa_greeting(App *);
static void answer_mischa(App *,unsigned);

/* The ten unscripted pedestrians in the supported village data. Fail
   closed on other maps, alternate records or a future scripted actor. */
static int village_voice(const App *a,unsigned index) {
    if (a->profile!=PROFILE_ENHANCED || a->game.game_id!=GD_STRAHD ||
        a->level!=11 || index<22 || index>=22+WH_ACTORS ||
        index>=a->map.placement_count || a->hide_original_entities) return -1;
    const NpcArea *area=active_npcs(a);
    if (!area || index>=area->count) return -1;
    const NpcActor *p=area->actors+index;
    const GdPlacement *r=a->map.placements+index;
    unsigned who=index-22;
    if (p->record_offset!=0x8be3+11*who || p->disposition!=NPC_NONCOMBATANT ||
        r->kind!=GD_PLACEMENT_NPC || r->type_id!=(who<5 ? 74 : 77) ||
        r->hidden || !r->in_bounds || !village_walker(a->level,r->type_id,p) ||
        speaker_script(a->level,r->type_id)>=0) return -1;
    return (int)who;
}

static int household_voice(const App *a,unsigned index) {
    if (a->profile!=PROFILE_ENHANCED || a->game.game_id!=GD_STRAHD ||
        a->level!=10 || index<7 || index-7>=SDL_arraysize(households) ||
        index>=a->map.placement_count || a->hide_original_entities) return -1;
    const NpcArea *area=active_npcs(a);
    if (!area || index>=area->count) return -1;
    const NpcActor *p=area->actors+index;
    const GdPlacement *r=a->map.placements+index;
    unsigned who=index-7;
    if (p->record_offset!=0x89cc+11*who || p->disposition!=NPC_NONCOMBATANT ||
        r->kind!=GD_PLACEMENT_NPC || r->type_id!=households[who].type ||
        r->hidden || !r->in_bounds || absent_person(&a->campaign,a->level,r->type_id) ||
        speaker_script(a->level,r->type_id)>=0) return -1;
    return (int)who;
}

static float valley_rain(const App *);
static unsigned effect(const App *,unsigned);
static bool village_reply(const App *a) {
    return (a->dialogue.stage==DIALOGUE_REPLY || a->dialogue.stage==DIALOGUE_MENU) && !a->dialogue.words &&
           a->dialogue.text_id==UINT32_MAX;
}

static bool greet_villager(App *a,SDL_Window *window,unsigned index) {
    int who=village_voice(a,index), home=household_voice(a,index);
    if ((who<0 && home<0) || !a->campaign.active || !campaign_party_alive(&a->campaign) ||
        a->dialogue.stage!=DIALOGUE_CLOSED || a->pending_spell || a->pending_cinematic ||
        a->campaign.cursor_item || a->eye.active || a->observing || a->inventory_open ||
        a->defeated || a->haunting_pending || a->scene_enabled || party_in_combat(a)) return false;
    const GdPlacement *r=a->map.placements+index;
    double x=r->x_fixed/65536.,y=r->y_fixed/65536.;
    if (!line_to_entity(a,x,y,INTERACT_REACH,false)) return false;
    VillageChat *chat=&a->village_chat;
    if (SDL_GetTicks()<chat->next) return true;
    a->talk.pointer_x=a->talk.pointer_y=-1;
    Dialogue *d=&a->dialogue;
    *d=(Dialogue){.stage=DIALOGUE_REPLY,.text_id=UINT32_MAX};
    const char *speech;
    if (home>=0) {
        speech=households[home].opening;
        d->stage=DIALOGUE_MENU;
        d->choice_count=2;
        snprintf(d->choices[0].text,sizeof d->choices[0].text,"%s",households[home].question);
        snprintf(d->choices[1].text,sizeof d->choices[1].text,"I'll leave you in peace.");
    } else {
        if (!chat->sequence) chat->sequence=(uint32_t)SDL_GetTicksNS();
        bool rain=valley_rain(a)>.1f;
        bool fog=!rain && effect(a,FX_FOG) && a->map.sky_type!=255;
        unsigned id=village_line(chat,(unsigned)who,a->campaign.hour,rain,fog,hypot(x-70.5,y-71.5)<=8);
        speech=village_lines[who][id].speech;
    }
    snprintf(d->text,sizeof d->text,"\"%s\"",speech);
    a->dialogue_speaker=index;
    a->dialogue_level=a->level;
    a->message_time=0;
    capture(a,window,false);
    return true;
}

static bool start_conversation(App *a, SDL_Window *window, unsigned index) {
    int conversation = available_script(a, index);
    if (conversation < 0) return greet_villager(a,window,index);
    unsigned type=a->map.placements[index].type_id;
    bool returning = reunion_actor(a,a->level,type);
    if (returning && type!=44) {
        open_inventory(a,window,0);
        party_answer(a,SDLK_D);
        if (a->meeting==PARTY_LIST) party_answer(a,SDLK_A+person_template(type));
        return true;
    }
    if (!dialogue_open_for_party(&a->dialogue, &a->game, conversation, &a->campaign)) {
        say(a, "DIALOGUE UNAVAILABLE. CHECK T AND RES9 OR CD IMAGE");
        return true;
    }
    a->talk.pointer_x = a->talk.pointer_y = -1;
    a->dialogue_speaker = index;
    a->dialogue_level = a->level;
    a->joining_reply = (Dialogue){0};
    a->confirm_replace = a->replacement_slot = a->replacement_choice = 0;
    if (returning) open_mischa_greeting(a);
    a->dialogue.renew_cleric_offer = !returning && conversation == 10 && a->profile == PROFILE_ENHANCED
        && campaign_flag(&a->campaign,65) && campaign_recruit_available(&a->campaign,2);
    a->dialogue.join = join_speaker;
    a->dialogue.place_items = place_dialogue_items;
    a->dialogue.context = a;
    a->message_time = 0;
    format_party_dialogue(a);
    classic_leave_relative(a, window);
    capture(a, window, false);
    return true;
}

#include "chapel_step.h"

static bool pursuit_stride(App *a, NpcActor *actor, unsigned index, unsigned direction);
static bool damage_npc(App *a, SDL_Window *window, unsigned index, int damage);
static bool return_energy(App *a,unsigned index,int rolled);
#include "relic_step.h"

static void finish_reply(App *a) {
    if (a->dialogue.stage != DIALOGUE_REPLY || a->dialogue_level != a->level) return;
    unsigned id = a->dialogue.text_id;
    if (!a->dialogue.words && (a->tome_page || (id>=864 && id<=878))) {
        free(a->tome_page);
        a->tome_page=NULL;
        a->dialogue=(Dialogue){0};
        if (id==878) party_remark(a,107);
        /* +25798 tests bits 0,1,2,2 and looks for actor 57. On failure
           +258c5 queues 25 behind the page. */
        if (id==867 && !campaign_flag(&a->campaign,44) && campaign_flag(&a->campaign,0)
            && campaign_flag(&a->campaign,1) && campaign_flag(&a->campaign,2)) party_remark(a,25);
        return;
    }
    if (!a->dialogue.words && ((id >= 658 && id <= 667) || id == 700 || id == 701)) {
        if (id == 665) {
            a->mist.stage = MIST_NIGHT;
            a->mist.elapsed = 0;
            return;
        }
        a->dialogue = (Dialogue){0};
        if (id == 666) opening_reply(a,667);
        return;
    }
    /* A party observation can also follow a document on the starting
       map, before an NPC area exists. No actor owns its completion. */
    if (!a->dialogue.words && a->dialogue.party_portrait && a->dialogue_speaker==UINT32_MAX
        && (!a->dialogue.effect_count || (a->dialogue.effect_count==1 && a->dialogue.effects[0].kind==DIALOGUE_SET_FLAG))) {
        if (a->dialogue.effect_count) campaign_set_flag(&a->campaign,a->dialogue.effects[0].argument);
        a->dialogue=(Dialogue){0};
        a->message_time=0;
        if (id==736) {
            /* +1dadf, once, immediately after the amulet observation. */
            static const unsigned relics[]={116,92,118,139,119};
            bool complete=true;
            for (unsigned j=0;j<SDL_arraysize(relics);++j)
                complete &= campaign_carries_item(&a->campaign,&a->game,relics[j]);
            if (opening_reply(a,complete ? 737 : 738)) a->dialogue.party_portrait=true;
        }
        return;
    }
    if (a->joining_reply.stage == DIALOGUE_REPLY) {
        a->dialogue = a->joining_reply;
        a->joining_reply = (Dialogue){0};
        return;
    }
    NpcArea *area = active_npcs(a);
    if (!area) return;
    if (a->dialogue_speaker < area->count) {
        NpcActor *speaker = &area->actors[a->dialogue_speaker];
        if (speaker->disposition == NPC_SURRENDERED) speaker->disposition = NPC_HOSTILE;
        else if (!a->dialogue.party || speaker->disposition != NPC_NONCOMBATANT) return;
    }
    if (a->level == 29 && a->dialogue.conversation == 28) relic_reveal(a,area);
    bool house = a->level == 10 && a->dialogue.conversation == HOUSE_DIALOGUE
        && !campaign_flag(&a->campaign, HOUSE_TRANSFER_FLAG);
    for (unsigned i = 0; i < a->dialogue.effect_count; ++i) {
        DialogueEffect effect = a->dialogue.effects[i];
        if (effect.kind != DIALOGUE_RETIRE_NPCS) {
            if (effect.kind == DIALOGUE_SET_FLAG && effect.argument != DIALOGUE_TRANSIENT_FLAG)
                campaign_set_flag(&a->campaign, effect.argument);
            else campaign_clear_flag(&a->campaign, effect.argument);
        } else {
            /* The original special retire operand removes surviving brigands without reducing HP. */
            unsigned type = effect.argument == UINT16_MAX ? BRIGAND_TYPE : effect.argument;
            for (unsigned index = 0; index < area->count; ++index) {
                NpcActor *actor = &area->actors[index];
                if (a->map.placements[index].type_id != type) continue;
                if (actor->disposition == NPC_NONCOMBATANT && effect.argument != UINT16_MAX) {
                    a->map.placements[index].hidden = true;
                    continue;
                }
                if (actor->hp <= 0) continue;
                if (effect.argument != UINT16_MAX) actor->hp = 0;
                actor->disposition = NPC_RELEASED;
                a->map.placements[index].hidden = true;
            }
        }
    }
    if (a->dialogue.conversation == 31) open_paladin_chamber(a,a->level,&a->map);
    if (a->dialogue.recruit && a->campaign.waiting_mask) refresh_reunions(a);
    if (a->dialogue.conversation == 9 && a->dialogue.party == &a->campaign
        && (a->level == 8 || a->level == 10)) chapel_finish(a);
    bool irmgarde=a->dialogue.words && a->dialogue.conversation==37;
    bool reminder = a->dialogue.conversation == 18 && !campaign_flag(&a->campaign,47);
    a->pending_cinematic = a->dialogue.cinematic;
    a->message_time = 0;
    if (a->dialogue.party) {
        /* Do not announce a pre-existing cursor item as a new reward.
           The script may instead have filled a pack or dropped the gift. */
        const Dialogue *d=&a->dialogue;
        bool ground=d->drop_count==1;
        unsigned gift=ground ? d->drops[0]+1 : d->received;
        if (a->profile==PROFILE_ENHANCED && gift &&
            (ground || d->received_in_pack || gift==a->campaign.cursor_item)) {
            char name[41], notice[96];
            inventory_title(&a->game,gift-1,false,name);
            const char *where=ground ? "ON THE GROUND. PRESS F TO PICK UP" :
                d->received_in_pack ? "ADDED TO PACK" : "ON CURSOR. PRESS I TO PLACE";
            snprintf(notice,sizeof notice,"%s %s",name,where);
            say(a,notice);
        } else if (a->campaign.cursor_item) say(a,"ITEM ON CURSOR. OPEN INVENTORY TO PLACE IT");
    }
    a->dialogue = (Dialogue){0};
    /* +167bd looks for the recruited Irmgarde at script 37 exit. */
    if (irmgarde)
        for (unsigned i=0;i<campaign_size(&a->campaign);++i)
            if (a->campaign.companion[i]==6) party_remark(a,105);
    /* C+0x16722 requests event 22 on every early exit, without a seen bit. */
    if (reminder && offer_party_notice(a,702,0)) {
        /* Original speaker selection consumes one random draw. */
        campaign_roll(&a->campaign,1,2,0,0);
    }
    /* C+0x166ca transfers only on the first rising edge at dialogue exit. */
    if (house && campaign_flag(&a->campaign, HOUSE_TRANSFER_FLAG)) {
        const AreaArrival arrival = {6, 0x3c8000, 0x48000, 180};
        if (!load_area(a, arrival.level, &arrival)) {
            campaign_clear_flag(&a->campaign, HOUSE_TRANSFER_FLAG);
            say(a, "CANNOT ENTER AREA. CHECK GAME DATA AND SPEAK AGAIN");
        }
    }
}

static void finish_dialogue(App *a) {
    if (village_reply(a)) {
        a->dialogue=(Dialogue){0};
        a->village_chat.next=SDL_GetTicks()+850;
        return;
    }
    finish_reply(a);
    haunting_notice(a);
}

static void choose_dialogue(App *a, unsigned choice) {
    if (choice >= a->dialogue.choice_count) return;
    if (village_reply(a)) {
        int home=household_voice(a,a->dialogue_speaker);
        if (choice || home<0) { finish_dialogue(a); return; }
        a->dialogue=(Dialogue){.stage=DIALOGUE_REPLY,.text_id=UINT32_MAX};
        snprintf(a->dialogue.text,sizeof a->dialogue.text,"\"%s\"",households[home].answer);
        return;
    }
    if (a->dialogue.tavern_greeting) {
        answer_mischa(a,choice);
        return;
    }
    if (a->replacement_slot) a->message_time = 0;
    if (!dialogue_choose(&a->dialogue, &a->game, choice)) {
        if (a->replacement_slot && a->message_time > 0) return; /* Reason from join_speaker. */
        if (a->dialogue.recruitment_blocked && campaign_size(&a->campaign) == PARTY_CAPACITY
            && !a->replacement_slot) {
            if (a->profile == PROFILE_ENHANCED && a->campaign.cursor_item) {
                say(a,"Put the held item away before replacing a companion.");
                return;
            }
            a->replacement_choice = choice+1;
            return;
        }
        say(a, a->dialogue.recruitment_blocked ? "CANNOT CHANGE PARTY. CHECK SPACE AND MEMBERS."
               : "Cannot complete action. Check items and pack space.");
        return;
    }
    if (a->dialogue.conversation == 16 && a->dialogue.cinematic == 7) {
        /* Topic 428 hands control directly to the movie without speech. */
        finish_dialogue(a);
        return;
    }
    if (a->dialogue.party) {
        a->message_time = 0;
        format_party_dialogue(a);
    }
}

static void replace_companion(App *a, unsigned slot) {
    unsigned choice = a->replacement_choice;
    if (!choice || slot >= PARTY_CAPACITY || !a->campaign.companion[slot]) return;
    /* C+14adc requests C+1c77c before the incoming response. Reserve the
       external text before any change. Never show a failed dismissal. */
    unsigned id = a->campaign.companion[slot]-1;
    if (!campaign_supported_companion(id)) return;
    if (a->profile==PROFILE_ENHANCED && a->confirm_replace!=slot+1) {
        a->confirm_replace=slot+1;
        return;
    }
    a->confirm_replace=0;
    static const unsigned farewell[]={385,561,369,395,310,408,418,572,527,328};
    Dialogue notice = {.stage = DIALOGUE_REPLY, .text_id = farewell[id]};
    bool speaks = a->campaign.party[slot].hp > 0;
    a->replacement_choice = 0;
    if (speaks && !gd_text(&a->game,notice.text_id,notice.text,sizeof(notice.text))) {
        say(a,"CANNOT CHANGE PARTY. CHECK DIALOGUE DATA.");
        return;
    }
    a->replacement_slot = slot+1;
    choose_dialogue(a,choice-1);
    a->replacement_slot = 0;
    if (speaks && a->dialogue.stage == DIALOGUE_REPLY && a->dialogue.recruit) {
        dialogue_party_text(notice.text,true);
        a->joining_reply = a->dialogue;
        a->dialogue = notice;
    }
}

static void dialogue_sound(App *a);

static void leave_conversation(App *a) {
    if (a->dialogue.tavern_greeting) {
        a->dialogue=(Dialogue){0};
        a->message_time=0;
        return;
    }
    if (dialogue_leave(&a->dialogue, &a->game)) {
        /* Script 17 commits its last spoken line and closes in the same
           input event. Preserve that cue across the score restoration. */
        unsigned voice = a->dialogue.voice_count ? a->dialogue.voices[0]+1 : 0;
        finish_dialogue(a);
        if (voice && a->dialogue.stage == DIALOGUE_CLOSED) {
            dialogue_sound(a);
            audio_speech(&a->audio,&a->game,voice-1);
        }
    }
    else say(a, "Cannot leave. Check dialogue data.");
}

/* E0F8 uses the sampled cell for its occupancy test but writes the
   transposed position. Keep the two checks separate on rectangular maps. */
static bool renewal_occupied(const App *a, int x, int y, bool destination) {
    const NpcArea *area=active_npcs(a);
    for (unsigned j=0;j<area->count;++j) {
        const GdPlacement *p=a->map.placements+j;
        const NpcActor *n=area->actors+j;
        /* Reserve dormant actors' space too at the actual destination,
           so a later change of entry hour cannot stack two lives. */
        if (!p->in_bounds || (p->hidden && !(destination && n->hp>0))) continue;
        if ((int)(n->x_fixed>>16)==x && (int)(n->y_fixed>>16)==y) return true;
    }
    return false;
}

static bool renew_npc(App *a, unsigned index, uint16_t seed) {
    GdPlacement *p=a->map.placements+index;
    NpcActor *n=active_npcs(a)->actors+index;
    int w=a->map.width,h=a->map.height;
    if (w<3 || h<3 || !n->def.supported || n->disposition!=NPC_HOSTILE ||
        n->pacified || p->hidden || !n->def.hit_dice) return false;
    for (unsigned k=0;k<3;++k) {
        if (a->map.rest_types[k]!=(int)p->type_id) continue;
        a->campaign.random=seed;
        for (unsigned attempt=0;attempt<3;++attempt) {
            int u=campaign_roll(&a->campaign,1,w-2,0,0);
            int v=campaign_roll(&a->campaign,1,h-2,0,0);
            if ((a->map.cells[v*w+u]&127) || abs(u-(int)a->x)<15 ||
                abs(v-(int)a->y)<15 || renewal_occupied(a,u,v,false)) continue;
            int x=v,y=u;
            if (x>=w || y>=h || (a->map.cells[y*w+x]&127) ||
                !map_walkable(&a->map,a->door_open,x+.5,y+.5,false) ||
                (fabs(a->x-x-.5)<1 && fabs(a->y-y-.5)<1) ||
                renewal_occupied(a,x,y,true) || npc_occupies(a,x+.5,y+.5,index,true)) continue;
            /* No initial-entry d8 roll, no extra placement or new loot. */
            NpcActor next=npc_actor_for_placement(&a->game,p,index);
            next.x_fixed=((uint32_t)x<<16)+32768;
            next.y_fixed=((uint32_t)y<<16)+32768;
            next.hp=campaign_roll(&a->campaign,next.def.hit_dice,6,0,0);
            *n=next;
            p->x_fixed=next.x_fixed;
            p->y_fixed=next.y_fixed;
            npc_project_pose(n,p);
            if (index<HUNT_ACTORS) a->hunt.tracks[index]=(HuntTrack){0};
            if (a->strike.target==index) a->strike=(Strike){0};
            if (a->spell_fx.target==index && campaign_aimed_spell(a->spell_fx.spell))
                a->spell_fx.target=UINT32_MAX;
            for (unsigned j=0;j<a->storm_count;++j)
                if (a->storm_hits[j]==index) a->storm_hits[j]=UINT32_MAX;
            return true;
        }
    }
    return false;
}

/* CODE.2 +e290. Physical projectile wounds use mode one. The event is
   optional and only receives the result of an actual protection branch. */
static bool resolve_wound(App *a, SDL_Window *window, unsigned index, int damage,
                          bool projectile, CombatEvent *event, bool party_credit) {
    unsigned delay=projectile ? 1 : 2;
    NpcActor *actor = &a->npcs.areas[a->level].actors[index];
    unsigned type = a->map.placements[index].type_id;
    if (actor->hp<=0) return false;
    if (type==15) {
        /* C+e2c5 skips HP loss, but an impact interrupts the wail. */
        actor->phase=NPC_HIT;
        actor->wait=delay;
        if (event) event->protected_target=true;
        /* C+e306 skips the wound but still reaches +e553. */
        npc_sound(a,15,0x41);
        say(a,"THE BANSHEE CANNOT BE WOUNDED");
        return false;
    }
    actor->held=false; /* C+e2a5 overwrites the shared hold counter. */
    /* C+e2ca. Ordinary damage cannot finish type 8. A positive remainder
       below ten is retained, only a lethal blow resets HP to ten. */
    if (a->level == 29 && type == 8) {
        if (!live_npc_target(a,index)) return false;
        if (actor->phase == NPC_RELOCATING || actor->hp<=10 || damage>=actor->hp) {
            if (event) event->protected_target=true;
            if (actor->phase==NPC_RELOCATING) { actor->wait=delay; return true; }
            damage=actor->hp<=10 ? 0 : actor->hp-10;
        }
    }
    actor->awake = true;
    if (actor->def.hit_frames) actor->phase = NPC_HIT;
    actor->wait = delay;
    if (damage >= actor->hp && last_brigand(a, index)) {
        if (!start_surrender(a, window, index)) actor->hp = 1;
        return false;
    }
    actor->hp = damage >= actor->hp ? 0 : actor->hp - damage;
    creature_sound(a,type,actor->hp ? 0x41 : 0x43,&a->map.placements[index]);
    if (!actor->hp) {
        actor->turned=false;
        /* C+0xe3b5. Only the Ghoul Lord's death arms the later exchange. */
        if (a->level == 15 && type == 18) campaign_set_flag(&a->campaign,32);
        /* +e448. The Albino, not an ordinary werewolf, enables the rite. */
        if (type==NPC_ALBINO) campaign_set_flag(&a->campaign,67);
        /* Saved combat ticks approximate the DOS interrupt counter.
           At wrap use a deterministic nonzero BIOS-clock substitute. */
        uint16_t seed=(uint16_t)a->campaign.combat_tick;
        bool renewed=renew_npc(a,index,seed ? seed : 1);
        a->map.placements[index].hidden=!renewed;
        if (event) event->renewed=renewed;
        if (type==NPC_LIVING_WALL && a->level==7 && a->game.game_id==GD_STRAHD &&
            open_wall_panel(&a->map,&a->map.placements[index],actor))
            a->map_generation=0;
        if (party_credit) {
            unsigned levels = award_experience(a, type);
            say_npc(a, type, levels ? "DEFEATED. PARTY ADVANCED" : "DEFEATED");
        }
        /* The struck life ended even if the same slot is live again.
           Stop secondary hits, pursuit and reflected attack continuation. */
        return false;
    }
    return true;
}

static bool wound_npc(App *a, SDL_Window *window, unsigned index, int damage,
                      bool projectile, CombatEvent *event) {
    return resolve_wound(a,window,index,damage,projectile,event,true);
}

static bool damage_npc(App *a, SDL_Window *window, unsigned index, int damage) {
    return wound_npc(a,window,index,damage,false,NULL);
}

static bool return_energy(App *a,unsigned index,int rolled) {
    NpcActor *actor=&a->npcs.areas[a->level].actors[index];
    unsigned type=a->map.placements[index].type_id;
    int before=actor->hp;
    bool live=damage_npc(a,NULL,index,rolled);
    CombatEvent *e=record_event(a,LOG_MAGIC,"Positive energy strikes %.20s",foe_name(a,type));
    if (e) { e->target_id=type+1; e->area=a->level; }
    log_impact(e,before,live ? actor->hp : 0,rolled);
    return live;
}

static void hunt_hit(App *a,unsigned i,double x,double y);

static void attack_npc(App *a, SDL_Window *window, unsigned index, int hand) {
    if (a->dialogue.stage != DIALOGUE_CLOSED || !live_npc_target(a, index)) return;
    unsigned type = a->map.placements[index].type_id;
    NpcActor *target=active_npcs(a)->actors+index;
    CampaignAttack attack=campaign_attack_against(&a->campaign,&a->game,type,hand,
                                                   a->map.sky_type==255,target->held,target->slowed);
    resolve_harm(&attack,target->hp);
    show_swing(a,index,attack);
    int before=target->hp;
    CombatEvent *e=log_swing(a,&attack,type);
    if (!attack.damage || wound_npc(a,window,index,attack.damage,false,e)) {
        report_attack(a, attack);
        if (attack.status==ATTACK_HIT) hunt_hit(a,index,a->x,a->y);
    }
    log_impact(e,before,target->hp,attack.damage);
}

#include "projectiles.h"

static void attack_live(App *a, SDL_Window *window, int hand) {
    if (launch_item(a,hand)) return;
    NpcArea *area = active_npcs(a);
    if (!area) return;
    if (a->captured) {
        SceneHit target = crosshair_target(a).sprite;
        if (target.kind == SCENE_HIT_ORIGINAL) attack_npc(a, window, target.index, hand);
        return;
    }
    unsigned nearest = area->count;
    double distance = 1.65;
    for (unsigned i = 0; i < area->count; ++i) {
        if (!live_npc_target(a, i)) continue;
        double x = area->actors[i].x_fixed/65536.0, y = area->actors[i].y_fixed/65536.0;
        if (!line_to_entity(a, x, y, distance, true)) continue;
        distance = hypot(x-a->x, y-a->y);
        nearest = i;
    }
    if (nearest < area->count) attack_npc(a, window, nearest, hand);
}

static bool move_npc_to(App *a, NpcActor *actor, unsigned index, unsigned direction, double x, double y) {
    /* C+2d79d probes the door before C+2d95a checks crowding. */
    if (!map_walkable(&a->map,a->door_open,x,y,false)) {
        if (!(actor->def.movement_flags & 0x40)) return false;
        for (unsigned corner = 0; corner < 4; ++corner) {
            int tx = (int)floor(x + (corner & 1 ? PLAYER_RADIUS : -PLAYER_RADIUS));
            int ty = (int)floor(y + (corner & 2 ? PLAYER_RADIUS : -PLAYER_RADIUS));
            int door = active_door(a, tx, ty);
            if (door < 0 || !door_record_manual(a->map.doors[door].raw)
                || scene_missing_key(&a->scene, a->level, (unsigned)tx, (unsigned)ty)) continue;
            WorldDoor *state = door_state(a, (unsigned)door);
            if (state) command_door(a,state, true);
        }
        return false;
    }
    if (fabs(x-a->x) <= DOOR_PLAYER_CLEARANCE && fabs(y-a->y) <= DOOR_PLAYER_CLEARANCE) return false;
    if (npc_occupies(a, x, y, index, true)) return false;
    actor->x_fixed = (uint32_t)llround(x*65536);
    actor->y_fixed = (uint32_t)llround(y*65536);
    actor->heading = direction;
    actor->gait = (actor->gait + 1) % actor->def.walk_frames;
    return true;
}

/* C+2df2c projects both ordinary strides and the area 29 missile.
   SINTAB uses sign-magnitude coefficients. Truncate before adding. */
static void encounter_vector(unsigned heading, unsigned distance, bool grid, int *dx, int *dy) {
    static const int horizontal[8] = {0,1,1,1,0,-1,-1,-1};
    if (distance >= 0xb000) distance = 0xafff;
    int component = grid ? 65536 : (int)((distance * (heading & 1 ? 0xb504u : 0xffffu)) >> 16);
    *dx=horizontal[heading & 7]*component;
    *dy=horizontal[(heading+2)&7]*component;
}

static bool cell_in_aperture(const App *,unsigned,unsigned,unsigned,double);

/* CODE.2+1b4f8..1b6e6. A visible cell within four tiles starts a
   one-shot route. Once awake it advances even when the party looks away.
   Use the original aperture and a clear ray for the DOS cell visibility bit. */
static void step_wildlife(App *a, NpcActor *actor, unsigned index) {
    const GdPlacement *p=&a->map.placements[index];
    if (!p->in_bounds || actor->wildlife_tick==UINT8_MAX || actor->def.initial_flags!=4) return;
    if (!actor->wildlife_tick) {
        int x=actor->x_fixed>>16, y=actor->y_fixed>>16;
        if (abs(x-(int)a->x)>4 || abs(y-(int)a->y)>4) return;
        /* +1b50e tests the cell, even when only its edge is exposed. */
        if (!cell_in_aperture(a,x,y,256,128./175)) return;
        actor->wildlife_tick=1;
        if (p->type_id==75 || p->type_id==76)
            audio_event(&a->audio,"wildlife",p->type_id==75 ? 46 : 48,255,0,1);
        return;
    }
    /* No AI turn, retries or door opening. The DOS grid vector ignores
       magnitude, including the zero-distance smooth pose of type 81. */
    int dx,dy;
    encounter_vector(actor->heading,p->type_id==81 ? 0 : 0x5000,a->classic_travel.discrete,&dx,&dy);
    double x=(actor->x_fixed+(double)dx)/65536, y=(actor->y_fixed+(double)dy)/65536;
    if (!map_walkable(&a->map,a->door_open,x,y,false) ||
        (fabs(x-a->x)<=DOOR_PLAYER_CLEARANCE && fabs(y-a->y)<=DOOR_PLAYER_CLEARANCE) ||
        npc_occupies(a,x,y,index,true)) {
        actor->wildlife_tick=UINT8_MAX;
        return;
    }
    actor->x_fixed=(uint32_t)llround(x*65536);
    actor->y_fixed=(uint32_t)llround(y*65536);
    if (++actor->wildlife_tick>wildlife_lifetime(p->type_id)) actor->wildlife_tick=UINT8_MAX;
}

static bool pursuit_stride(App *a, NpcActor *actor, unsigned index, unsigned direction) {
    /* C+1bc5b skips translation on odd grid poses. */
    int dx=0,dy=0;
    if (!a->classic_travel.discrete || !(actor->gait & 1))
        encounter_vector(direction,actor->def.step[actor->gait],a->classic_travel.discrete,&dx,&dy);
    return move_npc_to(a,actor,index,direction,(actor->x_fixed+(double)dx)/65536,
                       (actor->y_fixed+(double)dy)/65536);
}

/* CODE.2 +1bbd8, +1b803. Use the same two 15-bit draws for a new
   direction and 0..24 further strides, isolated from combat RNG. */
static void step_villager(App *a, NpcActor *actor, unsigned index) {
    if (actor->wait) { --actor->wait; return; }
    actor->wait=actor->def.delay;
    uint32_t seed=actor->record_offset*2654435761u+(uint32_t)a->campaign.combat_tick;
    seed^=actor->x_fixed+actor->y_fixed*17u;
    for (unsigned attempt=0;attempt<4;++attempt) {
        if (attempt || !actor->wildlife_tick) {
            seed=seed*0x41c64e6du+12345u;
            actor->heading=(seed>>28)&7;
            seed=seed*0x41c64e6du+12345u;
            actor->wildlife_tick=(uint8_t)((((seed>>16)&32767)*25)>>15);
        } else --actor->wildlife_tick;
        if (pursuit_stride(a,actor,index,actor->heading)) break;
    }
}

/* C+1b785 gates initiation on the visible cell. C+d568 does not
   recheck facing after the windup. A hit can still replace the pose. */
static bool banshee_visible(const App *,const NpcActor *);
static void banshee_step(App *a,NpcActor *actor) {
    if (actor->phase==NPC_WINDUP) {
        actor->phase=NPC_COMMITTED;
        actor->wait=actor->def.delay;
        combat_score(a,0);
        unsigned fallen=0;
        for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
            CampaignMember *pc=a->campaign.party+i;
            if (pc->hp<=0) continue;
            unsigned roll=campaign_roll(&a->campaign,1,20,0,0);
            SaveChoice choice;
            unsigned threshold=campaign_save_choice(&a->game,pc,SAVE_STATUS,&choice);
            log_save(a,pc,"the wail",roll,threshold,SAVE_STATUS,choice);
            if (roll>=threshold || (a->developer && a->god)) continue;
            int before=pc->hp;
            int amount=pc->hp+(int)pc->divine.aid_hp+(int)pc->drain_hp;
            campaign_hurt_member(pc,amount);
            log_changes(a,i,before,0,"the wail");
            portrait_impact(a,i,amount);
            if (terminal_hit(a)) return; /* +d587 never reaches the scream. */
            ++fallen;
        }
        npc_sound(a,15,0x3f);
        if (a->profile==PROFILE_ENHANCED) a->enemy_fx=(SpellFx){0,0,0,.76,false};
        say(a,fallen ? "THE WAIL CLAIMS A COMPANION" : "THE PARTY RESISTS THE WAIL");
        return;
    }
    actor->phase=NPC_IDLE;
    /* C+1bec5 reloads the definition delay even on an invisible tick. */
    actor->wait=actor->def.delay;
    if (!banshee_visible(a,actor)) return;
    if (campaign_roll(&a->campaign,1,1000,0,0)-1>=975) {
        actor->phase=NPC_WINDUP;
        say(a,"THE BANSHEE BEGINS TO WAIL");
    } else actor->gait=(actor->gait+1)%actor->def.walk_frames;
}

/* Both arrival and restoration can co-locate the party and a resident.
   Ordinary steps cannot create this state: move_npc_to rejects the
   player clearance and player_position_clear rejects the actor radius.
   Leave scripted, stationary and oversized actors alone. */
static bool mobile_overlap(const App *a,const NpcActor *actor,unsigned type) {
    if (type==15 || type==NPC_PYRE || type==NPC_LIVING_WALL || (type==8 && a->level==29)
        || actor->def.directions!=8 || !actor->def.supported || !actor->hp ||
        actor->disposition!=NPC_HOSTILE || !(actor->def.step[0]|actor->def.step[1]|
        actor->def.step[2]|actor->def.step[3])) return false;
    double radius=(actor->def.radius+1000u)/65536.;
    return radius<=DOOR_PLAYER_CLEARANCE &&
        fabs(a->x-actor->x_fixed/65536.)<=radius && fabs(a->y-actor->y_fixed/65536.)<=radius;
}

/* Cardinal translations only. The swept footprint is exactly a rectangle.
   Even a concealed passage is solid here. Never command a door. */
static bool separation_path(const App *a,unsigned index,double x,double y,double nx,double ny) {
    if ((nx!=x && ny!=y) || fabs(nx-x)+fabs(ny-y)>1 ||
        !map_walkable(&a->map,a->door_open,x,y,false) ||
        !map_walkable(&a->map,a->door_open,nx,ny,false)) return false;
    int x0=floor(fmin(x,nx)-PLAYER_RADIUS), x1=floor(fmax(x,nx)+PLAYER_RADIUS);
    int y0=floor(fmin(y,ny)-PLAYER_RADIUS), y1=floor(fmax(y,ny)+PLAYER_RADIUS);
    for (int j=y0;j<=y1;j++) for (int i=x0;i<=x1;i++) {
        if (!(a->map.cells[j*a->map.width+i]&63)) continue;
        int door=gd_door_index(&a->map,i,j);
        if (door<0 || !a->door_open || a->door_open[door]<1) return false;
    }
    const NpcArea *area=active_npcs(a);
    for (unsigned i=0;i<area->count;i++) {
        if (i==index || !live_npc_target(a,i)) continue;
        const NpcActor *other=&area->actors[i];
        double u=other->x_fixed/65536., v=other->y_fixed/65536.;
        double r=(other->def.radius+1000u)/65536.;
        if (u>=fmin(x,nx)-r && u<=fmax(x,nx)+r &&
            v>=fmin(y,ny)-r && v<=fmax(y,ny)+r) return false;
    }
    return !npc_occupies(a,nx,ny,index,true);
}

static bool separate_entry_actor(App *a, NpcActor *actor, unsigned index) {
    if (!mobile_overlap(a,actor,a->map.placements[index].type_id)) return true;
    double x=actor->x_fixed/65536., y=actor->y_fixed/65536.;
    double best=INFINITY, bx=x, by=y;
    for (int i=0;i<4;i++) {
        double offset=(i&1) ? .875 : -.875;
        double nx=i<2 ? round((a->x+offset)*65536)/65536 : x;
        double ny=i<2 ? y : round((a->y+offset)*65536)/65536;
        double distance=fabs(nx-x)+fabs(ny-y);
        if (distance>=best || !separation_path(a,index,x,y,nx,ny)) continue;
        best=distance; bx=nx; by=ny;
    }
    if (!isfinite(best)) return false;
    actor->x_fixed=(uint32_t)llround(bx*65536);
    actor->y_fixed=(uint32_t)llround(by*65536);
    return true;
}

#include "hunt.h"

static void step_npc(App *a, NpcActor *actor, unsigned index) {
    if (!separate_entry_actor(a,actor,index)) return;
    if (actor->wait) { --actor->wait; return; }
    actor->held=false;
    unsigned type = a->map.placements[index].type_id;
    double x = actor->x_fixed/65536.0, y = actor->y_fixed/65536.0;
    int dx = (int)a->x - (int)x, dy = (int)a->y - (int)y;
    if (a->level == 29 && type == 8) {
        relic_step(a,actor,index,dx,dy);
        return;
    }
    /* C+1be19 loads the strike delay. A separate update at C+1be4a
       clears the pose and starts seven full waits, even on a miss. */
    if (actor->phase == NPC_COMMITTED) {
        actor->phase = NPC_IDLE;
        actor->wait = npc_delay(actor,NPC_RECOVERY_TICKS);
        return;
    }
    if (type==15) { banshee_step(a,actor); return; }
    /* C+1b6ec: one Invisibility effect covers the group. Protection
       from undead must cover every living target of this creature. */
    const uint8_t *def=campaign_npc(&a->game,type);
    bool concealed=campaign_invisible(&a->campaign);
    if (!concealed && def && (def[0x3a]&32) && def[0x1d]<=4) {
        concealed=true;
        for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
            const CampaignMember *pc=a->campaign.party+i;
            if (pc->hp>0 && !campaign_hidden_from(pc,def)) { concealed=false; break; }
        }
    }
    bool retreat=actor->turned || concealed;
    if (retreat) actor->phase=NPC_IDLE;
    else if (actor->phase!=NPC_WINDUP) pursuit_sound(a,&a->map.placements[index],dx,dy);
    if (concealed) {
        /* C+1b863 substitutes a random map cell for the monster's
           location. Compare the resulting fixed-point deltas. */
        double rx=a->x-(campaign_roll(&a->campaign,1,a->map.width,0,0)-1);
        double ry=a->y-(campaign_roll(&a->campaign,1,a->map.height,0,0)-1);
        npc_update_awareness(actor,rx,ry);
        dx=(int)lround(rx*65536);
        dy=(int)lround(ry*65536);
    } else npc_update_awareness(actor,dx,dy);
    HuntTrack *track=NULL;
    if (hunt_enabled(a) && index<HUNT_ACTORS && active_npcs(a)->count<=HUNT_ACTORS) {
        HuntTrack *state=a->hunt.tracks+index;
        /* A hit can arrive beyond the normal 13-tile sleep threshold.
           Keep that lead only while the normal tracking memory lasts. */
        if (!retreat && state->life && state->provoked) actor->awake=true;
        if (actor->awake && !retreat && hunt_eligible(a->level,type,actor))
            track=state;
        else *state=(HuntTrack){0};
    }
    if (!actor->awake) { actor->phase = NPC_IDLE; return; }
    /* C+1b8e5 and C+1b90e reverse the selected rank independently. */
    unsigned reverse=actor->turned!=concealed ? 4u : 0u;
    unsigned heading=npc_pursuit_heading(dx,dy,actor->heading,0)^reverse;
    if (actor->phase == NPC_WINDUP) {
        bool melee = fabs(a->x-x) <= NPC_MELEE_RANGE && fabs(a->y-y) <= NPC_MELEE_RANGE
            && line_to_entity(a, x, y, NPC_MELEE_RANGE*1.415, false)
            && (!track || hunt_melee_lane(a,index,x,y));
        int reflected = 0;
        if (melee) {
            int damage=actor_strike(a,type,actor->heading,actor->slowed,&reflected,index+1);
            if (terminal_hit(a)) return;
            if (damage) say_npc(a,type,"STRIKES");
        }
        if (reflected && !return_energy(a,index,reflected)) return;
        actor->phase = NPC_COMMITTED;
        actor->wait = npc_delay(actor,actor->def.delay);
        return;
    }
    actor->phase = NPC_IDLE;
    actor->wait = npc_delay(actor,actor->def.delay);
    if (track) {
        if (hunt_observe(a,track,actor,type,x,y)) hunt_move(a,actor,index,track,x,y);
        return;
    }
    if (type==NPC_LIVING_WALL) {
        /* C+1baf2 holds the original facing and clears the stride bit.
           The earlier adjacent branch at C+1b9f8 can still take one
           step in that facing. Never retry by turning the wall. */
        if (!retreat) {
            actor->phase=NPC_WINDUP;
            if (abs(dx)<=1 && abs(dy)<=1 && actor->heading==heading)
                pursuit_stride(a,actor,index,heading);
        }
        return;
    }
    if (actor->heading != heading) {
        /* C+1bb41 clears the stride bit even on the final turn. */
        unsigned turn = (heading + 8 - actor->heading) & 7;
        actor->heading = (actor->heading + (turn <= 4 ? 1 : 7)) & 7;
        return;
    }
    /* C+1b9c0 tests tile deltas and leaves the stride bit set. The
       sub-tile range check belongs to release (C+d625), not readiness. */
    if (!retreat && abs(dx) <= 1 && abs(dy) <= 1 && line_to_entity(a,x,y,3,false))
        actor->phase = NPC_WINDUP;

    /* C+1bd72 retries ranks 3, 2 and 1 without another turn action.
       A successful zero-distance gait still advances the pose. */
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        unsigned direction = attempt ? npc_pursuit_heading(dx,dy,heading,attempt)^reverse : heading;
        actor->heading = direction;
        if (pursuit_stride(a,actor,index,direction)) return;
    }
    /* C+1bd84: a cornered creature can fight on its next action. */
    actor->turned=false;
}

#include "area_trap_step.h"
static void cavern_traps(App *a);

#include "frame_trace.h"

static unsigned effect(const App *a,unsigned id);
#include "midnight.h"

/* Each slice ends at a gameplay deadline or at the end of the input
   interval. Exact ties retain flight, combat clock, then actor order. */
static void step_campaign_slice(App *a, double dt) {
    if (a->shot.type) step_flight(a,dt);
    if (a->dialogue.stage != DIALOGUE_CLOSED) return;
    if (opening_encounter(a)) {
        uint64_t before=a->opening_clock.ticks;
        step_opening(a,dt);
        if (!a->defeated && before!=a->opening_clock.ticks) step_spell_flights(a);
        return;
    }
    double elapsed = fmin(dt, 0.05);
    if (a->campaign.active) step_journal_clock(a,elapsed);
    if (terminal_hit(a)) return;
    NpcArea *area = active_npcs(a);
    if (!area || !campaign_party_alive(&a->campaign)) return;
    advance_exploration_clock(a,elapsed);
    /* Retain the saved fraction of the former 120 ms interval. */
    area->elapsed += elapsed * (NPC_TICK_SECONDS / ENCOUNTER_SECONDS);
    if (area->elapsed + 1e-10 >= NPC_TICK_SECONDS) {
        area->elapsed = fmax(0, area->elapsed - NPC_TICK_SECONDS);
        if (a->resistance_until && a->campaign.combat_tick>=a->resistance_until && !party_in_combat(a))
            a->resistance_until=0;
        { /* C+20230 samples the current event once per encounter tick. */
            const GdCellEvent *spin = gd_cell_event(&a->map,(int)a->x,(int)a->y);
            if (spin && spin->raw[0] == 6 && (spin->raw[1] & 4) && spin->raw[6] == 1) {
                bool discrete = a->classic_travel.discrete;
                a->yaw = remainder(a->yaw+(discrete ? PI/2 : PI/12),2*PI);
            }
        }
        Uint64 actor_start=measuring_frame ? SDL_GetTicksNS() : 0;
        if (hunt_enabled(a)) hunt_tick(a,area);
        for (unsigned i = 0; i < area->count; ++i) {
            if (wildlife_lifetime(a->map.placements[i].type_id)) step_wildlife(a,&area->actors[i],i);
            else if (village_walker(a->level,a->map.placements[i].type_id,&area->actors[i])) {
                const GdPlacement *p=&a->map.placements[i];
                if (p->in_bounds && !p->hidden) step_villager(a,&area->actors[i],i);
            }
            else if (live_npc_target(a, i)) step_npc(a, &area->actors[i], i);
            if (a->defeated) return;
        }
        if (measuring_frame) measuring_frame->actors+=SDL_GetTicksNS()-actor_start;
        area_trap_step(a);
        if (a->defeated) return;
        step_spell_flights(a);
    }
    /* +20268 polls after the ordinary flight pass, even between actor ticks. */
    if (!a->defeated) cavern_traps(a);
    npc_project_to_map(area, &a->map, a->level, a->x, a->y);
    collect_deaths(a);
    dispatch_death_remark(a);
}

static void advance_travel(App *a, ClassicHit movement, double dt);

static void advance_campaign(App *a, double dt, const ClassicHit *flight_input) {
    if (a->defeated) return;
    age_lights(&a->weave,dt);
    if (a->enemy_fx.duration) {
        a->enemy_fx.age+=dt;
        if (a->enemy_fx.age>=a->enemy_fx.duration) a->enemy_fx=(SpellFx){0};
    }
    if (a->spell_fx.duration) {
        a->spell_fx.age+=dt;
        if (a->spell_fx.age>=a->spell_fx.duration) a->spell_fx=(SpellFx){0};
    }
    if (a->strike.duration) {
        a->strike.age+=dt;
        if (a->strike.age>=a->strike.duration) a->strike=(Strike){0};
    }
    if (a->dialogue.stage != DIALOGUE_CLOSED) return;
    /* A projectile and an earlier enemy step can both fall inside one
       frame. Project the actor at its deadline before testing contact.
       Use the same suspension cap as the encounter and combat clocks.
       Each period exceeds 50 ms, so at most three internal boundaries
       can occur. Do not resample input or advance visual effects here. */
    double left=fmin(dt,0.05);
    for (unsigned part=0; part<4 && left>0; ++part) {
        double span=left;
        if (part<3) {
            double phase=0;
            NpcArea *area=active_npcs(a);
            if (opening_encounter(a)) phase=a->opening_clock.remainder;
            else if (area) phase=area->elapsed;
            double actor=(NPC_TICK_SECONDS-phase)*(ENCOUNTER_SECONDS/NPC_TICK_SECONDS);
            double combat=CAMPAIGN_TICK_SECONDS-a->campaign.combat_remainder;
            if (a->shot.type) {
                span=fmin(span,NPC_TICK_SECONDS-a->shot.elapsed);
                span=fmin(span,actor);
                if (a->campaign.active) span=fmin(span,combat);
            } else if (a->campaign.active && combat<=left+1e-10 && actor+1e-10<combat) {
                /* A late combat tick must not expire a ward before
                   an earlier strike, even after the weapon returns. */
                span=fmin(span,actor);
            }
            span=fmin(left,fmax(1e-10,span));
        }
        /* During a throw the ray and pursuit must see the world at
           this deadline, never at the end of the enclosing frame. */
        if (flight_input) {
            unsigned generation=a->area_generation;
            step_doors(a,span);
            advance_travel(a,*flight_input,span);
            if (generation!=a->area_generation || a->audio.score_deadline || terminal_hit(a)
                || a->dialogue.stage!=DIALOGUE_CLOSED || mist_playing(a)) return;
        }
        step_campaign_slice(a,span);
        if (a->defeated || a->dialogue.stage!=DIALOGUE_CLOSED || a->heart_pending ||
            a->audio.score_deadline || !campaign_party_alive(&a->campaign)) return;
        left-=span;
    }
}

static void step_campaign(App *a, double dt) {
    advance_campaign(a,dt,NULL);
}

static void step_visual_animation(App *a, double dt) {
    if (a->dialogue.stage != DIALOGUE_CLOSED) return;
    AnimationClock *clock = &a->animation[a->level];
    animation_advance(clock, dt);
    npc_project_idle(&a->game, &a->map, *clock, a->x, a->y);
    gd_project_scenery(&a->game, &a->map, clock->ticks);
}

#include "woodland.h"

enum { PLANE_SLOTS = 256 };
typedef struct {
    const App *app;
    const uint32_t *palette;
    const Wall *textures[4][64], *planes[PLANE_SLOTS], *floor, *ceiling;
    uint16_t light[SCENE_LIGHT_MAX+1];
    unsigned sky_color;
    bool panorama;
    const OutdoorSky *outdoor;
    struct Air {
        bool enabled, full, moving, dust;
        float breeze, cross, drift_x, drift_y, seconds, darkness;
        float cloud, flash, bearing, bolt, candle[5];
        unsigned strike;
        float bird_x, bird_y, wings, silhouette;
        uint32_t cloud_colour;
    } air;
    const WoodlandCache *woodland;
    const struct RoofFrame *roofs;
    bool church, forgotten, duchy;
    const struct ChurchGround *soil;
    const struct LunaStone *luna;
    unsigned wick;
    unsigned soil_light;
    bool regional, distant, motion, ground;
    unsigned decay;
    float sway, daybeam;
    unsigned sunless, region_reduced, village_dusk, gothic, detail, interior;
    float flame[64];
    double clear_radius;
    float cloth[3], fire[5], curtain[5];
    float passer[5];
    float drift, paving_wet;
    unsigned night;
    float *surface_depth;
} Environment;

static unsigned daylight_at(const GameData *game, unsigned hour) {
    /* CODE.2 data 0xf924, indexed by the game hour at C+0x320c4. */
    return game->original.daylight[hour % 24];
}

static void light_table(uint16_t light[SCENE_LIGHT_MAX+1], unsigned daylight, unsigned fog) {
    /* C+0x31a14 builds a pair of alternating palette subtraction amounts. */
    static const unsigned divisor[] = {9,9,8,7,7,6,6,6,5,5,5};
    int fog_start = 127 - (int)(fog*(127/(9-fog)));
    int fog_span = SCENE_LIGHT_MAX - fog_start;
    int period = (SCENE_LIGHT_MAX+1)/(2*(int)(daylight+1));
    for (int i = 0; i <= SCENE_LIGHT_MAX; ++i) {
        unsigned initial = ((SCENE_LIGHT_MAX+2-i)*(daylight+1) + (SCENE_LIGHT_MAX+1)/2)/(SCENE_LIGHT_MAX+1);
        int shade = (int)((initial*5 + divisor[daylight]/2)/divisor[daylight]);
        if (shade > 9) shade = 9;
        if (fog && i > 0 && i > fog_start) shade -= ((i-fog_start)*8 + fog_span/2)/fog_span;
        if (shade < 0) shade = 0;
        int alternate = shade - (shade > 2 && (i/period & 1));
        light[i] = (uint16_t)(shade | alternate << 8);
    }
}

static const Wall *sky_image(App *a, Wall images[256], unsigned index) {
    if (index >= 256) return NULL;
    Wall *image = &images[index];
    if (image->pixels) return image;
    for (unsigned i = 0; i < a->game.image_count; ++i) {
        GdImageRef ref = a->game.images[i];
        if (ref.archive == 8 && ref.index == index)
            return gd_decode_image(&a->game, i, &image->pixels, &image->width, &image->height)
                ? image : NULL;
    }
    return NULL;
}

static void sky_blit(uint8_t *sky, const Wall *image, int left, int top, int transparent, unsigned shade, uint8_t *cover) {
    if (!image || image->width > SKY_WIDTH || image->height > SKY_HEIGHT || top >= SKY_HEIGHT) return;
    for (int y = top < 0 ? -top : 0; y < (int)image->height && top+y < SKY_HEIGHT; ++y) {
        for (unsigned x = 0; x < image->width; ++x) {
            unsigned texel = image->pixels[y*image->width+x];
            if ((int)texel == transparent) continue;
            unsigned column = (left+(int)x+SKY_WIDTH) % SKY_WIDTH;
            if (cover) cover[(top+y)*SKY_WIDTH+column]=1;
            sky[(top+y)*SKY_WIDTH+column] = (uint8_t)(texel-shade);
        }
    }
}

static void compose_sky(App *a, uint8_t *dest, unsigned hour, unsigned daylight, bool enhanced, uint8_t *cover) {
    const GdSky *sky = &a->game.skies[a->map.sky_type];
    memset(dest, a->map.sky_color, SKY_WIDTH*SKY_HEIGHT);
    Wall images[256] = {{0}};
    unsigned strip_base = sky->strip_base + (daylight == 10 ? 16 : daylight == 9 ? 8 : 0);
    unsigned strip_shade = daylight > 8 ? 8 : daylight;
    uint32_t seed = 0;
    for (int x = 0; x < SKY_WIDTH; x += 8) {
        seed = seed*UINT32_C(0x41c64e6d) + 12345;
        unsigned resource = strip_base + (((seed >> 16) & 0x7fff)*7 >> 15);
        sky_blit(dest, sky_image(a, images, resource), x, 0, -1, strip_shade,NULL);
    }
    if (enhanced) {
        /* Use the original moon and sun behind the distant scenery. The
           enhanced elevation mapping uses ~1.5 rows per angular column. */
        const Wall *orb=sky_image(a,images,daylight==10 ? a->dos.moon : sky->strip_base+24);
        if (orb && orb->width && orb->height) {
            unsigned bearing=daylight==10 ? 0 : 11;
            int center=-(a->game.original.celestial_heading[bearing]*SKY_WIDTH+180)/360;
            int top=a->game.original.celestial_top[bearing]-4;
            int w=daylight==10 ? 24 : 20, h=w*3/2;
            for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
                unsigned k=orb->pixels[(j*orb->height/h)*orb->width+i*orb->width/w];
                int x=(center-w/2+i+SKY_WIDTH)%SKY_WIDTH;
                if (k!=254 && (unsigned)(top+j)<SKY_HEIGHT)
                    dest[(top+j)*SKY_WIDTH+x]=(uint8_t)k;
            }
        }
    }
    /* The first element is the sun or moon. A later zero entry terminates the list. */
    for (unsigned i = enhanced ? 1u : 0u; i < sky->count; ++i) {
        GdSkyElement element = sky->elements[i];
        unsigned shade = strip_shade;
        if (!i) {
            element.resource = daylight < 10 ? 24 : a->dos.moon;
            element.heading = a->game.original.celestial_heading[hour];
            element.top = a->game.original.celestial_top[hour];
            shade = element.resource == 24 ? shade/2 : 0;
        } else if (!element.resource) break;
        if (element.heading < 0 || element.heading >= 360 || element.width > SKY_WIDTH) continue;
        int x = -(element.heading*SKY_WIDTH+180)/360-(int)element.width/2;
        x = (x % SKY_WIDTH + SKY_WIDTH) % SKY_WIDTH;
        /* Moon phases 0–7 are shared. Sun and scenery are relative to the sky's RES8 bank. */
        unsigned resource = element.resource < 8 ? element.resource : sky->strip_base + element.resource;
        sky_blit(dest, sky_image(a, images, resource), x, element.top-4, 0xfe, shade,cover);
    }
    for (unsigned i = 0; i < 256; ++i) free(images[i].pixels);
}

static unsigned village_detail(const App *a) {
    unsigned level=gothic_village(a);
    unsigned detail=2-effect(a,FX_DETAIL);
    return detail<level ? detail : level;
}

static float valley_rain(const App *a);
#include "outdoor_sky.h"

static bool prepare_sky(App *a, unsigned hour, unsigned daylight) {
    if (a->map.sky_type >= a->game.sky_count || a->map.sky_color == 44) return false;
    if (a->sky && a->sky_phase==a->dos.moon && a->sky_type == a->map.sky_type && a->sky_hour == hour && a->sky_daylight == daylight) return true;
    if (!a->sky && !(a->sky = malloc(SKY_WIDTH*SKY_HEIGHT))) return false;
    compose_sky(a,a->sky,hour,daylight,false,NULL);
    a->sky_type = a->map.sky_type;
    a->sky_daylight = daylight;
    a->sky_hour = hour;
    a->sky_phase = a->dos.moon;
    return true;
}

static const Wall *plane_for(App *a, int slot) {
    return texture_for(a, gd_plane_resource(&a->game, slot));
}

/* Preference zero means Full on pre-M023 profiles. Render quality zero
   means no additional village work, including in the other games. */
static unsigned gothic_village(const App *a) {
    return a->campaign.active && a->game.game_id==GD_STRAHD && a->level==11 &&
           effect(a,FX_OUTDOORS)==2 ? 2-effect(a,FX_GOTHIC) : 0;
}

#include "church_ground.h"
static uint32_t abbey_wall(const Environment *,const RayHit *,float,uint32_t);

static void prepare_environment(App *a, Environment *env) {
    env->church=(a->level==CHURCH_GROUNDS || a->level==8) && church_enabled(a);
    env->forgotten=env->church && church_refinement();
    env->gothic=gothic_village(a);
    env->detail=a->map.width==128 && a->map.height==128 ? village_detail(a) : 0;
    env->air = living_air(a);
    if (env->church) {
        church_ground(a,env);
        env->soil_light=118-(unsigned)(66*env->air.darkness);
    }
    if (env->detail) {
        /* Phase is cosmetic area time. Keep expensive functions off the
           raster workers. No updates, hidden clocks or random draws. */
        const struct Air *air=&env->air;
        float t=air->seconds;
        for (int j=0;j<5;++j) {
            float evening=.5f+.5f*sinf(t*(.094f+.009f*j)+4.2f*j);
            env->fire[j]=air->moving ? .15f+.85f*fminf(1,evening*4) : 1;
            /* One quiet crossing per lamp group, visible only inside lit
               panes. Use the same frozen area time as the curtain. */
            float crossing=fmodf(t+sky_hash(j,55)*.34f,93.f);
            env->passer[j]=air->full && air->moving && air->darkness>.70f &&
                crossing<2.8f ? -.16f+.47f*crossing : -1;
            env->curtain[j]=air->moving && air->full && env->detail==2 ?
                fmaxf(0,cosf(.32f*t+j*3)-.74f)*.38f : 0;
        }
        for (int j=0;j<3;++j) env->cloth[j]=air->moving ?
            air->breeze*(1.9f+sinf(t*1.7f+j)+.48f*sinf(3.1f*t+j)) : 0;
    }
    env->app = a;
    env->palette = a->game.palettes[a->palette];
    unsigned hour = a->campaign.hour % 24;
    observe_moon(a);
    unsigned daylight = a->map.sky_type == 255 ? 10 : daylight_at(&a->game, hour);
    bool lit=campaign_senses(&a->campaign,MAGE_LIGHT) || campaign_senses(&a->campaign,PRIEST_LIGHT);
    light_table(env->light, daylight, lit ? 8 : a->map.sky_type == 255 ? 3 : 0);
    env->sky_color = a->map.sky_type != 255 && a->map.sky_color == 44 ? a->game.original.solid_sky[daylight] : a->map.sky_color;
    env->outdoor = NULL;
    if (effect(a,FX_SKY) && a->map.sky_type != 255 && a->map.sky_type < a->game.sky_count)
        env->outdoor = outdoor_sky(a,env->church && env->soil && env->soil->polish);
    if (env->outdoor && env->air.bolt) trace_lightning(a->outdoor,env->air.strike);
    if (env->outdoor) {
        double f = a->campaign.hour_elapsed / CAMPAIGN_SECONDS_PER_HOUR;
        if (a->mist.stage != MIST_IDLE) f = 0;
        double dark = (1-f)*daylight + f*daylight_at(&a->game,(hour+1)%24);
        env->night = (unsigned)lround(256*fmax(0,fmin(1,(dark-2)/8.)));
    } else env->panorama = (a->profile!=PROFILE_CLASSIC || a->dos.bytes[DOS_SKY]) && prepare_sky(a, hour, daylight);
    env->floor = plane_for(a, a->map.floor_slot);
    env->ceiling = a->map.sky_type == 255 ? plane_for(a, a->map.ceiling_slot) : NULL;
    bool used[64] = {false};
    for (unsigned i = 0; i < a->map.width*a->map.height; ++i) {
        uint16_t cell = a->map.cells[i];
        unsigned mat = cell & 63;
        used[mat] = true;
        /* Preload the active switch art before the pitched render workers run. */
        if (mat && (cell & 0x1000)) {
            unsigned variant = switch_variant(&a->map, i % a->map.width, i / a->map.width);
            if (variant)
                for (unsigned table = 0; table < 4; ++table)
                    texture_for(a, a->map.materials[table][mat] + variant);
        }
        int patch = a->map.plane_overrides ? a->map.plane_overrides[i] : 0;
        if (patch) {
            unsigned slot = (unsigned)abs(patch)-1;
            if (!env->planes[slot]) env->planes[slot] = plane_for(a, (int)slot);
        }
    }
    for (unsigned table = 0; table < 4; ++table)
        for (unsigned mat = 1; mat < 64; ++mat)
            if (used[mat]) env->textures[table][mat] = texture_for(a, a->map.materials[table][mat]);
}

static int plane_patch(const GdMap *map, double x, double y) {
    if (x < 0 || y < 0 || x >= map->width || y >= map->height || !map->plane_overrides) return 0;
    return map->plane_overrides[(unsigned)y*map->width+(unsigned)x];
}

static unsigned plane_texel(const Wall *plane, double x, double y) {
    /* C+0x34356 appends the six fractional Y bits and then the X bits. */
    unsigned u = (unsigned)((x-floor(x))*64), v = (unsigned)((y-floor(y))*64);
    return plane->pixels[v*64+u];
}

#include "atmosphere.h"
#include "sunless.h"
#include "woodland_render.h"
#include "village_detail.h"

static double dos_view_rows(double slope) {
    return slope*350/WALL_HEIGHT;
}

static uint32_t panorama_pixel(const Environment *env, const SceneCamera *camera,
                          SceneSlope slope, double offset) {
    if (env->outdoor) return outdoor_pixel(env,camera,slope,offset);
    if (!env->panorama) return env->palette[env->sky_color];
    double yaw = (camera->yaw/PI-0.5)*(SKY_WIDTH/2.0);
    /* DOS blits a 256-column window into the panorama without perspective. */
    double angle = env->app->profile==PROFILE_CLASSIC ? offset*camera->focal*256/camera->width
        : atan2(offset, slope.forward)*(SKY_WIDTH/(2*PI));
    int x = (int)floor(angle-yaw);
    x = (x % SKY_WIDTH + SKY_WIDTH) % SKY_WIDTH;
    /* The DOS sky covers all 128 raw scanlines above the level horizon.
       Preserve that span at the adventure viewport's 2:1 display aspect. */
    int y = slope.forward <= 0 ? 0
        : (int)fmax(0, fmin(SKY_HEIGHT-1, SKY_HEIGHT-dos_view_rows(slope.rise/slope.forward)));
    return env->palette[env->app->sky[y*SKY_WIDTH+x]];
}

static uint32_t sky_pixel(const Environment *env,const SceneCamera *camera,SceneSlope slope,double offset) {
    uint32_t color=panorama_pixel(env,camera,slope,offset);
    return env->distant ? distant_pixel(env->woodland,slope,offset,color,false) : color;
}

typedef struct { unsigned shade, adjacent, weight, original; } PlaneLight;

static unsigned plane_shade(const Environment *env, bool ceiling, int row) {
    /* C+0x34a74 reads the shade table away from D+0xfe94 on either side
       of the horizon. Both passes use the centre entry once. */
    unsigned shade = env->light[(ceiling || !row ? 70 : 49) + row] & 255;
    return shade > 8 ? 8 : shade;
}

static PlaneLight plane_light(const Environment *env, SceneSlope slope, bool ceiling) {
    double ratio = fabs(slope.rise)/fmax(slope.forward, 0.001);
    double row = dos_view_rows(ratio);
    unsigned shade = plane_shade(env, ceiling, (int)fmin(127, row));
    PlaneLight light = {shade, 0, 0, shade};
    bool floor_only=env->woodland && env->woodland->profile->floor_only;
    if ((ceiling && (!floor_only || env->woodland->profile!=&ivlis_rock))
        || (!env->regional && !floor_only) || row >= 128) return light;

    /* Only the projection of a palette step needs a second sample. Use
       DOS rows so the blend follows pitch and is independent of resolution.
       Keep the two original colours on either side, including at night. */
    enum { RADIUS = 8 };
    int begin = (int)row - RADIUS + 1;
    if (begin < 2) begin = 2;
    for (int i = begin; i < 128 && i < row+RADIUS; ++i) {
        unsigned far = plane_shade(env, ceiling, i-1), near = plane_shade(env, ceiling, i);
        if (far == near) continue;
        int width = i < RADIUS ? i : RADIUS;
        if (width > 128-i) width = 128-i;
        if (fabs(row-i) >= width) continue;
        double t = .5 + (row-i)/(2*width);
        return (PlaneLight){far, near, (unsigned)lround(256*t*t*(3-2*t)), shade};
    }
    return light;
}

static inline uint32_t ground_color(const Environment *env, const Wall *plane, unsigned index,
                                    double x, double y, unsigned shade, unsigned original, double distance) {
    /* Keep rugs, trapdoors and other inserts on the original shade even
       when the surrounding stone or road spans a filtered light step. */
    unsigned fallback=env->regional ? shade : original;
    uint32_t color=env->palette[(uint8_t)(index-fallback)];
    return plane && env->ground ? woodland_floor(env,plane,x,y,shade,distance,color) : color;
}

static uint32_t plane_pixel(const Environment *env, const Wall *plane, bool ceiling,
                            double x, double y, PlaneLight light, double distance,
                            SceneSlope slope,double offset) {
    if (env->app->profile==PROFILE_CLASSIC && !env->app->dos.bytes[ceiling ? DOS_CEILING : DOS_FLOOR])
        return env->palette[ceiling ? env->sky_color : env->app->map.floor_color];
    unsigned index = plane ? plane_texel(plane, x, y)
        : ceiling ? env->sky_color : env->app->map.floor_color;
    if (env->luna && ceiling && plane && plane==env->ceiling) {
        uint32_t c=env->palette[(uint8_t)(index-light.shade)];
        unsigned g=(c>>8)&255;
        return 0xff000000u+g*0x010101u;
    }
    if (ceiling && !(plane && env->ground && env->woodland->profile==&ivlis_rock))
        return env->palette[(uint8_t)(index-light.shade)];
    uint32_t color = ground_color(env,plane,index,x,y,light.shade,light.original,distance);
    if (light.weight) {
        uint32_t adjacent = ground_color(env,plane,index,x,y,light.adjacent,light.original,distance);
        color = sky_mix(color,adjacent,light.weight);
    }
    if (env->soil && !ceiling && plane) color=church_soil(env,x,y,color);
    if ((env->decay&SUN_SEEP) && !ceiling && plane && plane==env->floor)
        color=water_surface(env,x,y,color,distance,true,0);
    if ((env->sunless&(SUN_CHAPEL|SUN_VAULT)) && plane && plane==env->floor)
        color=sunless_floor(env,x,y,color);
    if (env->luna && !ceiling && plane && plane==env->floor) {
        unsigned g=(color>>8)&255;
        color=sky_mix(color,0xff000000u+g*0x010101u,159);
    }
    if ((env->sunless&SUN_ASH) && plane && plane==env->floor) {
        unsigned grey=((color>>16&255)+2*(color>>8&255)+(color&255))/4;
        color=sky_mix(color,0xff000000u+grey*0x010101u,(env->region_reduced&SUN_ASH) ? 74 : 121);
        if ((env->decay&SUN_ASH) && distance<7) {
            float fade=atm_unit((7-distance)*.35f);
            float ash=atm_ridge(.42f*x+.31f*y)*atm_ridge(.65f*y-.14f*x);
            color=sky_mix(color,0xff484749,(unsigned)(ash*fade*139));
            color=litter(x,y,color,fade*.56f,true);
        }
    }
    return env->distant ? distant_pixel(env->woodland,slope,offset,color,true) : color;
}

static int wall_column(const RayHit *hit, double rx, double ry) {
    int column = (int)fmax(0, fmin(63, hit->texture_u*64));
    if (hit->door < 0 && ((!hit->side && rx > 0) || (hit->side && ry < 0))) column = 63-column;
    return column;
}

static unsigned wall_light(const Environment *env, const RayHit *hit, bool upper, bool odd) {
    unsigned resource = wall_resource(env->app, hit, upper);
    if (resource >= 578 && resource <= 589) {
        /* The outdoor boundary art uses the original ambient entry at C+0x32691. */
        unsigned light = (env->light[0] >> (odd ? 8 : 0)) & 255;
        return light > 8 ? 8 : light;
    }
    unsigned height = (unsigned)(700.0 / fmax(0.0879, hit->distance));
    unsigned lookup = (height & ~7u)/2;
    if (lookup > SCENE_LIGHT_MAX) lookup = SCENE_LIGHT_MAX;
    uint16_t flags = env->app->map.cells[(unsigned)hit->y*env->app->map.width+(unsigned)hit->x];
    uint16_t pair = env->light[lookup];
    unsigned local = flags >> 14;
    unsigned light = (pair >> (odd ? 8 : 0)) & 255;
    light = light > local ? light-local : 0;
    return light > 8 ? 8 : light;
}

/* Use the wall's own coordinates. Skip doors, sign panels, transfer
   records and mechanisms. Concentrate water damage at plaster edges. */
static uint32_t barovia_plaster(const Environment *env,const RayHit *hit,
                                unsigned tx,unsigned ty,unsigned art,uint32_t color) {
    if (art<48 || art>59 || hit->variant || (art==53 && !env->gothic) || (art==59 && !env->detail) ||
        (env->app->map.cells[hit->y*env->app->map.width+hit->x]&0x1880)) return color;
    unsigned seed=hit->x*47u+hit->y*131u;
    unsigned n=env->woodland->shade[(ty/3+seed)&255][(tx/2+seed*3)&255];
    unsigned run=env->woodland->shade[(seed+ty/32)&255][(tx+seed*5)&255];
    unsigned edge=tx<32 ? tx:63-tx;
    unsigned stain=ty<29 ? (29-ty)*4 : 0;
    /* Soft shadow below the sill, irregular wash at the ground. */
    if (ty>73) {
        int damp=(int)ty-83+((int)n-128)/5;
        if (damp>0) stain+=(unsigned)damp;
        if (n>149 && edge>2 && ty<111)
            color=sky_mix(color,0xff76604a,48);
    }
    if (edge<13 && n<120) stain+=18;
    if (ty>=68) stain+=(ty-68)/2;
    if (edge<6) stain+=4*(6-edge);
    if (run>129 && ty<62) stain+=(run-129)*(62-ty)/69;
    if (n>170 && (ty>67 || edge<9)) color=sky_mix(color,0xff323020,60);
    if (art==48 && ty>16 && ty<75 && edge>4 && seed%4==0) {
        /* Hairline cracks follow a broken, tapering course. */
        int crack=(int)(seed%37)+13+(int)(ty/7)%3-(int)(ty/13)*2+(int)(ty/3)%2;
        if ((int)tx==crack && n>100) stain+=63;
    }
    if (env->gothic) {
        /* Surviving ochre limewash, a thin key course and broken panels
           of exposed infill. Mask the original beams, shutters and glass. */
        unsigned tone=color>>8&255, red=color>>16&255, blue=color&255;
        unsigned wash=env->woodland->shade[(ty/6+seed)&255][(tx/4+seed)&255];
        unsigned cover=env->woodland->enclosure[hit->y&127][hit->x&127];
        stain+=9+cover/4;
        unsigned finish=env->detail ? env->woodland->property[hit->y][hit->x] : VD_COMMON;
        if (env->detail) {
            /* The same openness field as the street. Preserve the bright
               edge of a beam and the original coloured shutter masks. */
            stain+=cover/5+(ty<20 ? (20-ty)*2 : 0);
            if (ty>98) stain+=(ty-98)/2;
        }
        if (red>tone+15 || blue>red+14 || tone>red+9) {
            unsigned luma=(red+2*tone+blue)/4;
            color=sky_mix(color,0xff000000u+luma*0x010101u,116);
            if (tone>red+9) stain+=53;
            /* A faint ember behind a few closed shutters, never an exit. */
            if (art==55 && seed%4==1 && (!env->detail || env->woodland->property[hit->y][hit->x]!=VD_WORN) && tx==31 && ty>28 && ty<60 && red>tone+15)
                return sky_mix(color,0xffda9047,env->village_dusk*3/4);
        } else if (ty>8 && ty<112 && edge>2) {
            unsigned tint=seed%5==1 ? 0xff876441 : seed%5==2 ? 0xff736654 : 0xff898375;
            if (env->detail) {
                static const uint32_t washcoat[]={0xffa49178,0xff875c42,0xff6c8081,
                                                   0xff60594a,0xffc7b698,0xffad7d56};
                tint=sky_mix(washcoat[finish],tint,54);
                color=sky_mix(color,tint,71+wash/3);
                if (finish==VD_KEPT || finish==VD_CIVIC) {
                    if (ty==14 || ty==18 || (ty==16 && edge%6<3)) stain+=68;
                } else if (finish==VD_PATCHED || finish==VD_WORN)
                    stain+=wash/6+(finish==VD_WORN?32:0);
            } else color=sky_mix(color,tint,42+(wash>>2));
            if (ty>87) stain+=(ty-87)*2;
            if (ty<19) stain+=(19-ty)*5;
            if (env->gothic==2) {
                unsigned chips=sky_hash(seed+tx,ty);
                int loss=(int)wash+(int)n/2+chips/14+(int)ty/3-(int)edge;
                if (finish==VD_WORN) loss+=42;
                if (finish==VD_PATCHED) loss+=26;
                if (finish==VD_CIVIC || finish==VD_KEPT) loss-=15;
                if (ty>68 && loss>266 && (seed%4 || finish==VD_WORN)) {
                    unsigned joint=(tx+((ty/5)&1)*5)%11;
                    unsigned brick=ty%5==0 || !joint ? 0xff50453b : 0xff875443;
                    color=sky_mix(color,loss<273?0xff40352a:brick,171);
                    stain+=chips/13;
                } else if (ty<32 && (ty==21 || ty==24 || (ty==23 && tx%8<3)))
                    stain+=wash>98 ? 42 : 5;
                if (run>107 && run<153 && n>139) stain+=18;
            }
        }
        if (ty>=112) stain+=31;
    }
    unsigned limit=env->gothic ? 198 : 170;
    return sky_mix(color,0xff211e1cu,stain>limit ? limit : stain);
}

/* Shallow mouldings in the original stone plane. Do not query events,
   discovery state or collision to choose the material of a face. */
static uint32_t stone_reveal(unsigned art,unsigned level,int u,int v,uint32_t colour) {
    if (!((level==1 && art>=62 && art<=64) ||
          ((level==9 || level==28) && (art==164 || art==166 || art==172 || art==173)))) return colour;
    int side=u<32 ? u : 63-u;
    int rise=v<27 ? 27-v : 0;
    int bevel=side-(rise*rise/23);
    if (bevel<0) return wood_scale(colour,.82f);
    if (bevel<5) return wood_scale(colour,bevel==0 || bevel==4 ? .58f : bevel==1 ? 1.17f : .91f);
    if (v>54) return wood_scale(colour,v==55 ? .68f : v==56 ? 1.08f : .86f);
    return colour;
}

#include "duchy.h"

#include "peniscola.h"

static uint32_t wall_pixel(const Environment *env, const RayHit *hit, int tx, double z,
                           double extension, unsigned shade, const SceneCamera *camera,
                           SceneSlope slope, double offset) {
    bool upper = z >= WALL_HEIGHT && extension > 0;
    unsigned axis = hit->door < 0 ? hit->side*2u : 0;
    unsigned face=hit->material;
    if (env->detail && env->roofs && env->woodland && !upper && !hit->variant &&
        hit->door<0 && (unsigned)hit->x<128 && (unsigned)hit->y<128) {
        unsigned panel=env->woodland->facade[hit->y][hit->x];
        if (panel) face=panel;
    }
    const Wall *wall = env->textures[axis+upper][face];
    if (hit->variant) {
        unsigned resource = wall_resource(env->app, hit, upper);
        wall = resource < env->app->game.resources[4].count ? &env->app->walls[resource] : NULL;
    }
    if (!wall || !wall->height) return env->palette[env->sky_color];
    if (env->app->profile==PROFILE_ENHANCED && env->app->campaign.active
        && env->app->map.materials[0][hit->material]>=0x242
        && env->app->map.materials[0][hit->material]<=0x247) {
        /* Eliminate the stippled vertical seam. Keep every depth test. */
        return sky_pixel(env,camera,slope,offset);
    }
    /* The secondary pass stops at header byte 9 in the unchanged sampler. */
    double top = WALL_HEIGHT + (upper ? extension : 0);
    unsigned last = upper ? env->app->map.upper_height-1 : wall->height-1;
    unsigned ty = (unsigned)fmax(0, fmin(fmin(last, wall->height-1), (top-z)*wall->height/WALL_HEIGHT));
    unsigned texel = wall->pixels[tx*wall->height+ty];
    if (env->duchy) {
        uint32_t cut=duchy_wall(env,hit,tx,(int)(128*ty/wall->height),upper,shade,
            env->app->map.materials[axis+upper][hit->material]);
        if (cut) return cut;
    }
    /* Retain every non-mortar texel of mounted weapons and brass locks.
       No other event panel, variant, door or illusion is reskinned. */
    if (env->luna && !upper && hit->door<0 && !hit->variant &&
        !(env->app->map.cells[hit->y*env->app->map.width+hit->x]&0x880) &&
        ((face<=8 && !(env->app->map.cells[hit->y*env->app->map.width+hit->x]&0x1000)) ||
         (((face>=14 && face<=16) || (face==27 && hit->x==9)) && texel>=0x24 && texel<=0x2d)))
        return luna_wall(env->luna,hit,camera,z,shade,env->wick);
    bool painted=false;
    /* Use the original illustration within the existing painted bounds.
       Retain the outer scrollwork, wood edges and all neighbouring art. */
    if (env->gothic && !upper && hit->door<0 && !hit->variant) {
        unsigned art=env->app->map.materials[axis][hit->material];
        if ((art==491 || art==561) && hit->distance<5) {
            double u=hit->texture_u*64;
            if ((int)u!=tx) u=64-u;
            double v=(1-z/WALL_HEIGHT)*128;
            if (art==491 && env->app->inn_sign && u>=15 && u<52 && v>=17 && v<67) {
                uint32_t base=env->palette[texel];
                if ((base&255)>(base>>8&255)+6 || (u>21 && u<46 && v>22 && v<53)) {
                    unsigned x=10+(unsigned)((u-15)*300/37), y=8+(unsigned)((v-17)*376/50);
                    texel=env->app->inn_sign[y*320+x];
                    painted=true;
                }
            } else if (art==561 && env->app->warehouse_sign && u>=4 && u<59 && v>=9 && v<57) {
                unsigned x=17+(unsigned)((u-4)*217/55), y=29+(unsigned)((v-9)*192/48);
                texel=env->app->warehouse_sign[y*256+x];
                painted=true;
            }
        }
    }
    uint32_t color = env->palette[(uint8_t)(texel-shade)];
    if (painted) {
        /* Illustration indices need not share the walls' shade ramps. */
        color=wood_scale(env->palette[texel],1-.057f*shade);
        if (hit->distance>3)
            color=sky_mix(color,env->palette[(uint8_t)(wall->pixels[tx*wall->height+ty]-shade)],
                          (unsigned)((hit->distance-3)*128));
    }
    if (env->woodland && env->woodland->profile==&ivlis_rock && hit->door<0) {
        unsigned art=env->app->map.materials[axis+upper][hit->material]+hit->variant;
        if (ivlis_stone(art,tx,ty,texel)) {
            color=ivlis_wall(env->woodland,hit,ty,texel,(uint8_t)(texel-shade));
            if (env->interior) {
                unsigned v=64*ty/wall->height;
                if (env->sunless&SUN_SEEP) {
                    unsigned u=(hit->side ? hit->x : hit->y)*32u+(unsigned)(hit->texture_u*32);
                    int vein=env->woodland->shade[(v/3+u/5)&255][u&255]-137;
                    if (vein>0 && v>8) {
                        float a=fminf(1,vein*.028f)*fminf(1,(v-8)*.04f);
                        if ((env->region_reduced&SUN_SEEP) || env->interior==1) a*=.5f;
                        if (env->decay&SUN_SEEP) {
                            color=sky_mix(color,0xff304047,(unsigned)(a*78));
                            if ((texel&7)>5 && vein>21)
                                color=sky_mix(color,0xff86a4a8,(unsigned)(a*45));
                        }
                        color=wood_scale(color,1-.21f*a);
                        if ((texel&7)>4)
                            color=sky_mix(color,0xffa09971,(unsigned)(a*28));
                    }
                }
                unsigned wet=sky_hash(hit->x+17*hit->y,(tx+(v>>4))/5);
                if (wet>162 && v>16+(wet&15)) {
                    unsigned amount=(wet-162)*(v-16)*env->interior/140;
                    color=sky_mix(color,wood_scale(color,.66f),amount*2);
                    if (wet>218 && (texel&7)>5) color=wood_scale(color,1.10f);
                }
            }
        }
    } else if (env->interior && !upper && hit->door<0 && !hit->variant) {
        unsigned art=env->app->map.materials[axis][face];
        if (env->decay&(SUN_VAULT|SUN_CHAPEL))
            color=masonry(env,hit,art,z,color);
        color=stone_reveal(art,env->app->level,tx,64*ty/wall->height,color);
        if ((env->sunless&SUN_CHAPEL) && env->app->level==1 && art>=62 && art<=64) {
            unsigned v=64*ty/wall->height;
            int runoff=(int)sky_hash(tx/4+hit->x,hit->y);
            if (v>47 && runoff>90) {
                unsigned k=(v-47)*(runoff-90)/34;
                color=sky_mix(color,wood_scale(color,.52f),!(env->region_reduced&SUN_CHAPEL) && env->interior==2 ? k : k/2);
            }
        }
        /* The inn's brick hearth, painted in texture space so actors,
           objects and nearer walls always occlude the embers. */
        if (env->app->level==VISTANI_TAVERN_LEVEL && art==84 && tx>=0 && tx<64 && ty>=64) {
            float height=115-(int)ty, fire=env->flame[tx];
            float glow=fmaxf(0,1-(fabsf(tx-32.f)+fabsf(height-6)*.69f)/41);
            color=sky_mix(color,0xffbd4920,(unsigned)(glow*glow*125));
            if (height>=0 && height<fire) {
                float core=1-height/fire;
                unsigned hot=sky_mix(0xffac3111,0xffff9826,(unsigned)(core*256));
                if (core>.63f) hot=sky_mix(hot,0xffffdf87,(unsigned)((core-.63f)*540));
                color=sky_mix(color,hot,(unsigned)(230*fminf(1,core*4)));
            }
            if (height>=-4 && height<2 && fabsf(tx-32.f)<20)
                color=sky_mix(color,0xffbd4113,(unsigned)(sky_hash(tx,ty)*.72f));
        }
    } else if (env->woodland && env->woodland->profile==&village_floor && hit->door<0 && !upper) {
        unsigned art=env->app->map.materials[0][face];
        if (env->roofs && !env->gothic)
            color=barovia_plaster(env,hit,(unsigned)tx,ty,env->app->map.materials[axis][hit->material],color);
        /* Fixed timber panels including broken glass and old boards.
           Exclude the gate and the wall-event panels entirely. */
        if (env->gothic && env->roofs && art>=243 && art<=252 && !hit->variant &&
            !(env->app->map.cells[hit->y*env->app->map.width+hit->x]&0x1880)) {
            unsigned grain=env->woodland->shade[(ty/7+hit->y)&255][(tx+hit->x*7)&255];
            unsigned damp=ty<24 ? 3*(24-ty) : ty>83 ? (ty-83)*2 : 0;
            color=sky_mix(color,0xff332d27,65+damp+grain/4);
        }
        /* The glazed facades have blue panes. Leave shutters, signs,
           frames, door panels and the original geometry intact. */
        bool village=env->roofs!=NULL;
        uint32_t glass=village ? env->palette[texel] : color;
        if ((art==50 || art==54 || (env->gothic && env->roofs && art==51)) && (glass&255)>((glass>>16)&255)+12 &&
            env->village_dusk) {
            unsigned lamp=(hit->x*7u+hit->y*11u)%5;
            if (village) {
                bool tavern=hit->x>=67 && hit->x<=82 && hit->y>=65 && hit->y<=81;
                bool hearth=tavern ? (hit->x==69 || hit->y==74 || hit->x==74) :
                    lamp==1 && ((hit->x+hit->y)&1);
                if (hearth && (!env->detail || env->woodland->property[hit->y][hit->x]!=VD_WORN)) {
                    unsigned glow=(tavern?165u:102u)+(ty>40?18:0);
                    if (env->air.moving) glow=(unsigned)(glow*env->air.candle[lamp]);
                    if (env->detail) {
                        float curtain=env->curtain[lamp];
                        float u=(float)hit->texture_u;
                        if (u>.54f && u<.54f+curtain) glow=glow*2/5;
                        unsigned group=tavern ? lamp : sky_hash(hit->x,hit->y)%5;
                        if (env->passer[group]>=-.16f) {
                            float dx=fabsf(u-env->passer[group]),dy=ty/128.f-.30f;
                            float head=dx*dx+dy*dy*1.65f;
                            float shoulder=fminf(.144f,.046f+2.2f*(dy-.065f));
                            if (head<.0036f || (dy>.04f && dx<fmaxf(.034f,shoulder))) {
                                color=sky_mix(color,0xff1a1316,176);
                                glow=glow/6;
                            }
                        }
                        glow=(unsigned)(glow*(tavern?.78f+.22f*env->fire[lamp]:env->fire[lamp]));
                    }
                    color=sky_mix(color,0xffef9c49u,glow*env->village_dusk/256);
                }
            } else if (lamp) color=sky_mix(color,0xffed993cu,(80+lamp*20)*env->village_dusk/256);
        } else if (env->gothic && env->roofs) {
            unsigned side_art=env->detail ? env->app->map.materials[axis][face] : art;
            color=barovia_plaster(env,hit,(unsigned)tx,ty,side_art,color);
        } else if (art>=48 && art<=59 && ty>=66) {
            unsigned n=env->woodland->shade[(ty/6+hit->x*7)&255][(tx/2+hit->y*32)&255];
            int damp=(int)ty-68+((int)n-128)/4;
            if (damp>0) {
                color=env->woodland->weather[damp>=56 ? 0 : 14-damp/4][(uint8_t)(texel-shade)];
                if (damp>32 && n>162) color=sky_mix(color,0xff2e3a23u,(n-162)*2);
            }
        }
        if (env->detail && village && !hit->variant && (unsigned)hit->x<128 && (unsigned)hit->y<128)
            color=street_relief(env,hit,tx,z,shade,color);
        /* Fittings only on the existing paired wooden gate leaves. The
           centre seam, handles, upper glass and transfer stay original. */
        if (env->detail && village && !hit->variant && (art==60 || art==265)) {
            int edge=tx<32?tx:63-tx;
            if (art==60 || ty>60) {
                color=sky_mix(color,0xff463025,69);
                int h=abs((int)ty-99);
                if (art==60 && ty<60) h=abs((int)ty-28);
                if (edge>1 && edge<23 && (h<2 || (h<4 && (edge<6 || edge==20)))) {
                    bool pin=h==0 && (edge==4 || edge==12 || edge==20);
                    color=wood_scale(pin ? 0xffb18c60 : h==1 ? 0xff564436 : 0xff2e2521,
                                     fmaxf(.27f,1-.056f*shade));
                }
            }
        }
    }
    if (upper && (env->decay&SUN_CHAPEL) && hit->door<0 && !hit->variant &&
        env->app->level==1 && hit->x==23 && hit->y==5 && hit->side)
        color=masonry(env,hit,env->app->map.materials[axis+1][face],z,color);
    if (env->gothic && env->roofs && upper && env->woodland && hit->door<0) {
        unsigned art=env->app->map.materials[axis+1][hit->material];
        if (art>=48 && art<=59) {
            unsigned runoff=env->woodland->shade[(hit->y*21+ty/10)&255][(hit->x*8+tx/3)&255];
            unsigned wear=30+runoff/5+(ty<20 ? (20-ty)*5 : 0);
            color=sky_mix(color,0xff34281fu,wear);
        }
    }
    if (hit->door>=0 && !upper && (env->app->map.doors[hit->door].raw[1]&0x40)) {
        /* Texture coordinates keep the seal attached to the door in
           both projections, including when a nearer actor obscures it. */
        double x=fabs(tx-31.5), y=(.53-z/WALL_HEIGHT)*96;
        double radius=sqrt(x*x+y*y);
        double line=fmin(fabs(radius-16),fabs(radius-19));
        line=fmin(line,fabs(x+fabs(y)*.78-10));
        if (x<6 && y>=-3 && y<7) line=fmin(line,fmin(5.5-x,fmin(y+3,7-y)));
        if (y< -3) line=fmin(line,fabs(hypot(x,y+3)-4));
        if ((x<1.6 && y>0 && y<5) || hypot(x,y)<2.1) line=0;
        if (line<.72) return 0xffe6faff;
        if (line<4) color=sky_mix(color,0xff796bff,(unsigned)(190-46*line));
    }
    if (env->forgotten && env->roofs && env->app->level==CHURCH_GROUNDS &&
        hit->x>=9 && hit->x<=37 && hit->y>=13 && hit->y<=46) {
        unsigned art=env->app->map.materials[axis+upper][hit->material];
        if (!hit->variant && hit->door<0 &&
            ((art>=62 && art<=70) || art==438 || art==487))
        {
            /* Preserve lower texels, webs, cracks and palette shading.
               Only the two identified window panels lose their art. */
            if (upper && (art==487 || art==68)) {
                const Wall *plain=&env->app->walls[62];
                if (plain->pixels && plain->height==128 && plain->width==64)
                    color=env->palette[(uint8_t)(plain->pixels[tx*128+ty]-shade)];
            }
            return abbey_wall(env,hit,z,color);
        }
        if (hit->x==23 && hit->y==46 && (art==405 || art==407)) {
            int edge=SDL_min(tx,63-tx);
            float shade=edge<4 || z>2.52 ? .43f : edge<9 ? .58f : .74f;
            color=sky_mix(color,0xff43312a,58);
            return wood_scale(color,shade);
        }
        return color;
    }
    if (env->church && env->roofs && env->app->level==CHURCH_GROUNDS &&
        hit->x>=9 && hit->x<=37 && hit->y>=13 && hit->y<=46) {
        bool entry=hit->side && hit->y==46 && hit->x>=21 && hit->x<=26;
        if (entry && hit->x==23) {
            /* Leave the entire stock door face legible. */
            if (z<2.54 && (tx<4 || tx>59) && (fabs(z-.64)<.042 || fabs(z-1.88)<.042))
                color=sky_mix(color,0xff292127,142);
        } else {
            color=sky_mix(color,z<.23 ? 0xff414631 : 0xff5d5552,z<.23 ? 112 : 78);
            if (entry) {
                float d=fabs(hit->x+hit->texture_u-23.5);
                if (d<1.36f) {
                    unsigned band=(unsigned)(d*25);
                    unsigned tint=d<.62f ? 0xff201c20 : d>1.21f ? 0xff4b4447 :
                        band%5<2 ? 0xff413942 : 0xff999084;
                    color=sky_mix(color,tint,158);
                }
            }
        }
    }
    if (env->outdoor && slope.rise>0 && texel>=40 && texel<=44) {
        /* Only the shaded sky ramp in the DOS perimeter textures. Retain
           the stippled fade at the horizon, terrain and all depth tests. */
        unsigned resource = wall_resource(env->app,hit,upper);
        if (resource>=578 && resource<=589) {
            unsigned coverage = (unsigned)fmin(256,slope.rise*3400)*(texel-39)/5;
            return sky_mix(color,outdoor_pixel(env,camera,slope,offset),coverage);
        }
    }
    return color;
}

typedef struct {
    const Environment *environment;
    const SceneCamera *camera;
    uint32_t *pixels;
    unsigned stride;
    int first_row, end_row;
} PitchedRows;

static const Wall *plane_at(const Environment *env, bool ceiling, double x, double y) {
    int patch = plane_patch(&env->app->map, x, y);
    if (ceiling && patch < 0) return env->planes[-patch-1];
    if (!ceiling && patch > 0) return env->planes[patch-1];
    return ceiling ? env->ceiling : env->floor;
}

static bool solid_roof(const Environment *env, const Wall *plane) {
    return plane || (env->app->map.sky_type == 255 && env->app->map.ceiling_slot >= 0);
}

static bool light_parity(const SceneCamera *camera, int x, int y) {
    return ((x*256/camera->width) ^ (y*256/camera->height)) & 1;
}

/* A pitched scanline can end on the ground or above the highest wall
   before it leaves the empty square around the camera. Include doors and
   illusions in this conservative bound, even if currently transparent. */
static double woodland_clearance(const App *a,const SceneCamera *c) {
    int x=(int)floor(c->x),y=(int)floor(c->y);
    if (material(a,x,y)) return 0;
    for (int r=1;r<=12;++r) {
        for (int i=-r;i<=r;++i)
            if (material(a,x+i,y-r) || material(a,x+i,y+r) ||
                material(a,x-r,y+i) || material(a,x+r,y+i))
                return r-.5-fmax(fabs(c->x-x-.5),fabs(c->y-y-.5));
    }
    return 12;
}

/* Enclosed upper courses put the ceiling at the cornice. All 32 maps
   declare an upper height, including low rooms, so the header alone is
   insufficient. The crypt has two isolated tall rooms bounded by full
   upper walls. Use the viewing eye, including remote observation. */
static double ceiling_height(const App *a) {
    if (a->profile!=PROFILE_ENHANCED || a->game.game_id!=GD_STRAHD || a->map.sky_type!=255)
        return WALL_HEIGHT;
    bool upper=a->level==1 || (a->level>=12 && a->level<=14);
    if (a->level==15) {
        double x=a->eye.active ? a->eye.x : a->x;
        double y=a->eye.active ? a->eye.y : a->y;
        upper=(x>=56 && y>=55) || (x>=22 && x<40 && y<5);
    }
    return upper ? WALL_HEIGHT*(1+a->map.upper_height/128.0) : WALL_HEIGHT;
}

static void render_pitched_rows(const PitchedRows *rows) {
    const Environment *env = rows->environment;
    const App *a = env->app;
    const SceneCamera *camera = rows->camera;
    double dx = cos(camera->yaw), dy = sin(camera->yaw);
    double max_height = WALL_HEIGHT * (1+a->map.upper_height/128.0);
    for (int y = rows->first_row; y < rows->end_row; ++y) {
        SceneSlope slope = scene_slope(camera, y+0.5);
        bool up = slope.rise >= 0;
        double surface = fmin(512, (up ? ceiling_height(env->app)-camera->eye_height : camera->eye_height)
                                   / fmax(1e-12, fabs(slope.rise)));
        double limit = up ? fmin(512, (max_height-camera->eye_height)/fmax(1e-12,slope.rise)) : surface;
        PlaneLight shade = plane_light(env, slope, up);
        uint32_t *pixels = rows->pixels + y*rows->stride;
        float *depth = a->wall_depth + y*camera->width;
        double edge=.5*camera->width/camera->focal;
        bool trace=limit*(fabs(slope.forward)+edge)>=env->clear_radius;
        double fan=env->soil && trace && slope.forward>.01 ? 64/slope.forward : 0;
        for (int x = 0; x < (int)camera->width; ++x) {
            double offset = (x+0.5-camera->width*0.5)/camera->focal;
            double rx = dx*slope.forward + dy*offset, ry = dy*slope.forward - dx*offset;
            double wx = camera->x + rx*surface, wy = camera->y + ry*surface;
            RayHit hit;
            const Wall *plane = plane_at(env, up, wx, wy);
            bool possible=trace;
            if (fan) {
                int bin=(int)(128+offset*fan);
                if ((unsigned)bin<256 && offset*fan>=-128 &&
                    limit*slope.forward<env->soil->clear[bin]) possible=false;
            }
            if (possible && cast_ray_from(a, camera->x, camera->y, rx, ry, limit, false, slope.rise, true, &hit)) {
                depth[x] = (float)(hit.distance*slope.forward);
                double extension = upper_wall(a, a->map.cells[(unsigned)hit.y*a->map.width+(unsigned)hit.x]);
                double z = camera->eye_height + slope.rise*hit.distance;
                bool upper = z >= WALL_HEIGHT && extension > 0;
                if (wall_resource(a, &hit, upper) != 147) {
                    if (env->surface_depth) env->surface_depth[y*camera->width+x] = depth[x];
                    pixels[x] = wall_pixel(env, &hit, wall_column(&hit,rx,ry), z, extension,
                                           wall_light(env, &hit, upper, light_parity(camera,x,y)),camera,slope,offset);
                    continue;
                }
            } else {
                depth[x] = up && solid_roof(env, plane) ? (float)(surface*slope.forward) : INFINITY;
            }
            if (env->surface_depth) env->surface_depth[y*camera->width+x] =
                up && !solid_roof(env,plane) ? INFINITY : (float)(surface*slope.forward);
            pixels[x] = up && !solid_roof(env, plane) ? sky_pixel(env, camera, slope, offset)
                : plane_pixel(env,plane,up,wx,wy,shade,surface,slope,offset);
        }
    }
}

typedef struct {
    RayHit hit;
    double offset, extension, longitude;
    int tx;
    unsigned light[2][2];
    bool opening;
} LevelColumn;

/* Resolve one ray per column. All row jobs read the same occlusion spans. */
static void prepare_columns(const Environment *env, const SceneCamera *camera,
                            LevelColumn *columns, SceneOccluder *occluders) {
    const App *a = env->app;
    double dx = cos(camera->yaw), dy = sin(camera->yaw);
    double focal = camera->focal, focal_y = scene_vertical_focal(camera);
    for (int x = 0; x < (int)camera->width; ++x) {
        LevelColumn *col = &columns[x];
        col->offset = (x+0.5-camera->width*0.5)/focal;
        /* With zero pitch every scanline has forward == 1. */
        if (env->outdoor) col->longitude=sky_longitude(camera,(SceneSlope){1,0},col->offset);
        occluders[x] = (SceneOccluder){0,0,0};
        col->opening = false;
        double rx = dx + dy*col->offset, ry = dy - dx*col->offset;
        RayHit hit;
        if (!cast_ray_from(a,camera->x,camera->y,rx,ry,512,false,0,true,&hit)) continue;
        double distance = fmax(0.01, hit.distance);
        double extension = upper_wall(a, a->map.cells[(unsigned)hit.y*a->map.width+(unsigned)hit.x]);
        double top = camera->height*0.5 - (WALL_HEIGHT+extension-camera->eye_height)*focal_y/distance;
        double bottom = camera->height*0.5 + camera->eye_height*focal_y/distance;
        int y0 = (int)fmax(0, ceil(top-0.5)), y1 = (int)fmin(camera->height, ceil(bottom-0.5));
        occluders[x] = (SceneOccluder){distance,y0,y1};
        if (wall_resource(a, &hit, false) == 147) { col->opening = true; continue; }
        col->hit = hit;
        col->extension = extension;
        col->tx = wall_column(&hit, rx, ry);
        unsigned light[2][2] = {
            {wall_light(env, &hit, false, false), wall_light(env, &hit, false, true)},
            {wall_light(env, &hit, true, false), wall_light(env, &hit, true, true)}
        };
        memcpy(col->light, light, sizeof(light));
    }
}

static void render_level_rows(const Environment *env, const SceneCamera *camera,
                              uint32_t *frame, unsigned stride, const LevelColumn *columns,
                              const SceneOccluder *occluders, int first, int end) {
    double dx = cos(camera->yaw), dy = sin(camera->yaw);
    double focal = camera->focal, focal_y = scene_vertical_focal(camera);
    for (int x = 0; x < (int)camera->width; ++x) {
        const LevelColumn *col = &columns[x];
        int y0 = occluders[x].top > first ? occluders[x].top : first;
        int y1 = occluders[x].bottom < end ? occluders[x].bottom : end;
        if (col->opening || y0 >= y1) continue;
        double distance = occluders[x].depth;
        for (int y = y0; y < y1; ++y) {
            double z = camera->eye_height + (camera->height*0.5-y-0.5)*distance/focal_y;
            frame[y*stride+x] = wall_pixel(env, &col->hit, col->tx, z, col->extension,
                col->light[z >= WALL_HEIGHT && col->extension > 0][light_parity(camera,x,y)],
                camera,(SceneSlope){1,(camera->height*.5-y-.5)/focal_y},col->offset);
        }
    }
    for (int y = first; y < end; ++y) {
        SceneSlope slope = scene_slope(camera, y+0.5);
        bool up = slope.rise >= 0;
        double surface = fmin(512, (up ? ceiling_height(env->app)-camera->eye_height : camera->eye_height)
                                   / fmax(1e-12, fabs(slope.rise)));
        double wx = camera->x+(dx+dy*columns[0].offset)*surface;
        double wy = camera->y+(dy-dx*columns[0].offset)*surface;
        double step_x = dy*surface/focal, step_y = -dx*surface/focal;
        PlaneLight shade = plane_light(env, slope, up);
        uint32_t *pixels = frame + y*stride;
        for (int x = 0; x < (int)camera->width; ++x, wx += step_x, wy += step_y) {
            if (!columns[x].opening && y >= occluders[x].top && y < occluders[x].bottom) {
                if (env->surface_depth) env->surface_depth[y*camera->width+x] = (float)occluders[x].depth;
                continue;
            }
            const Wall *plane = plane_at(env, up, wx, wy);
            if (env->surface_depth) env->surface_depth[y*camera->width+x] =
                up && !solid_roof(env,plane) ? INFINITY : (float)surface;
            if (up && !solid_roof(env,plane) && env->outdoor) {
                uint32_t color=outdoor_sample(env,slope,columns[x].offset,columns[x].longitude);
                pixels[x]=env->distant ? distant_pixel(env->woodland,slope,columns[x].offset,color,false) : color;
            } else {
                pixels[x] = up && !solid_roof(env, plane) ? sky_pixel(env, camera, slope, columns[x].offset)
                    : plane_pixel(env,plane,up,wx,wy,shade,surface,slope,columns[x].offset);
            }
        }
    }
}

#include "crt.h"

static unsigned effect(const App *a, unsigned id) {
    return a->profile == PROFILE_ENHANCED && a->graphics.value[FX_MASTER] ? a->graphics.value[id] : 0;
}

/* A small cell visibility mask for each selected emitter. Conservative at
   corners and partly open doors. Camera visibility still uses the real panels. */
static bool light_cell(const App *a, float x, float y, int tx, int ty, bool strict) {
    int u = (int)x, v = (int)y;
    int sx = tx < u ? -1 : 1, sy = ty < v ? -1 : 1;
    float dx = fabsf(tx+0.5f-x), dy = fabsf(ty+0.5f-y);
    while (u != tx || v != ty) {
        float next_x = fabsf(u+(sx>0)-x)*dy, next_y = fabsf(v+(sy>0)-y)*dx;
        if (strict && u!=tx && v!=ty && fabsf(next_x-next_y)<.0001f &&
            (blocked(a,u+sx,v) || blocked(a,u,v+sy))) return false;
        if (v == ty || (u != tx && next_x < next_y)) u += sx;
        else v += sy;
        if (blocked(a,u,v)) return false;
    }
    return true;
}

#include "refined_effects.h"

static bool prepare_atmosphere(App *a, const SceneCamera *camera, Atmosphere *field, struct Air air) {
    bool outside = a->map.sky_type != 255;
    bool open_air=outside && plane_patch(&a->map,(int)a->x,(int)a->y)>=0;
    if (open_air && air.enabled && effect(a,FX_FOG)) {
        float cover=a->level==24 ? .48f : a->level==11 ? .36f : a->level==26 ? .24f : .31f;
        field->ground=cover*(.59f+.41f*air.darkness+.18f*sinf(PI*air.darkness))*
                      (effect(a,FX_FOG)==1 ? .57f : 1);
        field->layered=air.full;
        field->drift_x=air.drift_x;
        field->drift_y=air.drift_y;
    }
    field->lighting = effect(a,FX_LIGHT);
    field->fog = outside ? effect(a,FX_FOG) : 0;
    field->volume = effect(a,FX_VOLUME);
    bool chambers=!outside && refined_option(a,FX_INTERIOR)==2 && air.full && air.moving;
    bool motes=open_air && air.moving && air.full && !a->hide_original_entities &&
        (a->level==11 || (a->level>=22 && a->level<=25));
    if (!(field->rain || field->wet || chambers || motes || field->lighting || field->fog || field->volume || field->edge || field->woods || field->drifting)) return false;
    double seconds = 0;
    if (a->animation) {
        AnimationClock clock = a->animation[a->level];
        seconds = clock.ticks*NPC_TICK_SECONDS+clock.remainder;
    }
    field->outside = outside;
    field->phase = (float)fmod(seconds*0.037,2);
    if (!a->hide_original_entities && (field->lighting || field->volume)) {
        double nearest[ATM_LIGHTS], dx = cos(camera->yaw), dy = sin(camera->yaw);
        for (unsigned i = 0; i < a->map.placement_count; ++i) {
            const GdPlacement *p = &a->map.placements[i];
            if (p->kind != GD_PLACEMENT_AUXILIARY || p->hidden || !p->in_bounds) continue;
            if (p->type_id != 39 && p->type_id != 41 && p->type_id != 144) continue;
            float x = p->x_fixed/65536.0f, y = p->y_fixed/65536.0f;
            double u = x-camera->x, v = y-camera->y, d = sqrt(u*u+v*v);
            if (d >= 10 || d <= 0.01 || u*dx+v*dy < -ATM_RADIUS) continue;
            unsigned slot = 0;
            while (slot < field->count && nearest[slot] <= d) ++slot;
            RayHit hit;
            /* The emitter vector and range start at the camera, set back from the party. */
            if (slot == ATM_LIGHTS || (air.enabled && !air.full && slot>=2) || (cast_ray_from(a,camera->x,camera->y,u/d,v/d,d,false,0,false,&hit)
                                      && hit.distance < d-0.001)) continue;
            if (field->count < (air.enabled && !air.full ? 2 : ATM_LIGHTS)) ++field->count;
            for (unsigned j = field->count-1; j > slot; --j) {
                field->lights[j] = field->lights[j-1];
                nearest[j] = nearest[j-1];
            }
            nearest[slot] = d;
            AtmosLight *l = &field->lights[slot];
            l->fire=p->type_id==144;
            l->forward = (float)(u*dx+v*dy);
            l->right = (float)(u*dy-v*dx);
            l->up = (p->type_id == 39 ? 1.18f : p->type_id == 41 ? 1.10f : 0.35f)-(float)camera->eye_height;
            double phase = seconds*6+p->record_offset;
            l->strength = (p->type_id == 41 ? 0.58f : 1.0f)*atm_unit((float)(10-d)*0.5f)
                        * (float)(1+0.055*sin(phase)+0.029*sin(1.64*phase));
            if (air.enabled && field->lighting) {
                /* Standing torch, candle, open camp fire. Reuse the same
                   camera ray, visible-cell mask and compact quadratic falloff. */
                double fuel=air.seconds*2.7+.13*p->record_offset;
                float wave=air.moving ? .087f*sin(fuel)+.053f*sin(2.73*fuel)+.038f*sin(4.09*fuel) : 0;
                float heat=p->type_id==144 ? 1.53f : p->type_id==41 ? .68f : 1.24f;
                l->strength=heat*(1+wave)*atm_unit((float)(10-d)*.5f);
            }
            if (!outside && refined_option(a,FX_INTERIOR)) {
                l->strength*=p->type_id==39 ? 1.045f : 1.14f;
                l->fire |= p->type_id==39;
            }
            l->x0 = (int)x-ATM_RADIUS;
            l->y0 = (int)y-ATM_RADIUS;
            if (field->lighting)
                for (int j = 0; j < ATM_CELLS; ++j)
                    for (int k = 0; k < ATM_CELLS; ++k)
                        l->visible[j][k] = light_cell(a,x,y,l->x0+k,l->y0+j,air.enabled);
        }
    }
    if (field->lighting && !a->hide_original_entities)
        weave_sources(a,camera,field,air);
    if (!outside && field->lighting && refined_option(a,FX_INTERIOR) &&
        (campaign_senses(&a->campaign,MAGE_LIGHT) || campaign_senses(&a->campaign,PRIEST_LIGHT)))
        local_source(a,camera,field,a->x,a->y,1.07f,.63f,0xffd9dcba);
    if (field->lighting && a->level==VISTANI_TAVERN_LEVEL && refined_option(a,FX_INTERIOR)) {
        /* Only the four original brick panels. Wall centres are solid,
           so project the light just outside the face seen by the party. */
        static const unsigned hearth[][3]={{8,7,1},{4,15,0},{16,25,0},{6,26,1}};
        for (unsigned i=0;i<SDL_arraysize(hearth);i++) {
            unsigned x=hearth[i][0],y=hearth[i][1],axis=hearth[i][2];
            if (x>=a->map.width || y>=a->map.height) continue;
            unsigned mat=a->map.cells[y*a->map.width+x]&63;
            if (a->map.materials[2*axis][mat]!=84) continue;
            float dx=camera->x-x-.5f, dy=camera->y-y-.5f;
            if (dx*dx+dy*dy>81) continue;
            float side=copysignf(.78f,axis ? dy : dx);
            float fuel=air.moving ? 1+.09f*sinf(air.seconds*6+i)+.05f*sinf(air.seconds*11+i) : 1;
            local_source(a,camera,field,x+.5f+(axis?0:side),y+.5f+(axis?side:0),
                         .30f,fuel*.95f,0xff8127);
        }
    }
    if (chambers && !a->hide_original_entities && a->level!=5 && field->count) motes=true;
    if (!field->rain && !field->wet && !motes && !(chambers && a->level==5) && !field->count && !field->fog && !(outside && field->volume) && !field->edge && !field->woods && !field->drifting) return false;
    if (!a->surface_depth && !a->depth_unavailable) {
        a->surface_depth = malloc(VIEW_W*VIEW_H*sizeof(*a->surface_depth));
        a->depth_unavailable = !a->surface_depth;
        if (a->depth_unavailable) SDL_Log("Scene effects disabled for this session: depth allocation failed");
    }
    field->particles=motes && a->surface_depth;
    return a->surface_depth != NULL;
}

#include "assassin_model.h"

/* Stable world-space scatter. Only borrow existing tree definitions.
   Ignore navigation records and never add decorative props to the map. */
static uint32_t grove_seed(uint32_t n) {
    n ^= n>>16; n *= 0x7feb352du; n ^= n>>15; n *= 0x846ca68bu;
    return n^(n>>16);
}

static const Woodland *active_woods(const App *a) {
    return a->level==24 && effect(a,FX_OUTDOORS)==2 ? &western_woods : woodland_for(a->level);
}

/* No extra trunks beside an entrance or inside a clearing around a building.
   Only render data depends on this test. */
static bool west_clearing(const App *a,int x,int y) {
    for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j)
        if (material(a,x+i,y+j) || gd_cell_event(&a->map,x+i,y+j)) return true;
    return false;
}

static bool grove_site(const App *a,const Woodland *region,bool enhanced,int x,int y,
                       uint32_t *id,double *wx,double *wy) {
    uint32_t seed=grove_seed((unsigned)(x+64)*997+(unsigned)(y+64));
    bool fringe=x<=2 || y<=2 || x>=(int)a->map.width-3 || y>=(int)a->map.height-3;
    /* Vary the density by copse. Keep the tree line nearly closed at
       the perimeter, with irregular gaps between stands inside it. */
    unsigned copse=grove_seed((unsigned)(x+64)/4*997+(unsigned)(y+64)/4);
    if (seed%100 >= (fringe ? region->fringe : region->density+copse%region->variation)) return false;
    if (enhanced && (plane_patch(&a->map,x,y)>0 || (fringe && gd_cell_event(&a->map,x,y)))) return false;
    if (enhanced && !fringe && (plane_patch(&a->map,x-1,y)>0 || plane_patch(&a->map,x+1,y)>0
        || plane_patch(&a->map,x,y-1)>0 || plane_patch(&a->map,x,y+1)>0)) return false;
    if (!fringe && (material(a,x,y) || gd_cell_event(&a->map,x,y))) return false;
    if (region==&western_woods && !fringe && west_clearing(a,x,y)) return false;
    *wx=x+.08+.84*((seed>>8)&255)/255.;
    *wy=y+.08+.84*((seed>>16)&255)/255.;
    *id=seed;
    return true;
}

static void bake_cover(WoodlandCache *w,const App *a,const Woodland *region) {
    memset(w->cover,0,sizeof w->cover);
    bool available[3]={false};
    for (unsigned i=0;i<a->map.placement_count;++i) {
        const GdPlacement *p=&a->map.placements[i];
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->hidden || !p->in_bounds) continue;
        for (int j=0;j<3;j++) if (p->type_id==region->trees[j]) {
            available[j]=true;
            crown(w,p->x_fixed>>12,p->y_fixed>>12,p->record_offset);
        }
    }
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        uint32_t id;
        double u,v;
        if (grove_site(a,region,true,x,y,&id,&u,&v) && available[(id>>24)%3])
            crown(w,(int)(16*u),(int)(16*v),id);
    }
    w->cover_ready=true;
}

static void grove_at(const App *a,const SceneCamera *camera,GdMap *grove,unsigned capacity) {
    const Woodland *region=active_woods(a);
    if (!region) return;
    bool enhanced=effect(a,FX_OUTDOORS)!=0;
    const GdPlacement *trees[3]={NULL,NULL,NULL};
    for (unsigned i=0;i<a->map.placement_count;++i) {
        const GdPlacement *p=&a->map.placements[i];
        if (p->kind!=GD_PLACEMENT_AUXILIARY || p->hidden) continue;
        for (unsigned j=0;j<3;++j) if (p->type_id==region->trees[j]) trees[j]=p;
    }
    double dx=cos(camera->yaw),dy=sin(camera->yaw);
    for (int x=(int)camera->x-19;x<=(int)camera->x+19;++x)
    for (int y=(int)camera->y-19;y<=(int)camera->y+19;++y) {
        uint32_t seed;
        double wx,wy;
        if (!grove_site(a,region,enhanced,x,y,&seed,&wx,&wy)) continue;
        double rx=wx-camera->x,ry=wy-camera->y;
        if (rx*rx+ry*ry>361 || rx*dx+ry*dy<.1 || fabs(ry*dx-rx*dy)>1.35*(rx*dx+ry*dy)+2) continue;
        const GdPlacement *p=trees[(seed>>24)%3];
        if (!p || grove->placement_count>=capacity) continue;
        GdPlacement *copy=&grove->placements[grove->placement_count++];
        *copy=*p;
        copy->record_offset=seed;
        copy->x_fixed=(uint32_t)(int32_t)(wx*65536);
        copy->y_fixed=(uint32_t)(int32_t)(wy*65536);
        copy->raw[10]=(uint8_t)(seed>>5)&7;
    }
}

enum { FOREST_WORKERS = 8, STRIP_HEIGHT = 12 };
typedef struct {
    const Atmosphere *field;
    const SceneCamera *camera;
    uint32_t *pixels;
    unsigned stride;
    const float *depth;
    SceneDrawRows draw;
    const void *frame;
} ForestRows;

typedef struct {
    SDL_Thread *thread;
    SDL_Semaphore *start, *done;
    struct ForestPool *pool;
} ForestWorker;

typedef struct ForestPool {
    ForestRows rows;
    ForestWorker workers[FOREST_WORKERS-1];
    SDL_AtomicInt next;
    bool stopping;
    MetalSprites *gpu;
    bool composited;
    const Environment *environment;
    const LevelColumn *columns;
    const SceneOccluder *occluders;
} ForestPool;

#include "barovia_roofs.h"
#include "valley_rain.h"

/* Arm once on the same scenery pulse as the sky. Pausing freezes the
   sample countdown. A level change clears it with the other effects. */
static void weather_audio(App *a,bool exploring) {
    Audio *audio=&a->audio;
    struct Thunder *t=&audio->thunder;
    midnight_sync(a);
    if (audio->bell.remaining) midnight_sound(a,false);
    if (audio->bell.ticks && audio->bell.detent &&
        (!exploring || a->level!=CHURCH_GROUNDS || !church_enabled(a) || effect(a,FX_AIR)==2))
        audio->bell.ticks=0;
    audio->rain_target=exploring ? valley_rain(a) : 0;
    t->active=exploring;
    if (!exploring) return;
    if (!audio->enabled || !audio->enhanced || audio->effects_muted || !audio->effects_volume ||
        !audio->rain_target || !effect(a,FX_LIGHTNING) || !effect(a,FX_SKY) || !effect(a,FX_MOTION)) {
        *t=(struct Thunder){0};
        return;
    }
    if (audio->rain_target<=.44f) { t->triggered=false; return; }
    if (!a->animation) return;
    AnimationClock clock=a->animation[a->level];
    double time=clock.ticks*NPC_TICK_SECONDS+clock.remainder;
    unsigned strike=0;
    double p=storm_phase(time,a->level,&strike);
    if (p<=0 || p>=.49) { t->triggered=false; return; }
    if (t->triggered) return;
    unsigned distance=sky_hash(strike+73*a->level,81);
    unsigned id=distance<60 ? 49 : distance<154 ? 42 : 43;
    *t=(struct Thunder){.triggered=true,.active=true};
    if (!audio_sample(&a->game,id,&t->roll)) return;
    t->delay=AUDIO_RATE*(125+distance*3/2)/100;
    t->gain=(unsigned)((id==49 ? 96 : 139)*(.98f-distance*.0015f)*
                       fminf(1,(audio->rain_target-.44f)*5));
}
#include "falling_motes.h"

static void draw_surfaces(const Environment *env, const SceneCamera *camera, uint32_t *pixels,
                          unsigned stride, const LevelColumn *columns, const SceneOccluder *occluders,
                          int first, int end) {
    if (camera->pitch) {
        PitchedRows rows = {env, camera, pixels, stride, first, end};
        render_pitched_rows(&rows);
    } else render_level_rows(env, camera, pixels, stride, columns, occluders, first, end);
    if (env->roofs) roof_rows(env, camera, pixels, stride, occluders, first, end);
}

/* Workers claim disjoint strips. A slow core never owns a fixed fraction
   of the horizon. Complete all passes on a strip while it is still hot. */
static void render_forest_rows(ForestPool *pool) {
    const ForestRows *rows = &pool->rows;
    unsigned height = rows->camera->height;
    for (;;) {
        unsigned first = SDL_AddAtomicInt(&pool->next, STRIP_HEIGHT);
        if (first >= height) break;
        unsigned end = first + STRIP_HEIGHT < height ? first + STRIP_HEIGHT : height;
        if (pool->environment)
            draw_surfaces(pool->environment, rows->camera, rows->pixels, rows->stride,
                          pool->columns, pool->occluders, first, end);
        if (rows->draw) rows->draw(rows->frame, first, end);
        if (rows->depth) atmosphere_apply(rows->field, rows->camera, rows->pixels, rows->stride,
                                          rows->depth, first, end);
    }
}

static int SDLCALL forest_worker(void *input) {
    ForestWorker *w = input;
    for (;;) {
        SDL_WaitSemaphore(w->start);
        if (w->pool->stopping) return 0;
        render_forest_rows(w->pool);
        SDL_SignalSemaphore(w->done);
    }
}

static ForestPool *start_forest(void) {
    ForestPool *pool = calloc(1, sizeof(*pool));
    if (!pool) return NULL;
    int cores = SDL_GetNumLogicalCPUCores();
    for (unsigned i = 0; i < FOREST_WORKERS-1; ++i) {
        ForestWorker *w = &pool->workers[i];
        if ((int)i+1 >= cores) break;
        w->pool = pool;
        w->start = SDL_CreateSemaphore(0);
        w->done = SDL_CreateSemaphore(0);
        if (w->start && w->done) w->thread = SDL_CreateThread(forest_worker, "forest rows", w);
    }
    return pool;
}

static void stop_forest(ForestPool *pool) {
    if (!pool) return;
    pool->stopping = true;
    for (unsigned i = 0; i < FOREST_WORKERS-1; ++i) {
        ForestWorker *w = &pool->workers[i];
        if (w->thread) {
            SDL_SignalSemaphore(w->start);
            SDL_WaitThread(w->thread, NULL);
        }
        if (w->start) SDL_DestroySemaphore(w->start);
        if (w->done) SDL_DestroySemaphore(w->done);
    }
    free(pool);
}

static void run_bands(ForestPool *pool) {
    SDL_SetAtomicInt(&pool->next, 0);
    for (unsigned i = 0; i < FOREST_WORKERS-1; ++i) {
        ForestWorker *w = &pool->workers[i];
        if (w->thread) SDL_SignalSemaphore(w->start);
    }
#ifdef MIST_METAL
    /* Overlap scalar projection/packing with the worker surface pass.
       The pitched depth plane is consumed only after the join. */
    if (pool->gpu && pool->environment && !metal_sprites_prepare(pool->gpu,pool->rows.frame))
        pool->gpu = NULL;
#endif
    render_forest_rows(pool);
    Uint64 wait_start=measuring_frame ? SDL_GetTicksNS() : 0;
    for (unsigned i = 0; i < FOREST_WORKERS-1; ++i) {
        ForestWorker *w = &pool->workers[i];
        if (w->thread) SDL_WaitSemaphore(w->done);
    }
    if (measuring_frame) measuring_frame->join+=SDL_GetTicksNS()-wait_start;
}

static void dispatch_forest(void *context, SceneDrawRows draw, const void *frame) {
    ForestPool *pool = context;
    pool->composited = false;
#ifdef MIST_METAL
    /* The GPU path splits the fused CPU pass at two explicit boundaries.
       Failed or oversized batches leave the surface intact for CPU replay. */
    if (pool->gpu && pool->environment && pool->rows.depth) {
        ForestRows *rows = &pool->rows;
        float *depth = pool->environment->surface_depth;
        rows->depth = NULL;
        rows->frame = frame;
        run_bands(pool);
        pool->environment = NULL;
        rows->depth = depth;
        pool->composited = pool->gpu && metal_sprites_draw(pool->gpu, rows->pixels, rows->stride,
                                              depth, rows->camera->width, rows->camera->height);
    }
#endif
    pool->rows.draw = pool->composited ? NULL : draw;
    pool->rows.frame = frame;
    run_bands(pool);
    /* No borrowed frame, camera or depth pointers survive the join. */
    pool->rows = (ForestRows){0};
    pool->environment = NULL;
    pool->gpu = NULL;
    pool->columns = NULL;
    pool->occluders = NULL;
}

#include "battle_magic.h"

static WoodlandCache *surface_cache(App *a,const Environment *env,const Woodland *p,bool ground,bool detail) {
    if (!a->woodland) a->woodland=calloc(1,sizeof *a->woodland);
    WoodlandCache *cache=a->woodland;
    if (!cache) return NULL;
    if (cache->profile!=p || cache->palette!=env->palette) {
        cache->profile=p;
        cache->palette=env->palette;
        cache->baked=cache->horizon_ready=false;
        for (unsigned i=0;i<p->count;++i) cache->material[i]=plane_for(a,p->planes[i]);
        if (p==&ivlis_rock) for (unsigned i=0;i<256;++i) {
            uint32_t c=env->palette[i];
            float l=.38f*((c>>16)&255)+.49f*((c>>8)&255)+.13f*(c&255);
            /* Keep cool mineral highlights. Let the original ochre and
               olive ramps show through more strongly in the midtones. */
            cache->rock[i]=sky_mix(c,wood_rgb(.86f*l,1.04f*l,1.17f*l),166);
            cache->growth[i]=ivlis_moss(i);
            /* Preserve the blue water animation over the rock. */
            cache->formations[i]=(c&255)>((c>>16)&255) ? c : sky_mix(c,cache->rock[i],202);
        }
        /* Quantize only the added weathering, preserving the DOS shade
           ramp underneath. Prepared once before dispatching render rows. */
        if (p==&ivlis_rock || p==&village_floor) for (unsigned i=0;i<256;++i) {
            uint32_t base=p==&ivlis_rock ? cache->rock[i] : env->palette[i];
            for (unsigned j=0;j<24;++j) {
                float k=.50f+j*.036f;
                cache->weather[j][i]=wood_rgb(((base>>16)&255)*k,((base>>8)&255)*k,
                                             (base&255)*(k+.055f));
                if (p==&ivlis_rock) cache->moss[j][i]=cache->growth[ivlis_tone(cache->weather[j][i])];
            }
        }
        if (!p->floor_only) for (unsigned i=0;i<256;++i) {
            uint32_t c=env->palette[i];
            float r=(c>>16)&255,g=(c>>8)&255,b=c&255;
            float w=p->warmth;
            cache->trees[i]=wood_rgb(.46f*r+g*.15f*w,.64f*g+w*(.23f*g+.19f*r),
                                     b*.61f+g*.16f);
        }
    }
    bool refined=effect(a,FX_OUTDOORS)==2;
    if (ground && (!cache->baked || cache->detailed!=detail || cache->refined!=refined)) {
        cache->refined=refined;
        bake_ground(cache,detail);
        cache->cover_ready=false;
        if (p==&village_floor && refined) {
            /* Exclude the whole eave cell. This overestimates shelter,
               including covered corners outside the current view. */
            memset(cache->sheltered,0,sizeof cache->sheltered);
            for (unsigned i=0;i<SDL_arraysize(village_wings);i++) {
                VillageWing w=village_wings[i];
                for (int j=w.y-1;j<=w.y+w.h;j++) for (int k=w.x-1;k<=w.x+w.w;k++)
                    if ((unsigned)j<128 && (unsigned)k<128) cache->sheltered[j][k]=1;
            }
        }
        /* Integrate nearby solid angles once at the grid corners. Give
           the first two courses of buildings the greatest weight. */
        if (p==&village_floor && refined)
            for (int y=0;y<=128;++y) for (int x=0;x<=128;++x) {
                unsigned cover=0;
                for (int j=-5;j<5;++j) for (int i=-5;i<5;++i)
                    if (material(a,x+i,y+j)) {
                        int d=i*(i+1)+j*(j+1);
                        cover+=d<7 ? 4 : d<21 ? 2 : 1;
                    }
                cache->enclosure[y][x]=(uint8_t)cover;
            }
    }
    if (p==&village_floor && env->detail && !cache->domestic_ready &&
        a->map.width==128 && a->map.height==128) {
        bake_domestic(cache,a);
        cache->domestic_ready=true;
    }
    return cache;
}

static void prepare_refined_floor(App *a, Environment *env) {
    if (effect(a,FX_OUTDOORS)!=2) return;
    const Woodland *p=a->level==5 && a->game.game_id==GD_STRAHD ? &ivlis_rock : a->map.sky_type==255 ? &stone_floor
        : a->level==11 ? &village_floor : &road_floor;
    if (p==&village_floor) {
        double f=a->campaign.hour_elapsed/CAMPAIGN_SECONDS_PER_HOUR;
        unsigned hour=a->campaign.hour;
        double dark=(1-f)*daylight_at(&a->game,hour)+f*daylight_at(&a->game,(hour+1)%24);
        env->village_dusk=(unsigned)lround(256*fmax(0,fmin(1,(dark-2)/8.)));
    }
    for (unsigned i=0;i<p->count;++i) {
        unsigned slot=p->planes[i];
        if (a->map.floor_slot!=(int)slot && !env->planes[slot]) continue;
        env->woodland=surface_cache(a,env,p,true,false);
        env->ground=env->woodland!=NULL;
        return;
    }
}

static void prepare_woodland(App *a,const SceneCamera *camera,Environment *env,Atmosphere *field) {
    const Woodland *p=active_woods(a);
    if (!p) return;
    field->woods=p->legacy_grove && !a->hide_original_entities;
    bool regional=effect(a,FX_OUTDOORS), detail=effect(a,FX_ROADSIDE);
    bool distant=effect(a,FX_DISTANT), motion=effect(a,FX_MOTION);
    if (!(regional || detail || distant || motion)) return;
    field->drifting=motion ? p : NULL;
    if (!(regional || detail || distant)) return;
    WoodlandCache *cache=surface_cache(a,env,p,regional || detail,detail);
    if (!cache) return;
    if ((env->sunless&(SUN_CANOPY|SUN_LITTER)) && !cache->cover_ready) bake_cover(cache,a,p);
    if (distant) prepare_horizon(cache,camera,&a->map,(unsigned)(field->night*256));
    env->ground=regional || detail;
    env->regional=regional;
    env->distant=distant;
    env->motion=motion;
    env->woodland=cache;
    if (regional) {
        field->region=p;
        field->woods=!a->hide_original_entities;
    }
}

/* Draw between accepted steps without moving the simulation, hit tests
   or saved actor. One original area has eight ambient records at most. */
static void wildlife_motion(const App *a,SceneWorkspace *workspace) {
    workspace->wildlife_count=0;
    if (a->hide_original_entities || a->classic_travel.discrete ||
        effect(a,FX_OUTDOORS)!=2 || !effect(a,FX_MOTION) ||
        a->game.game_id!=GD_STRAHD || !a->campaign.active) return;
    const NpcArea *area=active_npcs(a);
    if (!area) return;
    double fraction=fmin(1,area->elapsed/NPC_TICK_SECONDS);
    for (unsigned i=0;i<area->count && workspace->wildlife_count<SDL_arraysize(workspace->wildlife);i++) {
        const NpcActor *actor=area->actors+i;
        unsigned tick=actor->wildlife_tick;
        if (!tick || tick==UINT8_MAX || actor->def.initial_flags!=4) continue;
        const GdPlacement *p=a->map.placements+i;
        if (!p->in_bounds || p->hidden || tick>wildlife_lifetime(p->type_id)) continue;
        WildlifeView *view=&workspace->wildlife[workspace->wildlife_count++];
        *view=(WildlifeView){.slot=i,.pose=*p};
        int dx,dy;
        encounter_vector(actor->heading,0x5000,false,&dx,&dy);
        if (p->type_id!=81) {
            /* The rat stays on the floor. Bat altitude and wing motion
               are already in the original 128-row sprite canvas. */
            if (tick==1) continue;
            double x=(p->x_fixed-(double)dx)/65536, y=(p->y_fixed-(double)dy)/65536;
            if (map_walkable(&a->map,a->door_open,x,y,false)) {
                view->pose.x_fixed=(uint32_t)llround(p->x_fixed-dx*(1-fraction));
                view->pose.y_fixed=(uint32_t)llround(p->y_fixed-dy*(1-fraction));
            }
            continue;
        }
        /* RES3 has a descending-size tail followed by the spread-wing
           launch. Put the launch first, then follow the receding silhouette.
           Interpolate the painted centres in canvas pixels between poses. */
        static const struct { int offset,x,y; } flight[]={
            {0,-1,114},{1,-1,116},{12,-1,113},{13,-1,114},{14,-1,113},
            {15,-6,104},{16,-10,86},{17,-13,75},{18,-19,62},{2,-10,54},
            {3,-6,42},{4,0,38},{5,6,35},{6,8,29},{7,6,23},{8,5,17},
            {9,3,9},{10,1,3},{11,0,2}
        };
        unsigned j=tick-1, next=tick<SDL_arraysize(flight) ? tick : j;
        view->pose.frame_offset=(uint16_t)flight[j].offset;
        if (j<4) continue;
        view->right=(flight[next].x-flight[j].x)*fraction;
        view->up=(flight[j].y-flight[next].y)*fraction;
        /* Follow the placement heading only while the whole footprint
           fits. The original art completes the climb in a tight space. */
        double t=(j-4+fraction)/15, steps=5*t*t*(2-t);
        for (unsigned k=0;k<5 && k<steps;k++) {
            double x=p->x_fixed+dx*(k+1.),y=p->y_fixed+dy*(k+1.);
            if (!map_walkable(&a->map,a->door_open,x/65536,y/65536,false)) break;
            double d=fmin(steps,k+1.);
            view->pose.x_fixed=(uint32_t)llround(p->x_fixed+dx*d);
            view->pose.y_fixed=(uint32_t)llround(p->y_fixed+dy*d);
        }
    }
}

static void render_world_to(App *a, uint32_t *frame, unsigned stride, Viewport view, bool double_scanlines) {
    Uint64 world_start=measuring_frame ? SDL_GetTicksNS() : 0;
    SceneCamera camera = viewport_camera(a, view, double_scanlines);
    bool landmark=a->campaign.active && a->game.game_id==GD_STRAHD &&
        (a->level==24 || ((a->level==CHURCH_GROUNDS || a->level==8) && church_enabled(a))) &&
        effect(a,FX_OUTDOORS)==2 && effect(a,FX_ROOFS);
    if ((a->pitch || landmark) && !a->wall_depth) {
        a->wall_depth = malloc(VIEW_W*VIEW_H*sizeof(*a->wall_depth));
        if (!a->wall_depth) camera.pitch = 0;
    }
    uint32_t *pixels = frame + view.y*stride + view.x;
    SceneOccluder occluders[VIEW_W];
    Environment environment = {0};
    prepare_environment(a, &environment);
    environment.sunless=sunless_mask(a,&environment);
    environment.decay=decay_mask(a,&environment);
    if ((environment.decay&SUN_CANOPY) && environment.air.moving)
        environment.sway=5*sinf(environment.air.seconds*.93f)*environment.air.breeze;
    environment.air.dust=(environment.sunless & ~environment.region_reduced & (SUN_CHAPEL|SUN_VAULT)) &&
        environment.air.moving && effect(a,FX_INTERIOR)==0 && !party_in_combat(a);
    if (a->campaign.active && a->profile==PROFILE_ENHANCED && !active_woods(a))
        prepare_refined_floor(a,&environment);
    if (environment.soil && camera.pitch) church_clearance(a->soil,a,&camera);
    if (landmark && a->wall_depth) {
        double dusk=environment.air.enabled ? environment.air.darkness :
            atm_unit((daylight_at(&a->game,a->campaign.hour)-2.f)/8);
        RoofFrame *roof=prepare_roofs(a,&camera,(unsigned)(dusk*256),&environment.air);
        if (roof && roof->count) environment.roofs=roof;
    } else if (a->campaign.active && a->game.game_id==GD_STRAHD && a->level==11 && effect(a,FX_ROOFS))
        environment.roofs = prepare_roofs(a, &camera, environment.village_dusk,&environment.air);
    Atmosphere field = {0};
    float edges[VIEW_W]={0}, boundaries[VIEW_W];
    field.veils=refined_option(a,FX_MISTS);
    field.taper_boundary=environment.forgotten;
    field.veil_time=environment.air.moving ? fmod(environment.air.seconds*.024,4) : 0;
    GdPlacement trees[512];
    GdMap grove={.placements=trees};
    if (a->campaign.active && a->profile==PROFILE_ENHANCED && a->map.sky_type!=255) {
        double dx=cos(camera.yaw),dy=sin(camera.yaw);
        field.night=atm_unit((daylight_at(&a->game,a->campaign.hour)-2.f)/8);
        prepare_woodland(a,&camera,&environment,&field);
        if (camera.pitch && (environment.regional || environment.church) && a->game.game_id==GD_STRAHD)
            environment.clear_radius=woodland_clearance(a,&camera);
        if (environment.regional) memset(boundaries,0,sizeof boundaries);
        if (field.woods) grove_at(a,&camera,&grove,sizeof trees/sizeof *trees);
        for (unsigned x=0;x<camera.width;++x) {
            double u=(x+.5-camera.width*.5)/camera.focal;
            RayHit hit;
            if (!cast_ray_from(a,camera.x,camera.y,dx+dy*u,dy-dx*u,32,false,0,false,&hit)) continue;
            unsigned tex=a->map.materials[0][hit.material];
            if (environment.regional && (tex==147 || (tex>=0x242 && tex<=0x247)))
                boundaries[x]=(float)hit.distance;
            /* 147 is also used at valid exits. Only the closed perimeter
               of the initial pursuit has the ordinary forest screen. */
            if (field.veils && tex==147 && a->level==22 && hit.door<0 &&
                !gd_cell_event(&a->map,hit.x,hit.y)) {
                edges[x]=-(float)hit.distance;
                field.edge=edges;
            }
            if (tex>=0x242 && tex<=0x247) {
                edges[x]=(float)hit.distance;
                field.edge=edges;
            }
        }
    }
    if (a->map.sky_type==255) environment.interior=refined_option(a,FX_INTERIOR);
    environment.duchy=(environment.detail && environment.woodland) ||
        (environment.interior==2 && (a->level==21 ||
          (a->level==7 && (environment.sunless&SUN_VAULT) && !(environment.region_reduced&SUN_VAULT))));
    if (environment.duchy) duchy_prepare();
    if (a->level==0 && environment.interior==2 && (environment.decay&SUN_CHAPEL)) {
        if (!a->luna) a->luna=luna_build();
        environment.luna=a->luna;
        environment.wick=environment.air.moving ? (unsigned)(environment.air.seconds*9)&3u : 0;
        if (a->luna && camera.x>=5 && camera.x<22 && camera.y>=7 && camera.y<39) {
            if (!a->wall_depth) a->wall_depth=malloc(VIEW_W*VIEW_H*sizeof(*a->wall_depth));
            if (a->wall_depth) {
                RoofFrame *barrel=luna_vault(a,&camera);
                if (barrel && barrel->count) { environment.roofs=barrel; landmark=true; }
            }
        }
    }
    if (environment.interior && a->level==VISTANI_TAVERN_LEVEL) {
        float t=environment.air.moving ? environment.air.seconds : 0;
        for (int i=0;i<64;i++) {
            float envelope=fmaxf(0,1-fabsf(i-31.5f)/23);
            environment.flame[i]=sqrtf(envelope)*(30+11*sinf(i*.67f+2*sinf(t*3+i*.06f))+
                5*sinf(i*1.41f-t*6)+3*sinf(t*11+i*.32f));
        }
    }
    valley_weather(a,&environment,&field);
    if (environment.church) {
        environment.paving_wet=field.wet;
        field.ground*=1+.79f*field.night+.42f*field.wet;
        if (environment.soil && environment.soil->yard && a->level==8)
            field.ground*=1+.14f*field.night+.07f*field.wet;
    }
    if (environment.sunless&SUN_PAVING)
        environment.paving_wet=field.wet*((environment.region_reduced&SUN_PAVING) ? .55f : 1.f);
    if (prepare_atmosphere(a,&camera,&field,environment.air)) environment.surface_depth = a->surface_depth;
    if (environment.church && environment.surface_depth) {
        if (a->level==CHURCH_GROUNDS && field.lighting && environment.air.darkness>.5f)
            local_source(a,&camera,&field,23.5f,47.26f,1.2f,.43f*environment.air.darkness,0xad7241);
    }
    field.fall=environment.decay&(SUN_LITTER|SUN_ASH);
    if ((field.fall&SUN_ASH) && environment.air.moving && environment.surface_depth &&
        !a->hide_original_entities) field.particles=true;
    if (field.ground && (environment.decay&(SUN_ASH|SUN_CANOPY)))
        field.ground*=environment.decay&SUN_ASH ? 2.45f : 1.65f;
    if ((environment.decay&SUN_VAULT) && (a->level==6 || a->level==7) &&
        field.volume && effect(a,FX_FOG) && environment.surface_depth) {
        field.ground=.13f*field.volume*effect(a,FX_FOG);
        field.drift_x=environment.air.drift_x*.35f;
        field.drift_y=environment.air.drift_y*.35f;
    }
    if (field.lighting && (environment.decay&(SUN_CHAPEL|SUN_VAULT))) {
        for (unsigned j=0;j<field.count;j++)
            if (!field.lights[j].hue) field.lights[j].strength*=1.31f;
        /* The small south-facing blue arch above the Old Church candle.
           Restrict scattering to the surveyed recess, in sight of the pane. */
        if (a->level==1 && field.volume && camera.y>6 && camera.y<12 && fabs(camera.x-23.5)<4) {
            RayHit pane;
            if (cast_ray_from(a,camera.x,camera.y,23.5-camera.x,5.99-camera.y,1,false,0,false,&pane)
                && pane.x==23 && pane.y==5 && pane.side && pane.door<0 && !pane.variant &&
                a->map.materials[3][pane.material]==68) {
                environment.daybeam=field.daybeam=(1-environment.air.darkness)*field.volume*.45f;
                beam_span(&field,&camera);
            }
        }
    }
    if (environment.motion) environment.drift=.5f-.5f*cosf(field.phase*PI);
    a->gpu_frame = false;
    LevelColumn columns[VIEW_W];
    if (!camera.pitch) prepare_columns(&environment, &camera, columns, occluders);
    bool sprites = a->scene.object_count || (!a->hide_original_entities && a->map.placement_count);
    /* The level village also shades roofs, terrain and atmosphere without any local lights. */
    bool village_rows = a->campaign.active && a->game.game_id == GD_STRAHD &&
                        a->level == 11 && environment.roofs;
    /* Full-size fog/volume and refined terrain cost a pass even with no
       nearby lights. Reuse prepared frame state without a visibility scan. */
    bool shaded_rows = a->campaign.active && a->game.game_id == GD_STRAHD &&
                       camera.width >= 768 && camera.height >= 384 &&
                       ((field.outside && (field.fog || field.volume)) || environment.ground);
    bool parallel = sprites && a->profile == PROFILE_ENHANCED &&
                    (grove.placement_count || camera.pitch || field.count || environment.church ||
                     village_rows || shaded_rows);
    if (parallel && !a->forest) a->forest = start_forest();
    if (measuring_frame) {
        measuring_frame->participants=1;
        if (parallel && a->forest)
            for (unsigned i=0;i<FOREST_WORKERS-1;++i)
                if (a->forest->workers[i].thread) ++measuring_frame->participants;
        measuring_frame->lights=field.count;
        measuring_frame->rain=(unsigned)(field.rain*100+.5f);
        measuring_frame->x=camera.x; measuring_frame->y=camera.y;
        measuring_frame->yaw=camera.yaw; measuring_frame->pitch=camera.pitch;
        const NpcArea *area=active_npcs(a);
        if (area) for (unsigned i=0;i<area->count && i<a->map.placement_count;++i)
            if (live_npc_target(a,i)) ++measuring_frame->hostiles;
    }
    if (!parallel || !a->forest)
        draw_surfaces(&environment, &camera, pixels, stride, columns, occluders, 0, camera.height);
    if (sprites) {
        GdPlacement missile={.type_id=(uint16_t)a->shot.type,.kind=GD_PLACEMENT_OBJECT,.in_bounds=true,
            .x_fixed=(uint32_t)(a->shot.x*65536),.y_fixed=(uint32_t)(a->shot.y*65536)};
        a->scene_workspace.churchyard=environment.soil && environment.soil->yard ?
            environment.soil->orchard+(environment.soil->polish ? 4u : 0u) : 0;
        bool historical=a->profile==PROFILE_CLASSIC && a->game.game_id==GD_STRAHD;
        a->scene_workspace.sprite_cutoff=historical ? dos_cutoff(a->map.sprite_cutoff,a->dos.bytes[DOS_RANGE]) : 0;
        a->scene_workspace.directional_items=historical;
        a->scene_workspace.span_dither=historical && !a->dos.bytes[DOS_DITHER];
        a->scene_workspace.sense_enemies=campaign_senses(&a->campaign,SENSE_ENEMIES);
        a->scene_workspace.sense_magic=campaign_senses(&a->campaign,SENSE_MAGIC);
        a->scene_workspace.sense_undead=campaign_senses(&a->campaign,SENSE_UNDEAD);
        if (environment.gothic && !a->checked_sign) {
            a->checked_sign=true;
            gd_barovia_sign(&a->game,1,&a->village_sign);
            gd_barovia_sign(&a->game,5,&a->inn_sign);
            gd_barovia_sign(&a->game,7,&a->warehouse_sign);
        }
        a->scene_workspace.village_sign=environment.gothic ? a->village_sign : NULL;
        a->scene_workspace.canopy_shade=a->game.game_id==GD_STRAHD && a->level==24
            && effect(a,FX_OUTDOORS)==2 ? (unsigned)(7*field.night+.5f) : 0;
        a->scene_workspace.enhanced_light=a->profile==PROFILE_ENHANCED;
        wildlife_motion(a,&a->scene_workspace);
        a->scene_workspace.spectral_light=effect(a,FX_LIGHT)!=0;
        a->scene_workspace.creature_detail=refined_option(a,FX_CREATURE);
        a->scene_workspace.encounter=a->scene_workspace.creature_detail ? active_npcs(a) : NULL;
        a->scene_workspace.aura_phase=(unsigned)a->campaign.combat_tick*2;
        a->scene_workspace.missile=a->shot.type ? &missile : NULL;
        const struct Air *air=&environment.air;
        a->scene_workspace.breeze=air->moving && air->full ?
            air->breeze*(sin(camera.yaw)-air->cross*cos(camera.yaw)) : 0;
        a->scene_workspace.wind_time=air->seconds;
        a->scene_workspace.grove=grove.placement_count ? &grove : NULL;
        if (environment.woodland && environment.woodland->profile==&ivlis_rock)
            a->scene_workspace.formation_palette=environment.woodland->formations;
        if (environment.regional) {
            const WoodlandCache *w=environment.woodland;
            a->scene_workspace.grove_palette=w->trees;
            a->scene_workspace.grove_scale=w->profile->scale;
            a->scene_workspace.grove_opacity=w->profile->opacity;
        }
        a->scene_workspace.mist_edge=environment.regional ? boundaries : edges;
        a->scene_workspace.replacement = assassin_view(a);
        a->scene_workspace.placement = a->campaign.assassin;
        if (parallel && a->forest) {
            if (grove.placement_count) a->forest->gpu = a->gpu;
            a->forest->environment = &environment;
            a->forest->columns = columns;
            a->forest->occluders = occluders;
            a->forest->rows = (ForestRows){&field, &camera, pixels, stride, environment.surface_depth, NULL, NULL};
            a->scene_workspace.dispatch = dispatch_forest;
            a->scene_workspace.context = a->forest;
        }
        Uint64 scene_start=measuring_frame ? SDL_GetTicksNS() : 0;
        scene_draw_frame(&a->scene,a->level,&camera,pixels,stride,
                   camera.pitch ? NULL : occluders, (camera.pitch || (landmark && environment.roofs)) ? a->wall_depth : NULL,
                   &a->game,a->hide_original_entities ? NULL : &a->map,a->palette,environment.light,
                   &a->scene_workspace,environment.surface_depth);
        if (measuring_frame) measuring_frame->scene+=SDL_GetTicksNS()-scene_start;
        if (a->scene_workspace.dispatch) {
            a->gpu_frame = a->forest->composited;
            a->scene_workspace.dispatch = NULL;
            a->scene_workspace.context = NULL;
            environment.surface_depth = NULL; /* Already shaded by the row workers. */
        }
        a->scene_workspace.churchyard=0;
        a->scene_workspace.encounter=NULL;
        a->scene_workspace.creature_detail=0;
        a->scene_workspace.wildlife_count=0;
        a->scene_workspace.missile=NULL;
        a->scene_workspace.breeze=a->scene_workspace.wind_time=0;
        a->scene_workspace.village_sign=NULL;
        a->scene_workspace.canopy_shade=0;
        a->scene_workspace.grove=NULL;
        a->scene_workspace.grove_palette=NULL;
        a->scene_workspace.formation_palette=NULL;
        a->scene_workspace.mist_edge=NULL;
    }
    if (environment.surface_depth) atmosphere_apply(&field,&camera,pixels,stride,environment.surface_depth,0,camera.height);
    if (field.rain && environment.air.moving && a->surface_depth)
        rain_streaks(a,&environment,&field,&camera,pixels,stride);
    if (environment.interior==2 && a->level==5 && environment.air.moving && environment.air.full &&
        a->surface_depth && !a->hide_original_entities)
        ceiling_drips(a,&camera,pixels,stride,environment.air.seconds,environment.sunless & ~environment.region_reduced & SUN_SEEP,environment.decay&SUN_SEEP);
    if (field.particles && a->surface_depth)
        drifting_motes(a,&environment.air,&camera,&field,pixels,stride);
    Strike strike=a->strike;
    if (strike.duration && a->profile==PROFILE_ENHANCED && !double_scanlines
        && !a->hide_original_entities && strike.target<a->map.placement_count
        && a->dialogue.stage==DIALOGUE_CLOSED) {
        StrikeCanvas canvas={pixels,stride,camera.width,camera.height,0,0,0,strike.left ? -1 : 1};
        if (scene_impact(&a->game,&a->map.placements[strike.target],&camera,
                         &canvas.x,&canvas.y,&canvas.scale))
            draw_strike(canvas,strike);
    }
    if (a->campaign.active && a->profile==PROFILE_ENHANCED && !double_scanlines
        && !a->hide_original_entities && a->dialogue.stage==DIALOGUE_CLOSED)
        render_battle_magic(a,(StrikeCanvas){pixels,stride,camera.width,camera.height,0,0,1,1},&camera);
    else if (a->campaign.active && a->profile==PROFILE_CLASSIC && double_scanlines
        && a->level==7 && a->trap.count && !a->hide_original_entities && a->dialogue.stage==DIALOGUE_CLOSED)
        render_flights(a,(StrikeCanvas){pixels,stride,camera.width,camera.height,0,0,1,1},&camera,0,true);
    SpellFx fx=a->spell_fx;
    if (fx.duration && campaign_aimed_spell(fx.spell) && a->profile==PROFILE_ENHANCED
        && !double_scanlines && !a->hide_original_entities && fx.target<a->map.placement_count
        && a->dialogue.stage==DIALOGUE_CLOSED) {
        StrikeCanvas canvas={pixels,stride,camera.width,camera.height,0,0,0,1};
        if (scene_impact(&a->game,&a->map.placements[fx.target],&camera,&canvas.x,&canvas.y,&canvas.scale))
        {
            /* A physical missile has already flown. Only the contact remains. */
            if (campaign_missile_kind(fx.spell)>=0 && refined_option(a,FX_WEAVE))
                fx.age=.62*fx.duration+.38*fx.age;
            spell_impact(canvas,fx);
            if (refined_option(a,FX_WEAVE)==2 && effect(a,FX_MOTION) && !fx.immune &&
                !a->map.placements[fx.target].hidden)
                weave_sparks(canvas,fx);
        }
        if (fx.spell==SPELL_ICE_STORM) for (unsigned j=0;j<a->storm_count;++j) {
            unsigned index=a->storm_hits[j];
            if (index<a->map.placement_count &&
                scene_impact(&a->game,&a->map.placements[index],&camera,&canvas.x,&canvas.y,&canvas.scale))
                spell_impact(canvas,fx);
        }
    }
    unsigned preset = effect(a, FX_CRT);
    if (preset) crt_present(pixels,stride,camera.width,camera.height,preset,effect(a,FX_VIGNETTE),
                            a->crt_fractional,a->crt_reduced);
    if (measuring_frame) measuring_frame->world+=SDL_GetTicksNS()-world_start;
}

static void render_world(App *a) {
    render_world_to(a, a->frame, SCREEN_W, world_viewport(a), false);
}

static void render_map(App *a, bool small) {
    Viewport view = small ? world_viewport(a) : (Viewport){VIEW_X, VIEW_Y, VIEW_W, VIEW_H};
    int scale = small ? 3 : (int)fmin((VIEW_W-64)/(double)a->map.width, (VIEW_H-36)/(double)a->map.height);
    if (scale < 1) scale = 1;
    int w = (int)a->map.width*scale, h = (int)a->map.height*scale;
    int ox = small ? view.x+view.w-w-16 : view.x+(view.w-w)/2;
    int oy = small ? view.y+16 : view.y+(view.h-h)/2;
    if (small && (w > 340 || h > 300)) return;
    box(a, ox-8, oy-8, w+16, h+16, 0xff11151du);
    for (unsigned y = 0; y < a->map.height; ++y) {
        for (unsigned x = 0; x < a->map.width; ++x) {
            unsigned value = material(a, (int)x, (int)y);
            uint32_t c = value ? 0xff888171u : 0xff242b38u;
            if (a->map.cells[y*a->map.width+x] & 0x80) c = 0xff9e7456u;
            int door = active_door(a, (int)x, (int)y);
            if (door >= 0 && a->door_open && a->door_open[door] >= 1) c = 0xff36594fu;
            box(a, ox+x*scale, oy+y*scale, scale > 2 ? scale-1 : scale, scale > 2 ? scale-1 : scale, c);
        }
    }
    int px = ox+(int)(a->x*scale), py = oy+(int)(a->y*scale);
    box(a, px-2, py-2, 5, 5, 0xffe6b96du);
    for (int i = 0; i < 10; ++i)
        box(a, px+(int)(cos(a->yaw)*i), py+(int)(sin(a->yaw)*i), 2, 2, 0xffe6b96du);
}

static bool load_art(App *a) {
    free(a->art); a->art = NULL;
    return gd_decode_image(&a->game, a->image, &a->art, &a->art_w, &a->art_h);
}

static void render_art(App *a) {
    if (!a->art && !load_art(a)) return;
    double scale = fmin((VIEW_W-32)/(double)a->art_w, (VIEW_H-32)/(double)a->art_h);
    int w = (int)(a->art_w*scale), h = (int)(a->art_h*scale);
    int ox = VIEW_X+(VIEW_W-w)/2, oy = VIEW_Y+(VIEW_H-h)/2;
    for (int y = 0; y < h; ++y) {
        unsigned sy = (unsigned)(y/scale);
        for (int x = 0; x < w; ++x) {
            unsigned sx = (unsigned)(x/scale);
            uint8_t index = a->art[sy*a->art_w+sx];
            a->frame[(oy+y)*SCREEN_W+ox+x] = a->game.palettes[a->palette][index];
        }
    }
}

enum { INVENTORY_PANEL_WIDTH = 80, INVENTORY_ACTION_X = 178, INVENTORY_ACTION_RIGHT = 306,
       INVENTORY_COLUMNS = 2, INVENTORY_PAGE_Y = 15, INVENTORY_PAGE_H = 9 };

/* Keep both original panels and the action column. Selection and cursor
   transactions use absolute member indices across page switches. */
static unsigned inventory_first(const App *a) {
    return a->profile==PROFILE_CLASSIC ? 0 : a->inventory_member / INVENTORY_COLUMNS * INVENTORY_COLUMNS;
}

static int inventory_member_at(const App *a, float x) {
    if (x < 0 || x >= (a->profile==PROFILE_CLASSIC ? SCREEN_W : INVENTORY_COLUMNS*INVENTORY_PANEL_WIDTH*HUD_SCALE)) return -1;
    unsigned member = inventory_first(a)+(unsigned)x/(INVENTORY_PANEL_WIDTH*HUD_SCALE);
    return member < campaign_size(&a->campaign) ? (int)member : -1;
}

static bool inventory_page_at(App *a, float x, float y) {
    if (a->profile==PROFILE_CLASSIC || campaign_size(&a->campaign)<=INVENTORY_COLUMNS
        || x<INVENTORY_ACTION_X*HUD_SCALE || x>=INVENTORY_ACTION_RIGHT*HUD_SCALE
        || y<INVENTORY_PAGE_Y*HUD_SCALE || y>=(INVENTORY_PAGE_Y+INVENTORY_PAGE_H)*HUD_SCALE) return false;
    a->inventory_member=x<(INVENTORY_ACTION_X+INVENTORY_ACTION_RIGHT)*HUD_SCALE/2 ? 0 : INVENTORY_COLUMNS;
    return true;
}

static void stat_text(App *a, unsigned id, char *out, size_t size, const char *fallback) {
    if (gd_text(&a->game, id, out, size)) return;
    a->game.error[0] = '\0';
    snprintf(out, size, "%s", fallback);
}

static bool classic_font_ready(App *a);

/* Use the original VGA glyph mask on the higher-resolution panel canvas. */
static void panel_text(App *a,int x,int y,int width,int height,const char *s,uint32_t ink,bool centre) {
    if (!classic_font_ready(a) || width<=0) return;
    Wall *f=&a->classic_font;
    unsigned span=0;
    for (const unsigned char *t=(const unsigned char *)s;*t;t++)
        if (*t<128) span+=a->classic_widths[*t];
    if (!span) return;
    int wide=(int)span*height*5/(3*f->height);
    if (wide>width) wide=width;
    if (centre) x+=(width-wide)/2;
    int pen=0;
    for (const unsigned char *t=(const unsigned char *)s;*t;t++) {
        if (*t>=128) continue;
        int left=pen*wide/span;
        pen+=a->classic_widths[*t];
        int right=pen*wide/span;
        const uint8_t *glyph=f->pixels+*t*f->width*f->height;
        for (int j=0;j<height;j++) for (int i=left;i<right;i++) {
            unsigned u=(i-left)*a->classic_widths[*t]/(right-left);
            if (u<f->width && (unsigned)(x+i)<SCREEN_W && (unsigned)(y+j)<SCREEN_H &&
                glyph[j*f->height/height*f->width+u]!=a->classic_transparent)
                a->frame[(y+j)*SCREEN_W+x+i]=ink;
        }
    }
}

static void centered_stat(App *a, int x, int y, const char *value, uint32_t color) {
    if (a->profile==PROFILE_ENHANCED) {
        reading(a,x+8,y-2,224,18,1,value,y>=386 && y<430 ? 0xffffecd0u : 0xff25191bu);
        return;
    }
    panel_text(a,x+6,y,228,18,value,color,true);
}

#include "beast_faces.h"

/* Resolve only live party tiles. Keep the HUD cache owned by hud_load:
   swaps and the chapel replace those pointers, and dialogue may need them. */
static const uint8_t *live_face(const App *a, unsigned slot) {
    const CampaignMember *pc = &a->campaign.party[slot];
    const uint8_t *original = a->hud.portraits[slot];
    if (!pc->form || !original || !a->game.druid_mode || a->game.game_id != GD_STRAHD
        || a->profile != PROFILE_ENHANCED || !a->campaign.active || a->campaign.companion[slot]
        || !druid(pc) || pc->form > ADDER_SHAPE || !campaign_participates(pc)
        || (unsigned)pc->portrait_offset >= 2*PORTRAIT_SEX_STRIDE)
        return original;
    return beast_faces[pc->form - WOLF_SHAPE];
}

/* A 48x80 DOS face is square after the 320x400 to 4:3 VGA stretch.
   Fit all source columns beside the meter. Keep the original panel
   coordinates for overlays, selection, inventory and pointer handling. */
static void enhanced_face(App *a, const uint8_t *face, const uint32_t *palette,
                          int left, int top, int width, const CampaignMember *status) {
    if (!face) return;
    enum { SIDE=HUD_PORTRAIT_H*HUD_SCALE };
    static const uint32_t stone[]={0xff413f40u,0xff858284u,0xff676567u,
                                   0xff565456u,0xff383536u,0xff171517u};
    int margin=(width-SIDE)/2;
    bool gray=status && !campaign_can_act(status);
    for (int j=0;j<SIDE;++j) {
        uint32_t *dst=a->frame+(top+j)*SCREEN_W+left;
        for (int i=0;i<margin;++i)
            dst[i]=dst[width-1-i]=stone[i<6 ? i : 5];
        int row=(2*j+1)*HUD_PORTRAIT_H/SIDE;
        for (int i=0;i<SIDE;++i) {
            unsigned col=(2*i+1)*HUD_PORTRAIT_W/(2*SIDE);
            uint32_t rgb=palette[face[row*HUD_PORTRAIT_W+col]];
            if (status && status->conditions && (i<2 || j<2 || i>=SIDE-2 || j>=SIDE-2))
                rgb=palette[0x53];
            if (gray) {
                unsigned luma=((rgb>>16&255)*3+(rgb>>8&255)*6+(rgb&255))/10;
                rgb=palette[8+luma*17/256];
            }
            dst[margin+i]=rgb;
        }
    }
}

static void render_character_sheet(App *a,const Campaign *party,unsigned member) {
    static const char *abbreviations[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    const CampaignMember *pc = &party->party[member];
    const uint32_t *palette = a->game.palettes[a->palette];
    int x = (int)(a->profile==PROFILE_CLASSIC ? member : member%INVENTORY_COLUMNS)*INVENTORY_PANEL_WIDTH*HUD_SCALE;
    char value[64], race[20], sex[12], classes[PARTY_CLASSES][16];
    char title[sizeof(classes)] = "", levels[20] = "LEVEL ";
    for (unsigned slot = 0; slot < PARTY_CLASSES; ++slot) {
        if (!pc->levels[slot]) continue;
        if (druid(pc)) strcpy(classes[slot],"DRUID");
        else if (bard(pc)) strcpy(classes[slot],"BARD");
        else stat_text(a, 0x15+pc->classes[slot], classes[slot], sizeof(classes[slot]), "CLASS");
        size_t used = strlen(title);
        snprintf(title+used, sizeof(title)-used, "%s%s", slot ? "/" : "", classes[slot]);
        used = strlen(levels);
        snprintf(levels+used, sizeof(levels)-used, "%s%u", slot ? "/" : "", pc->levels[slot]);
    }
    centered_stat(a, x, 181, title, palette[27]);
    centered_stat(a, x, 201, levels, palette[27]);
    stat_text(a, 0x1d+pc->alignment, value, sizeof(value), "");
    centered_stat(a, x, 221, value, palette[27]);
    stat_text(a, 0xf+pc->race, race, sizeof(race), "");
    stat_text(a, 0x1b+pc->sex, sex, sizeof(sex), "");
    snprintf(value, sizeof(value), "%s %s", race, sex);
    centered_stat(a, x, 241, value, palette[27]);
    label(a, x+48*HUD_SCALE-18, 258, "NOW", 1, palette[27]);
    label(a, x+70*HUD_SCALE-24, 258, "BASE", 1, palette[27]);
    for (unsigned attr = 0; attr < ATTRIBUTES; ++attr) {
        int y = (92+(int)attr*6)*HUD_SCALE;
        stat_text(a, 0x2f+attr, value, sizeof(value), abbreviations[attr]);
        if (a->profile==PROFILE_ENHANCED) reading(a,x+24,y-1,62,17,0,abbreviations[attr],0xffffecd0u);
        else label(a, x+12*HUD_SCALE, y, value, 2, palette[27]);
        unsigned stat = attr==DEXTERITY ? campaign_dexterity(pc)
                      : attr==STRENGTH ? campaign_strength(pc) : pc->attributes[attr];
        unsigned base = pc->base_attributes[attr];
        if (attr == STRENGTH && stat == 18 && pc->exceptional_strength)
            snprintf(value, sizeof(value), "18/%02u", pc->exceptional_strength%100);
        else snprintf(value, sizeof(value), "%u", stat);
        label(a, x+48*HUD_SCALE-12*(int)strlen(value), y, value, 2, palette[0x45]);
        if (attr == STRENGTH && base == 18 && pc->base_exceptional_strength)
            snprintf(value, sizeof(value), "18/%02u", pc->base_exceptional_strength%100);
        else snprintf(value, sizeof(value), "%u", base);
        label(a, x+70*HUD_SCALE-12*(int)strlen(value), y, value, 2, palette[27]);
    }
    if (ascending_display(a))
        snprintf(value,sizeof value,"AC %d   Base attack %+d",ascending_ac(campaign_current_ac(party,&a->game,pc)),
                 base_attack((int)campaign_effective_thac0(&a->game,pc)));
    else snprintf(value, sizeof(value), "AC %d   THAC0 %u", campaign_current_ac(party,&a->game, pc), campaign_effective_thac0(&a->game,pc));
    centered_stat(a, x, a->profile==PROFILE_ENHANCED ? 386 : 394, value, palette[27]);
    snprintf(value, sizeof(value), "HP %d/%d", pc->hp, pc->max_hp);
    centered_stat(a, x, a->profile==PROFILE_ENHANCED ? 403 : 414, value, palette[27]);
    snprintf(value, sizeof(value), "SAVE STATUS %u  PROJECTILE %u",
             campaign_save_target(&a->game, pc, SAVE_STATUS), campaign_save_target(&a->game, pc, SAVE_PROJECTILE));
    if (a->profile==PROFILE_ENHANCED) {
        snprintf(value,sizeof value,"Saves   Status %u   Shot %u",campaign_save_target(&a->game,pc,SAVE_STATUS),
                 campaign_save_target(&a->game,pc,SAVE_PROJECTILE));
        reading(a,x+15,419,210,15,1,value,0xffffdab2u);
    } else label(a, x+(INVENTORY_PANEL_WIDTH*HUD_SCALE-6*(int)strlen(value))/2, 430, value, 1, palette[27]);
    centered_stat(a, x, 443, "TOTAL XP", palette[27]);
    centered_stat(a, x, 523, "XP TO NEXT LEVEL", palette[27]);
    for (unsigned slot = 0; slot < PARTY_CLASSES; ++slot) {
        if (!pc->levels[slot]) continue;
        int y = 469+(int)slot*16;
        label(a, x+20, y, classes[slot], 2, palette[27]);
        snprintf(value, sizeof(value), "%u", pc->experience[slot]);
        label(a, x+218-12*(int)strlen(value), y, value, 2, palette[0x45]);
        uint32_t next = campaign_next_level_xp(&a->game, pc, slot);
        if (!next) snprintf(value, sizeof(value), "-");
        else if (pc->experience[slot] >= next) snprintf(value, sizeof(value), "READY");
        else snprintf(value, sizeof(value), "%u", next-pc->experience[slot]);
        label(a, x+20, y+80, classes[slot], 2, palette[27]);
        label(a, x+218-12*(int)strlen(value), y+80, value, 2, palette[27]);
    }
}

static void inventory_outline(App *a, InventoryRect r, unsigned member, uint32_t color) {
    int x = (r.x+(int)(a->profile==PROFILE_CLASSIC ? member : member%INVENTORY_COLUMNS)*INVENTORY_PANEL_WIDTH)*HUD_SCALE;
    int y = r.y*HUD_SCALE, w = r.w*HUD_SCALE, h = r.h*HUD_SCALE;
    box(a, x-1, y-1, w+2, 1, color);
    box(a, x-1, y+h, w+2, 1, color);
    box(a, x-1, y, 1, h, color);
    box(a, x+w, y, 1, h, color);
}

static void inventory_backdrop(App *a, Viewport r);

static int container_source(const App *a) {
    if (a->classic_items.active) return a->classic_items.item;
    if (a->item_selected) return a->campaign.party[a->selected_member].inventory[a->selected_slot];
    return (int)a->campaign.cursor_item-1;
}

static void scale_vga(App *a, const uint32_t *src, int x, int w, int height) {
    for (int j=0;j<height;++j) for (int i=0;i<w;++i) {
        uint32_t color=src[j*w+i];
        if (!color) continue;
        for (int y=3*j/2;y<3*(j+1)/2;++y) {
            uint32_t *p=a->frame+y*SCREEN_W+x+i*3;
            p[0]=p[1]=p[2]=color;
        }
    }
}

static void render_party_inventory(App *a) {
    const uint32_t *palette = a->game.palettes[a->palette];
    box(a, 0, 0, SCREEN_W, SCREEN_H, palette[0]);
    Campaign preview;
    const Campaign *party = &a->campaign;
    if (a->classic_items.active) {
        preview = a->campaign;
        classic_apply_items(&preview, &a->classic_items);
        party = &preview;
    }
    unsigned first = inventory_first(a), count = campaign_size(party);
    inventory_draw_art(&a->inventory_art, &a->game, party, a->frame, SCREEN_W, palette, a->character_sheets, first, a->profile==PROFILE_CLASSIC);
    for (unsigned member = first; member < count && member < first+(a->profile==PROFILE_CLASSIC ? 4 : INVENTORY_COLUMNS); ++member) {
        const CampaignMember *pc = &party->party[member];
        int x = (int)(a->profile==PROFILE_CLASSIC ? member : member%INVENTORY_COLUMNS)*INVENTORY_PANEL_WIDTH*HUD_SCALE;
        if (a->profile==PROFILE_ENHANCED) {
            enhanced_face(a,live_face(a,member),palette,x+9,24,132,NULL);
            box(a,x+4,2,232,21,member==a->inventory_member ? 0xff58151au : 0xff322128u);
            reading(a,x+8,2,224,21,1,pc->name,0xffffedc5u);
        } else {
            uint32_t title[80*64]={0};
            dos_text(a,1,title,80,40,2,2,pc->name,palette);
            if (!(a->character_sheets & (1u<<member))) {
                char value[16];
                snprintf(value,sizeof value,"%d",campaign_current_ac(party,&a->game,pc));
                dos_text(a,0,title,80,63,22,2,value,palette);
            }
            scale_vga(a,title,x,80,64);
        }
        unsigned rows = hud_health_rows(pc);
        box(a, x+47*HUD_SCALE, 8*HUD_SCALE, 4*HUD_SCALE, 40*HUD_SCALE, palette[27]);
        box(a, x+47*HUD_SCALE, 48*HUD_SCALE-(int)(rows*HUD_SCALE/2), 4*HUD_SCALE,
            (int)(rows*HUD_SCALE/2), palette[rows > 20 ? 0x43 : 0x57]);
        if (a->character_sheets & (1u << member)) render_character_sheet(a,party,member);
        else {
            char stat[24];
            if (a->profile==PROFILE_ENHANCED) {
                box(a,x+157,27,78,68,0xff36292au);
                reading(a,x+158,29,76,17,1,"HP",0xffffd689u);
                snprintf(stat,sizeof stat,"%d/%d",pc->hp,pc->max_hp);
                reading(a,x+159,48,74,18,1,stat,0xffffecd0u);
                snprintf(stat,sizeof stat,"AC %d",shown_ac(a,campaign_current_ac(party,&a->game,pc)));
                reading(a,x+158,72,76,18,1,stat,0xffffd689u);
            }
            if (campaign_senses(party,SENSE_MAGIC))
                for (unsigned k=0;k<CAMPAIGN_SLOTS;++k)
                    if (campaign_magical_item(&a->game,pc->inventory[k])) {
                        InventoryRect r=inventory_slot_rect(pc,k);
                        inventory_outline(a,r,member,0xff66dfff);
                        int left=x+(r.x+r.w)*HUD_SCALE-8,top=r.y*HUD_SCALE+7;
                        box(a,left-6,top-1,13,3,0xff46baff);
                        box(a,left-1,top-6,3,13,0xff46baff);
                        box(a,left-2,top-2,5,5,0xffecffff);
                    }
        }
    }

    if (a->profile==PROFILE_CLASSIC) return;
    int x = (int)a->inventory_mouse_x, y = (int)a->inventory_mouse_y;
    int member = inventory_member_at(a, a->inventory_mouse_x*HUD_SCALE);
    int slot = member >= 0 && !(a->character_sheets & (1u << member))
        ? inventory_slot_at(&party->party[member], x%INVENTORY_PANEL_WIDTH, y) : -1;
    if (slot >= 0) {
        const CampaignMember *pc = &party->party[member];
        inventory_outline(a, inventory_slot_rect(pc, (unsigned)slot), (unsigned)member, palette[27]);
    }
    if (a->item_selected) {
        const CampaignMember *pc = &a->campaign.party[a->selected_member];
        if (a->selected_member >= first && a->selected_member < first+INVENTORY_COLUMNS)
            inventory_outline(a, inventory_slot_rect(pc, a->selected_slot), a->selected_member, palette[26]);
        member = (int)a->selected_member;
        slot = (int)a->selected_slot;
    }
    const int left = INVENTORY_ACTION_X*HUD_SCALE, width = (INVENTORY_ACTION_RIGHT-INVENTORY_ACTION_X)*HUD_SCALE;
    if (count > INVENTORY_COLUMNS) {
        const int y = INVENTORY_PAGE_Y*HUD_SCALE;
        for (unsigned page=0;page<2;page++) {
            int x=left+(int)page*width/2;
            bool selected=first==page*INVENTORY_COLUMNS;
            box(a,x,y,width/2-2,27,0xff462426u);
            box(a,x+2,y+2,width/2-6,23,selected ? 0xff7f1a20u : 0xff33181cu);
            box(a,x+2,y+25,width/2-6,2,selected ? 0xffffce77u : 0xff96714fu);
            reading(a,x+5,y+3,width/2-12,20,1,page ? (count==4 ? "PgDn    III - IV" : "PgDn    III") :
                "PgUp    I - II",selected ? 0xffffe29du : 0xffe6c6a9u);
        }
    }
    if (a->open_container) return;
    int top=count>INVENTORY_COLUMNS ? 89 : 74;
    inventory_backdrop(a,(Viewport){left-6,top,width+12,522-top});
    bool sheet = a->character_sheets & (1u << a->inventory_member);
    pack_readout(a,party,member,slot,sheet);
}

enum { CASE_LEFT=518, CASE_RIGHT=922, ROW_TOP=181, ROW_HEIGHT=28 };

static const char *container_rule(const App *a) {
    int type=campaign_camp_container(&a->campaign,&a->game,a->open_container-1);
    const uint8_t *item=campaign_item(&a->game,(unsigned)type);
    if (!item) return "";
    switch (a->game.original.container_kind[item[0x31]]) {
    case 3: return "SLING BULLETS AND STONES ONLY";
    case 4: return "SPELL SCROLLS ONLY";
    case 5: return "KEYS ONLY";
    case 6: return "ARROWS ONLY";
    default: return "SIZE AND WEIGHT LIMITS APPLY";
    }
}

static InventoryTarget inventory_target(const App *a, float x, float y) {
    InventoryTarget none={-1,-1};
    if (y<0 || y>=SCREEN_H) return none;
    if (a->drag.active && !a->open_container && x>=540 && x<912 && y>=303 && y<303+30*CAMP_CONTAINERS) {
        int index=((int)y-303)/30;
        if (campaign_camp_container(&a->campaign,&a->game,index)>=0)
            return (InventoryTarget){-2,index};
    }
    if (a->open_container && x>=CASE_LEFT && x<CASE_RIGHT && y>=ROW_TOP) {
        unsigned row=((unsigned)y-ROW_TOP)/ROW_HEIGHT;
        if (row<campaign_container_slots(&a->game,a->open_container-1))
            return (InventoryTarget){-1,(int)row};
    }
    int m=inventory_member_at(a,x);
    if (m<0 || (a->character_sheets & (1u<<m))) return none;
    return (InventoryTarget){m, inventory_slot_at(&a->campaign.party[m],
        (int)x/HUD_SCALE%INVENTORY_PANEL_WIDTH,(int)y/HUD_SCALE)};
}

static int inventory_target_item(const App *a, InventoryTarget t) {
    if (t.slot<0) return -1;
    if (t.member==-2) return campaign_camp_container(&a->campaign,&a->game,t.slot);
    return t.member<0 ? campaign_container_item(&a->campaign,&a->game,a->open_container-1,t.slot)
                      : a->campaign.party[t.member].inventory[t.slot];
}

/* Exchange with an explicit slot on a disposable draft. Check both ends
   before committing, including the container still being directly carried. */
static bool exchange_row(Campaign *draft, const GameData *game, unsigned index, unsigned row,
                         unsigned member, unsigned slot) {
    int item=draft->party[member].inventory[slot];
    int replacement=campaign_container_item(draft,game,index,row);
    bool known=campaign_container_known(draft,index,row);
    if (row>=campaign_container_slots(game,index) || (item>=0 && !campaign_item_movable(item))
        || !campaign_cursor_exchange(game,&draft->party[member],slot,&replacement,&known)
        || replacement!=item || campaign_camp_container(draft,game,index)<0) return false;
    if (item>=0) return campaign_store_item(draft,game,index,row,item,known);
    campaign_clear_container_slot(draft,index,row);
    return true;
}

/* Dropping on a container icon or shortcut means deposit, never
   replace the container. Only an explicit row can displace an item. */
static bool deposit_drag(const App *a,Campaign *draft,unsigned target,bool *full) {
    const GameData *game=&a->game;
    InventoryTarget from=a->drag.from;
    if (campaign_camp_container(draft,game,target)<0 ||
        campaign_container_index(game,a->drag.item)==(int)target) return false;
    unsigned row=0, slots=campaign_container_slots(game,target);
    while (row<slots && campaign_container_item(draft,game,target,row)>=0) ++row;
    if (row==slots) { *full=true; return false; }
    if (from.member>=0) {
        if (!exchange_row(draft,game,target,row,from.member,from.slot)) return false;
        return !a->open_container || campaign_camp_container(draft,game,a->open_container-1)>=0;
    }
    /* A transfer between carried containers keeps the first one open. */
    if (!a->open_container || a->open_container==target+1) return false;
    unsigned source=a->open_container-1;
    if (campaign_camp_container(draft,game,source)<0) return false;
    bool known=campaign_container_known(draft,source,from.slot);
    campaign_clear_container_slot(draft,source,from.slot);
    return campaign_store_item(draft,game,target,row,a->drag.item,known);
}

/* Validate the finished exchange, including items returned to a hand by
   an occupied-slot swap. Classic keeps the original DOS cursor rules. */
static const char *equipment_error(const App *a,const Campaign *draft) {
    if (a->profile==PROFILE_ENHANCED) for (unsigned i=0;i<campaign_size(draft);++i) {
        switch (campaign_equipment_fit(&a->game,&a->campaign.party[i],&draft->party[i])) {
        case EQUIP_CLASS: return "CLASS CANNOT USE THIS WEAPON";
        case EQUIP_SHIELDS: return "ONLY ONE SHIELD PER CHARACTER";
        case EQUIP_TWO_HANDS: return "TWO-HANDED WEAPON NEEDS BOTH HANDS";
        case EQUIP_OK: break;
        }
    }
    return NULL;
}

/* Hover and release use the same transaction. Nothing lives on a
   transient cursor, so cancellation never needs a free pack slot. */
static bool stage_drag(const App *a, InventoryTarget to, Campaign *draft,int *storage,bool *full) {
    InventoryTarget from=a->drag.from;
    *storage=-1;
    *full=false;
    if (to.slot<0 || (from.member==to.member && from.slot==to.slot)
        || inventory_target_item(a,from)!=a->drag.item) return false;
    *draft=a->campaign;
    const GameData *game=&a->game;
    unsigned index=a->open_container-1;
    if (to.member!=-1) {
        *storage=campaign_container_index(game,inventory_target_item(a,to));
        if (*storage>=0) return deposit_drag(a,draft,(unsigned)*storage,full);
        if (to.member==-2) return false;
    }
    if (from.member>=0 && to.member>=0)
        return campaign_swap_item(draft,game,from.member,from.slot,to.member,to.slot)
            && (!a->open_container || campaign_camp_container(draft,game,index)>=0);
    if (!a->open_container || campaign_camp_container(draft,game,index)<0) return false;
    if (from.member>=0) return exchange_row(draft,game,index,to.slot,from.member,from.slot);
    if (to.member>=0) return exchange_row(draft,game,index,from.slot,to.member,to.slot);
    int other=inventory_target_item(a,to);
    bool known=campaign_container_known(draft,index,from.slot);
    bool other_known=campaign_container_known(draft,index,to.slot);
    campaign_clear_container_slot(draft,index,from.slot);
    return campaign_store_item(draft,game,index,to.slot,a->drag.item,known)
        && (other<0 || campaign_store_item(draft,game,index,from.slot,other,other_known));
}

static const char *drag_error(const App *a,InventoryTarget to,Campaign *draft,int *storage) {
    bool full;
    if (a->profile==PROFILE_ENHANCED && to.member>=0 && inventory_target_item(a,to)==166) {
        InventoryTarget from=a->drag.from;
        int item=inventory_target_item(a,from);
        *storage=-1;
        if (item!=a->drag.item || from.member < -1) return "ITEM NOT MOVED";
        const char *why=campaign_scribe_error(&a->game,&a->campaign.party[to.member],item);
        if (why) return why;
        *draft=a->campaign;
        if (from.member>=0)
            return campaign_move_item(draft,&a->game,from.member,from.slot,to.member,to.slot)
                ? NULL : "SCROLL NOT COPIED";
        if (!a->open_container || draft->cursor_item ||
            campaign_camp_container(draft,&a->game,a->open_container-1)<0) return "OPEN THE CASE FIRST";
        campaign_clear_container_slot(draft,a->open_container-1,from.slot);
        draft->cursor_item=item+1;
        return campaign_exchange_held(draft,&a->game,to.member,to.slot) && !draft->cursor_item
            ? NULL : "SCROLL NOT COPIED";
    }
    if (!stage_drag(a,to,draft,storage,&full))
        return full ? "CONTAINER IS FULL" : *storage>=0 ? "ITEM DOES NOT FIT" : "ITEM NOT MOVED";
    return equipment_error(a,draft);
}

static bool carry_target(const App *a,float x,float y) {
    return x>=540 && x<912 && y>=490 && y<518 && carry_tool(a);
}

static void render_drag(App *a) {
    float x=a->inventory_mouse_x*HUD_SCALE, y=a->inventory_mouse_y*HUD_SCALE;
    InventoryTarget to=inventory_target(a,x,y);
    Campaign draft;
    int storage;
    bool carry=carry_target(a,x,y);
    const char *error=carry ? NULL : drag_error(a,to,&draft,&storage);
    uint32_t color=error ? 0xffff8989u : 0xff89fa95u;
    if (to.slot>=0) {
        if (to.member>=0)
            inventory_outline(a,inventory_slot_rect(&a->campaign.party[to.member],to.slot),to.member,color);
        else if (to.member==-2) box(a,540,327+30*to.slot,372,2,color);
        else box(a,CASE_LEFT,ROW_TOP+ROW_HEIGHT*to.slot+19,CASE_RIGHT-CASE_LEFT,2,color);
    }
    const char *hint=carry ? "CARRY TO LOCK" : error ? error :
        storage>=0 ? "STORE INSIDE" : inventory_target_item(a,to)==166 ? "LEARN SPELL" :
        inventory_target_item(a,to)<0 ? "MOVE" : "SWAP";
    if (!error && to.member>=0 && to.slot==BODY_ARMOR && a->game.improved_equipment
        && gp_requires_improved(&draft.party[to.member])) hint="HEAVY ARMOUR. PICKS ONLY. NO INSPECT";
    label(a,CASE_LEFT,448,hint,1,color);
    a->inventory_item_cursor=hud_inventory_cursor(&a->inventory_art,&a->game,a->frame,a->palette,
                                                a->drag.item,(int)x-21,(int)y-21);
    if (!a->inventory_item_cursor) {
        char name[41];
        inventory_title(&a->game,a->drag.item,false,name);
        label(a,(int)x,(int)y,name,1,color);
    }
}

#include "tavern.h"

static void inventory_pointer(App *a) {
    unsigned source=a->classic_pointer.item;
    int type=source && !a->classic_items.active ? classic_item_type(a,source-1) : container_source(a);
    int x=(int)(a->inventory_mouse_x*HUD_SCALE), y=(int)(a->inventory_mouse_y*HUD_SCALE);
    a->inventory_item_cursor=!a->pointer_outside && type>=0 && x>=0 && x<SCREEN_W && y>=0 && y<SCREEN_H
        && hud_inventory_cursor(&a->inventory_art,&a->game,a->frame,a->palette,(unsigned)type,
                                x>SCREEN_W-48 ? x-47 : x,y>SCREEN_H-48 ? y-47 : y);
}

static void render_inventory(App *a) {
    a->inventory_item_cursor=false;
    if (a->campaign.active) {
        render_party_inventory(a);
        if (a->meeting) { party_panel(a,true,0,0); return; }
        if (!a->open_container) {
            if (a->drag.active) { render_drag(a); return; }
            inventory_pointer(a);
            return;
        }
        bool enhanced=a->profile==PROFILE_ENHANCED;
        int left=enhanced ? CASE_LEFT : 173;
        inventory_backdrop(a,enhanced ? (Viewport){512,95,416,418} : (Viewport){150,116,660,376});
        if (a->profile==PROFILE_CLASSIC) box(a,150,116,660,2,0xffd1ab71u);
        if (a->open_container) {
            unsigned index = a->open_container-1;
            int type = campaign_camp_container(&a->campaign, &a->game, index);
            if (type < 0) return;
            char title[41];
            campaign_item_name(&a->game, (unsigned)type, title);
            if (enhanced) reading(a,left,115,404,24,1,title,0xffffdf9fu);
            else label(a,left,136,title,3,0xffd7c49fu);
            if (enhanced) reading(a,left,148,404,18,1,container_rule(a),0xffffecd0u);
            unsigned slots = campaign_container_slots(&a->game,index);
            for (unsigned i = 0; i < slots; ++i) {
                int item = campaign_container_item(&a->campaign,&a->game,index,i);
                char name[41] = "EMPTY";
                if (item >= 0) inventory_title(&a->game,item,campaign_container_known(&a->campaign,index,i),name);
                char line[48];
                snprintf(line, sizeof(line), "%u  %s", i+1, name);
                if (enhanced) reading(a,left,ROW_TOP+(int)i*ROW_HEIGHT,404,20,0,line,item>=0 ? 0xffffecd0u : 0xffd9b8a8u);
                else label(a,left,ROW_TOP+(int)i*ROW_HEIGHT,line,2,item >= 0 ? 0xffe1c394u : 0xffaab3c1u);
            }
            if (a->message_time > 0) label(a, left, 428, a->message, 1, 0xffe1c394u);
            char hint[64];
            int source=container_source(a);
            if (enhanced && source<0) {
                InventoryTarget hover=inventory_target(a,a->inventory_mouse_x*HUD_SCALE,a->inventory_mouse_y*HUD_SCALE);
                int item=hover.member==-1 ? inventory_target_item(a,hover) : -1;
                if (item>=0 && !a->drag.pending && !a->drag.active && a->message_time<=0) {
                    ItemNotes note;
                    describe_item(&a->game,&a->campaign,&a->campaign.party[a->inventory_member],
                                  item,campaign_container_known(&a->campaign,index,hover.slot),false,&note);
                    reading_lines(a,left,405,404,17,3,note.text,0xffffdf9fu);
                } else label(a,left,409,"DRAG BETWEEN A SLOT AND A ROW",1,0xffe1c394u);
            }
            if (source>=0) {
                char name[41];
                inventory_title(&a->game,source,false,name);
                snprintf(hint,sizeof(hint),"STORE %s",name);
                label(a,left,409,hint,1,0xffe1c394u);
            }
            snprintf(hint,sizeof(hint),"1-%u %s   I OR ESC RETURN TO PARTY",slots,source>=0 ? "STORE OR SWAP" : "TAKE ITEM");
            label(a,left,470,hint,1,0xffaab3c1u);
            if (carry_tool(a)) reading(a,540,495,372,18,1,"Drop here to carry to lock",0xffffdf9fu);
            if (a->drag.active) render_drag(a);
            else inventory_pointer(a);
            return;
        }
        return;
    }
    box(a,295,116,370,370,0xff10151fu);
    box(a,295,116,370,2,0xffd1ab71u);
    label(a,317,137,"INVENTORY",3,0xffd7c49fu);
    if (!a->scene.inventory_count) label(a,319,184,"EMPTY",2,0xffaab3c1u);
    for (unsigned i = 0; i < a->scene.inventory_count; ++i) {
        const SceneObject *object = &a->scene.objects[a->scene.inventory[i]];
        int y = 178+(int)i*31;
        if (i == a->inventory_slot) box(a,309,y,342,24,0xff333e50u);
        label(a,319,y+8,object->id,1,0xffe1c394u);
    }
    if (a->message_time > 0) label(a,317,436,a->message,1,0xffe1c394u);
    label(a,317,460,"UP/DOWN SELECT   G DROP   I OR ESC CLOSE",1,0xffaab3c1u);
}

static void dialogue_lines(App *a, int x, int y, const char *text, unsigned width, unsigned lines) {
    char line[64];
    for (unsigned row = 0; *text && row < lines; ++row) {
        while (*text == ' ' || *text == '\t') ++text;
        unsigned count = 0;
        while (count < width && text[count] && text[count] != '\n' && text[count] != '\1') ++count;
        if (count == width && text[count] && text[count] != ' ') {
            unsigned split = count;
            while (split && text[split] != ' ') --split;
            if (split) count = split;
        }
        memcpy(line, text, count);
        line[count] = '\0';
        label(a, x, y + (int)row*15, line, 2, 0xffe7dcc5u);
        text += count;
        if (*text == '\n' || *text == '\1') ++text;
    }
}

/* CODE.2 C+0x1666f, 0x14736 and 0x1424d. Draw in the actual target
   raster. The same measured lines define clickable response regions. */
typedef struct {
    int width, height, scale, line, reply_line, glyph_height, tracking;
    bool serif, centered;
    uint32_t *pixels;
    Viewport speech, replies, previous, next, exit, notice, choice[DIALOGUE_CHOICES];
    unsigned pages;
} TalkLayout;

#include "tome_art.h"

static void talk_load(App *a) {
    unsigned face = classic_display(a) ? 1 : 5;
    if (a->talk.font_id != face) {
        free(a->talk.glyphs);
        a->talk.glyphs = NULL;
        unsigned w, h;
        if (gd_decode_font(&a->game, face, &a->talk.glyphs, a->talk.widths, &w, &h, &a->talk.key)
            && (w != 8 || h != (face == 1 ? 11u : 15u))) {
            free(a->talk.glyphs);
            a->talk.glyphs = NULL;
        }
        a->talk.font_id = face;
    }
    if (!a->game.dialogue_archive.bytes || !a->dialogue.words) return;
    if (!a->talk.tried_panel) {
        a->talk.tried_panel = true;
        gd_dialogue_image(&a->game, 0, 320, 200, &a->talk.panel[0]);
        gd_dialogue_image(&a->game, 1, 320, 200, &a->talk.panel[1]);
        gd_dialogue_image(&a->game, 2, 320, 80, &a->talk.panel[2]);
        gd_dialogue_image(&a->game, 3, 128, 170, &a->talk.panel[3]);
    }
    if (a->dialogue.conversation == 23 && a->dialogue.has_portrait && campaign_flag(&a->campaign,44)) {
        tome_art(a,SDL_GetTicksNS());
        return;
    }
    const Dialogue *d = &a->dialogue;
    if (d->has_portrait && (!a->talk.portrait || a->talk.portrait_id != d->portrait
        || a->talk.overlay != d->overlay || a->talk.overlay_x != d->overlay_x
        || a->talk.overlay_y != d->overlay_y)) {
        free(a->talk.portrait);
        a->talk.portrait = NULL;
        a->talk.portrait_id = d->portrait;
        a->talk.overlay = d->overlay;
        a->talk.overlay_x = d->overlay_x;
        a->talk.overlay_y = d->overlay_y;
        if (gd_dialogue_image(&a->game,d->portrait,144,200,&a->talk.portrait) && d->overlay)
            gd_portrait_layer(&a->game,d->overlay-1,d->overlay_x,d->overlay_y,a->talk.portrait);
    }
}

static void talk_fill(TalkLayout *t, Viewport r, uint32_t color) {
    for (int y = r.y; y < r.y+r.h; ++y)
        for (int x = r.x; x < r.x+r.w; ++x) t->pixels[y*t->width+x] = color;
}

static void talk_art(TalkLayout *t, const uint32_t *palette, const uint8_t *src, Viewport r) {
    if (!src) return;
    int x0 = r.x*t->width/320, x1 = (r.x+r.w)*t->width/320;
    int y0 = (r.y*t->height+399)/400, y1 = ((r.y+r.h)*t->height+399)/400;
    for (int y = y0; y < y1; ++y) {
        const uint8_t *row = src+(y*400/t->height-r.y)*r.w;
        for (int x = x0; x < x1; ++x)
            t->pixels[y*t->width+x] = palette[row[x*320/t->width-r.x]];
    }
}

/* Enhanced coordinates are in the 960 x 600 logical canvas. Indexed
   faces are 48 x 80 at a 5:3 pixel aspect, hence a square destination. */
static void inset(App *a, Viewport r, uint32_t fill) {
    box(a,r.x,r.y,r.w,r.h,0xff46312au);
    box(a,r.x+1,r.y+1,r.w-2,r.h-2,0xffb48a56u);
    box(a,r.x+2,r.y+2,r.w-4,r.h-4,fill);
}

static void panel_image(App *a, const uint8_t *src, int w, int h, Viewport r) {
    if (!src) return;
    const uint32_t *palette=a->game.palettes[a->palette];
    for (int j=0;j<r.h;++j) for (int i=0;i<r.w;++i)
        a->frame[(r.y+j)*SCREEN_W+r.x+i]=palette[src[(j*h/r.h)*w+i*w/r.w]];
}

static void party_face(App *a, unsigned slot, int x, int y, int side, int bar) {
    inset(a,(Viewport){x-2,y-2,side+4,side+4},0xff100c10u);
    panel_image(a,live_face(a,slot),48,80,(Viewport){x,y,side,side});
    int left=x+side+6;
    unsigned rows=hud_health_rows(&a->campaign.party[slot]);
    int fill=(int)rows*side/80;
    inset(a,(Viewport){left-2,y-2,bar+4,side+4},0xff161218u);
    box(a,left,y+side-fill,bar,fill,a->game.palettes[a->palette][rows>20 ? 0x43 : 0x57]);
}

static void woven_notice(App *a, TalkLayout *t, Viewport r);

static void talk_background(App *a, TalkLayout *t) {
    const uint32_t *pal = a->game.palettes[a->palette];
    talk_fill(t, (Viewport){0,0,t->width,t->height}, 0xff411616u);
    if (t->scale==2) {
        if (a->dialogue.words) {
            /* Keep the scrollwork and the two woven panels, reserving
               a separate footer for faces, navigation and messages. */
            talk_art(t,pal,a->talk.panel[0],(Viewport){0,0,320,200});
            talk_art(t,pal,a->talk.panel[1],(Viewport){0,200,320,200});
            talk_art(t,pal,a->talk.panel[2],(Viewport){0,220,320,80});
            talk_art(t,pal,a->talk.panel[3],(Viewport){172,30,128,170});
            if (a->dialogue.has_portrait) {
                inset(a,(Viewport){36,12,432,300},0xff1a1014u);
                panel_image(a,a->talk.portrait,144,200,(Viewport){78,17,348,290});
            }
        } else {
            woven_notice(a,t,(Viewport){36,24,888,422});
        }
        inset(a,(Viewport){0,462,960,138},0xff20171au);
        for (unsigned i=0;i<campaign_size(&a->campaign);++i)
            party_face(a,i,15+119*(int)i,481,100,7);
        return;
    }
    if (!a->dialogue.words) return;
    talk_art(t, pal, a->talk.panel[0], (Viewport){0,0,320,200});
    talk_art(t, pal, a->talk.panel[1], (Viewport){0,200,320,200});
    talk_art(t, pal, a->talk.panel[2], (Viewport){0,220,320,80});
    talk_art(t, pal, a->talk.panel[3], (Viewport){172,30,128,170});
    if (a->dialogue.has_portrait)
        talk_art(t, pal, a->talk.portrait, (Viewport){12,8,144,200});
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
        if (campaign_size(&a->campaign) > CAMPAIGN_FOUNDERS) {
            /* The right half of the dialogue footer is reserved for navigation. */
            int x = 6+39*(int)i;
            const uint8_t *face = a->hud.portraits[i];
            uint8_t small[33*55];
            if (face) {
                for (int j = 0; j < 33*55; ++j)
                    small[j] = face[(j/33*80/55)*48+(j%33)*48/33];
                talk_art(t, pal, small, (Viewport){x,322,33,55});
            }
            int hp = (int)hud_health_rows(&a->campaign.party[i]);
            int y = (377-hp*55/80)*t->height/400;
            talk_fill(t,(Viewport){(x+33)*t->width/320,y,3*t->width/320,377*t->height/400-y},
                      pal[hp > 20 ? 0x43 : 0x57]);
            continue;
        }
        int x = 13+80*(int)i;
        talk_art(t, pal, a->hud.portraits[i], (Viewport){x,310,48,80});
        int hp = (int)hud_health_rows(&a->campaign.party[i]);
        int y = (390-hp)*t->height/400;
        talk_fill(t, (Viewport){(x+49)*t->width/320,y,4*t->width/320,390*t->height/400-y},
                  pal[hp > 20 ? 0x43 : 0x57]);
    }
}



static const DialogueGlyph *talk_glyph(unsigned char c) {
    return &dialogue_glyphs[(c >= 32 && c <= 126 ? c : '?') - 32];
}

/* All text measures are in output pixels. Drawing, wrapping and input
   share the same advances even with odd pixel gaps at 2x. */
static int talk_advance(const App *a, const TalkLayout *t, unsigned char c) {
    if (t->serif) return talk_glyph(c)->advance + t->tracking;
    int width = a->talk.glyphs && c < 128 && a->talk.widths[c] ? a->talk.widths[c] : 6;
    return width*t->scale + t->tracking*(c == ' ' ? 2 : 1);
}

static void talk_print(App *a, TalkLayout *t, int x, int y, const char *s, size_t count, uint32_t ink, bool body) {
    int scale = t->scale;
    int height = body ? t->glyph_height : 11*scale;
    for (size_t i = 0; i < count; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (t->serif) {
            const DialogueGlyph *g = talk_glyph(c);
            const uint8_t *alpha = dialogue_alpha + g->offset;
            int left = x + g->left;
            int top = y + (height-22)/2 + g->top;
            if (left < 0 || left+g->width > t->width || top < 0 || top+g->height > t->height) return;
            for (int v = 0; v < g->height; ++v) {
                uint32_t *dst = t->pixels + (top+v)*t->width + left;
                for (int u = 0; u < g->width; ++u) {
                    unsigned coverage = *alpha++;
                    if (!coverage) continue;
                    uint32_t bg = dst[u], color = 0xff000000u;
                    for (int shift = 0; shift <= 16; shift += 8)
                        color |= ((((ink>>shift)&255)*coverage +
                                   ((bg>>shift)&255)*(255-coverage)+127)/255) << shift;
                    dst[u] = color;
                }
            }
            x += talk_advance(a,t,c);
            continue;
        }
        if (c >= 128) c = '?';
        if (x+8*scale > t->width || y+height > t->height) return;
        if (a->talk.glyphs) {
            int rows = scale == 1 ? 11 : 15;
            const uint8_t *glyph = a->talk.glyphs + c*8*rows;
            for (int v = 0; v < height; ++v) {
                for (int u = 0; u < 8; ++u) {
                    unsigned k = glyph[v*rows/height*8+u];
                    if (k == a->talk.key) continue;
                    uint32_t color = a->game.palettes[a->palette][k];
                    if (ink && k >= 20) color = ink;
                    talk_fill(t, (Viewport){x+u*scale,y+v,scale,1}, color);
                }
            }
        } else {
            if (c >= 'a' && c <= 'z') c -= 32;
            for (unsigned j = 0; j < sizeof(font)/sizeof(*font); ++j) {
                if (font[j].c != c) continue;
                for (int v = 0; v < 7; ++v)
                    for (int u = 0; u < 5; ++u)
                        if (font[j].rows[v] & (16 >> u))
                            talk_fill(t, (Viewport){x+u*scale,y+v*scale,scale,scale}, ink ? ink : 0xfffcebc8u);
            }
        }
        x += talk_advance(a,t,c);
    }
}

/* Return the number of characters on one measured line, including a
   guaranteed one-character advance for an unbroken word. */
static size_t talk_wrap(const App *a, const TalkLayout *t, const char *s, int width) {
    int x = 0;
    size_t i = 0, space = 0;
    while (s[i] && s[i] != '\n' && s[i] != '\1') {
        if (s[i] == ' ') space = i;
        int advance = talk_advance(a,t,(unsigned char)s[i]);
        if (x + (t->serif || t->centered ? advance : 8*t->scale) > width)
            return space ? space : (i ? i : 1);
        x += advance;
        ++i;
    }
    return i;
}

static int talk_rows(const App *a, const TalkLayout *t, const char *s, int width) {
    int lines = 0;
    while (*s) {
        while (*s == ' ' || *s == '\t') ++s;
        if (!*s) break;
        s += talk_wrap(a,t,s,width);
        if (*s == '\n' || *s == '\1') ++s;
        ++lines;
    }
    return lines;
}

static bool talk_hit(Viewport r, float x, float y) {
    return x >= r.x && x < r.x+r.w && y >= r.y && y < r.y+r.h;
}

static void talk_lines(App *a, TalkLayout *t, Viewport pane, int *line, const char *s,
                       int choice, unsigned page, bool paint) {
    int step = choice == -2 ? 11*t->scale : choice >= 0 ? t->reply_line : t->line;
    int capacity = pane.h/step;
    int indent = choice >= 0 ? 12*t->scale+4*t->tracking : 0;
    if (choice >= 0 && *line%capacity) {
        int rows = talk_rows(a,t,s,pane.w-indent);
        int room = capacity-*line%capacity;
        if (rows > room && rows <= capacity) *line += room;
    }
    while (*s) {
        while (*s == ' ' || *s == '\t') ++s;
        if (!*s) break;
        size_t n = talk_wrap(a,t,s,pane.w-indent);
        unsigned current = (unsigned)(*line/capacity);
        if (choice != -2 && t->pages <= current) t->pages = current+1;
        if (current == page) {
            int y = pane.y+*line%capacity*step;
            if (choice >= 0) {
                Viewport *r = &t->choice[choice];
                if (!r->h) {
                    *r = (Viewport){pane.x,y,pane.w,0};
                    char number[] = {(char)('1'+choice), ':', 0};
                    if (paint) talk_print(a,t,pane.x,y,number,2,0xffffce69u,false);
                }
                r->h += step;
            }
            int left=pane.x+indent;
            if (paint && t->centered && choice==-1) {
                int width=0;
                for (size_t j=0;j<n;++j) width+=talk_advance(a,t,(unsigned char)s[j]);
                left+=(pane.w-width)/2;
            }
            if (paint) talk_print(a,t,left,y,s,n,choice == -2 ? 0xffffce69u :
                                  (t->scale == 1 ? 0 : 0xfffff0ceu),choice == -1);
        }
        ++*line;
        s += n;
        if (*s == '\n' || *s == '\1') ++s;
    }
}

static void talk_button(App *a, TalkLayout *t, Viewport rect, const char *text) {
    bool hover = talk_hit(rect,a->talk.pointer_x,a->talk.pointer_y);
    talk_fill(t,rect,hover ? 0xffffe596u : 0xffac8855u);
    talk_fill(t,(Viewport){rect.x+1,rect.y+1,rect.w-2,rect.h-2},0xff351619u);
    int pad = 3*t->scale;
    if (t->scale==2) {
        int length = 0;
        for (const char *p = text; *p; ++p) length += talk_advance(a,t,(unsigned char)*p);
        if (rect.w > length+2*pad) pad = (rect.w-length)/2;
    }
    talk_print(a,t,rect.x+pad,rect.y+(rect.h-11*t->scale)/2,text,strlen(text),0xffffdc8bu,false);
}

/* New party notices retain the scene that prompted them. Enhanced only.
   The same rectangles drive rendering, page counting and mouse input. */
static void draw_impacts(App *a, bool enhanced) {
    const uint32_t *pal=a->game.palettes[a->palette];
    for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
        if (a->hits[i].remaining<=0) continue;
        uint32_t patch[48*80]={0};
        if (dos_art(a,&a->dos.burst,91,48,80)) {
            for (int j=0;j<48*80;++j) {
                unsigned k=a->dos.burst.pixels[j];
                if (k!=254) patch[j]=pal[k];
            }
        }
        char text[16];
        snprintf(text,sizeof text,"%d",a->hits[i].amount);
        dos_text(a,0,patch,48,24,36,2,text,pal);
        int left=HUD_PORTRAIT_X+(int)hud_party_offset(i);
        for (int y=0;y<(enhanced ? 120 : 80);++y) {
            uint32_t *dst=enhanced ? a->frame+(468+y)*SCREEN_W+3*left
                                   : a->classic_frame+(312+y)*CLASSIC_W+left;
            const uint32_t *src=patch+(enhanced ? 2*y/3 : y)*48;
            for (int x=0;x<(enhanced ? 44 : 48);++x) if (src[x]) {
                if (enhanced) dst[3*x]=dst[3*x+1]=dst[3*x+2]=src[x];
                else dst[x]=src[x];
            }
        }
    }
}

static void render_hud_status(App *a, const char *prompt);

static void enhanced_hud(App *a, const char *prompt) {
    hud_draw_art(&a->hud,a->frame,SCREEN_W,a->game.palettes[a->palette]);
    render_hud_status(a,prompt);
}

static void opening_scene(App *a) {
    double x = a->x, y = a->y, yaw = a->yaw, pitch = a->pitch;
    unsigned hour = a->campaign.hour;
    if (a->mist.stage != MIST_IDLE && a->level == 22) {
        a->x = a->mist.x;
        a->y = a->mist.y;
        a->yaw = (a->mist.heading+90)*PI/180;
        a->pitch = 0;
        a->campaign.hour = a->mist.hour;
    }
    const uint32_t *palette = a->game.palettes[a->palette];
    if (classic_display(a)) {
        for (unsigned i = 0; i < CLASSIC_W*CLASSIC_H; ++i) a->classic_frame[i] = palette[0];
        render_world_to(a,a->classic_frame,CLASSIC_W,classic_viewport(),true);
        hud_draw_classic(&a->hud,&a->campaign,a->classic_frame,palette);
        hud_instruments(&a->hud,&a->inventory_art,&a->game,&a->campaign,a->classic_frame,a->palette,a->yaw);
    } else {
        box(a,0,0,SCREEN_W,SCREEN_H,0xff1a151bu);
        /* During a greeting borrow the walker's front view. Restore the
           projected pose before the HUD or the next interaction sees it.
           The actual actor keeps its gait, position and heading. */
        GdPlacement *speaker=village_reply(a) && a->dialogue_speaker<a->map.placement_count
            ? a->map.placements+a->dialogue_speaker : NULL;
        uint8_t heading=0;
        if (speaker) {
            heading=speaker->pose_heading;
            speaker->pose_heading=(uint8_t)npc_heading((int)(a->x*65536)-(int)speaker->x_fixed,
                (int)(a->y*65536)-(int)speaker->y_fixed,heading);
        }
        render_world(a);
        if (speaker) speaker->pose_heading=heading;
        /* Only the film viewport is replaced. Keep the live panel underneath. */
        enhanced_hud(a,NULL);
    }
    a->x = x; a->y = y; a->yaw = yaw; a->pitch = pitch;
    a->campaign.hour = hour;
}

static void draw_mist(App *a) {
    opening_scene(a);
    if (a->mist.stage != MIST_FILM) return;
    unsigned frame = a->mist.frame;
    if (a->mist_cached != frame+1) {
        free(a->mist_image);
        a->mist_image = NULL;
        a->mist_cached = frame+1;
        for (unsigned i = 0; i < a->game.image_count; ++i) {
            const GdImageRef *ref = &a->game.images[i];
            if (ref->archive || ref->index != a->game.interface_base+103+frame) continue;
            unsigned w,h;
            if (gd_decode_image(&a->game,i,&a->mist_image,&w,&h) && (w != 256 || h != 256)) {
                free(a->mist_image);
                a->mist_image = NULL;
            }
            break;
        }
    }
    if (!a->mist_image) return;
    bool raw = classic_display(a);
    TalkLayout t = {.width=raw ? CLASSIC_W : SCREEN_W,.height=raw ? CLASSIC_H : SCREEN_H,
                    .pixels=raw ? a->classic_frame : a->frame};
    talk_art(&t,a->game.palettes[a->palette],a->mist_image,(Viewport){32,4,256,256});
}

/* CODE.2 +1c40c lays out RES0 base+41..43 in 8 by 16 units.
   Keep the tile variation deterministic across redraws. */
static void notice_piece(TalkLayout *t, const uint32_t *palette, const uint8_t *src,
                         unsigned piece, int x, int y, int w, int h) {
    src += piece*w*h;
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            unsigned k = src[j*w+i];
            if (k != 254 && (unsigned)(x+i)<(unsigned)t->width && (unsigned)(y+j)<(unsigned)t->height)
                t->pixels[(y+j)*t->width+x+i] = palette[k];
        }
}

static unsigned notice_tile(uint32_t *seed, unsigned choices) {
    *seed = *seed*UINT32_C(0x41c64e6d)+12345;
    return (((*seed >> 16)&32767)*choices)>>15;
}

static void load_notice_art(App *a) {
    if (!a->tried_notice_art) {
        a->tried_notice_art = true;
        static const unsigned w[] = {8,32,80}, h[] = {256,128,55};
        for (unsigned i = 0; i < a->game.image_count; ++i) {
            const GdImageRef *ref = &a->game.images[i];
            unsigned k = ref->index-a->game.interface_base-41;
            if (ref->archive || k >= 3 || a->notice_art[k]) continue;
            unsigned width, rows;
            if (gd_decode_image(&a->game,i,&a->notice_art[k],&width,&rows) && (width != w[k] || rows != h[k])) {
                free(a->notice_art[k]);
                a->notice_art[k] = NULL;
            }
        }
    }
}

/* RES0 interface+41 contains four interchangeable 8x16 fabric pieces
   and twelve frame pieces. Tile at a fixed integer pixel size and crop
   only the last repeat. Keep the hit rectangles independent of the art. */
static void woven_notice(App *a, TalkLayout *t, Viewport r) {
    load_notice_art(a);
    const uint8_t *tiles = a->notice_art[0];
    if (!tiles) { inset(a,r,0xff411616u); return; }
    const uint32_t *pal = a->game.palettes[a->palette];
    uint32_t seed = a->voice_random;
    enum { W = 24, H = 32 };
    for (int y=0; y<r.h; y+=H) for (int x=0; x<r.w; x+=W) {
        const uint8_t *fabric = tiles + 128*notice_tile(&seed,4);
        for (int j=0; j<H && y+j<r.h; ++j)
            for (int i=0; i<W && x+i<r.w; ++i)
                t->pixels[(r.y+y+j)*t->width+r.x+x+i] = pal[fabric[(j/2)*8+i/3]];
    }
    /* The original borders extend out from the cloth. Use the center
       section of each strip and keep its transparent outer edge. */
    for (int x=0; x<r.w; x+=8) {
        notice_piece(t,pal,tiles,9+notice_tile(&seed,2),r.x+x,r.y-16,8,16);
        notice_piece(t,pal,tiles,5+notice_tile(&seed,2),r.x+x,r.y+r.h,8,16);
    }
    for (int y=0; y<r.h; y+=16) {
        int row = r.y+(y+16>r.h ? r.h-16 : y);
        notice_piece(t,pal,tiles,12+notice_tile(&seed,2),r.x-8,row,8,16);
        notice_piece(t,pal,tiles,14+notice_tile(&seed,2),r.x+r.w,row,8,16);
    }
    notice_piece(t,pal,tiles,8,r.x-8,r.y-16,8,16);
    notice_piece(t,pal,tiles,11,r.x+r.w,r.y-16,8,16);
    notice_piece(t,pal,tiles,4,r.x-8,r.y+r.h,8,16);
    notice_piece(t,pal,tiles,7,r.x+r.w,r.y+r.h,8,16);
    if (a->notice_art[1]) {
        notice_piece(t,pal,a->notice_art[1],0,r.x-32,r.y+r.h/2-32,32,64);
        notice_piece(t,pal,a->notice_art[1],1,r.x+r.w,r.y+r.h/2-32,32,64);
    }
}

static void inventory_backdrop(App *a, Viewport r) {
    if (a->profile==PROFILE_CLASSIC) {
        box(a,r.x,r.y,r.w,r.h,0xff10151fu);
        return;
    }
    TalkLayout t = {.pixels=a->frame, .width=SCREEN_W, .height=SCREEN_H};
    woven_notice(a,&t,r);
}

static void notice_frame(App *a, TalkLayout *t, int height) {
    load_notice_art(a);
    const uint32_t *pal = a->game.palettes[a->palette];
    const uint8_t *tile = a->notice_art[0], *side = a->notice_art[1], *foot = a->notice_art[2];
    if (!tile || !side || !foot) {
        talk_fill(t,(Viewport){80,32,160,height},0xff411616u);
        return;
    }
    uint32_t seed = a->voice_random;
    int end = 32+height, middle = 32+(height-64)/2;
    notice_piece(t,pal,tile,8,72,16,8,16);
    notice_piece(t,pal,tile,11,240,16,8,16);
    notice_piece(t,pal,tile,4,72,end,8,16);
    notice_piece(t,pal,tile,7,240,end,8,16);
    notice_piece(t,pal,side,0,48,middle,32,64);
    notice_piece(t,pal,side,1,240,middle,32,64);
    notice_piece(t,pal,foot,0,120,end,80,55);
    for (int x = 80; x < 240; x += 8)
        notice_piece(t,pal,tile,9+notice_tile(&seed,2),x,16,8,16);
    for (int i = 0; i < 40; i += 8) {
        notice_piece(t,pal,tile,5+notice_tile(&seed,2),80+i,end,8,16);
        notice_piece(t,pal,tile,5+notice_tile(&seed,2),232-i,end,8,16);
    }
    for (int i = 0; i < middle-32; i += 16) {
        notice_piece(t,pal,tile,12+notice_tile(&seed,2),72,32+i,8,16);
        notice_piece(t,pal,tile,12+notice_tile(&seed,2),72,end-16-i,8,16);
        notice_piece(t,pal,tile,14+notice_tile(&seed,2),240,32+i,8,16);
        notice_piece(t,pal,tile,14+notice_tile(&seed,2),240,end-16-i,8,16);
    }
    for (int y = 32; y < end; y += 16)
        for (int x = 80; x < 240; x += 8)
            notice_piece(t,pal,tile,notice_tile(&seed,4),x,y,8,16);
}

static void opening_panel(App *a, TalkLayout *t, bool paint) {
    const uint8_t *face = !village_reply(a) && a->voice < campaign_size(&a->campaign) ? a->hud.portraits[a->voice] : NULL;
    if (t->scale == 1) {
        t->centered=true;
        t->speech = (Viewport){84,126,150,192};
        if (!paint) return;
        opening_scene(a);
        int lines = talk_rows(a,t,a->dialogue.text,150);
        int height = (94+12*((lines < 16 ? lines : 16)+1)+31)&~31;
        notice_frame(a,t,height);
        talk_art(t,a->game.palettes[a->palette],face,(Viewport){134,36,48,80});
        return;
    }
    if (face) { t->speech.x += 117; t->speech.w -= 117; }
    int lines = talk_rows(a,t,a->dialogue.text,t->speech.w);
    if (lines > t->speech.h/t->line) lines = t->speech.h/t->line;
    t->speech.y = 510-lines*t->line;
    if (t->speech.y > 410) t->speech.y = 410;
    t->speech.h = lines*t->line > 100 ? lines*t->line : 100;
    t->previous=(Viewport){490,532,96,38};
    t->next=(Viewport){596,532,96,38};
    t->exit=(Viewport){702,532,190,38};
    t->notice = (Viewport){65,529,414,44};
    if (!paint) return;
    opening_scene(a);
    int top = t->speech.y-24;
    box(a,0,top-8,SCREEN_W,SCREEN_H-top+8,0xff1a151bu);
    woven_notice(a,t,(Viewport){40,top+8,880,574-top});
    if (face) {
        inset(a,(Viewport){62,top+19,100,100},0xff100c10u);
        panel_image(a,face,48,80,(Viewport){64,top+21,96,96});
    }
    box(a,64,520,833,1,0xff775638u);
}

/* Definition strings can expose locations or a disguised actor's identity.
   Prefer the recruiting name or the visible role. Never guess a party voice. */
static const char *talk_speaker(App *a, bool opening, CampaignMember *person) {
    if (village_reply(a)) return "Villager";
    if (opening && a->voice < campaign_size(&a->campaign)) return a->campaign.party[a->voice].name;
    if (!a->dialogue.words || (a->dialogue.conversation == 23 && campaign_flag(&a->campaign,44))
        || a->dialogue_speaker >= a->map.placement_count || a->dialogue_level != a->level) return NULL;
    unsigned type = a->map.placements[a->dialogue_speaker].type_id;
    int id = person_template(type);
    if (id >= 0 && campaign_template(&a->game,(unsigned)id,person)) return person->name;
    switch (type) {
    case 34: case 70: return "Traveller";
    case 35: return "Brigand";
    case 36: case 66: return "Vistani";
    case 37: return "Bray Martikova";
    case 41: case 42: return "Priest";
    case 43: return "Ghost";
    case 50: return "Burgomaster";
    case 51: return "Captive";
    case 52: return "Pyoor";
    case 53: return "Elven warrior";
    case 54: return "Keeper";
    case 55: return campaign_flag(&a->campaign,39) ? "Man" : "Afflicted man";
    case 56: return "Old woman";
    case 57: return "Black mirror";
    case 59: case 60: return "Spirit";
    case 62: return "Strahd";
    case 65: return "Paladin";
    default: return NULL;
    }
}

static TalkLayout talk_layout(App *a, bool paint) {
    Dialogue *d = &a->dialogue;
    bool raw = classic_display(a);
    talk_load(a);
    TalkLayout t = raw
        ? (TalkLayout){.width=320,.height=400,.scale=1,.line=12,.pixels=a->classic_frame,
            .speech={175,32,123,168},.replies={21,221,276,78},.previous={169,317,36,19},
            .next={209,317,36,19},.exit={250,317,55,19},.notice={168,341,139,55}}
        : (TalkLayout){.width=960,.height=600,.scale=2,.line=24,.pixels=a->frame,
            .speech={522,44,378,250},.replies={58,332,844,118},.previous={498,475,112,38},
            .next={622,475,112,38},.exit={746,475,190,38},.notice={498,522,438,66}};
    t.glyph_height = 11*t.scale;
    t.serif = !raw && a->profile == PROFILE_ENHANCED;
    bool reading = t.serif && a->dialogue_style != TALK_ORIGINAL;
    if (reading) {
        t.tracking = 1;
        t.line = a->dialogue_style == TALK_CLEAR ? 32 : 28;
        if (a->dialogue_style == TALK_CLEAR && a->talk.glyphs) t.glyph_height = 30;
        t.speech = (Viewport){528,52,360,240};
        t.replies = (Viewport){60,334,840,112};
    }
    t.reply_line = reading ? 28 : t.line;
    if (!d->words) t.speech = raw ? (Viewport){20,36,280,164} : (Viewport){66,58,828,reading ? 256 : 228};
    t.pages = 1;
    bool opening = show_hud(a) && !d->words && d->stage == DIALOGUE_REPLY
        && ((d->text_id >= 658 && d->text_id <= 667 && (a->level == 22 || a->level == 23))
            || d->text_id == 734 || d->text_id == 798 || d->text_id == 799
            || village_reply(a) || d->party_portrait || (a->level == 2 && (d->text_id == 743 || d->text_id == 761)));
    if (opening) opening_panel(a,&t,paint);
    else if (paint) talk_background(a,&t);
    if (a->replacement_choice) {
        if (a->confirm_replace) {
            unsigned slot=a->confirm_replace-1;
            char text[96];
            unsigned id=a->campaign.companion[slot]-1;
            if (id<PARTY_TEMPLATES && reunion[id].level)
                snprintf(text,sizeof text,"Y   Send %.16s to %s?",a->campaign.party[slot].name,reunion[id].place);
            else snprintf(text,sizeof text,"This companion must stay.");
            t.choice[slot]=t.replies;
            if (paint) {
                talk_button(a,&t,t.choice[slot],text);
                talk_button(a,&t,t.exit,"Cancel");
            }
            return t;
        }
        int row = 0;
        for (unsigned i = 0; i < PARTY_CAPACITY; ++i) {
            if (!a->campaign.companion[i] || a->campaign.party[i].portrait_offset >= 2*PORTRAIT_SEX_STRIDE) continue;
            char text[48];
            snprintf(text,sizeof(text),"%u  REPLACE %.16s",i+1,a->campaign.party[i].name);
            t.choice[i] = (Viewport){t.replies.x,t.replies.y+row*(t.replies.h/2),t.replies.w,t.replies.h/2-2};
            if (paint) talk_button(a,&t,t.choice[i],text);
            ++row;
        }
        if (paint) talk_button(a,&t,t.exit,"Cancel");
        return t;
    }
    int line = 0;
    /* Retain the last speech page while paging through long responses. */
    int rows = talk_rows(a,&t,d->text,t.speech.w);
    unsigned last = rows ? (unsigned)((rows-1)/(t.speech.h/t.line)) : 0;
    talk_lines(a,&t,t.speech,&line,d->text,-1,d->page > last ? last : d->page,paint);
    CampaignMember person;
    const char *speaker = paint ? talk_speaker(a,opening,&person) : NULL;
    if (speaker && !rows) talk_lines(a,&t,t.speech,&line,speaker,-1,0,true);
    line = 0;

    if (d->stage == DIALOGUE_MENU) {
        /* A long speech cannot strand all the choices on an earlier page. */
        for (unsigned i = 0; i < d->choice_count; ++i)
            talk_lines(a,&t,t.replies,&line,d->choices[i].text,(int)i,d->page,paint);
        if (line && d->page > (unsigned)((line-1)/(t.replies.h/t.reply_line))) {
            unsigned final = (unsigned)((line-1)/(t.replies.h/t.reply_line));
            line = 0;
            for (unsigned i = 0; i < d->choice_count; ++i)
                talk_lines(a,&t,t.replies,&line,d->choices[i].text,(int)i,final,paint);
        }
    }
    if (raw && opening && t.pages==1 && !d->choice_count && !a->tome_page && a->message_time<=0) {
        /* Single party observations have no reply panel. Allow dismissal
           anywhere, including the former Continue rectangle. */
        t.exit=(Viewport){0,0,320,400};
        return t;
    }
    if (a->tome_page) ++t.pages;
    if (a->tome_page && d->page+1==t.pages) {
        t.previous=(Viewport){0};
        /* The full-page diagram used to rely on clicking the artwork.
           Keep the control below the last line of the inscription. */
        t.exit=raw ? (Viewport){207,350,72,24} : (Viewport){644,526,190,38};
        if (paint) {
            talk_art(&t,a->game.palettes[a->palette],a->tome_page,(Viewport){0,0,320,400});
            talk_button(a,&t,t.exit,"Continue");
        }
        return t;
    }
    if (paint) {
        if (raw && (a->message_time > 0 || t.pages > 1 || (speaker && rows)))
            talk_fill(&t,(Viewport){165,339,145,58},0xff241419u);
        for (unsigned i = 0; i < d->choice_count; ++i) {
            Viewport r = t.choice[i];
            if (talk_hit(r,a->talk.pointer_x,a->talk.pointer_y))
                talk_fill(&t,(Viewport){r.x-3*t.scale,r.y,t.scale,r.h},0xffffdc8bu);
        }
        /* Keep the same speech and response rectangles, page counts and
           Continue hit target. Temporary notices take priority. */
        if (speaker && rows && a->message_time <= 0) {
            talk_print(a,&t,t.notice.x,t.notice.y,speaker,strlen(speaker),0xffffdc8bu,false);
            t.notice.y += 14*t.scale;
        }
        if (a->message_time <= 0 && t.pages > 1) {
            char page[40];
            snprintf(page,sizeof(page),"Page %u of %u",d->page+1,t.pages);
            talk_print(a,&t,t.notice.x,t.notice.y,page,strlen(page),0xffffdc8bu,false);
        }
        if (a->message_time > 0) {
            line = 0;
            talk_lines(a,&t,t.notice,&line,a->message,-2,0,true);
        }
        if (d->page) talk_button(a,&t,t.previous,"Back");
        if (d->page+1 < t.pages) talk_button(a,&t,t.next,"Next");
        if (d->party && d->stage == DIALOGUE_MENU) talk_button(a,&t,t.exit,"Esc: Leave");
        if (d->stage == DIALOGUE_REPLY && d->page+1 == t.pages) talk_button(a,&t,t.exit,"Continue");
    }
    return t;
}

static float talk_y(const App *a, float y) {
    return classic_display(a) ? y*CLASSIC_H/CLASSIC_DISPLAY_H : y;
}

static void click_dialogue(App *a, float x, float y) {
    if (a->dialogue.stage==DIALOGUE_SIGN) { a->dialogue=(Dialogue){0}; return; }
    if (mist_playing(a)) { skip_mist(a); return; }
    Dialogue *d = &a->dialogue;
    TalkLayout t = talk_layout(a,false);
    if (a->replacement_choice) {
        if (talk_hit(t.exit,x,y)) a->confirm_replace = a->replacement_choice = 0;
        else for (unsigned i = 0; i < PARTY_CAPACITY; ++i)
            if (talk_hit(t.choice[i],x,y)) { replace_companion(a,i); break; }
        return;
    }
    if (d->page && talk_hit(t.previous,x,y)) --d->page;
    else if (d->page+1 < t.pages && talk_hit(t.next,x,y)) ++d->page;
    else if (d->stage == DIALOGUE_REPLY) {
        if (d->page+1 == t.pages && talk_hit(t.exit,x,y)) finish_dialogue(a);
    } else if (d->stage == DIALOGUE_MENU) {
        if (d->party && talk_hit(t.exit,x,y)) leave_conversation(a);
        else for (unsigned i = 0; i < d->choice_count; ++i)
            if (talk_hit(t.choice[i],x,y)) { choose_dialogue(a,i); break; }
    }
}

static void render_dialogue(App *a) {
    talk_layout(a,true);
}

static const char *magic_hand_label(int id) {
    switch (id) {
    case HAND_CHILL: return "CHILL";
    case HAND_VAMPIRIC: return "DRAIN";
    case HAND_CLAWS: return "CLAWS";
    case HAND_LIGHT: case HAND_SERIOUS: case HAND_CRITICAL: return "WOUND";
    case HAND_HARM: return "HARM";
    case HAND_FLAME: return "FLAME";
    case HAND_LICH: return "LICH";
    case MAGIC_STONE: return "STONE";
    default: return NULL;
    }
}

static const char *condition_text(const CampaignMember *pc) {
    if (!pc->hp) return "DEAD";
    if (pc->conditions & PARALYZED) return "PARALYZED";
    if (pc->conditions & POISONED) return pc->slow_poison_until ? "SLOWED POISON" : "POISONED";
    if (pc->conditions & DISEASED) return "DISEASED";
    if (pc->divine.hidden_until) return "VEILED";
    if (pc->divine.fortified) return "FORTIFIED";
    if (pc->negative_plane) return "PROTECTED";
    if (pc->stoneskin) return "STONESKIN";
    if (pc->scales_until) return "DRAGON SCALES";
    return pc->shield_until ? "SHIELD" : "";
}

static void render_hud_status(App *a, const char *prompt) {
    const uint32_t *pal = a->game.palettes[a->palette];
    if (!a->classic_frame) a->classic_frame = calloc(CLASSIC_W*CLASSIC_H, sizeof(*a->classic_frame));
    if (!a->classic_frame) return;
    /* The world stays at Enhanced resolution. Composite the themed DOS
       panel once in VGA coordinates, then scale only the lower strip. */
    for (int i = 260*CLASSIC_W; i < CLASSIC_H*CLASSIC_W; ++i) a->classic_frame[i] = pal[0];
    hud_draw_panel(&a->hud, &a->campaign, a->classic_frame, pal);
    hud_instruments(&a->hud, &a->inventory_art, &a->game, &a->campaign,
                    a->classic_frame, a->palette, a->yaw);
    for (int y = 390; y < SCREEN_H; ++y) {
        const uint32_t *src = a->classic_frame + (2*y/HUD_SCALE)*CLASSIC_W;
        uint32_t *dst = a->frame + y*SCREEN_W;
        for (int x = 0; x < CLASSIC_W; ++x)
            dst[3*x] = dst[3*x+1] = dst[3*x+2] = src[x];
    }
    const unsigned members = campaign_size(&a->campaign);
    const uint32_t ink = 0xffe7dcc5u, gold = 0xffd7c49fu;
    for (unsigned i = 0; i < members; ++i) {
        const CampaignMember *pc = &a->campaign.party[i];
        int x = (int)hud_party_offset(i)*HUD_SCALE + HUD_PORTRAIT_X*HUD_SCALE;
        int filled = (int)hud_health_rows(pc)*HUD_SCALE/2;
        const uint8_t *face = live_face(a,i);
        enhanced_face(a,face,pal,x,468,132,pc);
        box(a,x+132,468,12,120-filled,0xff161218u);
        box(a,x+132,588-filled,12,filled,pal[hud_health_rows(pc)>20 ? 0x43 : 0x57]);
        if (a->spell_fx.duration && !campaign_aimed_spell(a->spell_fx.spell) && (a->spell_fx.target==i
            || a->spell_fx.spell==SPELL_PRAYER || a->spell_fx.spell==SPELL_PRIEST_DISPEL || a->spell_fx.spell==SPELL_DISPEL))
            spell_portrait(a->frame+468*SCREEN_W+x+6,SCREEN_W,a->spell_fx);
        if (campaign_invisible(&a->campaign)) {
            box(a,x,520,132,15,0xff1e1937u);
            label(a,x+4,523,"INVISIBLE",1,0xffc7b4ffu);
        }
        if (pc->negative_plane && a->profile==PROFILE_ENHANCED) {
            char ward[24]="DRAIN WARD  1 HIT";
            if (pc->plane_until) {
                unsigned seconds=(unsigned)((pc->plane_until-a->campaign.combat_tick+17)/18);
                snprintf(ward,sizeof ward,"DRAIN WARD %u:%02u%s",seconds/60,seconds%60,pc->plane_spent ? "" : " +");
            }
            box(a,x,468,132,14,0xff15263bu);
            label(a,x+4,471,ward,1,0xffffe7a9u);
        }
        if (pc->haste_until || pc->speed_until) {
            box(a,x+96,484,36,13,0xff24191au);
            label(a,x+101,486,"FAST",1,0xffffce64u);
        }
        const DivineState *d=&pc->divine;
        if (d->aid_until || d->bless_until || d->prayer_until) {
            char aid[16]="";
            if (d->aid_until) snprintf(aid,sizeof aid,"AID+%u",d->aid_hp);
            char effects[34];
            snprintf(effects,sizeof effects,"%s%s%s",d->bless_until ? "BLESS " : "",
                     d->prayer_until ? "PRAYER " : "",aid);
            box(a,x,552,132,15,0xff332411u);
            label(a,x+4,556,effects,1,0xffffda85u);
        }
        char status[32];
        if (pc->drain_hp || pc->draw_bonus[0] || pc->draw_bonus[1]) {
            if (pc->drain_hp) snprintf(status,sizeof status,"DRAIN +%u HP",pc->drain_hp);
            else snprintf(status,sizeof status,"STR +%u  DEX +%u",pc->draw_bonus[0],pc->draw_bonus[1]);
            box(a,x,536,132,15,0xff291228u);
            label(a,x+4,540,status,1,0xffffb9d8u);
        }
        /* Show both independent deadlines, including after a weapon swap. */
        for (unsigned h=0;h<PARTY_HANDS && campaign_can_act(pc);++h) {
            if (pc->hand_ready[h]<=a->campaign.combat_tick) {
                const char *magic=magic_hand_label(pc->inventory[HAND_RIGHT+h]);
                if (magic) {
                    int left=x+6+62*(int)h;
                    snprintf(status,sizeof status,"%c %s",h ? 'X' : 'Z',magic);
                    box(a,left,468,58,15,0xff191b32u);
                    label(a,left+5,472,status,1,0xff98e8ffu);
                }
                continue;
            }
            uint64_t ticks=pc->hand_ready[h]-a->campaign.combat_tick;
            double seconds=ticks*CAMPAIGN_TICK_SECONDS-a->campaign.combat_remainder;
            char timer[20];
            snprintf(timer,sizeof timer,"%c %.1fS",h ? 'X' : 'Z',ceil(seconds*10)/10);
            int left=x+6+62*(int)h;
            box(a,left,468,58,15,0xff24191au);
            box(a,left,468,58,1,0xffbb8750u);
            label(a,left+10,472,timer,1,0xffffd48au);
        }
        const char *condition = condition_text(pc);
        /* The old badge covers the muzzle. Retain the fallback for a missing tile. */
        if (pc->form && face == a->hud.portraits[i] && !*condition && campaign_participates(pc)) {
            box(a,x,568,132,20,0xff15221cu);
            label(a,x+26,571,shape_name(pc->form),2,0xffffe6afu);
            static const unsigned paw[]={0x24,0x5a,0x5a,0x18,0x3c,0x7e,0x66};
            for (int j=0;j<7;j++) for (int i=0;i<8;i++)
                if (paw[j]&(1<<i)) box(a,x+4+2*i,571+2*j,2,2,0xffcad6aau);
        }
        if (*condition || !pc->hp) {
            box(a,x,568,132,20,0xff21191du);
            if (pc->stoneskin && !strcmp(condition,"STONESKIN")) {
                char status[24];
                snprintf(status,sizeof status,"STONESKIN %u",pc->stoneskin);
                label(a,x+4,574,status,1,gold);
            } else label(a,x+4,571,pc->hp ? condition : "DOWN",strlen(condition)>10 ? 1 : 2,gold);
        }
    }

    if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
        char clock[12];
        unsigned minute=(unsigned)(60*a->campaign.hour_elapsed/CAMPAIGN_SECONDS_PER_HOUR);
        snprintf(clock,sizeof clock,"%02u:%02u",a->campaign.hour%24,minute%60);
        box(a,335,412,68,21,0xff443733u);
        box(a,337,414,64,17,0xff231d1bu);
        reading(a,337,414,64,17,1,clock,0xffefd098u);
    }
    /* Leave the moving compass and the pad clear, even with four heroes. */
    load_notice_art(a);
    const uint8_t *cloth = a->notice_art[0];
    for (int y=0; y<18; ++y) for (int x=6; x<954; ++x)
        a->frame[(391+y)*SCREEN_W+x] = cloth ? pal[cloth[128*((x/24)%4)+8*(y/2)+(x/3)%8]] : 0xff411616u;
    bool feedback=a->message_time>0 || prompt;
    a->hud_shortcuts=members==2 || !feedback;
    if (!a->hud_shortcuts) {
        const char *text = a->message_time>0 ? a->message : prompt;
        reading(a,12,391,936,17,1,text,ink);
    } else {
        for (unsigned i=0; i<members; ++i) {
            const CampaignMember *pc=&a->campaign.party[i];
            int x=(int)hud_party_offset(i)*HUD_SCALE+12;
            char status[32];
            snprintf(status,sizeof status,"%d/%d",pc->hp,pc->max_hp);
            int hp=reading_width(status,17);
            if (hp>72) hp=72;
            char short_name[sizeof pc->name+4];
            snprintf(short_name,sizeof short_name,"%s",pc->name);
            for (int n=(int)strlen(pc->name)-1;n>0 && reading_width(short_name,14)>140-hp;--n)
                strcpy(short_name+n,"...");
            reading(a,x,391,140-hp,17,0,short_name,0xffffefd6u);
            reading(a,x+146-hp,391,hp,17,2,status,0xffffd384u);
        }
        reading(a,340,391,64,17,1,"M Map",ink);
        reading(a,436,391,74,17,1,"B Book",ink);
        reading(a,544,391,90,17,1,a->classic_travel.discrete ? "G Smooth" : "G Grid",ink);
        if (members==2 && (prompt || a->message_time>0)) {
            TalkLayout t = {.pixels=a->frame, .width=SCREEN_W, .height=SCREEN_H};
            woven_notice(a,&t,(Viewport){668,428,256,144});
            if (a->message_time>0) dialogue_lines(a,676,435,a->message,20,5);
            if (prompt && (a->message_time<=0 || prompt!=a->message))
                dialogue_lines(a,676,a->message_time>0 ? 514 : 435,prompt,20,a->message_time>0 ? 4 : 8);
        }
    }
}

static void render_level_notice(App *a) {
    if (a->level_time<=0 || a->profile!=PROFILE_ENHANCED || a->help || a->eye.active
        || a->dialogue.stage!=DIALOGUE_CLOSED || a->pause.mode!=PAUSE_CLOSED) return;
    unsigned pulse = (unsigned)(128+110*cos(a->level_time*2*PI));
    uint32_t gold = sky_mix(0xffcc802bu,0xffffef9bu,pulse);
    char lines[PARTY_CAPACITY][112];
    int count = 0;
    for (unsigned i=0; i<campaign_size(&a->campaign); ++i) {
        const CampaignMember *pc = &a->campaign.party[i];
        const LevelGain *gain = &a->gains[i];
        if (gain->portrait!=pc->portrait_offset) continue;
        char *line = lines[count];
        size_t used = 0;
        for (unsigned j=0; j<PARTY_CLASSES; ++j) {
            if (!gain->levels[j]) continue;
            char name[20];
            if (druid(pc)) strcpy(name,"Druid");
            else if (bard(pc)) strcpy(name,"Bard");
            else stat_text(a,0x15+pc->classes[j],name,sizeof name,"Class");
            snprintf(line+used,sizeof lines[0]-used,"%s%s%s %u",used ? "" : pc->name,
                     used ? "  /  " : "     ",name,gain->levels[j]);
            used = strlen(line);
        }
        if (!used) continue;
        ++count;
        int x = (int)(hud_party_offset(i)+HUD_PORTRAIT_X)*HUD_SCALE;
        int y = HUD_PORTRAIT_Y*HUD_SCALE, w = (HUD_PORTRAIT_W-4)*HUD_SCALE, h = HUD_PORTRAIT_H*HUD_SCALE;
        box(a,x,y,w,2,gold);
        box(a,x,y+h-2,w,2,gold);
        box(a,x,y,2,h,gold);
        box(a,x+w-2,y,2,h,gold);
    }
    if (!count) return;
    TalkLayout t = {.pixels=a->frame, .width=SCREEN_W, .height=SCREEN_H};
    Viewport r = {(SCREEN_W-448)/2,a->stats.text[0] ? 50 : 26,448,34+22*count};
    woven_notice(a,&t,r);
    reading(a,r.x,r.y+1,r.w,25,1,"Level up",0xffffdf88u);
    for (int i=0; i<count; ++i)
        reading(a,r.x+6,r.y+28+22*i,r.w-12,20,1,lines[i],0xffffefd6u);
}

enum { BOOK_LEFT = 42, BOOK_ROW = 47, BOOK_ROW_HEIGHT = 10, BOOK_PLAN = 199, BOOK_CAST = 254 };

static bool both_books(const App *a) {
    const CampaignMember *pc = &a->campaign.party[a->spell_member];
    return opening_class(pc,3) && opening_class(pc,4);
}

static unsigned member_book(const App *a) {
    if (bard(a->campaign.party+a->spell_member)) return SPELL_MAGE;
    if (a->prayer_page && both_books(a)) return SPELL_PRIEST;
    return campaign_spell_slots(&a->game, &a->campaign.party[a->spell_member], SPELL_MAGE, 0)
        ? SPELL_MAGE : SPELL_PRIEST;
}

/* Consult the same class and attribute limits as preparation. A mage can
   learn a scroll long before gaining a slot for its tier. */
static bool book_requirement(const App *a, char *message, size_t size) {
    unsigned book=member_book(a), tier=a->spell_tier;
    CampaignMember pc=a->campaign.party[a->spell_member];
    if (tier>=SPELL_TIERS || !a->game.original.book_entries[book][tier]
        || campaign_spell_slots(&a->game,&pc,book,tier)) return false;
    for (unsigned i=0;i<PARTY_CLASSES;++i) {
        if (druid(&pc)) {
            snprintf(message,size,tier>=6 ? "OUTSIDE DRUID BOOK" : "DRUID NEEDS A HIGHER LEVEL");
            return true;
        }
        if (bard(&pc)) {
            if (tier<3) snprintf(message,size,"BARD LEVEL %u, INT 13",2+3*tier);
            else snprintf(message,size,"OUTSIDE BARD BOOK");
            return true;
        }
        bool paladin=book==SPELL_PRIEST && pc.classes[i]==1;
        if (!paladin && pc.classes[i]!=(book==SPELL_MAGE ? 4 : 3)) continue;
        for (unsigned level=pc.levels[i]+1;level<=20;++level) {
            pc.levels[i]=(uint8_t)level;
            if (campaign_spell_slots(&a->game,&pc,book,tier)) {
                snprintf(message,size,"%s LEVEL %u",book==SPELL_MAGE ? "MAGE" : paladin ? "PALADIN" : "CLERIC",level);
                return true;
            }
        }
        if (book==SPELL_MAGE && a->game.original.mage_slots[19][tier]) {
            snprintf(message,size,"LOW INT");
            return true;
        }
    }
    return false;
}

static unsigned book_spell_at(const App *a, unsigned row) {
    return member_book(a)*SPELLS_PER_BOOK+a->spell_tier*SPELLS_PER_TIER+row;
}

static void spell_name(App *a, unsigned spell, char *name, size_t size) {
    if (!gd_text(&a->game, 0x42+spell, name, size)) snprintf(name, size, "SPELL %u", spell);
}

static void load_interface_art(GameData *game, Wall *image, unsigned archive, unsigned id,
                               unsigned width, unsigned height) {
    if (image->pixels || image->width) return;
    image->width = 1; /* Cache failed lookups as well. */
    for (unsigned i = 0; i < game->image_count; ++i) {
        GdImageRef ref = game->images[i];
        if (ref.archive == archive && ref.index == id && (!width || ref.width == width)
            && (!height || ref.height*ref.count == height)) {
            if (!gd_decode_image(game, i, &image->pixels, &image->width, &image->height)) game->error[0] = '\0';
            return;
        }
    }
}

static void spellbook_palette(const GameData *game, unsigned book, uint32_t out[256]) {
    unsigned index = book == SPELL_MAGE ? 11 : 10;
    if (index >= game->palette_count) index = 0;
    memcpy(out, game->palettes[index], sizeof(game->palettes[index]));
    /* C+0x5440 scales the first 236 colors by 6/8 in VGA DAC units. */
    for (unsigned i = 0; i < 236; ++i) {
        uint32_t rgb = out[i];
        out[i] = 0xff000000u;
        for (unsigned shift = 0; shift < 24; shift += 8) {
            unsigned channel = (rgb >> shift) & 255;
            unsigned dac = (channel*63+254)/255;
            out[i] |= ((dac*6/8)*255/63) << shift;
        }
    }
}

static void draw_interface_art(App *a, const Wall *image, const uint32_t palette[256],
                               int x, int y, unsigned start, unsigned rows, bool mask) {
    if (!image->pixels || !rows || start+2*(rows-1) >= image->height) return;
    for (unsigned j = 0; j < rows; ++j) {
        const uint8_t *row = image->pixels+(start+2*j)*image->width;
        for (unsigned i = 0; i < image->width; ++i)
            if (!mask || row[i] != 254)
                box(a, (x+(int)i)*HUD_SCALE, (y+(int)j)*HUD_SCALE, HUD_SCALE, HUD_SCALE, palette[row[i]]);
    }
}

static int spell_tab_width(const App *a) {
    return 224/(int)campaign_size(&a->campaign);
}

#include "spell_notes.h"
#include "classic_planning.h"

static void render_spellbook(App *a) {
    uint32_t palette[256];
    unsigned book = member_book(a);
    unsigned base = a->game.interface_base+(book == SPELL_MAGE ? 0x32 : 0x30);
    Wall *tabs = &a->magic_tabs[book];
    spellbook_palette(&a->game, book, palette);
    box(a, 0, 0, SCREEN_W, SCREEN_H, palette[0]);
    for (unsigned half = 0; half < 2; ++half) {
        Wall *image = &a->magic_art[book][half];
        load_interface_art(&a->game, image, 0, base+half, HUD_WIDTH, 200);
        if (a->planning) continue;
        draw_interface_art(a, image, palette, 0, 100*(int)half, 0, 100, false);
    }
    if (a->planning) { classic_plan(a,palette,0,0); return; }
    if (a->profile==PROFILE_CLASSIC) label(a,126,16,"L  ALL LEVELS",2,0xffffe8aeu);
    {
        /* Preserve the original illustration through the writing area. */
        unsigned shift=a->profile==PROFILE_CLASSIC ? 1 : 2;
        uint32_t mask=shift==1 ? 0x007f7f7fu : 0x003f3f3fu;
        for (int y=15*HUD_SCALE; y<166*HUD_SCALE; ++y)
            for (int x=38*HUD_SCALE; x<282*HUD_SCALE; ++x) {
                uint32_t *pixel=a->frame+y*SCREEN_W+x;
                *pixel=0xff0e090bu+((*pixel>>shift)&mask);
            }
    }
    const uint32_t ink = 0xfff0e2c6u, dim = 0xffbaa98bu, accent = 0xfff7ce87u;
    load_interface_art(&a->game, tabs, 0, a->game.interface_base+0x4a+(book == SPELL_MAGE), 48, 28);
    unsigned members = campaign_size(&a->campaign);
    for (unsigned i = 0; i < members; ++i) {
        int x = BOOK_LEFT+spell_tab_width(a)*(int)i;
        draw_interface_art(a, tabs, palette, x, 18, i == a->spell_member ? 14 : 0, 7, true);
        const char *name = a->campaign.party[i].name;
        int scale = (int)strlen(name)*12 <= (spell_tab_width(a)-3)*HUD_SCALE ? 2 : 1;
        if (a->profile==PROFILE_ENHANCED)
            reading(a,(x+2)*HUD_SCALE,54,132,20,1,name,a->spell_member==i ? accent : ink);
        else label(a, (x+3)*HUD_SCALE, 19*HUD_SCALE, name, scale,
              a->spell_member == i ? accent : ink);
    }
    const CampaignMember *pc = &a->campaign.party[a->spell_member];
    if (a->pending_spell) {
        char name[45];
        spell_name(a, a->pending_spell-1, name, sizeof(name));
        label(a, BOOK_LEFT*HUD_SCALE, 38*HUD_SCALE, name, 2, ink);
        label(a, BOOK_LEFT*HUD_SCALE, 54*HUD_SCALE, "CHOOSE A TARGET", 2, ink);
        for (unsigned i = 0; i < members; ++i) {
            char member[49];
            const CampaignMember *target = &a->campaign.party[i];
            snprintf(member, sizeof(member), "%u %.16s %d/%d %.13s", i+1, target->name, target->hp, target->max_hp,condition_text(target));
            label(a, BOOK_LEFT*HUD_SCALE, (70+13*(int)i)*HUD_SCALE, member, 2, campaign_spell_target(target,a->pending_spell-1) ? ink : dim);
        }
        label(a, BOOK_LEFT*HUD_SCALE, 152*HUD_SCALE, "ESC CANCEL", 2, ink);
    } else {
        char header[90];
        snprintf(header, sizeof(header), "%s TIER %u          PLANNED %u/%u",
                 druid(pc) ? "DRUID" : bard(pc) ? "BARD" : book == SPELL_MAGE ? "MAGE" : "PRIEST", a->spell_tier+1,
                 campaign_spell_planned(&a->game, pc, book, a->spell_tier), campaign_spell_slots(&a->game, pc, book, a->spell_tier));
        if (both_books(a))
            label(a,212*HUD_SCALE,30*HUD_SCALE,book == SPELL_MAGE ? "RESELECT FOR PRAY" : "RESELECT FOR MAGE",1,accent);
        label(a, BOOK_LEFT*HUD_SCALE, 30*HUD_SCALE, "-", 2, accent);
        label(a, (BOOK_LEFT+10)*HUD_SCALE, 30*HUD_SCALE, "+", 2, accent);
        label(a, (BOOK_LEFT+23)*HUD_SCALE, 30*HUD_SCALE, header, 2, ink);
        label(a, BOOK_LEFT*HUD_SCALE, 40*HUD_SCALE, "SPELL", 2, dim);
        label(a, BOOK_PLAN*HUD_SCALE, 40*HUD_SCALE, "PLAN   READY", 2, dim);
        char requirement[24];
        bool locked=book_requirement(a,requirement,sizeof requirement);
        bool armored=book==SPELL_MAGE && campaign_mage_blocked(&a->game,pc);
        bool known = false;
        for (unsigned i = 0; i < SPELLS_PER_TIER; ++i) {
            unsigned spell = book_spell_at(a, i), state = pc->spellbook[book][spell%SPELLS_PER_BOOK];
            if ((state & 15) == 15) continue;
            known = true;
            char name[45], counts[24];
            int y = (BOOK_ROW+BOOK_ROW_HEIGHT*(int)i)*HUD_SCALE;
            bool supported = campaign_spell_supported(spell);
            spell_name(a, spell, name, sizeof(name));
            bool gated=(locked || armored) && !campaign_class_power(spell);
            if (a->profile==PROFILE_ENHANCED)
                reading(a,BOOK_LEFT*HUD_SCALE,y-3,452,21,0,name,supported && !gated ? (a->book_hover==i+1 ? accent : ink) : dim);
            else panel_text(a,BOOK_LEFT*HUD_SCALE,y,430,19,name,supported && !gated ? ink : dim,false);
            if (!supported) snprintf(counts, sizeof(counts), "UNAVAILABLE");
            else if (gated && locked) snprintf(counts,sizeof counts,"%s",requirement);
            else if (armored && a->profile==PROFILE_ENHANCED)
                snprintf(counts,sizeof counts,"ARMOR / PLAN ONLY");
            else if (campaign_class_power(spell))
                snprintf(counts,sizeof counts,"%s",spell==SPELL_TURN ? "ABILITY" : state>>4 ? "READY" : "USED");
            else snprintf(counts, sizeof(counts), "- %u +    %u", state & 15, state >> 4);
            if (a->profile==PROFILE_ENHANCED && (gated || !supported || campaign_class_power(spell)))
                reading(a,BOOK_PLAN*HUD_SCALE,y-3,156,20,0,counts,supported && !gated ? ink : dim);
            else if (a->profile==PROFILE_CLASSIC) panel_text(a,BOOK_PLAN*HUD_SCALE,y,149,18,counts,supported && !gated ? ink : dim,false);
            else label(a, BOOK_PLAN*HUD_SCALE, y, counts, 2, supported && !gated ? ink : dim);
            if (campaign_spell_status(&a->game, &a->campaign, a->spell_member, spell) == CAST_OK)
                label(a, BOOK_CAST*HUD_SCALE, y, "CAST", 2, accent);
        }
        if (!known) label(a, BOOK_LEFT*HUD_SCALE, 52*HUD_SCALE, locked ? requirement : "NO KNOWN SPELLS", 2, dim);
        label(a, BOOK_LEFT*HUD_SCALE, 152*HUD_SCALE, "R REST", 2, accent);
        unsigned days = campaign_recovery_days(&a->campaign);
        if (days) {
            snprintf(header, sizeof(header), "H HEAL  %u DAY%s", days, days == 1 ? "" : "S");
            label(a, 105*HUD_SCALE, 152*HUD_SCALE, header, 2, accent);
        }
        label(a, 218*HUD_SCALE, 152*HUD_SCALE, "ESC BACK", 2, ink);
        if (members > CAMPAIGN_FOUNDERS) {
            for (unsigned i = 0; i < members; ++i) {
                const CampaignMember *m = &a->campaign.party[i];
                if (!m->spell_armor && !m->blur_until) continue;
                snprintf(header,sizeof(header),"%u ARMOR %u%s",i+1,m->spell_armor,m->blur_until ? " BLUR" : "");
                label(a,(BOOK_LEFT+(int)i*spell_tab_width(a))*HUD_SCALE,160*HUD_SCALE,header,1,ink);
            }
        } else if (a->campaign.party[0].spell_armor || a->campaign.party[1].spell_armor) {
            snprintf(header, sizeof(header), "ARMOR REMAINING  %u / %u",
                     a->campaign.party[0].spell_armor, a->campaign.party[1].spell_armor);
            label(a, BOOK_LEFT*HUD_SCALE, 160*HUD_SCALE, header, 2, ink);
        }
        if (members == CAMPAIGN_FOUNDERS && (a->campaign.party[0].blur_until || a->campaign.party[1].blur_until)) {
            snprintf(header, sizeof(header), "BLUR  %s / %s", a->campaign.party[0].blur_until ? "ON" : "-",
                     a->campaign.party[1].blur_until ? "ON" : "-");
            label(a, 182*HUD_SCALE, 160*HUD_SCALE, header, 2, ink);
        }
    }
    bool offer_camp=!a->pending_spell && campaign_recovery_days(&a->campaign);
    bool wait=!a->pending_spell && a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD;
    if (a->profile==PROFILE_ENHANCED && (a->camp.active || a->message_time>0 || offer_camp || wait))
        box(a, 38*HUD_SCALE, 168*HUD_SCALE, 244*HUD_SCALE, 12*HUD_SCALE, 0xff181618u);
    if (a->camp.active) {
        char header[90];
        if (a->camp.poison_prompt) snprintf(header,sizeof header,"POISON! Y CONTINUE   ESC STOP");
        else if (a->wake_hour)
            snprintf(header,sizeof header,"WAITING UNTIL %02u:00   ESC STOP",a->wake_hour);
        else snprintf(header,sizeof header,"CAMPING  %u HOURS  %u CURES  ESC STOP",a->camp.elapsed/60,a->camp.casts);
        label(a,BOOK_LEFT*HUD_SCALE,171*HUD_SCALE,header,2,accent);
    } else if (a->message_time > 0) {
        if (a->profile==PROFILE_ENHANCED) reading(a,126,510,710,21,0,a->message,ink);
        else label(a, BOOK_LEFT*HUD_SCALE, 171*HUD_SCALE, a->message, 2, ink);
    } else if (wait) {
        if (offer_camp) reading(a,126,510,184,21,0,"C Heal in camp",accent);
        reading(a,318,510,250,21,1,"M Morning 06:00",accent);
        reading(a,573,510,260,21,1,"E Evening 21:00",accent);
    } else if (offer_camp)
        label(a,BOOK_LEFT*HUD_SCALE,171*HUD_SCALE,"C CAMP WITH HEALING SPELLS",2,accent);
    if (a->profile==PROFILE_ENHANCED) book_notes(a,book);
}

enum { CREATION_X = 20, CREATION_ROW = 66, CREATION_LINE = 14, CREATION_ACTION = 178 };

/* The first spread includes locked originals. Keep every existing page,
   position and shortcut, then append both cards in the first free slots.
   The final page is one PREV away even for a long combination list. */
enum { CLASS_PAGE_SIZE = 6 };
static unsigned class_catalogue(const App *a, CreationClass *out) {
    unsigned count = 0;
    for (unsigned i = 0; i < CREATION_CLASSES; ++i) {
        if (i == CREATE_BARD || i == CREATE_DRUID) continue;
        if (i < CLASS_PAGE_SIZE || campaign_creation_class(&a->game, a->creation.race, (CreationClass)i))
            out[count++] = (CreationClass)i;
    }
    if (a->game.bard_mode && a->creation.table) out[count++] = CREATE_BARD;
    if (a->game.druid_mode && a->creation.table) out[count++] = CREATE_DRUID;
    return count;
}

static CreationClass class_choice(const App *a, unsigned row) {
    CreationClass choices[CREATION_CLASSES];
    unsigned index = a->creation.class_page*CLASS_PAGE_SIZE+row;
    return index < class_catalogue(a, choices) ? choices[index] : CREATION_CLASSES;
}

static unsigned class_pages(const App *a) {
    CreationClass choices[CREATION_CLASSES];
    return (class_catalogue(a, choices)+CLASS_PAGE_SIZE-1)/CLASS_PAGE_SIZE;
}

static void creation_class_name(GameData *game, CreationClass profession, char name[40]) {
    if (profession==CREATE_DRUID) {strcpy(name,"DRUID");return;}
    if (profession==CREATE_BARD) {strcpy(name,"BARD");return;}
    const uint8_t *ids = campaign_creation_slots(profession);
    name[0] = 0;
    for (unsigned i = 0; ids && i < PARTY_CLASSES && ids[i] < 6; ++i) {
        char part[16];
        if (!gd_text(game, 21+ids[i], part, sizeof part)) return;
        size_t used = strlen(name);
        snprintf(name+used, 40-used, "%s%s", i ? "/" : "", part);
    }
}

static void creation_label(App *a, int x, int y, const char *value, uint32_t ink) {
    if (a->profile==PROFILE_ENHANCED)
        reading(a,x*HUD_SCALE,y*HUD_SCALE-2,SCREEN_W-x*HUD_SCALE-8,19,0,value,ink);
    else label(a, x*HUD_SCALE, y*HUD_SCALE, value, 2, ink);
}

static void creation_portrait(App *a, const CampaignMember *member, int x, int y) {
    unsigned face = (unsigned)member->portrait_offset;
    if (face >= 2*PORTRAIT_SEX_STRIDE) return;
    Wall *art = &a->creation.portraits[face];
    load_interface_art(&a->game, art, 1, a->game.portrait_base+face, 48, 80);
    const uint32_t *pal=a->game.palettes[8 < a->game.palette_count ? 8 : 0];
    if (a->profile==PROFILE_ENHANCED)
        enhanced_face(a,art->pixels,pal,x*HUD_SCALE,y*HUD_SCALE,48*HUD_SCALE,NULL);
    else draw_interface_art(a,art,pal,x,y,0,40,false);
}

/* CODE.1 C+0x45fc presents two deals before entering the builder.
   The original uses 320 columns and 400 VGA scanlines. */
enum { DEAL_FRAMES = 70, TABLE_W = 800, TABLE_X = (SCREEN_W-TABLE_W)/2 };

static bool prepare_cards(App *a) {
    CharacterCreation *c = &a->creation;
    if (a->game.palette_count <= 8) return false;
    for (unsigned i = 0; i < 62; ++i) {
        if (i == 22 || i == 23 || i == 26 || i == 29 || (i >= 39 && i < 49 && i != 42)) continue;
        Wall *art = &c->cards[i];
        load_interface_art(&a->game, art, 7, i, 0, 0);
        if (!art->pixels || art->width > 320 || art->height > 400) return false;
    }
    for (unsigned i = 0; i < 4; ++i)
        if (!gd_text(&a->game, 38+i, c->prompts[i], sizeof(c->prompts[i]))) return false;
    c->deal_start = SDL_GetTicksNS();
    c->stage = CREATION_DEAL;
    c->table = true;
    return true;
}

static void card_art(App *a, unsigned id, int x, int y) {
    const Wall *art = &a->creation.cards[id];
    for (unsigned j = 0; j < art->height; ++j) {
        int row = y+(int)j;
        if (row < 0 || row >= 400) continue;
        for (unsigned i = 0; i < art->width; ++i) {
            unsigned pixel = art->pixels[j*art->width+i];
            int col = x+(int)i;
            if (pixel == 254 || col < 0 || col >= 320) continue;
            int left = col*TABLE_W/320, top = row*SCREEN_H/400;
            box(a, TABLE_X+left, top, (col+1)*TABLE_W/320-left, (row+1)*SCREEN_H/400-top,
                a->game.palettes[8][pixel]);
        }
    }
}

static void draw_card(App *a, unsigned slot, unsigned id) {
    OriginalPosition pos = a->game.original.cards[slot];
    card_art(a, id, pos.x, pos.y);
}

#include "minstrel.h"
#include "keeper.h"

typedef struct { CreationClass id; const char *caption; const unsigned char (*art)[36]; } ExtraFace;
static const ExtraFace spread[]={{CREATE_BARD,"BARD",minstrel},{CREATE_DRUID,"DRUID",keeper}};

static unsigned extra_key(CreationClass choice) {
    return choice == CREATE_BARD ? 7 : choice == CREATE_DRUID ? 8 : 0;
}

static unsigned table_slot(const App *a, float x, float y) {
    for (unsigned i = 0; i < CLASS_PAGE_SIZE; ++i) {
        OriginalPosition p = a->game.original.cards[i];
        if (x >= TABLE_X+p.x*TABLE_W/320 && x < TABLE_X+(p.x+48)*TABLE_W/320 &&
            y >= p.y*SCREEN_H/400 && y < (p.y+122)*SCREEN_H/400) return i+1;
    }
    return 0;
}

static unsigned class_focus(const App *a, float x, float y) {
    unsigned slot = table_slot(a,x,y);
    return slot && class_choice(a,slot-1) != CREATION_CLASSES ? slot : 0;
}

/* Composite only the stock border at draw time. No resource mutation. */
static void draw_extra(App *a, unsigned slot, CreationClass choice) {
    const ExtraFace *face = &spread[choice == CREATE_DRUID];
    if (face->id != choice) return;
    OriginalPosition p=a->game.original.cards[slot];
    int x=TABLE_X+p.x*TABLE_W/320,y=p.y*SCREEN_H/400;
    draw_card(a,slot,20);
    const Wall *frame=&a->creation.cards[6];
    if (frame->width!=48 || frame->height!=122) return;
    for (int j=0;j<122;j++) for (int i=0;i<48;i++) {
        bool art=i>=6 && i<42 && j>=22 && j<100;
        if (i>=5 && i<43 && ((j>=8 && j<19) || (j>=104 && j<114))) continue;
        unsigned pixel=art ? face->art[j-22][i-6] : frame->pixels[j*48+i];
        if (pixel==254) continue;
        int left=(p.x+i)*TABLE_W/320,top=(p.y+j)*SCREEN_H/400;
        box(a,TABLE_X+left,top,(p.x+i+1)*TABLE_W/320-left,(p.y+j+1)*SCREEN_H/400-top,a->game.palettes[8][pixel]);
    }
    label(a,x+(choice == CREATE_BARD ? 37 : 30),y+13,face->caption,2,0xff080404);
}

static unsigned deal_frame(uint64_t start, uint64_t now) {
    uint64_t elapsed = now > start ? now-start : 0;
    return elapsed >= cinematic_ns(2*DEAL_FRAMES) ? DEAL_FRAMES : (unsigned)(elapsed/cinematic_ns(2));
}

static void render_deal(App *a, unsigned frame) {
    unsigned pass = frame/35, step = frame%35;
    card_art(a, 27, 0, 0);
    card_art(a, 28, 0, 200);
    card_art(a, 49, 116, 351);
    if (pass) card_art(a, 50, 149, 351);
    if (step < 10) card_art(a, a->game.original.deal[pass*5+step/2], 140, 150);
    else card_art(a, 50+pass, pass ? 178 : 149, 351);
    /* C+0x44e4 oscillates between -2 and 22 in two-column steps. */
    int phase = frame%24;
    int x = phase <= 11 ? phase*2 : 44-phase*2;
    bool end = x == 22 || x == -2;
    card_art(a, end ? 61 : 60, end ? (x == 22 ? 20 : 0) : x, 229);
    card_art(a, 59, 0, 229);
    if (a->profile == PROFILE_ENHANCED) label(a, TABLE_X+12, 12, "ENTER OR CLICK TO SKIP", 2, 0xfff0e2c6u);
}

static unsigned card_count(CreationStage stage) {
    return stage == CREATION_SEX ? 2 : CLASS_PAGE_SIZE;
}

static void render_cards(App *a) {
    CharacterCreation *c = &a->creation;
    unsigned page = c->stage == CREATION_SEX ? 0 : c->stage == CREATION_RACE ? 1 :
                    c->stage == CREATION_CLASS ? 2 : 3;
    card_art(a, 24, 0, 0);
    card_art(a, 25, 0, 200);
    card_art(a, 42, 0, 5);
    for (unsigned i = 0; i < 9; ++i) draw_card(a, i, 30+i);
    if (page) draw_card(a, 9, 12+c->sex);
    if (page >= 2) draw_card(a, 10, c->race);
    if (page>=3 && extra_key(c->profession)) draw_extra(a,11,c->profession);
    else if (page >= 3) draw_card(a, 11, 6+campaign_creation_slots(c->profession)[0]);
    const char *prompt = c->prompts[page];
    if (a->profile==PROFILE_ENHANCED) reading(a,14,9,SCREEN_W-28,22,1,prompt,0xfff7ce87u);
    else label(a, (SCREEN_W-(int)strlen(prompt)*12)/2, 12, prompt, 2, 0xfff7ce87u);
    for (unsigned i = 0; i < card_count(c->stage); ++i) {
        unsigned slot = page ? i : i+2;
        OriginalPosition p = a->game.original.cards[slot];
        CreationClass choice = page == 2 ? class_choice(a,i) : c->profession;
        if (choice == CREATION_CLASSES) continue;
        const uint8_t *ids = campaign_creation_slots(choice);
        bool enabled = page == 2 ? campaign_creation_class(&a->game,c->race,choice) :
                       page != 3 || campaign_creation_alignment(choice,i);
        unsigned id = page == 0 ? 12+i : page == 1 ? i : page == 3 ? 14+i : 6+ids[0];
        unsigned shortcut = page == 2 ? extra_key(choice) : 0;
        if (shortcut && enabled) draw_extra(a,slot,choice);
        else draw_card(a, slot, enabled ? id : 21);
        char hint[24];
        snprintf(hint,sizeof hint,"%u%s",shortcut ? shortcut : i+1,enabled ? "" : " LOCKED");
        int x = TABLE_X+p.x*TABLE_W/320, y = (p.y+103)*SCREEN_H/400;
        bool focus = page == 2 && enabled && c->class_focus == i+1;
        uint32_t ink = focus ? 0xff211922u : enabled ? 0xfff7ce87u : 0xffa99587u;
        box(a, x+5, y, 110, 22, focus ? 0xfff7ce87u : 0xff211922u);
        if (enabled && page == 2 && ids[1] < 6) {
            /* The first class is printed on the card. Show each
               additional class below it without altering its hitbox. */
            char second[12] = "", third[12] = "";
            gd_text(&a->game,21+ids[1],second,sizeof second);
            if (ids[2] < 6) gd_text(&a->game,21+ids[2],third,sizeof third);
            snprintf(hint,sizeof hint,"%u +%.8s%s%.8s",i+1,second,*third ? "/" : "",third);
            label(a,x+9,y+6,hint,1,ink);
        } else label(a, x+10, y+4, hint, 2, ink);
    }
    char info[48];
    snprintf(info, sizeof(info), "HERO %u   ESC BACK", c->member+1);
    label(a, TABLE_X+18, 354, info, 2, 0xfff0e2c6u);
    if (page == 2 && a->game.druid_mode) {
        unsigned pages = class_pages(a);
        snprintf(info,sizeof info,"PREV  %u/%u  NEXT",c->class_page+1,pages);
        box(a,560,347,240,28,0xff211922u);
        label(a,574,354,info,2,0xfff7ce87u);
        if (!c->class_page || c->class_page+1 == pages) {
            const char *cue = c->class_page ? "7 BARD   8 DRUID" :
                              pages == 2 ? "NEXT  BARD / DRUID" : "PREV  BARD / DRUID";
            label(a,574,381,cue,2,0xfff7ce87u);
        }
    } else if (page == 2 && a->game.bard_mode && !c->class_page) {
        unsigned pages = class_pages(a);
        snprintf(info,sizeof info,pages == 2 ? "PREV  1/%u NEXT BARD" : "PREV BARD  1/%u NEXT",pages);
        box(a,560,347,240,28,0xff211922u);
        label(a,pages == 2 ? 572 : 566,354,info,2,0xfff7ce87u);
    } else if (page == 2) {
        snprintf(info,sizeof info,"PREV  %u/%u  NEXT",c->class_page+1,class_pages(a));
        box(a,560,347,240,28,0xff211922u);
        label(a,574,354,info,2,0xfff7ce87u);
    }
    if (a->message_time > 0) reading(a,TABLE_X+12,382,a->game.druid_mode && page==2 ? 456 : TABLE_W-24,19,0,a->message,0xfff7ce87u);
}

static void render_creation(App *a) {
    CharacterCreation *creation = &a->creation;
    if (creation->table && (creation->stage == CREATION_DEAL || creation->stage == CREATION_SEX
        || creation->stage == CREATION_RACE || creation->stage == CREATION_CLASS || creation->stage == CREATION_ALIGNMENT)) {
        box(a, 0, 0, SCREEN_W, SCREEN_H, 0xff000000);
        if (creation->stage == CREATION_DEAL) {
            unsigned frame = deal_frame(creation->deal_start, SDL_GetTicksNS());
            render_deal(a, frame < DEAL_FRAMES ? frame : DEAL_FRAMES-1);
        } else render_cards(a);
        return;
    }
    bool review = creation->stage == CREATION_REVIEW;
    const uint32_t *palette = a->game.palettes[8 < a->game.palette_count ? 8 : 0];
    unsigned base = review ? 27 : 24;
    box(a, 0, 0, SCREEN_W, SCREEN_H, palette[0]);
    for (unsigned i = 0; i < 2; ++i) {
        Wall *art = &creation->backgrounds[review][i];
        load_interface_art(&a->game, art, 7, base+i, 320, 200);
        draw_interface_art(a, art, palette, 0, (int)i*100, 0, 100, false);
    }

    const uint32_t ink = 0xfff0e2c6u, dim = 0xffa99587u, accent = 0xfff7ce87u, panel = 0xff181618u;
    if (review) {
        box(a, 10*HUD_SCALE, 103*HUD_SCALE, 300*HUD_SCALE, 91*HUD_SCALE, panel);
        for (unsigned i = 0; i < CAMPAIGN_FOUNDERS; ++i) {
            const CampaignMember *pc = &creation->draft.party[i];
            int x = 20+145*(int)i;
            creation_portrait(a, pc, x, 111);
            creation_label(a, x+53, 117, pc->name, ink);
            char stat[28];
            snprintf(stat, sizeof(stat), "HP %d  AC %d", pc->hp, shown_ac(a,campaign_armor_class(&a->game, pc)));
            creation_label(a, x+53, 131, stat, ink);
            if (druid(pc)) creation_label(a,x+53,143,"DRUID",accent);
            else if (bard(pc)) creation_label(a,x+53,143,"BARD",accent);
            creation_label(a, x, 154, i ? "2 EDIT SECOND" : "1 EDIT FIRST", accent);
        }
        creation_label(a, 85, CREATION_ACTION, "ENTER BEGIN FRESH ADVENTURE", accent);
        return;
    }

    box(a, 13*HUD_SCALE, 38*HUD_SCALE, 294*HUD_SCALE, 157*HUD_SCALE, panel);
    char value[64];
    const CampaignMember *pc = &creation->draft.party[creation->member];
    const char *heading = creation->stage == CREATION_RACE ? "SELECT RACE" :
        creation->stage == CREATION_CLASS ? "SELECT CLASS" :
        creation->stage == CREATION_DETAILS ? "ATTRIBUTES AND PORTRAIT" : "ENTER NAME";
    snprintf(value, sizeof(value), "CHARACTER %u   %s", creation->member+1, heading);
    creation_label(a, CREATION_X, 44, value, accent);
    if (creation->stage == CREATION_RACE || creation->stage == CREATION_CLASS) {
        bool races = creation->stage == CREATION_RACE;
        if (!races && gd_text(&a->game, 15+creation->race, value, sizeof(value)))
            creation_label(a, 215, 44, value, ink);
        if (!races) {
            snprintf(value,sizeof value,"PREV  %u/%u  NEXT",creation->class_page+1,class_pages(a));
            creation_label(a,190,CREATION_ACTION,value,accent);
        }
        for (unsigned i = 0; i < CLASS_PAGE_SIZE; ++i) {
            CreationClass choice = races ? CREATE_FIGHTER : class_choice(a,i);
            if (choice == CREATION_CLASSES) continue;
            if (races) gd_text(&a->game, 15+i, value, sizeof(value));
            else creation_class_name(&a->game, choice, value);
            bool enabled = races || campaign_creation_class(&a->game, creation->race, choice);
            int y = CREATION_ROW+CREATION_LINE*(int)i;
            char row[74];
            snprintf(row, sizeof(row), "%u  %s%s", i+1, value, enabled ? "" : "   UNAVAILABLE");
            creation_label(a, CREATION_X, y, row, enabled ? ink : dim);
        }
    } else {
        creation_portrait(a, pc, 234, 63);
        if (gd_text(&a->game, 27+pc->sex, value, sizeof(value)))
            creation_label(a, 232, 108, value, accent);
        if (creation->stage == CREATION_DETAILS) {
            creation_label(a, 228, 123, "- FACE +", accent);
            if (gd_text(&a->game, 29+pc->alignment, value, sizeof(value)))
                creation_label(a, 214, 137, value, accent);
            for (unsigned i = 0; i <= ATTRIBUTES; ++i) {
                char stat[24];
                int y = CREATION_ROW+CREATION_LINE*(int)i;
                if (i < ATTRIBUTES) gd_text(&a->game, 47+i, stat, sizeof(stat));
                else snprintf(stat, sizeof(stat), "HP");
                if (i == STRENGTH && pc->exceptional_strength)
                    snprintf(value, sizeof(value), "%s %u/%02u", stat, pc->attributes[i], pc->exceptional_strength%100);
                else snprintf(value, sizeof(value), "%s %d", stat, i < ATTRIBUTES ? pc->attributes[i] : pc->max_hp);
                creation_label(a, CREATION_X, y, value, ink);
                creation_label(a, 76, y, "-", accent);
                creation_label(a, 89, y, "+", accent);
                if (i < PARTY_CLASSES && pc->levels[i]) {
                    if (druid(pc)) strcpy(stat,"DRUID");
                    else if (bard(pc)) strcpy(stat,"BARD");
                    if (druid(pc) || bard(pc) || gd_text(&a->game, 21+pc->classes[i], stat, sizeof(stat))) {
                        snprintf(value, sizeof(value), "%s %u", stat, pc->levels[i]);
                        creation_label(a, 112, y, value, ink);
                    }
                }
            }
            snprintf(value, sizeof(value), "AGE %u  AC %d", pc->age, shown_ac(a,campaign_armor_class(&a->game, pc)));
            creation_label(a, 112, 111, value, ink);
            creation_label(a, 77, CREATION_ACTION, "R REROLL", accent);
        } else {
            snprintf(value, sizeof(value), "%s_", creation->name);
            creation_label(a, CREATION_X, 86, value, ink);
        }
        creation_label(a, 200, CREATION_ACTION, creation->stage == CREATION_NAME ? "ENTER KEEP" : "ENTER NAME", accent);
    }
    creation_label(a, CREATION_X, CREATION_ACTION, "ESC BACK", dim);
    if (a->message_time > 0) creation_label(a, CREATION_X, 188, a->message, accent);
}

enum { SLOT_LEFT = 214, SLOT_TOP = 143, SLOT_WIDTH = 532, SLOT_HEIGHT = 53 };

static void render_slots(App *a) {
    const SlotMenu *menu = &a->slots;
    uint32_t background = 0xff241e1b, frame = 0xff9a8057, ink = 0xffeddbad, muted = 0xffc7b397;
    if (show_hud(a)) {
        enhanced_hud(a,NULL);
    } else box(a, 0, 0, SCREEN_W, SCREEN_H, 0xff151211u);
    box(a, 193, 72, 574, 463, frame);
    box(a, 196, 75, 568, 457, background);
    label(a, SLOT_LEFT, 96, menu->mode == SLOTS_SAVE ? "SAVE ADVENTURE" : "LOAD ADVENTURE", 3, ink);
    for (unsigned i = 0; i < SAVE_SLOTS; ++i) {
        const SaveSlot *slot = &menu->entries[i];
        int top = SLOT_TOP+(int)i*SLOT_HEIGHT;
        box(a, SLOT_LEFT, top, SLOT_WIDTH, SLOT_HEIGHT-5, i == menu->selected ? 0xff675032u : 0xff3a3028u);
        char title[53];
        if (slot->status == SAVE_OK)
            snprintf(title, sizeof(title), "%u  %s / %s", i+1, slot->names[0], slot->names[1]);
        else snprintf(title, sizeof(title), "%u  %s", i+1,
                      slot->status == SAVE_EMPTY ? "EMPTY" : "UNAVAILABLE SAVE");
        label(a, SLOT_LEFT+11, top+8, title, 2, ink);
        if (slot->status == SAVE_OK) {
            if (slot->count > CAMPAIGN_FOUNDERS)
                snprintf(title,sizeof(title),"LEVEL %02u    %02u:00 GAME CLOCK    PARTY %u",slot->level,slot->hour,slot->count);
            else snprintf(title, sizeof(title), "LEVEL %02u    %02u:00 GAME CLOCK", slot->level, slot->hour);
            label(a, SLOT_LEFT+35, top+31, title, 1, muted);
        }
    }
    if (menu->confirm) {
        char prompt[48];
        snprintf(prompt, sizeof(prompt), menu->mode == SLOTS_SAVE ? "OVERWRITE SLOT %u?"
                 : "LOAD %u? UNSAVED PROGRESS WILL BE LOST", menu->selected+1);
        label(a, SLOT_LEFT, 468, prompt, 2, ink);
    } else if (menu->status) label(a, SLOT_LEFT, 470, menu->status, 1, ink);
    else label(a, SLOT_LEFT, 470, "ARROWS / 1-6 SELECT    ENTER OR CLICK TO USE SLOT", 1, ink);
    label(a, SLOT_LEFT, 502, "ESC CANCEL", 2, muted);
    if (menu->confirm) label(a, SLOT_LEFT+310, 502, "ENTER CONFIRM", 2, ink);
}

/* Start-to-start intervals include the previous presentation and limiter.
   Reset when exploration is interrupted or the window loses focus. */
static void sample_frame_stats(App *a, Uint64 now, bool playing) {
    FrameStats *stats = &a->stats;
    if (!stats->enabled) return;
    if (!playing || a->view != EXPLORE || a->pause.mode != PAUSE_CLOSED || a->pause.options
        || a->help || a->inventory_open || a->spellbook_open || a->slots.mode != SLOTS_CLOSED
        || a->creation.stage != CREATION_CLOSED || a->dialogue.stage != DIALOGUE_CLOSED
        || mist_playing(a) || a->pending_cinematic) {
        *stats = (FrameStats){.enabled = true};
        return;
    }
    if (!stats->text[0]) {
        stats->previous = now;
        snprintf(stats->text, sizeof(stats->text), "FPS ...");
        return;
    }
    Uint64 delta = now - stats->previous;
    stats->previous = now;
    stats->elapsed += delta;
    if (delta > stats->longest) stats->longest = delta;
    ++stats->frames;
    if (stats->elapsed >= SDL_NS_PER_SECOND) {
        snprintf(stats->text, sizeof(stats->text), "%.0f FPS  %.1f MS  MAX %.1f MS",
                 stats->frames*1e9/stats->elapsed, stats->elapsed/1e6/stats->frames, stats->longest/1e6);
        stats->elapsed = stats->longest = stats->frames = 0;
    }
}

static bool readable_sign(const App *a, SceneHit hit) {
    if (!a->village_sign || !gothic_village(a) || hit.kind!=SCENE_HIT_ORIGINAL ||
        hit.index>=a->map.placement_count) return false;
    const GdPlacement *p=&a->map.placements[hit.index];
    return p->kind==GD_PLACEMENT_AUXILIARY && p->type_id==82;
}

/* Dialogue gifts use the same persistent cursor as keys. Keep the
   crosshair clear and show what is held even after the notice fades. */
static bool draw_carried_sprite(App *a) {
    int x=(int)a->pointer_x,y=(int)a->pointer_y;
    if (a->pointer_outside || !a->campaign.cursor_item || x<0 || x>=SCREEN_W || y<0 || y>=SCREEN_H) return false;
    /* The hotspot stays at the click even at the bottom and right edges. */
    return hud_inventory_cursor(&a->inventory_art,&a->game,a->frame,a->palette,
        a->campaign.cursor_item-1, x>SCREEN_W-48 ? x-47 : x, y>SCREEN_H-48 ? y-47 : y);
}

static void render_held_item(App *a, bool tool) {
    unsigned item=a->campaign.cursor_item-1;
    char title[41];
    inventory_title(&a->game,item,a->campaign.cursor_identified,title);
    const char *hint=a->captured ? "Tab for item cursor   /   Esc to stow" :
                     tool ? "Click lock to use or floor to drop" :
                            "Click floor to drop  /  I pack  /  Esc stow";
    int width=reading_width(title,18), minimum=reading_width(hint,15);
    if (width<minimum) width=minimum;
    if (width>314) width=314;
    inset(a,(Viewport){94,12,width+22,56},0xff261418u);

    reading(a,104,19,width,18,0,title,0xffffdda0u);
    reading(a,104,42,width,15,0,hint,0xffefe3d1u);
}

static void inspect_panel(App *a);

#include "shape_menu.h"

static void render_enhanced(App *a) {
    if (a->slots.mode != SLOTS_CLOSED) { render_slots(a); return; }
    if (a->creation.stage != CREATION_CLOSED) { render_creation(a); return; }
    if (a->spellbook_open) { render_spellbook(a); return; }
    if (a->campaign.active && a->inventory_open && a->dialogue.stage == DIALOGUE_CLOSED) {
        render_inventory(a);
        return;
    }
    box(a, 0, 0, SCREEN_W, SCREEN_H, 0xff10141cu);
    bool hud = show_hud(a);
    if (!hud) {
        box(a, 20, 59, 920, 1, 0xff343945u);
        label(a, 22, 20, "STRAHD REVISITED", 3, 0xffd7c49fu);
        label(a, 22, 66, "NATIVE EXPLORATION PROTOTYPE", 1, 0xff939cab);
        label(a, 515, 27, "1 EXPLORE   2 MAP   3 ART", 2, 0xffaab3c1u);
        static const int tab_x[3] = {515, 659, 755}, tab_width[3] = {108, 60, 60};
        box(a, tab_x[a->view], 48, tab_width[a->view], 2, 0xffd1ab71u);
        box(a, VIEW_X, VIEW_Y, VIEW_W, VIEW_H, 0xff181e28u);
    }
    if (a->view == EXPLORE) {
        render_world(a);
        control_hover(a);
        if (a->minimap && !a->campaign.active) render_map(a, true);
        CrosshairTarget aim = {.door = -1};
        if (a->captured && !a->help && !a->inventory_open) aim = crosshair_target(a);
        int camp_type = aim.sprite.kind == SCENE_HIT_ORIGINAL ? camp_ground_type(a, aim.sprite.index) : -1;
        bool original = aim.sprite.kind == SCENE_HIT_ORIGINAL
            && (opening_pickable(a, aim.sprite.index) || camp_type >= 0);
        bool enemy = aim.sprite.kind == SCENE_HIT_ORIGINAL
            && (live_npc_target(a, aim.sprite.index)
                || (opening_encounter(a) && aim.sprite.index == a->campaign.assassin));
        bool speaker = aim.sprite.kind == SCENE_HIT_ORIGINAL &&
            (available_script(a,aim.sprite.index)>=0 || village_voice(a,aim.sprite.index)>=0 ||
             household_voice(a,aim.sprite.index)>=0);
        bool authored = aim.sprite.kind == SCENE_HIT_AUTHORED && a->scene.objects[aim.sprite.index].portable;
        bool usable_door = aim.sprite.kind == SCENE_HIT_NONE && aim.door >= 0
            && door_record_manual(a->map.doors[aim.door].raw);
        uint32_t reticle = enemy ? 0xffec806du
                         : original || authored || usable_door || aim.wall_switch || speaker ? 0xffeeb554u : 0xffd2c5a6u;
        Viewport view = world_viewport(a);
        int center_x = view.x + view.w/2, center_y = view.y + view.h/2;
        box(a, center_x-4, center_y, 9, 1, reticle);
        box(a, center_x, center_y-4, 1, 9, reticle);
        int index = target_door(a);
        int item = a->scene_enabled ? target_item(a) : -1;
        char object_prompt[96];
        const char *prompt = NULL;
        if (a->dialogue.stage==DIALOGUE_SIGN) prompt="CLICK OR ESC TO CLOSE";
        else if (aim.sign || readable_sign(a,aim.sprite)) prompt="CLICK TO READ SIGN";
        else if (original || authored) {
            char name[41];
            if (original) inventory_title(&a->game, camp_type >= 0 ? (unsigned)camp_type
                                            : a->map.placements[aim.sprite.index].type_id, a->map.placements[aim.sprite.index].identified,name);
            else snprintf(name, sizeof(name), "%s", a->scene.objects[aim.sprite.index].id);
            snprintf(object_prompt, sizeof(object_prompt), "CLICK TO PICK UP %s", name);
            prompt = object_prompt;
        }
        else if (enemy || speaker) {
            const char *name = foe_name(a,a->map.placements[aim.sprite.index].type_id);
            snprintf(object_prompt, sizeof(object_prompt),
                     speaker ? "CLICK TO SPEAK TO %.20s" : "CLICK OR SPACE TO STRIKE %.20s", name);
            prompt = object_prompt;
        }
        else if (aim.wall_switch) prompt = a->message_time > 0 ? a->message
            : aim.wall_switch->raw[0] == 4 ? (carrying_key(a) ? "CLICK OR E TO USE HELD ITEM" :
              a->campaign.cursor_item ? "ESC TO STOW ITEM. SELECT A KEY OR SEAL" :
              "I SELECT KEY OR SEAL, K TO HOLD, E TO USE") : "CLICK OR E TO USE LEVER";
        else if (usable_door) prompt = "CLICK TO OPERATE DOOR";
        else if (a->message_time > 0) prompt = a->message;
        else if (opening_encounter(a) && a->campaign.assassin_hp <= 0 && target_opening_loot(a) >= 0) {
            unsigned loot = (unsigned)target_opening_loot(a);
            char name[41];
            inventory_title(&a->game,a->map.placements[loot].type_id,a->map.placements[loot].identified,name);
            snprintf(object_prompt, sizeof(object_prompt), "F PICK UP %s", name);
            prompt = object_prompt;
        }
        else if (item >= 0) {
            snprintf(object_prompt,sizeof(object_prompt),"F PICK UP %s",a->scene.objects[item].id);
            prompt = object_prompt;
        }
        else if (index >= 0) {
            WorldDoor *state = door_state(a, (unsigned)index);
            const GdDoor *door = &a->map.doors[index];
            const SceneObject *key = state && state->fraction < 1
                ? scene_missing_key(&a->scene,a->level,door->x,door->y) : NULL;
            if (door->raw[1]&0x40) prompt="MAGICALLY SEALED";
            else if (!door_record_manual(door->raw)) prompt = "THE DOOR DOES NOT RESPOND";
            else if (state && state->moving) prompt = state->target_open ? "DOOR OPENING" : "DOOR CLOSING";
            else if (key) {
                snprintf(object_prompt,sizeof(object_prompt),"NEEDS %s",key->id);
                prompt = object_prompt;
            }
            else if (state) prompt = state->fraction >= 1 ? "E CLOSE DOOR" : "E OPEN DOOR";
        }
        if (hud) {
            bool key=carrying_key(a);
            if (key && !a->captured) prompt=a->message_time>0 ? a->message : "CLICK LOCK OR E    RIGHT CLICK OR ESC TO STOW";
            enhanced_hud(a, prompt);
            if (a->game.druid_mode && !a->pending_spell && !a->help && !a->inventory_open && !a->spellbook_open &&
                a->dialogue.stage==DIALOGUE_CLOSED && druid_party(&a->campaign)) keeper_panel(a);
            if (a->game.bard_mode && a->inventory_member<campaign_size(&a->campaign)) {
                const CampaignMember *p=a->campaign.party+a->inventory_member;
                uint64_t now=a->campaign.combat_tick;
                unsigned left=0;
                for (unsigned j=0;j<campaign_size(&a->campaign);j++)
                    if (a->campaign.party[j].verse_until>now && campaign_participates(a->campaign.party+j))
                        left=(unsigned)(a->campaign.party[j].verse_until-now);
                if ((left || bard(p)) && !a->shape_menu) {
                    char info[96];
                    unsigned wait=p->verse_ready>now ? (unsigned)(p->verse_ready-now) : 0;
                    if (left) snprintf(info,sizeof info,"STEADY VERSE  %u s   +1 VS CONTACT PARALYSIS",(left+17)/18);
                    else snprintf(info,sizeof info,"N LORE (RIGHT)    Y VERSE %u s    B BOOK%s",(wait+17)/18,
                                  campaign_mage_blocked(&a->game,p) ? " - REMOVE ARMOUR" : "");
                    box(a,VIEW_X+8,VIEW_Y+6,3+6*(int)strlen(info),13,0xff211922);
                    label(a,VIEW_X+10,VIEW_Y+9,info,1,0xfff7ce87u);
                }
            }
            if (a->profile==PROFILE_ENHANCED && a->campaign.cursor_item && !a->pending_spell)
                render_held_item(a,key);
            render_level_notice(a);
            if (a->profile==PROFILE_ENHANCED) draw_impacts(a,true);
        }
        else if (prompt) {
            int width = (int)strlen(prompt)*12+24;
            int x = (SCREEN_W-width)/2, y = VIEW_Y+VIEW_H-40;
            box(a, x, y, width, 28, 0xff10151fu);
            label(a, x+12, y+7, prompt, 2, 0xffe1c394u);
        }
        inspect_panel(a);
        if (a->stats.text[0]) {
            char line[88];
            snprintf(line,sizeof(line),"%s%s",a->stats.text,
                     a->gpu_frame ? "  METAL" : a->display_accelerated ? "  GPU DISPLAY" : "  CPU");
            int width = (int)strlen(line)*12+14;
            int x = view.x+(view.w-width)/2, y = view.y+8;
            box(a, x, y, width, 24, 0xff10151fu);
            label(a, x+8, y+5, line, 2, 0xfff3d9a6u);
        }
    }
    else if (a->view == MAP) render_map(a, false);
    else render_art(a);
    char status[160];
    if (a->view == ART) {
        const GdImageRef *ref = &a->game.images[a->image];
        snprintf(status, sizeof(status), "ART %03u / %u     PALETTE %02u", a->image+1, a->game.image_count, a->palette);
        label(a, 22, 534, status, 2, 0xffd7c49fu);
        label(a, 22, 567, "[ ] BROWSE ART   P PALETTE   F1 HELP", 1, 0xff939cabu);
        (void)ref;
    } else if (!hud) {
        snprintf(status, sizeof(status), "AREA %02u / %u     %u X %u     EXPLORATION", a->level+1,
                 a->game.levels.count, a->map.width, a->map.height);
        label(a, 22, 534, status, 2, 0xffd7c49fu);
        label(a, 22, 567, a->campaign.active ? "WASD MOVE   CLICK CAPTURE / USE   TAB RELEASE   SPACE STRIKE   F PICK UP   I PARTY"
              : a->view == MAP ? "CLICK FLOOR TO EXPLORE   [ ] AREA   F1 HELP"
              : a->scene_enabled ? "WASD MOVE   F PICK UP   I INVENTORY   E DOOR   ARROWS TURN   [ ] AREA"
              : "WASD MOVE   E DOOR   ARROWS TURN   CLICK CAPTURE   TAB RELEASE   [ ] AREA", 1, 0xff939cabu);
    }
    if (a->inventory_open) render_inventory(a);

    if (a->help) {
        box(a, 135, 124, 690, 348, 0xff10151fu);
        box(a, 135, 124, 690, 2, 0xffd1ab71u);
        label(a, 164, 151, "EXPLORATION BUILD", 3, 0xffd7c49fu);
        label(a, 164, 193, "ORIGINAL MAPS AND WALL ART. NEW NATIVE ENGINE.", 2, 0xffaab3c1u);
        label(a, 164, 233, a->campaign.active ? "WASD MOVE / STRAFE     G GRID / SMOOTH"
            : "WASD MOVE / STRAFE     SHIFT MOVE FASTER", 2, 0xffaab3c1u);
        label(a, 164, 263, a->campaign.active && a->classic_travel.discrete
            ? "E USE  TAP ARROWS TO STEP  HOME / PAGE UP TURN"
            : "E DOOR   ARROWS TURN   CAPTURED MOUSE LOOK", 2, 0xffaab3c1u);
        label(a, 164, 293, "1 EXPLORE     2 MAP     3 ART     [ ] BROWSE", 2, 0xffaab3c1u);
        const char *map_controls = !a->campaign.active ? "M MINI MAP     P PALETTE     R RESET POSITION"
            : a->profile == PROFILE_CLASSIC ? "M AUTOMAP     P PAUSE" : "M AUTOMAP     ESC PAUSE";
        label(a, 164, 323, map_controls, 2, 0xffaab3c1u);
        label(a, 164, 350, "LEFT CLICK CAPTURE / INTERACT     TAB RELEASE", 1, 0xffaab3c1u);
        label(a, 164, 373, "F5 SAVE CAMPAIGN     F9 LOAD CAMPAIGN", 2, 0xffaab3c1u);
        label(a, 164, 409, "F1 CLOSE HELP     ESC RELEASE MOUSE     F10 QUIT", 2, 0xffd7c49fu);
    }
}

static bool classic_font_ready(App *a) {
    Wall *font = &a->classic_font;
    if (!font->width && !gd_decode_font(&a->game, 5, &font->pixels, a->classic_widths,
                                       &font->width, &font->height, &a->classic_transparent)) font->width = 1;
    return font->pixels != NULL;
}

static void classic_text(App *a, uint32_t ink, unsigned x, unsigned limit, unsigned top, const char *text) {
    if (!classic_font_ready(a)) return;
    Wall *font = &a->classic_font;
    for (const unsigned char *ch = (const unsigned char *)text; *ch; ++ch) {
        if (*ch >= 128) continue;
        if (x + font->width >= limit) break;
        const uint8_t *glyph = font->pixels+(size_t)*ch*font->width*font->height;
        for (unsigned y = 0; y < font->height; ++y)
            for (unsigned i = 0; i < font->width; ++i)
                if (glyph[y*font->width+i] != a->classic_transparent)
                    a->classic_frame[(top+y)*CLASSIC_W+x+i] = ink;
        x += a->classic_widths[*ch];
    }
}

#include "automap.h"

static void classic_message(App *a, const uint32_t *palette, unsigned top, const char *text) {
    classic_text(a, palette[0x1b], HUD_VIEW_X, HUD_VIEW_X+HUD_VIEW_W, top, text);
}

static int classic_item_type(const App *a, unsigned target) {
    if (opening_pickable(a, target)) return a->map.placements[target].type_id;
    return camp_ground_type(a, target);
}

static CrosshairTarget classic_interaction_target(App *a, int x, int y) {
    CrosshairTarget target = classic_target(a, x, y, INTERACT_REACH, true);
    if (target.sprite.kind == SCENE_HIT_NONE && target.door < 0 && !target.wall_switch) {
        /* DOS C+0x22490 tests a projected size of at least 30 before the
           ground picker. Use the existing DOS size model from sprite lighting. */
        SceneHit candidate = classic_target(a, x, y, 700.0/30+0.125, false).sprite;
        if (candidate.kind == SCENE_HIT_ORIGINAL && classic_item_type(a, candidate.index) >= 0)
            target.sprite = candidate;
    }
    return target;
}

static void classic_hud_pointer(App *a, int held_type) {
    ClassicPointer *pointer = &a->classic_pointer;
    for (unsigned member = 0; member < campaign_size(&a->campaign); ++member) {
        for (unsigned hand = 0; hand < PARTY_HANDS; ++hand) {
            const CampaignMember *pc = a->classic_items.active ? &a->classic_items.party[member]
                                                               : &a->campaign.party[member];
            int type = pc->inventory[HAND_RIGHT+hand];
            if (type >= 0)
                hud_classic_item(&a->inventory_art, &a->game, a->classic_frame, a->palette,
                                 (unsigned)type, HUD_PORTRAIT_X+(int)hud_party_offset(member)+33*(int)hand, 276);
        }
    }
    if (!pointer->visible) return;
    int x = pointer->x, y = pointer->y;
    if (held_type >= 0 && hud_classic_item(&a->inventory_art, &a->game, a->classic_frame,
                                           a->palette, (unsigned)held_type, x, y)) return;
    unsigned shape = 0;
    if (pointer->held && pointer->steering) shape = (unsigned)classic_steer(&a->game, x, y).cursor;
    else if (classic_hud_hit(&a->game, x, y).action == CLASSIC_WORLD) {
        CrosshairTarget target = classic_interaction_target(a, x, y);
        if (target.sprite.kind == SCENE_HIT_ORIGINAL) {
            unsigned index = target.sprite.index;
            if ((opening_encounter(a) && index == a->campaign.assassin) || live_npc_target(a, index)) shape = 1;
            else if (classic_item_type(a, index) >= 0 || available_script(a, index) >= 0) shape = 2;
        } else if (target.door >= 0 || target.wall_switch || target.sign) shape = 2;
    }
    classic_cursor_draw(&a->classic_cursor, &a->game, a->classic_frame, a->palette, x, y, shape);
}

#include "combat_panel.h"
#include "notebook_ui.h"

enum { CLASSIC_BAR_HEIGHT = 64, PAUSE_LEFT = 310, PAUSE_TOP = 79, PAUSE_WIDTH = 340,
       PAUSE_BUTTON_TOP = 145, PAUSE_BUTTON_HEIGHT = 36, PAUSE_ROW = 41 };

static const char *const actions[ACTIONS] = {
    "RESUME", "SAVE GAME", "LOAD GAME", "OPTIONS", "RETURN TO TITLE", "QUIT", "COMBAT LOG   L", "JOURNAL      J"
};
static const PauseAction enhanced_actions[ACTIONS]={
    RESUME_GAME,SAVE_GAME,LOAD_GAME,OPTIONS,LOG_GAME,WRITE_GAME,RETURN_TITLE,QUIT_GAME
};

static bool pause_enabled(const App *a, PauseAction action) {
    if (action == SAVE_GAME) return save_available(a);
    if (action == LOAD_GAME) return !a->scene_enabled;
    if (action == RETURN_TITLE) return a->pause.has_title;
    if (action==LOG_GAME || action==WRITE_GAME) return a->profile==PROFILE_ENHANCED;
    return action < ACTIONS;
}

static void classic_bar(App *a, const uint32_t *palette) {
    for (unsigned i = 0; i < LOG_GAME; ++i) {
        unsigned left = (i%3)*CLASSIC_W/3, right = (i%3+1)*CLASSIC_W/3;
        unsigned top = i/3*32;
        bool selected = i == a->pause.selected;
        for (unsigned y = top; y < top+32; ++y)
            for (unsigned x = left; x < right; ++x)
                a->classic_frame[y*CLASSIC_W+x] = palette[y == top+31 || x == right-1 ? 0x1b : selected ? 0x20 : 0];
        const char *title = i == RETURN_TITLE ? "TITLE" : i == SAVE_GAME && a->pause.saved ? "SAVED" : actions[i];
        classic_text(a, palette[pause_enabled(a, i) ? 0x1b : 0x17], left+6, right, top+11, title);
    }
}

static void render_classic(App *a) {
    const uint32_t *palette = a->game.palettes[a->palette];
    for (unsigned i = 0; i < CLASSIC_W*CLASSIC_H; ++i) a->classic_frame[i] = palette[0];
    Viewport view = classic_viewport();
    unsigned item = a->classic_pointer.item;
    int ground_type = item ? classic_item_type(a, item-1) : -1;
    if (ground_type >= 0) a->map.placements[item-1].hidden = true;
    render_world_to(a, a->classic_frame, CLASSIC_W, view, true);
    hud_draw_classic(&a->hud, &a->campaign, a->classic_frame, palette);
    hud_instruments(&a->hud,&a->inventory_art,&a->game,&a->campaign,a->classic_frame,a->palette,a->yaw);
    draw_impacts(a,false);
    if (ground_type >= 0) a->map.placements[item-1].hidden = false;
    if (a->captured && !a->classic_travel.relative) {
        unsigned center = (view.y+view.h/2)*CLASSIC_W+view.x+view.w/2;
        a->classic_frame[center] = a->classic_frame[center-1] = a->classic_frame[center+1] = palette[0x1b];
        a->classic_frame[center-CLASSIC_W] = a->classic_frame[center+CLASSIC_W] = palette[0x1b];
    }
    if (a->stats.text[0] && classic_font_ready(a)) {
        int width = 12;
        for (const unsigned char *ch = (const unsigned char *)a->stats.text; *ch; ++ch)
            if (*ch < 128) width += a->classic_widths[*ch];
        if (width > view.w-32) width = view.w-32;
        int x = view.x+(view.w-width)/2, y = view.y+8;
        for (int j = 0; j < 20; ++j)
            for (int i = 0; i < width; ++i) a->classic_frame[(y+j)*CLASSIC_W+x+i] = palette[0];
        classic_text(a, palette[0x1b], x+4, x+width, y+2, a->stats.text);
    }
    if (a->pause.mode != PAUSE_CLOSED) classic_bar(a, palette);
    if (a->pause.mode == PAUSE_KEY) {
        for (unsigned y = 266; y < 276; ++y)
            for (unsigned x = HUD_VIEW_X; x < HUD_VIEW_X+HUD_VIEW_W; ++x)
                a->classic_frame[y*CLASSIC_W+x] = palette[0];
        classic_message(a, palette, 260, "PAUSED - P TO RESUME");
    } else if (a->message_time > 0) classic_message(a, palette, 260, a->message);
    if (a->classic_pointer.active)
        classic_hud_pointer(a, a->classic_items.active ? a->classic_items.item
                           : ground_type >= 0 ? ground_type : (int)a->campaign.cursor_item-1);
}

static void developer_object(const App *a, unsigned i, char *line, size_t size) {
    const GdPlacement *p = &a->map.placements[i];
    unsigned resource, def;
    SceneCamera camera = world_camera(a);
    if (!scene_resource(&a->game, &a->map, i, &camera, &def, &resource)) {
        snprintf(line, size, "%u ID %u NO SPRITE", i, p->type_id);
        return;
    }
    const uint8_t *npc = p->kind == GD_PLACEMENT_NPC ? campaign_npc(&a->game, def) : NULL;
    const uint8_t *aux = p->kind == GD_PLACEMENT_AUXILIARY ? a->game.scenery + def*7 : NULL;
    unsigned directions = aux ? aux[4] : npc ? npc[0x18] : 1;
    unsigned poses = aux ? aux[5] : npc ? npc[0x19] : 1;
    GdPlacement zero = *p;
    zero.frame_offset = 0;
    unsigned base = 0;
    gd_placement_sprite(&a->game, &zero, NULL, &base);
    snprintf(line, size, "%u ID %u RES3 %u FRAME %u DIRS %u POSES %u AT %.2f %.2f KIND %u HIDDEN %u IN %u RAW10 %u",
             i, p->type_id, resource, resource-base, directions, poses, p->x_fixed/65536.0, p->y_fixed/65536.0,
             p->kind, p->hidden, p->in_bounds, p->raw[10]);
    if (npc && strlen(line) < size) {
        size_t used = strlen(line);
        snprintf(line+used,size-used," SCRIPT %d TALK %d",speaker_script(a->level,def),available_script(a,i)>=0);
    }
}

static void developer_overlay(App *a) {
    char line[160];
    bool classic = classic_display(a);
    if (a->dialogue.stage != DIALOGUE_CLOSED && a->dialogue.words) {
        snprintf(line,sizeof(line),"DEV%s M%u NPC %u TALK %u T %u S %u", a->god ? " GOD" : "",
                 a->level,a->dialogue_speaker,a->dialogue.conversation,a->dialogue.text_id,a->dialogue.stage);
        if (classic) {
            for (int j = 0; j < 15*CLASSIC_W; ++j) a->classic_frame[j] = 0xff100c10;
            classic_message(a,a->game.palettes[a->palette],0,line);
        }
        else { box(a,0,0,SCREEN_W,12,0xff100c10); label(a,4,2,line,1,0xffffcc66); }
        return;
    }
    snprintf(line, sizeof(line), "DEV%s %s %u%s %.2f %.2f %.1f",
             a->god ? " GOD" : "", a->profile == PROFILE_CLASSIC ? "CLASSIC" : "ENHANCED",
             a->level, a->level >= 23 && a->level <= 25 ? " SVALICH" : "", a->x, a->y, a->yaw*180/PI);
    if (classic) classic_message(a, a->game.palettes[a->palette], 36, line);
    else {
        box(a, 0, 0, SCREEN_W, 12, 0xff100c10);
        label(a, 4, 2, line, 1, 0xffffcc66);
    }
    if (!a->inspect || a->inspect > a->map.placement_count || a->dialogue.stage != DIALOGUE_CLOSED) return;
    developer_object(a, a->inspect-1, line, sizeof(line));
    if (classic) {
        classic_message(a, a->game.palettes[a->palette], 48, line);
        if (strlen(line) > 40) classic_message(a, a->game.palettes[a->palette], 60, line+40);
    } else {
        box(a, 0, 12, SCREEN_W, 12, 0xff100c10);
        label(a, 4, 14, line, 1, 0xffeeeeee);
    }
}

static void render(App *a) {
    if (a->editor.open) { page_render(a); return; }
    if (a->journal.open) { render_journal(a); return; }
    if (a->campaign.active && a->view == MAP) {
        if (!a->map_font.pixels || !a->classic_frame) {
            a->view=EXPLORE;
            open_chart(a,NULL);
        }
        if (a->view==MAP) { draw_chart(a); return; }
    }
    if (mist_playing(a)) draw_mist(a);
    else if (a->dialogue.stage==DIALOGUE_SIGN) {
        if ((a->reading_panel==4 || a->reading_panel==10) && a->herald) {
            bool raw=classic_display(a);
            if (raw) render_classic(a);
            else render_enhanced(a);
            uint32_t *frame=raw ? a->classic_frame : a->frame;
            /* Preserve the original 4:3 presentation in a wider viewport. */
            int stride=raw ? CLASSIC_W : SCREEN_W, h=raw ? CLASSIC_H : SCREEN_H;
            int w=raw ? CLASSIC_W : h*4/3;
            for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
                unsigned k=a->herald[j*400/h*320+i*320/w];
                if (k!=254) frame[j*stride+(stride-w)/2+i]=a->game.palettes[a->palette][k];
            }
            return;
        }
        if (a->reading_panel==31 && a->eyepatch) {
            /* DOS centres the 256 by 257 cutout at (160,132). Keep
               transparent texels over the world, including the strap. */
            bool raw=classic_display(a);
            if (raw) render_classic(a);
            else render_enhanced(a);
            Viewport v=world_viewport(a);
            int h=raw ? 257 : v.h*257/264;
            int w=raw ? 256 : h*256*5/(257*3);
            int x=raw ? 32 : v.x+(v.w-w)/2;
            int y=raw ? 4 : v.y+(v.h-h)/2;
            int stride=raw ? CLASSIC_W : SCREEN_W;
            uint32_t *frame=raw ? a->classic_frame : a->frame;
            for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
                unsigned k=a->eyepatch[j*257/h*256+i*256/w];
                if (k!=254) frame[(y+j)*stride+x+i]=a->game.palettes[a->palette][k];
            }
            return;
        }
        /* Like the SSI popup, leave the street behind the transparent
           pixels. Correct 320 by 400 VGA pixels for square-pixel output. */
        render_enhanced(a);
        Viewport view=world_viewport(a);
        bool inn=a->reading_panel==5;
        int h=view.h*4/5, w=inn ? h*4/3 : h*5/3;
        const uint8_t *art=inn ? a->inn_sign : a->reading_panel==7 ? a->warehouse_sign : a->village_sign;
        int sw=inn ? 320 : 256, sh=inn ? 400 : 256;
        for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
            unsigned k=art[(j*sh/h)*sw+i*sw/w];
            if (k!=254) a->frame[(view.y+(view.h-h)/2+j)*SCREEN_W+view.x+(view.w-w)/2+i]
                =a->game.palettes[a->palette][k];
        }
    }
    else if (a->dialogue.stage != DIALOGUE_CLOSED) render_dialogue(a);
    else if (classic_adventure(a)) render_classic(a);
    else {
        render_enhanced(a);
        if (a->pause.mode != PAUSE_CLOSED && a->slots.mode == SLOTS_CLOSED) {
            uint32_t gold = 0xffd1ab71u, ink = 0xffe6d4b8u;
            box(a, PAUSE_LEFT-2, PAUSE_TOP-2, PAUSE_WIDTH+4, 436, 0xff97704cu);
            box(a, PAUSE_LEFT, PAUSE_TOP, PAUSE_WIDTH, 432, 0xff211922u);
            label(a, PAUSE_LEFT+22, PAUSE_TOP+24, "ADVENTURE PAUSED", 3, gold);
            for (unsigned i = 0; i < ACTIONS; ++i) {
                int y = PAUSE_BUTTON_TOP+i*PAUSE_ROW;
                PauseAction action=enhanced_actions[i];
                bool selected = action == a->pause.selected;
                box(a, PAUSE_LEFT+12, y, PAUSE_WIDTH-24, PAUSE_BUTTON_HEIGHT, selected ? 0xff675032u : 0xff382c30u);
                if (selected) box(a, PAUSE_LEFT+12, y+5, 3, PAUSE_BUTTON_HEIGHT-10, gold);
                label(a, PAUSE_LEFT+30, y+14, actions[action], 2, pause_enabled(a, action) ? ink : 0xff918686u);
            }
            label(a, PAUSE_LEFT+22, 481, a->pause.saved ? "ADVENTURE SAVED" : "ARROWS / ENTER    ESC RESUME", 1, gold);
        }
    }
    if (a->developer && a->view == EXPLORE && a->map.cells) developer_overlay(a);
}

/* CODE.2+0x454 and +0x540. Lever, lock and pressure plate groups
   share material and sound actions. Only locks become inert. */
static bool maze_action(App *a, const GdCellEvent *event, const uint8_t *actions, unsigned count) {
    unsigned type = event->raw[0], used = 0;
    bool chime = false;
    WorldChange changes[6];
    if (!count || count > 5 || !(event->raw[1] & 4)) return false;
    if (type == 2 || type == 4)
        changes[used++] = (WorldChange){a->level,event->record_offset,WORLD_EVENT_FLAGS,
                                         type == 4 ? event->raw[1] & ~4u : event->raw[1] ^ 1u};
    else if (type != 3) return false;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *op = actions+5*i;
        unsigned x = op[2], y = op[1];
        if (op[0] == 5 && op[3] == 184 && !op[4] && !chime) chime = true;
        else if (op[0] == 4 && !op[3] && !op[4] && x < a->map.width && y < a->map.height
                 && gd_door_index(&a->map,x,y) < 0)
            changes[used++] = (WorldChange){a->level,y*a->map.width+x,WORLD_CELL_MATERIAL,0};
        else return false;
    }
    unsigned control_changes = type == 3 ? 0 : 1;
    if (used <= control_changes || !world_state_commit(&a->world,changes,used)) return false;
    if (type == 4) world_sound(a,6,1,2);
    if (type == 2) {
        unsigned texture = a->map.materials[0][material(a,event->raw[5],event->raw[4])];
        world_sound(a,audio_switch_offset(texture),1,2);
    }
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,changes+i);
    a->map_generation=0;
    if (chime) audio_request(&a->audio,184,255,0,0);
    return true;
}

#include "notice_items.h"
#include "zero_step.h"

static bool key_area(unsigned level) {
    return castle_key_area(level) || level <= 8 || level == 18 || level == 10;
}

#include "castle_step.h"

static void apply_wall_switch(App *a, const GdCellEvent *event,bool knock) {
    const uint8_t *actions = NULL;
    unsigned count = 0, group = event->raw[2];
    if (!(event->raw[1] & 4)) {
        if (a->profile==PROFILE_ENHANCED && event->raw[0]==4) say(a,"THIS LOCK IS INACTIVE");
        return;
    }
    bool lock = key_area(a->level) && event->raw[0] == 4;
    if (lock && !knock && !campaign_cursor_contains(&a->campaign,&a->game,event->raw[6])) {
        say(a, a->campaign.cursor_item ? "KEY DOES NOT FIT" : "HOLD A KEY ON THE CURSOR");
        if (a->campaign.cursor_item) party_remark(a,62);
        return;
    }
    if (group != 255 && (group >= 128 || !gd_area_actions(&a->game, a->level, group, &actions, &count)))
        return;
    WorldChange changes[6] = {{a->level, event->record_offset, WORLD_EVENT_FLAGS, event->raw[1] ^ 1u}};
    if (a->level == 3 || a->level == 4 || a->level == 29) {
        if (castle_action(a,event,actions,count)) say(a,lock ? "UNLOCKED" : "LEVER MOVED");
        return;
    }
    if (a->level == 0 && !lock && group != 6) {
        if (tower_door_control(a,event,actions,count)) say(a,"LEVER MOVED");
        return;
    }
    if (a->level == 5 || (a->level == 14 && lock)) {
        if (maze_action(a,event,actions,count)) say(a,lock ? "UNLOCKED" : "LEVER MOVED");
        return;
    }
    bool side_switch = !lock && (a->level == 2 || a->level == 19
        || (a->level == 9 && group == 3) || (a->level == 12 && group == 5)
        || (a->level == 13 && group == 10));
    if (lock || a->level == 1 || side_switch) {
        /* Validate both halves of the paired gate and all plate changes
           before committing the keyhole or moving any door. */
        WorldDoor *doors[2];
        bool toggle[2];
        unsigned used = 1, total = 0;
        if (!count || count > 5) return;
        for (unsigned i = 0; i < count; ++i) {
            const uint8_t *op = actions+5*i;
            if (op[3] || op[4]) return;
            if (!lock && op[0] == 1) {
                const GdCellEvent *plate = gd_cell_event(&a->map,op[2],op[1]);
                if (!plate || plate->raw[0] != 3) return;
                changes[used++] = (WorldChange){a->level,plate->record_offset,WORLD_EVENT_FLAGS,plate->raw[1] & ~4u};
                continue;
            }
            if ((op[0] && !(side_switch && op[0] == 2)) || total == 2) return;
            toggle[total] = op[0] == 2;
            int index = active_door(a,op[2],op[1]);
            if (index < 0) return;
            WorldDoor *door = door_state(a,(unsigned)index);
            if (!door || door->moving || (lock && door->fraction != 0) || doorway_occupied(a,(unsigned)index)) {
                say(a,"DOOR BLOCKED");
                return;
            }
            doors[total++] = door;
        }
        if (lock) changes[0].value = event->raw[1] & ~4u;
        if (!total || !world_state_commit(&a->world,changes,used)) return;
        for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,changes+i);
        /* C+21075 and C+21153. A failed key test stays silent. The
           sound for a switch uses the first bank, even on a side face. */
        unsigned texture = a->map.materials[0][material(a,event->raw[5],event->raw[4])];
        world_sound(a,lock ? 6 : audio_switch_offset(texture),1,2);
        /* Op 0 requests OPEN even when the lever itself flips back. */
        for (unsigned i = 0; i < total; ++i) {
            if (toggle[i]) toggle_door(a,doors[i]);
            else command_door(a,doors[i],true);
        }
        say(a,lock ? "DOOR UNLOCKED" : "LEVER MOVED");
        return;
    }
    /* Validate the entire group before changing geometry or lever state.
       At most five actions, including a possible self-disable after toggling. */
    if (count > 5) return;
    unsigned used = 1;
    GdPlacement *hatch = NULL;
    WorldDoor *toggle = NULL;
    bool launch = false;
    /* Tower group 6 uses the same type-0, source-4 shot as area 6.
       The original dispatcher passes heading 0 instead of 180. */
    if (a->level == 0 && (count != 2 || memcmp(actions,(uint8_t[]){3,1,43,0,0, 1,4,43,0,0},10))) return;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *action = actions + i*5;
        unsigned y = action[1], x = action[2];
        if (x >= a->map.width || y >= a->map.height) return;
        int door = gd_door_index(&a->map,x,y);
        const GdCellEvent *target = gd_cell_event(&a->map,x,y);
        /* C+0x306 falls back to the type-84 auxiliary when no door
           or event occupies the target. Require the paired disable. */
        if (action[0] == 0 && a->level == 23 && group == 0 && i == 0 && count == 2
            && x == 11 && y == 43 && door < 0 && !target && !action[3] && !action[4]
            && actions[5] == 1 && actions[6] == 42 && actions[7] == 12) {
            hatch = hatch_at(&a->map,x,y);
            if (!hatch) return;
        } else if (action[0] == 3 && (a->level == 0 || (a->level == 6 && group == 7 &&
                   x == 59 && y == 62 && !action[3] && action[4] == 4))) {
            if (launch || a->trap.count >= AREA_TRAP_LIMIT) return;
            launch = true;
        } else if (action[0] == 2 && (a->level == 6 || (a->level == 14 && group == 0))) {
            if (door >= 0) {
                if (toggle || active_door(a,x,y) != door || doorway_occupied(a,(unsigned)door)) return;
                toggle = door_state(a,(unsigned)door);
                if (!toggle || toggle->moving) return;
            } else {
                if (!target || target->raw[0] != 6) return;
                changes[used++] = (WorldChange){a->level,target->record_offset,WORLD_EVENT_FLAGS,target->raw[1]^4u};
            }
        } else if (action[0] == 4 && door < 0) {
            changes[used++] = (WorldChange){a->level, y*a->map.width+x, WORLD_CELL_MATERIAL, action[3] & 63u};
        } else if (action[0] == 1 && door < 0) {
            /* C+0x211a8 flips bit zero before op 1 clears enable. */
            if (target == event && (a->level == 6 || (a->level == 10 && group == 0)
                || (a->level == 12 && group == 13) || (a->level == 13 && group == 7) || hatch)) {
                changes[0].value &= ~4u;
            } else {
                bool spinner = a->level == 12 && group == 13 && x == 38 && y == 7;
                if (!target || target->raw[0] != (spinner ? 6 : 3)) return;
                changes[used++] = (WorldChange){a->level, target->record_offset, WORLD_EVENT_FLAGS, target->raw[1] & ~4u};
            }
        } else {
            say(a,"UNSUPPORTED SWITCH ACTION");
            return;
        }
    }
    if (!world_state_commit(&a->world,changes,used)) return;
    if (hatch) hatch->frame_offset = 1;
    if (toggle) toggle_door(a,toggle);
    unsigned x = event->raw[5], y = event->raw[4];
    if (x < a->map.width && y < a->map.height) {
        unsigned material = a->map.cells[y*a->map.width+x] & 63;
        world_sound(a, audio_switch_offset(a->map.materials[0][material]), 1, 2);
    }
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map, &changes[i]);
    a->map_generation=0;
    say(a, "LEVER MOVED");
    if (launch) {
        unsigned sx=a->level==0 ? TOWER_TRAP_X : AREA_TRAP_X;
        unsigned sy=a->level==0 ? TOWER_TRAP_Y : AREA_TRAP_Y;
        if (!trap_origin_hit(a,sx>>16,sy>>16,false,false)) area_trap_launch_at(&a->trap,sy);
    }
}

#include "exploration_step.h"

/* CODE.2 +20d7c skips the active haunting (0040), not the quest flag. */
static unsigned lockpick_actor(const Campaign *party, unsigned *actor) {
    unsigned level = 0;
    for (unsigned i = 0; i < campaign_size(party) && !level; ++i) {
        const CampaignMember *pc = party->party+i;
        GpDecision pick=gp_decide(NULL,party,pc,GP_PICK,pc->inventory[BODY_ARMOR]);
        if (pick.allowed) {
            level=pick.level;
            if (actor) *actor=i;
        }
    }
    return level;
}

static inline unsigned lockpick_level(const Campaign *party) {
    return lockpick_actor(party,NULL);
}

/* Report only a completed roll. An accepted face can still meet a blocked door. */
static void pick_notice(App *a, unsigned actor, unsigned level, int roll, const char *result) {
    if (!level || a->profile!=PROFILE_ENHANCED) return;
    char notice[96];
    snprintf(notice,sizeof notice,"%.16s L%u  D20 %d  %s",a->campaign.party[actor].name,level,roll,result);
    say(a,notice);
}

static void interact_wall_switch(App *a,const GdCellEvent *event) {
    Campaign *party = &a->campaign;
    if (!key_area(a->level) || event->raw[0] != 4 || !(event->raw[1]&4)
        || party->cursor_item != 50+1) {
        apply_wall_switch(a,event,false);
        return;
    }
    /* C+20f1f uses the same key list as Knock, then C+20d7c finds
       the first active thief in party order, in any class slot. */
    if (!knock_key(event->raw[6])) {
        say(a,"THIS LOCK NEEDS ITS KEY");
        party_remark(a,63);
        return;
    }
    unsigned actor=0;
    unsigned level=a->profile==PROFILE_ENHANCED ? lockpick_actor(party,&actor) : lockpick_level(party);
    int roll=0;
    /* DOS requires at least level + 3 and always rejects a natural 20.
       Success still runs the original switch group and collision checks. */
    if (level) {
        roll=campaign_roll(party,1,20,0,0);
        int required=(int)level+3;
        if (a->game.improved_lockpicking && level<=20)
            required=level>=13 ? 2 : 15-(int)level;
        if (roll != 20 && roll >= required) {
            apply_wall_switch(a,event,true);
            pick_notice(a,actor,level,roll,(event->raw[1]&4) ? "BLOCKED" : "UNLOCKED");
            return;
        }
    }
    if (campaign_roll(party,1,20,0,0) <= 2) {
        campaign_take_item(party,50);
        say(a,"THE LOCK PICKS BROKE");
        party_remark(a,65);
        pick_notice(a,actor,level,roll,"PICKS BROKE");
    } else {
        say(a,level ? "THE LOCK RESISTS" : "NO ACTIVE THIEF");
        party_remark(a,64);
        pick_notice(a,actor,level,roll,"LOCK RESISTS");
    }
}

static bool offer_party_notice(App *a, unsigned text, unsigned seen) {
    if (seen && campaign_flag(&a->campaign, seen)) return false;
    Dialogue next = {.stage = DIALOGUE_REPLY, .text_id = text, .effect_count = seen != 0,
                     .effects = {{DIALOGUE_SET_FLAG, seen}}};
    if (!gd_text(&a->game, next.text_id, next.text, sizeof(next.text))) return false;
    unsigned alive = 0;
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i)
        if (a->campaign.party[i].hp > 0) ++alive;
    dialogue_party_text(next.text, alive > 1);
    a->dialogue = next;
    a->dialogue_level = a->level;
    a->dialogue_speaker = UINT32_MAX;
    return true;
}

#include "party_remarks.h"

/* CODE.2 +1ce68 dispatches the pending notice after the whole action
   group runs. +1ca2c takes the first eligible match (including secondary
   classes). +1c924 scans from a random seat, preferring the founders. */
static void discovery_notice(App *a, unsigned id) {
    Campaign *party = &a->campaign;
    unsigned seen = id == 32 ? 0 : 128+id;
    /* +1e391 draws the alternative before the once-only check. */
    unsigned alternative = id == 96 ? 768+campaign_roll(party,1,2,0,0) : 0;
    if (seen && campaign_flag(party,seen)) return;
    unsigned size = campaign_size(party), speaker = size, text = 0;
    int race = -1;
    switch (id) {
    case 5:  text = 668; alternative = 669; break;
    case 8:  text = 676; break;
    case 19: text = 697; race = 4; alternative = 698; break;
    case 32: text = 717; race = 5; break;
    case 50: text = 741; race = 4; break;
    case 96: text = 768; race = 5; break;
    default: return;
    }
    for (unsigned i = 0; i < size; ++i) {
        const CampaignMember *m = party->party+i;
        if (!campaign_participates(m)) continue;
        if (id == 5 && !opening_class(m,5)) continue;
        if (id == 8 && !opening_class(m,2)) continue;
        if (race >= 0 && m->race != race) continue;
        /* +2d9fc rolls once per eligible elf, stopping on first success. */
        if (id == 32 && campaign_roll(party,1,2,0,0) != 1) continue;
        speaker = i;
        break;
    }
    if (speaker == size && id == 8) {
        for (unsigned i = 0; i < size; ++i) {
            const CampaignMember *m = party->party+i;
            if (campaign_participates(m) && m->race == 5) {
                speaker = i;
                text = 677;
                break;
            }
        }
    }
    bool generic=speaker==size && alternative;
    if (generic) {
        text = alternative;
        unsigned start = campaign_roll(party,1,PARTY_CAPACITY,0,0)-1;
        for (unsigned pass = 0; pass < 2 && speaker == size; ++pass)
            for (unsigned j = 0; j < PARTY_CAPACITY; ++j) {
                unsigned i = (start+j)%PARTY_CAPACITY;
                if (i < size && (pass || !party->companion[i]) && campaign_participates(&party->party[i])) {
                    speaker = i;
                    break;
                }
            }
    }
    if (speaker == size) {
        if (seen) campaign_set_flag(party,seen);
    } else if (offer_party_notice(a,text,seen)) {
        a->voice = generic && a->profile==PROFILE_ENHANCED ? generic_voice(a) : speaker;
        a->dialogue.party_portrait = true;
    }
}

/* Only accept the original discovery groups. Their secondary actions
   disable linked plates or set a story bit, never open the secret itself. */
static bool discovery_group(App *a, const GdCellEvent *trigger, const uint8_t *actions, unsigned count) {
    if (!count || actions[0] != 12) return false;
    unsigned id = actions[3];
    if (id == 32 || id == 50 || id == 96) {
        if (count == 1) discovery_notice(a,id);
        return true;
    }
    if (id == 5 && a->level == 23) {
        /* +378 skips the missing (9,46) target and continues to op 8. */
        if (count == 3 && actions[5] == 1 && !gd_cell_event(&a->map,actions[7],actions[6])
            && actions[10] == 8 && actions[13] == 82) {
            campaign_set_flag(&a->campaign,82);
            discovery_notice(a,id);
        }
        return true;
    }
    if (id != 8 || a->level != 26) return false;
    if (count != 4) return true;
    WorldChange plates[3];
    for (unsigned i = 0; i < 3; ++i) {
        const uint8_t *op = actions+5*(i+1);
        const GdCellEvent *target = gd_cell_event(&a->map,op[2],op[1]);
        if (op[0] != 1 || !target || target->raw[0] != 3 || target->raw[2] != trigger->raw[2]) return true;
        plates[i] = (WorldChange){a->level,target->record_offset,WORLD_EVENT_FLAGS,target->raw[1] & ~4u};
    }
    if (world_state_commit(&a->world,plates,3)) {
        for (unsigned i = 0; i < 3; ++i) apply_world_change(&a->map,plates+i);
        discovery_notice(a,id);
    }
    return true;
}

static void church_notice(App *a, unsigned id) {
    if (id == 12) {
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
            const CampaignMember *m = &a->campaign.party[i];
            if (m->hp > 0 && (m->classes[0] == 1 || !m->alignment)) {
                offer_party_notice(a,684,140);
                return;
            }
        }
        campaign_set_flag(&a->campaign,140);
        return;
    }
    unsigned text = id == 75 ? 766 : id == 23 ? 703 : id == 24 ? 704 : 687;
    if (id == 14) {
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
            const CampaignMember *member = &a->campaign.party[i];
            if (member->hp > 0 && (member->classes[0] == 1 ||
                memchr(member->classes,3,sizeof(member->classes)))) text = 686;
        }
    }
    if (offer_party_notice(a,text,128+id) && text != 686) campaign_roll(&a->campaign,1,4,0,0);
}

/* Area 12 groups 8 and 10 disable four other notices or plates.
   Validate the entire group before toggling a door or staging a movie. */
static bool crypt_group(App *a, unsigned group, bool after_movie) {
    const uint8_t *actions;
    unsigned count;
    if (a->level != 12 || (group != 8 && group != 10)
        || !gd_area_actions(&a->game,12,group,&actions,&count) || count != 5) return false;
    WorldChange disabled[4];
    unsigned used = 0;
    WorldDoor *door = NULL;
    bool movie = false, obstructed = false;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *op = actions + i*5;
        unsigned x = op[2], y = op[1];
        if (op[0] == 1) {
            const GdCellEvent *p = gd_cell_event(&a->map,x,y);
            if (!p || p->raw[0] != 3 || used == 4) return false;
            disabled[used++] = (WorldChange){12,p->record_offset,WORLD_EVENT_FLAGS,p->raw[1] & ~4u};
        } else if (op[0] == 2 && group == 8 && x == 33 && y == 20 && !door) {
            int index = active_door(a,x,y);
            if (index < 0) return false;
            obstructed = doorway_occupied(a,(unsigned)index);
            door = door_state(a,(unsigned)index);
            if (!door || door->moving) return false;
        } else if (op[0] == 11 && group == 10 && op[3] == 7 && !movie) movie = true;
        else return false;
    }
    if (used != 4) return false;
    if (movie) {
        if (campaign_flag(&a->campaign,37)) return false;
        if (!after_movie) {
            a->pending_cinematic = 7+1;
            return true;
        }
        /* Stage the plate changes as well. Arrival callbacks must see
           and extend this list, never have their writes replaced later. */
        WorldState draft = {0};
        if (!world_state_commit(&draft,a->world.changes,a->world.change_count)
            || !world_state_commit(&draft,disabled,used)) {
            world_state_free(&draft);
            return false;
        }
        const AreaArrival arrival = {11,0x28000,0x418000,270};
        WorldChange *old = a->world.changes;
        size_t count_before = a->world.change_count, capacity_before = a->world.change_capacity;
        a->world.changes = draft.changes;
        a->world.change_count = draft.change_count;
        a->world.change_capacity = draft.change_capacity;
        if (!travel_area(a,arrival.level,&arrival,ARRIVAL_AUDIENCE)) {
            if (!a->message_time) say(a,"CANNOT ENTER AREA. CHECK GAME DATA AND RETRY");
            free(a->world.changes);
            a->world.changes = old;
            a->world.change_count = count_before;
            a->world.change_capacity = capacity_before;
            return false;
        }
        free(old);
        return true;
    }
    if (!door || !world_state_commit(&a->world,disabled,used)) return false;
    for (unsigned i = 0; i < used; ++i) apply_world_change(&a->map,&disabled[i]);
    if (!obstructed) toggle_door(a,door);
    return true;
}

#include "crypt_step.h"

/* C+2a8, area 28. Group 4 closes five doors on arrival and group
   5 closes the remaining three on departure. Each door independently
   ignores an obstruction. The other plates open or toggle. */
static void side_plate(App *a, unsigned group) {
    const uint8_t *ops;
    unsigned count;
    if (group > 12 || !gd_area_actions(&a->game,28,group,&ops,&count) || !count || count > 5) return;
    WorldDoor *doors[5];
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *op = ops+5*i;
        int index = active_door(a,op[2],op[1]);
        if (index < 0 || op[0] > 2 || op[3] || op[4]) return;
        doors[i] = doorway_occupied(a,(unsigned)index) ? NULL : door_state(a,(unsigned)index);
    }
    for (unsigned i = 0; i < count; ++i) {
        WorldDoor *door = doors[i];
        if (!door || door->moving) continue;
        if (ops[5*i] == 2) toggle_door(a,door);
        else command_door(a,door,ops[5*i] == 0);
    }
}

/* Group 23, op 11/13. C+050d calls C+01fc on plate entry, without
   checking facing, selected speaker or the earlier recruitment location. */
static void irmgarde_plate(App *a) {
    Campaign *c=&a->campaign;
    if (campaign_flag(c,70)) return;
    unsigned slot=0;
    while (slot<campaign_size(c) && c->companion[slot]!=6) ++slot;
    if (slot==campaign_size(c)) {
        if (!campaign_flag(c,9)) offer_party_notice(a,campaign_flag(c,80) ? 765 : 764,202);
        return;
    }
    if (!campaign_can_act(&c->party[slot]) || a->map.width!=64 || a->map.height<=18) return;
    WorldChange open={5,18*a->map.width+54,WORLD_CELL_MATERIAL,0};
    if (!world_state_commit(&a->world,&open,1)) return;
    apply_world_change(&a->map,&open);
    a->map_generation=0;
    campaign_set_flag(c,70);
    if (offer_party_notice(a,742,0)) {
        a->dialogue.party_portrait=true;
        a->voice=slot;
    }
}

#include "floor_actions.h"

static void dispatch_story_notice(App *a, const GdCellEvent *event) {
    static const struct { unsigned event, text, prerequisite, speaker_class; } notices[] = {
        {9, 678, 0, 0}, {10, 679, 0x4b, 2}, {13, 685, 0, 3}, {28, 712, 0x4b, 0}, {85, 783, 0, 0}
    };
    if (!(event->raw[1] & 4)) return;
    const uint8_t *actions;
    unsigned count, notice = 0;
    if (a->level == 28) {
        side_plate(a,event->raw[2]);
        return;
    }
    if (a->level == 10 && event->raw[2] == 3) {
        chapel_arrival(a);
        return;
    }
    if (a->level == 12 && (event->raw[2] == 8 || event->raw[2] == 10)) {
        crypt_group(a,event->raw[2],false);
        return;
    }
    if (!gd_area_actions(&a->game, a->level, event->raw[2], &actions, &count)) return;
    if (discovery_group(a,event,actions,count)) return;
    /* The two exit plates close the crypt door only when fully open
       (op 1, C+378). Unlike group 5 they do not toggle it. */
    if (a->level == 12 && event->raw[2] == 7 && count == 1
        && !memcmp(actions,(uint8_t[]){1,28,21,0,0},5)) {
        int index = active_door(a,21,28);
        if (index >= 0 && !doorway_occupied(a,(unsigned)index)) {
            WorldDoor *door = door_state(a,(unsigned)index);
            if (door && !door->moving && door->fraction == 1) command_door(a,door,false);
        }
        return;
    }
    if (a->level == 29 && event->raw[2] >= 22 && event->raw[2] <= 28) {
        relic_entry(a,event->raw[2],actions,count);
        return;
    }
    if (castle_plate(a,event,actions,count)) return;
    /* Op 11 uses the argument, not the two spare coordinate bytes. */
    if (a->level==13 && event->raw[2]==8 && count==1 && actions[0]==11 && actions[3]==9) {
        a->pending_cinematic=10;
        return;
    }
    if ((a->level==7 || a->level==12 || a->level==13 || a->level==14 || a->level==20)
        && floor_doors(a,actions,count)) return;
    if ((a->level==5 || a->level==7 || a->level==12 || a->level==14)
        && floor_launches(a,actions,count,false)) return;
    if ((a->level==7 || a->level==12) && count==1 && actions[0]==4) {
        floor_material(a,actions);
        return;
    }
    if (a->level == 4) {
        castle_action(a,event,actions,count);
        return;
    }
    if (a->level == 0) {
        tower_plate(a,event,actions,count);
        return;
    }
    if (a->level == 5) {
        if (count==1 && !memcmp(actions,(uint8_t[]){11,0,0,13,0},5)) irmgarde_plate(a);
        else maze_action(a,event,actions,count);
        return;
    }
    if (a->level == 1 && count == 2 && actions[0] == 8 && (actions[3] == 86 || actions[3] == 87)
        && actions[5] == 1 && actions[6] == event->raw[4] && actions[7] == event->raw[5]) {
        WorldChange plate = {a->level,event->record_offset,WORLD_EVENT_FLAGS,event->raw[1] & ~4u};
        if (world_state_commit(&a->world,&plate,1)) {
            apply_world_change(&a->map,&plate);
            campaign_set_flag(&a->campaign,actions[3]);
        }
        return;
    }
    WorldChange disables[5];
    unsigned disabled=0;
    if (count>5) return;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *action = actions + 5*i;
        if (action[0] == 12) {
            if (notice) return;
            notice = action[3];
        } else if (action[0] == 1) {
            /* Supported notification groups only disable their own entry triggers. */
            const GdCellEvent *target = gd_cell_event(&a->map, action[2], action[1]);
            if (!target || target->raw[0] != 3 || target->raw[2] != event->raw[2]) return;
            disables[disabled++]=(WorldChange){a->level,target->record_offset,
                                                 WORLD_EVENT_FLAGS,target->raw[1]&~4u};
        } else return;
    }
    /* +378 clears every linked type-3 target regardless of whether
       +68f's notice subsequently finds a speaker. Doors are separate. */
    if (notice && disabled) {
        if (!world_state_commit(&a->world,disables,disabled)) return;
        for (unsigned i=0;i<disabled;++i) apply_world_change(&a->map,disables+i);
    }
    unsigned index = 0;
    if (a->level == 2 && notice == 52) {
        /* C+1dbc7 uses selector 10 (+1cb44). The once flag is set
           even when nobody meets the current intelligence threshold. */
        if (campaign_flag(&a->campaign,180)) return;
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
            const CampaignMember *m = a->campaign.party+i;
            if (m->hp > 0 && m->attributes[INTELLIGENCE] > 16) {
                if (offer_party_notice(a,743,180)) a->voice = i;
                return;
            }
        }
        campaign_set_flag(&a->campaign,180);
        return;
    }
    if ((a->level == 2 && notice == 71) || (a->level == 8 && (notice == 39 || notice == 70 || notice == 72))
        || (a->level == 1 && (notice == 38 || notice == 68))) {
        unsigned text = notice == 38 ? 723 : notice == 39 ? 724 : 761;
        if (offer_party_notice(a,text,128+notice)) {
            if (a->level == 2) a->voice = opening_voice(a,text);
            campaign_roll(&a->campaign,1,4,0,0);
        }
        return;
    }
    if (a->level == 11 && notice == 101) {
        /* Preserve the pre-existing village draw, shared bit with the cabin. */
        if (!campaign_flag(&a->campaign,229) && a->dialogue.stage==DIALOGUE_CLOSED) {
            party_remark(a,101);
            if (a->dialogue.text_id==681) campaign_roll(&a->campaign,1,4,0,0);
        }
        return;
    }
    if ((a->level == 21 && notice == 75) || (a->level == 12 && (notice == 14 || notice == 23 || notice == 24))) {
        church_notice(a,notice);
        return;
    }
    while (index < sizeof(notices)/sizeof(*notices) && notices[index].event != notice) ++index;
    if (index == sizeof(notices)/sizeof(*notices)) {
        party_remark(a,notice);
        return;
    }
    unsigned seen = 0x80 + notice;
    if (campaign_flag(&a->campaign, seen)) return;
    unsigned speaker_class = notices[index].speaker_class;
    bool can_speak = !speaker_class;
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
        const CampaignMember *member = &a->campaign.party[i];
        if (member->hp <= 0) continue;
        if (memchr(member->classes, (int)speaker_class, sizeof(member->classes))) can_speak = true;
    }
    if (!can_speak || (notices[index].prerequisite && !campaign_flag(&a->campaign, notices[index].prerequisite))) {
        campaign_set_flag(&a->campaign, seen);
        return;
    }
    offer_party_notice(a, notices[index].text, seen);
}

static bool enter_area_portal(App *a, const GdCellEvent *event) {
    AreaArrival arrival = {
        event->raw[6], ((uint32_t)event->raw[7] << 16) | 0x8000,
        ((uint32_t)event->raw[8] << 16) | 0x8000,
        a->yaw * 180 / PI - 90 + event->raw[9] * 45
    };
    /* C+2d564 checks the source cell before changing the active map. */
    bool cue = a->level == arrival.level;
    for (unsigned i = 0; !cue && i < a->map.placement_count; ++i) {
        const GdPlacement *p = &a->map.placements[i];
        cue = p->kind == GD_PLACEMENT_AUXILIARY && p->type_id == 173
            && p->x_fixed>>16 == event->raw[5] && p->y_fixed>>16 == event->raw[4];
    }
    /* C+18cb7 queues event 61 on loading Barovia. C+1ddef tests
       flag 189. Old saves can already have visited (30) without 189. */
    bool first_visit = arrival.level == 11 && !campaign_flag(&a->campaign,30);
    if (load_area(a, arrival.level, &arrival)) {
        if (first_visit && a->dialogue.stage==DIALOGUE_CLOSED && offer_party_notice(a,754,189)) {
            size_t end = strlen(a->dialogue.text);
            if (end+1 < sizeof(a->dialogue.text) &&
                gd_text(&a->game,795,a->dialogue.text+end+1,sizeof(a->dialogue.text)-end-1)) {
                a->dialogue.text[end] = '\n';
                format_party_dialogue(a);
            }
            for (unsigned i = 0; i < 2; ++i) campaign_roll(&a->campaign,1,4,0,0);
        }
        if (cue) audio_event(&a->audio,"portal",7,255,1,1);
        return true;
    }
    say(a, "CANNOT ENTER AREA");
    return false;
}

/* CODE.2 +2dce5 passes the tile being LEFT. Before charting the next
   view, test the first adjacent illusion with an unexplored far side.
   The dice and speaker selection are shared by both movement modes. */
static unsigned passage_witness(App *a, int x, int y) {
    static const int8_t delta[8][2]={{-1,0},{1,0},{0,-1},{0,1},{-1,1},{1,1},{-1,-1},{1,-1}};
    for (unsigned j=0;j<8;++j) {
        int dx=delta[j][0],dy=delta[j][1],cx=x+dx,cy=y+dy;
        if ((unsigned)(cx+dx)>=a->map.width || (unsigned)(cy+dy)>=a->map.height ||
            !(a->map.cells[cy*a->map.width+cx]&0x800) || chart_seen(a,cx+dx,cy+dy)) continue;
        for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
            const CampaignMember *pc=a->campaign.party+i;
            if (!campaign_participates(pc)) continue;
            unsigned threshold=pc->race==4 ? 4 : pc->race==5 ? 1 : 0;
            if (threshold && campaign_roll(&a->campaign,1,6,0,0)<=(int)threshold) return i;
        }
        break;
    }
    return PARTY_CAPACITY;
}

static void dispatch_cell_entry(App *a, double old_x, double old_y) {
    if (!a->campaign.active) return;
    int x = (int)floor(a->x), y = (int)floor(a->y);
    if (x == (int)floor(old_x) && y == (int)floor(old_y)) return;
    /* C+2dcf2 and C+2ddf1 test departure and arrival independently. */
    if (a->game.sound_bases_available) {
        for (int i = 0; i < 2; ++i) {
            unsigned cx = i ? x : (int)floor(old_x), cy = i ? y : (int)floor(old_y);
            if (cx < a->map.width && cy < a->map.height && (a->map.cells[cy*a->map.width+cx] & 0x800))
                audio_event(&a->audio,"concealed passage",a->game.world_sound_base+10,255,1,4);
        }
    }
    if (a->level == 28) {
        const GdCellEvent *old = gd_cell_event(&a->map,(int)floor(old_x),(int)floor(old_y));
        if (old && old->raw[0] == 3 && (old->raw[1] & 4) && old->raw[3] != 255)
            side_plate(a,old->raw[3]);
    }
    if (a->level == 5) {
        /* C+0x2dd32. Plates with a matching release group act again on departure. */
        const GdCellEvent *old = gd_cell_event(&a->map,(int)floor(old_x),(int)floor(old_y));
        if (old && old->raw[0] == 3 && old->raw[3] != 255 && old->raw[3] == old->raw[2])
            dispatch_story_notice(a,old);
    }
    const GdCellEvent *event = gd_cell_event(&a->map, x, y);
    if (!event) return;
    if (event->raw[0] == 6 && (event->raw[1] & 4) && !event->raw[6]) {
        a->yaw = remainder(a->yaw+PI,2*PI);
        /* A held movement would immediately send the party back over
           the same boundary. Re-arm on neutral input after this turn. */
        a->spinner_brake = a->profile==PROFILE_ENHANCED && !a->classic_travel.discrete;
        if (a->spinner_brake) say(a,"TURNED AROUND. RELEASE MOVEMENT TO CONTINUE");
        return;
    }
    if (event->raw[0] == 3) { dispatch_story_notice(a, event); return; }
    if (event->raw[0] != 8) return;
    /* CODE.2+0x2dea5 handles portals entered on foot. */
    if (!enter_area_portal(a, event)) {
        a->x = old_x; a->y = old_y;
    }
}

static void crossed_cell(App *a, double old_x, double old_y) {
    unsigned level=a->level;
    unsigned witness=passage_witness(a,(int)old_x,(int)old_y);
    chart_observe(a);
    dispatch_cell_entry(a,old_x,old_y);
    /* Do not replace a story panel, interrupt an arrival or open a
       second conversation over a mandatory scripted response. */
    if (witness<PARTY_CAPACITY && level==a->level && a->dialogue.stage==DIALOGUE_CLOSED
        && offer_party_notice(a,716,0)) {
        a->voice=witness;
        a->dialogue.party_portrait=true;
    }
}

static bool player_position_clear(const App *a, double x, double y) {
    return walkable(a, x, y) && !opening_actor_blocks(a, x, y)
        && !npc_occupies(a, x, y, UINT32_MAX, true);
}

static bool try_area_threshold(App *a, double x, double y) {
    enum { BAROVIA_EXTERIOR = 11 };
    if (!a->campaign.active) return false;
    /* C+0x2d5d0 probes the party's collision rectangle. A type-8 event
       on a wall cell with flag 0x1000 transfers the party on contact. */
    for (unsigned corner = 0; corner < 4; ++corner) {
        int tx = (int)floor(x + ((corner & 1) ? PLAYER_RADIUS : -PLAYER_RADIUS));
        int ty = (int)floor(y + ((corner & 2) ? PLAYER_RADIUS : -PLAYER_RADIUS));
        const GdCellEvent *event = gd_cell_event(&a->map, tx, ty);
        if (!event || event->raw[0] != 8) continue;
        unsigned destination = event->raw[6];
        /* A grid step from inside an old overlap could otherwise
           trigger the portal behind the live guard in a single jump. */
        if (a->level==15 && destination==3) {
            const NpcArea *area=active_npcs(a);
            for (unsigned i=0;area && i<area->count;i++) {
                if (a->map.placements[i].type_id!=15 || !live_npc_target(a,i)) continue;
                const NpcActor *guard=area->actors+i;
                double r=(guard->def.radius+1000u)/65536.;
                if (fabs(a->x-guard->x_fixed/65536.)<=r &&
                    fabs(a->y-guard->y_fixed/65536.)<=r) return false;
            }
        }
        bool tavern = (a->level == BAROVIA_EXTERIOR && destination == VISTANI_TAVERN_LEVEL)
                   || (a->level == VISTANI_TAVERN_LEVEL && destination == BAROVIA_EXTERIOR)
                   || (a->level==20 && destination==20 && tx==15 && event->raw[7]==14
                       && event->raw[9]==4 && ((ty==5 && event->raw[8]==21) || (ty==21 && event->raw[8]==5)));
        /* Switch 93,8 is the sole source of clearance at 92,9. On
           return load_area_at checks the persisted opening before commit. */
        bool basement=(a->level==10 && tx==91 && ty==9 && destination==7 && !material(a,92,9))
                   || (a->level==7 && tx==40 && ty==41 && destination==10);
        bool village = basement || (a->level==11 && destination==10) || (a->level==10 && destination==11);
        bool huts = (a->level==24 && (destination==27 || destination==30))
                 || (destination==24 && (a->level==27 || a->level==30));
        bool cellar = a->level == 6 && tx == 6 && ty == 63 && destination == 10
                   && event->raw[7] == 49 && event->raw[8] == 96 && !event->raw[9];
        bool church = !event->raw[9] && (
            (a->level == 11 && destination == 21 &&
                ((tx == 22 && ty == 22 && event->raw[7] == 2 && event->raw[8] == 11) ||
                 (tx == 34 && ty == 28 && event->raw[7] == 12 && event->raw[8] == 19))) ||
            (a->level == 21 && destination == 11 &&
                ((tx == 1 && ty == 11 && event->raw[7] == 21 && event->raw[8] == 22) ||
                 (tx == 12 && ty == 20 && event->raw[7] == 34 && event->raw[8] == 29))));
        bool woods = tx == 26 && ty == 1 && !event->raw[9] && a->level == 24
                  && destination == 5 && event->raw[7] == 21 && event->raw[8] == 62;
        bool south = a->level == 5 && destination == 24 && tx == 21 && ty == 63
                  && event->raw[7] == 26 && event->raw[8] == 2 && !event->raw[9];
        bool library = (a->level == 18 && destination == 1) || (a->level == 1 && (destination == 18 || !destination))
                    || (a->level == 0 && destination == 1);
        bool chapel = (tx == 22 && ty == 92 && ((a->level == 11 && destination == 10)
                    || (a->level == 10 && destination == 11)))
                    || ((a->level == 8 && destination == 15) || (a->level == 15 && destination == 8));
        /* Only the reciprocal wall events with clear stock arrivals.
           Destination coordinates and relative facing come from each record. */
        bool side = (a->level == 19 && destination == 23 && tx == 3 && ty == 12
                     && event->raw[7] == 11 && event->raw[8] == 44 && event->raw[9] == 1)
                 || (a->level == 0 && destination == 2) || (a->level == 2 && destination == 0)
                 || (a->level == 12 && destination == 28) || (a->level == 28 && destination == 12);
        if (!village && !huts && !side && !chapel && !library && !tavern && !cellar && !church && !woods && !south
            && !castle_threshold(a->level,event->raw) && !castle_stairs(a->level,destination,tx,ty)) continue;
        uint16_t cell = a->map.cells[ty*a->map.width + tx];
        if ((cell & 0x1800) != 0x1000 || !(cell & 63)) continue;
        if (church) {
            if (!enter_area_portal(a,event)) return false;
            if (destination == 21) church_notice(a,12);
            return true;
        }
        if (!cellar) return enter_area_portal(a, event);
        /* C+0x18cf5. Preflight the purse before releasing the source map. */
        unsigned coins;
        if (!campaign_coin_offer(&a->campaign,&a->game,&coins) || !enter_area_portal(a,event)) return false;
        campaign_set_flag(&a->campaign,194);
        if (coins == 15) campaign_set_flag(&a->campaign,209);
        else if (!campaign_flag(&a->campaign,209) && offer_party_notice(a,776,0))
            campaign_roll(&a->campaign,1,4,0,0);
        return true;
    }
    return false;
}

/* The DOS player collision handler tests the first material bank. Only
   contact with a plain fog wall triggers this, never standing nearby. */
static bool fog_contact(App *a, double x, double y) {
    if (!a->campaign.active || !campaign_party_alive(&a->campaign) ||
        (x == a->x && y == a->y)) return false;
    if (!isfinite(x) || !isfinite(y) || x < 0 || y < 0 ||
        x >= a->map.width || y >= a->map.height) return false;
    for (unsigned corner = 0; corner < 4; ++corner) {
        int col = (int)floor(x + ((corner & 1) ? PLAYER_RADIUS : -PLAYER_RADIUS));
        int row = (int)floor(y + ((corner & 2) ? PLAYER_RADIUS : -PLAYER_RADIUS));
        if (col < 0 || row < 0 || (unsigned)col >= a->map.width || (unsigned)row >= a->map.height)
            continue;
        uint16_t cell = a->map.cells[row*a->map.width + col];
        if ((cell & 0x1800) || !(cell & 63)) continue;
        unsigned texture = a->map.materials[0][cell & 63];
        if (texture < 0x242 || texture > 0x247) continue;
        if (campaign_flag(&a->campaign, 0x3e)) {
            /* The protected transition has the same target even when the
               original mist sequence is skipped before its load frame. */
            AreaArrival target;
            switch (a->level) {
            case 8: case 18: case 23: case 24: case 25: case 26: case 31:
                target = (AreaArrival){17, 0xd8000, 0x238000, 180};
                break;
            case 16: case 17:
                target = (AreaArrival){31, 0x218000, 0x28000, 0};
                break;
            default:
                return false;
            }
            if (!load_area(a, target.level, &target)) say(a, "CANNOT ENTER AREA");
            return true;
        }
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i) {
            CampaignMember *member = &a->campaign.party[i];
            int hp = member->hp;
            if (hp <= 0) continue;
            int amount=campaign_roll(&a->campaign, 1, 2, 0, 0);
            campaign_hurt_member(member,amount);
            if (!(a->developer && a->god)) portrait_impact(a,i,amount);
            if (a->developer && a->god) member->hp = hp;
            log_changes(a,i,hp,member->conditions,"the mist");
            if (terminal_hit(a)) return true;
        }
        a->yaw = remainder(a->yaw + PI, 2*PI);
        /* C+2d211 dispatches event 46 after turning around. C+1d999
           checks protection and Vistani knowledge. Both replies repeat. */
        if (campaign_party_alive(&a->campaign)) opening_reply(a,campaign_flag(&a->campaign,78) ? 734 : 799);
        return true;
    }
    return false;
}

static bool cellar_contact(App *a, double x, double y) {
    /* C+2ce3b checks contact with auxiliary 122, not an area-edge event.
       The stock INIT half-width is 0x8fa0 on both axes. */
    if (a->campaign.active && a->level==5 && fabs(x-55.5)<1 && fabs(y-9.5)<1) {
        for (unsigned i=0;i<a->map.placement_count;++i) {
            const GdPlacement *p=&a->map.placements[i];
            if (p->kind!=GD_PLACEMENT_AUXILIARY || p->type_id!=122 || p->hidden
                || fabs(x*65536-p->x_fixed)>0x8fa0 || fabs(y*65536-p->y_fixed)>0x8fa0) continue;
            const AreaArrival arrival={24,0x268000,0x378000,90};
            if (!travel_area(a,24,&arrival,ARRIVAL_IVLIS)) say(a,"CANNOT ENTER AREA");
            return true;
        }
    }
    bool woods = a->level == 23 && fabs(x-11.5) < 1 && fabs(y-43.5) < 1;
    if (a->campaign.active && (woods || (a->level == 10 && campaign_flag(&a->campaign,194)))) {
        const GdPlacement *p = woods ? hatch_at(&a->map,11,43) : cellar_hatch(&a->map);
        if (p && p->frame_offset == 1 && fabs(x*65536-p->x_fixed) <= 0x8fa0
            && fabs(y*65536-p->y_fixed) <= 0x8fa0) {
            /* C+0x2cc88 uses a fixed destination and heading. */
            const AreaArrival back = woods ? (AreaArrival){19,0x38000,0xa8000,180}
                                            : (AreaArrival){6,0x68000,0x3e8000,180};
            if (!load_area(a,back.level,&back)) say(a,"CANNOT ENTER AREA");
            return true;
        }
    }
    return false;
}

static bool try_player_position(App *a, double x, double y) {
    if (!player_position_clear(a, x, y)) return try_area_threshold(a, x, y);
    if (cellar_contact(a,x,y)) return a->level == 6 || a->level == 19 || a->level == 24;
    a->x = x;
    a->y = y;
    return true;
}

/* Collision may resolve the two axes separately, but the accepted drag
   is a single segment. Visit every crossed tile in order. A corner tie
   enters just the diagonal cell. Never continue in a new area or modal. */
static void dispatch_travel(App *a, double x, double y) {
    if (!a->campaign.active) return;
    if ((int)x!=(int)a->x || (int)y!=(int)a->y) {
        chart_visit(a,(int)x,(int)y);
    }
    double end_x=a->x, end_y=a->y, dx=end_x-x, dy=end_y-y;
    int cx=(int)floor(x), cy=(int)floor(y);
    int tx=(int)floor(end_x), ty=(int)floor(end_y);
    if (abs(tx-cx)+abs(ty-cy)<=1) {
        if (tx!=cx || ty!=cy) crossed_cell(a,x,y);
        return;
    }
    int sx=dx>0 ? 1 : -1, sy=dy>0 ? 1 : -1;
    double previous_x=x, previous_y=y;
    while (cx!=tx || cy!=ty) {
        double u=cx==tx ? INFINITY : (cx+(sx>0)-x)/dx;
        double v=cy==ty ? INFINITY : (cy+(sy>0)-y)/dy;
        double entry=fmin(u,v);
        if (u<=v+1e-12) cx+=sx;
        if (v<=u+1e-12) cy+=sy;
        u=cx==tx ? 1 : (cx+(sx>0)-x)/dx;
        v=cy==ty ? 1 : (cy+(sy>0)-y)/dy;
        double t=(entry+fmin(u,v))*.5;
        bool last=cx==tx && cy==ty;
        double px=last ? end_x : x+t*dx, py=last ? end_y : y+t*dy;
        if (!player_position_clear(a,px,py)) {
            a->x=previous_x;
            a->y=previous_y;
            return;
        }
        a->x=px; a->y=py;
        unsigned level=a->level;
        double yaw=a->yaw;
        crossed_cell(a,previous_x,previous_y);
        if (a->level!=level || a->x!=px || a->y!=py || a->yaw!=yaw
            || a->dialogue.stage!=DIALOGUE_CLOSED) return;
        previous_x=px; previous_y=py;
    }
}

static bool mobile(const Campaign *campaign) {
    for (unsigned i = 0; i < campaign_size(campaign); ++i)
        if (campaign_can_act(&campaign->party[i])) return true;
    return false;
}

static void move_camera(App *a, double forward, double strafe, double turn, double dt, bool fast) {
    if (a->dialogue.stage != DIALOGUE_CLOSED) return;
    if (a->campaign.active && !mobile(&a->campaign)) return;
    if (dt > 0.05) dt = 0.05;
    /* The north-up chart maps -X to north and +Y to east. Positive
       input means right, so turn toward decreasing yaw and strafe along
       (sin(yaw), -cos(yaw)), the same basis as the screen rays. */
    a->yaw -= turn * dt * 2.0;
    if (a->spinner_brake && a->profile==PROFILE_ENHANCED && !a->classic_travel.discrete) {
        if (forward || strafe) return;
        a->spinner_brake=false;
    }
    double magnitude = hypot(forward, strafe);
    if (magnitude > 1) { forward /= magnitude; strafe /= magnitude; }
    double distance = dt * (fast ? 4.0 : 2.2);
    double vx = (cos(a->yaw)*forward + sin(a->yaw)*strafe) * distance;
    double vy = (sin(a->yaw)*forward - cos(a->yaw)*strafe) * distance;
    double old_x = a->x, old_y = a->y;
    unsigned generation = a->area_generation;
    if (fog_contact(a, a->x+vx, a->y+vy)) return;
    try_player_position(a, a->x+vx, a->y);
    if (a->area_generation == generation) try_player_position(a, a->x, a->y+vy);
    if (a->area_generation == generation) dispatch_travel(a, old_x, old_y);
}

static void classic_toggle_steps(App *a) {
    ClassicTravel *travel = &a->classic_travel;
    classic_stop_travel(a);
    if (!travel->discrete) {
        /* Only the explicit DOS mode switch centers the party. Loading
           a save or changing profile must leave the saved pose intact. */
        double x = floor(a->x)+0.5, y = floor(a->y)+0.5;
        if (!player_position_clear(a,x,y)) {
            say(a,"CELL CENTER BLOCKED");
            return;
        }
        a->x = x;
        a->y = y;
        a->yaw = floor(a->yaw/(PI/2)+0.5)*(PI/2);
    }
    travel->discrete = !travel->discrete;
    if (a->profile == PROFILE_CLASSIC) a->classic_continuous = !travel->discrete;
    else a->enhanced_grid = travel->discrete;
    say(a, travel->discrete ? "DISCRETE TRAVEL" : "CONTINUOUS TRAVEL");
}

static bool classic_try_motion(App *a, double dx, double dy) {
    if (!a->classic_travel.discrete && hypot(dx, dy) >= 1) {
        /* Large SDL deltas must still respect intervening terrain and doors. */
        unsigned steps = (unsigned)ceil(hypot(dx, dy)*4);
        for (unsigned i = 1; i < steps; ++i) {
            double x = a->x+dx*i/steps, y = a->y+dy*i/steps;
            if (!player_position_clear(a, x, y)) return fog_contact(a, x, y) || try_area_threshold(a, x, y);
            if (cellar_contact(a,x,y)) return true;
        }
    }
    return fog_contact(a, a->x+dx, a->y+dy) || try_player_position(a, a->x+dx, a->y+dy);
}

static void classic_travel_update(App *a, ClassicHit input, double dt) {
    ClassicTravel *travel = &a->classic_travel;
    if (!travel->relative && !travel->discrete) {
        move_camera(a, input.forward, input.strafe, input.turn, dt, input.fast);
        return;
    }
    if (a->dialogue.stage != DIALOGUE_CLOSED || !mobile(&a->campaign)) return;
    bool relative_motion = !travel->discrete && travel->relative && (travel->dx || travel->dy || travel->advance);
    if (!travel->discrete && !relative_motion && (input.forward || input.strafe || input.turn)) {
        move_camera(a, input.forward, input.strafe, input.turn, dt, input.fast);
        return;
    }
    if (!relative_motion && !input.forward && !input.strafe && !input.turn) {
        a->spinner_brake=false;
        travel->repeat = 0;
        return;
    }
    if (travel->repeat > 0) {
        travel->repeat -= fmin(dt, 2/18.2065);
        if (travel->repeat > 0) return;
    }
    travel->repeat += 2/18.2065; /* DOS requests two BIOS timer ticks between polls. */
    ClassicTravelStep step = {0};
    if (relative_motion) step = classic_relative_step(travel);
    double forward = step.distance ? step.distance : input.forward;
    double strafe = input.strafe;
    double turn = step.turn_degrees ? step.turn_degrees : -input.turn*90;
    a->yaw = remainder(a->yaw + turn*PI/180, 2*PI);
    if (turn) chart_observe(a);
    double dx = cos(a->yaw)*forward+sin(a->yaw)*strafe;
    double dy = sin(a->yaw)*forward-cos(a->yaw)*strafe;
    if (travel->discrete && (forward || strafe)) {
        /* C+2df2c selects one of eight vectors. Strafe replaces advance.
           Center only on a successful step, even from a continuous save. */
        double angle = a->yaw + (strafe ? -copysign(PI/2,strafe) : forward < 0 ? PI : 0);
        /* Enhanced free look aims at the nearest direction, so a slight
           mouse movement either side of north still moves north. */
        double bias = a->profile == PROFILE_CLASSIC ? 1e-10 : .5;
        double sector = floor(angle*4/PI + bias)*(PI/4);
        dx = round(cos(sector)) + (floor(a->x)+0.5-a->x);
        dy = round(sin(sector)) + (floor(a->y)+0.5-a->y);
    }
    double x = a->x, y = a->y;
    unsigned generation = a->area_generation;
    if ((dx || dy) && !classic_try_motion(a, dx, dy) && dx && dy
        && (!travel->discrete || (fabs(dx) > 0.5 && fabs(dy) > 0.5))
        && !classic_try_motion(a, 0, dy))
        classic_try_motion(a, dx, 0);
    if (a->area_generation == generation) dispatch_travel(a, x, y);
}

static bool write_ppm(App *a, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool classic = classic_display(a);
    unsigned w = classic ? CLASSIC_W : SCREEN_W, h = classic ? CLASSIC_H : SCREEN_H;
    const uint32_t *pixels = classic ? a->classic_frame : a->frame;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (unsigned i = 0; i < w*h; ++i) {
        uint32_t c = pixels[i];
        uint8_t rgb[3] = {(uint8_t)(c>>16), (uint8_t)(c>>8), (uint8_t)c};
        if (fwrite(rgb, 1, 3, f) != 3) { fclose(f); return false; }
    }
    return fclose(f) == 0;
}

static void capture(App *a, SDL_Window *window, bool enabled) {
    if (a->carry_aim_item!=a->campaign.cursor_item) a->carry_aim_item=0;
    if (enabled && a->profile==PROFILE_ENHANCED && a->campaign.cursor_item && !a->carry_aim_item) {
        a->carry_resume_capture=true;
        return;
    }
    if (window) {
        SDL_SetWindowRelativeMouseMode(window, enabled);
        a->captured = SDL_GetWindowRelativeMouseMode(window);
    } else if (!enabled) {
        a->captured = false;
    }
}

/* The last pickup opens a chain of three replies across a level load.
   Keep the pointer free until the final reply has actually closed. */
static void dialogue_capture(App *a, SDL_Window *window) {
    if (a->dialogue.stage != DIALOGUE_CLOSED) {
        if (a->captured) {
            if (a->profile == PROFILE_ENHANCED && a->mist.stage == MIST_WALK)
                a->mist_resume_capture = true;
            capture(a,window,false);
        }
    } else if (a->mist_resume_capture && a->mist.stage == MIST_IDLE) {
        a->mist_resume_capture = false;
        if (window && a->profile == PROFILE_ENHANCED && a->level == 23
            && a->view == EXPLORE && !a->help && !a->inventory_open && !a->spellbook_open
            && a->pause.mode == PAUSE_CLOSED && a->slots.mode == SLOTS_CLOSED)
            capture(a,window,true);
    }
}

static void mouse_look(App *a, double xrel, double yrel) {
    if (!a->captured || a->view != EXPLORE || a->help || a->inventory_open || a->spellbook_open
        || a->dialogue.stage != DIALOGUE_CLOSED
        || !isfinite(xrel) || !isfinite(yrel)) return;
    double scale = MOUSE_RADIANS*a->mouse_sensitivity/observation_scale(a);
    a->yaw = remainder(a->yaw - xrel*scale, 2*PI);
    a->pitch = fmax(-MAX_PITCH, fmin(MAX_PITCH,
        a->pitch + (a->invert_mouse_y ? yrel : -yrel)*scale));
}

static bool read_herald(App *a,unsigned panel) {
    if (a->level!=8 || (panel!=4 && panel!=10)) return false;
    uint8_t *page=NULL;
    if (!gd_herald(&a->game,panel,&page)) {
        say(a,"COULD NOT READ THE INSCRIPTION");
        return true;
    }
    free(a->herald);
    a->herald=page;
    a->reading_panel=panel;
    a->dialogue=(Dialogue){.stage=DIALOGUE_SIGN};
    return true;
}

static void click_explore(App *a, SDL_Window *window) {
    if (a->view != EXPLORE || a->help || a->inventory_open || a->dialogue.stage != DIALOGUE_CLOSED) return;
    if (!a->captured) {
        capture(a, window, true);
        return;
    }
    CrosshairTarget aim = crosshair_target(a);
    aim.wall_switch=center_control(a,aim);
    if (read_herald(a,aim.sign)) return;
    if (aim.sign || readable_sign(a,aim.sprite)) {
        a->reading_panel=aim.sign ? aim.sign : 1;
        a->dialogue=(Dialogue){.stage=DIALOGUE_SIGN};
        return;
    }
    if (aim.sprite.kind == SCENE_HIT_ORIGINAL) {
        if (start_conversation(a, window, aim.sprite.index)) return;
        if (opening_encounter(a) && aim.sprite.index == a->campaign.assassin) attack_opening(a, ATTACK_AUTO);
        else if (live_npc_target(a, aim.sprite.index)) attack_npc(a, window, aim.sprite.index, ATTACK_AUTO);
        else if (opening_pickable(a, aim.sprite.index)) pickup_opening_at(a, aim.sprite.index);
        else pickup_camp_at(a, aim.sprite.index);
    } else if (aim.sprite.kind == SCENE_HIT_AUTHORED) {
        if (a->scene.objects[aim.sprite.index].portable) pickup_item_at(a, aim.sprite.index);
    } else if (aim.wall_switch) {
        interact_wall_switch(a, aim.wall_switch);
    } else if (aim.door >= 0) {
        interact_door_at(a, aim.door);
    } else if (a->profile==PROFILE_ENHANCED && lock_tool(&a->game,(int)a->campaign.cursor_item-1)) {
        say(a,"MOVE CLOSER AND AIM AT THE LOCK");
    }
}

static void open_inventory(App *a, SDL_Window *window, unsigned member) {
    a->drag=(InventoryDrag){0};
    if (member >= campaign_size(&a->campaign)) return;
    classic_leave_relative(a, window);
    a->armour_preview.key=0;
    a->shape_menu=false;
    a->inventory_open = true;
    a->inventory_member = member;
    a->inventory_resume_capture = a->campaign.active && a->captured;
    a->inventory_mouse_x=a->pointer_x/HUD_SCALE;
    a->inventory_mouse_y=a->pointer_y/HUD_SCALE;
    a->item_selected = false;
    a->character_sheets = 0;
    capture(a, window, false);
}

static void close_inventory(App *a, SDL_Window *window) {
    a->meeting=CLOSED_PARTY;
    a->drag=(InventoryDrag){0};
    a->inventory_open = false;
    a->open_container = 0;
    a->item_selected = false;
    a->inventory_item_cursor = false;
    if (a->profile==PROFILE_ENHANCED && a->campaign.cursor_item && a->captured) {
        a->carry_resume_capture=true;
        capture(a,window,false);
    }
    if (a->inventory_resume_capture && a->dialogue.stage == DIALOGUE_CLOSED) capture(a, window, true);
    a->inventory_resume_capture = false;
}

static unsigned swapped_index(unsigned slot, unsigned first, unsigned second) {
    return slot == first ? second : slot == second ? first : slot;
}

static void reorder_slots(App *a, unsigned first, unsigned second) {
    if (first == second || !campaign_swap_slots(&a->campaign,first,second)) return;
    /* A pending Classic exchange belongs to the previous layout. Cancel it
       before the next input can commit a draft against reordered owners. */
    classic_cancel_items(a);
    PortraitHit hit=a->hits[first];
    a->hits[first]=a->hits[second];
    a->hits[second]=hit;
    LevelGain gain = a->gains[first];
    a->gains[first] = a->gains[second];
    a->gains[second] = gain;
    uint8_t *portrait = a->hud.portraits[first];
    a->hud.portraits[first] = a->hud.portraits[second];
    a->hud.portraits[second] = portrait;
    a->inventory_member = swapped_index(a->inventory_member,first,second);
    a->spell_member = swapped_index(a->spell_member,first,second);
    if (a->item_selected) a->selected_member = swapped_index(a->selected_member,first,second);
    unsigned sheets = a->character_sheets;
    if (((sheets >> first) ^ (sheets >> second)) & 1u)
        a->character_sheets ^= (1u << first) | (1u << second);
    say(a, "PARTY ORDER CHANGED");
}

static void close_spellbook(App *a, SDL_Window *window) {
    a->spellbook_open = false;
    if (a->spellbook_resume_capture) capture(a, window, true);
    a->spellbook_resume_capture = false;
}

static void open_spellbook(App *a, SDL_Window *window) {
    classic_cancel_items(a);
    classic_leave_relative(a, window);
    a->shape_menu=false;
    a->planning=false;
    a->spellbook_open = true;
    a->prayer_page = false;
    a->book_hover = 0;
    a->pending_spell = 0;
    a->spellbook_resume_capture = a->captured;
    a->message_time = 0;
    capture(a, window, false);
}

static void cast_on_member(App *a, SDL_Window *window, unsigned member);

static void begin_targeting(App *a, SDL_Window *window, unsigned spell);

static void select_spell(App *a, SDL_Window *window, unsigned spell) {
    CampaignCast status = campaign_spell_status(&a->game, &a->campaign, a->spell_member, spell);
    if (status != CAST_OK) {
        if (a->spell_member<campaign_size(&a->campaign) && a->campaign.party[a->spell_member].form) {
            say(a,"RETURN TO NORMAL BEFORE CASTING"); return;
        }
        if (spell<SPELLS_PER_BOOK && a->spell_member<campaign_size(&a->campaign)
            && campaign_mage_blocked(&a->game,&a->campaign.party[a->spell_member])) {
            if (a->profile==PROFILE_ENHANCED) say(a,"REMOVE ARMOR TO CAST MAGE SPELLS");
            return;
        }
        say(a, spell==SPELL_TURN && a->spell_member<campaign_size(&a->campaign)
               && a->campaign.party[a->spell_member].divine.hidden_until ?
               "CANNOT TURN WHILE VEILED" : status == CAST_RECOVERING ? "SPELL WINDOW RECOVERING" :
               status == CAST_UNPREPARED ? "NO READY COPIES" : "SPELL UNAVAILABLE");
        return;
    }
    a->scroll_slot=0;
    begin_targeting(a,window,spell);
}

static void begin_targeting(App *a, SDL_Window *window, unsigned spell) {
    a->wand_slot=0;
    a->pending_spell = spell+1;
    if (spell==SPELL_NEGATIVE_PLANE && a->game.sound_bases_available)
        audio_event(&a->audio,"ward picker",a->game.spell_sound_base+59,255,0,1);
    if (spell == SPELL_IMPROVED_IDENTIFY || campaign_self_spell(spell)) cast_on_member(a, window, a->spell_member);
    else if (campaign_aimed_spell(spell)) {
        close_spellbook(a, window);
        char name[45], message[96];
        spell_name(a,spell,name,sizeof name);
        snprintf(message,sizeof message,"%s: AIM AND CLICK. ESC CANCELS",name);
        say(a,message);
    }
}

static void turn_visible_undead(App *a,SDL_Window *window,TurnAttempt *turn) {
    NpcArea *area=active_npcs(a);
    unsigned turned=0,destroyed=0,resisted=0;
    a->banished_count=0;
    for (unsigned i=0;area && i<area->count;++i) {
        const GdPlacement *p=a->map.placements+i;
        const uint8_t *def=campaign_npc(&a->game,p->type_id);
        if (!live_npc_target(a,i) || p->hidden || !def || !(def[0x3a]&32)) continue;
        NpcActor *actor=area->actors+i;
        double x=actor->x_fixed/65536.,y=actor->y_fixed/65536.;
        if (fabs(x-a->x)>=10 || fabs(y-a->y)>=10 || !line_to_entity(a,x,y,15,true)) continue;
        TurnResult outcome=campaign_turn_target(&a->campaign,&a->game,turn,p->type_id);
        if (outcome!=TURN_RESISTED) light_pulse(a,SPELL_TURN,x,y,.54f);
        if (outcome==TURN_DESTROY) {
            if (a->banished_count<sizeof(a->banished)/sizeof(*a->banished))
                a->banished[a->banished_count++]=i;
            int hp=actor->hp;
            CombatEvent *e=record_event(a,LOG_MAGIC,"Turning strikes the undead");
            if (e) { e->target_id=p->type_id+1; e->area=a->level; }
            wound_npc(a,window,i,hp,false,e);
            log_impact(e,hp,actor->hp,hp);
            ++destroyed;
            if (a->dialogue.stage!=DIALOGUE_CLOSED) return;
        } else if (outcome==TURN_FLEE) {
            record_event(a,LOG_MAGIC,"An undead foe flees.");
            actor->turned=true;
            actor->awake=true;
            if (!actor->held) { actor->phase=NPC_IDLE; actor->wait=0; }
            ++turned;
        } else { ++resisted; record_event(a,LOG_MAGIC,"An undead foe resists turning."); }
    }
    char message[96];
    if (!turned && !destroyed && !resisted) say(a,"NO UNDEAD IN SIGHT");
    else {
        snprintf(message,sizeof message,"%u FLED  %u DESTROYED  %u RESISTED",turned,destroyed,resisted);
        say(a,message);
    }
}

/* C+aed8 visits [x-1,x] by [y-1,y] in row order. The 4d20
   budget counts victims, independent of their hit dice. */
static void cast_death(App *a,SDL_Window *window,int budget) {
    bool opening=opening_encounter(a);
    NpcArea *area=active_npcs(a);
    unsigned first=opening ? a->campaign.assassin : 0;
    unsigned end=opening ? first+1 : area ? area->count : 0;
    unsigned fallen=0;
    for (int y=(int)a->y-1;y<=(int)a->y;++y)
    for (int x=(int)a->x-1;x<=(int)a->x;++x)
    for (unsigned i=first;i<end && budget>0;++i) {
        if (opening ? a->campaign.assassin_hp<=0 : !live_npc_target(a,i)) continue;
        const GdPlacement *p=a->map.placements+i;
        unsigned type=p->type_id;
        if ((int)(p->x_fixed>>16)!=x || (int)(p->y_fixed>>16)!=y
            || type==8 || (type>=34 && type!=80)) continue;
        const uint8_t *npc=campaign_npc(&a->game,type);
        if (!npc || (npc[0x31]&128)) continue;
        --budget;
        if (opening) { damage_opening(a,a->campaign.assassin_hp+1); return; }
        damage_npc(a,window,i,area->actors[i].hp+1);
        if (a->dialogue.stage!=DIALOGUE_CLOSED) return;
        if (!area->actors[i].hp) ++fallen;
    }
    char message[64];
    snprintf(message,sizeof message,"DEATH SPELL DEFEATS %u",fallen);
    say(a,fallen ? message : "DEATH SPELL FINDS NO VULNERABLE FOE");
}

static CampaignCast cast_pending(App *a, int target, SpellResult *result) {
    unsigned spell=a->pending_spell-1;
    if (campaign_spell_item(spell)>=0) {
        Campaign draft=a->campaign;
        PartyTransfer overflow;
        CampaignCast state=campaign_cast_draft(&draft,&a->game,a->spell_member,a->scroll_slot,
                                spell,target,a->party_identify,result,&overflow);
        if (state!=CAST_OK) return state;
        if (overflow.count && !place_items_atomically(a,overflow.items,overflow.identified,overflow.count,false)) {
            *result=(SpellResult){0};
            return CAST_INVALID_TARGET;
        }
        a->campaign=draft;
        return CAST_OK;
    }
    CampaignCast status=campaign_cast_pending(&a->campaign,&a->game,a->spell_member,a->scroll_slot,
                                 spell,target,a->party_identify,result);
    if (status==CAST_OK && spell==SPELL_NEGATIVE_PLANE && a->improved_plane)
        a->campaign.party[target].plane_until=a->campaign.combat_tick+PLANE_TICKS;
    return status;
}

static void cast_on_member(App *a, SDL_Window *window, unsigned member) {
    unsigned spell = a->pending_spell-1;
    SpellResult result;
    const char *door_feedback=NULL;
    bool door_spell=spell==SPELL_KNOCK || spell==SPELL_WIZARD_LOCK;
    /* Check the same preconditions before touching a world record.
       A failed door attempt leaves both the charge and the clock alone. */
    if (door_spell && (member!=a->spell_member ||
        (a->scroll_slot ? campaign_scroll_status(&a->game,&a->campaign,member,a->scroll_slot,spell)
                        : campaign_pending_status(&a->game,&a->campaign,member,spell))!=CAST_OK || !cast_door_spell(a,spell,&door_feedback))) {
        a->pending_spell=0;
        return;
    }
    int hp[PARTY_CAPACITY];
    unsigned conditions[PARTY_CAPACITY];
    for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
        hp[i]=a->campaign.party[i].hp;
        conditions[i]=a->campaign.party[i].conditions;
    }
    if (cast_pending(a,(int)member,&result) != CAST_OK) {
        say(a,spell==SPELL_MAGICAL_STONE ? "EQUIP A STONE OR SLING BULLET FIRST" :
            campaign_spell_item(spell)>=0 ? "CHECK ACTIVE MAGIC, HANDS AND GROUND SPACE" :
            spell==SPELL_DRAW_STR || spell==SPELL_DRAW_DEX ? "ABILITY ALREADY BOOSTED OR AT LIMIT" :
            "SPELL CANNOT AFFECT THAT TARGET");
        if (campaign_self_spell(spell)) a->pending_spell=0;
        return;
    }
    if (a->profile==PROFILE_ENHANCED)
        a->spell_fx=(SpellFx){spell,member,0,.8,false};
    if (logging_combat(a)) {
        char title[45];
        if (spell==SPELL_LAY_HANDS) strcpy(title,"Lay on Hands");
        else if (spell==SPELL_TURN) strcpy(title,"Turn Undead");
        else spell_name(a,spell,title,sizeof title);
        record_event(a,LOG_MAGIC,"%.16s casts %.34s on %.16s.",a->campaign.party[a->spell_member].name,
            title,a->campaign.party[member].name);
        for (unsigned i=0;i<campaign_size(&a->campaign);++i) log_changes(a,i,hp[i],conditions[i],title);
    }
    if (spell!=SPELL_NEGATIVE_PLANE) light_pulse(a,spell,a->x,a->y,1);
    /* Party picker at C+a443, or the direct caster effect at C+be28. */
    if (a->game.sound_bases_available) {
        unsigned offset = spell==SPELL_BLESS ? 5 : spell==SPELL_HIDE_UNDEAD ? 48 :
                          spell==SPELL_AID ? 2 : spell==SPELL_PRAYER || spell==SPELL_TURN ? 62 :
                          spell==SPELL_FORTIFY ? 34 : spell==SPELL_DISPEL ? 22 : spell==SPELL_PRIEST_DISPEL ? 23 :
                          spell==SPELL_SHIELD ? 66 : spell==SPELL_STONESKIN ? 69 : spell==SPELL_DRAGON_SCALES ? 24 :
                          spell == SPELL_CURE_DISEASE ? 15 : spell == SPELL_NEUTRALIZE_POISON ? 60 :
                          spell == SPELL_SLOW_POISON ? 68 : spell == SPELL_REMOVE_PARALYSIS ? 65 :
                          spell == SPELL_RAISE_DEAD ? 63 : spell == SPELL_NEGATIVE_PLANE ? 59 :
                          spell == SPELL_ARMOR ? 3 : spell == SPELL_BLUR ? 6 : spell == SPELL_HASTE ? 37 :
                          spell == SPELL_IMPROVED_IDENTIFY ? 45 : spell == SPELL_HEAL ? 38 :
                          spell == SPELL_CURE_SERIOUS ? 17 : spell == SPELL_CURE_CRITICAL ? 14 : 16;
        switch (spell) {
        case SPELL_DETECT_UNDEAD: offset=20; break;
        case SPELL_LIGHT: offset=52; break;
        case SPELL_PRIEST_LIGHT: offset=53; break;
        case SPELL_KNOCK: offset=50; break;
        case SPELL_WIZARD_LOCK: offset=73; break;
        case SPELL_INVISIBILITY: offset=48; break;
        case SPELL_SCRYING: offset=21; break;
        case SPELL_EYE: offset=72; break;
        case SPELL_TRUE_SEEING: offset=70; break;
        case SPELL_DETECT_MAGIC: offset=19; break;
        case SPELL_CHILL: offset=10; break;
        case SPELL_VAMPIRIC: offset=71; break;
        case SPELL_CLAWS: offset=11; break;
        case SPELL_LICH: offset=51; break;
        case SPELL_CAUSE_LIGHT: offset=0; break;
        case SPELL_CAUSE_CRITICAL: case SPELL_CAUSE_SERIOUS: offset=8; break;
        case SPELL_HARM: offset=35; break;
        case SPELL_FLAME_BLADE: offset=31; break;
        case SPELL_MAGICAL_STONE: offset=56; break;
        case SPELL_DEATH: offset=18; break;
        case SPELL_DRAW_STR: offset=26; break;
        case SPELL_DRAW_DEX: offset=25; break;
        }
        /* +c470 requests 59 before the picker, +a443 requests 66 on selection. */
        if (spell==SPELL_NEGATIVE_PLANE) offset=66;
        if (offset) audio_event(&a->audio, "party spell", a->game.spell_sound_base+offset, 255, 0, 1);
    }
    a->pending_spell = 0;
    close_spellbook(a, window);
    const CampaignMember *target = &a->campaign.party[member];
    char name[42], message[96];
    spell_name(a, spell, name, sizeof(name));
    if (spell==SPELL_TURN) { turn_visible_undead(a,window,&result.turn); return; }
    switch (spell) {
    case SPELL_KNOCK: case SPELL_WIZARD_LOCK: say(a,door_feedback); return;
    case SPELL_DETECT_UNDEAD: say(a,"UNDEAD GLOW IN GHOSTLY GREEN"); return;
    case SPELL_DETECT_MAGIC: say(a,"MAGIC GLOWS BLUE. CHECK YOUR INVENTORY"); return;
    case SPELL_INVISIBILITY: say(a,"PARTY INVISIBLE UNTIL YOU ATTACK"); return;
    case SPELL_LIGHT: case SPELL_PRIEST_LIGHT: say(a,"LIGHT SURROUNDS THE PARTY"); return;
    case SPELL_TRUE_SEEING: say(a,"TRUE SEEING REVEALS ILLUSIONS"); return;
    case SPELL_SCRYING:
        if (!offer_party_notice(a,0x31d,0)) say(a,"YOU SENSE A WATCHER");
        return;
    case SPELL_EYE:
        classic_stop_travel(a);
        a->eye=(WizardEye){.active=true,.x=a->x,.y=a->y};
        say(a,"WIZARD EYE. PRESS ESC TO RETURN");
        return;
    }
    if (spell==SPELL_DEATH) { cast_death(a,window,result.amount); return; }
    if (campaign_spell_item(spell)>=0) {
        a->inventory_member=member;
        snprintf(message,sizeof message,"%s READY IN %s",name,result.amount==3 ? "BOTH HANDS" :
                 result.amount==1 ? "RIGHT HAND (Z)" : "LEFT HAND (X)");
    } else if (spell==SPELL_DRAW_STR || spell==SPELL_DRAW_DEX)
        snprintf(message,sizeof message,"%s +%d",name,result.amount);
    else if (spell==SPELL_PRAYER) snprintf(message,sizeof message,"PRAYER BLESSES THE PARTY");
    else if (spell==SPELL_DISPEL || spell==SPELL_PRIEST_DISPEL) snprintf(message,sizeof message,"PARTY MAGIC DISPELLED");
    else if (spell==SPELL_AID) snprintf(message,sizeof message,"%s: +%d TEMPORARY HP",target->name,result.amount);
    else if (spell==SPELL_FORTIFY) snprintf(message,sizeof message,"NEXT CURE FORTIFIED");
    else if (spell==SPELL_HIDE_UNDEAD) snprintf(message,sizeof message,"%s HIDDEN FROM LESSER UNDEAD",target->name);
    else if (spell==SPELL_BLESS) snprintf(message,sizeof message,"%s BLESSED",target->name);
    else if (spell == SPELL_HASTE) snprintf(message,sizeof message,"HASTE: %s ATTACKS FASTER",target->name);
    else if (spell==SPELL_STONESKIN) snprintf(message,sizeof message,"%s: STONESKIN X%d",target->name,result.amount);
    else if (spell == SPELL_ARMOR || spell == SPELL_BLUR || spell==SPELL_SHIELD || spell==SPELL_DRAGON_SCALES)
        snprintf(message, sizeof(message), "%s: %s PROTECTED", name, target->name);
    else if (spell==SPELL_NEGATIVE_PLANE && a->profile==PROFILE_ENHANCED)
        snprintf(message,sizeof message,"%s / DRAIN WARD %s",target->name,target->plane_until ? "6 MINUTES" : "ONE HIT");
    else if (spell == SPELL_IMPROVED_IDENTIFY)
        snprintf(message, sizeof(message), "%s: %d NEW", name, result.amount);
    else if (spell == SPELL_SLOW_POISON || spell == SPELL_CURE_DISEASE || spell == SPELL_REMOVE_PARALYSIS
             || spell == SPELL_NEUTRALIZE_POISON || spell == SPELL_NEGATIVE_PLANE)
        snprintf(message,sizeof(message),"%s: %s",name,target->name);
    else snprintf(message, sizeof(message), "%s: %s +%d HP", name, target->name, result.amount);
    say(a, message);
}

static void spell_attack_sound(App *a,unsigned spell) {
    if (!a->game.sound_bases_available) return;
    if (campaign_control_spell(spell)) {
        unsigned cue=spell==SPELL_SLOW ? 67 : spell==SPELL_HOLD_UNDEAD ? 42 :
            spell==SPELL_HOLD_PERSON ? 39 : spell==SPELL_PRIEST_HOLD ? 40 : 41;
        audio_event(&a->audio,"control spell",a->game.spell_sound_base+cue,255,0,1);
        return;
    }
    if (spell==SPELL_SCORCHER || spell==SPELL_BURNING_HANDS) {
        world_sound(a,25,0,1); /* C+b34c, fire field. */
        return;
    }
    int kind=campaign_missile_kind(spell);
    unsigned offset=kind>=0 ? a->game.original.missile_launch[kind] :
        spell==SPELL_ICE_STORM ? 44 : spell==SPELL_FLAME_STRIKE ? 32 : 61;
    unsigned id=a->game.spell_sound_base+offset;
    audio_event(&a->audio,"missile launch",id,255,0,1);
    AudioRequest *launch = &a->audio.requests[0];
    /* C+9368 pairs only these four projectile sounds with an impact. */
    if ((kind==0 || kind==1 || kind==4 || kind==6 || spell==SPELL_FLAME_STRIKE)
        && launch->pending && launch->id == id && launch->priority == 1)
        launch->follow = id+2; /* The queue stores sample IDs plus one. */
}

/* C+b02c advances a ray in 0xa000 steps. The first point outside the
   party is skipped, followed by steps 0..limit. Native aim uses the
   selected enemy as the centre direction. Never strike through a wall. */
static double field_range(unsigned spell) {
    if (spell==SPELL_BURNING_HANDS) return 9*.625;
    if (spell==SPELL_SCORCHER || spell==SPELL_FREEZING_SPHERE) return 22*.625;
    return 0;
}

static bool in_spell_field(double dx,double dy,double x,double y,bool fan) {
    double depth=x*dx+y*dy, side=fabs(y*dx-x*dy);
    if (depth<=0) return false;
    return fan ? side<=sqrt(3.)*depth : side<=.5*(fabs(dx)+fabs(dy));
}

static unsigned field_hits(App *a,SDL_Window *window,unsigned primary,const GdPlacement *p,unsigned spell,int damage) {
    NpcArea *area=active_npcs(a);
    if (!area || !damage) return 0;
    double dx=p->x_fixed/65536.-a->x, dy=p->y_fixed/65536.-a->y;
    double length=hypot(dx,dy);
    bool storm=spell==SPELL_ICE_STORM;
    if (!storm) {
        if (length<.025) return 0;
        dx/=length; dy/=length;
    }
    unsigned hits=0, mask=storm || spell==SPELL_FREEZING_SPHERE ? 9 : 0x21;
    for (unsigned i=0;i<area->count;++i) {
        if (i==primary || !live_npc_target(a,i)) continue;
        const GdPlacement *other=&a->map.placements[i];
        const uint8_t *npc=campaign_npc(&a->game,other->type_id);
        if (!npc) continue;
        double x=other->x_fixed/65536., y=other->y_fixed/65536.;
        if (storm) {
            /* C+babb sweeps -180..180 around the victim, not the caster. */
            double ox=p->x_fixed/65536.,oy=p->y_fixed/65536.,r=hypot(x-ox,y-oy);
            RayHit hit;
            if (r>9*.625 || (r>.001 && cast_ray_from(a,ox,oy,(x-ox)/r,(y-oy)/r,r,false,0,false,&hit)
                            && hit.distance<r)) continue;
        } else if (!in_spell_field(dx,dy,x-a->x,y-a->y,spell==SPELL_BURNING_HANDS)
            || !line_to_entity(a,x,y,field_range(spell),false)) continue;
        if (npc[0x32]&mask) {
            if (logging_combat(a)) {
                CombatEvent *blocked=record_event(a,LOG_MAGIC,"#%u / %.20s%s",a->spell_member+1,
                    foe_name(a,other->type_id),immunity_reason(npc,spell));
                explain(blocked,0,"Area roll %d. No damage applied.",damage);
            }
            continue;
        }
        if (storm && a->storm_count<sizeof(a->storm_hits)/sizeof(*a->storm_hits))
            a->storm_hits[a->storm_count++]=i;
        NpcActor *hit_actor=active_npcs(a)->actors+i;
        int hp=hit_actor->hp;
        CombatEvent *e=record_event(a,LOG_MAGIC,"#%u / Area spell hits %.20s",
            a->spell_member+1,foe_name(a,other->type_id));
        if (e) { e->target_id=other->type_id+1; e->area=a->level; }
        if (wound_npc(a,window,i,damage,false,e)) hunt_hit(a,i,a->x,a->y);
        log_impact(e,hp,hit_actor->hp,damage);
        ++hits;
        if (a->dialogue.stage!=DIALOGUE_CLOSED) break;
    }
    return hits;
}

#include "spell_flight.h"
#include "wand.h"

static void cast_at_target(App *a, SDL_Window *window, SceneHit aim) {
    unsigned spell=a->pending_spell-1;
    if (!campaign_aimed_spell(spell)) return;
    char spell_label[45], message[96];
    spell_name(a,spell,spell_label,sizeof spell_label);
    bool assassin = aim.kind == SCENE_HIT_ORIGINAL && opening_encounter(a)
        && aim.index == a->campaign.assassin && a->campaign.assassin_hp > 0;
    if (aim.kind != SCENE_HIT_ORIGINAL || (!assassin && !live_npc_target(a, aim.index))) {
        say(a, "AIM AT A VISIBLE ENEMY");
        return;
    }
    const GdPlacement *victim=&a->map.placements[aim.index];
    unsigned type=victim->type_id;
    if (a->wand_slot) {
        release_wand(a,aim.index,assassin);
        return;
    }
    double range=field_range(spell);
    if (range && !line_to_entity(a,victim->x_fixed/65536.,victim->y_fixed/65536.,range,false)) {
        say(a,"TARGET OUT OF SPELL RANGE");
        return;
    }
    if (campaign_missile_kind(spell)>=0) {
        Campaign *party=&a->campaign;
        unsigned member=a->spell_member,slot=a->scroll_slot;
        CampaignCast ready=slot ? campaign_scroll_status(&a->game,party,member,slot,spell)
                                : campaign_pending_status(&a->game,party,member,spell);
        if (ready!=CAST_OK || !can_launch_spell(a,victim)) {
            say(a,"CANNOT CAST AT THIS TARGET");
            return;
        }
        CampaignMember *pc=party->party+member;
        if (slot) campaign_set_item(pc,slot,-1,false);
        else pc->spellbook[spell/SPELLS_PER_BOOK][spell%SPELLS_PER_BOOK]-=0x10;
        campaign_reveal(party);
        pc->divine.hidden_until=0;
        pc->verse_until=0;
        party->spell_ready=party->combat_tick+64;
        combat_score(a,party->spell_ready);
        a->pending_spell=a->scroll_slot=a->storm_count=0;
        launch_spell(a,victim,spell,false);
        return;
    }
    SpellResult result;
    CampaignCast status = cast_pending(a,(int)type,&result);
    if (status != CAST_OK) {
        say(a, "CANNOT CAST AT THIS TARGET");
        return;
    }
    combat_score(a,a->campaign.spell_ready);
    a->pending_spell = 0;
    a->storm_count=0;
    if (a->profile==PROFILE_ENHANCED)
        a->spell_fx=(SpellFx){spell,aim.index,0,spell==SPELL_ICE_STORM ? .9 : .52,result.immune};
    if (!result.immune && radiance(spell).colour) {
        double x=victim->x_fixed/65536.,y=victim->y_fixed/65536.;
        if (radiance(spell).directional) {
            double d=hypot(x-a->x,y-a->y);
            if (d>1.25) { x=a->x+1.25*(x-a->x)/d; y=a->y+1.25*(y-a->y)/d; }
        }
        light_pulse(a,spell,x,y,1);
    }
    CombatEvent *cast=record_event(a,LOG_MAGIC,"%.16s casts %.28s at %.20s%s",
        a->campaign.party[a->spell_member].name,spell_label,foe_name(a,type),
        result.immune ? immunity_reason(campaign_npc(&a->game,type),spell) : !campaign_control_spell(spell) ? "" :
        spell==SPELL_SLOW ? " (slowed)" : " (held)");
    if (cast) { cast->target_id=type+1; cast->area=a->level; }
    if (result.hold_updates) explain(cast,0,"Hold duration %u updates",result.hold_updates);
    if (result.multiplier) {
        log_dice(cast,"",result.dice,result.sides,result.per_die,result.bonus,result.rolled,result.multiplier);
        char faces[40];
        explain(cast,1,"Dice %s",damage_faces(faces,&result.rolls,result.dice));
    }
    if (result.immune) explain(cast,2,"Immunity prevented the effect.");
    if (campaign_control_spell(spell)) {
        NpcActor *enemy=assassin ? &a->opening_pose : active_npcs(a)->actors+aim.index;
        if (result.immune) say_npc(a,type,"IS IMMUNE");
        else if (spell==SPELL_SLOW) {
            enemy->slowed=true;
            say_npc(a,type,"IS SLOWED");
        } else {
            enemy->held=true;
            enemy->wait=result.hold_updates;
            say_npc(a,type,"IS HELD");
        }
        spell_attack_sound(a,spell);
        return;
    }
    if (result.immune) snprintf(message,sizeof message,"%s: TARGET IS IMMUNE",spell_label);
    else snprintf(message,sizeof message,"%s HITS FOR %d",spell_label,result.amount);
    GdPlacement impact=a->map.placements[aim.index];
    bool defeated = false;
    NpcActor *victim_actor=assassin ? NULL : active_npcs(a)->actors+aim.index;
    int hp=assassin ? a->campaign.assassin_hp : victim_actor->hp;
    if (result.amount && assassin) damage_opening(a,result.amount);
    else if (result.amount) {
        defeated = !wound_npc(a,window,aim.index,result.amount,false,cast);
        if (!defeated) hunt_hit(a,aim.index,a->x,a->y);
    }
    log_impact(cast,hp,assassin ? a->campaign.assassin_hp : victim_actor->hp,result.amount);
    spell_attack_sound(a,spell);
    if (a->dialogue.stage!=DIALOGUE_CLOSED || (assassin && a->campaign.assassin_hp<=0)) return;
    if (!assassin && result.area_roll) {
        unsigned extra=field_hits(a,window,aim.index,&impact,spell,result.area_roll);
        if (a->dialogue.stage!=DIALOGUE_CLOSED) return;
        if (extra) {
            snprintf(message,sizeof message,"%s: %u HIT FOR %d EACH",spell_label,extra+!result.immune,result.area_roll);
            say(a,message);
            return;
        }
    }
    if (defeated) {
        if (a->dialogue.stage != DIALOGUE_CLOSED || live_npc_target(a, aim.index)) return;
        const char *name = foe_name(a,type);
        snprintf(message, sizeof(message), "%.32s %d DAMAGE. %.20s DEFEATED", spell_label,result.amount,
                 name);
    }
    say(a,message);
}

static void cast_at_crosshair(App *a, SDL_Window *window) {
    cast_at_target(a, window, crosshair_at_reach(a, hypot(a->map.width, a->map.height), false).sprite);
}

static bool near_rest_threat(const App *a, const GdPlacement *actor) {
    int x = (int)(actor->x_fixed >> 16), y = (int)(actor->y_fixed >> 16);
    /* CODE.2 +410c uses discovery for the near square, current visibility
       otherwise. Our map remembers explored cells across area changes. */
    return (abs(x-(int)a->x) < 15 && abs(y-(int)a->y) < 15 && chart_seen(a,x,y))
        || line_to_entity(a, actor->x_fixed/65536.0, actor->y_fixed/65536.0,
                          hypot(a->map.width, a->map.height), false);
}

static const char *rest_obstacle(const App *a) {
    if (a->shot.type || a->bolt_count || area_trap_active(&a->trap)) return "WAIT FOR DANGER TO PASS";
    /* C+0x410c tests the high word of x. C+0x4129 exempts this Barovia
       rectangle before the original sector and NPC checks. */
    if (a->level == 29 && a->x >= 66) return "REST IS FORBIDDEN HERE";
    if (a->level == 11 && a->x >= 4 && a->x < 8 && a->y >= 7 && a->y < 12) return NULL;
    if (opening_encounter(a) && a->campaign.assassin_hp > 0
        && near_rest_threat(a, &a->map.placements[a->campaign.assassin])) return "DANGER NEARBY. FIND A SAFER PLACE";
    const NpcArea *area = active_npcs(a);
    if (area) for (unsigned i = 0; i < area->count; ++i)
        if (live_npc_target(a, i) && near_rest_threat(a, &a->map.placements[i])) return "DANGER NEARBY. FIND A SAFER PLACE";
    return NULL;
}

static inline bool rest_blocked(const App *a) {
    return rest_obstacle(a)!=NULL;
}

static bool deny_rest(App *a, bool healing) {
    const char *reason=NULL;
    if (a->profile==PROFILE_CLASSIC) {
        if (!campaign_party_alive(&a->campaign) || rest_blocked(a)) reason="CANNOT REST HERE";
    } else reason=campaign_party_alive(&a->campaign) ? rest_obstacle(a) : "NO ONE CAN MAKE CAMP";
    if (reason) {
        say(a,reason);
        return true;
    }
    if (!healing) return false;
    if (!campaign_recovery_days(&a->campaign)) { say(a,"NO INJURIES TO HEAL"); return true; }
    return false;
}

/* CODE.2+4a52 rolls once per ten minutes outdoors. +4228 searches
   three original type IDs and relocates one distant, existing actor.
   Do not create a replacement, revive a kill or move a scripted NPC. */
static bool camp_encounter(App *a) {
    NpcArea *area=active_npcs(a);
    if (!area || a->map.sky_type==255) return false;
    /* +4a60 precedes +4228 even on outdoor maps without candidates. */
    if (campaign_roll(&a->campaign,1,100,0,0)<=96) return false;
    for (unsigned k=0;k<3;++k) for (unsigned i=0;i<area->count;++i) {
        int type=a->map.rest_types[k];
        NpcActor *p=area->actors+i;
        if (type<0 || type==NPC_LIVING_WALL || (unsigned)type!=a->map.placements[i].type_id || !live_npc_target(a,i)
            || abs((int)(p->x_fixed>>16)-(int)a->x)<=10
            || abs((int)(p->y_fixed>>16)-(int)a->y)<=10) continue;
        const int dx[]={0,0,-1,1}, dy[]={1,-1,0,0};
        for (unsigned j=0;j<4;++j) {
            double x=a->x+dx[j],y=a->y+dy[j];
            if (!map_walkable(&a->map,a->door_open,x,y,false) || npc_occupies(a,x,y,i,false)) continue;
            p->x_fixed=(uint32_t)(x*65536);
            p->y_fixed=(uint32_t)(y*65536);
            p->awake=true;
            npc_project_to_map(area,&a->map,a->level,a->x,a->y);
            return true;
        }
    }
    return false;
}

static bool rest_condition(const Campaign *c, unsigned mask) {
    for (unsigned i=0;i<campaign_size(c);++i)
        if (c->party[i].hp>0 && (c->party[i].conditions&mask)) return true;
    return false;
}

static bool unsafe_recovery(const Campaign *c) {
    return rest_condition(c,POISONED|DISEASED);
}

static void explain_disease(App *a) {
    if (a->profile==PROFILE_ENHANCED) for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
        const CampaignMember *pc=&a->campaign.party[i];
        if (pc->hp>0 && (pc->conditions&DISEASED)) {
            char msg[72];
            snprintf(msg,sizeof msg,"TREAT %.16s FOR DISEASE BEFORE HEALING",pc->name);
            say(a,msg);
            return;
        }
    }
    say(a,"TREAT POISON OR DISEASE FIRST");
}

static void begin_camp(App *a) {
    if (deny_rest(a,true)) return;
    if (unsafe_recovery(&a->campaign) && !rest_condition(&a->campaign,POISONED)) { explain_disease(a); return; }
    campaign_camp_begin(&a->campaign,&a->camp);
    a->message_time=0;
}

static void wait_until(App *a, unsigned hour) {
    if (a->profile!=PROFILE_ENHANCED || a->game.game_id!=GD_STRAHD || deny_rest(a,false)) return;
    if (unsafe_recovery(&a->campaign) && !rest_condition(&a->campaign,POISONED)) {
        explain_disease(a);
        return;
    }
    unsigned minutes=60*((hour+24-a->campaign.hour)%24);
    unsigned elapsed=(unsigned)(60*a->campaign.hour_elapsed/CAMPAIGN_SECONDS_PER_HOUR);
    if (!minutes && !elapsed) { say(a,"IT IS ALREADY THAT HOUR"); return; }
    a->wake_hour=hour;
    a->camp=(CampRest){.active=true,.limit=(minutes ? minutes : CAMPAIGN_DAY_MINUTES)-elapsed};
    a->message_time=0;
}

static void step_camp(App *a, SDL_Window *window, bool stop) {
    CampRest *r=&a->camp;
    if (!r->active || (r->poison_prompt && !stop)) return;
    midnight_cancel(a);
    /* Only complete ten-minute pulses roll for encounters or cause harm. */
    bool partial=!stop && a->wake_hour && r->limit-r->elapsed<10;
    if (partial) r->elapsed=r->limit;
    bool interrupted=!stop && !partial && camp_encounter(a);
    if (interrupted) r->elapsed+=10;
    if (!stop && !interrupted && !partial) {
        /* C+4a7d..4b7d. Ten-minute rest pulses ignore Slow Poison.
           Pause on the first loss before allowing more time to pass. */
        bool poisoned=rest_condition(&a->campaign,POISONED);
        bool died=false;
        for (unsigned i=0;i<campaign_size(&a->campaign);++i) {
            CampaignMember *pc=&a->campaign.party[i];
            if (pc->hp<=0) continue;
            int hp=pc->hp;
            if (pc->conditions & POISONED) {
                portrait_impact(a,i,1);
                campaign_hurt_member(pc,1);
            }
            log_changes(a,i,hp,pc->conditions,"poison");
            if (terminal_hit(a)) return;
            hp=pc->hp;
            if (pc->conditions & DISEASED) {
                portrait_impact(a,i,3);
                campaign_hurt_member(pc,3);
            }
            log_changes(a,i,hp,pc->conditions,"disease");
            if (terminal_hit(a)) return;
            if (!pc->hp) died=true;
        }
        if (died) {
            r->elapsed+=10;
            stop=true;
        } else {
            if (r->limit) {
                r->elapsed+=10;
                r->active=r->elapsed<r->limit;
            } else campaign_camp_step(&a->campaign,r);
            r->poison_prompt=poisoned && !r->poison_ack && r->active;
            if (r->active) return;
        }
    }
    r->active=r->poison_prompt=false;
    unsigned wake=a->wake_hour;
    a->wake_hour=0;
    if (!wake || r->elapsed) observed_clock(a,0,r->elapsed,true,!r->limit);
    if (wake && !stop && !interrupted) a->campaign.hour_elapsed=0;
    if (interrupted) {
        close_spellbook(a,window);
        say(a,"REST INTERRUPTED BY AN ENEMY");
    } else {
        char line[64];
        if (wake)
            snprintf(line,sizeof line,"%s %02u:%02u",stop ? "STOPPED AT" : "RESTED UNTIL",
                     a->campaign.hour,(unsigned)a->campaign.hour_elapsed);
        else snprintf(line,sizeof line,"%s %u MIN. %u CURES",stop ? "STOPPED AT" : "RESTED",r->elapsed,r->casts);
        say(a,line);
    }
}

static void rest_party(App *a, SDL_Window *window, bool recover) {
    if (deny_rest(a,recover)) return;
    unsigned minutes = campaign_spell_rest_minutes(&a->campaign);
    if (recover) {
        unsigned days = campaign_recovery_days(&a->campaign);
        if (unsafe_recovery(&a->campaign) && !rest_condition(&a->campaign,POISONED)) { explain_disease(a); return; }
        if (days > UINT_MAX/CAMPAIGN_DAY_MINUTES) { say(a, "REST TOO LONG"); return; }
        if (minutes < days*CAMPAIGN_DAY_MINUTES) minutes = days*CAMPAIGN_DAY_MINUTES;
    }
    if (minutes && rest_condition(&a->campaign,POISONED)) {
        a->camp=(CampRest){.active=true,.limit=minutes};
        a->message_time=0;
        return;
    }
    bool paralyzed = false;
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i)
        if (a->campaign.party[i].conditions & PARALYZED) paralyzed = true;
    for (unsigned elapsed=10;elapsed<=minutes;elapsed+=10) {
        if (camp_encounter(a)) {
            observed_clock(a,0,elapsed,true,false);
            close_spellbook(a,window);
            say(a,"REST INTERRUPTED BY AN ENEMY");
            return;
        }
    }
    unsigned copies = observed_clock(a,0,minutes,true,false);
    druid_full_rest(&a->campaign,minutes);
    if (!minutes) {
        say(a, paralyzed ? "PARALYSIS CLEARED" : "NO SPELLS TO PREPARE");
        return;
    }
    char message[96];
    if (recover)
        snprintf(message, sizeof(message), "RESTED %u HOURS. %u SPELL%s PREPARED",
                 minutes/60, copies, copies == 1 ? "" : "S");
    else
        snprintf(message, sizeof(message), "RESTED %u MIN. %u SPELL%s PREPARED",
                 minutes, copies, copies == 1 ? "" : "S");
    say(a, message);
}

static void spellbook_member(App *a, unsigned member) {
    if (member >= campaign_size(&a->campaign)) return;
    if (a->spell_member != member || both_books(a)) {
        a->prayer_page = member == a->spell_member && !a->prayer_page;
        a->spell_member = member;
        a->spell_tier = a->book_hover = 0;
    }
}

static void spellbook_tier(App *a, int step) {
    a->spell_tier = (unsigned)(((int)a->spell_tier+SPELL_TIERS+step)%SPELL_TIERS);
}

static void click_spellbook(App *a, SDL_Window *window, float screen_x, float screen_y) {
    if (screen_x < 0 || screen_y < 0 || screen_x >= SCREEN_W || screen_y >= SCREEN_H) return;
    if (a->camp.active) { step_camp(a,window,true); return; }
    int x = (int)(screen_x/HUD_SCALE), y = (int)(screen_y/HUD_SCALE);
    if (a->planning) { classic_plan(a,NULL,x,(int)(2*screen_y/HUD_SCALE)); return; }
    if (a->profile==PROFILE_CLASSIC && !a->pending_spell && y<15 && x>=42 && x<106) {
        a->planning=true;
        return;
    }
    if (a->pending_spell) {
        if (x >= BOOK_LEFT && x < 280 && y >= 70 && y < 70+13*(int)campaign_size(&a->campaign))
            cast_on_member(a, window, (unsigned)((y-70)/13));
        else if (x >= BOOK_LEFT && x < 101 && y >= 151 && y < 160)
            a->pending_spell = 0;
        return;
    }
    if (y>=168 && y<180 && x>=BOOK_LEFT && x<278 && a->message_time<=0) {
        bool timed=a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD;
        if (timed && x>=106 && x<189) wait_until(a,6);
        else if (timed && x>=191) wait_until(a,21);
        else if (x<(timed ? 104 : 150) && campaign_recovery_days(&a->campaign)) begin_camp(a);
    }
    else if (y >= 17 && y < 27 && x >= BOOK_LEFT && x < 278) {
        unsigned tab = (unsigned)((x-BOOK_LEFT)/spell_tab_width(a));
        unsigned count = campaign_size(&a->campaign);
        spellbook_member(a, tab < count ? tab : count-1);
    } else if (y >= 28 && y < 39 && x >= BOOK_LEFT && x < BOOK_LEFT+20)
        spellbook_tier(a, x < BOOK_LEFT+9 ? -1 : 1);
    else if (y >= 151 && y < 160 && x >= BOOK_LEFT && x < 85)
        rest_party(a,window,false);
    else if (y >= 151 && y < 160 && x >= 105 && x < 198 && campaign_recovery_days(&a->campaign))
        rest_party(a,window,true);
    else if (y >= 151 && y < 160 && x >= 218 && x < 279)
        close_spellbook(a, window);
    else if (y >= BOOK_ROW && y < BOOK_ROW+SPELLS_PER_TIER*BOOK_ROW_HEIGHT && x >= BOOK_LEFT && x < 278) {
        unsigned spell = book_spell_at(a, (unsigned)((y-BOOK_ROW)/BOOK_ROW_HEIGHT));
        char requirement[24];
        if (campaign_class_power(spell)) select_spell(a,window,spell);
        else if (book_requirement(a,requirement,sizeof requirement)) say(a,requirement);
        else if (x >= BOOK_PLAN && x < BOOK_PLAN+20) {
            if (!campaign_plan_spell(&a->game, &a->campaign.party[a->spell_member], spell, x < BOOK_PLAN+9 ? -1 : 1))
                say(a, "CANNOT CHANGE PLAN");
        } else if (x < BOOK_PLAN || x >= BOOK_CAST) select_spell(a, window, spell);
    }
}

static void classic_click(App *a, SDL_Window *window, ClassicHit hit, bool right);
static void grid_step(App *a, ClassicHit direction);

static bool enhanced_panel_click(App *a, SDL_Window *window, float x, float y, bool right) {
    /* Free-pointer right click operates a visible wall control. */
    if (right && !a->captured && y<390 && show_hud(a) && improved_controls(a)) {
        Viewport v=world_viewport(a);
        const GdCellEvent *control=control_at(a,(int)x-v.x+.5,(int)y-v.y+.5,false,true);
        if (!control) return false;
        interact_wall_switch(a,control);
        return true;
    }
    if (a->profile!=PROFILE_ENHANCED || x<0 || x>=SCREEN_W || y<390 || y>=SCREEN_H) return false;
    int u=(int)x/HUD_SCALE, v=2*(int)y/HUD_SCALE;
    if (classic_mode_button(u,v) && !right && campaign_party_alive(&a->campaign)) {
        classic_toggle_steps(a);
        return true;
    }
    ClassicHit hit=classic_party_hit(&a->game,u,v,campaign_size(&a->campaign));
    if (hit.action==CLASSIC_MOTION && !right) {
        if (a->classic_travel.discrete) grid_step(a,hit);
        else a->enhanced_pad=hit;
    } else if (hit.action!=CLASSIC_NONE) classic_click(a,window,hit,right);
    else if (!right && y<409 && x>=340 && x<634 && a->hud_shortcuts) {
        if (x<404) open_chart(a,window);
        else if (x>=436 && x<510) open_spellbook(a,window);
        else if (x>=544 && campaign_party_alive(&a->campaign)) classic_toggle_steps(a);
    }
    return true;
}

/* The cursor remains the owner until both the map and save record
   have accepted the drop. Keep Classic's placement rules separate. */
static void place_cursor_drop(App *a,double x,double y) {
    unsigned item=a->campaign.cursor_item-1;
    if (!campaign_item_movable(item)) return;
    if (spawn_campaign_drop(a,item,a->campaign.cursor_identified,x,y)==UINT_MAX) return;
    a->campaign.cursor_item=0;
    a->campaign.cursor_identified=false;
    report_campaign_drop(a,item);
}

/* Follow the same pitched ray as the world renderer to the visible floor.
   Distant clicks choose a direction, never a throw across the room. */
static bool cursor_floor(App *a,SceneCamera c,double sx,double sy,double *x,double *y) {
    if (a->eye.active || !campaign_party_alive(&a->campaign)) return false;
    SceneSlope slope=scene_slope(&c,sy);
    if (slope.rise>=-1e-6 || slope.forward<=0) return false;
    double side=(sx-c.width*.5)/c.focal, t=-c.eye_height/slope.rise;
    double dx=cos(c.yaw),dy=sin(c.yaw);
    double rx=dx*slope.forward+dy*side,ry=dy*slope.forward-dx*side;
    double u=c.x+t*rx,v=c.y+t*ry;
    RayHit wall;
    if (u<0 || v<0 || u>=a->map.width || v>=a->map.height ||
        cast_ray_from(a,c.x,c.y,rx,ry,t,false,0,false,&wall) ||
        scene_pick_at(&a->scene,a->level,&c,&a->game,&a->map,t*slope.forward,sx,sy).kind!=SCENE_HIT_NONE)
        return false;
    double distance=hypot(u-a->x,v-a->y);
    if (distance<.025) return false;
    double range=fmin(distance,1.5);
    dx=(u-a->x)/distance;
    dy=(v-a->y)/distance;
    *x=a->x+dx*range;
    *y=a->y+dy*range;
    return !material(a,(int)*x,(int)*y) && !cast_ray(a,dx,dy,range,true,&wall);
}

static void click_gameplay(App *a, SDL_Window *window, float x, float y) {
    if (a->pending_spell) {
        if (a->profile==PROFILE_ENHANCED && a->wand_slot && !a->captured && show_hud(a)) {
            Viewport v=world_viewport(a);
            if (x<v.x || x>=v.x+v.w || y<v.y || y>=v.y+v.h) return;
            SceneHit hit=point_target(a,world_camera(a),x-v.x+.5,y-v.y+.5,
                                      hypot(a->map.width,a->map.height),false,false).sprite;
            cast_at_target(a,window,hit);
        } else if (!a->captured) capture(a, window, true);
        else cast_at_crosshair(a, window);
        return;
    }
    if (!a->captured && show_hud(a)) {
        if (a->game.druid_mode && druid_party(&a->campaign) && keeper_click(a,x,y)) return;
        if (enhanced_panel_click(a,window,x,y,false)) return;
        int member = hud_party_member_at(x, y);
        if (member >= 0) {
            open_inventory(a, window, (unsigned)member);
            return;
        }
        Viewport view = world_viewport(a);
        if (x < view.x || x >= view.x+view.w || y < view.y || y >= view.y+view.h) return;
        if ((a->level==11 || a->level==10) && a->profile==PROFILE_ENHANCED && !a->campaign.cursor_item) {
            SceneHit hit=point_target(a,world_camera(a),(int)x-view.x+.5,(int)y-view.y+.5,
                                      INTERACT_REACH,false,false).sprite;
            if (hit.kind==SCENE_HIT_ORIGINAL && greet_villager(a,window,hit.index)) return;
        }
        /* A direct pointer click on the waiting priest opens the same
           invitation as a crosshair click. Keep held-item actions separate. */
        if (!a->campaign.cursor_item && a->level==20 && reunion_actor(a,20,44)) {
            SceneHit hit=point_target(a,world_camera(a),(int)x-view.x+.5,(int)y-view.y+.5,
                                      INTERACT_REACH,false,false).sprite;
            if (hit.kind==SCENE_HIT_ORIGINAL && a->map.placements[hit.index].type_id==44
                && start_conversation(a,window,hit.index)) return;
        }
    }
    /* Carry starts with the pointer free. Tab deliberately resumes ordinary
       crosshair interaction, including speaking while a reusable key is held. */
    if (a->profile==PROFILE_ENHANCED && a->campaign.cursor_item && !a->captured && show_hud(a)) {
        Viewport v=world_viewport(a);
        SceneCamera c=world_camera(a);
        double sx=(int)x-v.x+.5,sy=(int)y-v.y+.5,px,py;
        CrosshairTarget hit=point_target(a,c,sx,sy,INTERACT_REACH,true,false);
        if (hit.wall_switch && hit.wall_switch->raw[0]==4) interact_wall_switch(a,hit.wall_switch);
        else if (cursor_floor(a,c,sx,sy,&px,&py)) place_cursor_drop(a,px,py);
        else say(a,carrying_key(a) ? "CLICK THE LOCK OR CLEAR FLOOR" : "CLICK CLEAR FLOOR TO DROP THE ITEM");
        return;
    }
    click_explore(a, window);
}

static bool use_hand_item(App *a, SDL_Window *window, unsigned member, unsigned slot);

/* CODE.2 +216c6 gates direct hand actions. World auto-attack enters
   via +227c4 and does not go through this selection check. */
static bool haunted_hand(App *a, unsigned member) {
    if (!a->campaign.party[member].haunted) return false;
    say(a,"THE HAUNTING PREVENTS THAT ACTION");
    return true;
}

static void classic_attack(App *a, SDL_Window *window, int hand) {
    if (hand>=0 && (unsigned)hand<campaign_size(&a->campaign)*PARTY_HANDS) {
        unsigned member=hand/PARTY_HANDS, slot=HAND_RIGHT+hand%PARTY_HANDS;
        if (haunted_hand(a,member)) return;
        int item=a->campaign.party[member].form ? -1 : a->campaign.party[member].inventory[slot];
        if (item==FOOTMANS_PICK || item==PALADINS_EYEPATCH || campaign_document(item)) {
            if (a->campaign.cursor_item) say(a,"PLACE THE CURSOR ITEM IN A PACK FIRST");
            else use_hand_item(a,window,member,slot);
            return;
        }
        if (campaign_wand(item)) {
            ready_wand(a,window,member,slot);
            return;
        }
    }
    if (opening_encounter(a)) attack_opening(a, hand);
    else attack_live(a, window, hand);
}

static bool classic_holding(const App *a) {
    return a->classic_items.active || a->classic_pointer.item;
}

static void classic_begin_items(App *a) {
    ClassicItems *items = &a->classic_items;
    if (items->active) return;
    items->active = true;
    items->item = -1;
    items->identified = false;
    memcpy(items->party, a->campaign.party, sizeof(items->party));
    if (a->classic_pointer.item) {
        unsigned source = a->classic_pointer.item-1;
        items->item = classic_item_type(a, source);
        items->identified = items->item >= 0 && !opening_pickable(a, source)
            && a->map.placements[source].identified;
    }
}

static bool classic_commit_items(App *a) {
    ClassicItems *items = &a->classic_items;
    int ground=a->classic_pointer.item ? camp_ground_type(a,a->classic_pointer.item-1) : -1;
    if (a->classic_pointer.item && !detach_ground_item(a, a->classic_pointer.item-1)) return false;
    classic_apply_items(&a->campaign, items);
    classic_cancel_items(a);
    if (ground>=0) pickup_remark(a,ground);
    return true;
}

static bool classic_exchange_slot(App *a, unsigned member, unsigned slot) {
    if (member >= campaign_size(&a->campaign)) return false;
    ClassicItems *items = &a->classic_items;
    ClassicItems previous = *items;
    classic_begin_items(a);
    if (slot < CAMPAIGN_SLOTS && tome_join(items->item,items->party[member].inventory[slot])) {
        unsigned flag = (unsigned)items->item-97;
        if (campaign_flag(&a->campaign,flag)) { *items=previous; return false; }
        if (!classic_commit_items(a)) { *items = previous; return false; }
        campaign_set_flag(&a->campaign,flag);
        say(a,"PAGE ADDED TO TOME");
        return true;
    }
    bool scribing=slot<CAMPAIGN_SLOTS && items->party[member].inventory[slot]==166;
    if (!campaign_cursor_exchange(&a->game, &items->party[member], slot, &items->item, &items->identified)) {
        *items = previous;
        return false;
    }
    a->message_time = 0;
    if (items->item >= 0) return true;
    if (!classic_commit_items(a)) { *items = previous; return false; }
    if (scribing) {
        memcpy(a->campaign.party[member].spellbook[SPELL_MAGE],items->party[member].spellbook[SPELL_MAGE],SPELLS_PER_BOOK);
        say(a,"SPELL LEARNED. PLAN AND REST TO PREPARE");
    }
    if (campaign_ready(&a->campaign)) transfer_opening(a);
    return true;
}

static void classic_ground_drop(App *a, int pointer_x) {
    /* Leaving inventory with a key commits the exchange to the saved
       cursor. Drop it only after the floor placement succeeds. */
    if (!classic_holding(a) && a->campaign.cursor_item) {
        double x,y;
        drop_position(a,pointer_x,&x,&y);
        place_cursor_drop(a,x,y);
        return;
    }
    ClassicItems previous = a->classic_items;
    classic_begin_items(a);
    ClassicItems *items = &a->classic_items;
    if (items->item < 0) { a->classic_items = previous; return; }
    unsigned item = (unsigned)items->item;
    double x, y;
    drop_position(a, pointer_x, &x, &y);
    unsigned source = a->classic_pointer.item;
    uint32_t key = source ? a->map.placements[source-1].record_offset : 0;
    unsigned id = spawn_campaign_drop(a, item, items->identified, x, y);
    if (id == UINT_MAX) { *items = previous; return; }
    for (unsigned i = 0; source && i < a->map.placement_count; ++i)
        if (a->map.placements[i].record_offset == key) { a->classic_pointer.item = i+1; break; }
    if (!classic_commit_items(a)) {
        a->dropped_items[id].placement.hidden = true;
        for (unsigned i = 0; i < a->map.placement_count; ++i)
            if (a->map.placements[i].player_drop && a->map.placements[i].record_offset == UINT32_MAX-id)
                a->map.placements[i].hidden = true;
        *items = previous;
        return;
    }
    report_campaign_drop(a, item);
    if (campaign_ready(&a->campaign)) transfer_opening(a);
}

static bool classic_world_click(App *a, SDL_Window *window, int x, int y) {
    if (a->pending_spell) {
        cast_at_target(a, window, classic_target(a, x, y, hypot(a->map.width, a->map.height), false).sprite);
        return true;
    }
    CrosshairTarget aim = classic_interaction_target(a, x, y);
    if (read_herald(a,aim.sign)) return true;
    if (a->profile==PROFILE_CLASSIC && a->campaign.cursor_item && y>188
        && !aim.wall_switch && aim.door<0) {
        classic_ground_drop(a,x);
        return true;
    }
    if (aim.sprite.kind == SCENE_HIT_ORIGINAL) {
        unsigned index = aim.sprite.index;
        if (start_conversation(a, window, index)) return true;
        if (classic_item_type(a, index) >= 0) {
            if (a->campaign.cursor_item) { say(a,"PLACE THE CURSOR ITEM FIRST"); return true; }
            /* Reserve the visible placement until a portrait accepts it.
               Cancelling leaves the persistent ground record untouched. */
            a->classic_pointer.item = index+1;
            say(a, "CLICK A PORTRAIT OR OPEN INVENTORY");
        } else if (opening_encounter(a) && index == a->campaign.assassin) attack_opening(a, ATTACK_AUTO);
        else if (live_npc_target(a, index)) attack_npc(a, window, index, ATTACK_AUTO);
        else return false;
        return true;
    }
    if (aim.wall_switch) interact_wall_switch(a, aim.wall_switch);
    else if (aim.door >= 0 && aim.sprite.kind == SCENE_HIT_NONE) return interact_door_at(a, aim.door);
    else return false;
    return true;
}

/* C+26018 and C+26b6c check the equipped item and five original
   predicates, in order. The original does not require a particular area,
   prior flag, item identification, or placement of the other five items. */
static bool ending_ready(const App *a, unsigned member, unsigned slot) {
    if (!a->campaign.active || member >= campaign_size(&a->campaign)
        || (slot != HAND_RIGHT && slot != HAND_LEFT)) return false;
    const CampaignMember *pc = &a->campaign.party[member];
    return !pc->form && pc->hp > 0 && pc->inventory[slot] == 121
        && pc->hand_ready[slot-HAND_RIGHT] <= a->campaign.combat_tick;
}

static bool use_ending_item(App *a, unsigned member, unsigned slot) {
    if (!ending_ready(a,member,slot) || a->pending_cinematic || a->dialogue.stage != DIALOGUE_CLOSED) return false;
    static const unsigned required[] = {116,92,118,139,119};
    for (unsigned i = 0; i < sizeof(required)/sizeof(*required); ++i) {
        if (campaign_carries_item(&a->campaign,&a->game,required[i])) continue;
        /* Notice 53 has no persistent seen bit. */
        if (offer_party_notice(a,744,0)) campaign_roll(&a->campaign,1,4,0,0);
        else say(a,"CANNOT SHOW MESSAGE. CHECK ORIGINAL TEXT DATA");
        return true;
    }
    /* C+13b69 selects movie 10 if any living member lacks status 0x80
       (a founder). Otherwise the surviving companions see movie 11. */
    unsigned movie = 11;
    for (unsigned i = 0; i < campaign_size(&a->campaign); ++i)
        if (!a->campaign.companion[i] && a->campaign.party[i].hp > 0) movie = 10;
    a->pending_cinematic = movie+1;
    return true;
}

static bool open_document(App *a, SDL_Window *window, unsigned text) {
    Dialogue page={.stage=DIALOGUE_REPLY,.text_id=text};
    if (!gd_text(&a->game,text,page.text,sizeof(page.text)) || !page.text[0]) {
        say(a,"CANNOT READ DOCUMENT. CHECK ORIGINAL TEXT DATA");
        return false;
    }
    /* The tome includes a diagram with the player's assembled fragments.
       The text remains readable even with the optional CD art missing. */
    if (text==867) gd_tome_page(&a->game,a->campaign.original_flags[0],&a->tome_page);
    a->dialogue=page;
    a->dialogue_level=a->level;
    a->dialogue_speaker=UINT32_MAX;
    a->talk.pointer_x=a->talk.pointer_y=-1;
    a->message_time=0;
    if (a->inventory_open) close_inventory(a,window);
    classic_leave_relative(a,window);
    capture(a,window,false);
    return true;
}

#include "tome_step.h"
#include "offering.h"

static bool use_consumable(App *a, unsigned member, unsigned slot) {
    if (use_ending_item(a,member,slot)) return true;
    if (relic_ready(a,member,slot)) {
        relic_use(a,member,slot);
        return true;
    }
    if (activate_rod(a,member,slot)) return true;
    bool ointment = a->campaign.party[member].inventory[slot] == 66;
    bool mist_potion = a->campaign.party[member].inventory[slot] == 123;
    if (mist_potion && campaign_can_use_equipped(&a->campaign,member,slot)
        && !opening_reply(a,798)) {
        say(a,"CANNOT SHOW MESSAGE. CHECK ORIGINAL TEXT DATA");
        return true;
    }
    const CampaignMember *patient=a->campaign.party+member;
    int hp=patient->hp;
    unsigned conditions=patient->conditions;
    CampaignUse result = campaign_use_equipped(&a->campaign, member, slot);
    if (result == USE_UNAVAILABLE) return false;
    if (result == USE_FULL_HP) say(a, "ALREADY AT FULL HEALTH");
    else {
        if (a->item_selected && a->selected_member == member && a->selected_slot == slot)
            a->item_selected = a->inventory_item_cursor = false;
        log_changes(a,member,hp,conditions,ointment ? "ointment" : "a potion");
        if (!ointment) world_sound(a, 2, 1, 1); /* C+0x25d7f and C+0x272fa. */
        if (mist_potion) a->voice = member; /* C+2731d */
        else say(a, ointment ? "OINTMENT APPLIED" : "ITEM USED");
    }
    return true;
}

static void open_pack_container(App *a, unsigned container);

static bool use_hand_item(App *a, SDL_Window *window, unsigned member, unsigned slot) {
    if (member>=campaign_size(&a->campaign) || (slot!=HAND_RIGHT && slot!=HAND_LEFT)
        || a->dialogue.stage!=DIALOGUE_CLOSED || a->pending_spell || a->campaign.cursor_item) return false;
    const CampaignMember *pc=&a->campaign.party[member];
    if (pc->form) { say(a,"RETURN BEFORE USING ITEMS"); return true; }
    if (haunted_hand(a,member)) return true;
    int item=pc->inventory[slot];
    if (!campaign_can_act(pc) || pc->hand_ready[slot-HAND_RIGHT]>a->campaign.combat_tick) return false;
    /* Direct use, including potions and reading, shares the DOS hand
       gate. Cursor transfers, item descriptions and wall offers do not. */
    if (item>=0 && !(campaign_hand_mask(&a->game,pc)&(1u<<(slot-HAND_RIGHT)))) {
        if (a->profile==PROFILE_ENHANCED) say(a,"INACTIVE HAND");
        return true;
    }
    if (item==PALADINS_EYEPATCH) {
        /* CODE.2 +26781 -> +21db4. No consumption or map-viewed flag. */
        if (!a->eyepatch && !gd_eyepatch(&a->game,&a->eyepatch)) {
            say(a,"COULD NOT READ THE EYEPATCH IMAGE");
            return true;
        }
        a->reading_panel=31;
        a->dialogue=(Dialogue){.stage=DIALOGUE_SIGN};
        if (a->inventory_open) close_inventory(a,window);
        return true;
    }
    if (item==FOOTMANS_PICK) {
        /* CODE.2 +2693c -> +27338 -> +25c38. Test the party cell,
           independent of facing, and create one loose key at the party. */
        if (a->level!=11 || a->x<2 || a->x>=5 || a->y<119 || a->y>=122)
            say(a,"YOU DIG BUT FIND NOTHING");
        else if (campaign_flag(&a->campaign,64))
            say(a,"YOU ALREADY DUG UP THE KEY");
        else if (spawn_campaign_drop(a,PALADINS_KEY,false,a->x,a->y)!=UINT_MAX) {
            campaign_set_flag(&a->campaign,64);
            campaign_set_flag(&a->campaign,157);
            if (a->inventory_open) close_inventory(a,window);
            say(a,"PALADIN'S KEY AT YOUR FEET. F TO PICK UP");
        }
        return true;
    }
    if (campaign_fragment(item)) {
        party_remark(a,26);
        if (a->dialogue.stage==DIALOGUE_REPLY && a->inventory_open) close_inventory(a,window);
        return true;
    }
    if (campaign_wand(item)) return ready_wand(a,window,member,slot);
    if (item==49 || item==91 || campaign_loose_throw(item)) {
        bool launched=launch_item(a,(int)(member*2+slot-HAND_RIGHT));
        if (a->shot.type && a->inventory_open) close_inventory(a,window);
        return launched;
    }
    if (ritual_flag(item) || item==124) return use_offering(a,window,member,slot,item);
    int index=campaign_container_index(&a->game,item);
    if (index>=0) {
        if (!a->inventory_open) open_inventory(a,window,member);
        open_pack_container(a,(unsigned)index);
        return true;
    }
    int spell=campaign_scroll_spell(&a->game,item);
    if (spell>=0) {
        CampaignCast status=campaign_scroll_status(&a->game,&a->campaign,member,slot,(unsigned)spell);
        if (status!=CAST_OK) {
            say(a,status==CAST_RECOVERING ? "SPELL WINDOW RECOVERING" : "CANNOT CAST THIS SCROLL");
            return true;
        }
        if (a->inventory_open) close_inventory(a,window);
        open_spellbook(a,window);
        a->spell_member=member;
        a->scroll_slot=slot;
        begin_targeting(a,window,(unsigned)spell);
        return true;
    }
    /* C+26d48 checks the manuscript in the opposite hand. Only using
       the glass on the second coded page sets the reading flag. */
    bool glass=item==122;
    if (glass) {
        item=pc->inventory[slot==HAND_RIGHT ? HAND_LEFT : HAND_RIGHT];
        if (item!=230 && item!=231) {
            say(a,"HOLD THE MANUSCRIPT IN THE OTHER HAND");
            return true;
        }
    }
    unsigned text=campaign_document(item);
    if (!text)
        return read_tome(a,window,member,slot) || use_consumable(a,member,slot);
    if (!open_document(a,window,text)) return true;
    if (item==56) campaign_set_flag(&a->campaign,83);
    if (item==142) campaign_set_flag(&a->campaign,73);
    if (item==275) campaign_set_flag(&a->campaign,74);
    if (glass && item==231) campaign_set_flag(&a->campaign,79);
    return true;
}

static void use_inventory_hand(App *a, SDL_Window *window, SDL_Keycode key) {
    if (classic_holding(a)) return;
    if (a->profile==PROFILE_ENHANCED && a->campaign.cursor_item) {
        say(a,"PLACE THE CURSOR ITEM IN A PACK FIRST");
        return;
    }
    unsigned member = a->inventory_member;
    const CampaignMember *pc = &a->campaign.party[member];
    bool right = quest_hand(a,pc,HAND_RIGHT), left = quest_hand(a,pc,HAND_LEFT);
    if (key == SDLK_U && right && left) {
        say(a,"Z USE RIGHT HAND   X USE LEFT HAND");
        return;
    }
    unsigned slot = key == SDLK_X || (key == SDLK_U && left) ? HAND_LEFT : HAND_RIGHT;
    bool used = use_hand_item(a,window,member,slot);
    if (!used && key == SDLK_U && !right && !left) used = use_hand_item(a,window,member,HAND_LEFT);
    if (!used) say(a,"NO USABLE ITEM IN HAND");
    if (a->inventory_open && a->dialogue.stage != DIALOGUE_CLOSED) close_inventory(a,window);
}

static void classic_click(App *a, SDL_Window *window, ClassicHit hit, bool right) {
    ClassicPointer *pointer = &a->classic_pointer;
    if ((hit.action == CLASSIC_PORTRAIT || hit.action == CLASSIC_HAND || hit.action == CLASSIC_SPELLBOOK)
        && (unsigned)hit.member >= campaign_size(&a->campaign)) return;
    if (right) {
        if (classic_holding(a)) classic_cancel_items(a);
        else if (a->pending_spell) { a->pending_spell = 0; say(a, "SPELL CANCELLED"); }
        else if (hit.action == CLASSIC_HAND) {
            unsigned member = (unsigned)hit.member, slot = HAND_RIGHT+(unsigned)hit.hand;
            use_hand_item(a,window,member,slot);
        }
        else if (hit.action == CLASSIC_WORLD) classic_attack(a, window, ATTACK_AUTO);
        return;
    }
    pointer->held = pointer->steering = false;
    if (classic_holding(a)) {
        if (hit.action == CLASSIC_WORLD && pointer->y > 188) classic_ground_drop(a, pointer->x);
        if (hit.action == CLASSIC_HAND
            && !classic_exchange_slot(a, (unsigned)hit.member, HAND_RIGHT+(unsigned)hit.hand))
            say(a, "ITEM DOES NOT FIT");
        if (hit.action == CLASSIC_PORTRAIT) {
            if (!a->classic_items.active) {
                unsigned target = pointer->item-1;
                bool stored = opening_pickable(a, target) ? pickup_opening_for(a, target, hit.member)
                                                          : pickup_camp_for(a, target, hit.member);
                if (stored) pointer->item = 0;
            } else {
                const CampaignMember *member = &a->classic_items.party[hit.member];
                unsigned slot = 0;
                while (slot < PACK_SLOTS && member->inventory[slot] >= 0) ++slot;
                if (slot == PACK_SLOTS || !classic_exchange_slot(a, (unsigned)hit.member, slot))
                    say(a, "INVENTORY IS FULL");
            }
        }
        return;
    }
    if (a->pending_spell && hit.action != CLASSIC_WORLD) return;
    switch (hit.action) {
    case CLASSIC_WORLD:
        if (!classic_world_click(a, window, pointer->x, pointer->y)) pointer->held = pointer->steering = true;
        break;
    case CLASSIC_MOTION: pointer->held = true; break;
    case CLASSIC_HAND:
        if (!a->campaign.cursor_item) classic_attack(a, window, hit.member*PARTY_HANDS+hit.hand);
        else if (!campaign_exchange_held(&a->campaign, &a->game, (unsigned)hit.member, HAND_RIGHT+(unsigned)hit.hand))
            say(a, "ITEM DOES NOT FIT");
        break;
    case CLASSIC_SPELLBOOK:
        if (a->campaign.party[hit.member].hp > 0) {
            const CampaignMember *member = &a->campaign.party[hit.member];
            if (!campaign_spell_slots(&a->game, member, SPELL_MAGE, 0) && !campaign_spell_slots(&a->game, member, SPELL_PRIEST, 0)
                && member->classes[0]!=1)
                say(a, "NO SPELLBOOK AVAILABLE");
            else { open_spellbook(a, window); a->spell_member = (unsigned)hit.member; }
        }
        break;
    case CLASSIC_PORTRAIT: open_inventory(a, window, (unsigned)hit.member); break;
    default: break;
    }
}

/* Stage both sides together. Classic may have a chain of uncommitted
   exchanges. The displaced object goes to the cursor or the selected slot. */
static bool store_container_item(App *a, unsigned index, unsigned slot, int incoming, int outgoing, bool known) {
    Campaign draft=a->campaign;
    bool identified=draft.cursor_identified;
    if (a->classic_pointer.item) return false;
    if (a->classic_items.active) {
        classic_apply_items(&draft,&a->classic_items);
        identified=a->classic_items.identified;
    }
    if (a->item_selected) {
        if (!exchange_row(&draft,&a->game,index,slot,a->selected_member,a->selected_slot)) return false;
    } else {
        draft.cursor_item=(unsigned)(outgoing+1);
        draft.cursor_identified=outgoing>=0 && known;
        if (campaign_camp_container(&draft,&a->game,index)<0 ||
            !campaign_store_item(&draft,&a->game,index,slot,incoming,identified)) return false;
    }
    if (equipment_error(a,&draft)) return false;
    a->campaign=draft;
    classic_cancel_items(a);
    a->item_selected=false;
    a->open_container=0;
    return true;
}

static void take_container_item(App *a, unsigned slot) {
    unsigned index = a->open_container-1;
    if (slot>=campaign_container_slots(&a->game,index) ||
        campaign_camp_container(&a->campaign, &a->game, index) < 0) return;
    int item = campaign_container_item(&a->campaign,&a->game,index,slot);
    if (item>=0 && (!campaign_item_movable(item) || !campaign_item(&a->game,(unsigned)item))) return;
    bool known=campaign_container_known(&a->campaign,index,slot);
    int source=container_source(a);
    if (source>=0) {
        if (!store_container_item(a,index,slot,source,item,known)) {
            say(a,"ITEM DOES NOT FIT");
            return;
        }
        say(a,item<0 ? "ITEM STORED" : "ITEMS SWAPPED");
    } else {
        if (item<0) return;
        if (!campaign_stow_item(&a->campaign,(unsigned)item,known)) { say(a, "INVENTORY IS FULL"); return; }
        campaign_clear_container_slot(&a->campaign,index,slot);
        char name[41], message[96];
        inventory_title(&a->game,item,known,name);
        snprintf(message,sizeof(message),"TOOK %s",name);
        say(a,message);
    }
    /* Withdrawing a mage scroll requests the one-time message at C+0x11f6e. */
    if (item >= 0xa7 && item <= 0xc9 && offer_party_notice(a, 750, 0xba)) {
        close_inventory(a, NULL);
    }
}

static void open_pack_container(App *a, unsigned container) {
    if (a->classic_pointer.item || campaign_camp_container(&a->campaign,&a->game,container)<0) return;
    if (a->item_selected && campaign_container_index(&a->game,container_source(a))==(int)container)
        a->item_selected=false;
    a->message_time = 0;
    a->inventory_item_cursor = false;
    a->open_container = container+1;
}

static void carry_to_lock(App *a, SDL_Window *window) {
    InventoryTarget from=a->drag.active ? a->drag.from :
        (InventoryTarget){(int)a->selected_member,(int)a->selected_slot};
    if (from.member < -1 || !carry_tool(a) || !key_area(a->level)) {
        say(a,"TAKE THE ITEM TO AN AREA WITH LOCKS");
        a->drag=(InventoryDrag){0};
        return;
    }
    int item=-1;
    bool known=false;
    if (from.member==-1) {
        unsigned index=a->open_container-1;
        item=inventory_target_item(a,from);
        if (!a->open_container || item!=a->drag.item ||
            campaign_camp_container(&a->campaign,&a->game,index)<0) {
            a->drag=(InventoryDrag){0};
            say(a,"ITEM NOT MOVED");
            return;
        }
        known=campaign_container_known(&a->campaign,index,from.slot);
        campaign_clear_container_slot(&a->campaign,index,from.slot);
    } else if (!campaign_cursor_exchange(&a->game,&a->campaign.party[from.member],from.slot,&item,&known)) {
        a->drag=(InventoryDrag){0};
        say(a,"ITEM NOT MOVED");
        return;
    }
    if (from.member>=0) {
        a->selected_member=(unsigned)from.member;
        a->selected_slot=(unsigned)from.slot;
    }
    a->campaign.cursor_item=item+1;
    a->campaign.cursor_identified=known;
    close_inventory(a,window);
    say(a,"CLICK LOCK OR AIM AND PRESS E. RIGHT CLICK TO STOW");
}

/* Only stow into an empty slot. A loaded cursor has no serialized origin. */
static void stow_cursor_item(App *a) {
    Campaign *c=&a->campaign;
    unsigned count=campaign_size(c);
    for (unsigned i=0;i<=count;++i) {
        unsigned member=i ? i-1 : a->selected_member;
        if (member>=count) continue;
        for (unsigned j=0;j<(i ? PACK_SLOTS : 1);++j) {
            unsigned slot=i ? j : a->selected_slot;
            if (slot>=PACK_SLOTS || c->party[member].inventory[slot]>=0) continue;
            if (campaign_exchange_held(c,&a->game,member,slot)) {
                say(a,"RETURNED TO PACK");
                return;
            }
        }
    }
    say(a,"PACKS FULL. STILL HELD. OPEN INVENTORY TO PLACE");
}

/* Clicking an item starts a reversible preview. Commit it only when
   leaving inventory with the pointer. Esc cancels an uncommitted move. */
static void leave_with_item(App *a, SDL_Window *window) {
    Campaign *party=&a->campaign;
    if (!party->cursor_item && a->classic_items.active) {
        int held=a->classic_items.item;
        bool known=a->classic_items.identified;
        if (held<0 || !classic_commit_items(a)) return;
        party->cursor_item=held+1;
        party->cursor_identified=known;
    } else if (!party->cursor_item && a->item_selected) {
        int held=-1;
        bool known=false;
        if (a->selected_member>=campaign_size(party) ||
            !campaign_cursor_exchange(&a->game,&party->party[a->selected_member],
                                      a->selected_slot,&held,&known) || held<0) return;
        party->cursor_item=held+1;
        party->cursor_identified=known;
    }
    close_inventory(a,window);
}

static void click_inventory(App *a, SDL_Window *window, float x, float y) {
    if (carry_target(a,x,y)) { carry_to_lock(a,window); return; }
    if (!a->campaign.active || x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H) return;
    a->inventory_mouse_x = x/HUD_SCALE;
    a->inventory_mouse_y = y/HUD_SCALE;
    if ((!a->open_container || a->profile==PROFILE_ENHANCED) && inventory_page_at(a,x,y)) return;
    if (a->open_container) {
        bool classic=a->profile==PROFILE_CLASSIC;
        if (x >= (classic ? 173 : CASE_LEFT) && x < (classic ? 787 : CASE_RIGHT)) {
            if (y>=ROW_TOP && y<ROW_TOP+ROW_HEIGHT*CAMP_CONTAINER_SLOTS)
                take_container_item(a,((unsigned)y-ROW_TOP)/ROW_HEIGHT);
            else if (y>=460 && y<492) a->open_container=0;
        }
        if (classic || inventory_member_at(a,x)<0) return;
    }
    if (a->profile==PROFILE_ENHANCED && x >= INVENTORY_ACTION_X*HUD_SCALE && x < INVENTORY_ACTION_RIGHT*HUD_SCALE) {
        int row = (int)y/HUD_SCALE;
        if (row >= 101 && row < 101+10*CAMP_CONTAINERS) open_pack_container(a, (unsigned)(row-101)/10);
        else if (row >= 144 && row < 154) drop_campaign_item(a);
        else if (row >= 163 && row < 174) {
            if (carry_tool(a) && key_area(a->level)) carry_to_lock(a,window);
            else leave_with_item(a,window);
        }
        return;
    }
    int target = inventory_member_at(a,x);
    if (target < 0) return;
    unsigned member = (unsigned)target;
    a->inventory_member = member;
    int col = (int)x/HUD_SCALE%INVENTORY_PANEL_WIDTH, row = (int)y/HUD_SCALE;
    if (col >= 56 && row >= 34 && row < 49) {
        a->character_sheets ^= 1u << member;
        a->item_selected = false;
        return;
    }
    if (a->character_sheets & (1u << member)) return;
    int slot = inventory_slot_at(&a->campaign.party[member], col, row);
    if (slot < 0) return;
    if (a->campaign.party[member].inventory[slot]==166 && (a->item_selected || a->campaign.cursor_item)) {
        if (a->profile==PROFILE_ENHANCED) {
            int scroll=a->campaign.cursor_item ? (int)a->campaign.cursor_item-1 :
                a->campaign.party[a->selected_member].inventory[a->selected_slot];
            const char *why=campaign_scribe_error(&a->game,&a->campaign.party[member],scroll);
            if (why) { say(a,why); return; }
        }
        bool learned=a->campaign.cursor_item
            ? campaign_exchange_held(&a->campaign,&a->game,member,(unsigned)slot)
            : campaign_move_item(&a->campaign,&a->game,a->selected_member,a->selected_slot,member,(unsigned)slot);
        if (learned) a->item_selected=false;
        say(a,learned ? "SPELL LEARNED. PLAN AND REST TO PREPARE" : "CANNOT LEARN THIS SPELL");
        return;
    }
    if (!a->campaign.cursor_item && !a->item_selected) {
        int item = a->campaign.party[member].inventory[slot];
        if (item < 0) return;
        if (!campaign_item_movable(item)) { say(a, "THIS ITEM STAYS WITH THE CHARACTER"); return; }
        a->selected_member = member;
        a->selected_slot = (unsigned)slot;
        a->item_selected = true;
        a->message_time = 0;
        return;
    }
    if (!a->campaign.cursor_item && a->selected_member==member && a->selected_slot==(unsigned)slot) {
        a->item_selected=false;
        return;
    }
    Campaign draft=a->campaign;
    bool moved=draft.cursor_item
        ? campaign_exchange_held(&draft,&a->game,member,(unsigned)slot)
        : campaign_move_item(&draft,&a->game,a->selected_member,a->selected_slot,member,(unsigned)slot);
    const char *error=moved ? equipment_error(a,&draft) : "ITEM DOES NOT FIT. SELECT ANOTHER SLOT";
    if (!moved && slot==BODY_ARMOR && a->game.improved_equipment) {
        int id=a->campaign.cursor_item ? (int)a->campaign.cursor_item-1 :
            a->campaign.party[a->selected_member].inventory[a->selected_slot];
        GpDecision fit=gp_decide(&a->game,&a->campaign,&a->campaign.party[member],GP_WEAR,id);
        if (!fit.allowed) error=fit.reason;
    }
    if (error) { say(a,error); return; }
    a->campaign=draft;
    a->item_selected=false;
    a->message_time=0;
}

static void inventory_press(App *a, SDL_Window *window, float x, float y) {
    if (a->meeting) { party_panel(a,false,x,y); return; }
    if (a->profile==PROFILE_ENHANCED && a->campaign.active && !a->open_container && !a->item_selected
        && (campaign_size(&a->campaign)>2 || a->campaign.waiting_mask)
        && x>=540 && x<912 && y>=430 && y<460) { party_answer(a,SDLK_D); return; }
    if (a->campaign.active && !a->campaign.cursor_item) {
        InventoryTarget from=inventory_target(a,x,y);
        int item=inventory_target_item(a,from);
        if (campaign_item_movable(item)) {
            a->drag=(InventoryDrag){true,false,x,y,from,item};
            a->inventory_mouse_x=x/HUD_SCALE;
            a->inventory_mouse_y=y/HUD_SCALE;
            return;
        }
    }
    click_inventory(a,window,x,y);
}

static void inventory_motion(App *a, float x, float y) {
    a->inventory_mouse_x=x/HUD_SCALE;
    a->inventory_mouse_y=y/HUD_SCALE;
    if (!a->drag.pending) return;
    float dx=x-a->drag.x, dy=y-a->drag.y;
    if (dx*dx+dy*dy>=25) a->drag.active=true;
    if (a->drag.active) inventory_page_at(a,x,y);
}

static void inventory_release(App *a, SDL_Window *window, float x, float y) {
    inventory_motion(a,x,y);
    if (a->drag.active && carry_target(a,x,y)) { carry_to_lock(a,window); return; }
    InventoryDrag drag=a->drag;
    InventoryTarget to=inventory_target(a,x,y);
    Campaign draft;
    int storage=-1;
    const char *error=drag.active ? drag_error(a,to,&draft,&storage) : NULL;
    a->drag=(InventoryDrag){0};
    a->inventory_item_cursor=false;
    if (!drag.active) {
        if (to.member==drag.from.member && to.slot==drag.from.slot)
            click_inventory(a,window,drag.x,drag.y);
        return;
    }
    if (error) { say(a,error); return; }
    if (storage>=0) {
        a->campaign=draft;
        a->item_selected=false;
        if (!a->open_container) open_pack_container(a,(unsigned)storage);
        say(a,"ITEM STORED");
        return;
    }
    if (to.member>=0 && inventory_target_item(a,to)==166) {
        a->campaign=draft;
        a->item_selected=false;
        a->open_container=0;
        a->inventory_member=(unsigned)to.member;
        say(a,"SPELL LEARNED. PLAN AND REST TO PREPARE");
        return;
    }
    int withdrawn=drag.from.member<0 && to.member>=0 ? drag.item
        : drag.from.member>=0 && to.member<0 ? inventory_target_item(a,to) : -1;
    say(a,inventory_target_item(a,to)<0 ? "ITEM MOVED" : "ITEMS SWAPPED");
    a->campaign=draft;
    a->item_selected=false;
    if (to.member>=0) a->inventory_member=(unsigned)to.member;
    if (withdrawn>=0xa7 && withdrawn<=0xc9 && offer_party_notice(a,750,0xba))
        close_inventory(a,NULL);
}

static bool inventory_drag_event(App *a, SDL_Window *window, SDL_Renderer *renderer, SDL_Event event) {
    /* Releases can commit a swap before the outer application sees it. */
    if (a->inventory_open && event.type!=SDL_EVENT_MOUSE_MOTION) a->armour_preview.key=0;
    if (!a->drag.pending) return false;
    if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT) {
        if (SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
            inventory_release(a,window,event.button.x,event.button.y);
            return true;
        }
    } else if (event.type==SDL_EVENT_KEY_DOWN) {
        if (a->drag.active && (event.key.key==SDLK_PAGEUP || event.key.key==SDLK_PAGEDOWN)
            && campaign_size(&a->campaign)>INVENTORY_COLUMNS) {
            a->inventory_member=event.key.key==SDLK_PAGEUP ? 0 : INVENTORY_COLUMNS;
            return true;
        }
        if (event.key.key!=SDLK_ESCAPE) return true;
    } else if (event.type!=SDL_EVENT_MOUSE_BUTTON_DOWN && event.type!=SDL_EVENT_WINDOW_FOCUS_LOST
               && event.type!=SDL_EVENT_WINDOW_MOUSE_LEAVE) return false;
    a->drag=(InventoryDrag){0};
    a->inventory_item_cursor=false;
    return event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
}

static void inventory_right_click(App *a, SDL_Window *window, float x, float y) {
    if (a->meeting) { party_answer(a,SDLK_ESCAPE); return; }
    if (!a->inventory_open || !a->campaign.active || a->open_container) return;
    int member=inventory_member_at(a,x);
    const CampaignMember *pc=NULL;
    int slot=-1;
    if (member>=0 && !(a->character_sheets & (1u<<member)) && y>=0 && y<SCREEN_H) {
        pc=a->classic_items.active ? &a->classic_items.party[member] : &a->campaign.party[member];
        slot=inventory_slot_at(pc,(int)x/HUD_SCALE%INVENTORY_PANEL_WIDTH,(int)y/HUD_SCALE);
    }
    int type=slot<0 ? -1 : pc->inventory[slot];
    int index=campaign_container_index(&a->game,type);
    if (index>=0 && (container_source(a)>=0 || a->profile==PROFILE_CLASSIC ||
                     slot>=PACK_SLOTS || !campaign_belt_container(type))) {
        if (pc->hp>0) open_pack_container(a,(unsigned)index);
        return;
    }
    if (a->profile==PROFILE_CLASSIC && type>=0 && !classic_holding(a) && !a->campaign.cursor_item) return;
    if (a->profile==PROFILE_CLASSIC || type<0 || a->item_selected || a->campaign.cursor_item) {
        leave_with_item(a,window);
        return;
    }
    if (classic_holding(a)) return;
    a->inventory_member=(unsigned)member;
    if (slot<PACK_SLOTS) {
        if (lock_tool(&a->game,type) && key_area(a->level)) {
            a->selected_member=(unsigned)member;
            a->selected_slot=(unsigned)slot;
            a->item_selected=true;
            carry_to_lock(a,window);
            return;
        }
        if (!campaign_equip_pack(&a->campaign,&a->game,(unsigned)member,(unsigned)slot)) {
            say(a,"NO LEGAL EQUIPMENT SLOT");
            return;
        }
        a->item_selected=a->inventory_item_cursor=false;
        a->message_time=0;
    } else if (slot==HAND_RIGHT || slot==HAND_LEFT)
        use_inventory_hand(a,window,slot==HAND_RIGHT ? SDLK_Z : SDLK_X);
}

static void classic_inventory_click(App *a, SDL_Window *window, float x, float y) {
    int target = inventory_member_at(a,x);
    if (!a->campaign.cursor_item && target >= 0 && y >= 0 && y < SCREEN_H && !a->open_container) {
        unsigned member = (unsigned)target;
        int col = (int)x/HUD_SCALE%INVENTORY_PANEL_WIDTH, row = (int)y/HUD_SCALE;
        if (col >= 56 && row >= 34 && row < 49) classic_cancel_items(a);
        else if (!(a->character_sheets & (1u << member))) {
            const CampaignMember *pc = a->classic_items.active ? &a->classic_items.party[member]
                                                               : &a->campaign.party[member];
            int slot = inventory_slot_at(pc, col, row);
            if (slot >= 0) {
                a->inventory_member = member;
                a->inventory_mouse_x = x/HUD_SCALE;
                a->inventory_mouse_y = y/HUD_SCALE;
                if (!classic_holding(a) && pc->inventory[slot] < 0) return;
                if (!classic_exchange_slot(a, member, (unsigned)slot)) say(a, "ITEM DOES NOT FIT");
                return;
            }
        }
    }
    click_inventory(a, window, x, y);
}

static void creation_face(CharacterCreation *creation, int step) {
    CampaignMember *pc = &creation->draft.party[creation->member];
    unsigned other = creation->member^1;
    int face = pc->portrait_offset%PORTRAIT_SEX_STRIDE;
    do {
        face = (face+CREATION_FACES+step)%CREATION_FACES;
        pc->portrait_offset = pc->sex*PORTRAIT_SEX_STRIDE+face;
        if (!step) step = 1;
    } while (!campaign_creation_face(pc->sex, (unsigned)face)
             || (creation->accepted[other] && pc->portrait_offset == creation->draft.party[other].portrait_offset));
}

static void creation_roll(App *a, bool reroll) {
    CharacterCreation *creation = &a->creation;
    CampaignMember *pc = &creation->draft.party[creation->member];
    unsigned sex = pc->sex, alignment = pc->alignment;
    int portrait = pc->portrait_offset;
    if (!campaign_create_member(&creation->draft, &a->game, pc, creation->race, creation->profession)) {
        say(a, "STARTING EQUIPMENT UNAVAILABLE");
        return;
    }
    if (reroll) {
        pc->sex = (uint8_t)sex;
        pc->alignment = (uint8_t)alignment;
        pc->portrait_offset = portrait;
    } else {
        if (creation->table) {
            pc->sex = (uint8_t)creation->sex;
            pc->alignment = (uint8_t)creation->alignment;
        }
        creation_face(creation, 0);
    }
    creation->stage = CREATION_DETAILS;
}

static void creation_page(App *a, SDL_Window *window, CreationStage stage) {
    if (window && a->creation.stage == CREATION_NAME) SDL_StopTextInput(window);
    a->creation.class_focus = 0;
    if (a->game.bard_mode && (stage == CREATION_CLASS || stage == CREATION_RACE || stage == CREATION_SEX))
        a->creation.profession = CREATE_FIGHTER;
    a->creation.stage = stage;
    a->message_time = 0;
    if (window && stage == CREATION_NAME) SDL_StartTextInput(window);
}

static void creation_text(App *a, const char *input) {
    if (a->creation.stage != CREATION_NAME) return;
    size_t length = strlen(a->creation.name);
    while (*input && length < 15) {
        unsigned char ch = (unsigned char)*input++;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch-'a'+'A');
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ')
            a->creation.name[length++] = (char)ch;
    }
    a->creation.name[length] = '\0';
    a->message_time = 0;
}

static void creation_key(App *a, SDL_Window *window, SDL_Keycode key) {
    CharacterCreation *creation = &a->creation;
    CampaignMember *pc = &creation->draft.party[creation->member];
    if (key == SDLK_ESCAPE) {
        if (creation->stage == CREATION_SEX || (creation->stage == CREATION_RACE && !creation->table)) a->running = false;
        else if (creation->stage == CREATION_RACE) creation_page(a, window, CREATION_SEX);
        else if (creation->stage == CREATION_ALIGNMENT) creation_page(a, window, CREATION_CLASS);
        else if (creation->stage == CREATION_DETAILS && creation->table) creation_page(a, window, CREATION_ALIGNMENT);
        else if (creation->stage != CREATION_REVIEW)
            creation_page(a, window, (CreationStage)(creation->stage-1));
    } else if (creation->stage == CREATION_SEX && (key == SDLK_1 || key == SDLK_2)) {
        creation->sex = (unsigned)(key-SDLK_1);
        creation_page(a, window, CREATION_RACE);
    } else if (creation->stage == CREATION_ALIGNMENT && key >= SDLK_1 && key <= SDLK_6) {
        if (!campaign_creation_alignment(creation->profession,key-SDLK_1)) {
            say(a,"ALIGNMENT UNAVAILABLE FOR THIS CLASS");
            return;
        }
        creation->alignment = (unsigned)(key-SDLK_1);
        creation_roll(a, false);
    } else if (creation->stage == CREATION_RACE && key >= SDLK_1 && key <= SDLK_6) {
        creation->race = (unsigned)(key-SDLK_1);
        creation->class_page = 0;
        creation_page(a, window, CREATION_CLASS);
    } else if (a->game.bard_mode && creation->table && creation->stage == CREATION_CLASS && key == SDLK_TAB) {
        unsigned next = creation->class_focus % CLASS_PAGE_SIZE;
        creation->class_focus = class_choice(a,next) == CREATION_CLASSES ? 1 : next+1;
    } else if (creation->stage == CREATION_CLASS &&
               (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)) {
        creation->class_focus = 0;
        unsigned pages = class_pages(a);
        unsigned step = key == SDLK_LEFT || key == SDLK_PAGEUP ? pages-1 : 1;
        creation->class_page = (creation->class_page+step)%pages;
        a->message_time = 0;
    } else if (creation->stage == CREATION_CLASS) {
        CreationClass profession;
        if (a->game.druid_mode && creation->table && key == SDLK_8)
            profession = CREATE_DRUID;
        else if (a->game.bard_mode && creation->table && (key == SDLK_7 || key == SDLK_B))
            profession = CREATE_BARD;
        else if (key == SDLK_RETURN && creation->class_focus)
            profession = class_choice(a,creation->class_focus-1);
        else if (key >= SDLK_1 && key <= SDLK_6) {
            profession = class_choice(a,key-SDLK_1);
            if (extra_key(profession)) return; /* only the printed shortcut */
        } else return;
        if (!campaign_creation_class(&a->game, creation->race, profession)) {
            if (a->game.druid_mode) creation->class_focus = 0;
            say(a, "COMBINATION UNAVAILABLE");
            return;
        }
        creation->profession = profession;
        a->message_time = 0;
        if (creation->table) creation_page(a, window, CREATION_ALIGNMENT);
        else creation_roll(a, false);
    } else if (creation->stage == CREATION_DETAILS) {
        if (key == SDLK_R) creation_roll(a, true);
        else if (key == SDLK_LEFT || key == SDLK_RIGHT) creation_face(creation, key == SDLK_LEFT ? -1 : 1);
        else if (key == SDLK_S) {
            pc->sex ^= 1;
            creation_face(creation, 0);
        } else if (key == SDLK_A) {
            if (creation->profession == CREATE_PALADIN) say(a, "PALADIN REQUIRES LAWFUL GOOD");
            else {
                do pc->alignment = (uint8_t)((pc->alignment+1)%CREATION_ALIGNMENTS);
                while (!campaign_creation_alignment(creation->profession,pc->alignment));
            }
        } else if (key == SDLK_RETURN) creation_page(a, window, CREATION_NAME);
    } else if (creation->stage == CREATION_NAME) {
        if (key == SDLK_BACKSPACE) {
            size_t length = strlen(creation->name);
            if (length) creation->name[length-1] = '\0';
        } else if (key == SDLK_RETURN) {
            if (!campaign_creation_name(pc, creation->name)) { say(a, "ENTER A NAME THAT FITS"); return; }
            creation->accepted[creation->member] = true;
            if (creation->accepted[0] && creation->accepted[1]) creation_page(a, window, CREATION_REVIEW);
            else {
                creation->member ^= 1;
                creation->name[0] = '\0';
                creation_page(a, window, creation->table ? CREATION_SEX : CREATION_RACE);
            }
        }
    } else if (creation->stage == CREATION_REVIEW) {
        if (key == SDLK_1 || key == SDLK_2) {
            creation->member = (unsigned)(key-SDLK_1);
            creation->accepted[creation->member] = false;
            memcpy(creation->name, creation->draft.party[creation->member].name, sizeof(creation->name));
            creation_page(a, window, creation->table ? CREATION_SEX : CREATION_RACE);
        } else if (key == SDLK_RETURN) {
            if (!campaign_begin_fresh(&a->campaign, &a->game, creation->draft.party, creation->draft.random)
                || !start_opening(a, NULL)) {
                say(a, "COULD NOT BEGIN FRESH ADVENTURE");
                return;
            }
            creation_page(a, window, CREATION_CLOSED);
            opening_reply(a,opening_line(&a->campaign,false));
        }
    }
}

static void click_creation(App *a, SDL_Window *window, float screen_x, float screen_y) {
    if (screen_x < 0 || screen_y < 0 || screen_x >= SCREEN_W || screen_y >= SCREEN_H) return;
    int x = (int)(screen_x/HUD_SCALE), y = (int)(screen_y/HUD_SCALE);
    CharacterCreation *creation = &a->creation;
    if (creation->stage == CREATION_CLASS) {
        if (creation->table && a->game.bard_mode) {
            if (a->game.druid_mode && !creation->class_page &&
                screen_x>=560 && screen_x<800 && screen_y>=377 && screen_y<399) {
                creation_key(a,window,class_pages(a)==2 ? SDLK_RIGHT : SDLK_LEFT);
                return;
            }
            unsigned slot = class_focus(a,screen_x,screen_y);
            if (slot) {
                unsigned shortcut = extra_key(class_choice(a,slot-1));
                creation_key(a,window,SDLK_1 + (shortcut ? shortcut : slot) - 1);
                return;
            }
        }
        int left = creation->table ? 560 : 190*HUD_SCALE;
        int top = creation->table ? 347 : CREATION_ACTION*HUD_SCALE-2;
        if (screen_x >= left && screen_x < left+240 && screen_y >= top && screen_y < top+28) {
            creation_key(a,window,screen_x < left+120 ? SDLK_LEFT : SDLK_RIGHT);
            return;
        }
    }
    if (creation->table && (creation->stage == CREATION_SEX || creation->stage == CREATION_RACE
        || creation->stage == CREATION_CLASS || creation->stage == CREATION_ALIGNMENT)) {
        for (unsigned i = 0; i < card_count(creation->stage); ++i) {
            OriginalPosition pos = a->game.original.cards[i+(creation->stage == CREATION_SEX ? 2 : 0)];
            if (screen_x >= TABLE_X+pos.x*TABLE_W/320 && screen_x < TABLE_X+(pos.x+48)*TABLE_W/320
                && screen_y >= pos.y*SCREEN_H/400 && screen_y < (pos.y+122)*SCREEN_H/400) {
                creation_key(a, window, SDLK_1+i);
                break;
            }
        }
        return;
    }
    int row = y >= CREATION_ROW ? (y-CREATION_ROW)/CREATION_LINE : -1;
    if (creation->stage == CREATION_REVIEW) {
        if (y >= CREATION_ACTION) creation_key(a, window, SDLK_RETURN);
        else if (y >= 150 && y < 167) creation_key(a, window, x < 160 ? SDLK_1 : SDLK_2);
    } else if (y >= CREATION_ACTION && y < CREATION_ACTION+9) {
        if (x < 65) creation_key(a, window, SDLK_ESCAPE);
        else if (x >= 200) creation_key(a, window, SDLK_RETURN);
        else if (x < 123) creation_key(a, window, SDLK_R);
    } else if ((creation->stage == CREATION_RACE || creation->stage == CREATION_CLASS)
               && x >= CREATION_X && x < 282 && row >= 0 && row < CREATION_RACES) {
        creation_key(a, window, SDLK_1+(SDL_Keycode)row);
    } else if (creation->stage == CREATION_DETAILS) {
        if (row >= 0 && row <= ATTRIBUTES && x >= 72 && x < 100)
            campaign_creation_adjust(&a->game, &creation->draft.party[creation->member], (unsigned)row, x < 87 ? -1 : 1);
        else if (x >= 211 && x < 300) {
            if (y >= 105 && y < 117) creation_key(a, window, SDLK_S);
            else if (y >= 120 && y < 133) creation_key(a, window, x < 242 ? SDLK_LEFT : SDLK_RIGHT);
            else if (y >= 135 && y < 147) creation_key(a, window, SDLK_A);
        }
    }
}

static void refresh_slots(App *a) {
    char directory[SAVE_PATH_SIZE];
    SaveResult result = save_directory(a->save_path, a->game.directory, false, directory);
    for (unsigned i = 0; i < SAVE_SLOTS; ++i)
        a->slots.entries[i] = result == SAVE_OK ? save_peek(directory, i, a->game.levels.count) : (SaveSlot){.status = result};
    if (result != SAVE_OK && result != SAVE_EMPTY) a->slots.status = save_message(result);
}

static void open_slots(App *a, SDL_Window *window, SlotMode mode) {
    classic_cancel_items(a);
    classic_leave_relative(a, window);
    a->slots = (SlotMenu){.mode = mode, .resume_capture = a->captured};
    capture(a, window, false);
    refresh_slots(a);
}

static void close_slots(App *a, SDL_Window *window) {
    bool recapture = a->slots.resume_capture;
    a->slots = (SlotMenu){0};
    capture(a, window, recapture);
}

static void use_slot(App *a, SDL_Window *window) {
    SlotMenu *menu = &a->slots;
    unsigned slot = menu->selected;
    if (menu->mode == SLOTS_LOAD && a->pause.mode != PAUSE_CLOSED && !menu->confirm
        && menu->entries[slot].status == SAVE_OK) {
        menu->confirm = true;
        return;
    }
    if (menu->mode == SLOTS_SAVE && !menu->confirm) {
        SaveResult known = menu->entries[slot].status;
        if (known == SAVE_OK || known == SAVE_VERSION || known == SAVE_CORRUPT) {
            menu->confirm = true;
            return;
        }
    }
    bool saving = menu->mode == SLOTS_SAVE;
    SaveResult result = saving ? save_adventure(a, slot, menu->confirm) : load_adventure(a, slot);
    if (result == SAVE_OK) {
        close_slots(a, window);
        if (a->pause.mode != PAUSE_CLOSED) {
            a->pause.saved = saving;
            a->pause.loaded = !saving;
        }
        if (!saving || a->pause.mode == PAUSE_CLOSED)
            say(a, saving ? "ADVENTURE SAVED" : a->book.damaged ? "LOADED. CHECK JOURNAL BACKUP" : "ADVENTURE LOADED");
    } else {
        menu->confirm = result == SAVE_OCCUPIED;
        refresh_slots(a);
        menu->status = save_message(result);
    }
}

static void slot_key(App *a, SDL_Window *window, SDL_Keycode key) {
    SlotMenu *menu = &a->slots;
    if (key == SDLK_TAB) menu->resume_capture = false;
    else if (key == SDLK_ESCAPE) {
        if (menu->confirm) { menu->confirm = false; menu->status = NULL; }
        else close_slots(a, window);
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) use_slot(a, window);
    else if (!menu->confirm) {
        if (key >= SDLK_1 && key <= SDLK_6) menu->selected = (unsigned)(key-SDLK_1);
        else if (key == SDLK_UP) menu->selected = (menu->selected+SAVE_SLOTS-1)%SAVE_SLOTS;
        else if (key == SDLK_DOWN) menu->selected = (menu->selected+1)%SAVE_SLOTS;
    }
}

static void click_slots(App *a, SDL_Window *window, float x, float y) {
    SlotMenu *menu = &a->slots;
    if (x < SLOT_LEFT || x >= SLOT_LEFT+SLOT_WIDTH) return;
    if (y >= 492 && y < 527) {
        if (menu->confirm && x >= SLOT_LEFT+300) use_slot(a, window);
        else if (x < SLOT_LEFT+160) slot_key(a, window, SDLK_ESCAPE);
    } else if (!menu->confirm && y >= SLOT_TOP && y < SLOT_TOP+SAVE_SLOTS*SLOT_HEIGHT) {
        unsigned offset = (unsigned)(y-SLOT_TOP);
        if (offset%SLOT_HEIGHT >= SLOT_HEIGHT-5) return;
        menu->selected = offset/SLOT_HEIGHT;
        use_slot(a, window);
    }
}

static bool developer_key(App *a, SDL_Keycode key) {
    if (!a->developer || a->view != EXPLORE || !a->map.cells || a->pause.mode != PAUSE_CLOSED
        || a->help || a->inventory_open || a->spellbook_open || a->pending_spell
        || a->dialogue.stage != DIALOGUE_CLOSED || a->slots.mode != SLOTS_CLOSED) return false;
    if (key == SDLK_RIGHTBRACKET || key == SDLK_LEFTBRACKET) {
        unsigned n = a->map.placement_count+1;
        a->inspect = (a->inspect + (key == SDLK_RIGHTBRACKET ? 1 : n-1)) % n;
    } else if (!a->campaign.active) return false;
    else if (key == SDLK_F2) a->god = !a->god;
    else if (key == SDLK_F3) {
        for (unsigned i = 0; i < campaign_size(&a->campaign); ++i)
            a->campaign.party[i].hp = a->campaign.party[i].max_hp;
        campaign_rest_spells(&a->campaign, 65535);
        say(a, "HP AND PREPARED SPELLS RESTORED");
    } else if (key == SDLK_F4) {
        say(a, campaign_count_item(&a->campaign, 117) < 15 && campaign_add_item(&a->campaign, 117)
            ? "ADDED ONE BAROVIAN COIN" : "15 COINS OR PACK FULL");
    } else return false;
    return true;
}

static void minstrel_action(App *a,bool lore) {
    Campaign *party=&a->campaign;
    if (a->inventory_member>=campaign_size(party)) return;
    CampaignMember *pc=party->party+a->inventory_member;
    if (!bard(pc) || !campaign_participates(pc)) { say(a,"SELECT AN ACTIVE BARD"); return; }
    if (lore) {
        int type=pc->inventory[HAND_RIGHT];
        unsigned level=type==39 || type==43 || type==47 ? 1 : type==248 || type==250 ? 6 : type==252 ? 8 : 0;
        if (!level) { say(a,"LORE CANNOT READ THIS RIGHT-HAND ITEM"); return; }
        if (pc->identified & (1u<<HAND_RIGHT)) { say(a,"RIGHT-HAND ITEM ALREADY KNOWN"); return; }
        if (level>pc->levels[0]) { say(a,"SEEK A MORE EXPERIENCED BARD"); return; }
        campaign_set_item(pc,HAND_RIGHT,type,true);
        char name[41];
        campaign_item_name(&a->game,(unsigned)type,name);
        say(a,name);
        return;
    }
    uint64_t now=party->combat_tick;
    if (verse_active(party)) { say(a,"STEADY VERSE ALREADY ACTIVE"); return; }
    if (pc->verse_ready>now || pc->hand_ready[0]>now || pc->hand_ready[1]>now) {
        say(a,"WAIT FOR VOICE AND BOTH HANDS"); return;
    }
    pc->hand_ready[0]=pc->hand_ready[1]=now+18;
    pc->verse_until=now+VERSE_DURATION;
    pc->verse_ready=now+VERSE_COOLDOWN;
    say(a,"STEADY VERSE  +1 VS CONTACT PARALYSIS");
}

static void key_event(App *a, SDL_Window *window, SDL_Keycode key) {
    if (mist_playing(a) && key != SDLK_F10) {
        if (key == SDLK_SPACE || key == SDLK_RETURN || key == SDLK_ESCAPE) skip_mist(a);
        return;
    }
    if (key == SDLK_F10) a->running = false;
    else if (a->inventory_open && a->profile==PROFILE_ENHANCED && (a->meeting || key==SDLK_D))
        party_answer(a,key);
    else if (a->camp.active) {
        if (key==SDLK_Y && a->camp.poison_prompt) {
            a->camp.poison_ack=true;
            a->camp.poison_prompt=false;
        } else if (key==SDLK_ESCAPE || key==SDLK_B || key==SDLK_N) step_camp(a,window,true);
    }
    else if (a->campaign.active && a->view == MAP) chart_key(a,window,key);
    else if (key == SDLK_F8 && a->campaign.active) {
        bool to_classic = a->profile != PROFILE_CLASSIC;
        if (!select_profile(a, to_classic ? PROFILE_CLASSIC : PROFILE_ENHANCED)) {
            const char *why=equipment_transition(a);
            say(a,why ? why : "CANNOT ALLOCATE CLASSIC FRAME");
            return;
        }
        classic_cancel_items(a);
        classic_leave_relative(a, window);
        a->classic_pointer = (ClassicPointer){0};
        if (to_classic) {
            a->enhanced_capture = a->captured || a->inventory_resume_capture
                || a->spellbook_resume_capture || a->slots.resume_capture;
            a->inventory_resume_capture = a->spellbook_resume_capture = a->slots.resume_capture = false;
            capture(a, window, false);
        } else if (a->enhanced_capture) {
            if (a->inventory_open) a->inventory_resume_capture = true;
            else if (a->spellbook_open) a->spellbook_resume_capture = true;
            else if (a->slots.mode != SLOTS_CLOSED) a->slots.resume_capture = true;
            else if (a->view == EXPLORE && !a->help && a->dialogue.stage == DIALOGUE_CLOSED) capture(a, window, true);
            a->enhanced_capture = false;
        }
    }
    else if (key == SDLK_F6 && a->audio.enabled) {
        audio_mute_effects(&a->audio, !a->audio.effects_muted);
        say(a, a->audio.effects_muted ? "SOUND EFFECTS MUTED" : "SOUND EFFECTS ON");
    }
    else if (key == SDLK_F7 && a->audio.enabled) {
        a->audio.music_muted = !a->audio.music_muted;
        say(a, a->audio.music_muted ? "MUSIC MUTED" : "MUSIC ON");
    }
    else if (a->slots.mode != SLOTS_CLOSED) slot_key(a, window, key);
    else if (a->creation.stage != CREATION_CLOSED) creation_key(a, window, key);
    else if (a->dialogue.stage==DIALOGUE_SIGN) {
        if (key==SDLK_ESCAPE || key==SDLK_RETURN || key==SDLK_SPACE) a->dialogue=(Dialogue){0};
    }
    else if (a->dialogue.stage != DIALOGUE_CLOSED) {
        if (a->replacement_choice) {
            if (key == SDLK_ESCAPE) a->confirm_replace = a->replacement_choice = 0;
            else if (a->confirm_replace) {
                if (key==SDLK_Y) replace_companion(a,a->confirm_replace-1);
            }
            else if (key >= SDLK_1 && key <= SDLK_4) replace_companion(a,(unsigned)(key-SDLK_1));
            return;
        }
        if (key==SDLK_ESCAPE && village_reply(a)) finish_dialogue(a);
        else if (key == SDLK_ESCAPE && a->dialogue.party && a->dialogue.stage == DIALOGUE_MENU)
            leave_conversation(a);
        else if (key == SDLK_ESCAPE || key == SDLK_TAB) capture(a, window, false);
        else {
            TalkLayout t = talk_layout(a,false);
            Dialogue *d = &a->dialogue;
            if (key == SDLK_LEFT || key == SDLK_PAGEUP) {
                if (d->page) --d->page;
            } else if (key == SDLK_RIGHT || key == SDLK_PAGEDOWN || key == SDLK_RETURN || key == SDLK_SPACE) {
                if (d->page+1 < t.pages) ++d->page;
                else if (d->stage == DIALOGUE_REPLY && (key == SDLK_RETURN || key == SDLK_SPACE)) finish_dialogue(a);
            } else if (d->stage == DIALOGUE_MENU && key >= SDLK_1 && key <= SDLK_4 && t.choice[key-SDLK_1].h)
                choose_dialogue(a,key-SDLK_1);
        }
    }
    else if (a->spellbook_open) {
        if (key==SDLK_L && a->profile==PROFILE_CLASSIC && !a->pending_spell)
            a->planning=!a->planning;
        else if (a->planning && key==SDLK_ESCAPE) a->planning=false;
        else if (a->planning && (key<SDLK_1 || key>=SDLK_1+campaign_size(&a->campaign))) return;
        else if (key == SDLK_ESCAPE || key == SDLK_B) {
            if (a->pending_spell) a->pending_spell = 0;
            else close_spellbook(a, window);
        } else if (key == SDLK_TAB) a->spellbook_resume_capture = false;
        else if (key >= SDLK_1 && key < SDLK_1+campaign_size(&a->campaign)) {
            unsigned member = (unsigned)(key-SDLK_1);
            if (a->pending_spell) cast_on_member(a, window, member);
            else spellbook_member(a, member);
        } else if (!a->pending_spell) {
            if (key == SDLK_LEFT || key == SDLK_RIGHT) spellbook_tier(a, key == SDLK_LEFT ? -1 : 1);
            else if (key==SDLK_C) begin_camp(a);
            else if (key==SDLK_M || key==SDLK_E) wait_until(a,key==SDLK_M ? 6 : 21);
            else if (key == SDLK_R || key == SDLK_H) {
                rest_party(a,window,key==SDLK_H);
            }
        }
    }
    else if (a->pending_spell && (key == SDLK_ESCAPE || key == SDLK_TAB || key == SDLK_B)) {
        a->wand_slot=a->pending_spell=0;
        if (key == SDLK_TAB) capture(a, window, false);
        else if (key == SDLK_B) open_spellbook(a, window);
        else say(a, "SPELL CANCELLED");
    }
    else if (a->pending_spell) {
        if (key==SDLK_H && a->game.druid_mode && druid_party(&a->campaign)) say(a,"CANCEL CAST WITH ESC FIRST");
        return;
    }
    else if (a->inventory_open) {
        if (a->profile == PROFILE_CLASSIC && (key == SDLK_F5 || key == SDLK_F9)
            && !a->scene_enabled && (key == SDLK_F9 || save_available(a))) {
            classic_cancel_items(a);
            close_inventory(a, window);
            open_slots(a, window, key == SDLK_F5 ? SLOTS_SAVE : SLOTS_LOAD);
        } else if (a->profile == PROFILE_CLASSIC && key == SDLK_ESCAPE && !a->open_container && classic_holding(a)) {
            classic_cancel_items(a);
        } else if (a->open_container) {
            if (key == SDLK_I || key == SDLK_ESCAPE) a->open_container = 0;
            else if (a->profile==PROFILE_ENHANCED && campaign_size(&a->campaign)>INVENTORY_COLUMNS
                     && (key==SDLK_PAGEUP || key==SDLK_PAGEDOWN))
                a->inventory_member=key==SDLK_PAGEUP ? 0 : INVENTORY_COLUMNS;
            else if (key >= SDLK_1 && key <= SDLK_8) take_container_item(a, key - SDLK_1);
        } else if (key==SDLK_I && carry_tool(a) && key_area(a->level)) carry_to_lock(a,window);
        else if (key==SDLK_I && (a->profile==PROFILE_ENHANCED ||
                 (a->classic_items.active && lock_tool(&a->game,a->classic_items.item))))
            leave_with_item(a,window);
        else if (key == SDLK_I || key == SDLK_ESCAPE) close_inventory(a, window);
        else if (a->campaign.active) {
            if (key == SDLK_PAGEUP && campaign_size(&a->campaign) > INVENTORY_COLUMNS)
                a->inventory_member = 0;
            else if (key == SDLK_PAGEDOWN && campaign_size(&a->campaign) > INVENTORY_COLUMNS)
                a->inventory_member = INVENTORY_COLUMNS;
            else if (key >= SDLK_1 && key <= SDLK_3) open_pack_container(a, key - SDLK_1);
            else if ((key==SDLK_RETURN || key==SDLK_KP_ENTER) && !classic_holding(a) && !a->campaign.cursor_item) {
                int member=a->item_selected ? (int)a->selected_member : inventory_member_at(a,a->inventory_mouse_x*HUD_SCALE);
                if (member<0 || (a->character_sheets & (1u<<member))) return;
                const CampaignMember *pc=&a->campaign.party[member];
                int slot=a->item_selected ? (int)a->selected_slot : inventory_slot_at(pc,
                    (int)a->inventory_mouse_x%INVENTORY_PANEL_WIDTH,(int)a->inventory_mouse_y);
                int index=slot<0 ? -1 : campaign_container_index(&a->game,pc->inventory[slot]);
                if (index>=0 && pc->hp>0) open_pack_container(a,(unsigned)index);
            }
            else if (key == SDLK_K && key_area(a->level) && !a->campaign.cursor_item) {
                /* Commit the selected pack item to the existing saved cursor. */
                if (a->classic_items.active && !a->classic_pointer.item && a->classic_items.item >= 0) {
                    int item = a->classic_items.item;
                    bool known = a->classic_items.identified;
                    if (classic_commit_items(a)) {
                        a->campaign.cursor_item = (unsigned)item+1;
                        a->campaign.cursor_identified = known;
                    }
                } else if (a->item_selected) {
                    int item = -1;
                    bool known = false;
                    CampaignMember *pc = &a->campaign.party[a->selected_member];
                    if (campaign_cursor_exchange(&a->game,pc,a->selected_slot,&item,&known) && item >= 0) {
                        a->campaign.cursor_item = (unsigned)item+1;
                        a->campaign.cursor_identified = known;
                        a->item_selected = false;
                    }
                }
            }
            else if (key == SDLK_G) drop_campaign_item(a);
            else if (key == SDLK_U || key == SDLK_Z || key == SDLK_X) use_inventory_hand(a,window,key);
            else if (key == SDLK_O) reorder_slots(a,0,1);
            else if (key >= SDLK_F1 && key <= SDLK_F4 && campaign_size(&a->campaign) > CAMPAIGN_FOUNDERS)
                reorder_slots(a,a->inventory_member,(unsigned)(key-SDLK_F1));
            else if (key == SDLK_C) {
                classic_cancel_items(a);
                a->character_sheets ^= 1u << a->inventory_member;
                a->item_selected = false;
            }
            else if (key == SDLK_TAB) a->inventory_resume_capture = false;
        }
        else if (key == SDLK_UP && a->inventory_slot) --a->inventory_slot;
        else if (key == SDLK_DOWN && a->inventory_slot+1 < a->scene.inventory_count) ++a->inventory_slot;
        else if (key == SDLK_G) drop_item(a);
    }
    else if (a->game.druid_mode && a->campaign.active && a->view==EXPLORE && !a->help && druid_party(&a->campaign) &&
             (key==SDLK_H || key==SDLK_K || (a->shape_menu && key>=SDLK_1 && key<=SDLK_5)))
        keeper_action(a,key==SDLK_H ? 0 : key==SDLK_K ? 6 : (unsigned)(key-SDLK_1+1));
    else if (a->game.bard_mode && a->campaign.active && bard_party(&a->campaign) && a->view==EXPLORE &&
             !a->help && !a->pending_spell && (key==SDLK_N || key==SDLK_Y)) minstrel_action(a,key==SDLK_N);
    else if (key == SDLK_F5 || key == SDLK_F9) {
        if (!a->scene_enabled && (key == SDLK_F9 || save_available(a)))
            open_slots(a, window, key == SDLK_F5 ? SLOTS_SAVE : SLOTS_LOAD);
        else say(a, "SAVE AND LOAD ARE AVAILABLE IN THE CAMPAIGN");
    }
    else if (a->campaign.active && a->view == EXPLORE && !a->help && !classic_holding(a) && key == SDLK_G)
        classic_toggle_steps(a);
    else if (a->campaign.active && a->view == EXPLORE && !a->help && key == SDLK_B)
        open_spellbook(a, window);
    else if (a->campaign.active && a->view == EXPLORE && !a->help
             && (key == SDLK_SPACE || key == SDLK_Z || key == SDLK_X)) {
        if (classic_holding(a)) return;
        int hand = key == SDLK_SPACE ? ATTACK_AUTO : (int)(PARTY_HANDS*a->inventory_member)+(key == SDLK_X);
        classic_attack(a,window,hand);
    }
    else if (a->campaign.active && a->view == EXPLORE && !a->help && key == SDLK_F) {
        CrosshairTarget aim = crosshair_target(a);
        if (aim.sprite.kind == SCENE_HIT_ORIGINAL && a->map.placements[aim.sprite.index].player_drop)
            pickup_camp_at(a, aim.sprite.index);
        else if (opening_encounter(a) && (campaign_ready(&a->campaign) || target_opening_loot(a) >= 0))
            pickup_opening(a);
        else if (aim.sprite.kind == SCENE_HIT_ORIGINAL && camp_ground_type(a, aim.sprite.index) >= 0)
            pickup_camp_at(a, aim.sprite.index);
        else {
            int target = target_dropped_item(a);
            if (target >= 0) pickup_camp_at(a, (unsigned)target);
            else if (a->scene_enabled) pickup_item(a);
            else say(a, "NO ITEM IN REACH");
        }
    }
    else if (a->scene_enabled && a->view == EXPLORE && !a->help && key == SDLK_F) pickup_item(a);
    else if ((a->scene_enabled || a->campaign.active) && a->view == EXPLORE && !a->help && key == SDLK_I) {
        open_inventory(a, window, a->inventory_member);
    }
    else if (key == SDLK_E) {
        const GdCellEvent *wall_switch = NULL;
        if (a->campaign.active && a->view == EXPLORE && !a->help) {
            CrosshairTarget aim=crosshair_target(a);
            if (read_herald(a,aim.sign)) return;
            wall_switch=center_control(a,aim);
            if (!wall_switch && aim.door<0 && !aim.sign && aim.sprite.kind==SCENE_HIT_ORIGINAL
                && greet_villager(a,window,aim.sprite.index)) return;
        }
        if (wall_switch) interact_wall_switch(a, wall_switch);
        else interact_door(a);
    }
    else if (key == SDLK_F1) {
        classic_cancel_items(a);
        classic_leave_relative(a, window);
        a->help = !a->help;
        capture(a, window, false);
    }
    else if (key == SDLK_ESCAPE) { capture(a, window, false); a->help = false; }
    else if (key == SDLK_TAB) {
        /* Prefer the item pointer on pickup. An explicit Tab still lets
           keyboard players aim, move and use E without stowing the key. */
        bool aim = !a->captured && a->view == EXPLORE && !a->help;
        if (a->profile==PROFILE_ENHANCED && a->campaign.cursor_item) {
            a->carry_aim_item=aim ? a->campaign.cursor_item : 0;
            a->carry_resume_capture=false;
        }
        capture(a,window,aim);
    }
    else if (a->campaign.active && (key == SDLK_M || key == SDLK_2)) {
        if (!a->pending_spell && !classic_holding(a)) open_chart(a,window);
    }
    else if (key == SDLK_1 || key == SDLK_2 || key == SDLK_3) {
        classic_cancel_items(a);
        classic_leave_relative(a, window);
        a->view = key == SDLK_1 ? EXPLORE : key == SDLK_2 ? MAP : ART;
        capture(a, window, false);
    } else if (key == SDLK_M) a->minimap = !a->minimap;
    else if (key == SDLK_P) a->palette = (a->palette+1) % a->game.palette_count;
    else if (key == SDLK_R && !a->campaign.active) { a->pitch = 0; spawn(a); spawn_at_manual_door(a); }
    else if (key == SDLK_LEFTBRACKET || key == SDLK_RIGHTBRACKET) {
        int step = key == SDLK_LEFTBRACKET ? -1 : 1;
        if (a->view == ART) {
            a->image = (a->image+a->game.image_count+step) % a->game.image_count;
            load_art(a);
        } else if (!a->campaign.active) {
            unsigned next = (a->level+a->game.levels.count+step) % a->game.levels.count;
            if (!load_level(a, next)) a->running = false;
        }
    }
}

#ifdef STRAHD_LOCAL_GAME_DATA
#define STRINGIFY_PATH(path) #path
#define EXPAND_PATH(path) STRINGIFY_PATH(path)
#define LOCAL_GAME_DATA EXPAND_PATH(STRAHD_LOCAL_GAME_DATA)
#endif

static bool open_data(GameData *game, const char *directory, const char *original) {
    return gd_open_with_original(game, directory, original ? original : directory);
}

static bool find_data(GameData *game, const char *specified, const char *original, const char *base) {
    if (specified) return open_data(game, specified, original);
    char candidate[8192];
    const char *suffixes[] = {
        "game-data",
        base && strstr(base, ".app/Contents/Resources/") ? "../../../game-data" : NULL,
#ifdef STRAHD_LOCAL_GAME_DATA
        "../../../../../" LOCAL_GAME_DATA, "../../../../" LOCAL_GAME_DATA,
        "../../" LOCAL_GAME_DATA, "../" LOCAL_GAME_DATA,
#endif
    };
    for (unsigned i = 0; i < sizeof(suffixes)/sizeof(suffixes[0]); ++i) {
        if (!suffixes[i]) continue;
        int length = snprintf(candidate, sizeof(candidate), "%s%s", base ? base : "./", suffixes[i]);
        if (length < 0 || (size_t)length >= sizeof(candidate)) continue;
        if (open_data(game, candidate, original)) return true;
        gd_close(game);
    }
#ifdef STRAHD_LOCAL_GAME_DATA
    if (open_data(game, LOCAL_GAME_DATA, original)) return true;
    gd_close(game);
#endif
    return open_data(game, "game-data", original);
}

static void release_session(App *a) {
    for (unsigned i=0;i<12;++i) free(a->map_art[i]);
    free(a->map_font.pixels);
    a->talk_sound.active = false;
    for (unsigned i = 0; i < 4; ++i) free(a->talk.panel[i]);
    free(a->talk.portrait);
    free(a->talk.glyphs);
    free(a->tome_page);
    free(a->eyepatch);
    free(a->herald);
    free(a->village_sign);
    free(a->inn_sign);
    free(a->warehouse_sign);
    free(a->mist_image);
    for (int i = 0; i < 3; ++i) free(a->notice_art[i]);
    free(a->surface_depth);
    stop_forest(a->forest);
#ifdef MIST_METAL
    metal_sprites_close(a->gpu);
#endif
    free(a->scene_workspace.storage);
    free(a->model);
    free(a->outdoor);
    free(a->woodland);
    free(a->luna);
    free(a->art); free(a->sky); free(a->wall_depth); free(a->roofs);
    if (a->soil) free(a->soil->stone);
    free(a->soil);
    free_adventure(a);
    scene_free(&a->scene);
    inventory_art_free(&a->inventory_art);
    for (unsigned i = 0; i < SPELL_BOOKS; ++i) {
        for (unsigned j = 0; j < 2; ++j) free(a->magic_art[i][j].pixels);
        free(a->magic_tabs[i].pixels);
    }
    for (unsigned i = 0; i < 2; ++i)
        for (unsigned j = 0; j < 2; ++j) free(a->creation.backgrounds[i][j].pixels);
    for (unsigned i = 0; i < 62; ++i) free(a->creation.cards[i].pixels);
    for (unsigned i = 0; i < 2*PORTRAIT_SEX_STRIDE; ++i) free(a->creation.portraits[i].pixels);
}

static void cleanup(App *a) {
    dos_release(&a->dos);
    audio_close(&a->audio);
    release_session(a);
    if (a->walls) for (unsigned i = 0; i < a->game.resources[4].count; ++i) free(a->walls[i].pixels);
    free(a->walls); free(a->frame); free(a->classic_frame); free(a->classic_font.pixels);
    free(a->classic_cursor.pixels);
    gd_close(&a->game);
}

typedef enum {
    APPLICATION_INTRO, APPLICATION_MENU, APPLICATION_CREATE, APPLICATION_QUICK, APPLICATION_CUSTOM,
    APPLICATION_LOAD, APPLICATION_RESUMED, APPLICATION_SETTINGS, APPLICATION_EXIT
} ApplicationState;

typedef struct {
    ApplicationState state;
    MainMenu menu;
    MenuChoice selected;
    const char *rom_dir, *library, *notice;
    MusicBackend requested;
    SetupPreferences *preferences;
    char music_error[192];
    bool replay, confirm_return, quit_after_confirm, resume_capture;
    unsigned setting, book_row;
    bool book_open;
    const char *profile_status;
    uint64_t menu_started;
} ApplicationFlow;

enum { TITLE_MUSIC = 44, SETTINGS_TOP = 95, SETTINGS_LINE = 18 };
enum { MUSIC_SWITCH, MUSIC_LEVEL, EFFECTS_SWITCH, EFFECTS_LEVEL, BACKEND, EXPERIENCE,
       RESTORE_DEFAULTS, SAVE_DEFAULTS, FRAME_STATS, IDENTIFY_SCOPE, PLANE_MODE, ARCHERY_MODE, WEAPON_MODE, PURSUIT_MODE, MULTICLASS_MODE, SAVES_MODE, COMPANION_MODE, ARMOUR_DISPLAY, THIEF_MODE, LOCKPICKING_MODE, WARRIOR_MODE, EQUIPMENT_MODE, SETTINGS_BACK, SETTINGS_ROWS, GAMEPLAY_OPTIONS=SETTINGS_ROWS };

static void reset_session(App *a, SDL_Window *window) {
    capture(a, window, false);
    if (window && SDL_TextInputActive(window)) SDL_StopTextInput(window);
    a->audio.bell.remaining=0;
    audio_stop(&a->audio);
    release_session(a);
    free(a->classic_font.pixels);
    App fresh = {.party_identify=a->party_identify, .improved_plane=a->improved_plane,
        .improved_archery=a->improved_archery, .improved_weapons=a->improved_weapons,
        .improved_pursuit=a->improved_pursuit, .ascending_ac=a->ascending_ac,
        .improved_multiclass=a->improved_multiclass, .improved_saves=a->improved_saves, .improved_companions=a->improved_companions,
        .expanded_thief=a->expanded_thief, .improved_lockpicking=a->improved_lockpicking, .expanded_warrior=a->expanded_warrior, .improved_equipment=a->improved_equipment,
        .dos=a->dos, .display_accelerated = a->display_accelerated, .stats = {.enabled = a->stats.enabled}, .dialogue_style = a->dialogue_style, .graphics = a->graphics, .developer = a->developer, .game = a->game, .audio = a->audio, .walls = a->walls, .frame = a->frame,
                 .classic_continuous = a->classic_continuous, .enhanced_grid = a->enhanced_grid,
                 .classic_travel = {.discrete = a->classic_travel.discrete},
                 .old_ways = a->old_ways, .profile = a->profile, .classic_frame = a->classic_frame, .classic_cursor = a->classic_cursor,
                 .view = EXPLORE, .running = true, .no_hud = a->no_hud, .image = a->image,
                 .invert_mouse_y = a->invert_mouse_y, .mouse_sensitivity = a->mouse_sensitivity,
                 .hide_original_entities = a->hide_original_entities};
    memcpy(fresh.save_path, a->save_path, sizeof(fresh.save_path));
    memcpy(fresh.settings_path, a->settings_path, sizeof(fresh.settings_path));
    *a = fresh;
}

static void enter_menu(App *a, ApplicationFlow *flow, bool animate) {
    flow->state = APPLICATION_MENU;
    flow->selected = MENU_NONE;
    flow->menu_started = animate ? SDL_GetTicksNS() : 0;
    flow->confirm_return = false;
    audio_select_music(&a->audio, &a->game, TITLE_MUSIC);
}

static void menu_choice(App *a, ApplicationFlow *flow, SDL_Window *window, MenuChoice choice, uint32_t seed) {
    flow->notice = NULL;
    switch (choice) {
    case MENU_REPLAY:
        flow->state = APPLICATION_INTRO;
        flow->replay = true;
        break;
    case MENU_CONTINUE:
        open_slots(a, window, SLOTS_LOAD);
        flow->state = APPLICATION_LOAD;
        break;
    case MENU_CREATE:
        init_creation(a, seed);
        if (!prepare_cards(a)) {
            reset_session(a, window);
            enter_menu(a, flow, false);
            flow->notice = "Creation art unavailable. Check RES7 and T.";
        } else flow->state = APPLICATION_CREATE;
        break;
    case MENU_QUICK:
        if (start_campaign(a, seed)) {
            flow->state = APPLICATION_QUICK;
            opening_reply(a,opening_line(&a->campaign,false));
        }
        else {
            fprintf(stderr, "Cannot start Quick Start: %s\n", a->game.error);
            reset_session(a, window);
            enter_menu(a, flow, false);
            flow->notice = "Quick Start failed";
        }
        break;
    case MENU_SETTINGS:
        flow->book_open = false;
        flow->setting = 0;
        flow->profile_status = NULL;
        flow->state = APPLICATION_SETTINGS;
        break;
    case MENU_QUIT:
        flow->state = APPLICATION_EXIT;
        break;
    default: break;
    }
}

static const char *backend_name(MusicBackend backend) {
    static const char *names[] = {"ADLIB", "ROLAND MT-32", "ROLAND CM-32L"};
    return names[backend];
}

static unsigned adjust_volume(unsigned value, int direction) {
    int adjusted = (int)value+10*direction;
    return adjusted < 0 ? 0u : adjusted > 100 ? 100u : (unsigned)adjusted;
}

static bool save_defaults(App *a, ApplicationFlow *flow) {
    AudioDefaults audio = {a->audio.music_volume, a->audio.effects_volume,
                           a->audio.music_muted, a->audio.effects_muted, true};
    SetupPreferences next = flow->preferences ? *flow->preferences : (SetupPreferences){0};
    next.profile = a->profile;
    next.audio = audio;
    next.graphics = a->graphics;
    next.party_identify=a->party_identify;
    next.improved_plane=a->improved_plane;
    next.improved_archery=a->improved_archery;
    next.improved_weapons=a->improved_weapons;
    next.improved_pursuit=a->improved_pursuit;
    next.ascending_ac=a->ascending_ac;
    next.improved_multiclass=a->improved_multiclass;
    next.improved_saves=a->improved_saves;
    next.improved_companions=a->improved_companions;
    next.expanded_thief=a->expanded_thief;
    next.improved_lockpicking=a->improved_lockpicking;
    next.expanded_warrior=a->expanded_warrior;
    next.improved_equipment=a->improved_equipment;
    if (!flow->preferences) return player_preferences_write(a->settings_path,a->game.directory,&next);
    /* Retain installation, ROM paths and backend from setup, including under CLI overrides. */
    if (!setup_preferences_write(a->settings_path, &next)) return false;
    *flow->preferences = next;
    return true;
}

static void change_setting(App *a, ApplicationFlow *flow, int direction) {
    flow->profile_status = NULL;
    switch (flow->setting) {
    case MUSIC_SWITCH: a->audio.music_muted = !a->audio.music_muted; break;
    case MUSIC_LEVEL: a->audio.music_volume = adjust_volume(a->audio.music_volume, direction); break;
    case EFFECTS_SWITCH: audio_mute_effects(&a->audio, !a->audio.effects_muted); break;
    case EFFECTS_LEVEL: a->audio.effects_volume = adjust_volume(a->audio.effects_volume, direction); break;
    case BACKEND:
        if (a->pause.options) {
            a->pause.graphics_open = a->profile == PROFILE_ENHANCED;
            gx_begin(&a->pause.editor,a->graphics,NULL);
            a->pause.editor.setup=false;
            break;
        }
        flow->requested = (MusicBackend)((flow->requested+3+direction)%3);
        flow->music_error[0] = 0;
        audio_configure_music(&a->audio, &a->game, flow->requested, flow->rom_dir, flow->library,
                              flow->music_error, sizeof(flow->music_error));
        audio_select_music(&a->audio, &a->game, TITLE_MUSIC);
        break;
    case SAVES_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->improved_saves=!a->improved_saves;
            apply_weapon_options(a);
        }
        break;
    case MULTICLASS_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->improved_multiclass=!a->improved_multiclass;
            apply_weapon_options(a);
        }
        break;
    case COMPANION_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->improved_companions=!a->improved_companions;
            apply_weapon_options(a);
        }
        break;
    case THIEF_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->expanded_thief=!a->expanded_thief;
            apply_weapon_options(a);
        }
        break;
    case LOCKPICKING_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->improved_lockpicking=!a->improved_lockpicking;
            apply_weapon_options(a);
        }
        break;
    case WARRIOR_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->expanded_warrior=(a->game.expanded_warrior+(direction<0 ? 2 : 1))%3;
            apply_weapon_options(a);
        }
        break;
    case EQUIPMENT_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            if (a->improved_equipment && (flow->profile_status=gp_original_error(&a->campaign))) break;
            a->improved_equipment=!a->improved_equipment;
            apply_weapon_options(a);
        }
        break;
    case ARMOUR_DISPLAY:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD)
            a->ascending_ac=!a->ascending_ac;
        break;
    case PURSUIT_MODE:
        if (a->profile==PROFILE_ENHANCED && a->game.game_id==GD_STRAHD) {
            a->improved_pursuit=!a->improved_pursuit;
            hunt_reset(a);
        }
        break;
    case ARCHERY_MODE:
    case WEAPON_MODE:
        if (a->profile!=PROFILE_ENHANCED || a->game.game_id!=GD_STRAHD) break;
        if (flow->setting==ARCHERY_MODE) a->improved_archery=!a->improved_archery;
        else a->improved_weapons=!a->improved_weapons;
        apply_weapon_options(a);
        break;
    case PLANE_MODE:
        a->improved_plane=!a->improved_plane;
        break;
    case IDENTIFY_SCOPE:
        a->party_identify=!a->party_identify;
        break;
    case FRAME_STATS:
        a->stats = (FrameStats){.enabled = !a->stats.enabled};
        break;
    case RESTORE_DEFAULTS:
    case EXPERIENCE: {
        ExperienceProfile next = flow->setting == RESTORE_DEFAULTS || a->profile == PROFILE_CLASSIC
                               ? PROFILE_ENHANCED : PROFILE_CLASSIC;
        if ((next==PROFILE_CLASSIC || flow->setting==RESTORE_DEFAULTS)
            && (flow->profile_status=next==PROFILE_CLASSIC ? equipment_transition(a) :
                a->game.game_id==GD_STRAHD ? gp_original_error(&a->campaign) : NULL)) break;
        if (!select_profile(a, next)) {
            flow->profile_status = "CLASSIC FRAME COULD NOT BE ALLOCATED";
            break;
        }
        if (a->pause.options) {
            classic_cancel_items(a);
            a->classic_pointer = (ClassicPointer){0};
            a->classic_travel.relative = false;
            a->enhanced_capture = a->pause.restore_relative = a->pause.restore_capture = false;
        }
        if (flow->setting == RESTORE_DEFAULTS) {
            a->stats = (FrameStats){0};
            a->party_identify=false;
            a->improved_plane=false;
            a->improved_archery=a->improved_weapons=a->improved_pursuit=false;
            a->ascending_ac=a->improved_multiclass=a->improved_saves=a->improved_companions=a->expanded_thief=false;
            a->improved_lockpicking=false;
            a->expanded_warrior=false;
            a->improved_equipment=false;
            hunt_reset(a);
            apply_weapon_options(a);
            a->classic_continuous=!a->dos.bytes[DOS_STEP];
            a->enhanced_grid = a->classic_travel.discrete = false;
            a->graphics = (GraphicsSettings){0};
            a->audio.music_volume = a->audio.effects_volume = 100;
            a->audio.music_muted = false;
            audio_mute_effects(&a->audio, false);
        }
        break;
    }
    case SAVE_DEFAULTS:
        flow->profile_status = save_defaults(a, flow) ? "DEFAULTS SAVED"
            : "COULD NOT SAVE DEFAULTS. SESSION ONLY. CHECK SETTINGS DIRECTORY";
        break;
    case SETTINGS_BACK:
        if (a->pause.options) {
            a->pause.options = false;
            a->pause.transition = true;
        } else enter_menu(a, flow, false);
        break;
    }
}

#include "gameplay_menu.h"

/* Enhanced reuses the backend row, which can only change at the title. */
static bool graphics_menu(const App *a) {
    return a->profile==PROFILE_ENHANCED && a->pause.options;
}

static void game_fill(void *a,int x,int y,int width,int height,uint32_t c) {
    box(a,x,y,width,height,c);
}

static void game_label(void *a,int x,int y,const char *s,int scale,uint32_t c) {
    label(a,x,y,s,scale,c);
}

static void graphics_event(App *a,ApplicationFlow *flow,SDL_Renderer *renderer,SDL_Event event) {
    if(gx_event(&a->pause.editor,&a->graphics,renderer,event)) {
        a->pause.graphics_open=false;
        flow->profile_status=NULL;
    }
}

static void render_settings(App *a, const ApplicationFlow *flow) {
    if (dos_menu(a)) { dos_draw(a); return; }
    const uint32_t ink = 0xffe6d4b8u;
    if (graphics_menu(a) && a->pause.graphics_open) { gx_draw(&a->pause.editor,a,game_fill,game_label); return; }
    bool enhanced=has_handbook(a);
    if (enhanced && flow->book_open) { book_draw(a,flow); return; }
    char backend[80], music[30], effects[30], experience[36];
    snprintf(backend, sizeof(backend), "BACKEND: %s", backend_name(flow->requested));
    snprintf(music, sizeof(music), "MUSIC VOLUME: %u PERCENT", a->audio.music_volume);
    snprintf(effects, sizeof(effects), "EFFECTS VOLUME: %u PERCENT", a->audio.effects_volume);
    snprintf(experience, sizeof(experience), "EXPERIENCE: %s", profile_name(a->profile));
    const char *rows[] = {a->audio.music_muted ? "MUSIC: OFF" : "MUSIC: ON", music,
        a->audio.effects_muted ? "EFFECTS: OFF" : "EFFECTS: ON", effects, graphics_menu(a) ? "GRAPHICS" : backend, experience,
        "RESTORE DEFAULTS", "SAVE DEFAULTS", a->stats.enabled ? "FPS / FRAME STATS: ON" : "FPS / FRAME STATS: OFF",
        a->party_identify ? "IMPROVED IDENTIFY: PARTY AND BAGS" : "IMPROVED IDENTIFY: CASTER ONLY",
        a->improved_plane ? "NEGATIVE PLANE PROTECTION: IMPROVED" : "NEGATIVE PLANE PROTECTION: ORIGINAL",
        a->game.improved_archery ? "IMPROVED ARCHERY: IMPROVED" : "IMPROVED ARCHERY: ORIGINAL",
        a->game.improved_weapons ? "IMPROVED MAGICAL WEAPONS: IMPROVED" : "IMPROVED MAGICAL WEAPONS: ORIGINAL",
        hunt_enabled(a) ? "IMPROVED ENEMY PURSUIT: IMPROVED" : "IMPROVED ENEMY PURSUIT: ORIGINAL",
        a->game.improved_multiclass ? "IMPROVED MULTICLASS PROGRESSION: IMPROVED" :
            a->profile==PROFILE_ENHANCED ? "IMPROVED MULTICLASS PROGRESSION: ORIGINAL" : "MULTICLASS PROGRESSION: ORIGINAL",
        a->game.improved_saves ? "MULTICLASS SAVING THROWS: IMPROVED" :
            a->profile==PROFILE_ENHANCED ? "MULTICLASS SAVING THROWS: ORIGINAL" : "MULTICLASS SAVES: ORIGINAL",
        a->game.improved_companions ? "COMPANION PROGRESSION: IMPROVED" : "COMPANION PROGRESSION: ORIGINAL",
        ascending_display(a) ? "ARMOUR CLASS DISPLAY: ASCENDING" : "ARMOUR CLASS DISPLAY: ORIGINAL",
        a->game.expanded_thief ? "EXPANDED THIEF ABILITIES: ON" :
            a->profile==PROFILE_ENHANCED ? "EXPANDED THIEF ABILITIES: ORIGINAL" : "THIEF ABILITIES: ORIGINAL",
        a->game.improved_lockpicking ? "IMPROVED LOCKPICKING: IMPROVED" :
            a->profile==PROFILE_ENHANCED ? "IMPROVED LOCKPICKING: ORIGINAL" : "LOCKPICKING: ORIGINAL",
        a->game.expanded_warrior==WARRIOR_REVISED ? "EXPANDED WARRIOR ABILITIES: REVISED" :
        a->game.expanded_warrior ? "EXPANDED WARRIOR ABILITIES: ON" :
            a->profile==PROFILE_ENHANCED ? "EXPANDED WARRIOR ABILITIES: ORIGINAL" : "WARRIOR ABILITIES: ORIGINAL",
        a->game.improved_equipment ? "IMPROVED MULTICLASS EQUIPMENT: IMPROVED" :
            a->profile==PROFILE_ENHANCED ? "IMPROVED MULTICLASS EQUIPMENT: ORIGINAL" : "MULTICLASS EQUIPMENT: ORIGINAL",
        "BACK", "GAMEPLAY OPTIONS"};
    box(a, 0, 0, SCREEN_W, SCREEN_H, 0xff261e21u);
    label(a, SLOT_LEFT, 34, a->pause.options ? "ADVENTURE OPTIONS" : "SETTINGS", 3, ink);
    if (enhanced)
        reading(a,SLOT_LEFT,65,SLOT_WIDTH,18,0,flow->setting==GAMEPLAY_OPTIONS ?
            "Combat, characters and adventuring rules for this session." :
            "Save Defaults keeps your settings for future adventures.",ink);
    else if (flow->setting==SAVES_MODE)
        label(a,SLOT_LEFT,72,a->game.improved_saves ?
            "USE THE BEST CLASS SAVE FOR EACH TYPE OF THREAT." :
            "USE THE FIRST LISTED CLASS FOR ALL SAVING THROWS.",1,ink);
    else if (flow->setting==MULTICLASS_MODE)
        label(a,SLOT_LEFT,72,a->game.improved_multiclass ?
            "USE YOUR BEST CLASS FOR ATTACKS. OTHER LEVEL BENEFITS STAY THE SAME." :
            "YOUR HIGHEST LEVEL SETS ATTACKS. THE FIRST CLASS WINS TIES.",1,ink);
    else if (flow->setting==COMPANION_MODE)
        label(a,SLOT_LEFT,72,a->game.improved_companions ?
            "DISMISSED COMPANIONS EARN A FULL SHARE. YOUR PARTY KEEPS ITS XP." :
            "DISMISSED COMPANIONS EARN NO EXPERIENCE WHILE AWAY.",1,ink);
    else if (flow->setting==THIEF_MODE)
        label(a,SLOT_LEFT,72,a->profile==PROFILE_ENHANCED ?
            "T OR RIGHT-CLICK A PORTRAIT TO INSPECT THE FLOOR AHEAD. COSTS ONE SECOND." :
            "ENHANCED ONLY. CLASSIC KEEPS ORIGINAL THIEF ABILITIES.",1,ink);
    else if (flow->setting==LOCKPICKING_MODE)
        label(a,SLOT_LEFT,72,a->profile==PROFILE_ENHANCED ?
            "PICKS ONLY. IMPROVED IS HARDER BELOW THIEF LEVEL 6, EQUAL AT 6, EASIER ABOVE." :
            "ENHANCED ONLY. CLASSIC USES ORIGINAL LOCKPICKING.",1,ink);
    else if (flow->setting==WARRIOR_MODE)
        label(a,SLOT_LEFT,72,a->profile!=PROFILE_ENHANCED ? "ENHANCED ONLY. CLASSIC USES ORIGINAL WARRIOR ABILITIES." :
            a->game.expanded_warrior==WARRIOR_REVISED ?
            "L7 HIT +1 SINGLE FIGHTER OR LIGHT RANGER LEFT PAIR. PALADIN CONTACT POISON SAVE +1." :
            "LEVEL 7 HIT +1: FIGHTER SINGLE PLAIN WEAPON, LIGHT RANGER LEFT OF TWO PLAIN DAGGERS.",1,ink);
    else if (flow->setting==EQUIPMENT_MODE)
        label(a,SLOT_LEFT,72,a->profile!=PROFILE_ENHANCED ? "ENHANCED ONLY. CLASSIC USES ORIGINAL EQUIPMENT." :
            "FIGHTER/THIEVES CAN WEAR HEAVY ARMOUR. LOCK PICKS STILL WORK. REMOVE BEFORE CLASSIC.",1,ink);
    else if (flow->setting==ARMOUR_DISPLAY)
        label(a,SLOT_LEFT,72,a->profile!=PROFILE_ENHANCED ? "CLASSIC ALWAYS USES ORIGINAL ARMOUR CLASS AND THAC0." :
            ascending_display(a) ? "HIGHER AC AND ATTACK BONUSES ARE BETTER. COMBAT RULES ARE UNCHANGED." :
            "TRADITIONAL ARMOUR CLASS AND THAC0. LOWER VALUES ARE BETTER.",1,ink);
    else if (flow->setting==PURSUIT_MODE)
        label(a,SLOT_LEFT,72,a->profile==PROFILE_ENHANCED ?
            "FOES DETOUR AROUND OBSTACLES AND BRIEFLY SEEK YOUR LAST SEEN POSITION." :
            "ENHANCED ONLY. CLASSIC USES ORIGINAL PURSUIT.",1,ink);
    else if (flow->setting==ARCHERY_MODE || flow->setting==WEAPON_MODE)
        label(a,SLOT_LEFT,72,a->profile!=PROFILE_ENHANCED ? "ENHANCED ONLY. CLASSIC USES ORIGINAL COMBAT." :
            flow->setting==ARCHERY_MODE ? "BOW SHOTS DEAL 1D6 PLUS ARROW MAGIC. LOOSE ARROWS DO NOT." :
            "MAGIC IMPROVES MELEE ACCURACY AND DAMAGE. THROWS KEEP ORIGINAL DAMAGE.",1,ink);
    else if (flow->setting==PLANE_MODE)
        label(a,SLOT_LEFT,72,a->improved_plane ? "NEW CASTS BLOCK LEVEL DRAIN FOR 6 MINUTES. ONE RETURN HIT."
                                              : "NEXT UNDEAD HIT SPENDS THE WARD, EVEN WITHOUT DRAIN.",1,ink);
    else if (a->profile==PROFILE_ENHANCED) reading(a,SLOT_LEFT,65,SLOT_WIDTH,18,0,"Save Defaults keeps your settings for future adventures.",ink);
    else label(a, SLOT_LEFT, 72, "SAVE DEFAULTS KEEPS SETTINGS FOR FUTURE ADVENTURES", 1, ink);
    unsigned count=enhanced ? SDL_arraysize(enhanced_order) : SETTINGS_ROWS;
    int pitch=enhanced ? HANDBOOK_PITCH : SETTINGS_LINE;
    for (unsigned row=0;row<count;++row) {
        unsigned i=enhanced ? enhanced_order[row] : row;
        int y=SETTINGS_TOP+(int)row*pitch;
        box(a, SLOT_LEFT, y, SLOT_WIDTH, enhanced ? pitch-4 : SETTINGS_LINE-2, i == flow->setting ? 0xff675032u : 0xff3a3028u);
        if (enhanced) y+=7;
        bool combat=i==ARCHERY_MODE || i==WEAPON_MODE || i==PURSUIT_MODE || i==MULTICLASS_MODE || i==SAVES_MODE || i==COMPANION_MODE || i==ARMOUR_DISPLAY || i==THIEF_MODE || i==LOCKPICKING_MODE || i==WARRIOR_MODE || i==EQUIPMENT_MODE;
        bool locked = combat ? a->profile!=PROFILE_ENHANCED : i == BACKEND && a->pause.options && !graphics_menu(a);
        label(a, SLOT_LEFT+12, y+1, rows[i], 2, locked ? 0xffaa9992u : ink);
        if (i == GAMEPLAY_OPTIONS || (i==BACKEND && graphics_menu(a)))
            label(a,SLOT_LEFT+SLOT_WIDTH-62,y+1,"...",2,0xffffcc83u);
        else if (i == FRAME_STATS) label(a, SLOT_LEFT+SLOT_WIDTH-106, y+5, "SESSION ONLY", 1, 0xffd7c49fu);
        else if (locked) label(a, SLOT_LEFT+SLOT_WIDTH-130, y+5, combat ? "ENHANCED ONLY" : "CHANGE AT TITLE", 1, ink);
        else if (i == MUSIC_LEVEL || i == EFFECTS_LEVEL || (i == BACKEND && !a->pause.options)) {
            int left = SLOT_LEFT+SLOT_WIDTH-130;
            box(a, left, y+(enhanced ? -3 : 1), 60, enhanced ? 22 : SETTINGS_LINE-4, 0xff241e1bu);
            box(a, left+65, y+(enhanced ? -3 : 1), 60, enhanced ? 22 : SETTINGS_LINE-4, 0xff241e1bu);
            label(a, left+(i == BACKEND ? 7 : 25), y+1, i == BACKEND ? "PREV" : "-", 2, ink);
            label(a, left+(i == BACKEND ? 72 : 90), y+1, i == BACKEND ? "NEXT" : "+", 2, ink);
        }
    }
    char active[80];
    if (!a->audio.enabled) snprintf(active, sizeof(active), "AUDIO OUTPUT DISABLED");
    else if (!a->audio.roland && flow->requested != MUSIC_ADLIB)
        snprintf(active, sizeof(active), "ROLAND UNAVAILABLE. ACTIVE BACKEND: ADLIB");
    else snprintf(active, sizeof(active), "ACTIVE BACKEND: %s", backend_name(a->audio.roland ? flow->requested : MUSIC_ADLIB));
    label(a, SLOT_LEFT, 512, active, 2, ink);
    if (flow->music_error[0]) {
        char abbreviated[86];
        snprintf(abbreviated, sizeof(abbreviated), "%.84s", flow->music_error);
        label(a, SLOT_LEFT, 531, abbreviated, 1, ink);
    }
    if (flow->profile_status) {
        if (a->profile==PROFILE_ENHANCED) reading(a,SLOT_LEFT,544,SLOT_WIDTH,18,0,flow->profile_status,0xffffcc83u);
        else label(a, SLOT_LEFT, 545, flow->profile_status, 1, 0xffffcc83u);
    }
    if (a->profile==PROFILE_ENHANCED)
        reading(a,SLOT_LEFT,563,SLOT_WIDTH,19,0,"Arrows   Select / adjust       Enter   Apply       Esc   Back",ink);
    else label(a, SLOT_LEFT, 568, "ARROWS SELECT / ADJUST    ENTER APPLY    ESC BACK", 1, ink);
}

static bool in_campaign(ApplicationState state) {
    return state == APPLICATION_QUICK || state == APPLICATION_CUSTOM || state == APPLICATION_RESUMED;
}

static void ask_to_leave(App *a, ApplicationFlow *flow, SDL_Window *window, bool quit) {
    classic_cancel_items(a);
    classic_leave_relative(a, window);
    flow->confirm_return = true;
    flow->quit_after_confirm = quit;
    flow->resume_capture = a->captured;
    capture(a, window, false);
}

static void confirm_menu_return(App *a, ApplicationFlow *flow, SDL_Window *window, bool accepted) {
    flow->confirm_return = false;
    if (accepted && flow->quit_after_confirm) flow->state = APPLICATION_EXIT;
    else if (accepted) {
        reset_session(a, window);
        enter_menu(a, flow, false);
    } else if (a->pause.mode != PAUSE_CLOSED) a->pause.transition = true;
    else capture(a, window, flow->resume_capture);
}

static void settings_event(App *a, ApplicationFlow *flow, SDL_Renderer *renderer, SDL_Event event) {
    if (dos_menu(a)) { dos_event(a,renderer,event); return; }
    if (graphics_menu(a) && a->pause.graphics_open) { graphics_event(a, flow, renderer, event); return; }
    bool enhanced=has_handbook(a);
    if (enhanced && flow->book_open) { book_event(a,flow,renderer,event); return; }
    unsigned count=enhanced ? SDL_arraysize(enhanced_order) : SETTINGS_ROWS;
    int pitch=enhanced ? HANDBOOK_PITCH : SETTINGS_LINE;
    bool key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
    bool click = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    if (key) {
        SDL_Keycode code = event.key.key;
        if (code == SDLK_ESCAPE) {
            flow->setting = SETTINGS_BACK;
            change_setting(a, flow, 1);
        } else if (code == SDLK_F6 || code == SDLK_F7) {
            flow->setting = code == SDLK_F6 ? EFFECTS_SWITCH : MUSIC_SWITCH;
            change_setting(a, flow, 1);
        } else if (code == SDLK_UP || code == SDLK_DOWN) {
            unsigned row=enhanced ? row_for(enhanced_order,count,flow->setting) : flow->setting;
            do {
                row=(row+(code==SDLK_UP ? count-1 : 1))%count;
                flow->setting=enhanced ? enhanced_order[row] : row;
            } while (a->pause.options && !graphics_menu(a) && flow->setting == BACKEND);
        } else if (code == SDLK_RETURN || code == SDLK_KP_ENTER ||
                   ((flow->setting <= EXPERIENCE || flow->setting == FRAME_STATS || flow->setting == IDENTIFY_SCOPE || flow->setting == PLANE_MODE ||
                     flow->setting == ARCHERY_MODE || flow->setting == WEAPON_MODE || flow->setting == PURSUIT_MODE || flow->setting == MULTICLASS_MODE || flow->setting == SAVES_MODE || flow->setting == COMPANION_MODE || flow->setting == ARMOUR_DISPLAY ||
                     flow->setting == THIEF_MODE || flow->setting == LOCKPICKING_MODE || flow->setting == WARRIOR_MODE || flow->setting == EQUIPMENT_MODE) && (code == SDLK_LEFT || code == SDLK_RIGHT)))
            parent_activate(a,flow,code==SDLK_LEFT ? -1 : 1);
    } else if ((click || event.type == SDL_EVENT_MOUSE_MOTION) && SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
        float x = click ? event.button.x : event.motion.x, y = click ? event.button.y : event.motion.y;
        if (!(x >= SLOT_LEFT && x < SLOT_LEFT+SLOT_WIDTH && y >= SETTINGS_TOP
              && y < SETTINGS_TOP+(int)count*pitch)) return;
        unsigned row = (unsigned)(y-SETTINGS_TOP)/pitch;
        if ((int)(y-SETTINGS_TOP)%pitch >= pitch-(enhanced ? 4 : 2)) return;
        if (enhanced) row=enhanced_order[row];
        if (row==BACKEND && a->pause.options && !graphics_menu(a)) return;
        flow->setting = row;
        if (!click) return;
        if (row == MUSIC_LEVEL || row == EFFECTS_LEVEL || (row == BACKEND && !a->pause.options)) {
            float offset = x - (SLOT_LEFT+SLOT_WIDTH-130);
            if (offset >= 0 && offset < 125 && (offset < 60 || offset >= 65))
                change_setting(a, flow, offset < 60 ? -1 : 1);
        } else if (event.button.clicks <= 1) parent_activate(a,flow,1);
    }
    if(a->pause.graphics_open && renderer)
        gx_begin(&a->pause.editor,a->graphics,SDL_GetRenderWindow(renderer));
}

/* Events for the outer application are consumed before adventure input. */
static bool application_event(App *a, ApplicationFlow *flow, SDL_Window *window, SDL_Renderer *renderer,
                              SDL_Event event) {
    bool key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
    bool click = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED
        || (key && event.key.key == SDLK_F10)) {
        if (in_campaign(flow->state) || a->pause.mode != PAUSE_CLOSED) {
            if (!flow->confirm_return) ask_to_leave(a, flow, window, true);
        } else flow->state = APPLICATION_EXIT;
        return true;
    }
    if (key && event.key.key == SDLK_F11) {
        if(a->pause.graphics_open) return true;
        SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN));
        return true;
    }
    if (flow->confirm_return) {
        if (a->pause.transition || (click && event.button.clicks > 1)) return true;
        if (key && (event.key.key == SDLK_Y || event.key.key == SDLK_RETURN))
            confirm_menu_return(a, flow, window, true);
        else if (key && (event.key.key == SDLK_N || event.key.key == SDLK_ESCAPE))
            confirm_menu_return(a, flow, window, false);
        else if (click && SDL_ConvertEventToRenderCoordinates(renderer, &event)
                 && event.button.x >= SLOT_LEFT && event.button.x < SLOT_LEFT+SLOT_WIDTH
                 && event.button.y >= 318 && event.button.y < 360)
            confirm_menu_return(a, flow, window, event.button.x < SCREEN_W/2);
        else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) flow->resume_capture = false;
        return true;
    }
    if (in_campaign(flow->state) && key && event.key.key == SDLK_F12) {
        ask_to_leave(a, flow, window, false);
        return true;
    }
    if (flow->state == APPLICATION_CREATE && a->creation.stage == CREATION_DEAL) {
        if (key && event.key.key == SDLK_ESCAPE) {
            reset_session(a, window);
            enter_menu(a, flow, false);
        } else if (a->profile == PROFILE_ENHANCED && ((click && event.button.clicks < 2)
                   || (key && (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)))) {
            creation_page(a, window, CREATION_SEX);
        }
        return true;
    }
    if (flow->state == APPLICATION_CREATE && click && event.button.clicks > 1) return true;
    if (flow->state == APPLICATION_CREATE && a->creation.stage == CREATION_REVIEW
        && key && event.key.key == SDLK_ESCAPE) {
        reset_session(a, window);
        enter_menu(a, flow, false);
        return true;
    }
    if (flow->state == APPLICATION_SETTINGS || flow->state == APPLICATION_MENU) {
        if (flow->state == APPLICATION_SETTINGS) settings_event(a, flow, renderer, event);
        else if (key && event.key.key == SDLK_F6) audio_mute_effects(&a->audio, !a->audio.effects_muted);
        else if (key && event.key.key == SDLK_F7) a->audio.music_muted = !a->audio.music_muted;
        else {
            MenuChoice choice = MENU_NONE;
            if (key) {
                SDL_Keycode code = event.key.key;
                if (code == SDLK_UP || code == SDLK_DOWN) flow->selected = menu_navigate(flow->selected, code == SDLK_UP ? -1 : 1);
                else if (code == SDLK_RETURN || code == SDLK_KP_ENTER || code == SDLK_SPACE) choice = flow->selected;
                else if (code == SDLK_ESCAPE) choice = MENU_QUIT;
            } else if ((click || event.type == SDL_EVENT_MOUSE_MOTION) && SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                float x = click ? event.button.x : event.motion.x, y = click ? event.button.y : event.motion.y;
                flow->selected = menu_hit(&a->game, x, y*MENU_HEIGHT/MENU_DISPLAY_HEIGHT);
                if (click) choice = flow->selected;
            }
            if (choice != MENU_NONE) menu_choice(a, flow, window, choice, (uint32_t)SDL_GetTicksNS());
            else if (key || click) flow->menu_started = 0;
        }
        return true;
    }
    return false;
}

static void application_update(App *a, ApplicationFlow *flow, SDL_Window *window, uint64_t now) {
    if (flow->state == APPLICATION_CREATE) {
        if (a->creation.stage == CREATION_DEAL && deal_frame(a->creation.deal_start, now) == DEAL_FRAMES)
            creation_page(a, window, CREATION_SEX);
        if (a->campaign.active && a->creation.stage == CREATION_CLOSED) flow->state = APPLICATION_CUSTOM;
        else if (!a->running) {
            reset_session(a, window);
            enter_menu(a, flow, false);
        }
    } else if (flow->state == APPLICATION_LOAD && a->slots.mode == SLOTS_CLOSED) {
        if (a->campaign.active) flow->state = APPLICATION_RESUMED;
        else enter_menu(a, flow, false);
    }
}

static void render_application_panel(App *a, const ApplicationFlow *flow) {
    if (!flow->confirm_return && (flow->state == APPLICATION_SETTINGS || a->pause.options)) render_settings(a, flow);
    else {
        if (flow->confirm_return) render_enhanced(a);
        else render(a);
        if (flow->state == APPLICATION_CREATE && a->creation.stage == CREATION_REVIEW)
            creation_label(a, 30, 188, "ESC CANCEL", 0xffc7b397u);
        if (a->help && in_campaign(flow->state))
            label(a, 164, 434, "F8 EXPERIENCE     F11 FULLSCREEN     F12 MAIN MENU", 2, 0xffd7c49fu);
        if (!flow->confirm_return) return;
        const uint32_t ink = 0xffe6d4b8u;
        box(a, SLOT_LEFT, 230, SLOT_WIDTH, 132, 0xff261e21u);
        label(a, SLOT_LEFT+14, 248, flow->quit_after_confirm ? "QUIT THE ADVENTURE?" : "RETURN TO THE MAIN MENU?", 3, ink);
        label(a, SLOT_LEFT+14, 289, "UNSAVED ADVENTURE PROGRESS WILL BE LOST", 2, ink);
        label(a, SLOT_LEFT+14, 327, flow->quit_after_confirm ? "Y / ENTER QUIT" : "Y / ENTER RETURN", 2, ink);
        label(a, SCREEN_W/2+14, 327, "N / ESC STAY", 2, ink);
    }
}

static bool application_layout(SDL_Renderer *renderer, bool title) {
    return title
        ? SDL_SetRenderLogicalPresentation(renderer, MENU_WIDTH, MENU_DISPLAY_HEIGHT, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)
        : SDL_SetRenderLogicalPresentation(renderer, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

static void finish_ritual(App *a, unsigned id, IntroExit result) {
    /* C+0x21935 through C+0x21950. Delay committing the one-shot flag
       until playback and delivery succeed so a failed drop can be retried. */
    if (id == 8 && (result == INTRO_COMPLETE || result == INTRO_SKIP) && ritual_ready(a)) {
        const unsigned reward = 115;
        if (campaign_grant_item(&a->campaign,&a->game,reward) || place_dialogue_items(a,&reward,1))
            campaign_set_flag(&a->campaign,68);
        else say(a,"CANNOT RECEIVE ITEM. FREE SPACE AND PLACE THE LAST ITEM AGAIN");
    }
}

/* Presentation is independent of simulation and software scene drawing.
   SDL owns both streaming textures. Keep only one renderer per window. */
static bool open_display(SDL_Window *window, bool accelerated, bool raw,
                         SDL_Renderer **renderer, SDL_Texture **screen, SDL_Texture **raster) {
    if (*renderer) {
        SDL_DestroyRenderer(*renderer); /* Also destroys its textures. */
        *renderer = NULL;
        *screen = *raster = NULL;
        SDL_DestroyWindowSurface(window);
    }
    /* SDL can use a texture internally even for a software window surface.
       Keep the requested GPU driver out of that first surface selection.
       Once it fails, some video drivers disable window surfaces entirely. */
    const char *forced = accelerated ? NULL : SDL_GetHint(SDL_HINT_RENDER_DRIVER);
    char *saved = forced && *forced ? SDL_strdup(forced) : NULL;
    if (saved) SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,"",SDL_HINT_OVERRIDE);
    /* Let SDL probe its full 2D driver list, including OpenGL and GLES. */
    SDL_Renderer *r = SDL_CreateRenderer(window,accelerated ? NULL : "software");
    if (saved) {
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,saved,SDL_HINT_OVERRIDE);
        SDL_free(saved);
    }
    if (!r) return false;
    if (accelerated && !strcmp(SDL_GetRendererName(r),"software")) {
        SDL_DestroyRenderer(r);
        return false;
    }
    SDL_Texture *s = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_Texture *v = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, CLASSIC_W, CLASSIC_H);
    if (!s || !v || !SDL_SetTextureScaleMode(s,SDL_SCALEMODE_NEAREST)
        || !SDL_SetTextureScaleMode(v,SDL_SCALEMODE_NEAREST) || !application_layout(r,raw)) {
        SDL_DestroyRenderer(r);
        return false;
    }
    *renderer = r; *screen = s; *raster = v;
    return true;
}

static bool switch_display(App *a, ApplicationFlow *flow, SDL_Window *window, bool raw,
                           SDL_Renderer **renderer, SDL_Texture **screen, SDL_Texture **raster) {
    unsigned mode = a->profile == PROFILE_ENHANCED ? a->graphics.value[FX_RENDERER] : 0;
    if ((mode != 0) != a->display_accelerated) {
        if (!open_display(window,mode != 0,raw,renderer,screen,raster)) {
            if (!mode || !open_display(window,false,raw,renderer,screen,raster)) return false;
            mode = a->graphics.value[FX_RENDERER] = 0;
            flow->profile_status = "GPU UNAVAILABLE. USING SOFTWARE";
        }
        a->display_accelerated = mode != 0;
    }
#ifdef MIST_METAL
    if (mode == 2 && !a->gpu) {
        /* A working 2D driver does not imply support for Metal compute. */
        if (!strcmp(SDL_GetRendererName(*renderer),"metal")) a->gpu = metal_sprites_open();
        if (!a->gpu) {
            a->graphics.value[FX_RENDERER] = 1;
            flow->profile_status = "FOREST COMPUTE UNAVAILABLE. USING ACCELERATED";
        }
    }
    if (mode != 2 && a->gpu) {
        metal_sprites_close(a->gpu);
        a->gpu = NULL;
    }
#endif
    return true;
}

static IntroExit play_pending_cinematic(App *a, SDL_Window *window, SDL_Renderer *renderer, bool offscreen) {
    unsigned id = a->pending_cinematic-1;
    IntroExit result = intro_play_movie(&a->game, &a->audio, window, renderer, offscreen, id);
    /* C+13cae invokes C+ec1c after either ending movie, then C+26bdb
       requests termination. Keep an unavailable ending retryable. */
    if ((id == 10 || id == 11) && (result == INTRO_COMPLETE || result == INTRO_SKIP)) {
        result = intro_play_credits(&a->game,&a->audio,window,renderer,offscreen);
        if (result != INTRO_ERROR) {
            a->pending_cinematic = 0;
            return result == INTRO_QUIT ? INTRO_QUIT : INTRO_FINISHED;
        }
    }
    /* C+13e17 overwrites just the integer halves of the position.
       This is a same-map relocation, not a second plate crossing. */
    if (id==9 && a->level==13 && (result==INTRO_COMPLETE || result==INTRO_SKIP)) {
        double x=21+(a->x-floor(a->x)), y=43+(a->y-floor(a->y));
        if (!player_position_clear(a,x,y)) {
            say(a,"THE LANDING IS BLOCKED");
            result=INTRO_ERROR;
        } else {
            a->x=x;
            a->y=y;
            a->yaw=3*PI/2;
            classic_stop_travel(a);
            a->map_generation=0;
        }
    }
    /* Completion effects bind external movie IDs to persistent engine flags. */
    if ((result == INTRO_COMPLETE || result == INTRO_SKIP) && id == 1) campaign_set_flag(&a->campaign, 0x2b);
    if (result == INTRO_ERROR) say(a, "CINEMATIC UNAVAILABLE. CHECK THE ORIGINAL MEDIA");
    a->pending_cinematic = 0;
    finish_ritual(a,id,result);
    if (id >= 2 && id <= 5 && a->level == 31 && (result == INTRO_COMPLETE || result == INTRO_SKIP)
        && !castle_arrival(a,id)) {
        say(a,"CANNOT ENTER AREA. CHECK GAME DATA AND RETRY");
        result = INTRO_ERROR;
    }
    if (id == 7 && a->level == 12 && (result == INTRO_COMPLETE || result == INTRO_SKIP)
        && !crypt_group(a,10,true)) result = INTRO_ERROR;
    if (id == 6 && a->level == 21 && (result == INTRO_COMPLETE || result == INTRO_SKIP)) {
        /* C+0x13d69 requests this arrival after movie 6. */
        const AreaArrival arrival = {12,0x178000,0x178000,270};
        if (!load_area(a,arrival.level,&arrival)) {
            say(a,"CANNOT ENTER AREA. CHECK GAME DATA AND SPEAK AGAIN");
            result = INTRO_ERROR;
        } else church_notice(a,14);
    }
    audio_select_music(&a->audio, &a->game, a->map.music_track);
    return result;
}

static bool adventure_click(SDL_Renderer *renderer, SDL_Event *event, bool classic) {
    if (!SDL_ConvertEventToRenderCoordinates(renderer, event)) return false;
    if (classic) {
        /* Transform the 4:3 logical canvas into existing HUD hit-box units. */
        event->button.x *= SCREEN_W/(float)CLASSIC_W;
        event->button.y *= SCREEN_H/(float)CLASSIC_DISPLAY_H;
    }
    return event->button.x >= 0 && event->button.x < SCREEN_W
        && event->button.y >= 0 && event->button.y < SCREEN_H;
}

/* Grid commands come from discrete input events only. A blocked attempt
   is consumed too, so opening a door cannot restart held movement. */
static void grid_step(App *a, ClassicHit direction) {
    a->classic_travel.repeat = 0;
    classic_travel_update(a,direction,0);
}

static void grid_swipe(App *a, const SDL_MouseMotionEvent *motion) {
    ClassicTravel *travel = &a->classic_travel;
    Uint64 now = motion->timestamp ? motion->timestamp : SDL_GetTicksNS();
    /* A continuous stroke is one gesture. Rearm only after the mouse rests. */
    if (now-a->grid_motion_ns > 150000000) {
        a->grid_swiped = false;
        travel->dx = travel->dy = 0;
    }
    a->grid_motion_ns = now;
    if (travel->advance || a->grid_swiped) return;
    travel->dx += motion->xrel;
    travel->dy += motion->yrel;
    if (fmax(fabs(travel->dx),fabs(travel->dy)) < 16) return;
    ClassicHit step = {0};
    if (fabs(travel->dx) > fabs(travel->dy)) step.turn = travel->dx < 0 ? -1 : 1;
    else step.forward = travel->dy < 0 ? 1 : -1;
    a->grid_swiped = true;
    travel->dx = travel->dy = 0;
    grid_step(a,step);
}

static bool classic_event(App *a, SDL_Window *window, SDL_Renderer *renderer, SDL_Event event) {
    ClassicPointer *pointer = &a->classic_pointer;
    ClassicTravel *travel = &a->classic_travel;
    if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
        if (travel->relative) return true;
        pointer->visible = pointer->held = false;
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        SDL_Keycode key = event.key.key;
        if (key == SDLK_F) classic_cancel_items(a);
        if (!a->pending_spell && (key == SDLK_TAB || key == SDLK_SPACE) && !classic_holding(a)) {
            if (travel->relative) classic_leave_relative(a, window);
            else {
                classic_stop_travel(a);
                SDL_GetMouseState(&a->classic_mouse_x, &a->classic_mouse_y);
                capture(a, window, true);
                travel->relative = a->captured;
                if (travel->relative) pointer->visible = false;
            }
            return true;
        }
        if (((key == SDLK_TAB || key == SDLK_SPACE) && classic_holding(a))
            || (key == SDLK_ESCAPE && (classic_holding(a) || pointer->held || travel->relative))) {
            classic_cancel_items(a);
            classic_leave_relative(a, window);
            return true;
        }
    }
    bool move = event.type == SDL_EVENT_MOUSE_MOTION;
    bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    if (travel->relative) {
        if (move && isfinite(event.motion.xrel) && isfinite(event.motion.yrel)) {
            if (travel->discrete) {
                grid_swipe(a,&event.motion);
                return true;
            }
            travel->dx = fmax(-8192, fmin(8192, travel->dx+event.motion.xrel));
            travel->dy = fmax(-8192, fmin(8192, travel->dy+event.motion.yrel));
        }
        if ((down || event.type == SDL_EVENT_MOUSE_BUTTON_UP) && event.button.button == SDL_BUTTON_RIGHT) {
            if (down && !travel->advance) {
                travel->advance = true;
                if (travel->discrete) grid_step(a,(ClassicHit){.forward=1});
            } else if (!down) {
                travel->advance = false;
                travel->advance_delta = 0;
            }
        }
        return move || down || event.type == SDL_EVENT_MOUSE_BUTTON_UP;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (event.button.button == SDL_BUTTON_LEFT) {
            pointer->held = false;
            travel->repeat = 0;
        }
        return true;
    }
    if (!move && !down) return false;
    if (!SDL_ConvertEventToRenderCoordinates(renderer, &event)) return true;
    float x = move ? event.motion.x : event.button.x;
    float y = (move ? event.motion.y : event.button.y)*CLASSIC_H/CLASSIC_DISPLAY_H;
    pointer->active = true;
    pointer->visible = x >= 0 && x < CLASSIC_W && y >= 0 && y < CLASSIC_H;
    if (!pointer->visible) {
        pointer->held = false;
        return true;
    }
    pointer->x = (int)x;
    pointer->y = (int)y;
    if (down && event.button.button == SDL_BUTTON_LEFT && !classic_holding(a) && !a->pending_spell
        && campaign_party_alive(&a->campaign) && classic_mode_button(pointer->x, pointer->y))
        classic_toggle_steps(a);
    else if (down && (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
        ClassicHit hit = classic_party_hit(&a->game,pointer->x,pointer->y,campaign_size(&a->campaign));
        classic_click(a, window, hit, event.button.button == SDL_BUTTON_RIGHT);
        if (travel->discrete && pointer->held && event.button.button == SDL_BUTTON_LEFT) {
            ClassicHit direction = pointer->steering ? classic_steer(&a->game, pointer->x, pointer->y)
                                                     : classic_hud_hit(&a->game, pointer->x, pointer->y);
            grid_step(a,direction);
        }
    }
    return true;
}

static ClassicHit classic_movement(const GameData *game, const ClassicPointer *pointer) {
    if (!pointer->held || !pointer->visible) return (ClassicHit){0};
    ClassicHit hit = pointer->steering ? classic_steer(game, pointer->x, pointer->y)
                                       : classic_hud_hit(game, pointer->x, pointer->y);
    return hit.action == CLASSIC_MOTION ? hit : (ClassicHit){0};
}

static bool can_pause_adventure(const App *a) {
    return a->campaign.active && a->view == EXPLORE && !a->help && !a->inventory_open
        && !a->spellbook_open && !a->pending_spell && !a->pending_cinematic
        && a->slots.mode == SLOTS_CLOSED && a->creation.stage == CREATION_CLOSED
        && a->dialogue.stage == DIALOGUE_CLOSED;
}

#include "thief_inspect.h"

static bool observation_allowed(const App *a) {
    return a->profile==PROFILE_ENHANCED && a->graphics.value[FX_OBSERVE_KEY]!=OBSERVE_OFF && can_pause_adventure(a)
        && a->pause.mode==PAUSE_CLOSED && !a->pause.options && !a->pause.transition
        && !a->camp.active && !a->eye.active && !mist_playing(a)
        && campaign_party_alive(&a->campaign);
}

static void observation_event(App *a, bool adventure, const SDL_Event *event) {
    if (!adventure || event->type==SDL_EVENT_WINDOW_FOCUS_LOST ||
        event->type==SDL_EVENT_WINDOW_MINIMIZED || event->type==SDL_EVENT_WILL_ENTER_BACKGROUND ||
        event->type==SDL_EVENT_DID_ENTER_BACKGROUND || !observation_allowed(a)) {
        a->observing=false;
        a->observation=0;
        return;
    }
    if (event->type!=SDL_EVENT_KEY_DOWN && event->type!=SDL_EVENT_KEY_UP) return;
    SDL_Keycode key=a->graphics.value[FX_OBSERVE_KEY]==OBSERVE_V ? SDLK_V : SDLK_C;
    if (event->key.key!=key) return;
    if (event->type==SDL_EVENT_KEY_UP) a->observing=false;
    else if (!event->key.repeat && !(event->key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI|SDL_KMOD_ALT)))
        a->observing=true;
}

static void observation_step(App *a,bool enabled,double dt) {
    if (!a->observing && !a->observation) return;
    if (!enabled || !observation_allowed(a)) {
        a->observing=false;
        a->observation=0;
    } else if (a->graphics.value[FX_MASTER] && !a->graphics.value[FX_MOTION]) {
        a->observation=a->observing ? 1 : 0;
    } else if (dt>0) {
        a->observation=a->observing ? fmin(1,a->observation+dt/.21)
                                     : fmax(0,a->observation-dt/.16);
    }
}

static void quarantine_held_input(AdventurePause *pause, const bool *keys, SDL_MouseButtonFlags buttons) {
    memcpy(pause->held_keys, keys, sizeof(pause->held_keys));
    pause->held_buttons = buttons;
    pause->transition = true;
}

static void start_adventure_pause(App *a, SDL_Window *window, PauseMode mode) {
    AdventurePause *pause = &a->pause;
    pause->mode = mode;
    pause->selected = RESUME_GAME;
    pause->saved = false;
    pause->restore_capture = a->captured;
    pause->restore_relative = a->classic_travel.relative;
    quarantine_held_input(pause, SDL_GetKeyboardState(NULL), SDL_GetMouseState(NULL, NULL));
    classic_leave_relative(a, window);
    capture(a, window, false);
}

static void resume_adventure(App *a, SDL_Window *window, SDL_MouseButtonFlags button) {
    AdventurePause *pause = &a->pause;
    if (pause->mode == PAUSE_BAR) pause->bar_needs_exit = true;
    pause->mode = PAUSE_CLOSED;
    pause->resumed_by_click = button != 0;
    quarantine_held_input(pause, SDL_GetKeyboardState(NULL), SDL_GetMouseState(NULL, NULL) | button);
    classic_stop_travel(a);
    if (window && pause->restore_capture && (SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)) {
        capture(a, window, true);
        a->classic_travel.relative = pause->restore_relative && a->captured;
        if (a->captured) a->classic_pointer.visible = false;
    }
}

static bool adventure_pause_event(App *a, ApplicationFlow *flow, SDL_Window *window, SDL_Renderer *renderer,
                                  bool adventure, bool classic, SDL_Event event) {
    AdventurePause *pause = &a->pause;
    bool key_down = event.type == SDL_EVENT_KEY_DOWN, key_up = event.type == SDL_EVENT_KEY_UP;
    bool move = event.type == SDL_EVENT_MOUSE_MOTION, leave = event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE;
    bool button_down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN, button_up = event.type == SDL_EVENT_MOUSE_BUTTON_UP;
    SDL_Keycode key = key_down ? event.key.key : SDLK_UNKNOWN;
    bool *held = NULL;
    if ((key_up || key_down) && event.key.scancode > SDL_SCANCODE_UNKNOWN
        && event.key.scancode < SDL_SCANCODE_COUNT)
        held = &pause->held_keys[event.key.scancode];
    if (key_up && held) *held = false;
    SDL_MouseButtonFlags button = (button_down || button_up) && event.button.button
        && event.button.button <= 32 ? SDL_BUTTON_MASK(event.button.button) : 0;
    bool button_held = (pause->held_buttons & button) != 0;
    if (button_up) pause->held_buttons &= ~button;

    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        memset(pause->held_keys, 0, sizeof(pause->held_keys));
        pause->held_buttons = 0;
        if (pause->mode != PAUSE_CLOSED) {
            pause->restore_capture = pause->restore_relative = false;
            a->classic_pointer.visible = false;
            return adventure;
        }
    }
    if (!adventure) return false;
    pause->has_title = in_campaign(flow->state);
    if (key == SDLK_F11) return false; /* Preserve fullscreen even during transitions. */
    if (pause->transition && (key_down || key_up || move || button_down || button_up)) {
        if (key_down && held) *held = true;
        if (button_down) pause->held_buttons |= button;
        return true;
    }
    if ((key_down && held && *held) || button_held) return true;
    if (a->editor.open) {
        if (page_event(a,renderer,event)) {
            bool direct=a->editor.direct;
            if (window) SDL_StopTextInput(window);
            page_reset(&a->editor);
            if (direct) resume_adventure(a,window,button);
            else pause->transition=true;
        }
        return key_down || key_up || move || button_down || button_up ||
               event.type==SDL_EVENT_MOUSE_WHEEL || event.type==SDL_EVENT_TEXT_INPUT;
    }
    if (key == SDLK_F10) return false;
    if (a->journal.open) {
        if (key_down && !event.key.repeat && (key==SDLK_ESCAPE || key==SDLK_L)) {
            a->journal.open=false;
            if (a->journal.direct) resume_adventure(a,window,0);
            else pause->transition=true;
        } else if (key_down || event.type==SDL_EVENT_MOUSE_WHEEL) journal_input(a,event);
        return key_down || key_up || move || button_down || button_up || event.type==SDL_EVENT_MOUSE_WHEEL;
    }

    if (pause->options) {
        settings_event(a, flow, renderer, event);
        return key_down || key_up || move || button_down || button_up || event.type==SDL_EVENT_MOUSE_WHEEL;
    }
    if (pause->mode != PAUSE_CLOSED && a->slots.mode != SLOTS_CLOSED) {
        SlotMode mode = a->slots.mode;
        bool confirm = a->slots.confirm;
        if (move && !confirm && SDL_ConvertEventToRenderCoordinates(renderer, &event)
            && event.motion.x >= SLOT_LEFT && event.motion.x < SLOT_LEFT+SLOT_WIDTH
            && event.motion.y >= SLOT_TOP && event.motion.y < SLOT_TOP+SAVE_SLOTS*SLOT_HEIGHT) {
            unsigned offset = (unsigned)(event.motion.y-SLOT_TOP);
            if (offset%SLOT_HEIGHT < SLOT_HEIGHT-5) a->slots.selected = offset/SLOT_HEIGHT;
        } else if (key_down && !event.key.repeat) slot_key(a, window, key);
        else if (button_down && event.button.button == SDL_BUTTON_LEFT && event.button.clicks <= 1
                 && SDL_ConvertEventToRenderCoordinates(renderer, &event))
            click_slots(a, window, event.button.x, event.button.y);
        if (a->slots.mode == SLOTS_CLOSED) {
            if (mode == SLOTS_LOAD && pause->loaded) {
                if (pause->has_title) flow->state = APPLICATION_RESUMED;
                resume_adventure(a, window, button);
            } else pause->transition = true;
        } else if (confirm != a->slots.confirm) pause->transition = true;
        return key_down || key_up || move || button_down || button_up;
    }
    bool positioned = (pause->mode != PAUSE_CLOSED || (classic && !a->captured && move))
        && (move || button_down) && renderer && SDL_ConvertEventToRenderCoordinates(renderer, &event);
    float x = 0, y = 0;
    if (positioned) {
        x = move ? event.motion.x : event.button.x;
        y = move ? event.motion.y : event.button.y;
        if (classic) y *= (float)CLASSIC_H/CLASSIC_DISPLAY_H;
        positioned = x >= 0 && x < (classic ? CLASSIC_W : SCREEN_W)
                  && y >= 0 && y < (classic ? CLASSIC_H : SCREEN_H);
    }
    if (classic && (move || leave) && (!positioned || y >= CLASSIC_BAR_HEIGHT)) pause->bar_needs_exit = false;

    bool classic_profile = a->profile == PROFILE_CLASSIC;
    bool pressed = key_down && !event.key.repeat;
    bool toggle = pressed && key == (classic_profile ? SDLK_P : SDLK_ESCAPE);
    bool left_click = button_down && event.button.button == SDL_BUTTON_LEFT && positioned;
    if (pause->mode == PAUSE_CLOSED) {
        if (move && pause->held_buttons) return true;
        if (button_down && pause->resumed_by_click) {
            if (event.button.clicks > 1) {
                pause->held_buttons |= button;
                return true;
            }
            pause->resumed_by_click = false;
        }
        if (!can_pause_adventure(a)) return false;
        if ((!classic_profile && a->campaign.cursor_item && toggle)
            || (carrying_key(a) && button_down && event.button.button==SDL_BUTTON_RIGHT)) {
            stow_cursor_item(a);
            return true;
        }
        if (pressed && (key==SDLK_L || key==SDLK_J) && !classic_profile && !(event.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI|SDL_KMOD_ALT))) {
            start_adventure_pause(a,window,PAUSE_KEY);
            if (key==SDLK_J) page_open(a,window,true);
            else open_journal(a,true);
        } else if (toggle) start_adventure_pause(a, window, PAUSE_KEY);
        else if (classic && !a->captured && move && positioned && y < 1 && !pause->bar_needs_exit) {
            a->classic_pointer.x = (int)x;
            a->classic_pointer.y = (int)y;
            a->classic_pointer.visible = true;
            start_adventure_pause(a, window, PAUSE_BAR);
        } else return false;
        return true;
    }

    if (classic && (move || leave)) {
        a->classic_pointer.visible = positioned;
        if (positioned) {
            a->classic_pointer.x = (int)x;
            a->classic_pointer.y = (int)y;
        }
    }
    bool bar = pause->mode == PAUSE_BAR;
    bool bar_exit = bar && ((move || leave) && (!positioned || y >= CLASSIC_BAR_HEIGHT));
    if (toggle || bar_exit || (pressed && bar && key == SDLK_ESCAPE)) {
        resume_adventure(a, window, 0);
        if (bar_exit) pause->bar_needs_exit = false;
    } else {
        PauseAction hit = ACTIONS;
        if (positioned && classic && y < CLASSIC_BAR_HEIGHT)
            hit = (PauseAction)((int)y/32*3 + (x < CLASSIC_W/3 ? 0 : x < 2*CLASSIC_W/3 ? 1 : 2));
        else if (positioned && !classic && x >= PAUSE_LEFT+12 && x < PAUSE_LEFT+PAUSE_WIDTH-12
                 && y >= PAUSE_BUTTON_TOP && y < PAUSE_BUTTON_TOP+ACTIONS*PAUSE_ROW
                 && (int)(y-PAUSE_BUTTON_TOP)%PAUSE_ROW < PAUSE_BUTTON_HEIGHT)
            hit = enhanced_actions[(int)(y-PAUSE_BUTTON_TOP)/PAUSE_ROW];
        if ((move || left_click) && pause_enabled(a, hit)) pause->selected = hit;
        if (pressed && (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_LEFT || key == SDLK_RIGHT)) {
            int delta = key == SDLK_UP || key == SDLK_LEFT ? -1 : 1;
            if (classic && (key == SDLK_UP || key == SDLK_DOWN)) delta *= 3;
            int count=classic ? LOG_GAME : ACTIONS, row=pause->selected;
            if (!classic) for (int i=0;i<count;++i) if (enhanced_actions[i]==pause->selected) row=i;
            do {
                row=(row+count+delta)%count;
                pause->selected=classic ? (PauseAction)row : enhanced_actions[row];
            } while (!pause_enabled(a,pause->selected));
        }
        bool activate = (pressed && (key == SDLK_RETURN || key == SDLK_KP_ENTER))
                     || (left_click && event.button.clicks <= 1 && pause_enabled(a, hit));
        if (activate && pause_enabled(a, pause->selected)) {
            /* A child panel pins the bar until explicit resume, even after pointer travel. */
            pause->bar_needs_exit |= bar;
            pause->mode = PAUSE_KEY;
            pause->transition = true;
            pause->saved = pause->loaded = false;
            switch (pause->selected) {
            case WRITE_GAME: page_open(a,window,false); break;
            case LOG_GAME: open_journal(a,false); break;
            case RESUME_GAME: resume_adventure(a, window, button); break;
            case SAVE_GAME: case LOAD_GAME:
                open_slots(a, window, pause->selected == SAVE_GAME ? SLOTS_SAVE : SLOTS_LOAD);
                break;
            case OPTIONS:
                pause->options = true;
                a->dos.platform=a->profile!=PROFILE_CLASSIC;
                a->dos.keyboard=a->dos.dragging=a->dos.failed=false;
                a->dos.row=0;
                a->dos.bytes[DOS_STEP]=a->classic_travel.discrete;
                a->dos.bytes[DOS_MUSIC]=!a->audio.music_muted;
                a->dos.bytes[DOS_SOUND]=!a->audio.effects_muted;
                flow->book_open = false;
                flow->setting = 0;
                flow->profile_status = NULL;
                break;
            case RETURN_TITLE: case QUIT_GAME:
                ask_to_leave(a, flow, window, pause->selected == QUIT_GAME);
                break;
            default: break;
            }
        }
    }
    /* Window management still belongs to the outer application. */
    return key_down || key_up || move || leave || button_down || button_up
        || event.type == SDL_EVENT_MOUSE_WHEEL || event.type == SDL_EVENT_TEXT_INPUT;
}

static bool adventure_key(const App *a, const bool *keys, SDL_Scancode code) {
    return keys[code] && !a->pause.held_keys[code];
}

#include "adventure_sound.h"

static bool grid_key_event(App *a, const SDL_KeyboardEvent *key) {
    if (key->type != SDL_EVENT_KEY_DOWN || key->repeat || !a->classic_travel.discrete
        || !can_pause_adventure(a) || a->pause.mode != PAUSE_CLOSED || a->pause.transition
        || mist_playing(a) || (unsigned)key->scancode >= SDL_SCANCODE_COUNT
        || a->pause.held_keys[key->scancode]) return false;
    ClassicHit step = {0};
    switch (key->scancode) {
    case SDL_SCANCODE_W: case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8:
        step.forward = 1; break;
    case SDL_SCANCODE_S: case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2:
        step.forward = -1; break;
    case SDL_SCANCODE_A: case SDL_SCANCODE_LEFT: case SDL_SCANCODE_END:
    case SDL_SCANCODE_KP_4: case SDL_SCANCODE_KP_1:
        step.strafe = -1; break;
    case SDL_SCANCODE_D: case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_PAGEDOWN:
    case SDL_SCANCODE_KP_6: case SDL_SCANCODE_KP_3:
        step.strafe = 1; break;
    case SDL_SCANCODE_HOME: case SDL_SCANCODE_KP_7: step.turn = -1; break;
    case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_KP_9: step.turn = 1; break;
    case SDL_SCANCODE_KP_5: classic_stop_travel(a); return true;
    default: return false;
    }
    grid_step(a,step);
    return true;
}

static void advance_travel(App *a, ClassicHit movement, double dt) {
    if (a->campaign.active && a->classic_travel.discrete) return;
    if (classic_adventure(a)) classic_travel_update(a, movement, dt);
    else move_camera(a, movement.forward, movement.strafe, movement.turn, dt, movement.fast);
}

static void step_exploration(App *a, SDL_Window *window, bool classic_input, const bool *keys, double dt) {
    bool flight=a->shot.type && !a->inventory_open && !a->spellbook_open;
    if (!flight) step_doors(a, dt);
    if (a->inventory_open || a->spellbook_open) return;
    advance_impacts(a,dt);
    if (a->level_time>0 && show_hud(a))
        a->level_time = fmax(0,a->level_time-fmin(dt,0.1));
    ClassicHit movement={0};
    if (!a->campaign.active || !a->classic_travel.discrete) {
        double forward = (adventure_key(a, keys, SDL_SCANCODE_W) || adventure_key(a, keys, SDL_SCANCODE_UP))
                       - (adventure_key(a, keys, SDL_SCANCODE_S) || adventure_key(a, keys, SDL_SCANCODE_DOWN));
        double strafe = adventure_key(a, keys, SDL_SCANCODE_D) - adventure_key(a, keys, SDL_SCANCODE_A);
        double turn = adventure_key(a, keys, SDL_SCANCODE_RIGHT) - adventure_key(a, keys, SDL_SCANCODE_LEFT);
        movement = classic_input ? classic_movement(&a->game, &a->classic_pointer) : (ClassicHit){0};
        if (!classic_input && !a->captured && show_hud(a)) movement = a->enhanced_pad;
        if (forward) movement.forward = forward;
        if (strafe) movement.strafe = strafe;
        if (turn) movement.turn = turn;
        movement.fast = movement.fast || adventure_key(a, keys, SDL_SCANCODE_LSHIFT)
                                     || adventure_key(a, keys, SDL_SCANCODE_RSHIFT);
    }
    if (flight) advance_campaign(a,dt,&movement);
    else advance_travel(a,movement,dt);
    if (a->audio.score_deadline) return;
    /* At most one observation per heading per frame, even on a high
       polling-rate mouse. Crossing a tile also observes immediately. */
    unsigned heading=hud_heading(a->yaw);
    if (a->campaign.active && (a->map_heading!=heading || a->map_generation!=a->area_generation)) {
        chart_observe(a);
        a->map_heading=heading;
        a->map_generation=a->area_generation;
    }
    if (a->dialogue.stage != DIALOGUE_CLOSED) capture(a, window, false);
    if (terminal_hit(a)) return;
    if (!flight) step_campaign(a, dt);
    if (a->defeated) return;
    step_visual_animation(a, dt);
    adventure_sound(a,dt);
}

static void step_adventure_frame(App *a, SDL_Window *window, bool enabled, bool classic_input,
                                 const bool *keys, double now, double *previous) {
    if (a->thief_prompt.stage && (!enabled || !inspect_allowed(a))) a->thief_prompt.stage=0;
    if (a->defeated) return;
    double dt = now-*previous;
    *previous = now;
    if (a->audio.score_deadline) return; /* No accumulated simulation debt. */
    observation_step(a,enabled,dt);
    bool transition = a->pause.transition;
    a->pause.transition = false;
    if (!enabled || transition || a->pause.mode!=PAUSE_CLOSED || a->captured ||
        !can_pause_adventure(a) || a->classic_travel.discrete || classic_input) a->enhanced_pad=(ClassicHit){0};
    if (enabled && mist_playing(a)) { step_mist(a,dt); return; }
    if (!enabled || transition || a->pause.mode != PAUSE_CLOSED
        || a->slots.mode != SLOTS_CLOSED || a->creation.stage != CREATION_CLOSED
        || a->view != EXPLORE || a->help || a->dialogue.stage != DIALOGUE_CLOSED) return;

    if (a->camp.active) { step_camp(a,window,false); return; }
    if (a->eye.active) {
        step_eye(a,dt);
        if (a->spell_fx.duration && (a->spell_fx.age+=dt)>=a->spell_fx.duration)
            a->spell_fx=(SpellFx){0};
        return;
    }
    /* Move the party and enemies together on slow displays. Split a
       frame into at most four input-preserving slices. Longer stalls
       retain the existing single-step cap, e.g. after suspension. */
    unsigned slices=dt>.05 && dt<=.2 ? (unsigned)ceil(dt/.05) : 1;
    unsigned generation=a->area_generation;
    for (unsigned i=0;i<slices;++i) {
        step_exploration(a,window,classic_input,keys,dt/slices);
        collect_deaths(a);
        if (a->defeated || a->heart_pending || a->audio.score_deadline) break;
        if (generation!=a->area_generation || !can_pause_adventure(a) || mist_playing(a)
            || !campaign_party_alive(&a->campaign)) break;
    }
    observation_step(a,enabled,0);
}

static bool test_engine(App *a) {
    /* Exercise actual collision/movement against every decoded original map. */
    unsigned steps = 0;
    for (unsigned level = 0; level < a->game.levels.count; ++level) {
        if (!load_level(a, level) || !walkable(a, a->x, a->y)) {
            fprintf(stderr, "Invalid exploration spawn in area %u\n", level); return false;
        }
        double start_x = a->x, start_y = a->y;
        for (unsigned direction = 0; direction < 8; ++direction) {
            a->x = start_x; a->y = start_y; a->yaw = direction * PI / 4;
            for (unsigned tick = 0; tick < 120; ++tick) {
                move_camera(a, 1, tick & 1 ? 1 : 0, 0.2, 1.0/60, true);
                if (!walkable(a, a->x, a->y)) {
                    fprintf(stderr, "Collision escape in area %u\n", level); return false;
                }
                ++steps;
            }
        }
    }
    /* Input independence: diagonal travel must have the same speed. */
    gd_free_map(&a->map);
    a->map.width = a->map.height = 9;
    a->map.cells = calloc(81, sizeof(*a->map.cells));
    if (!a->map.cells) return false;
    a->x = a->y = 4.5; a->yaw = 0;
    move_camera(a, 1, 0, 0, 0.02, false);
    double straight = hypot(a->x-4.5, a->y-4.5);
    a->x = a->y = 4.5;
    move_camera(a, 1, 1, 0, 0.02, false);
    if (fabs(hypot(a->x-4.5, a->y-4.5)-straight) > 1e-9) return false;
    a->x = a->y = 4.5;
    move_camera(a, 1, 0, 0, 10000, true);
    if (hypot(a->x-4.5, a->y-4.5) > 0.200001) return false;
    /* Visibility flags in an empty cell must not become solid walls. */
    a->map.cells[4*9+4] = 0x440;
    if (material(a, 4, 4) != 0) return false;
    printf("{\"maps\":%u,\"movement_steps\":%u,\"diagonal_speed\":true,"
           "\"frame_time_clamped\":true,\"visibility_mask\":true,\"failures\":0}\n",
           a->game.levels.count, steps);
    return true;
}

static void door_vectors(void) {
    bool points[65536] = {false};
    const unsigned special[] = {0,1,32767,32768,32769,65534,65535};
    for (unsigned i = 0; i < sizeof(special)/sizeof(special[0]); ++i) points[special[i]] = true;
    for (int step = 0; step <= 8; ++step) {
        int boundaries[2] = {step*4096, 65536-step*4096};
        for (unsigned b = 0; b < 2; ++b)
            for (int d = -1; d <= 1; ++d) {
                int value = boundaries[b]+d;
                if (value >= 0 && value < 65536) points[value] = true;
            }
    }
    printf("{\"samples\":[");
    for (unsigned step = 0; step <= 8; ++step)
        printf("%s{\"step\":%u,\"sample_low16\":%u}",step?",":"",step,step<<12);
    printf("],\"ray\":["); bool first = true;
    for (unsigned step = 0; step <= 8; ++step) for (unsigned u = 0; u < 65536; ++u) if (points[u]) {
        double sample;
        bool hit = door_panel_hit(1-step/8.0, u/65536.0, &sample);
        printf("%s{\"step\":%u,\"fraction_u16\":%u,\"hit\":%s,\"blocks\":%s}",
               first?"":",",step,u,hit?"true":"false",door_ray_blocks_step(step,(uint16_t)u)?"true":"false");
        first = false;
    }
    printf("],\"texture\":["); first = true;
    for (unsigned step = 0; step <= 8; ++step) for (unsigned u = 0; u < 65536; ++u) if (points[u]) {
        double sample = 0;
        door_panel_hit(1-step/8.0, u/65536.0, &sample);
        unsigned tex = door_texture_u_step(step, (uint16_t)u);
        printf("%s{\"step\":%u,\"fraction_u16\":%u,\"texture_u16\":%u,\"column\":%u,\"render_column\":%u}",
               first?"":",",step,u,tex,(tex>>10)&63,(unsigned)(sample*64)&63);
        first = false;
    }
    printf("],\"travel\":[");
    for (unsigned direction = 0; direction < 2; ++direction) {
        WorldDoor door = {0}; door.fraction = direction ? 1 : 0;
        world_door_set_open(&door, direction == 0);
        printf("%s{\"initial_step\":%u,\"initial_delta\":%d,\"states\":[",direction?",":"",direction?0:8,direction?1:-1);
        for (unsigned tick = 0; tick <= 8; ++tick) {
            printf("%s{\"step\":%u,\"delta\":%d,\"active_count\":%u}",tick?",":"",
                   (unsigned)lround((1-door.fraction)*8),door.moving?(direction?1:-1):0,door.moving?1:0);
            world_door_step(&door, 1, 8, false);
        }
        printf("]}");
    }
    printf("],\"activation\":["); first = true;
    for (unsigned flags = 0; flags < 256; ++flags) if ((flags&3) == 1) {
        for (unsigned step = 0; step <= 8; step += 8) {
            uint8_t raw[10] = {1,(uint8_t)flags,0,0,2,2,(uint8_t)step,0,0,0};
            bool allowed = door_record_manual(raw);
            if (allowed) raw[7] = step == 0 ? 1 : 255;
            printf("%s{\"flags\":%u,\"initial_step\":%u,\"returned\":%u,\"record_after\":[",first?"":",",flags,step,allowed?1:0);
            for (unsigned byte = 0; byte < 10; ++byte) printf("%s%u",byte?",":"",raw[byte]);
            printf("]}"); first = false;
        }
    }
    printf("],\"collision\":[");
    for (unsigned step = 0; step <= 8; ++step) {
        WorldDoor door = {0}; door.fraction = 1-step/8.0;
        printf("%s{\"step\":%u,\"actor_id\":-1,\"blocked\":%s}",step?",":"",step,
               world_door_blocks(&door,1)?"true":"false");
    }
    puts("]}");
}

static bool test_doors(App *a) {
#define DOOR_CHECK(condition,description) do { if (!(condition)) { fprintf(stderr,"Door test failed: %s\n",description); return false; } } while (0)
    a->view = EXPLORE; a->help = false;
    DOOR_CHECK(load_level(a,1), "load original map");
    int index = active_door(a,4,10);
    DOOR_CHECK(index >= 0, "original door exists");
    const GdDoor *original = &a->map.doors[index];
    DOOR_CHECK(original->record_offset == 2659 && original->initial_closedness == 8
               && original->raw[1] == 5, "original record identity");
    a->x = 4.5; a->y = 9.5; a->yaw = PI/2;
    DOOR_CHECK(target_door(a) == index && blocked(a,4,10), "closed door target/collision");
    RayHit ray;
    DOOR_CHECK(cast_ray(a,0,1,10,false,&ray) && ray.door == index, "closed door panel");
    double yaw = a->yaw;
    key_event(a,NULL,SDLK_E);
    DOOR_CHECK(door_state(a,index)->moving && door_state(a,index)->target_open && a->yaw == yaw, "E interacts without turning");
    step_doors(a,0.04);
    DOOR_CHECK(a->door_open[index] > 0 && a->door_open[index] < 1 && blocked(a,4,10), "partial opening blocks player");
    DOOR_CHECK(cast_ray(a,0,1,10,false,&ray) && ray.door != index, "centre gap reveals scene behind");
    double opening = a->door_open[index];
    key_event(a,NULL,SDLK_E);
    DOOR_CHECK(a->door_open[index] == opening && door_state(a,index)->target_open, "moving door rejects repeated activation");
    for (unsigned tick = 0; tick < 64; ++tick) step_doors(a,0.01);
    DOOR_CHECK(a->door_open[index] == 1 && !blocked(a,4,10), "fully open passage");
    for (unsigned tick = 0; tick < 60; ++tick) move_camera(a,1,0,0,1.0/60,false);
    DOOR_CHECK(a->y > 11.35 && walkable(a,a->x,a->y), "walk through original doorway");
    DOOR_CHECK(load_level(a,0) && load_level(a,1), "leave and return open");
    index = active_door(a,4,10);
    DOOR_CHECK(index >= 0 && a->door_open[index] == 1 && !blocked(a,4,10), "open state survives area reload");
    a->x = 4.5; a->y = 11.5; a->yaw = -PI/2;
    key_event(a,NULL,SDLK_E);
    DOOR_CHECK(door_state(a,index)->moving && !door_state(a,index)->target_open, "close from far side");
    for (unsigned tick = 0; tick < 64; ++tick) step_doors(a,0.01);
    DOOR_CHECK(a->door_open[index] == 0 && blocked(a,4,10), "closed again");
    for (unsigned tick = 0; tick < 60; ++tick) move_camera(a,1,0,0,1.0/60,false);
    DOOR_CHECK(a->y >= 11+PLAYER_RADIUS, "closed door prevents crossing");
    DOOR_CHECK(load_level(a,0) && load_level(a,1), "leave and return closed");
    index = active_door(a,4,10);
    DOOR_CHECK(a->door_open[index] == 0 && blocked(a,4,10), "closed state survives area reload");
    a->x = 4.5; a->y = 9.5; a->yaw = PI/2;
    key_event(a,NULL,SDLK_E);
    for (unsigned tick = 0; tick < 64; ++tick) step_doors(a,0.01);
    a->y = 10.5;
    key_event(a,NULL,SDLK_E);
    DOOR_CHECK(a->door_open[index] == 1 && !door_state(a,index)->moving, "cannot close while standing in doorway");
    world_door_set_open(door_state(a,index),false);
    step_doors(a,0.01);
    DOOR_CHECK(a->door_open[index] == 1 && door_state(a,index)->target_open, "closing obstruction safely reopens");
    a->view = MAP;
    key_event(a,NULL,SDLK_E);
    DOOR_CHECK(!door_state(a,index)->moving && a->door_open[index] == 1, "map input does not operate door");
    a->view = EXPLORE;
    DOOR_CHECK(load_level(a,0), "load event-controlled original doors");
    bool manual_gates = false;
    const int offsets[4][2] = {{0,-1},{0,1},{-1,0},{1,0}};
    for (unsigned i = 0; i < a->map.door_count && !manual_gates; ++i) {
        const GdDoor *door = &a->map.doors[i];
        if (door_record_manual(door->raw) || active_door(a,door->x,door->y) < 0) continue;
        for (unsigned side = 0; side < 4; ++side) {
            double x = door->x+offsets[side][0]+0.5, y = door->y+offsets[side][1]+0.5;
            if (!walkable(a,x,y)) continue;
            a->x=x; a->y=y; a->yaw=atan2(door->y+0.5-y,door->x+0.5-x);
            if (target_door(a) != (int)i) continue;
            double before = a->door_open[i];
            DOOR_CHECK(!interact_door(a) && a->door_open[i] == before && !door_state(a,i)->moving, "event-controlled gate preserved");
            manual_gates = true; break;
        }
    }
    DOOR_CHECK(manual_gates, "tested actual event-controlled door");
    puts("{\"level\":1,\"record_offset\":2659,\"cell\":[4,10],\"original_record\":true,\"interaction\":true,"
         "\"closed_blocked\":true,\"partial_blocked\":true,\"open_passage\":true,\"closed_again\":true,"
         "\"open_survives_area_reload\":true,\"closed_survives_area_reload\":true,\"obstruction_safe\":true,"
         "\"manual_gates\":true,\"context_safe\":true,\"centre_gap\":true,\"failures\":0}");
#undef DOOR_CHECK
    return true;
}

#include "defeat.h"

int strahd_main(int argc, char **argv, const SetupPreferences *selected) {
    const char *directory = NULL, *render_path = NULL, *scene_path = NULL, *save_path = NULL;
    const char *settings_path = NULL, *original_directory = NULL;
    const char *roland_rom_dir = NULL, *roland_library = NULL;
    MusicBackend music_backend = MUSIC_ADLIB;
    bool self_test = false, engine_test = false, doors_test = false, vectors = false, smoke = false;
    bool campaign = false, new_party = false, no_hud = false, show_intro = false;
    bool menu_requested = false, skip_intro = false, explore_requested = false;
    bool setup_requested = false, music_override = false, developer = false;
    int profile_override = -1;
    DialogueStyle dialogue_style = TALK_ORIGINAL;
    bool no_audio = false, mute_effects = false, mute_music = false;
    unsigned effects_volume = 100, music_volume = 100, stereo_width = 0;
    bool effects_override = false, volume_override = false;
    bool camera_set = false, hide_original_entities = false;
    double camera_pose[3] = {0};
    double mouse_sensitivity = 1, render_pitch = 0;
    bool invert_mouse_y = false, pitch_set = false;
    unsigned initial_level = 1;
    int preview_step = -1, inspection_hour = -1, save_slot = -1, load_slot = -1;
    bool hide_scenery = false;
    View initial_view = EXPLORE;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--game-dir") && i+1 < argc) directory = argv[++i];
        else if (!strcmp(argv[i], "--original-dir") && i+1 < argc) original_directory = argv[++i];

        else if (!strcmp(argv[i], "--campaign")) campaign = true;
        else if (!strcmp(argv[i], "--new-party")) new_party = true;
        else if (!strcmp(argv[i], "--intro")) show_intro = true;
        else if (!strcmp(argv[i], "--menu")) menu_requested = true;
        else if (!strcmp(argv[i], "--setup")) setup_requested = true;
        else if (!strcmp(argv[i], "--dialogue-style") && i+1 < argc) {
            const char *style = argv[++i];
            if (!strcmp(style,"original")) dialogue_style = TALK_ORIGINAL;
            else if (!strcmp(style,"spaced")) dialogue_style = TALK_SPACED;
            else if (!strcmp(style,"clear")) dialogue_style = TALK_CLEAR;
            else {
                fprintf(stderr,"Dialogue style must be original, spaced or clear\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--skip-intro")) skip_intro = true;

        else if (!strcmp(argv[i], "--classic") || !strcmp(argv[i], "--enhanced")) {
            int choice = !strcmp(argv[i], "--classic") ? PROFILE_CLASSIC : PROFILE_ENHANCED;
            if (profile_override != -1 && profile_override != choice) {
                fprintf(stderr, "Choose either --classic or --enhanced\n"); return 2;
            }
            profile_override = choice;
        }
        else if (!strcmp(argv[i], "--no-audio")) no_audio = true;
        else if (!strcmp(argv[i], "--mute-sfx")) mute_effects = true;
        else if (!strcmp(argv[i], "--mute-music")) mute_music = true;
        else if (!strcmp(argv[i], "--roland-rom-dir") && i+1 < argc) roland_rom_dir = argv[++i];
        else if (!strcmp(argv[i], "--roland-library") && i+1 < argc) roland_library = argv[++i];
        else if (!strcmp(argv[i], "--music-backend") && i+1 < argc) {
            const char *value = argv[++i];
            music_override = true;
            if (!strcmp(value, "adlib")) music_backend = MUSIC_ADLIB;
            else if (!strcmp(value, "mt32")) music_backend = MUSIC_MT32;
            else if (!strcmp(value, "cm32l")) music_backend = MUSIC_CM32L;
            else { fprintf(stderr, "Choose music backend adlib, mt32, or cm32l\n"); return 2; }
        }
        else if ((!strcmp(argv[i], "--sfx-volume") || !strcmp(argv[i], "--music-volume")
                  || !strcmp(argv[i], "--spatial-effects")) && i+1 < argc) {
            bool spatial = !strcmp(argv[i], "--spatial-effects");
            bool music = !strcmp(argv[i], "--music-volume");
            const char *value = argv[++i];
            char *end;
            unsigned long volume = strtoul(value, &end, 10);
            if (end == value || *end || volume > 100) {
                fprintf(stderr, "Audio volume must be 0..100\n"); return 2;
            }
            if (spatial) stereo_width = (unsigned)volume;
            else if (music) { music_volume = (unsigned)volume; volume_override = true; }
            else { effects_volume = (unsigned)volume; effects_override = true; }
        }
        else if (!strcmp(argv[i], "--save-dir") && i+1 < argc) save_path = argv[++i];
        else if (!strcmp(argv[i], "--settings-dir") && i+1 < argc) settings_path = argv[++i];
        else if ((!strcmp(argv[i], "--save-slot") || !strcmp(argv[i], "--load-slot")) && i+1 < argc) {
            bool saving = !strcmp(argv[i], "--save-slot");
            const char *value = argv[++i];
            if (value[0] < '1' || value[0] > '0'+SAVE_SLOTS || value[1]) {
                fprintf(stderr, "Choose save slot 1 through %d\n", SAVE_SLOTS); return 2;
            }
            if (saving) save_slot = value[0]-'1'; else load_slot = value[0]-'1';
        }
        else if (!strcmp(argv[i], "--no-hud")) no_hud = true;
        else if (!strcmp(argv[i], "--scene") && i+1 < argc) scene_path = argv[++i];
        else if (!strcmp(argv[i], "--render") && i+1 < argc) render_path = argv[++i];
        else if (!strcmp(argv[i], "--no-original-entities")) hide_original_entities = true;
        else if (!strcmp(argv[i], "--no-scenery")) hide_scenery = true;
        else if (!strcmp(argv[i], "--hour") && i+1 < argc) {
            char *end;
            const char *value = argv[++i];
            unsigned long hour = strtoul(value, &end, 10);
            if (!*value || *end || hour > 23) { fprintf(stderr, "Inspection hour must be 0..23\n"); return 2; }
            inspection_hour = (int)hour;
        }
        else if (!strcmp(argv[i], "--invert-mouse-y")) invert_mouse_y = true;
        else if (!strcmp(argv[i], "--mouse-sensitivity") && i+1 < argc) {
            const char *arg = argv[++i];
            char *end;
            mouse_sensitivity = strtod(arg, &end);
            if (end == arg || *end || !isfinite(mouse_sensitivity) || mouse_sensitivity < 0.05
                || mouse_sensitivity > 20) {
                fprintf(stderr, "Mouse sensitivity multiplier must be between 0.05 and 20\n"); return 2;
            }
        }
        else if (!strcmp(argv[i], "--pitch") && i+1 < argc) {
            const char *arg = argv[++i];
            char *end;
            render_pitch = strtod(arg, &end);
            if (end == arg || *end || !isfinite(render_pitch) || fabs(render_pitch) > 65) {
                fprintf(stderr, "Inspection pitch must be between -65 and 65 degrees\n"); return 2;
            }
            pitch_set = true;
        }
        else if (!strcmp(argv[i], "--camera") && i+3 < argc) {
            for (unsigned component = 0; component < 3; ++component) {
                const char *arg = argv[++i];
                char *end;
                camera_pose[component] = strtod(arg, &end);
                if (end == arg || *end || !isfinite(camera_pose[component])) {
                    fprintf(stderr, "Invalid camera position or angle\n"); return 2;
                }
            }
            camera_set = true;
        }
        else if (!strcmp(argv[i], "--preview-door-step") && i+1 < argc) {
            char *end = NULL; unsigned long value = strtoul(argv[++i], &end, 10);
            if (!*argv[i] || *end || value > 8) { fprintf(stderr,"Door preview step must be 0..8\n"); return 2; }
            preview_step = (int)value;
        }
        else if (!strcmp(argv[i], "--view") && i+1 < argc) {
            const char *name = argv[++i];
            explore_requested = true;
            if (!strcmp(name, "explore")) initial_view = EXPLORE;
            else if (!strcmp(name, "map")) initial_view = MAP;
            else if (!strcmp(name, "art")) initial_view = ART;
            else { fprintf(stderr, "Unknown view: %s\n", name); return 2; }
        }
        else if (!strcmp(argv[i], "--level") && i+1 < argc) {
            explore_requested = true;
            char *end = NULL; unsigned long value = strtoul(argv[++i], &end, 10);
            if (!*argv[i] || *end || value > 10000) { fprintf(stderr, "Invalid level\n"); return 2; }
            initial_level = (unsigned)value;
        } else if (!strcmp(argv[i], "--self-test")) self_test = true;
        else if (!strcmp(argv[i], "--test-engine")) engine_test = true;
        else if (!strcmp(argv[i], "--test-doors")) doors_test = true;
        else if (!strcmp(argv[i], "--door-vectors")) vectors = true;
        else if (!strcmp(argv[i], "--smoke-test")) smoke = true;
        else if (!strcmp(argv[i], "--help")) {
            puts("MistEngine v0.3.0-beta.2 | Kingdoms in the Mist\n"
                 "--game-dir PATH  Original installed game files\n"
                 "--original-dir PATH  Full DOS installation if separate from --game-dir\n"
                 "--menu           Open the original introduction and main menu (default)\n"
                 "--dialogue-style STYLE  Enhanced dialogue: original, spaced or clear\n"
                 "--skip-intro     Open the main menu immediately\n"

                 "--classic        Original-resolution adventure presentation\n"
                 "--enhanced       Modern adventure presentation\n"
                 "--settings-dir PATH  Directory for setup and experience preferences\n"
                 "--setup          Open graphical setup before the title menu\n"

                 "--campaign       Start the original opening with the supplied Quick Start party\n"
                 "--new-party      Create two characters and start a fresh adventure\n"
                 "--intro         Play the original CD introduction. Escape skips, F11 toggles fullscreen\n"
                 "--spatial-effects N  Enhanced door and creature stereo width, 0 (off) to 100\n"
                 "--sfx-volume N   Sampled sound effect volume from 0 to 100\n"
                 "--mute-sfx       Start with sound effects muted (F6 toggles)\n"
                 "--music-volume N Music volume from 0 to 100\n"
                 "--mute-music     Start with music muted (F7 toggles)\n"
                 "--music-backend  adlib (default), mt32, or cm32l\n"
                 "--roland-rom-dir PATH Directory with your original Roland ROM pair\n"
                 "--roland-library PATH Optional path to the Munt shared library\n"
                 "--no-audio       Run without opening an audio device\n"
                 "--save-dir PATH  Directory for native campaign saves (F5 / F9)\n"
                 "--save-slot N    Save the starting adventure to an empty slot 1-6\n"
                 "--load-slot N    Resume a native adventure from slot 1-6\n"
                 "--no-hud         Inspect the campaign with the developer exploration interface\n"
                 "--scene PATH     Optional user-authored sprite, object and door metadata\n"
                 "--level N        Select original map (zero based)\n"
                 "--view NAME      Start in explore, map or art view\n"
                 "--self-test      Decode and check every supported data record\n"
                 "--test-engine    Check movement/collision on all original maps\n"
                 "--test-doors     Exercise a real original door through E interaction\n"
                 "--door-vectors   Export original-rule comparison vectors\n"
                 "--preview-door-step N  Preview nearby door closedness 0..8\n"
                 "--render PPM     Render one frame without opening a window\n"
                 "--camera X Y DEGREES    Set an inspection camera for --render\n"
                 "--pitch DEGREES         Set an inspection pitch for --render\n"
                 "--hour N                 Set the inspection hour for --render\n"
                 "--no-scenery             Hide environment billboards in --render\n"
                 "--mouse-sensitivity N   Relative mouse sensitivity multiplier\n"
                 "--invert-mouse-y        Reverse vertical mouse input\n"
                 "--no-original-entities Hide original sprite previews\n"
                 "--smoke-test     Test native SDL rendering with a hidden window");
            return 0;
        } else { fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]); return 2; }
    }
    if (new_party && (campaign || camera_set || pitch_set || smoke || preview_step >= 0)) {
        fprintf(stderr, "--new-party opens character creation and cannot use an adventure start or camera fixture\n");
        return 2;
    }
    if ((load_slot >= 0 && (campaign || new_party || preview_step >= 0 || smoke))
        || (save_slot >= 0 && !campaign && load_slot < 0)
        || ((save_slot >= 0 || load_slot >= 0) && (scene_path || self_test || engine_test || doors_test || vectors))) {
        fprintf(stderr, "Slot commands require Quick Start or a native save as the only adventure start\n");
        return 2;
    }
    if (developer && explore_requested && (campaign || new_party || load_slot >= 0)) {
        fprintf(stderr, "Select a diagnostic level or a campaign, separately\n"); return 2;
    }
    if ((camera_set || pitch_set) && ((!render_path && !(developer && (explore_requested || campaign || load_slot >= 0)))
        || initial_view != EXPLORE || new_party)) {
        fprintf(stderr, "--camera and --pitch require an exploration --render\n"); return 2;
    }
    if (show_intro && (render_path || self_test || engine_test || doors_test || vectors)) {
        fprintf(stderr, "--intro needs its own playback window. Use --intro --smoke-test for offscreen playback\n");
        return 2;
    }
    bool direct = show_intro || new_party || campaign || load_slot >= 0 || explore_requested
        || scene_path || render_path || self_test || engine_test || doors_test || vectors || preview_step >= 0;
    if (setup_requested && (direct || smoke || directory || original_directory)) {
        fprintf(stderr, "--setup requires an interactive menu launch without explicit game directories\n");
        return 2;
    }
    if (direct && (menu_requested || skip_intro)) {
        fprintf(stderr, "Menu options cannot be combined with a direct launch or inspection\n");
        return 2;
    }
    bool integrated = !direct && (!smoke || menu_requested || skip_intro);
    if (vectors) { door_vectors(); return 0; }
    App a = {0}; a.running = true; a.view = initial_view;
    a.dialogue_style = dialogue_style;
    audio_configure(&a.audio, !no_audio && !self_test && !engine_test && !doors_test && !smoke && !render_path,
                    effects_volume);
    audio_mute_effects(&a.audio, mute_effects);
    a.audio.stereo_width = stereo_width;
    a.audio.music_volume = music_volume;
    a.audio.music_muted = mute_music;
    a.developer = developer;
    a.no_hud = no_hud;
    a.hide_original_entities = hide_original_entities;
    a.mouse_sensitivity = mouse_sensitivity;
    a.invert_mouse_y = invert_mouse_y;
    const char *base = SDL_GetBasePath();
    int path_length;
    if (save_path) path_length = snprintf(a.save_path, sizeof(a.save_path), "%s", save_path);
    else {
        const char *relative = base && strstr(base, ".app/Contents/Resources/") ? "../../../Saves" : "Saves";
        path_length = snprintf(a.save_path, sizeof(a.save_path), "%s%s", base ? base : "", relative);
    }
    if (path_length < 0 || (size_t)path_length >= sizeof(a.save_path)) {
        fprintf(stderr, "Save directory path is too long\n"); return 2;
    }
    if (settings_path) path_length = snprintf(a.settings_path, sizeof(a.settings_path), "%s", settings_path);
    else {
        const char *relative = base && strstr(base, ".app/Contents/Resources/") ? "../../../Settings" : "Settings";
        path_length = snprintf(a.settings_path, sizeof(a.settings_path), "%s%s", base ? base : "", relative);
    }
    if (path_length < 0 || (size_t)path_length >= sizeof(a.settings_path)) {
        fprintf(stderr, "Settings directory path is too long\n"); return 2;
    }
    bool interactive = !smoke && !render_path && !self_test && !engine_test && !doors_test;
    bool allow_setup = integrated && interactive && !directory && !original_directory;
    if (developer && (!developer_path(a.save_path, save_path != NULL)
                      || !developer_path(a.settings_path, settings_path != NULL))) {
        fprintf(stderr, "Use existing writable developer roots without links\n"); return 2;
    }
    if (developer && explore_requested)
        fprintf(stderr, "DEV map inspection only. No campaign progression.\n");
    bool use_preferences = interactive || settings_path;
    SetupPreferences preferences = {0};
    bool configured = selected || (use_preferences && setup_preferences_read(a.settings_path, &preferences));
    if (selected) preferences = *selected;
    a.old_ways = selected && selected->old_ways;
    SDL_PathInfo info;
    if (interactive && !settings_path && !configured
        && (!SDL_GetPathInfo(a.settings_path, &info) || info.type != SDL_PATHTYPE_DIRECTORY)) {
        char *user_settings = SDL_GetPrefPath("MistEngine", developer ? "Strahd Developer" : "Strahd Revisited");
        if (user_settings && strlen(user_settings) < sizeof(a.settings_path)) {
            strcpy(a.settings_path, user_settings);
            configured = setup_preferences_read(a.settings_path, &preferences);
        }
        SDL_free(user_settings);
    }
    const char *game_choice = directory ? directory : configured ? preferences.paths[SETUP_GAME] : NULL;
    const char *dos_choice = original_directory;
    if (!dos_choice && !directory && configured && *preferences.paths[SETUP_ORIGINAL])
        dos_choice = preferences.paths[SETUP_ORIGINAL];
    bool opened = find_data(&a.game, game_choice, dos_choice, base);
    if (allow_setup && configured && opened && !setup_requested) opened = setup_validate_game(&a.game);
    if (setup_requested || (allow_setup && (!configured || !opened))) {
        bool use_legacy_profile = !configured && !opened;
        char initial_error[sizeof(a.game.error)] = {0};
        if (configured && !opened) strcpy(initial_error, a.game.error);
        if (!configured && opened) {
            strcpy(preferences.paths[SETUP_GAME], a.game.directory);
            preferences.profile = player_preferences_read(a.settings_path,a.game.directory,&preferences);
        }
        gd_close(&a.game);
        SetupResult setup = setup_run(&preferences, a.settings_path, &a.game, initial_error, use_legacy_profile);
        if (setup != SETUP_ACCEPT) {
            if (setup == SETUP_ERROR) fprintf(stderr, "Cannot open setup: %s\n", SDL_GetError());
            cleanup(&a);
            SDL_Quit();
            return setup == SETUP_CANCEL ? 0 : 1;
        }
        configured = opened = true;
    }
    if (!opened) {
        fprintf(stderr, "Cannot load original game data: %s\nUse --game-dir PATH.\n", a.game.error);
        if (!self_test && !engine_test && !doors_test && !smoke && !render_path)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "MistEngine", "Check the installed DOS game folder. Launch with --setup to select it or use --game-dir PATH.", NULL);
        cleanup(&a); return 1;
    }
    if (self_test) {
        bool ok = gd_verify(&a.game, stdout);
        if (!ok) fprintf(stderr, "%s\n", a.game.error);
        cleanup(&a); return ok ? 0 : 1;
    }
    if (engine_test) {
        bool ok = test_engine(&a); cleanup(&a); return ok ? 0 : 1;
    }
    if (doors_test) {
        bool ok = test_doors(&a); cleanup(&a); return ok ? 0 : 1;
    }
    /* Keep standalone captures and legacy smoke checks reproducible. */
    ExperienceProfile profile = configured ? preferences.profile
        : ((!render_path && !smoke) || settings_path) ? player_preferences_read(a.settings_path,a.game.directory,&preferences)
        : PROFILE_ENHANCED;
    a.graphics = preferences.graphics;
    a.party_identify=preferences.party_identify;
    a.improved_plane=preferences.improved_plane;
    a.improved_archery=preferences.improved_archery;
    a.improved_weapons=preferences.improved_weapons;
    a.improved_pursuit=preferences.improved_pursuit;
    a.ascending_ac=preferences.ascending_ac;
    a.improved_multiclass=preferences.improved_multiclass;
    a.improved_saves=preferences.improved_saves;
    a.improved_companions=preferences.improved_companions;
    a.expanded_thief=preferences.expanded_thief;
    a.improved_lockpicking=preferences.improved_lockpicking;
    a.expanded_warrior=preferences.expanded_warrior;
    a.improved_equipment=preferences.improved_equipment;
    if (profile_override >= 0) profile = (ExperienceProfile)profile_override;
    if (preferences.audio.present) {
        if (!volume_override) a.audio.music_volume = preferences.audio.music;
        if (!effects_override) a.audio.effects_volume = preferences.audio.effects;
        a.audio.music_muted = mute_music || preferences.audio.mute_music;
        audio_mute_effects(&a.audio, mute_effects || preferences.audio.mute_effects);
    }
    if (a.game.game_id==GD_STRAHD) {
        dos_read(&a.dos,use_preferences ? a.settings_path : NULL);
        a.classic_continuous=!a.dos.bytes[DOS_STEP];
        a.dos.old_music=a.audio.music_muted;
        a.dos.old_sound=a.audio.effects_muted;
    }
    if (!select_profile(&a, profile)) {
        fprintf(stderr, "Cannot allocate Classic framebuffer\n");
        cleanup(&a); return 1;
    }
    if (configured) {
        if (!roland_rom_dir) roland_rom_dir = preferences.paths[SETUP_ROMS];
        if (!roland_library) roland_library = preferences.paths[SETUP_LIBRARY];
        if (!music_override) music_backend = preferences.backend;
    }
    ApplicationFlow flow = {.rom_dir = roland_rom_dir, .library = roland_library, .requested = music_backend,
                            .preferences = configured && !smoke ? &preferences : NULL};
    if (!audio_configure_music(&a.audio, &a.game, music_backend, roland_rom_dir, roland_library,
                               flow.music_error, sizeof(flow.music_error)))
        fprintf(stderr, "%s music unavailable. %s. Falling back to AdLib music.\n",
                music_backend == MUSIC_MT32 ? "MT-32" : "CM-32L", flow.music_error);
    uint32_t intro_seed = 0;
    if (show_intro) {
        intro_seed = (uint32_t)SDL_GetTicksNS();
        IntroExit result = intro_play(&a.game, &a.audio, smoke);
        if (result == INTRO_ERROR) fprintf(stderr, "Introduction unavailable: %s\n", a.game.error);
        if (result == INTRO_ERROR || result == INTRO_QUIT || (!campaign && !new_party && load_slot < 0)) {
            cleanup(&a);
            SDL_Quit();
            return result == INTRO_ERROR ? 1 : 0;
        }
    }
    if (scene_path) {
        char error[160];
        if (!scene_load(&a.scene,&a.game,scene_path,error)) {
            fprintf(stderr,"Cannot load scene: %s\n",error);
            cleanup(&a); return 1;
        }
        a.scene_enabled = true;
    }
    a.frame = calloc(SCREEN_W*SCREEN_H, sizeof(*a.frame));
    a.walls = calloc(a.game.resources[4].count, sizeof(*a.walls));
    uint32_t seed = show_intro ? intro_seed : (uint32_t)SDL_GetTicksNS();
    if (!a.frame || !a.walls
        || (!integrated && !new_party && load_slot < 0
            && !(campaign ? start_campaign(&a, seed) : load_level(&a, initial_level)))) {
        fprintf(stderr, "Cannot initialize scene: %s\n", a.game.error); cleanup(&a); return 1;
    }
    if (load_slot >= 0) {
        SaveResult result = load_adventure(&a, (unsigned)load_slot);
        if (result != SAVE_OK) {
            fprintf(stderr, "Cannot load slot %d: %s\n", load_slot+1, save_message(result));
            cleanup(&a); return 1;
        }
    }
    if (developer && campaign && a.profile==PROFILE_ENHANCED && SDL_getenv("MIST_GFX04_REVIEW")) {
        a.campaign.assassin_hp=0;
        campaign_finish(&a.campaign);
        const char *watch=SDL_getenv("MIST_GFX04_REVIEW");
        bool village=!strcmp(watch,"village"), yard=!strcmp(watch,"yard");
        if (!load_level(&a,village ? 11 : CHURCH_GROUNDS)) { cleanup(&a); return 1; }
        a.campaign.hour=23;
        a.campaign.hour_elapsed=55.015;
        active_npcs(&a)->entry_hour=23;
        a.x=18.5; a.y=61.5; a.yaw=276*PI/180; a.pitch=.67;
        if (village || yard) {
            a.campaign.hour=active_npcs(&a)->entry_hour=11;
            a.campaign.hour_elapsed=0;
            a.x=village ? 62.5 : 19.5;
            a.y=village ? 59.5 : 45;
            a.yaw=(village ? 151 : 270)*PI/180;
            a.pitch=village ? -.05 : -.06;
        } else if (!strcmp(watch,"close")) {
            a.x=16; a.y=57; a.yaw=287*PI/180; a.pitch=.81;
        } else if (!strcmp(watch,"far")) {
            a.x=42; a.y=59; a.yaw=222*PI/180; a.pitch=.56;
        }
        a.developer=false; /* Keep only the isolated paths and use normal controls. */
        a.graphics=(GraphicsSettings){{1,0,0,2,2,2,0,1,1,2,1,1,1,1,0,1}};
        a.graphics.value[FX_MOTION]=1;
        a.graphics.value[FX_WEATHER]=(village || yard) ? 0 : 2;
        a.graphics.value[FX_LIGHTNING]=0;
        if (!strcmp(watch,"solitary")) a.graphics.value[FX_BELL]=BELL_SOLITARY;
        if (!player_position_clear(&a,a.x,a.y)) { cleanup(&a); return 1; }
        npc_project_to_map(active_npcs(&a),&a.map,a.level,a.x,a.y);
    }
    if (new_party) init_creation(&a, seed);
    if (camera_set) {
        if (camera_pose[0] < 0 || camera_pose[0] >= a.map.width
            || camera_pose[1] < 0 || camera_pose[1] >= a.map.height
            || !walkable(&a, camera_pose[0], camera_pose[1])
            || (developer && a.campaign.active && !player_position_clear(&a, camera_pose[0], camera_pose[1]))) {
            fprintf(stderr, "Inspection camera must fit on the map floor\n"); cleanup(&a); return 2;
        }
        a.x = camera_pose[0]; a.y = camera_pose[1]; a.yaw = fmod(camera_pose[2], 360.0) * PI / 180.0;
    }
    if (developer && camera_set) {
        NpcArea *area = active_npcs(&a);
        if (area) npc_project_to_map(area, &a.map, a.level, a.x, a.y);
        if (opening_encounter(&a))
            npc_project_pose(&a.opening_pose, &a.map.placements[a.campaign.assassin]);
        npc_project_idle(&a.game, &a.map, a.animation[a.level], a.x, a.y);
    }
    if (pitch_set) a.pitch = render_pitch*PI/180;
    if (preview_step >= 0) {
        int index = target_door(&a);
        if (index < 0) { fprintf(stderr,"No nearby original door to preview\n"); cleanup(&a); return 1; }
        WorldDoor *state = door_state(&a,index);
        state->fraction = 1-preview_step/8.0; state->moving = false;
        state->target_open = preview_step == 0;
        a.door_open[index] = state->fraction;
    }
    for (unsigned i = 0; i < a.game.image_count; ++i)
        if (a.game.images[i].archive == 0 && a.game.images[i].index == 63) { a.image = i; break; }
    if (save_slot >= 0) {
        SaveResult result = save_adventure(&a, (unsigned)save_slot, false);
        if (result != SAVE_OK) {
            fprintf(stderr, "Cannot save slot %d: %s\n", save_slot+1, save_message(result));
            cleanup(&a); return 1;
        }
    }
    if (render_path) {
#ifdef MIST_METAL
        if (a.profile == PROFILE_ENHANCED && a.graphics.value[FX_RENDERER] == 2)
            a.gpu = metal_sprites_open();
#endif
        if (inspection_hour >= 0) a.campaign.hour = (unsigned)inspection_hour;
        if (hide_scenery)
            for (unsigned i = 0; i < a.map.placement_count; ++i)
                if (a.map.placements[i].kind == GD_PLACEMENT_AUXILIARY) a.map.placements[i].hidden = true;
        render(&a);
        if (developer) {
            bool raw = classic_adventure(&a);
            printf("DEV MAP %u X %.6f Y %.6f YAW %.3f PITCH %.3f %s %ux%u\n",
                   a.level, a.x, a.y, a.yaw*180/PI, a.pitch*180/PI,
                   a.profile == PROFILE_CLASSIC ? "CLASSIC" : "ENHANCED",
                   raw ? CLASSIC_W : SCREEN_W, raw ? CLASSIC_H : SCREEN_H);
            for (unsigned i = 0; i < a.map.placement_count && i < 4096; ++i) {
                char line[160];
                developer_object(&a, i, line, sizeof(line));
                puts(line);
            }
        }
        bool ok = write_ppm(&a, render_path);
        if (!ok) fprintf(stderr, "Cannot write frame: %s\n", render_path);
        cleanup(&a); return ok ? 0 : 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); cleanup(&a); return 1; }
    SDL_Window *window = SDL_CreateWindow("MistEngine v0.3.0-beta.2 | Kingdoms in the Mist", 1280, 800,
                                         SDL_WINDOW_RESIZABLE | (smoke ? SDL_WINDOW_HIDDEN : 0));
    branding_window_icon(window);
    SDL_Renderer *renderer = NULL;
    SDL_Texture *screen = NULL, *raster = NULL;
    if (!window || !SDL_SetWindowMinimumSize(window, CLASSIC_W, CLASSIC_DISPLAY_H)
        || !open_display(window,false,false,&renderer,&screen,&raster)
        || !switch_display(&a,&flow,window,false,&renderer,&screen,&raster)) {
        fprintf(stderr, "Native window/renderer: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer); SDL_DestroyWindow(window); cleanup(&a); SDL_Quit(); return 1;
    }
    if (!smoke) SDL_RaiseWindow(window);
    if (integrated) {
        if (!menu_open(&flow.menu, &a.game)) {
            fprintf(stderr, "Original main menu unavailable: %s\n", a.game.error[0] ? a.game.error : SDL_GetError());
            menu_close(&flow.menu);
            SDL_DestroyTexture(raster); SDL_DestroyTexture(screen); SDL_DestroyRenderer(renderer);
            SDL_DestroyWindow(window); cleanup(&a); SDL_Quit(); return 1;
        }
        if (skip_intro) enter_menu(&a, &flow, false);
        else flow.state = APPLICATION_INTRO;
    }
    if (!audio_open(&a.audio)) fprintf(stderr, "Sound unavailable: %s\n", SDL_GetError());
    if (a.audio.stream && a.game.game_id==GD_STRAHD) {
        audio_load_rain(&a.audio,SDL_GetBasePath(),argv[0]);
        audio_load_bell(&a.audio,SDL_GetBasePath(),argv[0]);
        if (!a.audio.rain && a.profile==PROFILE_ENHANCED)
            fprintf(stderr,"Rain ambience unavailable. Check woodland-rain.wav beside the executable.\n");
    }
    if (!integrated && campaign && !smoke && !camera_set && load_slot < 0 && opening_encounter(&a))
        opening_reply(&a,opening_line(&a.campaign,false));
    double previous = SDL_GetTicksNS()/1e9;
    unsigned frames = 0, menu_frames = 0, quick_frames = 0;
    bool page_layout=false;
    bool raw_layout = false, window_failed = false;
    const char *trace_option=SDL_getenv("MIST_FRAME_TRACE");
    FrameHistory *history=trace_option && !strcmp(trace_option,"1") ? calloc(1,sizeof(*history)) : NULL;
    if (history) history->origin=SDL_GetTicksNS();
    unsigned refresh=0;
    while (a.running) {
        Uint64 frame_start = SDL_GetTicksNS();
        collect_deaths(&a);
        if (a.defeated) {
            measuring_frame=NULL;
            raw_layout=a.profile==PROFILE_CLASSIC;
            page_layout=false;
            if (!application_layout(renderer,raw_layout) ||
                !defeat_play(&a,window,renderer,raw_layout ? raster : screen,smoke)) {
                fprintf(stderr,"Death sequence unavailable: %s\n",a.game.error);
                window_failed=true; break;
            }
            if (!a.running) break;
            reset_session(&a,window);
            if (!integrated && !menu_open(&flow.menu,&a.game)) { window_failed=true; break; }
            integrated=true;
            flow.replay=flow.confirm_return=false;
            flow.notice=NULL;
            if (skip_intro) enter_menu(&a,&flow,false);
            else flow.state=APPLICATION_INTRO;
            previous=SDL_GetTicksNS()/1e9;
            continue;
        }
        dispatch_death_remark(&a);
        if (a.heart_pending && !a.pending_cinematic && a.dialogue.stage==DIALOGUE_CLOSED) {
            a.heart_pending=false;
            classic_stop_travel(&a);
            a.enhanced_pad=(ClassicHit){0};
            Uint64 paused_at=SDL_GetTicksNS();
            if (heart_play(&a.game,&a.audio,renderer,smoke)==INTRO_QUIT) break;
            if (a.audio.score_deadline) a.audio.score_deadline+=SDL_GetTicksNS()-paused_at;
            SDL_PumpEvents();
            SDL_FlushEvents(SDL_EVENT_KEY_DOWN,SDL_EVENT_TEXT_INPUT);
            SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION,SDL_EVENT_MOUSE_WHEEL);
            quarantine_held_input(&a.pause,SDL_GetKeyboardState(NULL),SDL_GetMouseState(NULL,NULL));
            if (!application_layout(renderer,raw_layout)) { window_failed=true; break; }
            frame_start=SDL_GetTicksNS();
            previous=frame_start/1e9;
        }
        if (a.pending_cinematic) {
            sample_frame_stats(&a, frame_start, false);
            IntroExit movie = play_pending_cinematic(&a,window,renderer,smoke);
            if (movie == INTRO_QUIT || movie == INTRO_FINISHED) break;
            raw_layout = classic_display(&a);
            if (!SDL_SetWindowMinimumSize(window, CLASSIC_W, CLASSIC_DISPLAY_H)
                || !application_layout(renderer, raw_layout)) {
                fprintf(stderr, "Presentation failed: %s\n", SDL_GetError()); window_failed = true; break;
            }
            frame_start = SDL_GetTicksNS();
            previous = frame_start/1e9;
        }
        if (integrated && flow.state == APPLICATION_INTRO) {
            IntroExit result = intro_play_menu(&a.game, &a.audio, window, renderer, smoke, flow.replay);
            if (result == INTRO_QUIT) break;
            if (result == INTRO_ERROR) {
                fprintf(stderr, "Introduction unavailable: %s\n", a.game.error);
                if (smoke) { frames = 0; break; }
                flow.notice = "Intro unavailable";
            }
            enter_menu(&a, &flow, !flow.replay && result == INTRO_COMPLETE);
            raw_layout = result != INTRO_ERROR; /* Successful playback used the title display geometry. */
            frame_start = SDL_GetTicksNS();
            previous = frame_start/1e9;
        }
        bool before_title = integrated && flow.state == APPLICATION_MENU;
        bool before_classic = (dos_menu(&a) || classic_adventure(&a) || (a.view == MAP && a.campaign.active)) && !flow.confirm_return;
        a.classic_pointer.active = before_classic;
        if ((before_title || before_classic) != raw_layout) {
            raw_layout = before_title || before_classic;
            if (!application_layout(renderer, raw_layout)) {
                fprintf(stderr, "Presentation failed: %s\n", SDL_GetError()); window_failed = true; break;
            }
        }
        if (smoke && integrated && flow.state == APPLICATION_MENU && menu_frames) {
            SDL_Event simulated = {0}; simulated.type = SDL_EVENT_KEY_DOWN;
            simulated.key.key = SDLK_DOWN;
            for (unsigned i = 0; i <= MENU_QUICK; ++i)
                if (!SDL_PushEvent(&simulated)) { a.running = false; break; }
            simulated.key.key = SDLK_RETURN;
            if (!a.running || !SDL_PushEvent(&simulated)) { frames = 0; break; }
        } else if (smoke && !integrated) {
            SDL_Event simulated = {0}; simulated.type = SDL_EVENT_KEY_DOWN;
            simulated.key.key = frames == 0 ? SDLK_2 : frames == 1 ? SDLK_3 : SDLK_1;
            if (!SDL_PushEvent(&simulated)) { frames = 0; break; }
        }
        SDL_Event event;
        /* A layout change can end polling before SDL's batch sentinel. A smoke
           key queued behind it still belongs to this simulated frame. */
        bool retry_poll = smoke && !integrated;
        while (!a.defeated) {
            if (!SDL_PollEvent(&event)) {
                if (!retry_poll || !SDL_HasEvent(SDL_EVENT_KEY_DOWN)) break;
                retry_poll = false;
                continue;
            }
            if (a.audio.score_deadline &&
                ((event.type>=SDL_EVENT_KEY_DOWN && event.type<=SDL_EVENT_TEXT_INPUT) ||
                 (event.type>=SDL_EVENT_MOUSE_MOTION && event.type<=SDL_EVENT_MOUSE_WHEEL))) continue;
            bool adventure_input = (!integrated || in_campaign(flow.state)) && !flow.confirm_return;
            if ((event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT)
                || event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_WINDOW_MOUSE_LEAVE)
                a.enhanced_pad=(ClassicHit){0};
            /* Convert a copy. The hit tester consumes the original event. */
            if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                a.creation.class_focus = 0;
                a.pointer_outside=true;
                a.inventory_item_cursor=false;
                if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) { a.carry_resume_capture=false; a.carry_aim_item=0; }
            } else if (event.type==SDL_EVENT_MOUSE_MOTION || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN
                       || event.type==SDL_EVENT_MOUSE_BUTTON_UP) {
                SDL_Event logical=event;
                if (!a.captured && SDL_ConvertEventToRenderCoordinates(renderer,&logical)) {
                    bool motion=event.type==SDL_EVENT_MOUSE_MOTION;
                    a.pointer_x=motion ? logical.motion.x : logical.button.x;
                    a.pointer_y=motion ? logical.motion.y : logical.button.y;
                    a.pointer_outside=false;
                }
            }
            if (adventure_input && a.profile==PROFILE_CLASSIC && !a.pause.options
                && event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_LEFT) {
                /* C+19dec uses the chosen number of timer ticks. Do not
                   change SDL's global double-click policy for other profiles. */
                Uint64 now=event.button.timestamp ? event.button.timestamp : SDL_GetTicksNS();
                Uint64 interval=(Uint64)a.dos.bytes[DOS_CLICK]*54925000u;
                bool twice=a.dos.click_at && now-a.dos.click_at<=interval
                    && fabs(event.button.x-a.dos.click_x)<8 && fabs(event.button.y-a.dos.click_y)<8;
                /* Preserve explicit repeats across a reply transition.
                   The new panel may have a different hit rectangle. */
                if (a.dialogue.stage==DIALOGUE_CLOSED || event.button.clicks<=1)
                    event.button.clicks=twice ? 2 : 1;
                a.dos.click_at=twice ? 0 : now;
                a.dos.click_x=event.button.x;
                a.dos.click_y=event.button.y;
            }
            if (inspect_event(&a,adventure_input,&event)) continue;
            observation_event(&a,adventure_input,&event);
            if (inventory_drag_event(&a,window,renderer,event)) continue;
            if (a.eye.active) {
                if (event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    end_eye(&a);
                    continue;
                }
                if (event.type==SDL_EVENT_MOUSE_MOTION || event.type==SDL_EVENT_MOUSE_WHEEL) continue;
            }
            if (adventure_pause_event(&a, &flow, window, renderer, adventure_input, before_classic, event)) continue;
            if (integrated || flow.confirm_return || a.pause.mode != PAUSE_CLOSED) {
                ApplicationState before = flow.state;
                bool confirming = flow.confirm_return;
                bool consumed = application_event(&a, &flow, window, renderer, event);
                if (before != flow.state || flow.confirm_return != confirming) break;
                if (consumed) continue;
            }
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) a.running = false;
            else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                a.map_capture = a.map_relative = false;
                a.inventory_resume_capture = false;
                a.spellbook_resume_capture = false;
                a.slots.resume_capture = false;
                a.enhanced_capture = false;
                a.mist_resume_capture = false;
                classic_cancel_items(&a);
                classic_stop_travel(&a);
                a.classic_travel.relative = false;
                a.classic_pointer = (ClassicPointer){0};
                capture(&a, window, false);
            }
            else if (a.view==MAP && a.note_edit && event.type==SDL_EVENT_TEXT_INPUT)
                chart_input(&a,event.text.text);
            else if (a.view==MAP && a.campaign.active && a.profile==PROFILE_ENHANCED &&
                     event.type==SDL_EVENT_MOUSE_MOTION) {
                chart_hover(&a,(int)event.motion.x,(int)talk_y(&a,event.motion.y));
            }
            else if (a.view==MAP && a.campaign.active && event.type==SDL_EVENT_MOUSE_WHEEL) {
                float dy=event.wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
                if (dy) chart_key(&a,window,dy>0 ? SDLK_PLUS : SDLK_MINUS);
            }
            else if (a.view==MAP && a.campaign.active && event.type==SDL_EVENT_KEY_DOWN && event.key.repeat) {
                SDL_Keycode key=event.key.key;
                if (key==SDLK_UP || key==SDLK_DOWN || key==SDLK_LEFT || key==SDLK_RIGHT) chart_key(&a,window,key);
            }
            else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && developer_key(&a, event.key.key)) { }
            else if (before_classic && a.view != MAP && classic_event(&a, window, renderer, event)) { }
            else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (!adventure_input || !grid_key_event(&a,&event.key))
                    key_event(&a, window, event.key.key);
            }
            else if (event.type == SDL_EVENT_TEXT_INPUT && a.creation.stage == CREATION_NAME)
                creation_text(&a, event.text.text);
            else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                if (a.slots.mode != SLOTS_CLOSED) continue;
                if (a.game.bard_mode && a.creation.stage==CREATION_CLASS && a.creation.table &&
                    SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
                    a.creation.class_focus=class_focus(&a,event.motion.x,event.motion.y);
                    continue;
                }
                if (a.dialogue.stage != DIALOGUE_CLOSED) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
                        a.talk.pointer_x = event.motion.x;
                        a.talk.pointer_y = talk_y(&a,event.motion.y);
                    }
                } else if (a.inventory_open) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer,&event))
                        inventory_motion(&a,event.motion.x,event.motion.y);
                } else if (a.spellbook_open) {
                    a.book_hover=0;
                    if (SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
                        int row=(int)event.motion.y/HUD_SCALE-BOOK_ROW;
                        if (row>=0 && row<SPELLS_PER_TIER*BOOK_ROW_HEIGHT &&
                            event.motion.x>=BOOK_LEFT*HUD_SCALE && event.motion.x<278*HUD_SCALE)
                            a.book_hover=1+row/BOOK_ROW_HEIGHT;
                    }
                } else mouse_look(&a, event.motion.xrel, event.motion.yrel);
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT
                     && a.pending_spell) {
                a.wand_slot=a.pending_spell=0;
                say(&a, "SPELL CANCELLED");
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT
                     && a.inventory_open) {
                if (SDL_ConvertEventToRenderCoordinates(renderer,&event))
                    inventory_right_click(&a,window,event.button.x,event.button.y);
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT
                     && !a.captured && can_pause_adventure(&a) && show_hud(&a) && !before_classic) {
                if (SDL_ConvertEventToRenderCoordinates(renderer,&event))
                    enhanced_panel_click(&a,window,event.button.x,event.button.y,true);
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
                if (a.slots.mode != SLOTS_CLOSED) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer, &event))
                        click_slots(&a, window, event.button.x, event.button.y);
                } else if (a.help) continue;
                else if (a.creation.stage != CREATION_CLOSED) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer, &event))
                        click_creation(&a, window, event.button.x, event.button.y);
                } else if (a.spellbook_open) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer, &event))
                        click_spellbook(&a, window, event.button.x, event.button.y);
                } else if (a.inventory_open) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                        if (a.profile == PROFILE_CLASSIC)
                            classic_inventory_click(&a, window, event.button.x, event.button.y);
                        else inventory_press(&a, window, event.button.x, event.button.y);
                    }
                } else if (a.dialogue.stage != DIALOGUE_CLOSED) {
                    /* Do not carry the second press of a double-click into a new reply. */
                    if (a.dialogue.stage==DIALOGUE_REPLY && event.button.clicks>1) continue;
                    if (SDL_ConvertEventToRenderCoordinates(renderer, &event)) {
                        click_dialogue(&a, event.button.x, talk_y(&a,event.button.y));
                    }
                } else if (a.view == EXPLORE) {
                    if (!a.captured && show_hud(&a) && !adventure_click(renderer, &event, before_classic)) continue;
                    if (event.button.clicks>1 && a.game.druid_mode && !a.captured &&
                        event.button.x>=SHAPE_X && event.button.x<SHAPE_X+SHAPE_W &&
                        event.button.y>=SHAPE_Y && event.button.y<SHAPE_Y+7*SHAPE_H && druid_party(&a.campaign)) continue;
                    click_gameplay(&a, window, event.button.x, event.button.y);
                }
                else if (a.view == MAP && a.campaign.active) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer,&event))
                        chart_click(&a,window,(int)event.button.x,(int)talk_y(&a,event.button.y));
                }
                else if (a.view == MAP && !a.campaign.active) {
                    SDL_ConvertEventToRenderCoordinates(renderer, &event);
                    int scale = (int)fmin((VIEW_W-64)/(double)a.map.width, (VIEW_H-36)/(double)a.map.height);
                    if (scale < 1) scale = 1;
                    int ox = VIEW_X+(VIEW_W-(int)a.map.width*scale)/2;
                    int oy = VIEW_Y+(VIEW_H-(int)a.map.height*scale)/2;
                    double x = (event.button.x-ox)/scale, y = (event.button.y-oy)/scale;
                    if (x >= 0 && y >= 0 && x < a.map.width && y < a.map.height && !material(&a, (int)x, (int)y)) {
                        a.x = floor(x)+0.5; a.y = floor(y)+0.5; a.view = EXPLORE;
                    }
                }
            }
            dialogue_capture(&a,window);
            collect_deaths(&a);
            if (a.defeated || a.heart_pending || a.pending_cinematic || (a.view != MAP && classic_adventure(&a) != before_classic)
                || classic_display(&a) != raw_layout) break;
        }
        collect_deaths(&a);
        if (a.defeated || a.pending_cinematic || (a.heart_pending && a.dialogue.stage==DIALOGUE_CLOSED)) continue;
        if (flow.state == APPLICATION_EXIT) break;
        if (integrated) {
            application_update(&a, &flow, window, SDL_GetTicksNS());
            if (flow.state == APPLICATION_EXIT) break;
            if (flow.state == APPLICATION_INTRO) continue;
        }
        if (smoke && !integrated && a.view != (frames == 0 ? MAP : frames == 1 ? ART : EXPLORE)) {
            fprintf(stderr, "Native view-switch event failed\n"); frames = 0; break;
        }
        FrameTiming timing;
        if (history) {
            timing=(FrameTiming){.begin=frame_start,.input=SDL_GetTicksNS()};
            measuring_frame=&timing;
        }
        if (a.pause.graphics_open && a.pause.editor.deadline && SDL_GetTicks()>=a.pause.editor.deadline)
            graphics_event(&a,&flow,renderer,(SDL_Event){0});
        bool update_adventure = (!integrated || (in_campaign(flow.state) && !flow.confirm_return))
            && (smoke || (SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS));
        step_adventure_frame(&a, window, update_adventure, before_classic, SDL_GetKeyboardState(NULL),
                             SDL_GetTicksNS()/1e9, &previous);
        collect_deaths(&a);
        if (a.defeated) { measuring_frame=NULL; continue; }
        if (history) timing.simulation=SDL_GetTicksNS();
        sample_frame_stats(&a, frame_start, update_adventure && !flow.confirm_return);
        if (update_adventure && !a.audio.score_deadline) dialogue_sound(&a);
        weather_audio(&a,update_adventure && !a.scene_enabled && a.view==EXPLORE);
        bool score_wait = a.audio.score_deadline != 0;
        if (!audio_pump(&a.audio, &a.game)) {
            fprintf(stderr, "Sound playback stopped: %s\n", SDL_GetError());
            audio_close(&a.audio);
        }
        if (score_wait && !a.audio.score_deadline) {
            classic_stop_travel(&a);
            a.enhanced_pad=(ClassicHit){0};
            quarantine_held_input(&a.pause,SDL_GetKeyboardState(NULL),SDL_GetMouseState(NULL,NULL));
        }
        if (!switch_display(&a,&flow,window,raw_layout,&renderer,&screen,&raster)) {
            fprintf(stderr, "Display recovery failed: %s\n", SDL_GetError());
            window_failed = true; break;
        }
        SDL_Texture *active = screen;
        uint32_t *pixels = a.frame;
        unsigned pitch = SCREEN_W*4;
        bool show_title = integrated && flow.state == APPLICATION_MENU;
        bool show_classic = classic_display(&a) && !flow.confirm_return;
        if (!show_classic) {
            classic_leave_relative(&a, window);
            a.classic_pointer.active = a.classic_pointer.visible = false;
            if (!a.inventory_open) classic_cancel_items(&a);
        } else a.classic_pointer.active = classic_adventure(&a);
        /* Inventory and books have a high resolution text canvas but
           the original 4:3 presentation. SDL inverts this scale on input. */
        bool page=!show_classic && !show_title && !flow.confirm_return &&
            a.profile==PROFILE_CLASSIC && (a.inventory_open || a.spellbook_open);
        if ((show_title || show_classic) != raw_layout || page!=page_layout) {
            page_layout=page;
            raw_layout = show_title || show_classic;
            if (!(page ? SDL_SetRenderLogicalPresentation(renderer,SCREEN_W,SCREEN_W*3/4,SDL_LOGICAL_PRESENTATION_LETTERBOX)
                       : application_layout(renderer,raw_layout)) ||
                !SDL_SetRenderScale(renderer,1.f,page ? 1.2f : 1.f)) {
                fprintf(stderr, "Presentation failed: %s\n", SDL_GetError()); window_failed = true; break;
            }
        }
        if (show_classic && a.classic_pointer.active && !a.classic_pointer.visible &&
            a.campaign.cursor_item && !a.pointer_outside && !a.captured) {
            float x,y,u,v;
            SDL_GetMouseState(&x,&y);
            if (SDL_RenderCoordinatesFromWindow(renderer,x,y,&u,&v) && u>=0 && u<CLASSIC_W && v>=0 && v<CLASSIC_DISPLAY_H) {
                a.classic_pointer.x=(int)u;
                a.classic_pointer.y=(int)(v*CLASSIC_H/CLASSIC_DISPLAY_H);
                a.classic_pointer.visible=true;
            }
        }
        if (!raw_layout && effect(&a,FX_CRT)) {
            int w, h;
            if (SDL_GetRenderOutputSize(renderer,&w,&h)) {
                a.crt_reduced = w < SCREEN_W || h < SCREEN_H;
                a.crt_fractional = w*SCREEN_H < h*SCREEN_W ? w%SCREEN_W != 0 : h%SCREEN_H != 0;
            } else a.crt_reduced = true;
        }
        if (show_title) {
            unsigned entrance = flow.menu_started
                ? (unsigned)((SDL_GetTicksNS()-flow.menu_started)/cinematic_ns(1))+1 : MENU_ENTRANCE;
            menu_draw(&flow.menu, &a.game, flow.selected, entrance);
            if (entrance >= MENU_ENTRANCE) menu_shortcuts(&flow.menu, flow.selected, flow.notice);
            active = raster; pixels = flow.menu.frame; pitch = MENU_WIDTH*4;
            ++menu_frames;
        } else if (integrated || flow.confirm_return || a.pause.options) render_application_panel(&a, &flow);
        else render(&a);
        if (show_classic) { active = raster; pixels = a.classic_frame; pitch = CLASSIC_W*4; }
        bool held_sprite=false;
        if ((!integrated || in_campaign(flow.state)) && !flow.confirm_return && !show_classic && a.profile==PROFILE_ENHANCED && can_pause_adventure(&a)
            && a.pause.mode==PAUSE_CLOSED && !a.inventory_open && !a.spellbook_open && !a.pointer_outside) {
            if (a.carry_aim_item!=a.campaign.cursor_item) a.carry_aim_item=0;
            if (a.campaign.cursor_item && !a.carry_aim_item) {
                if (a.captured) { a.carry_resume_capture=true; capture(&a,window,false); }
                held_sprite=draw_carried_sprite(&a);
            } else if (a.carry_resume_capture) {
                a.carry_resume_capture=false;
                capture(&a,window,true);
            }
        }
        if (!a.captured) {
            bool software_cursor = held_sprite || (show_classic && classic_adventure(&a) && a.classic_pointer.visible
                && (a.classic_cursor.pixels || classic_holding(&a)))
                || (a.inventory_open && a.inventory_item_cursor && (!integrated || !flow.confirm_return));
            if (software_cursor && SDL_CursorVisible()) SDL_HideCursor();
            else if (!software_cursor && !SDL_CursorVisible()) SDL_ShowCursor();
        }
        measuring_frame=NULL;
        if (history) timing.render=SDL_GetTicksNS();
        bool displayed=SDL_UpdateTexture(active,NULL,pixels,(int)pitch);
        if (history) timing.upload=SDL_GetTicksNS();
        displayed=displayed && SDL_RenderClear(renderer) && SDL_RenderTexture(renderer,active,NULL,NULL);
        if (history) timing.submit=SDL_GetTicksNS();
        if (!displayed || !SDL_RenderPresent(renderer)) {
            if (a.display_accelerated) {
                a.graphics.value[FX_RENDERER] = 0;
                if (switch_display(&a,&flow,window,raw_layout,&renderer,&screen,&raster)) {
                    flow.profile_status = "PRESENTATION FAILED. USING SOFTWARE";
                    continue;
                }
            }
            fprintf(stderr, "Native render failed: %s\n", SDL_GetError()); window_failed = true; break;
        }
        ++frames;
        if (smoke && integrated && flow.state == APPLICATION_QUICK && ++quick_frames == 3) a.running = false;
        else if (smoke && !integrated && frames == 3) a.running = false;
        if (smoke && integrated && frames > 20) { frames = 0; break; }
        if (history) {
            timing.present=SDL_GetTicksNS();
            timing.area=a.level;
            timing.profile=a.profile;
            for (unsigned i=0;i<FX_COUNT;++i) timing.graphics[i]=(char)('0'+a.graphics.value[i]);
            int width=0,height=0;
            SDL_GetRenderOutputSize(renderer,&width,&height);
            timing.width=width;
            timing.height=height;
            SDL_GetRenderVSync(renderer,&timing.vsync);
            if (history->number%120==0) {
                const SDL_DisplayMode *mode=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
                refresh=mode ? (unsigned)(mode->refresh_rate*100+.5f) : 0;
            }
            timing.refresh=refresh;
            const char *name=SDL_GetRendererName(renderer);
            SDL_strlcpy(timing.backend,name ? name : "unknown",sizeof timing.backend);
        }
        Uint64 frame_elapsed = SDL_GetTicksNS() - frame_start;
        if (frame_elapsed < 8000000) {
            Uint64 remaining=8000000-frame_elapsed;
            if (update_adventure && a.profile==PROFILE_ENHANCED && can_pause_adventure(&a)
                && a.pause.mode==PAUSE_CLOSED) SDL_DelayPrecise(remaining);
            else SDL_DelayNS(remaining);
        }
        if (history) {
            timing.end=SDL_GetTicksNS();
            history->sample[history->number++%FRAME_HISTORY]=timing;
        }
    }
    measuring_frame=NULL;
    if (history && history->number) export_frames(history,a.save_path,a.game.directory);
    free(history);
    if (!SDL_CursorVisible()) SDL_ShowCursor();
    menu_close(&flow.menu);
    SDL_DestroyTexture(raster); SDL_DestroyTexture(screen); SDL_DestroyRenderer(renderer); SDL_DestroyWindow(window);
    if (smoke && integrated && quick_frames == 3)
        printf("{\"menu_frames\":%u,\"quick_start_frames\":%u,\"intro_requested\":%s}\n",
               menu_frames, quick_frames, skip_intro ? "false" : "true");
    else if (smoke && !integrated && frames == 3)
        puts("{\"sdl_window\":true,\"software_renderer\":true,\"views\":3,\"frames\":3,\"failures\":0}");
    cleanup(&a);
    SDL_Quit();
    if (window_failed || (smoke && !(integrated ? quick_frames == 3 : frames == 3))) return 1;
    return integrated || frames ? 0 : 1;
}

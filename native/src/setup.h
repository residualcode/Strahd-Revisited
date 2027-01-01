#ifndef STRAHD_SETUP_H
#define STRAHD_SETUP_H

#include "audio.h"
#include "profile.h"
#include "save.h"

typedef enum { SETUP_GAME, SETUP_ORIGINAL, SETUP_ROMS, SETUP_LIBRARY, SETUP_PATHS } SetupPath;
typedef struct {
    unsigned music, effects;
    bool mute_music, mute_effects, present;
} AudioDefaults;

/* Stored in this order as one optional, bounded preference record. */
enum { FX_MASTER, FX_CRT, FX_VIGNETTE, FX_LIGHT, FX_FOG, FX_VOLUME, FX_MODELS, FX_SKY, FX_RENDERER,
       FX_OUTDOORS, FX_ROADSIDE, FX_MOTION, FX_DISTANT, FX_ROOFS, FX_AIR, FX_LIGHTNING, FX_GOTHIC, FX_DETAIL, FX_WEAVE, FX_INTERIOR, FX_WEATHER, FX_CREATURE, FX_MISTS,
       FX_CANOPY, FX_LITTER, FX_CHAPEL, FX_VAULT, FX_SEEP, FX_SPLASH, FX_PAVING, FX_ASH, FX_BELL, FX_ASSIST, FX_OBSERVE_KEY, FX_SPELL, FX_COUNT };
enum { ASSIST_IMPROVED, ASSIST_ORIGINAL, ASSIST_EXACT };
enum { OBSERVE_C, OBSERVE_V, OBSERVE_OFF };
/* Zero is the default for an absent preference. Earlier parent gates still apply. */
enum { BELL_WATCHER, BELL_SOLITARY, BELL_OFF };
typedef struct { unsigned char value[FX_COUNT]; } GraphicsSettings;
static inline unsigned graphics_max(unsigned index) {
#ifndef MIST_METAL
    if (index == FX_RENDERER) return 1;
#endif
    static const unsigned char limit[FX_COUNT] = {1, 3, 3, 2, 2, 2, 1, 1, 2, 2, 1, 1, 1, 1, 2, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
    return index < FX_COUNT ? limit[index] : 0;
}

typedef struct {
    GraphicsSettings graphics;
    AudioDefaults audio;
    char paths[SETUP_PATHS][SAVE_PATH_SIZE];
    ExperienceProfile profile;
    MusicBackend backend;
    bool old_ways; /* Session only. Never encoded as a gameplay option. */
    bool party_identify, improved_plane, improved_archery, improved_weapons, improved_pursuit;
    bool ascending_ac, improved_multiclass, improved_saves, improved_companions;
    bool expanded_thief;
    WarriorMode expanded_warrior;
    bool improved_equipment, improved_lockpicking;
} SetupPreferences;

/* Direct launches without setup retain the legacy profile location. */
ExperienceProfile player_preferences_read(const char *settings,const char *original,SetupPreferences *prefs);
bool player_preferences_write(const char *settings,const char *original,const SetupPreferences *prefs);
ExperienceProfile preferences_read(const char *settings, const char *original, AudioDefaults *audio,
                                   GraphicsSettings *graphics);
bool preferences_write(const char *settings, const char *original, ExperienceProfile profile,
                       AudioDefaults audio, GraphicsSettings graphics);
ExperienceProfile defaults_read(const char *settings, const char *original, AudioDefaults *audio);
bool defaults_write(const char *settings, const char *original, ExperienceProfile profile, AudioDefaults audio);
bool setup_preferences_read(const char *settings, SetupPreferences *out);
bool setup_preferences_write(const char *settings, const SetupPreferences *prefs);
/* Validate the campaign and title prerequisites of an already-open installation. */
bool setup_validate_game(GameData *game);

/* On acceptance, transfers validated game data and preferences to the caller. */
typedef enum { SETUP_ACCEPT, SETUP_CANCEL, SETUP_ERROR } SetupResult;
typedef struct {
    GdGameId selected;
    SetupPreferences prefs[3];
    char settings[3][SAVE_PATH_SIZE], saves[3][SAVE_PATH_SIZE];
    SetupPreferences experimental;
    char experimental_settings[SAVE_PATH_SIZE], experimental_saves[SAVE_PATH_SIZE];
    bool old_ways, initialized, create_party;
    bool (*validate)(GdGameId id, const char *path, bool create_party);
} GameSetup;

SetupResult setup_games(GameSetup *games);
SetupResult setup_run(SetupPreferences *preferences, const char *settings, GameData *game,
                      const char *initial_error, bool use_legacy_profile);

#endif

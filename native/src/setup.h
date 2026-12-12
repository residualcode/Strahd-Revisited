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

typedef struct {
    AudioDefaults audio;
    char paths[SETUP_PATHS][SAVE_PATH_SIZE];
    ExperienceProfile profile;
    MusicBackend backend;
} SetupPreferences;

/* Direct launches without setup retain the legacy profile location. */
ExperienceProfile defaults_read(const char *settings, const char *original, AudioDefaults *audio);
bool defaults_write(const char *settings, const char *original, ExperienceProfile profile, AudioDefaults audio);
bool setup_preferences_read(const char *settings, SetupPreferences *out);
bool setup_preferences_write(const char *settings, const SetupPreferences *prefs);
/* Validate the campaign and title prerequisites of an already-open installation. */
bool setup_validate_game(GameData *game);

/* On acceptance, transfers validated game data and preferences to the caller. */
typedef enum { SETUP_ACCEPT, SETUP_CANCEL, SETUP_ERROR } SetupResult;
SetupResult setup_run(SetupPreferences *preferences, const char *settings, GameData *game,
                      const char *initial_error, bool use_legacy_profile);

#endif

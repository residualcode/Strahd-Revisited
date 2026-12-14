#ifndef STRAHD_SAVE_H
#define STRAHD_SAVE_H

#include "npc.h"
#include "world_state.h"

/* Versions 1 and 2 have exactly two 294-byte records in the prefix. */
enum { SAVE_LEGACY_MEMBERS = 2 };
enum { SAVE_SLOTS = 6, SAVE_PATH_SIZE = 4096, SAVE_MAX_DROPS = 4096 };

typedef struct { unsigned area; GdPlacement placement; } DroppedItem;

/* A borrowed view when writing, separately owned state when reading. */
typedef struct {
    Campaign campaign;
    unsigned level, member;
    double x, y, yaw, pitch;
    AnimationClock opening_clock;
    NpcActor opening;
    GdPlacement loot[CAMPAIGN_DROPS];
    AnimationClock *animation;
    WorldState world;
    NpcWorld npcs;
    DroppedItem *drops;
    unsigned drop_count;
} SavedAdventure;

typedef enum {
    SAVE_OK, SAVE_EMPTY, SAVE_OCCUPIED, SAVE_DIRECTORY, SAVE_IO, SAVE_CORRUPT,
    SAVE_VERSION, SAVE_DATA, SAVE_INVALID, SAVE_MEMORY
} SaveResult;

typedef struct {
    SaveResult status;
    unsigned level, hour, count;
    char names[PARTY_CAPACITY][17];
} SaveSlot;

bool developer_path(char path[SAVE_PATH_SIZE], bool child);
const char *save_message(SaveResult result);
/* Resolve a dedicated directory, creating only its final component on request. */
SaveResult save_directory(const char *path, const char *original, bool create,
                          char resolved[SAVE_PATH_SIZE]);
SaveSlot save_peek(const char *directory, unsigned slot);
SaveResult save_write(const char *directory, unsigned slot, bool overwrite,
                      GameData *game, SavedAdventure *state);
SaveResult save_read(const char *directory, unsigned slot, GameData *game, SavedAdventure *out);
void save_free(SavedAdventure *state);

#endif

#ifndef STRAHD_SAVE_H
#define STRAHD_SAVE_H

#include "npc.h"
#include "world_state.h"

/* Versions 1 and 2 have exactly two 294-byte records in the prefix. */
enum { SAVE_LEGACY_MEMBERS = 2 };
enum { SAVE_SLOTS = 6, SAVE_PATH_SIZE = 4096, SAVE_MAX_DROPS = 4096 };

typedef struct { unsigned area; GdPlacement placement; } DroppedItem;

/* All 32 original areas fit a 128-square grid. Allocate only visited areas. */
enum { CHART_AREAS = 32, CHART_SIDE = 128, CHART_BYTES = CHART_SIDE*CHART_SIDE/8 };
enum { CHART_NOTES=64, CHART_LABEL=24 };
typedef struct { uint8_t level,x,y; char label[CHART_LABEL+1]; } ChartNote;
#include <stdlib.h>
#include <string.h>
#include "notebook.h"
typedef struct {
    uint8_t *area[CHART_AREAS];
    unsigned count;
    ChartNote notes[CHART_NOTES];
} Exploration;
void exploration_free(Exploration *history);
bool save_frame_trace(const char *,const char *,const char *,size_t,char [96]);
bool save_combat_export(const char *,const char *,const char *,size_t,char [96]);
bool save_map_image(const char *saves, const char *original, const char *stem, const void *png,
                    size_t length, char result[96]);

/* A borrowed view when writing, separately owned state when reading. */
typedef struct {
    Campaign campaign;
    Exploration history;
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
    const Notebook *writing;
} SavedAdventure;

typedef enum {
    SAVE_OK, SAVE_EMPTY, SAVE_OCCUPIED, SAVE_DIRECTORY, SAVE_IO, SAVE_CORRUPT,
    SAVE_VERSION, SAVE_DATA, SAVE_INVALID, SAVE_MEMORY, SAVE_EQUIPMENT, SAVE_BARD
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
SaveSlot save_peek(const char *directory, unsigned slot, unsigned levels);
SaveResult save_read_book(const char *,unsigned,GameData *,SavedAdventure *,Notebook *);
SaveResult save_write(const char *directory, unsigned slot, bool overwrite,
                      GameData *game, SavedAdventure *state);
SaveResult save_read(const char *directory, unsigned slot, GameData *game, SavedAdventure *out);
void save_free(SavedAdventure *state);

#endif

#ifndef STRAHD_DIALOGUE_H
#define STRAHD_DIALOGUE_H

#include "campaign.h"

enum { DIALOGUE_CHOICES = 4, DIALOGUE_EFFECTS = 8, DIALOGUE_TRANSIENT_FLAG = 0x4e };
typedef enum { DIALOGUE_CLOSED, DIALOGUE_MENU, DIALOGUE_REPLY, DIALOGUE_SIGN } DialogueStage;
typedef enum { DIALOGUE_SET_FLAG, DIALOGUE_CLEAR_FLAG, DIALOGUE_RETIRE_NPCS } DialogueEffectKind;

typedef struct {
    DialogueEffectKind kind;
    unsigned argument;
} DialogueEffect;

typedef struct {
    unsigned text_id, target;
    char text[256];
} DialogueChoice;

typedef struct {
    DialogueStage stage;
    const uint8_t *words; /* Borrowed from GameData. */
    Campaign *party; /* Borrowed while an active campaign conversation is open. */
    unsigned count, text_base, text_id, choice_count, effect_count;
    /* Staged with the text. Branch previews never touch a playback device. */
    unsigned score, voice_base, line, voices[DIALOGUE_EFFECTS], voice_count;
    unsigned conversation, art_base, portrait, page;
    unsigned overlay, overlay_x, overlay_y; /* One-based static layer, relative to the 144x200 portrait. */
    bool party_portrait; /* Use the selected party speaker on the live adventure scene. */
    bool has_portrait, recruitment_blocked, chapel_key_given;
    bool renew_cleric_offer; /* Enhanced, after the gate key was already awarded. */
    unsigned tavern_greeting; /* One-based, text-only reunion with Mischa. */
    unsigned local_bits;
    unsigned received; /* Last successful item grant plus one, for the exit notice. */
    bool received_in_pack;
    unsigned recruit; /* One-based template request, valid within a response only. */
    bool (*join)(void *context, Campaign *draft, unsigned id, unsigned reward);
    /* A response may request world placement after pack overflow. */
    unsigned drops[DIALOGUE_EFFECTS], drop_count;
    bool (*place_items)(void *context, const unsigned *items, unsigned count);
    void *context;
    unsigned exit_target, cinematic; /* Cinematic ID plus one, or zero. */
    bool close_choices;
    char text[1088]; /* Stock journal entry 870 is 1040 bytes plus terminator. */
    DialogueChoice choices[DIALOGUE_CHOICES];
    DialogueEffect effects[DIALOGUE_EFFECTS];
} Dialogue;

bool dialogue_open(Dialogue *dialogue, GameData *game, unsigned conversation);
bool dialogue_open_for_party(Dialogue *dialogue, GameData *game, unsigned conversation, Campaign *party);
bool dialogue_choose(Dialogue *dialogue, GameData *game, unsigned choice);
bool dialogue_leave(Dialogue *dialogue, GameData *game);
void dialogue_party_text(char *text, bool multiple);

#endif

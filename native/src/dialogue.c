#include "dialogue.h"
#include <string.h>

enum { BAROVIAN_COIN = 117, VISTANI_PRICE = 15 };

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

static bool operand(const Dialogue *dialogue, unsigned *at, unsigned *out) {
    if (*at >= dialogue->count) return false;
    *out = word(dialogue->words + 2*(*at)++);
    return true;
}

static bool effect(Dialogue *dialogue, DialogueEffectKind kind, unsigned argument) {
    /* DOS writes flags immediately. Retain the last value per flag until
       exit, including when a repeatable topic sets the same flag again. */
    if (kind != DIALOGUE_RETIRE_NPCS) {
        for (unsigned i = 0; i < dialogue->effect_count; ++i) {
            DialogueEffect *pending = &dialogue->effects[i];
            if (pending->kind != DIALOGUE_RETIRE_NPCS && pending->argument == argument) {
                pending->kind = kind;
                return true;
            }
        }
    }
    if (dialogue->effect_count == DIALOGUE_EFFECTS) return false;
    dialogue->effects[dialogue->effect_count++] = (DialogueEffect){kind, argument};
    return true;
}

static bool dialogue_flag(const Dialogue *dialogue, unsigned flag) {
    for (unsigned i = dialogue->effect_count; i; --i) {
        const DialogueEffect *entry = &dialogue->effects[i-1];
        if (entry->argument == flag && entry->kind != DIALOGUE_RETIRE_NPCS)
            return entry->kind == DIALOGUE_SET_FLAG;
    }
    return dialogue->party && campaign_flag(dialogue->party, flag);
}

static bool run(Dialogue *dialogue, GameData *game, unsigned at, Campaign *transaction) {
    for (unsigned step = 0; step < dialogue->count; ++step) {
        unsigned op;
        if (!operand(dialogue, &at, &op)) return false;
        unsigned arg, target;
        switch (op) {
        case 0: /* Initial choice labels. */
        case 1: /* Initial choice destinations. */
            if (!operand(dialogue, &at, &arg) || arg != 0) return false;
            break;
        case 2: /* Speech, followed by a fallback text selector and offset. */
            if (!operand(dialogue, &at, &arg) || !operand(dialogue, &at, &target) || target != 33
                || !operand(dialogue, &at, &arg)) return false;
            dialogue->text_id = dialogue->text_base + arg;
            if (!gd_text(game, dialogue->text_id, dialogue->text, sizeof(dialogue->text))) return false;
            break;
        case 5: /* C+0x14fc0 requires a new or replacement party member. */
            dialogue->recruitment_blocked = true;
            return false;
        case 6: /* Grant an item referenced by the script. */
            if (!operand(dialogue, &at, &arg) || !transaction || !campaign_grant_item(transaction, game, arg))
                return false;
            break;
        case 7: /* Return from the selected response. */
            dialogue->stage = dialogue->close_choices || !dialogue->choice_count
                ? DIALOGUE_REPLY : DIALOGUE_MENU;
            return true;
        case 8: { /* The special inventory predicate in C+0x153fc. */
            if (!operand(dialogue, &at, &arg) || arg != UINT16_MAX
                || !operand(dialogue, &at, &target) || target >= dialogue->count || !dialogue->party)
                return false;
            const Campaign *party = transaction ? transaction : dialogue->party;
            if (campaign_count_item(party, BAROVIAN_COIN) == VISTANI_PRICE) at = target;
            break;
        }
        case 9:  /* Jump if an original flag is set. */
        case 13: /* Jump if an original flag is clear. */
            if (!operand(dialogue, &at, &arg) || arg >= 256
                || !operand(dialogue, &at, &target) || target >= dialogue->count) return false;
            if (dialogue_flag(dialogue, arg) == (op == 9)) at = target;
            break;
        case 10:
        case 11:
            if (!operand(dialogue, &at, &arg) || arg >= 256
                || !effect(dialogue, op == 10 ? DIALOGUE_SET_FLAG : DIALOGUE_CLEAR_FLAG, arg))
                return false;
            break;
        case 14:
            if (!dialogue->choice_count) return false;
            dialogue->exit_target = at;
            dialogue->stage = DIALOGUE_MENU;
            return true;
        case 15: /* Timed presentation routine, interval and slot. */
            if (!operand(dialogue, &at, &arg) || arg >= 5 || !operand(dialogue, &at, &target)
                || target >= dialogue->count || !operand(dialogue, &at, &arg)) return false;
            break;
        case 16: /* Base portrait. Timed overlays are separate. */
            if (!operand(dialogue, &at, &arg) || !operand(dialogue, &at, &target)) return false;
            if (target == 8) {
                dialogue->portrait = dialogue->art_base + arg;
                dialogue->has_portrait = true;
            }
            if (!operand(dialogue, &at, &arg)) return false;
            break;
        case 17: /* Refresh portrait. */
            break;
        case 18: /* Presentation sequence in the supported script. */
            if (!operand(dialogue, &at, &target) || target >= dialogue->count) return false;
            if (!dialogue->has_portrait && target+3 < dialogue->count && word(dialogue->words+2*target) == 16) {
                dialogue->portrait = dialogue->art_base + word(dialogue->words+2*(target+1));
                dialogue->has_portrait = true;
            }
            break;
        case 19:
        case 26: { /* C+0x15168 appends for 19 and prepends for 26. */
            if (dialogue->choice_count == DIALOGUE_CHOICES || !operand(dialogue, &at, &arg)
                || !operand(dialogue, &at, &target) || target >= dialogue->count) return false;
            unsigned index = dialogue->choice_count++;
            if (op == 26) {
                memmove(&dialogue->choices[1], &dialogue->choices[0], index*sizeof(dialogue->choices[0]));
                index = 0;
            }
            DialogueChoice *choice = &dialogue->choices[index];
            choice->text_id = dialogue->text_base + arg;
            choice->target = target;
            if (!gd_text(game, choice->text_id, choice->text, sizeof(choice->text))) return false;
            break;
        }
        case 20: /* Remove an option by its text offset. */
            if (!operand(dialogue, &at, &arg)) return false;
            for (unsigned i = 0; i < dialogue->choice_count; ++i) {
                if (dialogue->choices[i].text_id != dialogue->text_base + arg) continue;
                --dialogue->choice_count;
                memmove(&dialogue->choices[i], &dialogue->choices[i+1],
                        (dialogue->choice_count-i)*sizeof(dialogue->choices[0]));
                break;
            }
            break;
        case 21:
            dialogue->close_choices = true;
            break;
        case 22:
            if (!operand(dialogue, &at, &arg) || !effect(dialogue, DIALOGUE_RETIRE_NPCS, arg))
                return false;
            break;
        case 24:
            if (!operand(dialogue, &at, &target) || target >= dialogue->count) return false;
            at = target;
            break;
        case 25:
            if (!operand(dialogue, &at, &dialogue->text_base)) return false;
            break;
        case 27:
            dialogue->stage = DIALOGUE_REPLY;
            return true;
        case 36: /* Hand control to the requested external cinematic. */
            if (!operand(dialogue, &at, &arg) || arg > 99) return false;
            dialogue->cinematic = arg+1;
            dialogue->stage = DIALOGUE_REPLY;
            return true;
        case 40: /* Remove an item referenced by the script. */
            if (!operand(dialogue, &at, &arg) || !transaction || !campaign_take_item(transaction, arg))
                return false;
            break;
        case 23: /* Art base. */
            if (!operand(dialogue, &at, &dialogue->art_base)) return false;
            break;
        case 30: /* Stop/start timed portrait layers. */
        case 31:
        case 29: /* Music selection. */
        case 32: /* Presentation flag toggle. */
        case 39: /* Voice base. */
            if (!operand(dialogue, &at, &arg)) return false;
            break;
        default:
            return false;
        }
    }
    return false;
}

static bool run_branch(Dialogue *dialogue, GameData *game, unsigned at, bool commit, bool leaving) {
    Dialogue next = *dialogue;
    next.page = 0;
    next.recruitment_blocked = false;
    Campaign draft;
    if (next.party) draft = *next.party;
    if (!run(&next, game, at, next.party ? &draft : NULL) || (leaving && next.stage != DIALOGUE_REPLY)) {
        if (commit) dialogue->recruitment_blocked = next.recruitment_blocked;
        return false;
    }
    if (commit && next.party) *next.party = draft;
    *dialogue = next;
    return true;
}

bool dialogue_open_for_party(Dialogue *dialogue, GameData *game, unsigned conversation, Campaign *party) {
    const uint8_t *bytes;
    size_t size;
    if (!gd_dialogue_script(game, conversation, &bytes, &size) || size < 2) return false;
    Dialogue next = {.conversation = conversation, .words = bytes + 2, .count = word(bytes), .party = party};
    if (next.count > (size-2)/2 || !run(&next, game, 0, NULL)
        || next.stage != DIALOGUE_MENU) return false;
    /* The Woods adventurer sets the meeting flag on entry. */
    if (next.effect_count && !(party && conversation == 37 && next.effect_count == 1
        && next.effects[0].kind == DIALOGUE_SET_FLAG && next.effects[0].argument == 69)) return false;
    /* Validate the currently offered branches before opening a modal encounter. */
    for (unsigned i = 0; i < next.choice_count; ++i) {
        Dialogue reply = next;
        if (!run_branch(&reply, game, reply.choices[i].target, false, false)) return false;
    }
    *dialogue = next;
    return true;
}

bool dialogue_open(Dialogue *dialogue, GameData *game, unsigned conversation) {
    return dialogue_open_for_party(dialogue, game, conversation, NULL);
}

bool dialogue_choose(Dialogue *dialogue, GameData *game, unsigned choice) {
    if (dialogue->stage != DIALOGUE_MENU || choice >= dialogue->choice_count) return false;
    return run_branch(dialogue, game, dialogue->choices[choice].target, true, false);
}

bool dialogue_leave(Dialogue *dialogue, GameData *game) {
    if (dialogue->stage != DIALOGUE_MENU || !dialogue->exit_target) return false;
    return run_branch(dialogue, game, dialogue->exit_target, true, true);
}

void dialogue_party_text(char *text, bool multiple) {
    const char *read = text;
    char *write = text;
    while (*read) {
        if (*read == '[') {
            const char *separator = strchr(read+1, '|');
            const char *end = strchr(read+1, ']');
            if (separator && end && separator < end) {
                const char *start = multiple ? read+1 : separator+1;
                size_t length = (size_t)((multiple ? separator : end) - start);
                memmove(write, start, length);
                write += length;
                read = end+1;
                continue;
            }
        }
        *write++ = *read++;
    }
    *write = '\0';
}

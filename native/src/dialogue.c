#include "dialogue.h"
#include <string.h>

enum { VISTANI_PRICE = 15 };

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

/* Only the verified RES9 script / template pairs may request a join.
   Alternate speakers use the same template as the original encounter. */
static unsigned recruit_actor(unsigned script, unsigned id) {
    static const struct { unsigned script,id,actor; } offers[]={
        {4,4,38},{5,9,39},{6,9,40},{10,2,44},{11,0,45},{12,3,46},
        {13,3,47},{15,6,49},{27,8,61},{29,1,63},{30,7,64},{33,0,67},
        {34,6,68},{35,1,69},{37,5,82}
    };
    for (unsigned i=0;i<sizeof offers/sizeof *offers;++i)
        if (script==offers[i].script && id==offers[i].id) return offers[i].actor;
    return 0;
}

static bool interpret(Dialogue *dialogue, GameData *game, unsigned at, Campaign *transaction,
                      unsigned *charged) {
    size_t spoken = 0;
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
            if (!operand(dialogue, &at, &arg)) return false;
            if (arg != 0xffff && dialogue->voice_count < DIALOGUE_EFFECTS) {
                unsigned base = game->speech_base+dialogue->voice_base;
                dialogue->voices[dialogue->voice_count++] = base+arg;
                /* C+147f3 appends two specific follow-up lines. */
                if (dialogue->voice_count < DIALOGUE_EFFECTS) {
                    if (dialogue->conversation == 9 && arg == 2)
                        dialogue->voices[dialogue->voice_count++] = base+10;
                    if (dialogue->conversation == 23 && arg == 0)
                        dialogue->voices[dialogue->voice_count++] = base+2;
                }
            }
            if (!operand(dialogue, &at, &target) || target != 33 || !operand(dialogue, &at, &arg)) return false;
            dialogue->text_id = dialogue->text_base + arg;
            /* A single response can have several consecutive speakers. */
            if (spoken) dialogue->text[spoken++] = '\n';
            if (!gd_text(game, dialogue->text_id, dialogue->text+spoken, sizeof(dialogue->text)-spoken))
                return false;
            spoken += strlen(dialogue->text+spoken);
            break;
        case 5: /* C+0x14fc0 requires a new or replacement party member. */
            dialogue->recruitment_blocked = true;
            if (dialogue->recruit || !operand(dialogue,&at,&arg)
                || !recruit_actor(dialogue->conversation,arg)) return false;
            dialogue->recruit = arg+1;
            break;
        case 6:  /* Grant an item, placing overflow on the ground at C+0x1511f. */
        case 41: /* C+0x156f2 always places the requested item on the ground. */
            if (!operand(dialogue, &at, &arg) || !transaction || arg > INT16_MAX
                || !campaign_item(game, arg) || !campaign_item_movable((int)arg)) return false;
            /* C+0x15064 guards this award independently of the meeting. */
            if (op == 6 && arg == 120) {
                if (dialogue_flag(dialogue,88)) break;
                if (!effect(dialogue,DIALOGUE_SET_FLAG,88)) return false;
            }
            /* +15086 guards the blood key. The exit drop is separate. */
            if (dialogue->conversation==21 && op==6 && arg==155) {
                if (dialogue_flag(dialogue,89)) break;
                if (!effect(dialogue,DIALOGUE_SET_FLAG,89)) return false;
            }
            /* Script 10 awards the same key on either terminal answer.
               The affirmative branch must first make the new pack available. */
            if (op == 6 && dialogue->conversation == 10 && arg == 111) {
                if (dialogue->drop_count || campaign_flag(transaction,65)) return false;
                if (dialogue->recruit || !campaign_grant_item(transaction,game,arg))
                    dialogue->drops[dialogue->drop_count++] = arg;
                break;
            }
            if (op == 6) {
                bool occupied = transaction->cursor_item != 0;
                if (campaign_grant_item(transaction, game, arg)) {
                    dialogue->received = arg+1;
                    dialogue->received_in_pack = occupied;
                    break;
                }
            }
            bool overflow = op == 6 && ((dialogue->conversation==21 && arg==155) || (dialogue->conversation == 31 && arg == 294) || (dialogue->conversation == 16 && arg == 120)
                                      || (dialogue->conversation == 8 && arg == 157)
                                      || (dialogue->conversation == 9 && arg == 112)
                                      || (dialogue->conversation == 17 && arg == 118));
            if ((!overflow && dialogue->conversation != 18
                && !(dialogue->conversation==21 && op==41 && arg==155)) || dialogue->drop_count >= DIALOGUE_EFFECTS) return false;
            dialogue->drops[dialogue->drop_count++] = arg;
            break;
        case 7: /* Return from the selected response. */
            dialogue->stage = dialogue->close_choices || !dialogue->choice_count
                ? DIALOGUE_REPLY : DIALOGUE_MENU;
            return true;
        case 8: { /* The special inventory predicate in C+0x153fc. */
            if (!operand(dialogue, &at, &arg)
                || !operand(dialogue, &at, &target) || target >= dialogue->count || !dialogue->party)
                return false;
            const Campaign *party = transaction ? transaction : dialogue->party;
            if ((dialogue->conversation == 3 && arg == 118)
                || (dialogue->conversation == 31 && arg == 160)
                || (dialogue->conversation == 8 && arg == 114)
                || (dialogue->conversation == 19 && arg == 125) || (dialogue->conversation == 28 && arg == 115)) {
                if (campaign_carries_item(party,game,arg)) at = target;
                break;
            }
            if (arg != UINT16_MAX) return false;
            unsigned price;
            if (!campaign_coin_offer(party, game, &price)) return false;
            if (price == VISTANI_PRICE) at = target;
            break;
        }
        case 9:  /* Jump if an original flag is set. */
        case 13: /* Jump if an original flag is clear. */
            if (!operand(dialogue, &at, &arg) || arg >= 256
                || !operand(dialogue, &at, &target) || target >= dialogue->count) return false;
            /* Reopen the Castle question only. Both final answers must still
               see flag 65 so the script skips the one-time key grant. */
            if (dialogue->renew_cleric_offer && dialogue->text_id == 362 && op == 9 && arg == 65)
                break;
            if (dialogue_flag(dialogue, arg) == (op == 9)) at = target;
            break;
        case 10:
        case 11:
            if (!operand(dialogue, &at, &arg) || arg >= 256
                || !effect(dialogue, op == 10 ? DIALOGUE_SET_FLAG : DIALOGUE_CLEAR_FLAG, arg))
                return false;
            break;
        case 14:
            if (!dialogue->choice_count) {
                if (dialogue->conversation!=31 || !spoken || !dialogue->close_choices) return false;
                dialogue->stage=DIALOGUE_REPLY;
                return true;
            }
            dialogue->exit_target = at;
            dialogue->stage = DIALOGUE_MENU;
            return true;
        case 15: /* Timed presentation routine, interval and slot. */
            if (!operand(dialogue, &at, &arg) || arg >= 5 || !operand(dialogue, &at, &target)
                || (target >= dialogue->count && target != UINT16_MAX)
                || !operand(dialogue, &at, &arg) || (target == UINT16_MAX && arg != 0)) return false;
            break;
        case 37: /* Alternate portrait resource (+15b75), same three operands. */
        case 16: /* Base portrait. Timed overlays are separate. */
            if (!operand(dialogue, &at, &arg) || !operand(dialogue, &at, &target)) return false;
            /* DOS stores row before column. Even a layer on row 8
               (Glorianna) is not the base if its column differs. */
            unsigned column;
            if (!operand(dialogue, &at, &column)) return false;
            if (target == 8 && column == 12) {
                dialogue->portrait = dialogue->art_base + arg;
                dialogue->has_portrait = true;
                dialogue->overlay = 0;
            } else if (dialogue->has_portrait && target >= 8 && column >= 12) {
                dialogue->overlay = 1 + dialogue->art_base + arg;
                dialogue->overlay_x = column - 12;
                dialogue->overlay_y = target - 8;
            }
            break;
        case 17: /* Refresh portrait. */
            break;
        case 18: /* Presentation sequence in the supported script. */
            if (!operand(dialogue, &at, &target) || target >= dialogue->count) return false;
            if (!dialogue->has_portrait && target+3 < dialogue->count && (word(dialogue->words+2*target)==16
                || word(dialogue->words+2*target)==37)) {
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
        case 34: /* Script 19's exit condition only selects a portrait sequence. */
            if (dialogue->conversation != 19 || !operand(dialogue,&at,&arg) || arg
                || !operand(dialogue,&at,&target) || target >= dialogue->count) return false;
            at = target;
            break;
        case 36: /* Hand control to the requested external cinematic. */
            if (!operand(dialogue, &at, &arg) || arg > 99) return false;
            dialogue->cinematic = arg+1;
            dialogue->stage = DIALOGUE_REPLY;
            return true;
        case 40: /* Remove an item referenced by the script. */
            if (!operand(dialogue, &at, &arg) || !transaction) return false;
            if (arg == BAROVIAN_COIN && dialogue->conversation == 32) {
                if (*charged >= VISTANI_PRICE ||
                    !campaign_take_coin(transaction, game, VISTANI_PRICE - *charged)) return false;
                ++*charged;
            } else if (!campaign_take_carried_item(transaction, game, arg)
                       && !(dialogue->conversation==31 && arg==160 && dialogue_flag(dialogue,63))) return false;
            break;
        case 23: /* Art base. */
            if (!operand(dialogue, &at, &dialogue->art_base)) return false;
            break;
        case 33: /* C+158ae. Test local dialogue state. */
            if (!operand(dialogue,&at,&arg) || !operand(dialogue,&at,&target) || target >= dialogue->count)
                return false;
            if (dialogue->conversation == 21 && arg == 9) {
                if (dialogue->local_bits & (1u<<9)) at = target;
            } else if (dialogue->conversation == 9 && arg == 10 && target == 119) {
                if (dialogue->chapel_key_given) at = target;
            } else if (dialogue->conversation == 17 && arg == 3 && target == 132)
                at = target; /* Both animation branches converge at T444. */
            else return false;
            break;
        case 30: /* C+15983 sets a bit in the current conversation only. */
            if (!operand(dialogue,&at,&arg)) return false;
            if (arg<16) dialogue->local_bits |= 1u<<arg;
            if (dialogue->conversation == 9 && arg == 10) dialogue->chapel_key_given = true;
            break;
        case 29: /* C+15d7a. Zero means no music command in this conversation. */
            if (!operand(dialogue,&at,&arg)) return false;
            if (dialogue->conversation != 26) dialogue->score = arg+1;
            break;
        case 39:
            if (!operand(dialogue,&at,&dialogue->voice_base)) return false;
            break;
        case 31:
        case 32: /* Presentation flag toggle. */
            if (!operand(dialogue, &at, &arg)) return false;
            break;
        default:
            return false;
        }
    }
    return false;
}

static bool run(Dialogue *dialogue, GameData *game, unsigned at, Campaign *transaction) {
    unsigned charged = 0;
    return interpret(dialogue, game, at, transaction, &charged)
        && (!charged || charged == VISTANI_PRICE);
}

static bool run_branch(Dialogue *dialogue, GameData *game, unsigned at, bool commit, bool leaving) {
    Dialogue next = *dialogue;
    next.page = 0;
    ++next.line;
    next.voice_count = 0;
    next.drop_count = 0;
    next.recruitment_blocked = false;
    next.recruit = 0;
    Campaign draft;
    if (next.party) draft = *next.party;
    if (!run(&next, game, at, next.party ? &draft : NULL) || (leaving && next.stage != DIALOGUE_REPLY)) {
        if (commit) dialogue->recruitment_blocked = next.recruitment_blocked;
        return false;
    }
    /* Validate the complete action list before reserving any external state.
       A preview must never reserve a slot or move an item. */
    if (next.recruit) {
        unsigned id = next.recruit-1, speaker = recruit_actor(next.conversation,id);
        bool sets = false, retires = false;
        for (unsigned i = 0; i < next.effect_count; ++i) {
            DialogueEffect e = next.effects[i];
            sets |= e.kind == DIALOGUE_SET_FLAG && e.argument == 4+id;
            retires |= e.kind == DIALOGUE_RETIRE_NPCS && e.argument == speaker;
        }
        unsigned reward = 0;
        if (id == 2 && next.renew_cleric_offer) {
            if (!next.party || !campaign_flag(next.party,65) || next.drop_count) return false;
        } else if (id == 2) {
            if (next.drop_count != 1 || next.drops[0] != 111 || !dialogue_flag(&next,65)) return false;
            reward = next.drops[0];
            next.drop_count = 0;
        }
        if (!sets || !retires || leaving || next.cinematic || next.drop_count
            || next.stage != DIALOGUE_REPLY || !next.close_choices) return false;
        if (commit && (!next.party || !next.join || !next.join(next.context,&draft,id,reward))) {
            dialogue->recruitment_blocked = true;
            return false;
        }
        next.recruitment_blocked = false;
    }
    /* Script 19 releases the cache on closing the final reply. Reserve
       its complete ground batch before entering the non-interactive reply. */
    if (next.conversation == 19 && next.stage == DIALOGUE_REPLY && next.close_choices) {
        static const unsigned cache[] = {82,92,95,102,105};
        bool completed = false, retired = false, exchanged = false;
        for (unsigned i = 0; i < next.effect_count; ++i) {
            DialogueEffect e = next.effects[i];
            completed |= e.kind == DIALOGUE_SET_FLAG && e.argument == 46;
            exchanged |= e.kind == DIALOGUE_SET_FLAG && e.argument == 72;
            retired |= e.kind == DIALOGUE_RETIRE_NPCS && e.argument == 53;
        }
        if (!completed || !retired || !exchanged || next.drop_count || leaving) return false;
        next.drop_count = sizeof(cache)/sizeof(cache[0]);
        memcpy(next.drops,cache,sizeof(cache));
    }
    bool tower_exit = leaving && next.conversation == 17 && next.drop_count == 1 && next.drops[0] == 118;
    bool blood_exit=next.conversation==21 && campaign_flag(&draft,39)
        && next.drop_count==1 && next.drops[0]==155;
    if (commit && next.drop_count && ((leaving && !tower_exit && !blood_exit) || !next.place_items
        || !next.place_items(next.context, next.drops, next.drop_count))) return false;
    if (commit && next.party) *next.party = draft;
    *dialogue = next;
    return true;
}

bool dialogue_open_for_party(Dialogue *dialogue, GameData *game, unsigned conversation, Campaign *party) {
    const uint8_t *bytes;
    size_t size;
    if (!gd_dialogue_script(game, conversation, &bytes, &size) || size < 2) return false;
    Dialogue next = {.conversation = conversation, .words = bytes + 2, .count = word(bytes), .party = party};
    /* Script 31 can exchange an item on entry. Validate the entire
       opening before committing its inventory change. */
    Campaign draft;
    if (party) draft=*party;
    if (next.count > (size-2)/2 || !run(&next, game, 0, conversation==31 && party ? &draft : NULL)
        || next.drop_count || next.recruit
        || (next.stage != DIALOGUE_MENU && !(next.stage == DIALOGUE_REPLY && party &&
            ((conversation == 23 && campaign_flag(party,44) && next.has_portrait)
             || (conversation==31 && next.text_id))))) return false;
    for (unsigned i=0;i<next.effect_count;++i) {
        unsigned flag=next.effects[i].argument;
        if (!party || next.effects[i].kind!=DIALOGUE_SET_FLAG ||
            !((conversation==37 && flag==69) || (conversation==16 && flag==36)
              || (conversation==30 && flag==42) || (conversation==31 && (flag==56 || flag==63)))) return false;
    }
    /* Validate the currently offered branches before opening a modal encounter. */
    for (unsigned i = 0; i < next.choice_count; ++i) {
        Dialogue reply = next;
        if (!run_branch(&reply, game, reply.choices[i].target, false, false)) return false;
    }
    if (party && conversation==31) *party=draft;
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

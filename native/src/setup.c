#include "setup.h"

#include "menu.h"
#include "roland.h"
#include "ui_font.h"
#include "branding.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include "graphics_menu.h"
#include <string.h>

#ifdef MISTENGINE_COCOA_EDIT_MENU
void setup_macos_picker_menu(bool show);
#endif

enum { WIDTH = 1160, HEIGHT = 760 };
enum {
    STRAHD_GAME, STONE_GAME, MEN_GAME, GAME_FIELD, GAME_PICK, GAME_PASTE, ADVANCED, ORIGINAL_FIELD, ORIGINAL_PICK, CHECK_DATA, CLASSIC, ENHANCED, OLD_WAYS, GRAPHICS,
    ADLIB, MT32, CM32L, ROM_FIELD, ROM_PICK, LIBRARY_FIELD, LIBRARY_PICK, QUICK, CREATE_PARTY, CANCEL, CONTINUE, CONTROLS
};

static const SDL_FRect controls[CONTROLS] = {
    [STRAHD_GAME] = {16, 158, 312, 52}, [STONE_GAME] = {16, 222, 312, 52},
    [MEN_GAME] = {16, 286, 312, 52},
    [QUICK] = {391, 506, 358, 40}, [CREATE_PARTY] = {761, 506, 359, 40},
    [GAME_FIELD] = {391, 155, 498, 38}, [GAME_PICK] = {997, 155, 123, 38},
    [GAME_PASTE] = {899, 155, 88, 38}, [ADVANCED] = {391, 201, 233, 27},
    [ORIGINAL_FIELD] = {391, 251, 594, 34}, [ORIGINAL_PICK] = {997, 251, 123, 34},
    [CHECK_DATA] = {950, 294, 170, 29},
    [CLASSIC] = {391, 424, 211, 53}, [ENHANCED] = {612, 424, 211, 53},
    [OLD_WAYS] = {833, 424, 287, 53},
    [GRAPHICS] = {904, 25, 216, 45},
    [ADLIB] = {391, 506, 235, 34}, [MT32] = {638, 506, 235, 34}, [CM32L] = {885, 506, 235, 34},
    [ROM_FIELD] = {391, 566, 594, 35}, [ROM_PICK] = {997, 566, 123, 35},
    [LIBRARY_FIELD] = {391, 626, 594, 35}, [LIBRARY_PICK] = {997, 626, 123, 35},
    [CANCEL] = {748, 694, 108, 40}, [CONTINUE] = {868, 694, 252, 40},
};

static const SDL_Color paper = {232, 223, 205, 255}, muted = {179, 165, 166, 255};
static const SDL_Color gold = {225, 186, 120, 255}, brass = {127, 95, 61, 255};
static const SDL_Color edge = {77, 60, 69, 255}, field = {24, 19, 28, 255};
static const SDL_Color panel = {37, 28, 39, 255}, ink = {15, 11, 17, 255};
static const SDL_Color success = {167, 193, 157, 255}, warning = {239, 157, 141, 255};

typedef struct {
    SDL_AtomicInt references, ready;
    SetupPath target;
    char location[SAVE_PATH_SIZE], result[SAVE_PATH_SIZE], error[128];
} Dialog;

typedef struct {
    GameSetup *games;
    SetupPreferences *prefs;
    GameData *game;
    SDL_Window *window;
    SDL_Texture *illustration;
    const char *settings;
    Dialog *dialog;
    GraphicsEditor editor;
    bool graphics_open;
    int focus, hover;
    size_t cursor, anchor, scroll;
    bool advanced, dragging, install_ok, checked, ready, save_failed, use_legacy_profile;
    char message[256], features[128], notice[256];
} Setup;

static void color(SDL_Renderer *renderer, SDL_Color value) {
    SDL_SetRenderDrawColor(renderer, value.r, value.g, value.b, value.a);
}

static void fill(SDL_Renderer *renderer, float x, float y, float w, float h, SDL_Color value) {
    color(renderer, value);
    SDL_RenderFillRect(renderer, &(SDL_FRect){x,y,w,h});
}

static void line(SDL_Renderer *renderer, float x, float y, float to_x, float to_y, SDL_Color value) {
    color(renderer, value);
    SDL_RenderLine(renderer, x, y, to_x, to_y);
}

static void text(SDL_Renderer *renderer, int x, int y, const char *value, int scale, SDL_Color tint) {
    color(renderer, tint);
    for (; *value; ++value, x += 6*scale) {
        char ch = *value >= 'a' && *value <= 'z' ? (char)(*value-'a'+'A') : *value;
        for (size_t j = 0; j < sizeof(font)/sizeof(*font); ++j) {
            if (font[j].c != ch) continue;
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 5; ++col)
                    if (font[j].rows[row] & (16 >> col))
                        SDL_RenderFillRect(renderer, &(SDL_FRect){x+col*scale,y+row*scale,scale,scale});
            break;
        }
    }
}

static void message_lines(SDL_Renderer *renderer, int x, int y, const char *value, unsigned width,
                          unsigned rows, int scale, SDL_Color tint) {
    for (unsigned i = 0; *value && i < rows; ++i) {
        size_t length = strlen(value), take = length < width ? length : width;
        if (length > width && i+1 < rows) {
            while (take && value[take] != ' ') --take;
            if (!take) take = width;
        }
        char part[96];
        memcpy(part, value, take);
        part[take] = '\0';
        if (length > take && i+1 == rows && take >= 3) memcpy(part+take-3, "...", 3);
        text(renderer, x, y + (int)i*(scale == 2 ? 18 : 17), part, scale, tint);
        value += take;
        while (*value == ' ') ++value;
    }
}

/* Leave the complete square visible at the original 320-pixel layout size. */
static void landscape(SDL_Renderer *renderer, SDL_Texture *illustration) {
    fill(renderer, 0, 0, 344, HEIGHT, (SDL_Color){23,17,30,255});
    text(renderer, 35, 57, "MISTENGINE", 3, paper);
    line(renderer, 35, 108, 308, 108, brass);
    if (illustration) {
        fill(renderer, 11, 219, 322, 322, brass);
        SDL_RenderTexture(renderer, illustration, NULL, &(SDL_FRect){12,220,320,320});
    }
    line(renderer, 35, 626, 308, 626, brass);
    text(renderer, 35, 648, "STRAHD", 3, paper);
    text(renderer, 35, 685, "REVISITED", 3, gold);
    fill(renderer, 344, 0, 1, HEIGHT, brass);
}

static bool secondary(const Setup *setup) {
    return setup->games && setup->games->selected != GD_STRAHD;
}

static bool enabled(const Setup *setup, int control) {
    if (control >= STRAHD_GAME && control <= MEN_GAME) return setup->games != NULL;
    if (control == OLD_WAYS) return setup->games && !secondary(setup);
    if (control == GRAPHICS) return !secondary(setup);
    if (control == QUICK || control == CREATE_PARTY) return setup->games && setup->games->selected == GD_STONE;
    if (secondary(setup) && (control == ADVANCED || (control >= ADLIB && control <= LIBRARY_PICK))) return false;
    if (control == ORIGINAL_FIELD || control == ORIGINAL_PICK) return setup->advanced;
    if (control >= ROM_FIELD && control <= LIBRARY_PICK) return setup->prefs->backend != MUSIC_ADLIB;
    if (control == CONTINUE) return setup->ready;
    return true;
}

static int path_index(int control) {
    switch (control) {
    case GAME_FIELD: case GAME_PICK: return SETUP_GAME;
    case ORIGINAL_FIELD: case ORIGINAL_PICK: return SETUP_ORIGINAL;
    case ROM_FIELD: case ROM_PICK: return SETUP_ROMS;
    case LIBRARY_FIELD: case LIBRARY_PICK: return SETUP_LIBRARY;
    default: return -1;
    }
}

static bool is_field(int control) {
    return control == GAME_FIELD || control == ORIGINAL_FIELD || control == ROM_FIELD || control == LIBRARY_FIELD;
}

static void surface(SDL_Renderer *renderer, const Setup *setup, int id, bool selected, bool primary) {
    SDL_FRect area = controls[id];
    bool focus = id == setup->focus, hover = id == setup->hover && enabled(setup,id);
    SDL_Color bg = primary && enabled(setup,id) ? gold : selected || hover ? panel : field;
    fill(renderer,area.x,area.y,area.w,area.h,bg);
    color(renderer, focus ? gold : selected || hover ? brass : edge);
    SDL_RenderRect(renderer,&area);
}

static void button(SDL_Renderer *renderer, const Setup *setup, int id, const char *value, bool selected, bool primary) {
    surface(renderer,setup,id,selected,primary);
    const SDL_FRect *r = &controls[id];
    int x = (int)(r->x+(r->w-(float)strlen(value)*12+2)/2);
    SDL_Color color_value = !enabled(setup,id) ? muted : primary ? ink : selected ? gold : paper;
    text(renderer,x,(int)(r->y+(r->h-14)/2),value,2,color_value);
}

static size_t next_character(const char *path, size_t offset) {
    if (path[offset]) do { ++offset; } while (((unsigned char)path[offset] & 0xc0) == 0x80);
    return offset;
}

static size_t previous_character(const char *path, size_t offset) {
    if (offset) do { --offset; } while (((unsigned char)path[offset] & 0xc0) == 0x80);
    return offset;
}

static unsigned path_columns(int id) {
    return (unsigned)(controls[id].w - 24) / 12;
}

static const char *active_path(const Setup *setup) {
    return setup->prefs->paths[path_index(setup->focus)];
}

static void reveal_cursor(Setup *setup) {
    const char *path = active_path(setup);
    size_t visible_end = setup->cursor;
    for (unsigned i = 0; i < path_columns(setup->focus) && visible_end; ++i)
        visible_end = previous_character(path,visible_end);
    if (setup->scroll < visible_end) setup->scroll = visible_end;
    if (setup->scroll > setup->cursor) setup->scroll = setup->cursor;
}

static void path_row(SDL_Renderer *renderer, const Setup *setup, int id, const char *title, const char *placeholder) {
    const SDL_FRect *r = &controls[id];
    text(renderer,(int)r->x,(int)r->y-20,title,2,paper);
    surface(renderer,setup,id,false,false);
    const char *path = setup->prefs->paths[path_index(id)];
    bool focused = setup->focus == id;
    unsigned columns = path_columns(id);
    int y = (int)(r->y+(r->h-14)/2);
    if (!*path) text(renderer,(int)r->x+16,y,placeholder,2,muted);
    size_t offset = focused ? setup->scroll : 0;
    unsigned first = 0;
    if (!focused && SDL_utf8strlen(path) > columns) {
        first = 3;
        text(renderer,(int)r->x+12,y,"...",2,paper);
        offset = strlen(path);
        for (unsigned i = first; i < columns; ++i) offset = previous_character(path,offset);
    }
    for (unsigned i = first; i <= columns; ++i) {
        int x = (int)r->x+12+(int)i*12;
        if (focused && offset == setup->cursor && setup->cursor == setup->anchor)
            fill(renderer,x,y-1,2,16,gold);
        if (!path[offset] || i == columns) break;
        if (focused && ((offset >= setup->anchor && offset < setup->cursor)
                     || (offset >= setup->cursor && offset < setup->anchor)))
            fill(renderer,x-1,y-4,12,22,brass);
        /* Preserve the UTF-8 path even where the bitmap preview lacks a glyph. */
        unsigned char ch = (unsigned char)path[offset];
        if (ch == '_') fill(renderer,x,y+14,10,2,paper);
        char glyph[] = {ch == '\\' ? '/' : ch >= 128 ? '?' : (char)ch, '\0'};
        text(renderer,x,y,glyph,2,paper);
        offset = next_character(path,offset);
    }
    button(renderer,setup,id+1,"BROWSE",false,false);
}

static void profile_card(SDL_Renderer *renderer, const Setup *setup, int id, const char *title,
                         const char *description, ExperienceProfile profile) {
    bool selected = setup->prefs->old_ways ? id == OLD_WAYS :
                    id != OLD_WAYS && setup->prefs->profile == profile;
    const SDL_FRect *r = &controls[id];
    surface(renderer,setup,id,selected,false);
    fill(renderer,r->x+14,r->y+17,10,10,selected ? gold : edge);
    text(renderer,(int)r->x+34,(int)r->y+13,title,2,selected ? gold : paper);
    text(renderer,(int)r->x+34,(int)r->y+40,description,1,muted);
}

static SDL_Color setup_color(uint32_t c) {
    return (SDL_Color){(c>>16)&255,(c>>8)&255,c&255,255};
}
static void setup_fill(void *r,int x,int y,int w,int h,uint32_t c) {
    fill(r,x+100,y+80,w,h,setup_color(c));
}
static void setup_label(void *r,int x,int y,const char *s,int scale,uint32_t c) {
    text(r,x+100,y+80,s,scale,setup_color(c));
}

static void render_setup(SDL_Renderer *renderer, const Setup *setup) {
    if(setup->graphics_open) {
        color(renderer,ink);
        SDL_RenderClear(renderer);
        gx_draw(&setup->editor,renderer,setup_fill,setup_label);
        return;
    }
    color(renderer,ink);
    SDL_RenderClear(renderer);
    if (setup->games) {
        fill(renderer,0,0,344,HEIGHT,panel);
        text(renderer,28,44,"MISTENGINE",4,paper);
        text(renderer,28,85,"V0.3.0-BETA.2",2,gold);
        text(renderer,28,106,"KINGDOMS IN THE MIST",2,muted);
        line(renderer,28,124,316,124,brass);
        GdGameId id = setup->games->selected;
        button(renderer,setup,STRAHD_GAME,"STRAHD'S POSSESSION",id == GD_STRAHD,false);
        button(renderer,setup,STONE_GAME,"STONE PROPHET",id == GD_STONE,false);
        button(renderer,setup,MEN_GAME,"MENZOBERRANZAN",id == GD_MENZOBERRANZAN,false);
        if (setup->illustration)
            SDL_RenderTexture(renderer,setup->illustration,NULL,&(SDL_FRect){12,400,320,320});
    } else landscape(renderer, setup->illustration);
    if (!secondary(setup)) button(renderer,setup,GRAPHICS,"GRAPHICS",false,false);
    text(renderer,391,37,"SET UP MISTENGINE",4,paper);
    text(renderer,391,86,"SELECT YOUR INSTALLED DOS GAME FOLDER TO BEGIN.",2,muted);
    line(renderer,391,116,1120,116,edge);
    path_row(renderer,setup,GAME_FIELD,"GAME DIRECTORY","SELECT YOUR DOS INSTALLATION");
    button(renderer,setup,GAME_PASTE,"PASTE",false,false);
    if (!secondary(setup)) button(renderer,setup,ADVANCED,setup->advanced ? "- ADVANCED OPTIONS" : "+ ADVANCED OPTIONS",setup->advanced,false);
    if (setup->advanced) {
        text(renderer,639,210,"USE ONLY IF CODE.1, CODE.2 AND A32MT32.DLL ARE IN ANOTHER FOLDER.",1,muted);
        path_row(renderer,setup,ORIGINAL_FIELD,"SEPARATE ORIGINAL DOS FILES (OPTIONAL)","USE THE GAME DIRECTORY");
    } else if (!secondary(setup) && *setup->prefs->paths[SETUP_ORIGINAL]) {
        text(renderer,639,210,"USING A SEPARATE FOLDER FOR ORIGINAL DOS FILES.",1,gold);
    }
    line(renderer,391,397,1120,397,edge);
    SDL_Color status = setup->ready ? success : setup->checked ? warning : gold;
    const char *heading = setup->ready ? "INSTALLATION VERIFIED" : setup->checked ? "CHECK REQUIRED" : "COMPATIBILITY";
    text(renderer,391,301,heading,2,status);
    message_lines(renderer,391,330,setup->message,60,3,2,paper);
    if (*setup->features) text(renderer,391,385,setup->features,1,muted);
    button(renderer,setup,CHECK_DATA,"CHECK FILES",false,false);
    text(renderer,391,404,"EXPERIENCE",2,paper);
    if (secondary(setup)) {
        profile_card(renderer,setup,CLASSIC,"CLASSIC","CLASSIC PRESENTATION",PROFILE_CLASSIC);
        profile_card(renderer,setup,ENHANCED,"ENHANCED","ENHANCED PRESENTATION",PROFILE_ENHANCED);
        if (setup->games->selected == GD_STONE) {
            text(renderer,391,487,"PARTY",2,paper);
            button(renderer,setup,QUICK,"QUICK START",!setup->games->create_party,false);
            button(renderer,setup,CREATE_PARTY,"CREATE PARTY",setup->games->create_party,false);
        }
        text(renderer,391,590,"F5 SAVES AND F9 RESTORES DURING PLAY.",2,muted);
        text(renderer,391,625,"EACH GAME KEEPS ITS OWN SAVES AND SETTINGS.",2,muted);
    } else {
        profile_card(renderer,setup,CLASSIC,"CLASSIC","ORIGINAL RULES AND LAYOUT",PROFILE_CLASSIC);
        profile_card(renderer,setup,ENHANCED,"ENHANCED","CONFIGURABLE GAMEPLAY",PROFILE_ENHANCED);
        if (setup->games) {
            profile_card(renderer,setup,OLD_WAYS,"THE OLD WAYS","EXPERIMENTAL - ENHANCED + BARD AND DRUID",PROFILE_ENHANCED);
            text(renderer,548,408,"THE OLD WAYS USES SEPARATE SAVES. CHOOSE CLASSIC OR ENHANCED TO RETURN.",1,gold);
        }
        text(renderer,391,487,"MUSIC",2,paper);
        button(renderer,setup,ADLIB,"ADLIB",setup->prefs->backend == MUSIC_ADLIB,false);
        button(renderer,setup,MT32,"MT-32",setup->prefs->backend == MUSIC_MT32,false);
        button(renderer,setup,CM32L,"CM-32L",setup->prefs->backend == MUSIC_CM32L,false);
        if (setup->prefs->backend != MUSIC_ADLIB) {
            path_row(renderer,setup,ROM_FIELD,"ROLAND ROM DIRECTORY","SELECT A FOLDER WITH FULL OR SPLIT ROMS");
            path_row(renderer,setup,LIBRARY_FIELD,"MUNT SHARED LIBRARY","USE THE LIBRARY BESIDE THE APPLICATION");
        } else {
            fill(renderer,391,566,729,95,field);
            text(renderer,407,587,"ADLIB IS READY WITH THE GAME DATA.",2,paper);
            text(renderer,407,622,"ROLAND PLAYBACK USES YOUR OWN ROMS AND MUNT LIBRARY.",1,muted);
        }
    }
    line(renderer,391,673,1120,673,edge);
    if (setup->dialog) text(renderer,391,710,"WAITING FOR THE FILE PICKER",1,gold);
    else if (*setup->notice) message_lines(renderer,391,698,setup->notice,54,2,1,warning);
    else {
        text(renderer,391,699,"TYPE OR PASTE A PATH IN ANY FIELD.",1,muted);
        text(renderer,391,720,"TAB TO MOVE. ENTER TO SELECT. ESC TO CANCEL.",1,muted);
    }
    button(renderer,setup,CANCEL,"CANCEL",false,false);
    button(renderer,setup,CONTINUE,setup->save_failed ? "PLAY WITHOUT SAVING" : "SAVE AND PLAY",false,true);
}

static void sync_text_input(Setup *setup) {
    bool editing = !setup->dialog && is_field(setup->focus) && SDL_GetKeyboardFocus() == setup->window;
    if (editing == SDL_TextInputActive(setup->window)) return;
    if (editing) SDL_StartTextInput(setup->window);
    else SDL_StopTextInput(setup->window);
}

static void focus(Setup *setup, int control) {
    if (control != setup->focus) {
        setup->focus = control;
        setup->dragging = false;
        setup->anchor = setup->cursor = setup->scroll = 0;
        if (is_field(control)) {
            setup->anchor = setup->cursor = strlen(active_path(setup));
            reveal_cursor(setup);
        }
    }
    sync_text_input(setup);
}

static void invalidate(Setup *setup, int path) {
    if (path == SETUP_GAME || path == SETUP_ORIGINAL) {
        if (setup->install_ok) gd_close(setup->game);
        setup->install_ok = false;
        setup->features[0] = '\0';
    }
    setup->ready = setup->checked = setup->save_failed = false;
    strcpy(setup->message,"CHECK THE FILES TO CONTINUE.");
    setup->notice[0] = '\0';
}

static bool edit_path(Setup *setup, const char *value) {
    int index = path_index(setup->focus);
    if (!is_field(setup->focus)) return false;
    char *path = setup->prefs->paths[index];
    size_t start = SDL_min(setup->cursor,setup->anchor), end = SDL_max(setup->cursor,setup->anchor);
    size_t old_length = strlen(path), length = strlen(value);
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        if (*p < 32 || *p == 127) {
            strcpy(setup->notice,"PATHS CANNOT CONTAIN CONTROL CHARACTERS.");
            return false;
        }
    }
    if (length >= SAVE_PATH_SIZE - (old_length - (end-start))) {
        strcpy(setup->notice,"THAT PATH IS TOO LONG.");
        return false;
    }
    if (length != end-start || memcmp(path+start,value,length)) {
        memmove(path+start+length,path+end,old_length-end+1);
        memcpy(path+start,value,length);
        invalidate(setup,index);
    }
    setup->anchor = setup->cursor = start+length;
    /* A replacement may have moved the viewport off a UTF-8 boundary. */
    if (setup->scroll > start) setup->scroll = start;
    reveal_cursor(setup);
    return true;
}

static void select_path(Setup *setup) {
    setup->anchor = 0;
    setup->cursor = strlen(active_path(setup));
    reveal_cursor(setup);
}

static void paste_path(Setup *setup) {
    /* A Finder item copied as a file is distinct from a pathname copied as text. */
    char *clipboard = SDL_GetClipboardText();
    if (clipboard && *clipboard) edit_path(setup,clipboard);
    else strcpy(setup->notice,"COPY THE FOLDER PATH AS TEXT, THEN PASTE IT HERE.");
    SDL_free(clipboard);
}

static void path_key(Setup *setup, const SDL_KeyboardEvent *key) {
    const char *path = active_path(setup);
    size_t start = SDL_min(setup->cursor,setup->anchor), end = SDL_max(setup->cursor,setup->anchor);
    bool shift = key->mod & SDL_KMOD_SHIFT;
    bool command = key->mod & SDL_KMOD_GUI;
    if ((command || (key->mod & SDL_KMOD_CTRL)) && !(key->mod & SDL_KMOD_ALT)) {
        SDL_Keycode shortcut = key->key;
        if (shortcut != SDLK_A && shortcut != SDLK_C && shortcut != SDLK_X && shortcut != SDLK_V)
            shortcut = SDL_GetKeyFromScancode(key->scancode,SDL_KMOD_NONE,false);
        if (shortcut == SDLK_A) { select_path(setup); return; }
        if (shortcut == SDLK_C || shortcut == SDLK_X) {
            if (start != end) {
                char selected[SAVE_PATH_SIZE];
                memcpy(selected,path+start,end-start);
                selected[end-start] = '\0';
                if (!SDL_SetClipboardText(selected)) strcpy(setup->notice,"CANNOT COPY TO THE CLIPBOARD.");
                else if (shortcut == SDLK_X) edit_path(setup,"");
            }
            return;
        }
        if (shortcut == SDLK_V) { paste_path(setup); return; }
    }
    switch (key->key) {
    case SDLK_HOME: setup->cursor = 0; break;
    case SDLK_END: setup->cursor = strlen(path); break;
    case SDLK_LEFT:
        setup->cursor = command ? 0 : !shift && start != end ? start : previous_character(path,setup->cursor);
        break;
    case SDLK_RIGHT:
        setup->cursor = command ? strlen(path) : !shift && start != end ? end : next_character(path,setup->cursor);
        break;
    case SDLK_BACKSPACE: case SDLK_DELETE:
        if (start == end) setup->anchor = key->key == SDLK_BACKSPACE
            ? previous_character(path,start) : next_character(path,end);
        edit_path(setup,"");
        return;
    default: return;
    }
    if (!shift) setup->anchor = setup->cursor;
    reveal_cursor(setup);
}

static void place_cursor(Setup *setup, float x, bool extend) {
    const char *path = active_path(setup);
    int column = (int)((x-controls[setup->focus].x-6)/12);
    size_t offset = setup->scroll;
    while (column-- > 0 && path[offset]) offset = next_character(path,offset);
    setup->cursor = offset;
    if (!extend) setup->anchor = offset;
    reveal_cursor(setup);
}

static void release_dialog(Dialog *dialog) {
    if (SDL_AtomicDecRef(&dialog->references)) free(dialog);
}

static void SDLCALL picker_result(void *userdata, const char *const *files, int filter) {
    (void)filter;
    Dialog *dialog = userdata;
    if (!files) strcpy(dialog->error,"THE PICKER IS UNAVAILABLE. TYPE OR PASTE THE PATH.");
    else if (*files && strlen(*files) >= sizeof(dialog->result))
        strcpy(dialog->error,"THE SELECTED PATH IS TOO LONG.");
    else if (*files) strcpy(dialog->result,*files);
    SDL_SetAtomicInt(&dialog->ready,1);
    release_dialog(dialog);
}

static void check_files(Setup *setup);

static void browse(Setup *setup, SetupPath path) {
    Dialog *dialog = calloc(1,sizeof(*dialog));
    if (!dialog) { strcpy(setup->notice,"CANNOT OPEN THE PICKER. TYPE OR PASTE THE PATH."); return; }
    SDL_SetAtomicInt(&dialog->references,2);
    dialog->target = path;
    setup->dialog = dialog;
    sync_text_input(setup);
#ifdef MISTENGINE_COCOA_EDIT_MENU
    setup_macos_picker_menu(true);
#endif
    strcpy(dialog->location,setup->prefs->paths[path]);
#ifdef __APPLE__
    size_t length = strlen(dialog->location);
    if (path != SETUP_LIBRARY && length && length+1 < sizeof(dialog->location)
        && dialog->location[length-1] != '/' && dialog->location[length-1] != '\\')
        strcat(dialog->location,"/");
#endif
    const char *location = *dialog->location ? dialog->location : NULL;
    if (path == SETUP_LIBRARY)
        SDL_ShowOpenFileDialog(picker_result,dialog,setup->window,NULL,0,location,false);
    else
        SDL_ShowOpenFolderDialog(picker_result,dialog,setup->window,location,false);
}

static bool collect_dialog(Setup *setup) {
    Dialog *dialog = setup->dialog;
    if (!dialog || !SDL_GetAtomicInt(&dialog->ready)) return false;
    static const int fields[SETUP_PATHS] = {GAME_FIELD,ORIGINAL_FIELD,ROM_FIELD,LIBRARY_FIELD};
    setup->dialog = NULL;
#ifdef MISTENGINE_COCOA_EDIT_MENU
    setup_macos_picker_menu(false);
#endif
    if (*dialog->error) strcpy(setup->notice,dialog->error);
    if (*dialog->result) {
        focus(setup,fields[dialog->target]);
        select_path(setup);
        if (edit_path(setup,dialog->result) && (dialog->target == SETUP_GAME || dialog->target == SETUP_ORIGINAL))
            check_files(setup);
    }
    sync_text_input(setup);
    release_dialog(dialog);
    return true;
}

static bool media_exists(GameData *game, const char *name) {
    GdMedia file;
    if (!gd_open_media(game,name,&file)) return false;
    gd_close_media(&file);
    return true;
}

static bool installed_file(const GameData *game, const char *name) {
    char path[8192];
    int length = snprintf(path,sizeof(path),"%s/%s",game->directory,name);
    if (length < 0 || (size_t)length >= sizeof(path)) return false;
    FILE *file = gd_open_file(path);
    if (!file) return false;
    bool present = fgetc(file) != EOF;
    fclose(file);
    return present;
}

bool setup_validate_game(GameData *game) {
    const char *missing = !game->dialogue_base_available ? "INIT"
        : !game->npc_definitions.count ? "NPCS.DAT"
        : !game->object_definitions.count ? "OBJECTS.DAT"
        : !installed_file(game,"T") ? "T"
        : !installed_file(game,"SAMPLE.AD") ? "SAMPLE.AD" : NULL;
    if (missing) {
        snprintf(game->error,sizeof(game->error),"%s is missing or invalid.",missing);
        return false;
    }
    MainMenu menu = {0};
    bool ok = menu_open(&menu,game);
    menu_close(&menu);
    return ok;
}

static void feature_status(Setup *setup) {
    bool quick = installed_file(setup->game,"SAVE01/SAVE.DAT") && installed_file(setup->game,"SAVE01/LEV022.DAT");
    bool cd = media_exists(setup->game,"RES9") && media_exists(setup->game,"RES10")
        && media_exists(setup->game,"CINE00.ANM") && media_exists(setup->game,"CINE12.ANM");
    snprintf(setup->features,sizeof(setup->features),"QUICK START: %s    CD MEDIA: %s",
             quick ? "FOUND" : "MISSING",cd ? "FOUND" : "INCOMPLETE");
}

static void installation_error(Setup *setup, const char *error) {
    const char *digest = strstr(error," (SHA-256");
    const char *advice = "Choose the installed Ravenloft folder containing COLORS and RES0.";
    if (digest) advice = "Use files from the supported DOS release.";
    else if (strstr(error,"supplied DOS installation"))
        advice = *setup->prefs->paths[SETUP_ORIGINAL]
            ? "Check the separate folder in Advanced Options for the required original files."
            : "Select the full DOS installation, or use Advanced Options for separate files.";
    int length = digest ? (int)(digest-error) : (int)strlen(error);
    snprintf(setup->message,sizeof(setup->message),"%.*s%s %s",length,error,
             length && error[length-1] == '.' ? "" : ".",advice);
}

static void validate(Setup *setup) {
    setup->checked = true;
    setup->ready = setup->save_failed = false;
    setup->notice[0] = '\0';
    const char *data = setup->prefs->paths[SETUP_GAME], *original = setup->prefs->paths[SETUP_ORIGINAL];
    if (!*data) {
        strcpy(setup->message,"CHOOSE A GAME DIRECTORY FIRST.");
        return;
    }
    if (secondary(setup)) {
        GameSetup *games = setup->games;
        setup->ready = games->validate(games->selected,data,games->create_party);
        strcpy(setup->message,setup->ready ? "ORIGINAL GAME RESOURCES VALIDATED." :
               "CHECK THE SELECTED GAME, INSTALLED DOS FILES AND CD IMAGE.");
        return;
    }
    if (!setup->install_ok) {
        GameData *game = setup->game;
        if (!gd_open_with_original(game,data,*original ? original : data) || !setup_validate_game(game)) {
            installation_error(setup,game->error);
            gd_close(game);
            return;
        }
        setup->install_ok = true;
        if (setup->use_legacy_profile) {
            setup->prefs->profile = player_preferences_read(setup->settings,game->directory,setup->prefs);
            setup->use_legacy_profile = false;
        }
        feature_status(setup);
    }
    if (setup->prefs->backend != MUSIC_ADLIB) {
        if (!setup->game->roland_music_offset || setup->game->roland_music_offset >= setup->game->resources[5].count) {
            strcpy(setup->message,"THE ROLAND SCORE BANK IS MISSING. SELECT ADLIB TO CONTINUE.");
            return;
        }
        if (!*setup->prefs->paths[SETUP_ROMS]) {
            strcpy(setup->message,"Choose the Roland ROM directory with the matching control and PCM ROMs, or select AdLib.");
            return;
        }
        RolandMusic *music = roland_create(&setup->game->original, setup->prefs->backend == MUSIC_CM32L,
                                           setup->prefs->paths[SETUP_ROMS],setup->prefs->paths[SETUP_LIBRARY],
                                           AUDIO_RATE,setup->message,sizeof(setup->message));
        if (!music) {
            if (strstr(setup->message,"--roland-library"))
                strcpy(setup->message,"Cannot load Munt. Check the trusted library path, architecture and dependencies or select AdLib.");
            else SDL_strlcat(setup->message," Check the ROM pair or select AdLib.",sizeof(setup->message));
            return;
        }
        snprintf(setup->message,sizeof(setup->message),"ROLAND PLAYBACK VALIDATED. %s",roland_description(music));
        roland_destroy(music);
    } else strcpy(setup->message,"ORIGINAL FILES AND TITLE ART VALIDATED.");
    setup->ready = true;
}

static void check_files(Setup *setup) {
    if (setup->install_ok) gd_close(setup->game);
    setup->install_ok = false;
    setup->features[0] = '\0';
    validate(setup);
}

static bool normalize_paths(SetupPreferences *value) {
    char *cwd = NULL;
    bool ok = true;
    for (unsigned i = 0; i < SETUP_PATHS && ok; ++i) {
        if (i >= SETUP_ROMS && value->backend == MUSIC_ADLIB) break;
        char *path = value->paths[i];
#ifdef _WIN32
        if (path[0] == '\\' || (path[0] && path[1] == ':' && (path[2] == '\\' || path[2] == '/'))) continue;
        if (path[0] && path[1] == ':') { ok = false; break; }
#endif
        if (!*path || *path == '/') continue;
        if (!cwd) cwd = SDL_GetCurrentDirectory();
        char absolute[SAVE_PATH_SIZE];
        int length = cwd ? snprintf(absolute,sizeof(absolute),"%s%s",cwd,path) : -1;
        ok = length > 0 && length < SAVE_PATH_SIZE;
        if (ok) strcpy(path,absolute);
    }
    SDL_free(cwd);
    return ok;
}

/* Return -1 while the wizard remains open. */
static int activate(Setup *setup, int id, const char *settings) {
    if (!enabled(setup,id)) return -1;
    switch (id) {
    case GRAPHICS:
        gx_begin(&setup->editor,setup->prefs->graphics,NULL);
        setup->graphics_open=true;
        break;
    case STRAHD_GAME: case STONE_GAME: case MEN_GAME: {
        GameSetup *games = setup->games;
        invalidate(setup,SETUP_GAME);
        games->old_ways = false;
        games->selected = id == STONE_GAME ? GD_STONE : id == MEN_GAME ? GD_MENZOBERRANZAN : GD_STRAHD;
        setup->prefs = &games->prefs[games->selected];
        setup->settings = games->settings[games->selected];
        setup->advanced = false;
        check_files(setup);
        break;
    }
    case QUICK: case CREATE_PARTY:
        setup->games->create_party = id == CREATE_PARTY;
        check_files(setup);
        break;
    case GAME_PICK: case ORIGINAL_PICK: case ROM_PICK: case LIBRARY_PICK:
        browse(setup,(SetupPath)path_index(id));
        break;
    case GAME_PASTE:
        focus(setup,GAME_FIELD);
        select_path(setup);
        paste_path(setup);
        break;
    case ADVANCED:
        setup->advanced = !setup->advanced;
        break;
    case CHECK_DATA:
        check_files(setup);
        break;
    case CLASSIC: case ENHANCED: case OLD_WAYS:
        setup->use_legacy_profile = false;
        if (setup->games && !secondary(setup) && setup->games->old_ways != (id == OLD_WAYS)) {
            GameSetup *g=setup->games;
            if (!g->initialized) {
                g->experimental=g->prefs[GD_STRAHD];
                g->initialized=true;
            }
            g->old_ways=id==OLD_WAYS;
            g->experimental.old_ways=true;
            g->experimental.profile=PROFILE_ENHANCED;
            invalidate(setup,SETUP_GAME);
            setup->prefs=g->old_ways ? &g->experimental : &g->prefs[GD_STRAHD];
            setup->settings=g->old_ways ? g->experimental_settings : g->settings[GD_STRAHD];
            setup->save_failed=false;
            check_files(setup);
        }
        setup->prefs->profile = id == CLASSIC ? PROFILE_CLASSIC : PROFILE_ENHANCED;
        break;
    case ADLIB: case MT32: case CM32L:
        if (setup->prefs->backend != (MusicBackend)(id-ADLIB)) {
            setup->prefs->backend = (MusicBackend)(id-ADLIB);
            invalidate(setup,SETUP_ROMS);
            if (setup->install_ok && id == ADLIB) validate(setup);
        }
        break;
    case CANCEL: return SETUP_CANCEL;
    case CONTINUE: {
        SetupPreferences value = *setup->prefs;
        if (!normalize_paths(&value)) {
            strcpy(setup->notice,"USE ABSOLUTE, SHORTER PATHS BEFORE SAVING.");
            break;
        }
        if (!setup->save_failed && !setup_preferences_write(setup->games ? setup->settings : settings,&value)) {
            setup->save_failed = true;
            strcpy(setup->notice,"PREFERENCES COULD NOT BE SAVED. YOU CAN PLAY ONCE.");
            break;
        }
        *setup->prefs = value;
        return SETUP_ACCEPT;
    }
    }
    return -1;
}

static int hit(Setup *setup, float x, float y) {
    for (int i = 0; i < CONTROLS; ++i)
        if (enabled(setup,i) && SDL_PointInRectFloat(&(SDL_FPoint){x,y},&controls[i])) return i;
    return -1;
}

static int handle_event(Setup *setup, SDL_Renderer *renderer, SDL_Event event, const char *settings) {
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return SETUP_CANCEL;
    if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED || event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        setup->dragging = false;
        sync_text_input(setup);
    }
    if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) setup->hover = -1;
    if (setup->dialog) return -1;
    if (setup->graphics_open) {
        if (gx_event(&setup->editor,&setup->prefs->graphics,renderer,event)) setup->graphics_open=false;
        return -1;
    }
    if (event.type == SDL_EVENT_MOUSE_MOTION && SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
        setup->hover = hit(setup,event.motion.x,event.motion.y);
        if (setup->dragging && (event.motion.state & SDL_BUTTON_LMASK))
            place_cursor(setup,event.motion.x,true);
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
        setup->dragging = false;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT
        && SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
        int id = hit(setup,event.button.x,event.button.y);
        if (id >= 0) {
            focus(setup,id);
            if (is_field(id)) {
                if (event.button.clicks > 1) select_path(setup);
                else place_cursor(setup,event.button.x,SDL_GetModState() & SDL_KMOD_SHIFT);
                setup->dragging = true;
            }
            return activate(setup,id,settings);
        }
    }
    if (event.type == SDL_EVENT_TEXT_INPUT) edit_path(setup,event.text.text);
    if (event.type != SDL_EVENT_KEY_DOWN) return -1;
    SDL_Keycode key = event.key.key;
    if (key == SDLK_ESCAPE) return SETUP_CANCEL;
    if (key == SDLK_TAB) {
        int step = event.key.mod & SDL_KMOD_SHIFT ? -1 : 1, next = setup->focus;
        do { next = (next+step+CONTROLS)%CONTROLS; } while (!enabled(setup,next));
        focus(setup,next);
    } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !event.key.repeat) {
        return activate(setup,is_field(setup->focus) ? CHECK_DATA : setup->focus,settings);
    } else if (is_field(setup->focus)) path_key(setup,&event.key);
    return -1;
}

static SetupResult run_setup(GameSetup *games, SetupPreferences *preferences, const char *settings, GameData *game,
                      const char *initial_error, bool use_legacy_profile) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return SETUP_ERROR;
    SDL_Window *window = SDL_CreateWindow("MistEngine v0.3.0-beta.2 | Kingdoms in the Mist | Setup",WIDTH,HEIGHT,SDL_WINDOW_RESIZABLE);
    branding_window_icon(window);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window,"software") : NULL;
    if (!renderer || !SDL_SetRenderLogicalPresentation(renderer,WIDTH,HEIGHT,SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return SETUP_ERROR;
    }
    SDL_SetWindowMinimumSize(window,870,570);
    SDL_RaiseWindow(window);
    Setup setup = {.games = games,.prefs = preferences,.game = game,.window = window,.settings = settings,
                   .focus = -1,.hover = -1,.use_legacy_profile = use_legacy_profile};
    setup.illustration = branding_illustration(renderer);
    strcpy(setup.message,"Browse for the installed game. After typing or pasting a path, choose Check Files.");
    if (initial_error && *initial_error) {
        installation_error(&setup,initial_error);
        setup.checked = true;
    }
    if (games) {
        focus(&setup,STRAHD_GAME);
        check_files(&setup);
    } else focus(&setup,GAME_FIELD);
    int result = -1;
    bool redraw = true;
    while (result < 0) {
        if (collect_dialog(&setup) || redraw) {
            render_setup(renderer,&setup);
            SDL_RenderPresent(renderer);
        }
        SDL_Event event;
        redraw = SDL_WaitEventTimeout(&event,60);
        if (redraw) {
            do {
                result = handle_event(&setup,renderer,event,settings);
            } while (result < 0 && SDL_PollEvent(&event));
        }
    }
    if (setup.dialog) {
#ifdef MISTENGINE_COCOA_EDIT_MENU
        setup_macos_picker_menu(false);
#endif
        release_dialog(setup.dialog);
    }
    if (result != SETUP_ACCEPT && setup.install_ok) gd_close(game);
    if (SDL_TextInputActive(window)) SDL_StopTextInput(window);
    if (setup.illustration) SDL_DestroyTexture(setup.illustration);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return (SetupResult)result;
}

SetupResult setup_run(SetupPreferences *preferences, const char *settings, GameData *game,
                      const char *initial_error, bool use_legacy_profile) {
    return run_setup(NULL,preferences,settings,game,initial_error,use_legacy_profile);
}

SetupResult setup_games(GameSetup *games) {
    GameData game = {0};
    SetupResult result = run_setup(games,&games->prefs[games->selected],games->settings[games->selected],
                                   &game,NULL,false);
    gd_close(&game);
    return result;
}

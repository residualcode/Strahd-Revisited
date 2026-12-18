#include "unified.h"
#include "men_ui.h"
#include "stone.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[] = {
    [GD_STRAHD] = "strahd", [GD_STONE] = "stone", [GD_MENZOBERRANZAN] = "men"
};

/* Probe with the same loaders used at startup. No window, saves or audio. */
static bool validate_game(GdGameId id, const char *path, bool create) {
    if (id == GD_STONE) {
        Stone *s = calloc(1,sizeof *s);
        if (!s) return false;
        /* Quick Start alone would not exercise the executable tables used in combat. */
        uint8_t *code = original_stone_adventure(path,s->game.error,sizeof s->game.error);
        bool ok = code && gd_open_stone(&s->game,path) && stone_prepare(s)
                  && (create ? stone_create(s) : stone_start(s));
        free(code);
        stone_close(s);
        free(s);
        return ok;
    }
    if (id != GD_MENZOBERRANZAN) return false;
    MenData *data = men_open(path);
    bool ok = data && men_ui_tables(data);
    men_close(data);
    return ok;
}

static bool child(char out[SAVE_PATH_SIZE], const char *root, const char *name) {
    int length = snprintf(out,SAVE_PATH_SIZE,"%s/%s",root,name);
    return length > 0 && length < SAVE_PATH_SIZE;
}

static bool prepare(GameSetup *games, const char *root) {
    for (unsigned i = 0; i < SDL_arraysize(names); ++i) {
        char dir[SAVE_PATH_SIZE];
        SetupPreferences *p = &games->prefs[i];
        if (!child(dir,root,names[i]) || !child(games->settings[i],dir,"Settings")
            || !child(games->saves[i],dir,"Saves")
            || !SDL_CreateDirectory(games->settings[i]) || !SDL_CreateDirectory(games->saves[i]))
            return false;
        if (!setup_preferences_read(games->settings[i],p)) {
            p->profile = PROFILE_CLASSIC;
            if (!child(p->paths[SETUP_GAME],dir,"game-data")) return false;
        }
    }
    return true;
}

/* Keep module-specific replay arguments intact. Each module owns SDL until exit. */
static int launch(GameSetup *games, int argc, char **argv, bool interactive) {
    GdGameId id = games->selected;
    SetupPreferences *p = &games->prefs[id];
    char save[SAVE_PATH_SIZE], settings[SAVE_PATH_SIZE];
    bool enhanced = interactive && p->profile == PROFILE_ENHANCED;
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i],"--enhanced")) enhanced = true;
    if (id != GD_STRAHD &&
        (!child(save,games->saves[id],id == GD_STONE ? "expedition.sp9" : "Adventure.men")
         || !child(settings,games->settings[id],enhanced ? "Enhanced.cfg" : "Classic.cfg")))
        return 1;
    char **args = calloc((size_t)argc+10,sizeof *args);
    if (!args) return 1;
    int n = 0;
    args[n++] = argv[0];
    if (id == GD_STRAHD) {
        args[n++] = "--settings-dir";
        args[n++] = games->settings[id];
        args[n++] = "--save-dir";
        args[n++] = games->saves[id];
        if (!interactive) {
            args[n++] = "--game-dir";
            args[n++] = p->paths[SETUP_GAME];
        }
    } else {
        args[n++] = "--data";
        args[n++] = p->paths[SETUP_GAME];
        args[n++] = "--save";
        args[n++] = save;
        if (interactive && enhanced) {
            args[n++] = "--enhanced";
            if (id == GD_STONE) args[n++] = "--accelerate";
        }
        if (id == GD_STONE && games->create_party) args[n++] = "--create";
    }
    for (int i = 1; i < argc; ++i) args[n++] = argv[i];
    int status;
    switch (id) {
    case GD_STRAHD: status = strahd_main(n,args,interactive ? p : NULL); break;
    case GD_STONE: status = stone_main(n,args,settings); break;
    case GD_MENZOBERRANZAN: status = men_main(n,args,settings); break;
    default: status = 2;
    }
    free(args);
    return status;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1],"--help")) {
        puts("MistEngine 0.3.0-alpha\n"
             "Run without arguments or with --setup to choose a game.\n"
             "Use --game strahd, --game stone or --game men before game options.\n"
             "Strahd options follow.");
    }
    const char *root = NULL;
    if (argc >= 3 && !strcmp(argv[1],"--engine-root")) {
        root = argv[2];
        argc -= 2;
        argv += 2;
    }
    bool interactive = argc == 1 || (argc == 2 && !strcmp(argv[1],"--setup"));
    GameSetup games = {.validate = validate_game};
    if (!interactive) {
        if (strcmp(argv[1],"--game")) {
            /* Existing Strahd command-line tools pass their own paths. */
            if (root) return 2;
            return strahd_main(argc,argv,NULL);
        }
        unsigned i = 0;
        while (argc >= 3 && i < SDL_arraysize(names) && strcmp(names[i],argv[2])) ++i;
        if (argc < 3 || i == SDL_arraysize(names)) {
            fprintf(stderr,"Use --game strahd, --game stone or --game men.\n");
            return 2;
        }
        games.selected = (GdGameId)i;
        argc -= 2;
        argv += 2;
    }
    char *defaults = root ? NULL : SDL_GetPrefPath("MistEngine","0.3");
    bool ready = (root || defaults) && prepare(&games,root ? root : defaults);
    SDL_free(defaults);
    if (!ready) {
        fprintf(stderr,"Cannot prepare MistEngine settings and saves. %s\n",SDL_GetError());
        return 1;
    }
    if (interactive) {
        SetupResult result = setup_games(&games);
        if (result != SETUP_ACCEPT) {
            if (result == SETUP_ERROR) fprintf(stderr,"Cannot open setup. %s\n",SDL_GetError());
            SDL_Quit();
            return result == SETUP_CANCEL ? 0 : 1;
        }
        argc = 1;
    }
    return launch(&games,argc,argv,interactive);
}

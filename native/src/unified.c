#ifndef _WIN32
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#endif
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

#include "upgrade.h"

static bool bank_dir(const char *path) {
    return path_kind(path)==2 || (path_kind(path)==0 && claim(path));
}

static bool prepare(GameSetup *games, const char *root) {
    for (unsigned i = 0; i < SDL_arraysize(names); ++i) {
        char dir[SAVE_PATH_SIZE];
        SetupPreferences *p = &games->prefs[i];
        if (!child(dir,root,names[i]) || !child(games->settings[i],dir,"Settings")
            || !child(games->saves[i],dir,"Saves")
            || !bank_dir(dir) || !bank_dir(games->settings[i]) || !bank_dir(games->saves[i]))
            return false;
        if (!setup_preferences_read(games->settings[i],p)) {
            p->profile = PROFILE_CLASSIC;
            if (!child(p->paths[SETUP_GAME],dir,"game-data")) return false;
        }
    }
    char exp[SAVE_PATH_SIZE];
    if (!child(exp,root,"old-ways") || !bank_dir(exp)
        || !child(games->experimental_settings,exp,"Settings") || !bank_dir(games->experimental_settings)
        || !child(games->experimental_saves,exp,"Saves") || !bank_dir(games->experimental_saves)) return false;
    games->initialized=setup_preferences_read(games->experimental_settings,&games->experimental);
    return true;
}

/* Keep module-specific replay arguments intact. Each module owns SDL until exit. */
static int launch(GameSetup *games, int argc, char **argv, bool interactive) {
    GdGameId id = games->selected;
    SetupPreferences *p = games->old_ways ? &games->experimental : &games->prefs[id];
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
        args[n++] = games->old_ways ? games->experimental_settings : games->settings[id];
        args[n++] = "--save-dir";
        args[n++] = games->old_ways ? games->experimental_saves : games->saves[id];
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
    case GD_STRAHD: status = strahd_main(n,args,(interactive || games->old_ways) ? p : NULL); break;
    case GD_STONE: status = stone_main(n,args,settings); break;
    case GD_MENZOBERRANZAN: status = men_main(n,args,settings); break;
    default: status = 2;
    }
    free(args);
    return status;
}

static int run_engine(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1],"--version")) {
        puts("MistEngine v0.3.0-beta.2 - Kingdoms in the Mist");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--help")) {
        puts("MistEngine v0.3.0-beta.2 - Kingdoms in the Mist\n"
             "Run without arguments or with --setup to choose a game.\n"
             "Use --game strahd, --game stone or --game men before game options.\n"
             "Put --diagnostics first to include Munt rhythm diagnostics on stderr.\n"
             "Choose The Old Ways in Setup or use --game strahd --old-ways.");
        return 0;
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
            fprintf(stderr,"Use Setup or specify --game first.\n");
            return 2;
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
    char working[SAVE_PATH_SIZE];
    bool ready = (root || defaults) && upgrade(root ? root : defaults,working) && prepare(&games,working);
    SDL_free(defaults);
    if (!ready) {
        const char *warning="Could not verify the Beta 2 backup or open storage. Play cancelled. "
            "Close other copies, check free space and write access, and preserve any Beta2.partial folder. See UPGRADING.md.";
        fprintf(stderr,"%s\n",warning);
        if (interactive) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"MistEngine",warning,NULL);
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
    if (!interactive && games.selected==GD_STRAHD && argc>=2 && !strcmp(argv[1],"--old-ways")) {
        if (!games.initialized) games.experimental=games.prefs[GD_STRAHD];
        games.old_ways=games.experimental.old_ways=true;
        games.experimental.profile=PROFILE_ENHANCED;
        --argc;
        ++argv;
    }
    for (int i=1;i<argc;++i) {
        if (!strcmp(argv[i],"--save-dir") || !strcmp(argv[i],"--settings-dir") ||
            !strcmp(argv[i],"--save") || !strcmp(argv[i],"--settings") ||
            (games.old_ways && (!strcmp(argv[i],"--classic") || !strcmp(argv[i],"--setup")))) return 2;
    }
    return launch(&games,argc,argv,interactive);
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>

/* GUI executables may inherit pipes (automation), an existing console
   or no CRT handles at all. Never replace a redirected stream. */
static bool output_ready(FILE *file) {
    int fd=_fileno(file);
    if (fd<0) return false;
    intptr_t h=_get_osfhandle(fd);
    return h!=-1 && h!=-2 && h!=0;
}

static bool windows_output(bool command,bool *logged) {
    if (command && (!output_ready(stdout) || !output_ready(stderr))
        && (AttachConsole(ATTACH_PARENT_PROCESS) || GetLastError()==ERROR_ACCESS_DENIED)) {
        if (!output_ready(stdout)) freopen("CONOUT$","w",stdout);
        if (!output_ready(stderr)) freopen("CONOUT$","w",stderr);
    }
    if (output_ready(stderr)) return true;
    char *dir=SDL_GetPrefPath("MistEngine","0.3");
    if (dir) {
        char path[SAVE_PATH_SIZE];
        wchar_t wide[SAVE_PATH_SIZE];
        if (child(path,dir,"diagnostics.log")
            && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,SDL_arraysize(wide))
            && _wfreopen(wide,L"a",stderr)) {
            setvbuf(stderr,NULL,_IONBF,0);
            *logged=true;
        }
        SDL_free(dir);
    }
    return false;
}
#endif

static void SDLCALL diagnostic_log(void *data,int category,SDL_LogPriority priority,const char *message) {
    (void)data;
    (void)category;
    (void)priority;
    fprintf(stderr,"%s\n",message);
}

int main(int argc,char **argv) {
    bool diagnostics=argc>1 && !strcmp(argv[1],"--diagnostics");
#ifdef _WIN32
    bool logged=false;
    bool attached=windows_output(argc>1,&logged);
#endif
    if (diagnostics) {
        SDL_SetLogOutputFunction(diagnostic_log,NULL);
        SDL_SetLogPriority(SDL_LOG_CATEGORY_AUDIO,SDL_LOG_PRIORITY_DEBUG);
        --argc;
        ++argv;
    }
    int status=run_engine(argc,argv);
#ifdef _WIN32
    if (status && !attached) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"MistEngine",
            logged ? "MistEngine exited with an error. See %APPDATA%\\MistEngine\\0.3\\diagnostics.log"
                   : "MistEngine exited with an error. Run Play.cmd --diagnostics from a terminal for details.",NULL);
    }
#endif
    return status;
}

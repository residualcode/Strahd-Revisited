#include "unified.h"
#include "men_events.h"
#include "men_underdark.h"
#include "men_render.h"
#include "men_movie.h"
#include "men_final.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    MenPlay play;
    SceneWorkspace workspace;
    MenMovie movie;
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    uint32_t frame[320*400];
    int film, pace, caption;
    uint64_t next_frame;
    const char *save,*settings;
    bool paused;
    bool enhanced, done, look, timings, testing;
} App;

static bool capture(App *a,const char *path) {
    SDL_Surface *s=SDL_CreateSurfaceFrom(320,400,SDL_PIXELFORMAT_ARGB8888,a->frame,320*4);
    bool ok=s && SDL_SavePNG(s,path);
    SDL_DestroySurface(s);
    return ok;
}

static void movie(App *a,int film) {
    static const char *const paths[]={"","CINE/LOGOS.DFA","CINE/OPEN-A.DFA","CINE/OPEN-B.DFA","CINE/OPEN-C.DFA","CINE/CINEM5.DFA","CINE/CINEM6.DFA","CINE/CINEM4.DFA","CINE/CINEM3.DFA","CINE/CINEM8.DFA",
        "CINE/CINEM10.DFA","CINE/END-A.DFA","CINE/END-B.DFA","CINE/CINEM9.DFA"};
    if (a->film>=10) audio_cancel_speech(&a->play.audio);
    a->caption=0;
    a->film=0;
    if (film>=1 && film<=13 && men_movie_open(&a->movie,men_game(a->play.data),paths[film])) {
        /* C+17528..17649 selects the score by RES5 index. */
        if (film>=10) {
            unsigned track=film==10?44:film==13?39:37,count;
            if (audio_music_sequences(men_game(a->play.data),track,&count))
                audio_select_sequence(&a->play.audio,men_game(a->play.data),track,count>1?1:0);
        }
        a->film=film;
        a->next_frame=0;
    } else {
        free(a->movie.data);
        a->movie.data=NULL;
    }
}

/* CODE.2 C+f3d4 plays both parts, then exits. Return to the
   native main menu with no resumable combat after the final frame. */
static void finish_movie(App *a,bool skip) {
    int film=a->film;
    if (film==12) {
        audio_stop(&a->play.audio);
        a->play.state.ui.mode=MEN_MENU;
        a->play.state.ui.cursor=0;
        a->paused=false;
        a->look=false;
        if (a->window) SDL_SetWindowRelativeMouseMode(a->window,false);
    }
    movie(a,(film==11 || (!skip && film<4))?film+1:0);
}

/* C+17154, C+17528..17649. The opening and older films have
   different schedules. Original frame numbers start at zero. */
static void movie_cues(App *a) {
    static const struct { int film; unsigned frame,voice; int text; } cues[]={
        {10,62,254,1021},
        {11,11,42,452},{11,138,255,1022},{11,167,256,1023},
        {12,110,43,453},{12,198,257,1024},{12,300,221,0},
        {13,300,253,1020}
    };
    Audio *audio=&a->play.audio;
    unsigned frame=a->movie.frame-1;
    if (a->film==10 && frame==26) audio_request(audio,221,100,0,1);
    if (a->film==12 && frame==21) audio_request(audio,370,100,0,1);
    for (unsigned i=0;i<sizeof cues/sizeof cues[0];i++) {
        if (a->film!=cues[i].film || frame!=cues[i].frame) continue;
        bool played=audio_speech(audio,men_game(a->play.data),cues[i].voice);
        a->caption=played?0:cues[i].text;
    }
    if (a->caption) {
        char line[512];
        if (gd_text(men_game(a->play.data),a->caption,line,sizeof line)) {
            char *end=strrchr(line,'"');
            if (end && end!=line) end[1]=0;
            men_text(a->play.data,a->frame,12,320,296,0xffffffff,line);
        }
    }
}

static void draw(App *a) {
    MenPlay *g=&a->play;
    MenState *s=&g->state;
    if (a->film && SDL_GetTicks()>=a->next_frame) {
        if (!men_movie_next(&a->movie,a->frame)) finish_movie(a,false);
        else {
            if (a->film>=10) movie_cues(a);
            /* Anchor to the scheduled frame time so 60 Hz presentation
               does not add a partial refresh period to every frame. */
            uint64_t now=SDL_GetTicks();
            if (!a->next_frame || now-a->next_frame>1000) a->next_frame=now;
            a->next_frame+=a->movie.delay;
        }
    }
    if (!a->film && (s->quest&MEN_CITY) && s->ui.mode==MEN_PLAY) {
        men_city_draw(g,a->frame);
    } else if (!a->film) {
        memset(a->frame,0,sizeof a->frame);
        if (s->ui.mode==MEN_PLAY) {
            unsigned original=g->map.grid.placement_count;
            men_show_projectiles(g);
            men_render(g->data,&g->map,&a->workspace,a->frame,
                                             s->x,s->y,s->angle,SDL_GetTicks());
            g->map.grid.placement_count=original;
            if (s->river_step) men_boat(g->data,&g->map,a->frame,s->angle);
        }
        int facing=(1-(int)lround(s->angle/90)+4)%4;
        men_ui_draw(&s->ui,(s->house&MEN_DISGUISE)!=0,g->data,a->frame,s->level,(int)s->x,(int)s->y,facing,&g->map);
        if (s->story.text && s->ui.mode==MEN_PLAY) men_speech(g,a->frame);
    }
    SDL_UpdateTexture(a->texture,NULL,a->frame,320*4);
    SDL_RenderClear(a->renderer);
    SDL_RenderTexture(a->renderer,a->texture,NULL,NULL);
    SDL_RenderPresent(a->renderer);
}

static void save_settings(App *a) {
    if (!a->settings) return;
    uint8_t flags=(a->timings?1:0) | (a->play.free_move?2:0) |
                  ((SDL_GetWindowFlags(a->window)&SDL_WINDOW_FULLSCREEN)?4:0);
    SDL_SaveFile(a->settings,&flags,1);
}

static void toggle(App *a) {
    MenPlay *g=&a->play;
    g->free_move=!g->free_move;
    if (!g->free_move) {
        g->state.angle=90*round(g->state.angle/90);
        a->look=false;
        SDL_SetWindowRelativeMouseMode(a->window,false);
    }
    save_settings(a);
    SDL_strlcpy(g->state.ui.message,g->free_move?"Free movement":"Stepping mode",80);
}

static void walk(App *a,double forward,double right) {
    uint64_t before=a->play.state.house;
    int from=a->play.state.level;
    men_walk(&a->play,forward,right);
    if ((a->play.state.house&~before)&MEN_RITUAL) movie(a,10);
    if ((a->play.state.house&~before)&MEN_RAID) movie(a,13);
    if (from==11 && a->play.state.level==13) movie(a,5);
    if (from==18 && a->play.state.level==30) movie(a,6);
    if (from==33 && a->play.state.level==35) movie(a,7);
}

static bool input(App *a,int k,int x,int y) {
    MenPlay *g=&a->play;
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    if (a->film) { finish_movie(a,true); return true; }
    if (k==SDLK_F11) {
        SDL_SetWindowFullscreen(a->window,!(SDL_GetWindowFlags(a->window)&SDL_WINDOW_FULLSCREEN));
        SDL_SyncWindow(a->window);
        save_settings(a);
        return true;
    }
    if (k==SDLK_F3) { a->timings=!a->timings; save_settings(a); return true; }
    if (k==SDLK_F9) {
        bool ok=men_load(g,a->save);
        if (ok) a->paused=false;
        SDL_strlcpy(u->message,ok?"Restored":"No compatible save",80);
        return ok;
    }
    if (!k && !(s->quest&MEN_CITY) && !s->story.text && u->mode==MEN_PLAY && x>=110 && x<132 && y>=296 && y<324) k=SDLK_F5;
    if (k==SDLK_F5 && u->mode==MEN_PLAY) {
        bool ok=men_save(g,a->save);
        SDL_strlcpy(u->message,ok?"Saved":"Save failed",80);
        return ok;
    }
    if (s->jump_frame) return true;
    u->message[0]=0;
    if (u->mode==MEN_PLAY && !s->story.text && (s->quest&MEN_CITY)) {
        men_city_select(g,k,x,y);
        if (s->story.text==741) movie(a,9);
        return true;
    }
    if (u->mode==MEN_PLAY && s->story.text) {
        int i=k-'1';
        if (!k && x>=36 && x<284)
            for (int j=0;j<s->story.count;j++)
                if (y>=g->reply_top[j] && y<g->reply_bottom[j]) i=j;
        if (s->story.count && (unsigned)i>=(unsigned)s->story.count) return true;
        if (!k || k==SDLK_SPACE || k==SDLK_RETURN || s->story.count) {
            if (!men_answer(g,s->story.count?i:0))
                men_story(&s->story,u,g->data,&g->map,(int)s->x,(int)s->y,3,s->story.count?i:0);
        }
        return true;
    }
    if (u->mode==MEN_PLAY && !k && x>=138 && x<182 && y>=261 && y<285) k=SDLK_G;
    if (u->mode==MEN_AUTOMAP && k==SDLK_F8) return capture(a,"Map.png");
    if (a->paused && u->mode==MEN_MENU && k==SDLK_ESCAPE) {
        a->paused=false;
        u->mode=MEN_PLAY;
        return true;
    }
    int cmd=men_ui_input(u,g->data,k,x,y);
    if (u->mode==MEN_CREATE || cmd==2) a->paused=false;
    if (cmd==1) return true;
    if (cmd==3) {
        if (a->paused) { a->paused=false; u->mode=MEN_PLAY; return true; }
        if (men_load(g,a->save)) return true;
        if (!men_ui_quick(u,g->data)) return false;
        cmd=2;
    }
    if (cmd==2) return men_start(g);
    if (cmd==4) { movie(a,1); return a->film!=0; }
    if (cmd==5) { a->done=true; return true; }
    if (cmd==6) return men_save(g,a->save);
    if (cmd==19) {
        s->story.text=1003;
        s->story.count=0;
        s->story.speaker=-1;
        return true;
    }

    if (u->mode!=MEN_PLAY) return true;
    if (cmd>=10 && cmd<=18) k="qweuwuasd"[cmd-10];
    if (k==SDLK_ESCAPE) {
        a->look=false;
        SDL_SetWindowRelativeMouseMode(a->window,false);
        a->paused=true;
        u->cursor=1;
        u->mode=MEN_MENU;
        return true;
    }
    if (k==SDLK_G) { toggle(a); return true; }
    if (k==SDLK_F2 && a->enhanced) {
        if (!g->free_move) toggle(a);
        a->look=!a->look;
        SDL_SetWindowRelativeMouseMode(a->window,a->look);
        return true;
    }
    if (k>='1' && k<='4' && u->hero[k-'1'].name[0]) u->selected=k-'1';
    if (!u->hero[0].hp && !u->hero[1].hp && !u->hero[2].hp && !u->hero[3].hp) {
        SDL_strlcpy(u->message,"Party defeated. F9 to restore",80);
        return true;
    }
    int attack=cmd>=7 && cmd<=9?cmd:k==SDLK_F?7:k==SDLK_C?8:k==SDLK_H?9:0;
    if (attack) {
        bool ended=(s->house&MEN_END)!=0;
        men_use(g,attack);
        if (!ended && (s->house&MEN_END)) movie(a,11);
        return true;
    }
    if (k==SDLK_T && men_spider(g)) { movie(a,8); return true; }
    if (k==SDLK_Z) men_chest(g);
    if (k==SDLK_X) men_antidote(g);
    if (k==SDLK_O) men_horn(g);
    if (k==SDLK_Y) men_use(g,13);
    if (k==SDLK_L) men_use(g,11);
    if (k==SDLK_K) men_use(g,12);
    if (k==SDLK_V) men_use(g,10);
    if (k==SDLK_J) men_use(g,6);
    if (k==SDLK_R) men_rest(g);
    if (k==SDLK_SPACE || k==SDLK_RETURN || !k) men_use(g,2);
    if (k==SDLK_P) men_use(g,4);
    if (k==SDLK_U) s->angle=remainder(s->angle+180,360);
    if (g->free_move && !cmd) return true;
    int turn=(k==SDLK_Q || k==SDLK_LEFT)-(k==SDLK_E || k==SDLK_RIGHT);
    int forward=(k==SDLK_W || k==SDLK_UP)-(k==SDLK_S || k==SDLK_DOWN);
    int right=(k==SDLK_D)-(k==SDLK_A);
    if (turn) s->angle=remainder(s->angle+90*turn,360);
    if (forward || right) {
        unsigned steps=g->free_move?10:1;
        int level=s->level;
        for (unsigned i=0;i<steps && s->level==level && !s->story.text;i++)
            walk(a,forward/(double)steps,right/(double)steps);
    }
    return true;
}

static void mouse_turn(App *a,double horizontal) {
    MenState *s=&a->play.state;
    if (a->look && s->ui.mode==MEN_PLAY && !s->story.text && !s->jump_frame &&
        !(s->quest&MEN_CITY)) s->angle=remainder(s->angle-horizontal*.16,360);
}

static void move(App *a,double dt) {
    MenPlay *g=&a->play;
    MenState *s=&g->state;
    if (!g->free_move || s->jump_frame || (s->quest&MEN_CITY) || s->ui.mode!=MEN_PLAY || s->story.text || a->film) return;
    if (s->ui.stage || !(s->ui.hero[0].hp || s->ui.hero[1].hp || s->ui.hero[2].hp || s->ui.hero[3].hp)) return;
    const bool *keys=SDL_GetKeyboardState(NULL);
    int turn=(keys[SDL_SCANCODE_Q] || keys[SDL_SCANCODE_LEFT])-(keys[SDL_SCANCODE_E] || keys[SDL_SCANCODE_RIGHT]);
    int forward=(keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP])-(keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]);
    int right=keys[SDL_SCANCODE_D]-keys[SDL_SCANCODE_A];
    s->angle=remainder(s->angle+110*dt*turn,360);
    double step=2.3*dt/(forward && right?1.414:1);
    if (forward || right) walk(a,step*forward,step*right);
}

static bool replay(App *a,const char *keys) {
    for (;*keys;keys++) {
        int k=*keys=='.'?SDLK_RETURN:*keys=='#'?SDLK_F5:*keys=='@'?SDLK_F9:*keys;
        if (!input(a,k,0,0)) return false;
        /* Replay advances the same encounter clock as interactive play.
           Offscreen verification need not wait for wall-clock input. */
        const unsigned interval=a->pace?(unsigned)a->pace:200;
        uint64_t end=SDL_GetTicks()+a->pace;
        a->play.now+=interval;
        do {
            men_enemies(&a->play);
            audio_pump(&a->play.audio,men_game(a->play.data));
            draw(a);
            if (a->pace) {
                SDL_Event e;
                while (SDL_PollEvent(&e))
                    if (e.type==SDL_EVENT_QUIT || e.type==SDL_EVENT_KEY_DOWN) return false;
                SDL_Delay(12);
            }
        } while (SDL_GetTicks()<end);
    }
    return true;
}

static int run(App *a,int argc,char **argv,const char *settings) {
    const char *data="game-data",*keys="",*png=NULL,*scenario=NULL;
    int frames=0;
    bool intro=false;
    a->save="Saves/Adventure.men";
    for (int i=1;i<argc;i++) {
        if (!strcmp(argv[i],"--enhanced")) a->enhanced=true;
        else if (!strcmp(argv[i],"--intro")) intro=true;
        else if (!strcmp(argv[i],"--pace") && i+1<argc) {
            a->pace=atoi(argv[++i]);
            if (a->pace<0 || a->pace>5000) return 2;
        }
        else if (!strcmp(argv[i],"--data") && i+1<argc) data=argv[++i];
        else if (!strcmp(argv[i],"--scenario") && i+1<argc) scenario=argv[++i];
        else if (!strcmp(argv[i],"--save") && i+1<argc) a->save=argv[++i];
        else if (!strcmp(argv[i],"--keys") && i+1<argc) keys=argv[++i];
        else if (!strcmp(argv[i],"--png") && i+1<argc) png=argv[++i];
        else if (!strcmp(argv[i],"--frames") && i+1<argc) frames=atoi(argv[++i]);
        else return 2;
    }
    a->testing=frames>0;
    MenPlay *g=&a->play;
    MenState *s=&g->state;
    g->data=men_open(data);
    if (!g->data || !men_ui_tables(g->data)) {
        fprintf(stderr,"This build needs the supported Menzoberranzan CD and installed files.\n");
        return 2;
    }
    men_ui_init(&s->ui,(unsigned)SDL_GetTicksNS());
    if (!SDL_Init(SDL_INIT_VIDEO)) return 3;
    a->window=SDL_CreateWindow("MistEngine v0.3.0-beta.2 | Kingdoms in the Mist | Menzoberranzan",960,720,
                               SDL_WINDOW_RESIZABLE|(a->testing?SDL_WINDOW_HIDDEN:0));
    if (!a->window) return 3;
    if (a->enhanced) a->renderer=SDL_CreateRenderer(a->window,NULL);
    if (!a->renderer) a->renderer=SDL_CreateRenderer(a->window,"software");
    if (!a->renderer || !SDL_SetRenderLogicalPresentation(a->renderer,960,720,SDL_LOGICAL_PRESENTATION_LETTERBOX)) return 3;
    a->texture=SDL_CreateTexture(a->renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,400);
    if (!a->texture || !SDL_SetTextureScaleMode(a->texture,SDL_SCALEMODE_NEAREST)) return 3;
    audio_configure(&g->audio,true,65);
    audio_open(&g->audio);
    if (scenario && !men_load(g,scenario)) {
        fprintf(stderr,"Unable to open the selected native scenario.\n");
        return 5;
    }
    if (!a->testing && !scenario && !*keys) {
        a->settings=settings;
        SDL_IOStream *file=SDL_IOFromFile(a->settings,"rb");
        if (file) {
            uint8_t flags=0;
            if (SDL_ReadIO(file,&flags,1)==1 && flags<8) {
                a->timings=flags&1;
                g->free_move=flags&2;
                if (flags&4) SDL_SetWindowFullscreen(a->window,true);
            }
            SDL_CloseIO(file);
        }
    }
    if (intro) { movie(a,1); if (!a->film) return 4; }
    if (!replay(a,keys)) return 5;
    uint64_t last=SDL_GetTicksNS(),start=last,stats=last;
    unsigned count=0,samples=0;
    while (!a->done) {
        uint64_t now=SDL_GetTicksNS();
        g->now+=(now/1000000-last/1000000);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type==SDL_EVENT_QUIT) a->done=true;
            if (e.type==SDL_EVENT_KEY_DOWN && (!e.key.repeat ||
                (s->ui.mode==MEN_PLAY && !s->story.text && !g->free_move &&
                e.key.key>=SDLK_A && e.key.key<=SDLK_Z && strchr("wasd",e.key.key))))
                input(a,e.key.key,0,0);
            if (e.type==SDL_EVENT_MOUSE_MOTION) mouse_turn(a,e.motion.xrel);
            if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
                SDL_ConvertEventToRenderCoordinates(a->renderer,&e);
                int x=(int)(e.button.x/3),y=(int)(e.button.y/1.8);
                if ((unsigned)x<320 && (unsigned)y<400)
                    input(a,e.button.button==SDL_BUTTON_RIGHT?SDLK_P:0,x,y);
            }
        }
        move(a,fmin(.05,(now-last)*1e-9));
        last=now;
        if (a->film) g->last_effect=g->now;
        else men_enemies(g);
        audio_pump(&g->audio,men_game(g->data));
        draw(a);
        samples++; count++;
        if (now-stats>500000000) {
            char title[128]="MistEngine v0.3.0-beta.2 | Kingdoms in the Mist | Menzoberranzan";
            if (a->timings) snprintf(title,sizeof title,"Menzoberranzan | %.1f FPS | %.2f ms | %s",
                 samples*1e9/(now-stats),(now-stats)*1e-6/samples,SDL_GetRendererName(a->renderer));
            SDL_SetWindowTitle(a->window,title);
            samples=0; stats=now;
        }
        if (a->testing && count>=(unsigned)frames) break;
        double ms=(SDL_GetTicksNS()-now)*1e-6;
        if (!a->testing && ms<16) SDL_Delay((Uint32)(16-ms));
    }
    if (a->testing) printf("mode=%d level=%d position=%.2f,%.2f heading=%.1f text=%d fires=%x party=%d renderer=%s music=%u frames=%u avg=%.3fms\n",
        s->ui.mode,s->level,s->x,s->y,s->angle,s->story.text,s->story.fires,
        !!s->ui.hero[0].name[0]+!!s->ui.hero[1].name[0]+!!s->ui.hero[2].name[0]+!!s->ui.hero[3].name[0],
        SDL_GetRendererName(a->renderer),g->audio.music_track,count,(SDL_GetTicksNS()-start)*1e-6/count);
    if (a->testing) printf("hp=%d,%d,%d,%d story=%x\n",s->ui.hero[0].hp,
        s->ui.hero[1].hp,s->ui.hero[2].hp,s->ui.hero[3].hp,s->story.flags);
    return png && !capture(a,png)?6:0;
}

int men_main(int argc,char **argv,const char *settings) {
    App *a=calloc(1,sizeof *a);
    if (!a) return 1;
    int result=run(a,argc,argv,settings);
    if (result==3) fprintf(stderr,"SDL startup failed. %s\n",SDL_GetError());
    audio_close(&a->play.audio);
    men_free_map(&a->play.map);
    men_close(a->play.data);
    free(a->workspace.storage);
    free(a->movie.data);
    SDL_DestroyTexture(a->texture);
    SDL_DestroyRenderer(a->renderer);
    SDL_DestroyWindow(a->window);
    SDL_Quit();
    free(a);
    return result;
}

#ifndef MIST_GRAPHICS_MENU_H
#define MIST_GRAPHICS_MENU_H
#include "setup.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The RC3 preference byte order stays in setup.h. The page order is
   independent. -1 leaves a preference alone during a quality change. */
enum { GX_HOME, GX_WORLD, GX_LIGHT, GX_AIR, GX_REGIONS, GX_ART, GX_PAGES };
enum { GX_PRESET=FX_COUNT,GX_DISPLAY,GX_SIZE,GX_ADVANCED,GX_RESET,GX_APPLY,GX_CANCEL,GX_BACK,GX_KEEP,GX_REVERT };
typedef struct {
    const char *name, *help;
    const char *values[4];
    int quality[4];
} GraphicOption;
#define GX_TOGGLE {"OFF","ON"}
#define GX_DETAIL {"FULL","REDUCED","OFF"}
#define GX_POWER {"OFF","LOW","HIGH"}
#define GX_LEAVE {-1,-1,-1,-1}
static const GraphicOption gx_catalog[] = {
    [FX_MASTER]={"Graphics style","Original keeps the Enhanced controls. Refined adds regional art.",{"ORIGINAL","ENHANCED","REFINED"},GX_LEAVE},
    [GX_PRESET]={"World quality","Changes scenery quality. Motion and flashes stay as chosen.",{"LOW","MEDIUM","HIGH","ULTRA"},GX_LEAVE},
    [FX_RENDERER]={"Presentation","GPU display scales a CPU frame. Software is the fallback.",{"SOFTWARE","GPU DISPLAY","GPU FOREST"},GX_LEAVE},
    [GX_DISPLAY]={"Display mode","Change this window only. Confirm within 12 seconds.",{"WINDOWED","FULLSCREEN"},GX_LEAVE},
    [GX_SIZE]={"Window size","Window points. The game keeps its internal resolution.",{"CURRENT","960 X 600","1280 X 800","1600 X 1000"},GX_LEAVE},
    [GX_ADVANCED]={"Advanced graphics","Fine tune the world, light, atmosphere and picture.",{NULL},GX_LEAVE},
    [GX_RESET]={"Restore defaults","Stage the original defaults. Apply to confirm.",{NULL},GX_LEAVE},
    [GX_APPLY]={"Apply","Use these settings now. Save defaults in Options to keep them.",{NULL},GX_LEAVE},
    [GX_CANCEL]={"Cancel","Discard this draft and keep your current settings.",{NULL},GX_LEAVE},
    [GX_BACK]={"Done","Return to the summary. Your draft stays open.",{NULL},GX_LEAVE},
    [GX_KEEP]={"Keep display","Accept the new display and apply the graphics draft.",{NULL},GX_LEAVE},
    [GX_REVERT]={"Revert","Restore the previous window and discard the draft.",{NULL},GX_LEAVE},
    [FX_OUTDOORS]={"Outdoor scenery","Regional terrain and woodland cover. Refined adds detail.",{"ORIGINAL","ENHANCED","REFINED"},{0,1,2,2}},
    [FX_ROADSIDE]={"Roadside detail","Ground detail on woodland paths. Extra surface work.",GX_TOGGLE,{0,1,1,1}},
    [FX_DISTANT]={"Distant terrain","Layered ridges at the horizon. Uses a cached panorama.",GX_TOGGLE,{0,1,1,1}},
    [FX_ROOFS]={"Barovia roofs","Adds roof geometry and chimneys. Costs more in town.",GX_TOGGLE,{0,0,1,1}},
    [FX_GOTHIC]={"Gothic Barovia","Aged facades and village lighting. Upper floors need roofs.",GX_DETAIL,{2,1,0,0}},
    [FX_DETAIL]={"Village detail","Fine architectural wear. Limited by Gothic Barovia.",GX_DETAIL,{2,1,1,0}},
    [FX_INTERIOR]={"Interior detail","Regional stone and cave surfaces. Full adds fine details.",GX_DETAIL,{2,1,0,0}},
    [FX_LIGHT]={"Dynamic lighting","Illumination near flames and other sources. CPU cost.",GX_POWER,{0,1,2,2}},
    [FX_VOLUME]={"Light and haze","Adds depth to mist and light. Higher levels cost more.",GX_POWER,{0,0,1,2}},
    [FX_FOG]={"Outdoor fog","Distance haze over terrain. Higher values thicken it.",GX_POWER,{0,1,2,2}},
    [FX_SKY]={"Outdoor sky","Layered skies above open maps. Needed for lightning.",{"ORIGINAL","ENHANCED"},{0,1,1,1}},
    [FX_AIR]={"Living atmosphere","Regional air and cloud detail. Off also stops rain.",GX_DETAIL,{2,1,0,0}},
    [FX_MOTION]={"Environmental motion","Controls wind and ambient movement. Presets leave it alone.",{"OFF","SUBTLE"},GX_LEAVE},
    [FX_WEATHER]={"Weather","Rain and damp surfaces during showers. Full adds detail.",GX_DETAIL,{2,1,1,0}},
    [FX_LIGHTNING]={"Distant lightning","Opt in to storm flashes. May affect light sensitivity.",GX_TOGGLE,GX_LEAVE},
    [FX_MISTS]={"Supernatural mists","Veils in special locations. Higher quality adds detail.",GX_DETAIL,{2,1,1,0}},
    [FX_CANOPY]={"Canopy shading","Soft shadows under trees in Svalich and the western woods.",GX_DETAIL,{2,1,0,0}},
    [FX_LITTER]={"Fallen leaves","Earth and leaves near trees. Requires Full atmosphere.",GX_DETAIL,{2,2,1,0}},
    [FX_CHAPEL]={"Old Church","Weathered stone. Full adds dust around lit candles.",GX_DETAIL,{2,1,0,0}},
    [FX_VAULT]={"Burial vaults","Cool damp floors. Full adds dust near lit torches.",GX_DETAIL,{2,1,0,0}},
    [FX_SEEP]={"Ivlis moisture","Mineral stains. Full adds impacts to moving drops.",GX_DETAIL,{2,2,1,0}},
    [FX_SPLASH]={"Rain impacts","Tiny splashes on exposed village paving during rain.",GX_DETAIL,{2,2,1,0}},
    [FX_PAVING]={"Wet cobbles","Damp brick catches the sky and dries after showers.",GX_DETAIL,{2,1,0,0}},
    [FX_ASSIST]={"Interaction assistance","Right click with the free pointer, or aim and use E.",{"IMPROVED","ORIGINAL","EXACT"},GX_LEAVE},
    [FX_OBSERVE_KEY]={"Hold to observe","Magnify the view during exploration. Release to return.",{"C","V","OFF"},GX_LEAVE},
    [FX_BELL]={"Midnight bell","Old Church at midnight. Motion controls the mechanism.",{"THE WATCHER","SOLITARY TOLL","OFF"},GX_LEAVE},
    [FX_ASH]={"Undead Forest","Fade the ochre soil beneath the dead trees.",GX_DETAIL,{2,1,0,0}},
    [FX_MODELS]={"Opening assassin","Experimental voxel model for the first encounter only.",GX_TOGGLE,{0,0,0,1}},
    [FX_CREATURE]={"Creature effects","Extra shading and effects on supported creatures.",GX_DETAIL,{2,1,0,0}},
    [FX_SPELL]={"Dynamic Spell Lighting","Moving lights and impact glow. Reduced limits the work per frame.",{"REDUCED","FULL","OFF"},{2,0,0,1}},
    [FX_WEAVE]={"Magic effects","Spell detail and magic lighting. Motion adds sparks.",GX_DETAIL,{2,1,1,0}},
    [FX_CRT]={"Monitor filter","Simulate CRT scanlines. Adds a screen processing pass.",{"OFF","SUBTLE","CLASSIC VGA","ARCADE"},GX_LEAVE},
    [FX_VIGNETTE]={"Screen edges","Darken the edges of the CRT image. Preset follows filter.",{"PRESET","OFF","SOFT","DEEP"},GX_LEAVE}
};
#undef GX_LEAVE
#undef GX_POWER
#undef GX_DETAIL
#undef GX_TOGGLE

typedef struct { const char *title; unsigned count, ids[9]; } GraphicsPage;
static const GraphicsPage gx_pages[]={
    {"Overview",9,{FX_MASTER,GX_PRESET,FX_RENDERER,GX_DISPLAY,GX_SIZE,GX_ADVANCED,GX_RESET,GX_APPLY,GX_CANCEL}},
    {"World",9,{FX_OUTDOORS,FX_ROADSIDE,FX_DISTANT,FX_ROOFS,FX_GOTHIC,FX_DETAIL,FX_INTERIOR,FX_ASSIST,GX_BACK}},
    {"Lighting",5,{FX_LIGHT,FX_VOLUME,FX_FOG,FX_SPELL,GX_BACK}},
    {"Atmosphere",8,{FX_SKY,FX_AIR,FX_MOTION,FX_WEATHER,FX_LIGHTNING,FX_MISTS,FX_BELL,GX_BACK}},
    {"Regions",9,{FX_CANOPY, FX_LITTER, FX_CHAPEL, FX_VAULT, FX_SEEP, FX_SPLASH, FX_PAVING, FX_ASH, GX_BACK}},
    {"Picture",7,{FX_MODELS,FX_CREATURE,FX_WEAVE,FX_CRT,FX_VIGNETTE,FX_OBSERVE_KEY,GX_BACK}}
};
typedef struct {
    GraphicsSettings draft;
    unsigned page,row,size;
    bool fullscreen,initial_full,setup;
    int w,h;
    Uint64 deadline;
    const char *error;
} GraphicsEditor;
static unsigned gx_id(const GraphicsEditor *e,unsigned row) {
    return e->deadline ? (row ? GX_REVERT : GX_KEEP) : gx_pages[e->page].ids[row];
}
static const char *gx_reason(const GraphicsEditor *e,unsigned id) {
    const unsigned char *v=e->draft.value;
    if (id==GX_DISPLAY || id==GX_SIZE)
        return e->setup ? "Change the game window during Enhanced play." :
               id==GX_SIZE && e->fullscreen ? "Switch to windowed mode to choose a size." : NULL;
    if (id==FX_ASSIST || id==FX_OBSERVE_KEY || id==FX_RENDERER || id==FX_MASTER || id>GX_PRESET) return NULL;
    if (!v[FX_MASTER]) return "Select Enhanced or Refined to enable this option.";
    if (id==FX_VIGNETTE && !v[FX_CRT]) return "Enable a monitor filter first.";
    if (id>=FX_AIR && id<FX_COUNT && v[FX_OUTDOORS]!=2) return "Requires Refined outdoor scenery.";
    if (id==FX_SPELL) return !v[FX_LIGHT] ? "Enable Dynamic lighting first." :
        v[FX_WEAVE]==2 ? "Enable Magic effects in Picture first." : NULL;
    if (id>=FX_CANOPY && id<FX_COUNT) {
        if (v[FX_AIR]==2) return "Enable Living Atmosphere first.";
        if (id==FX_BELL && v[FX_CHAPEL]==2) return "Enable Old Church in Regions first.";
        if (id==FX_LITTER && v[FX_AIR]) return "Requires Full living atmosphere.";
        if (id>=FX_CHAPEL && id<=FX_SEEP && v[FX_INTERIOR]==2) return "Enable Interior detail first.";
        if ((id==FX_SPLASH || id==FX_PAVING) && v[FX_WEATHER]==2) return "Enable Weather first.";
        if (id==FX_SPLASH && !v[FX_MOTION]) return "Requires environmental motion.";
    }
    if (id==FX_DETAIL && v[FX_GOTHIC]==2) return "Enable Gothic Barovia first.";
    if ((id==FX_WEATHER || id==FX_LIGHTNING) && v[FX_AIR]==2) return "Enable Living Atmosphere first.";
    if (id==FX_LIGHTNING && (!v[FX_SKY] || !v[FX_MOTION] || v[FX_WEATHER]==2))
        return "Requires enhanced sky, weather and motion.";
    return NULL;
}
static int gx_quality(const GraphicsSettings *s) {
    for(int q=0;q<4;q++) {
        unsigned i=0;
        for(;i<FX_COUNT;i++){
            int v=gx_catalog[i].quality[q];
            if(v>=0 && s->value[i]!=v) break;
        }
        if(i==FX_COUNT) return q;
    }
    return -1;
}
static void gx_begin(GraphicsEditor *e,GraphicsSettings settings,SDL_Window *window) {
    *e=(GraphicsEditor){.draft=settings,.setup=!window};
    if(window){
        e->initial_full=e->fullscreen=(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=0;
        SDL_GetWindowSize(window,&e->w,&e->h);
    }
}
static const int gx_sizes[]={0,960,1280,1600};
static bool gx_display(SDL_Window *w,bool full,int width,int height) {
    if(!w || !SDL_SetWindowFullscreen(w,full) || !SDL_SyncWindow(w)) return false;
    if(full) return (SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN)!=0;
    if(width && (!SDL_SetWindowSize(w,width,height) || !SDL_SyncWindow(w))) return false;
    int x,y;
    return !(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN) &&
           (!width || (SDL_GetWindowSize(w,&x,&y) && x==width && y==height));
}
static void gx_restore(GraphicsEditor *e,SDL_Window *w) {
    if(!gx_display(w,e->initial_full,e->w,e->h)) gx_display(w,false,960,600);
    e->deadline=0;
    e->row=0;
    e->size=0;
    e->fullscreen=e->initial_full;
}
static void gx_change(GraphicsEditor *e,unsigned id,int dir) {
    unsigned char *v=e->draft.value;
    if(id==GX_DISPLAY) e->fullscreen=!e->fullscreen;
    else if(id==GX_SIZE) e->size=(e->size+4+dir)%4;
    else if(id==GX_PRESET){
        int q=gx_quality(&e->draft);
        q=q<0 ? (dir>0 ? 0 : 3) : (q+4+dir)%4;
        for(unsigned i=0;i<FX_COUNT;i++){
            int n=gx_catalog[i].quality[q];
            if(n>=0) v[i]=(unsigned char)n;
        }
    } else if(id==FX_MASTER){
        int current=!v[FX_MASTER] ? 0 : v[FX_OUTDOORS]==2 ? 2 : 1;
        int next=(current+3+dir)%3;
        v[FX_MASTER]=next!=0;
        if(next) v[FX_OUTDOORS]=(unsigned char)next;
    } else if(id<FX_COUNT){
        int count=1+(int)graphics_max(id);
        v[id]=(unsigned char)((v[id]+count+dir)%count);
    }
}
enum { GX_TOP=111,GX_STEP=38,GX_LEFT=61,GX_RIGHT=899 };
static void gx_page(GraphicsEditor *e,unsigned page) {
    e->page=page;
    e->row=0;
    e->error=NULL;
}
/* Returns true when the host should close the editor. */
static bool gx_event(GraphicsEditor *e,GraphicsSettings *settings,SDL_Renderer *renderer,SDL_Event ev) {
    SDL_Window *w=renderer ? SDL_GetRenderWindow(renderer) : NULL;
    int n=e->deadline ? 2 : (int)gx_pages[e->page].count,dir=1;
    SDL_Keycode key=ev.type==SDL_EVENT_KEY_DOWN ? ev.key.key : 0;
    if(e->deadline && SDL_GetTicks()>=e->deadline){gx_restore(e,w);return true;}
    if(key==SDLK_ESCAPE){
        if(e->deadline) gx_restore(e,w);
        else if(e->page){gx_page(e,0);e->row=5;return false;}
        return true;
    }
    if(!e->deadline && (key==SDLK_PAGEUP || key==SDLK_PAGEDOWN || key==SDLK_TAB)){
        int step=key==SDLK_PAGEUP || (ev.key.mod&SDL_KMOD_SHIFT) ? -1 : 1;
        gx_page(e,(e->page+GX_PAGES+step)%GX_PAGES);
        return false;
    }
    if(key==SDLK_UP || key==SDLK_DOWN || ev.type==SDL_EVENT_MOUSE_WHEEL){
        int d=key==SDLK_UP || (ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y>0) ? -1 : 1;
        e->row=(e->row+n+d)%n;
        e->error=NULL;
        return false;
    }
    if(key==SDLK_HOME || key==SDLK_END){e->row=key==SDLK_HOME ? 0 : n-1;return false;}
    if(key){
        if(ev.key.repeat) return false;
        if(key==SDLK_LEFT) dir=-1;
        else if(key!=SDLK_RIGHT && key!=SDLK_RETURN && key!=SDLK_KP_ENTER && key!=SDLK_SPACE) return false;
    } else {
        bool click=ev.type==SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button==SDL_BUTTON_LEFT;
        if((!click && ev.type!=SDL_EVENT_MOUSE_MOTION) || !renderer || !SDL_ConvertEventToRenderCoordinates(renderer,&ev)) return false;
        int x=(int)(click?ev.button.x:ev.motion.x)-(e->setup?100:0);
        int y=(int)(click?ev.button.y:ev.motion.y)-(e->setup?80:0);
        if(x<GX_LEFT || x>=GX_RIGHT || (click && ev.button.clicks>1)) return false;
        if(!e->deadline && click && y>=62 && y<99){gx_page(e,(x-GX_LEFT)*GX_PAGES/(GX_RIGHT-GX_LEFT));return false;}
        if(y<GX_TOP || y>=GX_TOP+n*GX_STEP) return false;
        e->row=(y-GX_TOP)/GX_STEP;
        e->error=NULL;
        if(!click) return false;
        if(x>=545 && x<625) dir=-1;
    }
    unsigned id=gx_id(e,e->row);
    if(gx_reason(e,id)) return false;
    if(id<=GX_SIZE){gx_change(e,id,dir);e->error=NULL;return false;}
    if(key==SDLK_LEFT || key==SDLK_RIGHT) return false;
    if(id==GX_ADVANCED) gx_page(e,1);
    if(id==GX_BACK){gx_page(e,0);e->row=5;}
    if(id==GX_RESET){e->draft=(GraphicsSettings){0};e->size=0;e->fullscreen=e->initial_full;}
    if(id==GX_CANCEL) return true;
    if(id==GX_REVERT){gx_restore(e,w);return true;}
    if(id==GX_APPLY && !e->setup && (e->fullscreen!=e->initial_full || (!e->fullscreen && e->size))){
        int width=gx_sizes[e->size];
        if(!gx_display(w,e->fullscreen,width,width*5/8)){
            gx_restore(e,w);
            e->error="Mode unavailable. Previous display restored.";
        } else {e->deadline=SDL_GetTicks()+12000;e->row=1;}
        return false;
    }
    if(id==GX_KEEP || id==GX_APPLY){*settings=e->draft;e->deadline=0;return true;}
    return false;
}
typedef void (*GxFill)(void*,int,int,int,int,uint32_t);
typedef void (*GxText)(void*,int,int,const char*,int,uint32_t);
static void gx_draw(const GraphicsEditor *e,void *canvas,GxFill fill_rect,GxText write_text) {
    const uint32_t gold=0xffe6c286, bronze=0xff926842, parchment=0xfff0e2c9;
    const uint32_t dim=0xffbcaaa0, stone=0xff1a171c, red=0xff602735;
    fill_rect(canvas,0,0,960,600,stone);
    fill_rect(canvas,25,15,910,570,bronze);
    fill_rect(canvas,27,17,906,566,0xff211c21);
    for(int k=0;k<4;k++){
        int x=k%2 ? 934 : 25,y=k<2 ? 16 : 584;
        for(int i=-6;i<=6;i++){
            int side=6-abs(i);
            fill_rect(canvas,x-side,y+i,side*2+1,1,gold);
        }
    }
    write_text(canvas,62,30,e->deadline?"Keep this display?":"Graphics",3,parchment);
    const char *tag=e->setup ? "STRAHD   /   SETUP" : "STRAHD   /   ENHANCED";
    write_text(canvas,896-12*(int)strlen(tag),34,tag,2,gold);
    if(!e->deadline){
        for(int j=0;j<GX_PAGES;j++){
            int x=GX_LEFT+j*(GX_RIGHT-GX_LEFT)/GX_PAGES;
            const char *name=gx_pages[j].title;
            int tab=(GX_RIGHT-GX_LEFT)/GX_PAGES;
            fill_rect(canvas,x,64,tab-2,33,e->page==(unsigned)j ? red : 0xff302529);
            if(e->page==(unsigned)j) fill_rect(canvas,x,96,tab-2,2,gold);
            write_text(canvas,x+tab/2-6*(int)strlen(name),74,name,2,e->page==(unsigned)j?parchment:dim);
        }
    } else {
        Uint64 now=SDL_GetTicks();
        char timeout[80];
        snprintf(timeout,sizeof timeout,"Reverting in %u seconds",(unsigned)(e->deadline>now ? (e->deadline-now+999)/1000:0));
        write_text(canvas,GX_LEFT,75,timeout,2,gold);
    }
    const GraphicsSettings *s=&e->draft;
    for(unsigned j=0;j<(e->deadline?2:gx_pages[e->page].count);j++){
        unsigned id=gx_id(e,j);
        const GraphicOption *o=&gx_catalog[id];
        bool active=j==e->row,locked=gx_reason(e,id)!=NULL;
        int y=GX_TOP+GX_STEP*j;
        fill_rect(canvas,61,y,838,GX_STEP-2,active ? red : j%2 ? 0xff2b2327 : 0xff261f23);
        if(active) {
            fill_rect(canvas,61,y,3,GX_STEP-2,gold);
            write_text(canvas,75,y+11,">",2,gold);
        }
        write_text(canvas,104,y+11,o->name,2,locked ? dim : active ? parchment : id==GX_APPLY ? gold : 0xffe2d5bf);
        if(id<=GX_SIZE){
            int k=id==FX_MASTER ? (!s->value[FX_MASTER]?0:s->value[FX_OUTDOORS]==2?2:1) :
                  id==GX_PRESET ? gx_quality(s) : id==GX_DISPLAY ? e->fullscreen :
                  id==GX_SIZE ? (int)e->size : s->value[id];
            const char *value=k<0 ? "CUSTOM" : o->values[k];
            if(locked && (id==GX_DISPLAY || id==GX_SIZE)) value="IN GAME";
            if(id==GX_SIZE && e->fullscreen && !e->setup) value="DESKTOP";
            if(!locked){
                write_text(canvas,577,y+11,"-",2,gold);
                write_text(canvas,859,y+11,"+",2,gold);
            } else write_text(canvas,472,y+11,"LOCKED",2,dim);
            write_text(canvas,724-6*(int)strlen(value),y+11,value,2,locked?dim:gold);
        }
    }
    unsigned id=gx_id(e,e->row);
    const char *reason=gx_reason(e,id);
    const char *help=e->setup && id==GX_APPLY ? "Stage changes for Save and Play. Cancel setup to discard." :
        id==FX_RENDERER && s->value[id]==2 ? "Experimental Metal also draws woodland sprites." : gx_catalog[id].help;
    fill_rect(canvas,61,467,838,1,bronze);
    write_text(canvas,63,485,help,2,parchment);
    write_text(canvas,63,510,e->error ? e->error : reason ? reason :
               e->page ? "Experimental scenery. No restart needed." :
               e->setup ? "Applies to Enhanced on the next launch." : "Changes are staged until you apply them.",2,gold);
    write_text(canvas,63,550,e->deadline ? "ENTER  CONFIRM     ESC  REVERT" :
               "TAB  PAGES     ARROWS  ADJUST     ENTER  SELECT     ESC  BACK",2,dim);
}
#endif

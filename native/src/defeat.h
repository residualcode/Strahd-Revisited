/* CODE.2 +cbc8. The game stops here. Only the hand, cursor and sound
   advance until R.EXE would restart the program with exit reason 12. */
#define DEATH_WIPE_NS UINT64_C(600000000)
typedef struct {
    uint8_t *panel[6];
    uint32_t *hud, *pixels;
    int pitch, height;
    Viewport view;
    uint16_t at[400][80];
    unsigned passes, pass, frame;
    bool classic, sounded, waiting, released;
    SDL_MouseButtonFlags buttons;
} Defeat;

static unsigned wipe_delay(uint32_t *state,unsigned range) {
    *state=*state*0x41c64e6du+12345u;
    return (((*state>>16)&32767)*range)>>15;
}

/* +cadc works on both 320x400 pages, including the identical borders.
   Schedule the original four-pixel copies once. Its busy loop had no
   timer, so map the passes to the elapsed time in the DOS capture. */
static void defeat_wipe(Defeat *d,uint32_t seed) {
    unsigned delay[400],col[400]={0},left=400;
    for (int i=0;i<400;i++) delay[i]=10+wipe_delay(&seed,15);
    while (left) {
        ++d->passes;
        for (int i=0;i<400;i++) {
            if (col[i]==80) continue;
            if (delay[i]) { --delay[i]; continue; }
            d->at[i][col[i]++]=d->passes;
            delay[i]=wipe_delay(&seed,5);
            if (col[i]==80) --left;
        }
    }
}

static void defeat_free(Defeat *d) {
    if (!d) return;
    for (int j=0;j<6;j++) free(d->panel[j]);
    free(d->hud);
    free(d);
}

static Defeat *defeat_begin(App *a) {
    Defeat *d=calloc(1,sizeof *d);
    if (!d) return NULL;
    d->classic=a->profile==PROFILE_CLASSIC;
    d->pixels=d->classic ? a->classic_frame : a->frame;
    d->pitch=d->classic ? CLASSIC_W : SCREEN_W;
    d->height=d->classic ? CLASSIC_H : SCREEN_H;
    d->hud=malloc(d->pitch*d->height*sizeof *d->hud);
    if (!d->pixels || !d->hud) goto fail;
    for (unsigned j=0;j<6;j++) {
        unsigned w,h;
        for (unsigned i=0;i<a->game.image_count;i++) {
            const GdImageRef *r=a->game.images+i;
            if (r->archive || r->index!=a->game.interface_base+93+j) continue;
            if (!gd_decode_image(&a->game,i,&d->panel[j],&w,&h) || w!=256 || h!=256) goto fail;
            break;
        }
        if (!d->panel[j]) goto fail;
    }
    defeat_wipe(d,a->campaign.random);
    a->view=EXPLORE;
    a->inventory_open=a->spellbook_open=false;
    a->slots.mode=SLOTS_CLOSED;
    a->dialogue.stage=DIALOGUE_CLOSED;
    a->classic_pointer.visible=false;
    a->classic_pointer.active=d->classic;
    d->view=d->classic ? classic_viewport() : world_viewport(a);
    if (d->classic) render_classic(a);
    else render_enhanced(a);
    memcpy(d->hud,d->pixels,d->pitch*d->height*sizeof *d->hud);
    unsigned selected;
    audio_commit(&a->audio,&a->game,&selected);
    audio_select_music(&a->audio,&a->game,17);
    d->buttons=SDL_GetMouseState(NULL,NULL)&(SDL_BUTTON_LMASK|SDL_BUTTON_RMASK);
    return d;
fail:
    defeat_free(d);
    return NULL;
}

static bool defeat_advance(App *a,Defeat *d,Uint64 elapsed) {
    unsigned frame=0,pass=0;
    while (frame<6 && elapsed>=cinematic_ns(18*(frame+1))) ++frame;
    if (frame==6) {
        if (!d->sounded) {
            const uint8_t *voc;
            size_t length;
            if (gd_entry(&a->game.resources[6],a->game.cinematic_sound_base+1,&voc,&length))
                audio_play_clip(&a->audio,voc,length);
            d->sounded=true;
        }
        Uint64 wipe=elapsed-cinematic_ns(108);
        if (wipe>=DEATH_WIPE_NS) frame=7;
        else pass=(unsigned)(wipe*d->passes/DEATH_WIPE_NS);
    }
    if (!d->waiting && elapsed>=cinematic_ns(126)+DEATH_WIPE_NS) {
        d->waiting=true;
        d->released=!d->buttons;
    }
    bool changed=d->frame!=frame || d->pass!=pass;
    d->frame=frame;
    d->pass=pass;
    return changed;
}

static void defeat_draw(const App *a,const Defeat *d) {
    static const unsigned order[]={0,1,0,1,0,2,3,5};
    Viewport v=d->view;
    const uint32_t *pal=a->game.palettes[a->palette];
    memcpy(d->pixels,d->hud,d->pitch*d->height*sizeof *d->hud);
    for (int y=0;y<v.h;y++) {
        int row=y*256/v.h;
        uint32_t *out=d->pixels+(y+v.y)*d->pitch+v.x;
        for (int x=0;x<v.w;x++) {
            int col=x*256/v.w;
            unsigned image=order[d->frame];
            if (d->frame==6 && d->at[4+row][(32+col)/4]<=d->pass) image=4;
            unsigned k=d->panel[image][row*256+col];
            if (k!=254) out[x]=pal[k];
        }
    }
}

static bool defeat_click(Defeat *d,const SDL_Event *event) {
    if (event->type!=SDL_EVENT_MOUSE_BUTTON_DOWN && event->type!=SDL_EVENT_MOUSE_BUTTON_UP) return false;
    unsigned b=event->button.button;
    if (b!=SDL_BUTTON_LEFT && b!=SDL_BUTTON_RIGHT) return false;
    if (event->type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
        d->buttons|=SDL_BUTTON_MASK(b);
        return d->waiting && d->released;
    }
    d->buttons&=~SDL_BUTTON_MASK(b);
    if (d->waiting && !d->buttons) d->released=true;
    return false;
}

static bool defeat_cursor(App *a,const Defeat *d,SDL_Renderer *renderer) {
    if (d->frame==6) return true;
    float x,y,u,v;
    SDL_GetMouseState(&x,&y);
    if (!SDL_RenderCoordinatesFromWindow(renderer,x,y,&u,&v)) return false;
    if (!d->classic) {
        a->pointer_x=u; a->pointer_y=v; a->pointer_outside=false;
        return draw_carried_sprite(a);
    }
    int px=(int)u,py=(int)(v*CLASSIC_H/CLASSIC_DISPLAY_H);
    if (px<0 || px>=CLASSIC_W || py<0 || py>=CLASSIC_H) return false;
    unsigned item=a->classic_pointer.item;
    int held=a->classic_items.active ? a->classic_items.item :
        item ? classic_item_type(a,item-1) : (int)a->campaign.cursor_item-1;
    if (held>=0 && hud_classic_item(&a->inventory_art,&a->game,d->pixels,a->palette,held,px,py)) return true;
    classic_cursor_draw(&a->classic_cursor,&a->game,d->pixels,a->palette,px,py,0);
    return a->classic_cursor.pixels!=NULL;
}

static bool defeat_play(App *a,SDL_Window *window,SDL_Renderer *renderer,SDL_Texture *texture,bool smoke) {
    classic_stop_travel(a);
    classic_leave_relative(a,window);
    capture(a,window,false);
    Defeat *d=defeat_begin(a);
    if (!d) return false;
    Uint64 start=SDL_GetTicksNS();
    bool draw=true,done=false,ok=true;
    while (!done && ok) {
        draw|=defeat_advance(a,d,SDL_GetTicksNS()-start);
        if (draw) {
            defeat_draw(a,d);
            bool hide=defeat_cursor(a,d,renderer);
            if (hide==SDL_CursorVisible()) { if (hide) SDL_HideCursor(); else SDL_ShowCursor(); }
            ok=SDL_UpdateTexture(texture,NULL,d->pixels,d->pitch*4) && SDL_RenderClear(renderer)
                && SDL_RenderTexture(renderer,texture,NULL,NULL) && SDL_RenderPresent(renderer);
            draw=false;
        }
        if (!audio_pump(&a->audio,&a->game)) audio_close(&a->audio);
        if (smoke && d->waiting) break;
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event,8)) do {
            if (event.type==SDL_EVENT_QUIT || event.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                a->running=false;
                done=true;
            }
            if (event.type==SDL_EVENT_WINDOW_FOCUS_GAINED) {
                d->buttons=SDL_GetMouseState(NULL,NULL)&(SDL_BUTTON_LMASK|SDL_BUTTON_RMASK);
                d->released=d->waiting && !d->buttons;
            }
            if (event.type==SDL_EVENT_MOUSE_MOTION || event.type==SDL_EVENT_WINDOW_EXPOSED ||
                event.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) draw=true;
            if (defeat_click(d,&event)) done=true;
        } while (SDL_PollEvent(&event));
    }
    defeat_free(d);
    SDL_ShowCursor();
    return ok;
}

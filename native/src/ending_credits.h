/* Included by intro.c. All art, glyphs, lines and heading markers are
   decoded from the installed game. The two background halves share palette 13. */
enum { CREDIT_LINES = 192, CREDIT_ROWS = 17, CREDIT_TOP = 82, CREDIT_HEIGHT = 236,
       CREDIT_LINE = 16, CREDIT_FIRST = 0xaf0, CREDIT_PERIOD = CREDIT_LINES*CREDIT_LINE };

typedef struct {
    char text[CREDIT_LINES][80];
    unsigned width[CREDIT_LINES];
} Credits;

static bool credit_assets(Intro *intro, Credits *roll) {
    GameData *game = intro->game;
    if (!game->sprite_bases_available || game->palette_count <= 13
        || !gd_decode_font(game,5,&intro->glyphs,intro->widths,&intro->glyph_width,
                           &intro->glyph_height,&intro->transparent)) return false;
    for (unsigned half = 0; half < 2; ++half) {
        unsigned resource = game->interface_base+101+half, image = 0;
        while (image < game->image_count && (game->images[image].archive != 0
            || game->images[image].index != resource)) ++image;
        uint8_t *pixels;
        unsigned width, height;
        if (image == game->image_count || !gd_decode_image(game,image,&pixels,&width,&height)) return false;
        if (width != CINE_W || height != CINE_H/2) { free(pixels); return false; }
        memcpy(intro->still+half*CINE_PIXELS/2,pixels,CINE_PIXELS/2);
        free(pixels);
    }
    for (unsigned i = 0; i < CREDIT_LINES; ++i) {
        if (!gd_text(game,0x371+i,roll->text[i],sizeof(roll->text[i]))) return false;
        unsigned width = 0;
        for (const unsigned char *p = (const unsigned char *)roll->text[i]; *p; ++p) {
            if (*p >= 128) return false;
            width += intro->widths[*p];
        }
        if (width > CINE_W) return false;
        roll->width[i] = width;
    }
    return true;
}

/* C+ead8, C+eb3c. The first 16 lines are blank before the rolling buffer
   fills. One DOS update draws a frame, then advances the scroll twice. */
static void credit_frame(Intro *intro, const Credits *roll, unsigned offset) {
    const uint32_t *palette = intro->game->palettes[13];
    for (unsigned i = 0; i < CINE_PIXELS; ++i) intro->rgba[i] = palette[intro->still[i]];
    for (unsigned row = 0; row < CREDIT_ROWS; ++row) {
        unsigned base = offset/CREDIT_LINE+row;
        if (base < CREDIT_ROWS-1) continue;
        unsigned line = (CREDIT_FIRST/CREDIT_LINE+base)%CREDIT_LINES;
        unsigned x = CINE_W/2-roll->width[line]/2;
        unsigned y = CREDIT_TOP+row*CREDIT_LINE-offset%CREDIT_LINE;
        const unsigned char *text = (const unsigned char *)roll->text[line];
        for (unsigned i = 0; text[i]; ++i) {
            unsigned w = intro->glyph_width, h = intro->glyph_height;
            const uint8_t *glyph = intro->glyphs+(size_t)text[i]*w*h;
            for (unsigned dy = 0; dy < h && y+dy < CREDIT_TOP+CREDIT_HEIGHT; ++dy) {
                if (y+dy < CREDIT_TOP) continue;
                for (unsigned dx = 0; dx < w && x+dx < CINE_W; ++dx)
                    if (glyph[dy*w+dx] != intro->transparent)
                        intro->rgba[(y+dy)*CINE_W+x+dx] = palette[glyph[dy*w+dx]];
            }
            x += intro->widths[text[i]];
        }
        if (intro->game->original.credit_underline[line] && y+12 >= CREDIT_TOP && y+12 < CREDIT_TOP+CREDIT_HEIGHT) {
            unsigned half = roll->width[line]/2;
            for (unsigned col = CINE_W/2-half; col <= CINE_W/2+half && col < CINE_W; ++col)
                intro->rgba[(y+12)*CINE_W+col] = palette[27];
        }
    }
}

IntroExit intro_play_credits(GameData *game, Audio *audio, SDL_Window *window,
                             SDL_Renderer *renderer, bool offscreen) {
    IntroExit result = INTRO_ERROR;
    Intro *intro = intro_create(game,audio);
    SDL_Texture *texture = NULL;
    Credits lines;
    if (!intro || !credit_assets(intro,&lines)) {
        snprintf(game->error,sizeof(game->error),"Ending credits require the original T, RES0 and palette data");
        goto done;
    }
    texture = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,CINE_W,CINE_H);
    if (!texture || !SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST)
        || !SDL_SetRenderLogicalPresentation(renderer,320,240,SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)) goto done;
    if (game->sound_bases_available) audio_event(audio,"credits",game->cinematic_sound_base+17,255,0,1);
    uint64_t start = SDL_GetTicksNS();
    unsigned frames = 0;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                result = INTRO_QUIT;
                goto done;
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)) {
                result = INTRO_SKIP;
                goto done;
            }
        }
        if (!offscreen && SDL_GetTicksNS()-start < cinematic_ns(frames)) {
            /* A credit frame lasts ~55 ms. The mixer queues at most ~46 ms. */
            if (!audio_pump(audio,game)) audio_close(audio);
            SDL_Delay(4);
            continue;
        }
        credit_frame(intro,&lines,2*frames);
        if (!SDL_UpdateTexture(texture,NULL,intro->rgba,CINE_W*(int)sizeof(uint32_t))
            || !SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer,texture,NULL,NULL)
            || !SDL_RenderPresent(renderer)) goto done;
        if (!audio_pump(audio,game)) audio_close(audio);
        ++frames;
        if (offscreen && frames == CREDIT_PERIOD/2) { result = INTRO_COMPLETE; break; }
        if (frames == CREDIT_PERIOD) { frames = CREDIT_PERIOD/2; start += cinematic_ns(frames); }
    }
done:
    (void)window;
    if (texture) SDL_DestroyTexture(texture);
    intro_destroy(intro);
    return result;
}

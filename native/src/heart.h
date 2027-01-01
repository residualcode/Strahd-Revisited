/* The original cinematic player, with a private runtime compositor. */
#include "heart_art.h"

/* The regular movie player stops the synth and processes ANM sound cues.
   Keep the entire mix, including the queued PCM, paused and intact here. */
static IntroExit heart_play(GameData *game,Audio *audio,SDL_Renderer *renderer,bool offscreen) {
    HeartFilm *film=calloc(1,sizeof *film);
    SDL_Texture *texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,400);
    bool resume=audio->stream && !SDL_AudioStreamDevicePaused(audio->stream);
    IntroExit result=INTRO_ERROR;
    if (resume && !SDL_PauseAudioStreamDevice(audio->stream)) goto done;
    if (!film || !texture || !heart_decode(film,game) ||
        !SDL_SetRenderLogicalPresentation(renderer,320,240,SDL_LOGICAL_PRESENTATION_LETTERBOX) ||
        !SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST)) goto done;
    uint64_t start=SDL_GetTicksNS();
    for (int i=0;i<HEART_FRAMES;i++) {
        if (!SDL_UpdateTexture(texture,NULL,heart_draw(film,i),320*4) || !SDL_RenderClear(renderer) ||
            !SDL_RenderTexture(renderer,texture,NULL,NULL) || !SDL_RenderPresent(renderer)) goto done;
        do {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type==SDL_EVENT_QUIT || e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    result=INTRO_QUIT; goto done;
                }
                if ((e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.key==SDLK_ESCAPE) ||
                    e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) { result=INTRO_SKIP; goto done; }
            }
            if (!offscreen) SDL_Delay(4);
        } while (!offscreen && SDL_GetTicksNS()-start<cinematic_ns((i+1)*HEART_STEP));
    }
    result=INTRO_COMPLETE;
done:
    if (resume) SDL_ResumeAudioStreamDevice(audio->stream);
    SDL_DestroyTexture(texture);
    free(film);
    return result;
}

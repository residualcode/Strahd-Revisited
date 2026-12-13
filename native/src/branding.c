#include "branding.h"
#include "branding_pixels.h"

/* SDL gets a writable copy. The compiled RGB data stays read-only. */
static SDL_Surface *surface(int side, const void *data) {
    const Uint8 *pixels = data;
    SDL_Surface *s = SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGB24);
    if (s) {
        for (int y = 0; y < side; ++y)
            SDL_memcpy((Uint8 *)s->pixels + y*s->pitch, pixels + y*side*3, side*3);
    }
    return s;
}

void branding_window_icon(SDL_Window *window) {
    if (!window) return;
    /* Cocoa owns the application-wide Dock icon. Keep its full ICNS set. */
    const char *driver = SDL_GetCurrentVideoDriver();
    if (driver && SDL_strcmp(driver, "cocoa") == 0) return;
    SDL_Surface *icon = surface(32, &artwork_32);
    if (!icon) return;
    SDL_Surface *large = surface(64, &artwork_64);
    if (large) {
        SDL_AddSurfaceAlternateImage(icon, large);
        SDL_DestroySurface(large);
    }
    SDL_SetWindowIcon(window, icon);
    SDL_DestroySurface(icon);
}

SDL_Texture *branding_illustration(SDL_Renderer *renderer) {
    SDL_Surface *image = surface(320, &artwork_320);
    if (!image) return NULL;
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, image);
    SDL_DestroySurface(image);
    if (texture) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return texture;
}

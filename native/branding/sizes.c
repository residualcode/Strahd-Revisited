/* Offline icon build only. SDL 3.4 reads the master, the engine still supports 3.2. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

/* Integrate each source pixel's coverage when shrinking. Integer weights
   keep tiny silhouettes consistent. Enlarge with nearest neighbours. */
static SDL_Surface *resize(SDL_Surface *src, int size) {
    int width = src->w;
    if (size >= width) return SDL_ScaleSurface(src, size, size, SDL_SCALEMODE_NEAREST);
    SDL_Surface *out = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32);
    if (!out) return NULL;
    for (int y = 0; y < size; ++y) {
        Uint8 *row = (Uint8 *)out->pixels + y*out->pitch;
        for (int x = 0; x < size; ++x) {
            unsigned sum[3] = {0};
            int left = x*width, top = y*width;
            for (int j = top/size; j*size < top+width; ++j) {
                int dy = SDL_min(top+width, (j+1)*size) - SDL_max(top, j*size);
                const Uint8 *line = (Uint8 *)src->pixels + j*src->pitch;
                for (int i = left/size; i*size < left+width; ++i) {
                    int dx = SDL_min(left+width, (i+1)*size) - SDL_max(left, i*size);
                    for (int c = 0; c < 3; ++c) sum[c] += line[i*4+c]*dx*dy;
                }
            }
            for (int c = 0; c < 3; ++c) row[4*x+c] = (sum[c]+width*width/2)/(width*width);
            row[4*x+3] = 255;
        }
    }
    return out;
}

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    SDL_Surface *image = SDL_LoadPNG(argv[1]);
    if (!image || image->w != 640 || image->h != 640) return 1;
    SDL_Surface *source = SDL_ConvertSurface(image, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(image);
    if (!source) return 1;
    FILE *header = fopen("branding_pixels.h", "wb");
    if (!header) return 1;
    fprintf(header, "/* Generated from MistEngine.png by native/branding/generate.py. */\n");
    int sizes[] = {16,20,24,32,40,48,64,96,128,256,320,512,1024};
    for (size_t i = 0; i < SDL_arraysize(sizes); ++i) {
        int n = sizes[i];
        SDL_Surface *s = resize(source,n);
        char name[32];
        snprintf(name,sizeof(name),"%d.png",n);
        if (!s || !SDL_SavePNG(s,name)) return 1;
        /* Classic 1x Finder sizes use three planar PackBits streams.
           Encode literal rows so ImageIO can read all three channels. */
        if (n == 16 || n == 32) {
            snprintf(name,sizeof(name),"%d.rgb",n);
            FILE *planes = fopen(name,"wb");
            if (!planes) return 1;
            for (int c = 0; c < 3; ++c) {
                for (int y = 0; y < n; ++y) {
                    const Uint8 *row = (Uint8 *)s->pixels + y*s->pitch;
                    fputc(n-1,planes);
                    for (int x = 0; x < n; ++x) fputc(row[4*x+c],planes);
                }
            }
            if (ferror(planes) || fclose(planes)) return 1;
        }
        if (n == 32 || n == 64 || n == 320) {
            fprintf(header, "static const unsigned char artwork_%d[%d][%d*3] = {\n",n,n,n);
            for (int y = 0; y < n; ++y) {
                const Uint8 *row = (Uint8 *)s->pixels + y*s->pitch;
                fprintf(header,"    {");
                for (int x = 0; x < n; ++x)
                    fprintf(header,"%u,%u,%u,",row[x*4],row[x*4+1],row[x*4+2]);
                fprintf(header,"},\n");
            }
            fprintf(header,"};\n");
        }
        SDL_DestroySurface(s);
    }
    SDL_DestroySurface(source);
    return fclose(header) != 0;
}

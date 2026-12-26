#ifndef STRAHD_CLASSIC_OPTIONS_H
#define STRAHD_CLASSIC_OPTIONS_H

/* Unsigned byte offsets in the DOS 14-byte record. Byte 8 is a cache, not
   the slider. Keep the compatibility file separate from setup and saves. */
enum { DOS_CLICK, DOS_FLOOR, DOS_CEILING, DOS_SKY, DOS_DITHER, DOS_RANGE,
       DOS_SOUND, DOS_MUSIC, DOS_CUTOFF, DOS_INTENSITY, DOS_STEP, DOS_SIZE=14 };
typedef struct {
    uint8_t bytes[DOS_SIZE];
    bool ready, platform, dragging, keyboard, changed, failed;
    unsigned row;
    uint64_t click_at;
    float click_x, click_y;
    bool audio_override, old_music, old_sound;
    Wall cloth, buttons, burst, font[2];
    uint8_t spacing[2][128], key[2];
    uint32_t (*stock)[256];
    unsigned applied, moon, next_moon;
    bool night;
} ClassicOptions;

static const uint8_t dos_factory[DOS_SIZE]={9,1,1,1,1,128,1,1,0,0,0};
static unsigned dos_max(unsigned k) {
    return k==DOS_CLICK ? 9 : k==DOS_RANGE ? 128 : k==DOS_INTENSITY ? 14 : 1;
}
static bool dos_valid(const uint8_t *b, size_t size) {
    if (!b || size!=DOS_SIZE) return false;
    for (unsigned i=0;i<=DOS_STEP;++i)
        if (i!=DOS_CUTOFF && b[i]>dos_max(i)) return false;
    return true;
}
static unsigned dos_cutoff(unsigned word, unsigned range) {
    if (word>128) word=128;
    return 128-((128-word)*range+64)/128;
}
static bool dos_path(const char *root, char *path, size_t size, const char *suffix) {
    if (!root || !*root) return false;
    int n=snprintf(path,size,"%s/Strahd-Classic.opt%s",root,suffix);
    return n>0 && (size_t)n<size;
}
static void dos_read(ClassicOptions *o, const char *dir) {
    char path[4096];
    memcpy(o->bytes,dos_factory,DOS_SIZE);
    o->ready=true;
    if (!dos_path(dir,path,sizeof path,"")) return;
    SDL_IOStream *file=SDL_IOFromFile(path,"rb");
    if (!file) return;
    uint8_t b[DOS_SIZE+1];
    size_t n=SDL_ReadIO(file,b,sizeof b);
    bool ok=SDL_GetIOSize(file)==DOS_SIZE && dos_valid(b,n);
    if (SDL_CloseIO(file) && ok) {
        memcpy(o->bytes,b,DOS_SIZE);
        o->audio_override=true;
    }
}
static bool dos_store(ClassicOptions *o, const char *dir) {
    char path[4096],temp[4096];
    if (!dos_valid(o->bytes,DOS_SIZE) || !dos_path(dir,path,sizeof path,"") ||
        !dos_path(dir,temp,sizeof temp,".new") || !SDL_CreateDirectory(dir)) return false;
    if (!SDL_SaveFile(temp,o->bytes,DOS_SIZE) || !SDL_RenamePath(temp,path)) {
        SDL_RemovePath(temp);
        return false;
    }
    o->changed=false;
    return true;
}
#endif

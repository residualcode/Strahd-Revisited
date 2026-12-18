#include "men_data.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *pixels;
    unsigned w,h;
    int image;
    GdSprite sprite;
} Asset;

struct MenData {
    GameData game;
    GdArchive init, quick, code[2];
    Asset *cache[11];
};

GameData *men_game(MenData *d) { return &d->game; }

static bool read_extra(MenData *d, const char *path, GdArchive *a) {
    char filename[4200];
    snprintf(filename,sizeof filename,"%s/%s",d->game.directory,path);
    FILE *f=gd_open_file(filename);
    if (!f) return false;
    long n=fseek(f,0,SEEK_END)==0 ? ftell(f) : -1;
    rewind(f);
    if (n>0 && n<1024*1024) {
        a->size=n;
        a->bytes=malloc(n);
    }
    bool ok=a->bytes && fread(a->bytes,1,n,f)==(size_t)n;
    fclose(f);
    if (!ok) { free(a->bytes); *a=(GdArchive){0}; }
    return ok;
}

MenData *men_open(const char *directory) {
    static const unsigned counts[]={175,936,249,3167,1061,104,387,3,27,469,274};
    MenData *d=calloc(1,sizeof *d);
    if (!d) return NULL;
    GameData *g=&d->game;
    if (!gd_open_resources(g,GD_MENZOBERRANZAN,directory,"game.gog",11,41,88) ||
        g->palette_count!=41 || g->levels.count!=56 || g->npc_definitions.count!=98 ||
        g->object_definitions.count!=523 || !read_extra(d,"INIT",&d->init) ||
        d->init.size!=2830) goto fail;
    for (int i=0;i<11;i++) {
        if (g->resources[i].count!=counts[i]) goto fail;
        d->cache[i]=calloc(counts[i],sizeof(Asset));
        if (!d->cache[i]) goto fail;
    }
    for (unsigned i=0;i<g->image_count;i++) {
        GdImageRef ref=g->images[i];
        d->cache[ref.archive][ref.index].image=i+1;
    }
    read_extra(d,"CODE.1",&d->code[0]);
    read_extra(d,"CODE.2",&d->code[1]);
    read_extra(d,"SAVE01/SAVE.DAT",&d->quick);
    return d;
fail:
    fprintf(stderr,"Menzoberranzan data check failed. %s\n",g->error);
    men_close(d);
    return NULL;
}

void men_close(MenData *d) {
    if (!d) return;
    for (int i=0;i<11;i++) if (d->cache[i]) {
        for (unsigned j=0;j<d->game.resources[i].count;j++) {
            free(d->cache[i][j].pixels);
            free(d->cache[i][j].sprite.texels);
        }
        free(d->cache[i]);
    }
    gd_close(&d->game);
    free(d->code[0].bytes);
    free(d->code[1].bytes);
    free(d->quick.bytes);
    free(d->init.bytes);
    free(d);
}

bool men_file(MenData *d,const char *name,const uint8_t **bytes,size_t *len) {
    GdArchive *a=!strcmp(name,"INIT") ? &d->init :
        !strcmp(name,"LEVELS.DAT") ? &d->game.levels :
        !strcmp(name,"NPCS.DAT") ? &d->game.npc_definitions :
        !strcmp(name,"OBJECTS.DAT") ? &d->game.object_definitions :
        !strcmp(name,"CODE.1") ? &d->code[0] :
        !strcmp(name,"CODE.2") ? &d->code[1] :
        !strcmp(name,"SAVE01/SAVE.DAT") ? &d->quick : NULL;
    if (!a || !a->bytes) return false;
    *bytes=a->bytes;
    *len=a->size;
    return true;
}

bool men_record(MenData *d,int archive,int slot,const uint8_t **bytes,size_t *len) {
    return (unsigned)archive<11 && gd_entry(&d->game.resources[archive],slot,bytes,len);
}

const uint8_t *men_image(MenData *d,int archive,int slot,int *w,int *h) {
    if ((unsigned)archive>=11 || (unsigned)slot>=d->game.resources[archive].count) return NULL;
    Asset *a=d->cache[archive]+slot;
    if (!a->image || (!a->pixels &&
        !gd_decode_image(&d->game,a->image-1,&a->pixels,&a->w,&a->h))) return NULL;
    if (w) *w=a->w;
    if (h) *h=a->h;
    return a->pixels;
}

void men_blit(MenData *d,uint32_t *frame,int archive,int slot,int pal,int x,int y,int key) {
    int w,h;
    const uint8_t *p=men_image(d,archive,slot,&w,&h);
    if (!p || (unsigned)pal>=d->game.palette_count || x<=-w || y<=-h) return;
    for (int j=y<0?-y:0;j<h && y+j<400;j++)
        for (int i=x<0?-x:0;i<w && x+i<320;i++) {
            int v=p[j*w+i];
            if (v!=key) frame[(y+j)*320+x+i]=d->game.palettes[pal][v];
        }
}

static uint8_t *packed(MenData *d,int archive,int slot,int type,size_t *len) {
    const uint8_t *b;
    size_t n;
    if (!men_record(d,archive,slot,&b,&n) || n<=10 || memcmp(b,"EH",2) ||
        b[2]!=type || b[3]!=5 || b[4] || b[5]!=3) return NULL;
    *len=b[6]+256u*b[7]+65536u*b[8]+16777216u*b[9];
    if (!*len || *len>65536) return NULL;
    if (type==5 && *len==4098) *len=4096;
    uint8_t *p=malloc(*len);
    if (!p || !gd_unpack(&d->game,b+10,n-10,p,*len)) { free(p); return NULL; }
    return p;
}

const GdSprite *men_sprite(MenData *d,int archive,int slot) {
    if ((archive!=3 && archive!=4) || (unsigned)slot>=d->game.resources[archive].count) return NULL;
    GdSprite *s=&d->cache[archive][slot].sprite;
    if (!s->loaded) {
        size_t n;
        uint8_t *p=packed(d,archive,slot,6,&n);
        if (p) gd_sprite_columns(p,n,s,MEN_ROWS);
        free(p);
        s->loaded=true;
    }
    return s->texels ? s : NULL;
}

const uint8_t *men_texture(MenData *d,int slot,int height) {
    if ((unsigned)slot>=d->game.resources[4].count) return NULL;
    Asset *a=d->cache[4]+slot;
    if (!a->pixels) {
        size_t n;
        uint8_t *p=packed(d,4,slot,5,&n);
        if (!p) return NULL;
        if (n==12290 && p[0]==192 && !p[1]) a->h=192;
        else if (n==4096) a->h=64;
        else { free(p); return NULL; }
        a->pixels=p;
    }
    return (unsigned)height==a->h ? a->pixels+(height==192?2:0) : NULL;
}

/* Private to the Strahd application translation unit. All graphics are
   decoded on demand from the active game. Never modify a source archive. */
static bool dos_art(App *a, Wall *art, unsigned offset, unsigned w, unsigned h) {
    if (art->pixels) return true;
    if (art->width) return false;
    art->width=1;
    for (unsigned i=0;i<a->game.image_count;++i) {
        GdImageRef ref=a->game.images[i];
        if (!ref.archive && ref.index==a->game.interface_base+offset &&
            ref.width==w && ref.height*ref.count==h)
            return gd_decode_image(&a->game,i,&art->pixels,&art->width,&art->height);
    }
    return false;
}

static unsigned dos_text(App *a, unsigned id, uint32_t *dst, int stride, int x, int y,
                         int align, const char *str, const uint32_t *pal) {
    ClassicOptions *o=&a->dos;
    Wall *f=&o->font[id];
    if (!f->pixels && !gd_decode_font(&a->game,id,&f->pixels,o->spacing[id],
                                      &f->width,&f->height,&o->key[id])) return 0;
    unsigned width=0;
    const unsigned char *p;
    for (p=(const unsigned char *)str; *p; ++p) if (*p<128) width+=o->spacing[id][*p];
    if (align) x-=(int)width/align;
    for (p=(const unsigned char *)str; *p && x<stride; ++p) {
        if (*p>=128) continue;
        const uint8_t *glyph=f->pixels+*p*f->width*f->height;
        for (int j=0;j<(int)f->height && y+j<(stride==48 ? 80 : 400);++j)
            for (int i=0;i<(int)f->width;++i) {
                unsigned k=glyph[j*f->width+i];
                if (k!=o->key[id] && (unsigned)(x+i)<(unsigned)stride && y+j>=0)
                    dst[(y+j)*stride+x+i]=pal[k];
            }
        x+=o->spacing[id][*p];
    }
    return width;
}

static bool dos_menu(const App *a) {
    return a->pause.options && !a->dos.platform && a->profile==PROFILE_CLASSIC
        && a->game.game_id==GD_STRAHD && a->classic_frame;
}
static unsigned dos_key(unsigned row) { return row+(row>=8); }

static void dos_draw(App *a) {
    static const char *const labels[]={"DOUBLE CLICK SPEED","FLOORS","CEILING","SKY",
        "SPRITE DITHERING","DISTANCING","SOUND","MUSIC","PALETTE INTENSITY","STEP MOVEMENT"};
    ClassicOptions *o=&a->dos;
    uint32_t *buf=a->classic_frame;
    const uint32_t *pal=a->game.palettes[a->palette];
    /* CODE.2 +6008, RES0 base +53. A private grain sequence leaves the
       gameplay RNG untouched. Frames 4 through 15 finish the border. */
    bool cloth=dos_art(a,&o->cloth,53,8,320);
    unsigned seed=0;
    for (int y=0;y<400;y+=16) for (int x=0;x<320;x+=8) {
        seed=seed*0x41c64e6du+12345;
        int tile=(seed>>29)&3, variant=tile&1;
        if (!x) tile=!y ? 8 : y==384 ? 4 : 12+variant;
        else if (x==312) tile=!y ? 11 : y==384 ? 7 : 14+variant;
        else if (!y) tile=9+variant;
        else if (y==384) tile=5+variant;
        for (int j=0;j<16;++j) for (int i=0;i<8;++i)
            buf[(y+j)*320+x+i]=cloth ? pal[o->cloth.pixels[tile*128+j*8+i]] : 0xff751212;
    }
    bool buttons=dos_art(a,&o->buttons,64,48,100);
    for (unsigned r=0;r<10;++r) {
        unsigned k=dos_key(r),v=o->bytes[k],limit=dos_max(k);
        int y=15+r*30, x=120, tile=2+v;
        dos_text(a,1,buf,320,15,y+8,0,labels[r],pal);
        if (o->keyboard && o->row==r) dos_text(a,1,buf,320,7,y+8,0,">",pal);
        if (limit>1) {
            int length=r==0 ? 137 : r==5 ? 175 : 187;
            for (int b=0;b<length;++b) buf[y*320+120+b]=pal[61];
            for (int j=0;j<24;++j) buf[(y+j)*320+120]=buf[(y+j)*320+119+length]=pal[61];
            dos_text(a,1,buf,320,124,y+8,0,"MIN",pal);
            dos_text(a,1,buf,320,r==0 ? 252 : r==5 ? 290 : 301,y+8,1,"MAX",pal);
            tile=o->dragging && o->row==r;
            x+=v*(r==5 ? 1 : 10);
        }
        if (buttons) {
            for (int j=0;j<25;++j) for (int i=0;i<48;++i)
                buf[(y+j)*320+x+i]=pal[o->buttons.pixels[(tile*25+j)*48+i]];
        } else dos_text(a,1,buf,320,x,y+8,0,limit>1 ? "[]" : v ? "ON" : "OFF",pal);
    }
    if (o->failed) dos_text(a,1,buf,320,15,350,0,"CANNOT SAVE OPTIONS",pal);
}

static void dos_release(ClassicOptions *o) {
    free(o->stock);
    free(o->burst.pixels);
    free(o->buttons.pixels);
    free(o->cloth.pixels);
    for (unsigned i=0;i<2;++i) free(o->font[i].pixels);
}

/* C+32037. The counter belongs to the running presentation, and advances
   on entry into light level 10. Redrawing a night must never advance it. */
static void observe_moon(App *a) {
    ClassicOptions *o=&a->dos;
    bool night=a->game.original.daylight[a->campaign.hour%24]==10;
    if (night && !o->night) {
        o->moon=o->next_moon;
        o->next_moon=(o->moon+1)%8;
    }
    o->night=night;
}

/* C+32150 on the VGA lattice. Recover each channel exactly from the
   stock floor(255*c/63) representation. Never compound adjustments. */
static uint32_t dos_brighten(uint32_t color, unsigned intensity) {
    unsigned c[3],m=0;
    for (unsigned j=0;j<3;++j) {
        c[j]=(((color>>(8*j))&255)*63+127)/255;
        if (c[j]>m) m=c[j];
    }
    if (!m) return color;
    unsigned q=m+(intensity*(63-m)+31)/63;
    color &= 0xff000000u;
    for (unsigned j=0;j<3;++j)
        color|=(((c[j]*q+m/2)/m)*255/63)<<(8*j);
    return color;
}

static void dos_intensity(App *a, unsigned intensity) {
    ClassicOptions *o=&a->dos;
    if (o->applied==intensity) return;
    if (!o->stock) {
        o->stock=malloc(sizeof a->game.palettes);
        if (!o->stock) return;
        memcpy(o->stock,a->game.palettes,sizeof a->game.palettes);
    }
    for (unsigned p=0;p<a->game.palette_count;++p)
        for (unsigned k=0;k<256;++k)
            a->game.palettes[p][k]=intensity ? dos_brighten(o->stock[p][k],intensity) : o->stock[p][k];
    o->applied=intensity;
}

static void dos_apply(App *a, bool classic) {
    ClassicOptions *o=&a->dos;
    if (!o->ready) {
        memcpy(o->bytes,dos_factory,DOS_SIZE);
        o->ready=true;
    }
    dos_intensity(a,classic ? o->bytes[DOS_INTENSITY] : 0);
    if (classic && o->audio_override) {
        a->audio.music_muted=!o->bytes[DOS_MUSIC];
        audio_mute_effects(&a->audio,!o->bytes[DOS_SOUND]);
    }
}

static void dos_change(App *a, unsigned k, int v) {
    ClassicOptions *o=&a->dos;
    if (v<0) v=0;
    if ((unsigned)v>dos_max(k)) v=(int)dos_max(k);
    if (o->bytes[k]==v) return;
    o->bytes[k]=(uint8_t)v;
    o->changed=true;
    if (k==DOS_SOUND || k==DOS_MUSIC) o->audio_override=true;
    if (k==DOS_STEP) {
        a->classic_continuous=!v;
        a->classic_travel.discrete=v!=0;
    }
    dos_apply(a,true);
}

static void dos_event(App *a, SDL_Renderer *renderer, SDL_Event event) {
    ClassicOptions *o=&a->dos;
    bool key=event.type==SDL_EVENT_KEY_DOWN;
    SDL_Keycode code=key ? event.key.key : 0;
    bool down=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
    if (code==SDLK_ESCAPE || code==SDLK_F8 || (down && event.button.button==SDL_BUTTON_RIGHT)) {
        o->dragging=false;
        o->bytes[DOS_CUTOFF]=(uint8_t)dos_cutoff(a->map.sprite_cutoff,o->bytes[DOS_RANGE]);
        if (o->changed && !dos_store(o,a->settings_path) && !o->failed) {
            o->failed=true;
            return;
        }
        o->platform=code==SDLK_F8;
        a->pause.options=o->platform;
        a->pause.transition=true;
        return;
    }
    if (key) {
        o->keyboard=true;
        if (code==SDLK_UP || code==SDLK_DOWN) o->row=(o->row+(code==SDLK_UP ? 9 : 1))%10;
        unsigned k=dos_key(o->row);
        if (code==SDLK_LEFT || code==SDLK_RIGHT) dos_change(a,k,o->bytes[k]+(code==SDLK_LEFT ? -1 : 1));
        if ((code==SDLK_SPACE || code==SDLK_RETURN || code==SDLK_KP_ENTER) &&
            dos_max(k)==1 && !event.key.repeat) dos_change(a,k,!o->bytes[k]);
        if (code==SDLK_HOME || code==SDLK_END) dos_change(a,k,code==SDLK_HOME ? 0 : (int)dos_max(k));
        if (code==SDLK_F6 || code==SDLK_F7) {
            k=code==SDLK_F6 ? DOS_SOUND : DOS_MUSIC;
            dos_change(a,k,!o->bytes[k]);
        }
        return;
    }
    if (event.type==SDL_EVENT_MOUSE_BUTTON_UP || event.type==SDL_EVENT_WINDOW_FOCUS_LOST) o->dragging=false;
    if (!(down && event.button.button==SDL_BUTTON_LEFT) &&
        !(event.type==SDL_EVENT_MOUSE_MOTION && o->dragging)) return;
    if (renderer && !SDL_ConvertEventToRenderCoordinates(renderer,&event)) return;
    int x=(int)(down ? event.button.x : event.motion.x);
    int y=(int)((down ? event.button.y : event.motion.y)*400/240);
    if (down) {
        o->keyboard=false;
        if (y<15 || y>=315 || (y-15)%30>=25 || x<120) return;
        unsigned row=(y-15)/30,k=dos_key(row);
        if (x>=168+(int)(dos_max(k)>1 ? dos_max(k)*(row==5 ? 1 : 10) : 0)) return;
        o->row=row;
        if (dos_max(k)==1) { dos_change(a,k,!o->bytes[k]); return; }
        o->dragging=true;
    }
    dos_change(a,dos_key(o->row),(x-144)/(o->row==5 ? 1 : 10));
}

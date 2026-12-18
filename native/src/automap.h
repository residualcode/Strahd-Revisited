/* Included after the VGA text renderer. C+184b, D+5f62.
   Display and print share a per-area discovery mask. Do not reveal actors,
   hidden passages or scripted events from the original level records. */
static void chart_visit(App *a, int x, int y) {
    if (a->level>=CHART_AREAS || (unsigned)x>=a->map.width || (unsigned)y>=a->map.height
        || x>=CHART_SIDE || y>=CHART_SIDE) return;
    uint8_t **bits=&a->history.area[a->level];
    if (!*bits) *bits=calloc(CHART_BYTES,1);
    unsigned bit=y*CHART_SIDE+x;
    if (*bits) (*bits)[bit/8]|=1u<<(bit%8);
}

static bool chart_seen(const App *a, unsigned x, unsigned y) {
    if (a->level>=CHART_AREAS || x>=a->map.width || y>=a->map.height || x>=CHART_SIDE || y>=CHART_SIDE) return false;
    unsigned bit=y*CHART_SIDE+x;
    const uint8_t *bits=a->history.area[a->level];
    return (x==(unsigned)a->x && y==(unsigned)a->y) || (bits && (bits[bit/8] & (1u<<(bit%8))));
}

/* Record the near field from the party, independently of display width,
   frame rate and graphical effects. A ray ends on its first solid cell.
   A closed corner must not reveal the diagonal cell behind it. */
static bool chart_visible(const App *a, int tx, int ty) {
    int x=(int)a->x, y=(int)a->y;
    int sx=tx<x ? -1 : 1, sy=ty<y ? -1 : 1;
    double dx=fabs(tx+0.5-a->x), dy=fabs(ty+0.5-a->y);
    while (x!=tx || y!=ty) {
        double u=fabs(x+(sx>0)-a->x)*dy, v=fabs(y+(sy>0)-a->y)*dx;
        if (x==tx) y+=sy;
        else if (y==ty) x+=sx;
        else if (fabs(u-v)<1e-9) {
            if (blocked(a,x+sx,y) || blocked(a,x,y+sy)) return false;
            x+=sx;
            y+=sy;
        } else if (u<v) x+=sx;
        else y+=sy;
        if ((x!=tx || y!=ty) && blocked(a,x,y)) return false;
    }
    return true;
}

static void chart_observe(App *a) {
    if (!a->campaign.active || !a->map.cells || a->level>=CHART_AREAS) return;
    int cx=(int)a->x, cy=(int)a->y;
    double ux=cos(a->yaw), uy=sin(a->yaw);
    chart_visit(a,cx,cy);
    enum { RANGE=10 };
    for (int x=cx-RANGE; x<=cx+RANGE; ++x) for (int y=cy-RANGE; y<=cy+RANGE; ++y) {
        if ((unsigned)x>=a->map.width || (unsigned)y>=a->map.height || chart_seen(a,x,y)) continue;
        double dx=x+0.5-a->x, dy=y+0.5-a->y;
        double forward=dx*ux+dy*uy;
        /* The walls directly beside a narrow doorway frame the view. */
        bool adjacent = abs(x-cx)+abs(y-cy)==1 && material(a,x,y) && forward>=-0.5;
        if (!adjacent && (forward<=0 || dx*dx+dy*dy>RANGE*RANGE ||
                          fabs(dy*ux-dx*uy)>forward*128/175+0.5)) continue;
        if (chart_visible(a,x,y)) chart_visit(a,x,y);
    }
}

static void chart_center(App *a) {
    a->map_x=(int)a->y;
    a->map_y=(int)a->x;
}

static bool chart_assets(App *a) {
    static const unsigned sizes[][3]={{52,8,512},{53,8,320},{54,16,56},{55,16,230},
                                      {56,48,200},{57,80,18},{58,24,83},{59,40,63},
                                      {60,40,64},{61,16,142},{62,96,200},{63,40,26}};
    for (unsigned j=0;j<sizeof sizes/sizeof *sizes;++j) {
        const unsigned *s=sizes[j];
        uint8_t **art=&a->map_art[s[0]-52];
        if (*art) continue;
        for (unsigned i=0;i<a->game.image_count;++i) {
            const GdImageRef *r=&a->game.images[i];
            if (r->archive || r->index!=a->game.interface_base+s[0]) continue;
            unsigned w,h;
            if (!gd_decode_image(&a->game,i,art,&w,&h)) return false;
            if (w!=s[1] || h!=s[2]) { free(*art); *art=NULL; return false; }
            break;
        }
        if (!*art) return false;
    }
    Wall *f=&a->map_font;
    return f->pixels || gd_decode_font(&a->game,1,&f->pixels,a->map_widths,&f->width,&f->height,&a->map_key);
}

static void open_chart(App *a, SDL_Window *window) {
    if (!a->classic_frame) a->classic_frame=calloc(320*400,sizeof(uint32_t));
    if (!a->classic_frame || !chart_assets(a)) { say(a,"MAP ART UNAVAILABLE"); return; }
    a->map_capture=a->captured;
    a->map_relative=a->classic_travel.relative;
    classic_leave_relative(a,window);
    capture(a,window,false);
    chart_observe(a);
    chart_center(a);
    if (!a->map_zoom) a->map_zoom=a->profile==PROFILE_CLASSIC ? 1 : 2;
    a->map_result[0]=0;
    a->help=false;
    a->view=MAP;
}

typedef struct {
    App *app;
    uint32_t *pixels;
    int w,h;
    const uint32_t *pal;
    int zoom;
} Chart;

static void chart_blit(Chart *c,int x,int y,int id,int tile,int w,int h) {
    const uint8_t *src=c->app->map_art[id-52]+tile*w*h;
    int scale=c->zoom;
    for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
        unsigned ink=src[j*w+i];
        if (ink==254) continue;
        for (int dy=0;dy<scale;++dy) for (int dx=0;dx<scale;++dx) {
            int px=x+scale*i+dx, py=y+scale*j+dy;
            if (px>=0 && px<c->w && py>=0 && py<c->h) c->pixels[py*c->w+px]=c->pal[ink];
        }
    }
}

static void chart_text(Chart *c,int x,int y,int limit,const char *s) {
    App *a=c->app;
    Wall *f=&a->map_font;
    if (!f->pixels) return;
    for (const unsigned char *p=(const unsigned char *)s; *p && x+(int)f->width<=limit; ++p) {
        if (*p>=128) continue;
        const uint8_t *glyph=f->pixels+*p*f->width*f->height;
        for (unsigned j=0;j<f->height && y+(int)j<c->h;++j)
            for (unsigned i=0;i<f->width;++i)
                if (glyph[j*f->width+i]!=a->map_key)
                    c->pixels[(y+j)*c->w+x+i]=c->pal[glyph[j*f->width+i]];
        x+=a->map_widths[*p];
    }
}

static void chart_area(App *a,char name[128]) {
    if (a->level>=32 || !gd_text(&a->game,621+a->level,name,128))
        snprintf(name,128,"AREA %u",a->level);
    for (char *p=name; *p; ++p) if (*p=='#') *p=' ';
}

static void chart_paper(Chart *c) {
    const uint8_t *tile=c->app->map_art[10];
    for (int y=0;y<c->h;++y) for (int x=0;x<c->w;++x)
        c->pixels[y*c->w+x]=c->pal[tile[(y%200)*96+x%96]];
}

static void chart_legend(Chart *c,int left,int top) {
    static const int symbols[]={6,34,42,47,48,49,50,51,52,53,54,55,56};
    for (int i=0;i<13;++i) {
        if (i==9 && c->app->map.sky_type==255) continue;
        char name[64];
        if (!gd_text(&c->app->game,226+i,name,sizeof name)) continue;
        if (symbols[i]==47) chart_blit(c,left,top+1,52,c->app->level==23 ? 46 : 45,8,8);
        chart_blit(c,left,top+1,52,symbols[i],8,8);
        chart_text(c,left+8,top,c->w-1,name);
        top+=10;
    }
}

/* The right three columns of each 8x8 RES0 symbol are transparent
   padding. Five VGA columns by eight scanlines display nearly square. */
enum { CHART_DX=5, CHART_DY=8 };

static bool chart_wall(const App *a, int x, int y) {
    return chart_seen(a,x,y) && material(a,x,y)!=0;
}

static int chart_symbol(const App *a, int x, int y) {
    unsigned cell=a->map.cells[y*a->map.width+x];
    if ((cell&0x1800)!=0x0800 && active_door(a,x,y)>=0)
        return chart_wall(a,x,y-1) || chart_wall(a,x,y+1) ? 43 : 42;
    if (!(cell&63)) return 47;
    /* N E S W connections are limited to discovered wall cells.
       Secret walls use the same symbols as ordinary walls. */
    static const int wall[16]={6,6,12,4,15,1,2,7,14,5,0,10,3,9,8,11};
    unsigned mask=chart_wall(a,x-1,y) | (chart_wall(a,x,y+1)<<1)
                 | (chart_wall(a,x+1,y)<<2) | (chart_wall(a,x,y-1)<<3);
    return wall[mask];
}

/* C+0xd10, 0xea9 and 0xf36. Only chart objects currently within sight
   on discovered floor. Never use an unseen placement to mark a secret,
   or let movement off-screen turn the map into a creature tracker. */
static int chart_marker(App *a, const GdPlacement *p) {
    if (!p->in_bounds || p->hidden || p->kind==GD_PLACEMENT_NPC) return -1;
    unsigned x=p->x_fixed>>16, y=p->y_fixed>>16;
    if (!chart_seen(a,x,y) || material(a,x,y)) return -1;
    if (!line_to_entity(a,p->x_fixed/65536.,p->y_fixed/65536.,10,true)) return -1;
    unsigned resource;
    if (!gd_placement_sprite(&a->game,p,NULL,&resource)) return -1;
    const GdSprite *art=gd_sprite(&a->game,resource);
    if (!art || !art->has_pixels) return -1;
    if (p->kind==GD_PLACEMENT_OBJECT) return 50;
    if (p->type_id==84) return p->frame_offset==1 ? 48 : -1;
    if (p->type_id==173) return 49;
    if (p->type_id>=60 && p->type_id<=67) return 53;
    return 56;
}

/* North is -X and east is +Y on the heading strip. Paint the party
   last so neighboring cells cannot erase its direction indicator. */
static void chart_cells(Chart *c,int cx,int cy,int left,int top,int right,int bottom) {
    App *a=c->app;
    int z=c->zoom, w=z*CHART_DX, h=z*CHART_DY;
    for (int x=0;x<(int)a->map.width;++x) for (int y=0;y<(int)a->map.height;++y) {
        int u=cx+w*y,v=cy+h*x;
        if (u<left || u+w>right || v<top || v+h>bottom || !chart_seen(a,x,y)) continue;
        int symbol=chart_symbol(a,x,y);
        if (symbol==47) symbol=a->level==23 ? 46 : 45;
        chart_blit(c,u,v,52,symbol,8,8);
    }
    for (unsigned i=0;i<a->map.placement_count;++i) {
        const GdPlacement *p=a->map.placements+i;
        int u=cx+w*(int)(p->y_fixed>>16), v=cy+h*(int)(p->x_fixed>>16);
        if (u<left || u+w>right || v<top || v+h>bottom) continue;
        int marker=chart_marker(a,p);
        if (marker>=0) chart_blit(c,u,v,52,marker,8,8);
    }
    int u=cx+w*(int)a->y, v=cy+h*(int)a->x;
    if (u<left || u+w>right || v<top || v+h>bottom) return;
    chart_blit(c,u+z,v+z,52,52,8,8);
    double dx=sin(a->yaw)*0.625,dy=cos(a->yaw);
    for (int i=3*z;i<=11*z;++i) {
        int px=u+w/2+(int)lround(dx*i), py=v+h/2+(int)lround(dy*i);
        if (px>=left && px<right && py>=top && py<bottom)
            c->pixels[py*c->w+px]=c->pal[0x1b];
    }
}

static void chart_frame(Chart *c) {
    /* Original red key panel, stone rails, scroll bezels and tools. */
    for (int y=0;y<400;y+=8) {
        for (int x=240;x<320;x+=8) chart_blit(c,x,y,53,(y/8)%8,8,8);
        chart_blit(c,0,y,53,24+y/8%4,8,8);
        chart_blit(c,236,y,53,28+y/8%4,8,8);
        chart_blit(c,240,y,53,24+y/8%4,8,8);
        chart_blit(c,312,y,53,28+y/8%4,8,8);
    }
    for (int x=0;x<240;x+=8) {
        chart_blit(c,x,0,53,x==0 ? 16 : x==232 ? 22 : 18,8,8);
        chart_blit(c,x,392,53,x==0 ? 9 : x==232 ? 15 : 11,8,8);
    }
    chart_blit(c,102,0,60,0,40,32);
    chart_blit(c,102,368,60,1,40,32);
    chart_blit(c,0,164,61,0,16,71);
    chart_blit(c,228,164,61,1,16,71);
    chart_blit(c,114,10,54,0,16,14);
    chart_blit(c,114,376,54,1,16,14);
    chart_blit(c,1,192,54,2,16,14);
    chart_blit(c,228,192,54,3,16,14);
    chart_blit(c,240,2,57,0,80,18);
    chart_legend(c,246,26);
    chart_blit(c,286,174,58,0,24,83);
    chart_blit(c,247,168,59,0,40,63);
    chart_blit(c,247,246,63,0,40,26);
    for (int i=0;i<4;++i) chart_blit(c,256,282+28*i,56,2*i,48,25);
    for (int i=0;i<2;++i) chart_blit(c,240+64*i,285,55,i,16,115);
}

/* Labels belong to the save and to a discovered tile, never to the
   underlying map archive. Screen X corresponds to increasing world Y. */
static unsigned chart_note(const App *a) {
    for (unsigned i=0;i<a->history.count;++i) {
        const ChartNote *n=a->history.notes+i;
        if (n->level==a->level && n->y==a->map_x && n->x==a->map_y) return i;
    }
    return a->history.count;
}

static void chart_input(App *a,const char *s) {
    size_t len=strlen(a->note_text);
    if (!a->note_edit) return;
    for (;*s && len<CHART_LABEL;++s)
        if (*s>=32 && *s<=126) a->note_text[len++]=*s;
    a->note_text[len]=0;
}

static void chart_edit(App *a,SDL_Window *window,SDL_Keycode key) {
    Exploration *h=&a->history;
    unsigned i=chart_note(a);
    if (!a->note_edit) {
        if (!chart_seen(a,a->map_y,a->map_x)) {
            snprintf(a->map_result,sizeof a->map_result,"CHOOSE EXPLORED TERRAIN");
            return;
        }
        if (i==CHART_NOTES) {
            snprintf(a->map_result,sizeof a->map_result,"MAP NOTES FULL");
            return;
        }
        if (window && !SDL_StartTextInput(window)) return;
        a->note_edit=true;
        snprintf(a->note_text,sizeof a->note_text,"%s",i<h->count ? h->notes[i].label : "");
        return;
    }
    size_t len=strlen(a->note_text);
    if (key==SDLK_BACKSPACE && len) a->note_text[len-1]=0;
    if (key==SDLK_DELETE) a->note_text[0]=0;
    if (key!=SDLK_ESCAPE && key!=SDLK_RETURN && key!=SDLK_KP_ENTER) return;
    if (key!=SDLK_ESCAPE) {
        while (len && a->note_text[len-1]==' ') a->note_text[--len]=0;
        if (!len && i<h->count) {
            --h->count;
            h->notes[i]=h->notes[h->count];
        } else if (len && i<CHART_NOTES) {
            if (i==h->count) ++h->count;
            h->notes[i]=(ChartNote){.level=a->level,.x=a->map_y,.y=a->map_x};
            memcpy(h->notes[i].label,a->note_text,len);
        }
    }
    if (window) SDL_StopTextInput(window);
    a->note_edit=false;
    a->map_result[0]=0;
}

static void draw_chart(App *a) {
    Chart c={a,a->classic_frame,320,400,a->game.palettes[a->palette],1};
    chart_paper(&c);
    int z=c.zoom=a->map_zoom;
    chart_cells(&c,122-z*CHART_DX*a->map_x-z*CHART_DX/2,200-z*CHART_DY*a->map_y-z*CHART_DY/2,5,48,240,360);
    c.zoom=1;
    for (unsigned i=0;i<a->history.count;++i) {
        const ChartNote *n=a->history.notes+i;
        if (n->level!=a->level || !chart_seen(a,n->x,n->y)) continue;
        int x=122+(n->y-a->map_x)*z*CHART_DX, y=200+(n->x-a->map_y)*z*CHART_DY;
        if (x>=9 && x<236 && y>=52 && y<356)
            for (int j=-2;j<=2;++j) {
                c.pixels[(y+j)*320+x]=c.pal[0x1b];
                c.pixels[y*320+x+j]=c.pal[0x1b];
            }
    }
    if (a->map_x!=(int)a->y || a->map_y!=(int)a->x || a->note_edit) {
        int dx=z*CHART_DX/2+1, dy=z*CHART_DY/2+1;
        for (int j=-dy;j<=dy;++j) for (int k=-dx;k<=dx;++k)
            if (abs(k)==dx || abs(j)==dy) c.pixels[(200+j)*320+122+k]=c.pal[0x1b];
    }
    chart_frame(&c);
    char title[128];
    chart_area(a,title);
    int width=0;
    for (const unsigned char *p=(const unsigned char *)title; *p; ++p)
        if (*p<128) width+=a->map_widths[*p];
    chart_text(&c,width<220 ? (244-width)/2 : 10,35,236,title);
    unsigned note=chart_note(a);
    if (a->note_edit) {
        char line[48];
        snprintf(line,sizeof line,"TEXT  %s_",a->note_text);
        chart_text(&c,9,360,240,line);
    } else if (!*a->map_result && note<a->history.count)
        chart_text(&c,9,360,240,a->history.notes[note].label);
    else if (!strncmp(a->map_result,"Maps/",5)) chart_text(&c,8,360,240,a->map_result);
    else chart_text(&c,9,360,239,*a->map_result ? a->map_result : "ARROWS PAN  HOME CENTER  T TEXT  P PRINT  M EXIT");
    chart_text(&c,259,155,316,"NORTH UP");
    chart_text(&c,11,378,98,a->note_edit ? "ENTER ACCEPT" : "- / + ZOOM");
    chart_text(&c,165,378,233,a->note_edit ? "ESC CANCEL" : z==1 ? "1X" : z==2 ? "2X" : "3X");
}

/* C+3321 calls the printer version of the DOS map writer. Export from
   chart history, independent of the current scroll and the button bar. */
static bool print_chart(App *a) {
    int xmin=(int)a->x,xmax=xmin,ymin=(int)a->y,ymax=ymin;
    for (int x=0;x<CHART_SIDE;++x) for (int y=0;y<CHART_SIDE;++y) {
        if (!chart_seen(a,x,y)) continue;
        if (x<xmin) xmin=x;
        if (x>xmax) xmax=x;
        if (y<ymin) ymin=y;
        if (y>ymax) ymax=y;
    }
    int w=CHART_DX*(ymax-ymin+1)+148,h=CHART_DY*(xmax-xmin+1)+72;
    if (w<320) w=320;
    if (h<336) h=336;
    SDL_Surface *raw=SDL_CreateSurface(w,h,SDL_PIXELFORMAT_ARGB8888);
    if (!raw) return false;
    Chart c={a,raw->pixels,w,h,a->game.palettes[a->palette],1};
    chart_paper(&c);
    chart_cells(&c,(w-116-CHART_DX*(ymin+ymax+1))/2,(h+16-CHART_DY*(xmin+xmax+1))/2,8,24,w-112,h-8);
    chart_legend(&c,w-111,41);
    char title[128],stem[56];
    chart_area(a,title);
    chart_text(&c,12,10,w-62,title);
    chart_text(&c,w-60,10,w-4,"NORTH UP");
    unsigned n=(unsigned)snprintf(stem,sizeof stem,"AREA-%02u-",a->level);
    for (const char *p=title;*p && n<28;++p) {
        if ((*p>='A' && *p<='Z') || (*p>='0' && *p<='9')) stem[n++]=*p;
        else if (stem[n-1]!='-') stem[n++]='-';
    }
    if (stem[n-1]=='-') --n;
    stem[n]=0;
    /* Match the VGA presentation on square-pixel displays (320x400 to 4:3). */
    SDL_Surface *full=SDL_ScaleSurface(raw,w*5,h*3,SDL_SCALEMODE_NEAREST);
    SDL_DestroySurface(raw);
    if (!full) return false;
    SDL_IOStream *io=SDL_IOFromDynamicMem();
    bool ok=false;
    if (io && SDL_SavePNG_IO(full,io,false)) {
        Sint64 size=SDL_GetIOSize(io);
        const void *png=SDL_GetPointerProperty(SDL_GetIOProperties(io),SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER,NULL);
        ok=size>0 && save_map_image(a->save_path,a->game.directory,stem,png,(size_t)size,a->map_result);
    }
    if (io) SDL_CloseIO(io);
    SDL_DestroySurface(full);
    return ok;
}

static void chart_key(App *a,SDL_Window *window,SDL_Keycode key) {
    if (a->note_edit || key==SDLK_T) { chart_edit(a,window,key); return; }
    a->map_result[0]=0;
    if (key==SDLK_M || key==SDLK_ESCAPE || key==SDLK_1 || key==SDLK_2) {
        a->view=EXPLORE;
        if (a->map_capture) capture(a,window,true);
        a->classic_travel.relative = a->map_relative && a->captured;
    } else if (key==SDLK_P || key==SDLK_RETURN) {
        if (!print_chart(a)) snprintf(a->map_result,sizeof a->map_result,"CANNOT WRITE SAVES/MAPS");
        else if (window) {
            char location[SAVE_PATH_SIZE+128];
            snprintf(location,sizeof location,"Map saved to\n%s/%s",a->save_path,a->map_result);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,"Automap",location,window);
        }
    } else if (key==SDLK_HOME || key==SDLK_SPACE) chart_center(a);
    else if ((key==SDLK_PLUS || key==SDLK_EQUALS || key==SDLK_KP_PLUS) && a->map_zoom<3) ++a->map_zoom;
    else if ((key==SDLK_MINUS || key==SDLK_KP_MINUS) && a->map_zoom>1) --a->map_zoom;
    else if (key==SDLK_LEFT && a->map_x>0) --a->map_x;
    else if (key==SDLK_RIGHT && a->map_x+1<(int)a->map.height) ++a->map_x;
    else if (key==SDLK_UP && a->map_y>0) --a->map_y;
    else if (key==SDLK_DOWN && a->map_y+1<(int)a->map.width) ++a->map_y;
}

static void chart_click(App *a,SDL_Window *window,int x,int y) {
    if (a->note_edit) {
        if (x>=256 && x<304 && y>=282 && y<307) chart_key(a,window,SDLK_RETURN);
        else if (x>=256 && x<304 && y>=366 && y<391) chart_key(a,window,SDLK_ESCAPE);
        return;
    }
    if (x>=256 && x<304 && y>=282 && y<307) chart_key(a,window,SDLK_T);
    else if (x>=256 && x<304 && ((y>=310 && y<335) || (y>=338 && y<363))) chart_key(a,window,SDLK_P);
    else if (x>=256 && x<304 && y>=366 && y<391) chart_key(a,window,SDLK_ESCAPE);
    else if (x>=102 && x<142 && y>=0 && y<32) chart_key(a,window,SDLK_UP);
    else if (x>=102 && x<142 && y>=368 && y<400) chart_key(a,window,SDLK_DOWN);
    else if (y>=164 && y<235 && x>=0 && x<16) chart_key(a,window,SDLK_LEFT);
    else if (y>=164 && y<235 && x>=228 && x<244) chart_key(a,window,SDLK_RIGHT);
    else if (x>=286 && x<310 && y>=174 && y<192) chart_key(a,window,SDLK_PLUS);
    else if (x>=286 && x<310 && y>=240 && y<258) chart_key(a,window,SDLK_MINUS);
    else if (x>=244 && x<316 && y>=174 && y<258) chart_key(a,window,SDLK_HOME);
    else if (x>=5 && x<240 && y>=48 && y<360) {
        int w=CHART_DX*a->map_zoom,h=CHART_DY*a->map_zoom;
        int col=a->map_x+(int)floor((x-122+w/2)/(double)w);
        int row=a->map_y+(int)floor((y-200+h/2)/(double)h);
        if (chart_seen(a,row,col)) {
            a->map_x=col; a->map_y=row;
            a->map_result[0]=0;
        }
    }
}

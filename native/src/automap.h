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
static bool chart_ray(const App *a, int tx, int ty, double ox, double oy, bool preview) {
    int x=(int)a->x, y=(int)a->y;
    int sx=tx<x ? -1 : 1, sy=ty<y ? -1 : 1;
    double dx=fabs(tx+ox-a->x), dy=fabs(ty+oy-a->y);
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
        if ((x!=tx || y!=ty) && blocked(a,x,y) &&
            (preview || !(a->map.cells[y*a->map.width+x]&0x800) || !campaign_senses(&a->campaign,TRUE_SIGHT)))
            return false;
    }
    return true;
}

static bool chart_visible(const App *a, int tx, int ty) {
    /* A preview is only a patch of visible, ordinary floor. Never use
       True Sight to extend a preview through an undiscovered wall. */
    if (material(a,tx,ty) || (a->map.cells[ty*a->map.width+tx]&0x800)) return false;
    if (chart_ray(a,tx,ty,.5,.5,true)) return true;
    /* A doorway can expose the near edge of a cell without exposing
       its centre. Still trace the complete path for every sample. */
    if (a->profile!=PROFILE_ENHANCED) return false;
    return chart_ray(a,tx,ty,.15,.15,true) || chart_ray(a,tx,ty,.85,.15,true)
        || chart_ray(a,tx,ty,.15,.85,true) || chart_ray(a,tx,ty,.85,.85,true);
}

/* Only the original discovery bits participate in secret checks, rest,
   markers and saves. Rebuild the fringe from the current view only. */
static bool chart_mapped(const App *a,unsigned x,unsigned y) {
    if (chart_seen(a,x,y)) return true;
    if (a->profile!=PROFILE_ENHANCED || a->level>=CHART_AREAS ||
        x>=a->map.width || y>=a->map.height || x>=CHART_SIDE || y>=CHART_SIDE) return false;
    unsigned bit=y*CHART_SIDE+x;
    const uint8_t *bits=a->chart_edge[a->level];
    return bits && (bits[bit/8] & (1u<<(bit%8)));
}

static void chart_observe_field(App *a,bool preview) {
    if (!a->campaign.active || !a->map.cells || a->level>=CHART_AREAS) return;
    int cx=(int)a->x, cy=(int)a->y;
    double ux=cos(a->yaw), uy=sin(a->yaw);
    chart_visit(a,cx,cy);
    bool wide=preview && a->profile==PROFILE_ENHANCED;
    if (a->chart_edge[a->level]) memset(a->chart_edge[a->level],0,CHART_BYTES);
    int range=wide ? 11 : 10;
    for (int x=cx-range; x<=cx+range; ++x) for (int y=cy-range; y<=cy+range; ++y) {
        if ((unsigned)x>=a->map.width || (unsigned)y>=a->map.height || chart_seen(a,x,y)) continue;
        double dx=x+0.5-a->x, dy=y+0.5-a->y;
        double forward=dx*ux+dy*uy;
        /* The walls directly beside a narrow doorway frame the view. */
        bool adjacent = abs(x-cx)+abs(y-cy)==1 && material(a,x,y) && forward>=-0.5;
        double d2=dx*dx+dy*dy, side=fabs(dy*ux-dx*uy)-forward*128/175;
        if ((adjacent || (forward>0 && d2<=100 && side<=.5)) && chart_ray(a,x,y,.5,.5,false)) {
            chart_visit(a,x,y);
            continue;
        }
        if (!wide || x>=CHART_SIDE || y>=CHART_SIDE || forward<-.45 || d2>121 ||
            side>1.05 || chart_mapped(a,x,y) || !chart_visible(a,x,y)) continue;
        uint8_t **bits=&a->chart_edge[a->level];
        if (!*bits) *bits=calloc(CHART_BYTES,1);
        unsigned bit=y*CHART_SIDE+x;
        if (*bits) (*bits)[bit/8]|=1u<<(bit%8);
    }
}

static void chart_observe(App *a) {
    chart_observe_field(a,true);
}

/* Zero is reserved for the initial profile default. */
enum { CHART_FIT=-1 };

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
    a->chart_hover_x=a->chart_hover_y=-1;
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
    bool has_routes;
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

static void chart_label(Chart *c,int x,int y,int limit,const char *s,int scale) {
    App *a=c->app;
    Wall *f=&a->map_font;
    if (!f->pixels) return;
    for (const unsigned char *p=(const unsigned char *)s; *p && x+scale*(int)f->width<=limit; ++p) {
        if (*p>=128) continue;
        const uint8_t *glyph=f->pixels+*p*f->width*f->height;
        for (int j=0;j<scale*(int)f->height && y+j<c->h;++j)
            for (int i=0;i<scale*(int)f->width;++i) {
                unsigned ink=glyph[(j/scale)*f->width+i/scale];
                if (ink!=a->map_key) c->pixels[(y+j)*c->w+x+i]=c->pal[ink];
            }
        x+=scale*a->map_widths[*p];
    }
}

static void chart_text(Chart *c,int x,int y,int limit,const char *s) {
    chart_label(c,x,y,limit,s,1);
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

typedef enum { ROUTE_NONE, ROUTE_ENTRANCE, ROUTE_STAIRS, ROUTE_EXIT } ChartKind;
typedef struct { ChartKind kind; int destination; bool down; } ChartRoute;

/* Five columns and eight scanlines per cell. At fit scale the colour
   survives even when the map has only one column per square. */
static void chart_route_icon(Chart *c,SDL_Rect r,ChartKind kind,bool down) {
    static const uint8_t rows[][8]={
        [ROUTE_ENTRANCE]={0,14,17,17,17,17,17,0},
        [ROUTE_STAIRS]  ={0,3,2,14,8,24,16,0},
        [ROUTE_EXIT]    ={0,4,2,31,31,2,4,0}
    };
    static const uint32_t ink[]={0,0xfff7ce79u,0xff89d9ffu,0xff86f1aeu};
    for (int j=0;j<r.h;j++) for (int i=0;i<r.w;i++) {
        int u=i*5/r.w, v=j*8/r.h;
        bool pin=r.w<5;
        if (down) u=4-u;
        bool lit=pin ? (i==1 || j==2) && j>0 && j<4 : (rows[kind][v] & (16>>u));
        c->pixels[(r.y+j)*c->w+r.x+i]=lit ? ink[kind] : 0xff241821u;
    }
}

static const char *chart_route_name(ChartKind kind) {
    static const char *const names[]={"","ENTRANCE","STAIRS","EXIT"};
    return names[kind];
}

static void chart_legend(Chart *c,int left,int top,bool screen) {
    static const int symbols[]={6,34,42,47,48,49,50,51,52,53,54,55,56};
    /* Keep route-free printouts identical in both profiles. */
    bool routes=c->app->profile==PROFILE_ENHANCED && (screen || c->has_routes);
    int pitch=routes && screen ? 9 : 10;
    if (pitch==9) top=20;
    for (int i=0;i<13;++i) {
        if (i==9 && c->app->map.sky_type==255) continue;
        char name[64];
        if (!gd_text(&c->app->game,226+i,name,sizeof name)) continue;
        if (symbols[i]==47) chart_blit(c,left,top+1,52,c->app->level==23 ? 46 : 45,8,8);
        chart_blit(c,left,top+1,52,symbols[i],8,8);
        chart_text(c,left+8,top,c->w-1,name);
        top+=pitch;
    }
    if (!routes) return;
    top+=4;
    for (int k=ROUTE_ENTRANCE;k<=ROUTE_EXIT;k++) {
        chart_route_icon(c,(SDL_Rect){left,top+1,5,8},k,false);
        chart_text(c,left+8,top,c->w-1,chart_route_name(k));
        top+=pitch;
    }
}

/* The right three columns of each 8x8 RES0 symbol are transparent
   padding. Five VGA columns by eight scanlines display nearly square. */
enum { CHART_DX=5, CHART_DY=8, CHART_UNIT=32 };

/* Keep fractional tile edges so even the 128-square maps have distinct,
   clickable cells. The display, pins and mouse share this transform. */
typedef struct { int x,y,scale; } ChartGrid;

static int chart_edge(int index,int pitch,int scale) {
    return index*pitch*scale/CHART_UNIT;
}

static ChartGrid chart_grid(const App *a) {
    int z=a->map_zoom;
    if (z!=CHART_FIT)
        return (ChartGrid){122-z*CHART_DX*a->map_x-z*CHART_DX/2,
                           200-z*CHART_DY*a->map_y-z*CHART_DY/2,z*CHART_UNIT};
    /* Keep all four corners clear of the pan buttons and status line. */
    int s=18;
    while (s>1 && (chart_edge(a->map.height,CHART_DX,s)>208 ||
                   chart_edge(a->map.width,CHART_DY,s)>300)) --s;
    return (ChartGrid){122-chart_edge(a->map.height,CHART_DX,s)/2,
                       200-chart_edge(a->map.width,CHART_DY,s)/2,s};
}

static SDL_Rect chart_rect(ChartGrid g,int col,int row) {
    int x=chart_edge(col,CHART_DX,g.scale), y=chart_edge(row,CHART_DY,g.scale);
    return (SDL_Rect){g.x+x,g.y+y,chart_edge(col+1,CHART_DX,g.scale)-x,
                                 chart_edge(row+1,CHART_DY,g.scale)-y};
}

static void chart_tile(Chart *c,SDL_Rect r,int symbol) {
    if (r.w>=CHART_DX) {
        chart_blit(c,r.x,r.y,52,symbol,8,8);
        return;
    }
    /* Project every opaque pixel so small features such as the two-pixel
       item symbols survive reduction. The last three columns are padding. */
    const uint8_t *src=c->app->map_art[0]+64*symbol;
    for (int j=0;j<CHART_DY;++j) for (int i=0;i<CHART_DX;++i) {
        unsigned ink=src[8*j+i];
        if (ink!=254) c->pixels[(r.y+j*r.h/CHART_DY)*c->w+r.x+i*r.w/CHART_DX]=c->pal[ink];
    }
}

static bool chart_wall(const App *a, int x, int y) {
    return chart_seen(a,x,y) && material(a,x,y)!=0;
}

/* CODE.2 +1558 and +9b0 distinguish charted floor from an
   unseen tile, including when that unseen tile borders known rock. */
static bool chart_floor(const App *a, int x, int y) {
    if (!chart_seen(a,x,y)) return false;
    unsigned mat=material(a,x,y);
    return !mat || a->map.materials[0][mat]==0x93;
}

static int chart_symbol(const App *a, int x, int y) {
    unsigned cell=a->map.cells[y*a->map.width+x];
    if (chart_seen(a,x,y) && (cell&0x1800)!=0x0800 && active_door(a,x,y)>=0)
        return chart_wall(a,x,y-1) || chart_wall(a,x,y+1) ? 43 : 42;
    if (!(cell&63)) return 47;
    if ((cell&0x800) && chart_seen(a,x,y) && !chart_floor(a,x,y)
        && ((chart_floor(a,x-1,y) && chart_floor(a,x+1,y))
         || (chart_floor(a,x,y-1) && chart_floor(a,x,y+1)))) return 51;
    /* Otherwise use the normal silhouette until both sides are known. */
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

/* Only the threshold must be charted to draw an icon. Keep the name
   private until the exact landing cell is in permanent exploration. */
static ChartRoute chart_route(App *a,int x,int y) {
    ChartRoute none={ROUTE_NONE,-1,false};
    if (a->profile!=PROFILE_ENHANCED || !chart_seen(a,x,y)) return none;
    const GdCellEvent *e=gd_cell_event(&a->map,x,y);
    unsigned level=a->level,dest,tx,ty;
    ChartKind kind=ROUTE_EXIT;
    bool down=false;
    if (e && e->raw[0]==8) {
        unsigned cell=a->map.cells[y*a->map.width+x];
        if ((cell&0x1800)!=0x1000) return none;
        dest=e->raw[6]; tx=e->raw[7]; ty=e->raw[8];
        if (!(cell&63)) {
            /* Only outbound paths, never invisible local floor warps. */
            if (level==dest) return none;
        } else {
            if (level==10 && dest==7 && material(a,92,9)) return none;
            /* The same stair faces are used on multiple floors, even
               where both flights share one map (tavern and towers). */
            unsigned face=a->map.materials[0][cell&63];
            switch (face) {
            case 9: case 10: case 11: case 108: case 109: case 113:
            case 176: case 196: case 279: case 387: case 391:
                kind=ROUTE_STAIRS; down=true; break;
            case 8: case 25: case 26: case 27: case 38: case 112:
            case 175: case 177: case 179: case 195: case 197: case 277:
            case 357: case 389:
                kind=ROUTE_STAIRS; break;
            default:
                if (level==8 || level==11 || level==18 || level==24 || level==31)
                    kind=ROUTE_ENTRANCE;
                break;
            }
        }
    } else if (level==5 && x==55 && y==9 && campaign_flag(&a->campaign,146)) {
        dest=24; tx=38; ty=55;
    } else if ((level==23 && x==11 && y==43) ||
               (level==10 && x==49 && y==94 && campaign_flag(&a->campaign,194))) {
        const GdPlacement *hatch=hatch_at(&a->map,x,y);
        if (!hatch || hatch->frame_offset!=1) return none;
        kind=ROUTE_ENTRANCE;
        if (level==23) { dest=19; tx=3; ty=10; }
        else { dest=6; tx=6; ty=62; }
    } else return none;
    if (dest>=CHART_AREAS || tx>=CHART_SIDE || ty>=CHART_SIDE) return none;
    const uint8_t *bits=a->history.area[dest];
    unsigned bit=ty*CHART_SIDE+tx;
    bool known=bits && (bits[bit/8]&(1u<<(bit%8)));
    /* Do not distinguish the forest's outbound teleporters from its
       local ones until the far end is charted too. */
    if ((level==16 || level==17) && !known) return none;
    return (ChartRoute){kind,known ? (int)dest : -1,down};
}

static void chart_route_caption(Chart *c,ChartRoute route) {
    const char *label=route.kind==ROUTE_STAIRS ? (route.down ? "STAIRS DOWN" : "STAIRS UP")
                                              : chart_route_name(route.kind);
    char area[128],line[160];
    if (route.destination<0 || (unsigned)route.destination==c->app->level ||
        !gd_text(&c->app->game,621+route.destination,area,sizeof area)) {
        chart_text(c,9,360,240,label);
        return;
    }
    for (char *p=area;*p;++p) if (*p=='#') *p=' ';
    const char *floor=strchr(area,':');
    snprintf(line,sizeof line,"%s  %s",label,floor && route.kind==ROUTE_STAIRS ? floor+1 : area);
    chart_text(c,9,360,240,line);
}

static void chart_hover(App *a,int x,int y) {
    ChartGrid g=chart_grid(a);
    a->chart_hover_x=a->chart_hover_y=-1;
    if (x<5 || x>=240 || y<48 || y>=360 || x<g.x || y<g.y) return;
    a->chart_hover_x=((y-g.y+1)*CHART_UNIT-1)/(g.scale*CHART_DY);
    a->chart_hover_y=((x-g.x+1)*CHART_UNIT-1)/(g.scale*CHART_DX);
}

/* Draw above scenery but below the party and notes. In Fit mode a
   128-square map has cells as narrow as one pixel. Centre a small
   outlined pin there without changing the square used for picking. */
static void chart_pin(Chart *c,ChartGrid g,int x,int y,int left,int top,int right,int bottom) {
    SDL_Rect r=chart_rect(g,y,x);
    if (r.x<left || r.x+r.w>right || r.y<top || r.y+r.h>bottom) return;
    ChartRoute route=chart_route(c->app,x,y);
    if (!route.kind) return;
    if (r.w<5) {
        r.x+=r.w/2-1; r.y+=r.h/2-2;
        r.w=3; r.h=5;
        if (r.x<left || r.x+r.w>right || r.y<top || r.y+r.h>bottom) return;
    }
    c->has_routes=true;
    chart_route_icon(c,r,route.kind,route.down);
}

static void chart_routes(Chart *c,ChartGrid g,int left,int top,int right,int bottom) {
    App *a=c->app;
    if (a->profile!=PROFILE_ENHANCED || !a->map.event_columns) return;
    for (unsigned x=0;x<a->map.width;++x) {
        for (unsigned i=a->map.event_columns[x];i<a->map.event_columns[x+1];i++) {
            const uint8_t *e=a->map.events[i].raw;
            if (e[0]==8) chart_pin(c,g,x,e[4],left,top,right,bottom);
        }
    }
    /* Object contacts have no area-transfer record. */
    if (a->level==5) chart_pin(c,g,55,9,left,top,right,bottom);
    if (a->level==10) chart_pin(c,g,49,94,left,top,right,bottom);
    if (a->level==23) chart_pin(c,g,11,43,left,top,right,bottom);
}

static void chart_cells(Chart *c,ChartGrid g,int left,int top,int right,int bottom,bool preview) {
    App *a=c->app;
    for (int x=0;x<(int)a->map.width;++x) for (int y=0;y<(int)a->map.height;++y) {
        if (!(preview ? chart_mapped(a,x,y) : chart_seen(a,x,y))) continue;
        SDL_Rect r=chart_rect(g,y,x);
        if (r.x<left || r.x+r.w>right || r.y<top || r.y+r.h>bottom) continue;
        if (!chart_seen(a,x,y)) {
            /* No adjacency inference, terrain variants, destination or
               decoration derived from uncharted cell data. */
            chart_tile(c,r,a->level==23 ? 46 : 45);
            continue;
        }
        int symbol=chart_symbol(a,x,y);
        if (symbol==47) symbol=a->level==23 ? 46 : 45;
        chart_tile(c,r,symbol);
        /* Stipple the floor below markers. Use only the shared copse
           field, never enemy positions, triggers or undiscovered walls. */
        const Woodland *region=active_woods(a);
        if (region && effect(a,FX_OUTDOORS)==2 && (symbol==45 || symbol==46)
            && plane_patch(&a->map,x,y)<=0) {
            unsigned seed=grove_seed((unsigned)(x+64)*997+(unsigned)(y+64));
            unsigned copse=grove_seed((unsigned)(x+64)/4*997+(unsigned)(y+64)/4);
            bool fringe=x<=2 || y<=2 || x>=(int)a->map.width-3 || y>=(int)a->map.height-3;
            if (seed%100 < (fringe ? region->fringe : region->density+copse%region->variation)) {
                for (int j=0;j<r.h;++j) for (int i=0;i<r.w;++i) {
                    uint32_t *p=c->pixels+(r.y+j)*c->w+r.x+i;
                    bool fleck=r.w>=4 && i>0 && j>0 && (seed+i*3+j*5)%11<2;
                    *p=sky_mix(*p,fleck ? 0xff829959u : 0xff203728u,fleck ? 130 : 94);
                }
            }
        }
    }
    for (unsigned i=0;i<a->map.placement_count;++i) {
        const GdPlacement *p=a->map.placements+i;
        if (!p->in_bounds) continue;
        SDL_Rect r=chart_rect(g,p->y_fixed>>16,p->x_fixed>>16);
        if (r.x<left || r.x+r.w>right || r.y<top || r.y+r.h>bottom) continue;
        int marker=chart_marker(a,p);
        if (marker>=0) chart_tile(c,r,marker);
    }
    chart_routes(c,g,left,top,right,bottom);
    SDL_Rect party=chart_rect(g,(int)a->y,(int)a->x);
    int u=party.x,v=party.y,w=party.w,h=party.h,z=c->zoom;
    if (u<left || u+w>right || v<top || v+h>bottom) return;
    if (g.scale<CHART_UNIT) chart_blit(c,u+w/2-1,v+h/2-3,52,52,8,8);
    else chart_blit(c,u+z,v+z,52,52,8,8);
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
    chart_legend(c,246,26,true);
    chart_blit(c,286,174,58,0,24,83);
    chart_blit(c,247,168,59,0,40,63);
    chart_blit(c,247,246,63,0,40,26);
    for (int i=0;i<4;++i) chart_blit(c,256,282+28*i,56,2*i,48,25);
    for (int i=0;i<2;++i) chart_blit(c,240+64*i,285,55,i,16,115);
}

/* Keep the viewport fixed while editing an off-centre tile. Notes never
   mark terrain explored. Screen columns correspond to increasing world Y. */
static unsigned chart_total(const App *a) {
    return a->history.count+(a->profile==PROFILE_ENHANCED?a->book.note_count:0);
}
static const ChartNote *chart_at(const App *a,unsigned i) {
    return i<a->history.count ? a->history.notes+i : a->book.pins+(i-a->history.count);
}

static unsigned chart_note(const App *a, int col, int row) {
    for (unsigned i=0;i<chart_total(a);++i) {
        const ChartNote *n=chart_at(a,i);
        if (n->level==a->level && n->y==col && n->x==row) return i;
    }
    return chart_total(a);
}

static void chart_begin_note(App *a, SDL_Window *window, int col, int row) {
    if ((unsigned)col>=a->map.height || (unsigned)row>=a->map.width ||
        col>=CHART_SIDE || row>=CHART_SIDE || a->level>=CHART_AREAS) return;
    unsigned i=chart_note(a,col,row);
    if (a->profile!=PROFILE_ENHANCED && i==CHART_NOTES) {
        snprintf(a->map_result,sizeof a->map_result,"MAP NOTES FULL");
        return;
    }
    if (window && !SDL_StartTextInput(window)) return;
    a->note_col=col;
    a->note_row=row;
    a->note_edit=true;
    a->map_result[0]=0;
    snprintf(a->note_text,sizeof a->note_text,"%s",i<chart_total(a) ? chart_at(a,i)->label : "");
}

static void chart_input(App *a,const char *s) {
    size_t len=strlen(a->note_text);
    if (!a->note_edit) return;
    if (a->profile==PROFILE_ENHANCED && strlen(s)>CHART_LABEL-len) {
        snprintf(a->map_result,sizeof a->map_result,"24 LETTER LIMIT");
        return;
    }
    a->map_result[0]=0;
    for (;*s && len<CHART_LABEL;++s)
        if (*s>=32 && *s<=126) a->note_text[len++]=*s;
    a->note_text[len]=0;
}

static void chart_edit(App *a,SDL_Window *window,SDL_Keycode key) {
    Exploration *h=&a->history;
    unsigned i=chart_note(a,a->note_col,a->note_row);
    size_t len=strlen(a->note_text);
    if (key==SDLK_BACKSPACE && len) a->note_text[len-1]=0;
    if (key==SDLK_DELETE) a->note_text[0]=0;
    if (key!=SDLK_ESCAPE && key!=SDLK_RETURN && key!=SDLK_KP_ENTER) return;
    if (key!=SDLK_ESCAPE) {
        while (len && a->note_text[len-1]==' ') a->note_text[--len]=0;
        ChartNote n={.level=a->level,.x=a->note_row,.y=a->note_col};
        memcpy(n.label,a->note_text,len);
        if (i<h->count) {
            if (len) h->notes[i]=n;
            else h->notes[i]=h->notes[--h->count];
        } else if (i<chart_total(a)) {
            unsigned k=i-h->count;
            if (len) a->book.pins[k]=n;
            else a->book.pins[k]=a->book.pins[--a->book.note_count];
        } else if (len) {
            if (h->count<CHART_NOTES) h->notes[h->count++]=n;
            else if (a->profile!=PROFILE_ENHANCED || !book_pin(&a->book,n)) {
                snprintf(a->map_result,sizeof a->map_result,"NOTE STORAGE FULL");
                return;
            }
        }
    }
    if (window) SDL_StopTextInput(window);
    a->note_edit=false;
    a->map_result[0]=0;
}

static void draw_chart(App *a) {
    Chart c={a,a->classic_frame,320,400,a->game.palettes[a->palette],1,false};
    chart_paper(&c);
    ChartGrid g=chart_grid(a);
    int z=a->map_zoom;
    if (z!=CHART_FIT) c.zoom=z;
    chart_cells(&c,g,5,48,240,360,true);
    c.zoom=1;
    for (unsigned i=0;i<chart_total(a);++i) {
        const ChartNote *n=chart_at(a,i);
        if (n->level!=a->level) continue;
        SDL_Rect r=chart_rect(g,n->y,n->x);
        int x=r.x+r.w/2, y=r.y+r.h/2;
        int radius=z==CHART_FIT ? 1 : 2;
        for (int j=-radius;j<=radius;++j) {
            if (x>=5 && x<240 && y+j>=48 && y+j<360) c.pixels[(y+j)*320+x]=c.pal[0x1b];
            if (x+j>=5 && x+j<240 && y>=48 && y<360) c.pixels[y*320+x+j]=c.pal[0x1b];
        }
    }
    if (a->map_x!=(int)a->y || a->map_y!=(int)a->x || a->note_edit) {
        SDL_Rect r=chart_rect(g,a->note_edit ? a->note_col : a->map_x,
                                a->note_edit ? a->note_row : a->map_y);
        int x=r.x+r.w/2,y=r.y+r.h/2;
        int dx=r.w/2+1, dy=r.h/2+1;
        for (int j=-dy;j<=dy;++j) for (int k=-dx;k<=dx;++k)
            if ((abs(k)==dx || abs(j)==dy) && x+k>=5 && x+k<240 && y+j>=48 && y+j<360)
                c.pixels[(y+j)*320+x+k]=c.pal[0x1b];
    }
    chart_frame(&c);
    /* Keep world X and Y in the margins beside the north scroll.
       The chart cursor and note coordinates use transposed axes. */
    for (int axis=0;axis<2;++axis) {
        char label[24];
        snprintf(label,sizeof label,"%c  %d",axis ? 'Y':'X',(int)(axis ? a->y:a->x));
        int advance=0;
        for (const char *p=label;*p;++p) advance+=a->map_widths[(unsigned char)*p];
        int center=axis ? 189:55;
        int scale=advance<=40 && a->map_font.height<=12 ? 2:1;
        chart_label(&c,center-scale*advance/2,20-scale*(int)a->map_font.height/2,center+46,label,scale);
    }
    char title[128];
    chart_area(a,title);
    int width=0;
    for (const unsigned char *p=(const unsigned char *)title; *p; ++p)
        if (*p<128) width+=a->map_widths[*p];
    chart_text(&c,width<220 ? (244-width)/2 : 10,35,236,title);
    unsigned note=a->note_edit ? chart_note(a,a->note_col,a->note_row) : chart_note(a,a->map_x,a->map_y);
    ChartRoute route=chart_route(a,a->chart_hover_x,a->chart_hover_y);
    if (!route.kind) route=chart_route(a,a->map_y,a->map_x);
    if (a->note_edit) {
        char line[48];
        snprintf(line,sizeof line,"%s  %s_",*a->map_result?a->map_result:"TEXT",a->note_text);
        /* Scroll the edit line to keep the insertion point visible. */
        const char *visible=line;
        if (a->profile==PROFILE_ENHANCED) {
            int advance=0;
            for (const char *q=line;*q;++q) advance+=a->map_widths[(unsigned char)*q&127];
            while (*visible && advance+8>231) advance-=a->map_widths[(unsigned char)*visible++&127];
        }
        chart_text(&c,9,360,240,visible);
    } else if (!*a->map_result && note<chart_total(a))
        chart_text(&c,9,360,240,chart_at(a,note)->label);
    else if (!*a->map_result && route.kind) chart_route_caption(&c,route);
    else if (!strncmp(a->map_result,"Maps/",5)) chart_text(&c,8,360,240,a->map_result);
    else chart_text(&c,9,360,239,*a->map_result ? a->map_result : "CLICK TO EDIT   ARROWS PAN   P PRINT   M EXIT");
    if (a->profile!=PROFILE_ENHANCED) chart_text(&c,259,155,316,"NORTH UP");
    chart_text(&c,11,378,98,a->note_edit ? "SAVE" : "- / + ZOOM");
    if (a->note_edit && note<chart_total(a)) chart_text(&c,52,378,101,"REMOVE");
    chart_text(&c,165,378,233,a->note_edit ? "ESC CANCEL" : z==CHART_FIT ? "FIT" : z==1 ? "1X" : z==2 ? "2X" : "3X");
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
    Chart c={a,raw->pixels,w,h,a->game.palettes[a->palette],1,false};
    chart_paper(&c);
    ChartGrid g={(w-116-CHART_DX*(ymin+ymax+1))/2,(h+16-CHART_DY*(xmin+xmax+1))/2,CHART_UNIT};
    chart_cells(&c,g,8,24,w-112,h-8,false);
    chart_legend(&c,w-111,41,false);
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
    if (a->note_edit) { chart_edit(a,window,key); return; }
    a->chart_hover_x=a->chart_hover_y=-1;
    if (key==SDLK_T) { chart_begin_note(a,window,a->map_x,a->map_y); return; }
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
    else if ((key==SDLK_PLUS || key==SDLK_EQUALS || key==SDLK_KP_PLUS) && a->map_zoom<3)
        a->map_zoom=a->map_zoom==CHART_FIT ? 1 : a->map_zoom+1;
    else if (key==SDLK_MINUS || key==SDLK_KP_MINUS)
        a->map_zoom=a->map_zoom>1 ? a->map_zoom-1 : CHART_FIT;
    else if (key==SDLK_LEFT && a->map_x>0) --a->map_x;
    else if (key==SDLK_RIGHT && a->map_x+1<(int)a->map.height) ++a->map_x;
    else if (key==SDLK_UP && a->map_y>0) --a->map_y;
    else if (key==SDLK_DOWN && a->map_y+1<(int)a->map.width) ++a->map_y;
}

static void chart_click(App *a,SDL_Window *window,int x,int y) {
    if (a->note_edit) {
        if (y>=374 && y<392 && x>=48 && x<102 && chart_note(a,a->note_col,a->note_row)<chart_total(a)) {
            a->note_text[0]=0;
            chart_key(a,window,SDLK_RETURN);
        } else if ((x>=8 && x<48 && y>=374 && y<392) || (x>=256 && x<304 && y>=282 && y<307))
            chart_key(a,window,SDLK_RETURN);
        else if ((x>=160 && x<236 && y>=374 && y<392) || (x>=256 && x<304 && y>=366 && y<391))
            chart_key(a,window,SDLK_ESCAPE);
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
        ChartGrid g=chart_grid(a);
        if (x<g.x || y<g.y) return;
        /* Invert the rounded-down tile edges, including one-pixel tiles. */
        int col=((x-g.x+1)*CHART_UNIT-1)/(g.scale*CHART_DX);
        int row=((y-g.y+1)*CHART_UNIT-1)/(g.scale*CHART_DY);
        chart_begin_note(a,window,col,row);
    }
}

#include "men_render.h"
#include <math.h>

enum { W=256, H=256, CX=128, CY=128 };
static const double rad=0.017453292519943295;
static const double focal=166, vertical=167, eye=0.64, setback=0.29;

typedef struct {
    MenData *data;
    const uint8_t *init;
    uint64_t ticks;
    const MenMap *map;
} Views;
static int word(const uint8_t *p) { return (int16_t)(p[0]+256*p[1]); }

static const GdSprite *resolve(void *context,const GdPlacement *p,const SceneCamera *cam,
                               unsigned *rows,double *base,double *unit,double *scale) {
    Views *v=context;
    int slot=0;
    if (p->kind!=GD_PLACEMENT_KIND_COUNT) {
        slot=men_sprite_id(v->data,p);
        if (slot<0) return NULL;
    } else if (p->type_id>6) return NULL;

    double x=p->x_fixed/65536.,y=p->y_fixed/65536.;
    int angle=(int)lround(atan2(x-cam->x,cam->y-y)/(45*rad));
    unsigned view=(angle+8-p->raw[10])&7;
    int bottom=128;
    *rows=MEN_ROWS;
    *unit=1./192;
    *scale=1.5;
    if (p->kind==GD_PLACEMENT_KIND_COUNT) {
        const uint8_t *r=v->init+2316+7*p->type_id;
        slot=word(v->init+20)+word(r);
        if (r[4]==8) slot+=view;
        else if (r[5]) slot+=p->frame_offset%r[5];
    } else if (p->kind==GD_PLACEMENT_AUXILIARY && p->type_id<222) {
        const uint8_t *r=v->init+94+10*p->type_id;
        bottom=192+word(r+8);
        if (r[4]==2 || r[4]==4 || r[4]==8) slot+=view%r[4];
        if (r[4]==16) slot+=(view*2)%8;
        if (r[4]==1 && r[6]>1) slot+=(v->ticks/220)%r[6];
    } else if (p->kind==GD_PLACEMENT_NPC) {
        bottom=192;
        const uint8_t *r=men_game(v->data)->npc_definitions.bytes+4+88*p->type_id;
        /* +56 maps eight sectors to the available poses. Repeated special
           codes occur on enemies. Fall back to the first bank for those. */
        int pose=r[56+view];
        if (pose<r[27]) slot+=pose*r[26];
    }
    *base=(bottom-MEN_ROWS)*(*unit);
    return men_sprite(v->data,3,slot);
}

static void sky(Views *v,uint32_t *out,const uint32_t *pal,double degrees) {
    int sw,sh;
    const uint8_t *strip=men_image(v->data,8,9,&sw,&sh);
    for (int j=0;j<CY;j++) {
        for (int i=0;i<W;i++) out[j*320+i]=pal[strip && sw==8 && sh==128?strip[8*j+i%8]:0];
    }
    for (int i=1;i<33;i++) {
        const uint8_t *r=v->init+2511+i*8;
        int w,h,top=word(r+6);
        int x=CX+(int)(remainder(degrees-word(r+2),360)*W/90)-word(r+4)/2;
        if (x>=W || x+word(r+4)<=0 || !word(r+4)) continue;
        const uint8_t *p=men_image(v->data,8,9+word(r),&w,&h);
        if (!p) continue;
        for (int j=0;j<h && j+top<CY;j++) if (j+top>=0)
            for (int k=0;k<w;k++) if ((unsigned)(k+x)<W && p[j*w+k]!=254)
                out[(j+top)*320+x+k]=pal[p[j*w+k]];
    }
}

static void planes(MenData *d,const MenMap *m,const SceneCamera *c,uint32_t *out,
                   const uint32_t *pal,double dx,double dy) {
    const uint8_t *floor_tex=men_texture(d,m->floor,64), *roof=men_texture(d,m->ceiling,64);
    for (int j=0;j<H;j++) {
        bool ground=j>=CY;
        if (!ground && m->ceiling<0) continue;
        double ceiling=m->grid.upper_height ? 1 : 2;
        double depth=vertical*(ground?c->eye_height:ceiling-c->eye_height)/fabs(j+.5-CY);
        double step=depth/focal;
        double x=c->x+dx*depth+dy*(.5-CX)*step;
        double y=c->y+dy*depth-dx*(.5-CX)*step;
        for (int i=0;i<W;i++,x+=dy*step,y-=dx*step) {
            const uint8_t *tex=ground?floor_tex:roof;
            if (m->grid.plane_overrides && x>=0 && y>=0 && x<m->grid.width && y<m->grid.height) {
                int n=m->grid.plane_overrides[(int)y*m->grid.width+(int)x];
                if (ground && n>0) tex=men_texture(d,n-1,64);
                if (!ground && n<0) tex=men_texture(d,-n-1,64);
            }
            int u=(int)floor(x*64)&63, v=(int)floor(y*64)&63;
            out[j*320+i]=pal[tex?tex[v*64+u]:(ground?m->grid.floor_color:m->grid.sky_color)];
        }
    }
}

static void walls(MenData *d,const MenMap *m,const SceneCamera *c,uint32_t *out,
                  const uint32_t *pal,double dx,double dy,SceneOccluder *edges) {
    for (int i=0;i<W;i++) {
        double side=(i+.5-CX)/focal;
        double a=dx+side*dy,b=dy-side*dx;
        int sx=a>0?1:-1,sy=b>0?1:-1;
        double ax=1/fmax(1e-10,fabs(a)),ay=1/fmax(1e-10,fabs(b));
        int x=(int)floor(c->x),y=(int)floor(c->y);
        double tx=(sx>0?x+1-c->x:c->x-x)*ax,ty=(sy>0?y+1-c->y:c->y-y)*ay;
        edges[i]=(SceneOccluder){1000,0,H};
        for (int k=0;k<128;k++) {
            double depth,u;
            int face;
            if (tx<ty) {
                x+=sx; depth=tx; tx+=ax;
                face=sx>0?0:2;
                u=-sx*(c->y+b*depth);
            } else {
                y+=sy; depth=ty; ty+=ay;
                face=sy>0?3:1;
                u=sy*(c->x+a*depth);
            }
            if ((unsigned)x>=m->grid.width || (unsigned)y>=m->grid.height) break;
            int col=(int)floor(u*128)&127;
            int slot=men_wall(m,x,y,face,col>=64,0);
            if (slot<0 || depth<.01) continue;
            bool solid=false;
            double size=vertical/depth;
            for (int upper=0;upper<=(!m->grid.upper_height);upper++) {
                int id=upper?men_wall(m,x,y,face,col>=64,1):slot;
                const uint8_t *tex=men_texture(d,id,192);
                const GdSprite *overlay=tex?NULL:men_sprite(d,4,id);
                if (!tex && !overlay) continue;
                const GdSprite *panel=NULL;
                if (m->grid.cells[y*m->grid.width+x]&0x1000) {
                    const uint8_t *r=men_event(m,x,y,2);
                    if (!r) r=men_event(m,x,y,4);
                    /* CODE.2 C+291ec selects the face quadrant. */
                    if (r && r[14]==face && r[15]==2*!upper+(col>=64) && r[8]) {
                        int active=r[0]==2 && r[2]<50 && (m->switches&(1ULL<<r[2]));
                        panel=men_sprite(d,4,m->wall_base+word(r+8)+active);
                    }
                }
                double bottom=CY+(c->eye_height-upper)*size;
                int first=(int)fmax(0,ceil(bottom-size-.5)),end=(int)fmin(H,ceil(bottom-.5));
                for (int j=first;j<end;j++) {
                    int v=(int)((j+.5-bottom+size)*192/size);
                    if ((unsigned)v>=192) continue;
                    if (tex) out[j*320+i]=pal[tex[(col&63)*192+v]];
                    const GdSprite *layer=panel?panel:overlay;
                    if (layer) {
                        int pos=(col&63)-32+layer->anchor_x;
                        if ((unsigned)pos>=layer->width) continue;
                        unsigned index=layer->texels[v*layer->width+pos];
                        if (index) out[j*320+i]=pal[index&255];
                    }
                }
                if (tex) {
                    if (!upper) edges[i]=(SceneOccluder){depth,first,end};
                    else edges[i].top=first;
                    solid=true;
                }
            }
            if (solid) break;
        }
    }
}

void men_render(MenData *d,MenMap *map,SceneWorkspace *workspace,uint32_t *frame,
                double x,double y,double degrees,uint64_t ticks) {
    double yaw=(degrees+90)*rad, dx=cos(yaw),dy=sin(yaw);
    SceneCamera cam={.x=x-setback*dx,.y=y-setback*dy,.yaw=yaw,.focal=focal,.vertical_focal=vertical,
                     .width=W,.height=H,.eye_height=eye+(map->altitude-212)/212.};
    SceneOccluder edges[W];
    Views v={.data=d,.ticks=ticks,.map=map};
    size_t n;
    if (!men_file(d,"INIT",&v.init,&n) || n<2775) return;
    uint32_t *out=frame+5*320+32;
    const uint32_t *pal=men_game(d)->palettes[map->palette];
    /* The opening village is dark. DOS sky samples place the observed
       night ramp seven to eight indices below the unlit RES8 strip. */
    uint32_t night[256],cloud[256];
    uint16_t light[SCENE_LIGHT_MAX+1];
    if (map->level==0) {
        for (int i=0;i<256;i++) {
            night[i]=pal[(i-4)&255];
            cloud[i]=pal[(i-7)&255];
        }
        for (int i=0;i<=SCENE_LIGHT_MAX;i++) light[i]=0x0404;
        pal=night;
    }
    if (map->ceiling<0) sky(&v,out,map->level==0?cloud:pal,degrees);
    planes(d,map,&cam,out,pal,dx,dy);
    walls(d,map,&cam,out,pal,dx,dy,edges);
    static const Scene empty={0};
    workspace->resolve=resolve;
    workspace->reverse_lateral=true;
    workspace->context=&v;
    scene_draw_frame(&empty,map->level,&cam,out,320,edges,NULL,men_game(d),&map->grid,
                     map->palette,map->level==0?light:NULL,workspace,NULL);
    workspace->context=NULL;
}

/* C+21c4c anchors the bow and stern at the bottom edge.
   C+37624 projects each independently around the current heading. */
void men_boat(MenData *d,const MenMap *map,uint32_t *frame,double angle) {
    const uint32_t *pal=men_game(d)->palettes[map->palette];
    for (int end=0;end<2;end++) {
        int w,h;
        const uint8_t *image=men_image(d,0,41+end,&w,&h);
        if (!image || w<=0 || h<=0 || h>H) continue;
        int offset=(int)lround(remainder(180*end-angle,360)*W/72.);
        int left=(W-w)/2-offset;
        /* Both records start with transparent padding. Clip to the
           viewport so neither end can paint over the frame or HUD. */
        for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
            int index=image[y*w+x];
            if (index!=image[0] && (unsigned)(left+x)<W)
                frame[(5+H-h+y)*320+32+left+x]=pal[index];
        }
    }
}

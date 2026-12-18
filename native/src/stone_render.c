#include "stone.h"
#include "stone_talk.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static StoneImage *art(Stone *s,unsigned archive,unsigned id) {
    for (unsigned i=0;i<s->game.image_count;i++) {
        GdImageRef ref=s->game.images[i];
        if (ref.archive!=archive || ref.index!=id) continue;
        StoneImage *a=s->images+i;
        if (!a->pixels && !gd_decode_image(&s->game,i,&a->pixels,&a->width,&a->height)) return NULL;
        return a;
    }
    return NULL;
}

static void blit(Stone *s,unsigned bank,unsigned id,int x,int y,int key) {
    StoneImage *a=art(s,bank,id);
    if (!a || x<0 || y<0 || a->width+x>320 || a->height+y>400) return;
    for (unsigned j=0;j<a->height;j++) for (unsigned i=0;i<a->width;i++) {
        int c=a->pixels[j*a->width+i];
        if (c!=key) s->pixels[(y+j)*320+x+i]=s->game.palettes[2][c];
    }
}

static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }

/* +47845 builds the directional frame from INIT's seven-byte missile
   rows. Translate the three inspected entries into render-only scenery
   definitions so the existing billboard sorter handles wall and actor
   occlusion. The map loader and picker see only the ordinary definitions. */
static bool projectile_art(GameData *game,GdMedia *file) {
    uint8_t table[2+27*7],base[2];
    if (!gd_read_media(file,20,base,2) || !gd_read_media(file,2454,table,sizeof table)
        || word(table)!=27 || word(base)<game->scenery_sprite_base) return false;
    unsigned count=game->scenery_count;
    uint8_t *rows=realloc(game->scenery,(count+3)*10);
    if (!rows) return false;
    game->scenery=rows;
    const unsigned ids[]={0,1,24};
    for (unsigned j=0;j<3;j++) {
        const uint8_t *source=table+2+7*ids[j];
        unsigned resource=word(base)+word(source);
        if (source[4]!=(j==1 ? 1 : 8) || source[5]!=(j==1 ? 3 : 1)
            || resource+source[4]*source[5]>game->resources[3].count) return false;
        uint8_t *row=rows+10*(count+j);
        unsigned relative=resource-game->scenery_sprite_base;
        memset(row,0,10);
        row[0]=(uint8_t)relative;
        row[1]=(uint8_t)(relative>>8);
        row[4]=1; /* Select direction explicitly from the heading below. */
        row[5]=source[5];
    }
    return true;
}

bool stone_prepare(Stone *s) {
    s->images=calloc(s->game.image_count,sizeof *s->images);
    if (!s->images) return false;
    GdMedia file={0};
    uint8_t table[262];
    if (!gd_open_media(&s->game,"INIT",&file)) return false;
    bool ok=gd_read_media(&file,2645,table,sizeof table) && projectile_art(&s->game,&file);
    gd_close_media(&file);
    if (!ok || word(table)!=1 || word(table+4)!=33) return false;
    unsigned base=word(table+2);
    for (unsigned x=0;x<SP_SKY;x+=8) {
        StoneImage *a=art(s,8,base+(x/8)%4);
        if (!a || a->width!=8 || a->height!=141) return false;
        for (int y=0;y<141;y++) memcpy(s->sky+y*SP_SKY+x,a->pixels+8*y,8);
    }
    for (unsigned i=1;i<32;i++) {
        const uint8_t *r=table+6+8*i;
        StoneImage *a=art(s,8,base+word(r));
        if (!a) return false;
        int left=(int)lround((90.-word(r+2))*SP_SKY/360)-word(r+4)/2;
        for (unsigned y=0;y<a->height;y++) for (unsigned x=0;x<a->width;x++) {
            int v=(int)y+(int)word(r+6)-3;
            uint8_t c=a->pixels[a->width*y+x];
            if (v>=0 && v<145 && c!=254)
                s->sky[v*SP_SKY+(left+(int)x+SP_SKY*200)%SP_SKY]=c;
        }
    }
    return art(s,2,100) && art(s,2,99);
}

static StoneImage *texture(Stone *s,unsigned id) {
    if (id>=1373) return NULL;
    StoneImage *a=s->textures+id;
    if (a->width) return a->pixels ? a : NULL;
    if (gd_decode_texture(&s->game,id,&a->pixels,&a->width,&a->height)) return a;
    /* EH6 wall panels share the RES3 span encoding. Retain the gaps. */
    GdSprite panel={0};
    a->width=64;
    a->height=192;
    a->masked=true;
    if (!gd_stone_panel(&s->game,id,&panel)) return NULL;
    a->pixels=malloc(64*192);
    if (a->pixels) {
        memset(a->pixels,255,64*192);
        for (unsigned x=0;x<panel.width;x++) {
            int col=(int)x+32-panel.anchor_x;
            if (col<0 || col>=64) continue;
            for (unsigned y=0;y<panel.rows && y<192;y++) {
                uint16_t c=panel.texels[y*panel.width+x];
                if (c) a->pixels[col*192+y]=(uint8_t)c;
            }
        }
    }
    free(panel.texels);
    return a->pixels ? a : NULL;
}

/* One 192-row panel uses the same vertical unit as the 192-row
   actor canvas. The tent ceiling and wall tops must meet. */
static const double panel_height=192./256;

static void planes(Stone *s,double dx,double dy) {
    const SceneCamera *c=&s->camera;
    StoneImage *flooring=texture(s,gd_plane_resource(&s->game,s->map.floor_slot));
    StoneImage *ceiling=(s->state.level==12 || s->state.level==38) ? NULL : texture(s,gd_plane_resource(&s->game,s->map.ceiling_slot));
    int offset=(int)lround(s->state.heading*SP_SKY/360)+SP_SKY-128;
    const uint32_t *palette=s->game.palettes[2];
    for (int row=0;row<256;row++) {
        uint32_t *out=s->pixels+320*(row+4)+32;
        bool upper=row<128;
        StoneImage *a=upper ? ceiling : flooring;
        if (upper && !ceiling) {
            for (int x=0;x<256;x++) out[x]=palette[s->sky[row*SP_SKY+(x+offset)%SP_SKY]];
            continue;
        }
        double height=upper ? panel_height-c->eye_height : c->eye_height;
        double depth=c->vertical_focal*height/fabs(row-127.5);
        double step=depth/c->focal;
        double u=c->x+depth*dx-127.5*dy*step,v=c->y+depth*dy+127.5*dx*step;
        for (int x=0;x<256;x++,u+=dy*step,v-=dx*step) {
            unsigned index=s->map.floor_color;
            if (a && a->height==64) {
                unsigned i=(unsigned)(int)floor(u*128)&63,j=(unsigned)(int)floor(v*128)&63;
                index=a->pixels[64*i+j];
            }
            out[x]=palette[index];
        }
    }
}

/* The original map stores two horizontal panels per face and a possible
   second tier. Cast in the map basis, where north is -X and east is +Y. */
static void column(Stone *s,int col,double rx,double ry) {
    SceneCamera *c=&s->camera;
    int x=(int)floor(c->x),y=(int)floor(c->y);
    int sx=rx<0 ? -1 : 1,sy=ry<0 ? -1 : 1;
    double ddx=fabs(rx)<1e-10 ? 1e20 : fabs(1/rx);
    double ddy=fabs(ry)<1e-10 ? 1e20 : fabs(1/ry);
    double nx=(sx>0 ? x+1-c->x : c->x-x)*ddx;
    double ny=(sy>0 ? y+1-c->y : c->y-y)*ddy;
    s->walls[col]=(SceneOccluder){1e20,0,0};
    for (int i=0;i<256;i++) {
        int side=nx>=ny;
        double distance=side ? ny : nx;
        if (side) { y+=sy; ny+=ddy; } else { x+=sx; nx+=ddx; }
        if (distance>10.5) break;
        if (x<0 || y<0 || x>=(int)s->map.width || y>=(int)s->map.height) break;
        unsigned material=s->map.cells[y*s->map.width+x];
        if (stone_controls(s->state.level)) {
            int door=gd_door_index(&s->map,x,y);
            if (door>=0 && !s->map.doors[door].initial_closedness) continue;
        }
        unsigned mat=material&63;
        if (!mat || mat==63 || distance<.001) continue;
        int face=side ? (sy>0 ? 1 : 3) : (sx>0 ? 0 : 2);
        const uint8_t *event=stone_controls(s->state.level) && (material&0x1000) ? stone_plate(s,x,y,face) : NULL;
        double u=side ? c->x+distance*rx : c->y+distance*ry;
        u-=floor(u);
        if (face==0 || face==3) u=1-u;
        unsigned column=(unsigned)fmin(127,u*128);
        double scale=c->vertical_focal/distance,base=128+scale*c->eye_height;
        int upper=stone_upper(&s->map,x,y);
        int top=(int)fmax(0,floor(base-(upper+1)*panel_height*scale));
        int bottom=(int)fmin(256,ceil(base));
        s->walls[col]=(SceneOccluder){distance,top,bottom};
        for (int tier=0;tier<=upper;tier++) {
            unsigned id=stone_texture(&s->map,x,y,face,column/64,tier);
            StoneImage *a=texture(s,id);
            if (!a || a->height!=192) continue;
            StoneImage *overlay=NULL;
            if (event && !tier && event[15]==column/64+2) {
                const uint8_t *level;
                size_t size;
                if (!gd_entry(&s->game.levels,s->state.level,&level,&size) || size<=2094 || level[2094]>=11) continue;
                unsigned bank=s->game.stone_banks[level[2094]];
                uint64_t switches=s->state.level==30 ? s->state.royal_switches : stone_buttons(&s->state);
                unsigned down=event[0]==2 && (switches&(UINT64_C(1)<<event[2]));
                overlay=texture(s,bank+word(event+8)+down);
            }
            for (int row=top;row<bottom;row++) {
                double level=(base-row-.5)/scale-panel_height*tier;
                if (level<0 || level>=panel_height) continue;
                unsigned v=191-(unsigned)(level*256);
                uint8_t index=a->pixels[(column%64)*192+v];
                if (overlay && overlay->height==192) {
                    unsigned c=overlay->pixels[(column%64)*192+v];
                    if (c!=255) index=c;
                }
                if (index!=255 || !a->masked) s->pixels[(row+4)*320+32+col]=s->game.palettes[2][index];
            }
        }
        break;
    }
}

static void draw_actors(Stone *s,Uint64 tick) {
    GdMap view=s->map;
    GdPlacement visible[SP_MAX_ITEMS+SP_BOLTS];
    unsigned count=s->game.scenery_count;
    if (((s->state.level>=13 && s->state.level<=16) || s->state.level==30) && view.placement_count<=SP_MAX_ITEMS)
        for (unsigned i=0;i<SP_BOLTS;i++) {
            const StoneBolt *b=s->state.bolts+i;
            if (!b->type) continue;
            if (view.placements!=visible) {
                memcpy(visible,view.placements,view.placement_count*sizeof *visible);
                view.placements=visible;
                s->game.scenery_count=count+3;
            }
            unsigned j=b->type==256 ? 0 : b->type==1 ? 1 : 2;
            unsigned pose=j==1 ? (unsigned)((tick/55)%3)
                : (unsigned)((b->angle+360+180+22-s->state.heading)/45)%8;
            visible[view.placement_count++]=(GdPlacement){
                .kind=GD_PLACEMENT_AUXILIARY,.type_id=(uint16_t)(count+j),
                .frame_offset=(uint16_t)pose,.x_fixed=b->x,.y_fixed=b->y,.in_bounds=true};
        }
    scene_draw_frame(&s->scene,s->state.level,&s->camera,s->pixels+4*320+32,320,
        s->walls,NULL,&s->game,&view,2,NULL,&s->workspace,NULL);
    s->game.scenery_count=count;
}

static void world(Stone *s) {
    double yaw=SP_PI-s->state.heading*SP_PI/180;
    double dx=cos(yaw),dy=sin(yaw);
    s->camera=(SceneCamera){.x=s->state.x-.32*dx,.y=s->state.y-.32*dy,
        .yaw=yaw,.focal=175,.vertical_focal=270,.width=256,.height=256,.eye_height=.42};
    /* INIT stride 10 supplies the number of views and animation poses.
       Only animate confirmed banks. Playback cadence is provisional. */
    Uint64 tick=SDL_GetTicks();
    for (unsigned i=0;i<s->map.placement_count;i++) {
        GdPlacement *p=&s->map.placements[i];
        if (p->kind==GD_PLACEMENT_AUXILIARY && p->type_id==165)
            p->frame_offset=(uint16_t)((tick/140)%4);
        if (p->kind==GD_PLACEMENT_NPC && p->type_id>=98 && p->type_id<=106)
            p->frame_offset=stone_can_see_watchers(&s->state) ? 3 : 0;
        if (p->kind==GD_PLACEMENT_NPC && i<stone_actor_count(s->state.level)
            && stone_actors(&s->state)[i].active && !p->hidden) {
            unsigned frame=stone_actors(&s->state)[i].frame;
            unsigned poses=p->type_id==13 ? 3 : 4;
            p->frame_offset=frame ? frame-(poses==4 ? 0 : frame>=32 ? 2 : 6) : 6*((tick/240)%poses);
        } else if (p->kind==GD_PLACEMENT_NPC && (p->type_id==12 || p->type_id==50))
            p->frame_offset=(uint16_t)(6*((tick/(p->type_id==12 ? 160 : 430))%4));
    }
    planes(s,dx,dy);
    for (int x=0;x<256;x++) {
        double u=(x-127.5)/s->camera.focal;
        column(s,x,dx+dy*u,dy-dx*u);
    }
    draw_actors(s,tick);
}

static void box(Stone *s,int x,int y,int w,int h,uint32_t color) {
    if (x<0 || x+w>320 || y<0 || y+h>400) return;
    for (int j=0;j<h;j++) for (int i=0;i<w;i++) s->pixels[(y+j)*320+x+i]=color;
}

static void label(Stone *s,const char *text,int x,int y) {
    uint8_t *font,widths[128],key;
    unsigned w,h;
    if (!gd_decode_font(&s->game,0,&font,widths,&w,&h,&key)) return;
    while (*text && x+8<=320) {
        unsigned ch=(uint8_t)*text++&127;
        for (unsigned j=0;j<h;j++) for (unsigned i=0;i<w;i++) {
            uint8_t v=font[(ch*h+j)*w+i];
            if (v!=key && x+i<320 && y+j<400) s->pixels[(y+j)*320+x+i]=s->game.palettes[2][v];
        }
        x+=widths[ch];
    }
    free(font);
}

static void item(Stone *s,unsigned id,int x,int y) {
    if (id>=s->game.object_definitions.count) return;
    unsigned icon=s->game.object_definitions.bytes[4+65*id+45];
    if (id==38) blit(s,2,15,x-4,y-4,254);
    else if (icon<=254) blit(s,1,icon,x,y,254);
}

static void portrait(Stone *s,unsigned slot,int x,int y) {
    blit(s,1,s->state.party[slot].portrait,x,y,-1);
    if (!(s->state.invisible&(1u<<slot))) return;
    for (int j=y;j<y+80;j++) for (int k=x;k<x+48;k++) {
        uint32_t *p=s->pixels+320*j+k;
        *p=0xff000000u|((*p&0xfefefeu)>>1);
    }
}

static void hud(Stone *s) {
    /* RES2 has several HUD sets at stride 32. The DOS well capture
       identifies set 164 by its figures on both sides of the viewport. */
    unsigned level=s->state.level;
    /* The DOS Set entrance uses the same figures as the well. */
    unsigned bank=(level==12 || level==13) ? 196 : (level==0 || (level>=14 && level<=16)) ? 164 : 100;
    blit(s,2,bank,0,0,-1);
    blit(s,2,bank+3,4,312,-1);
    blit(s,2,bank+3,268,312,-1);
    for (int i=0;i<2;i++) {
        StoneHero *h=s->state.party+i;
        int x=i ? 215 : 57;
        portrait(s,i,x,301);
        if (s->state.party[i].blind) label(s,"BLIND",x,381);
        else if (s->state.affliction[i]) label(s,"POISON",x,381);
        for (int j=0;j<2;j++) {
            int left=x+j*32;
            unsigned wait=s->state.cooldown[i*2+j];
            if (wait) {
                box(s,left,265,16,32,0xff100804);
                box(s,left,297-(int)fmin(32,(wait+1)/2),16,1,0xffffa000);
            } else if (h->hp) item(s,h->items[14+j],left,265);
        }
        int hp=(int)(80*h->hp/h->maximum);
        box(s,x+44,381-hp,3,hp,0xffffbd18);
        int water=(int)(80*fmin(48,h->water)/48);
        box(s,x+40,381-water,2,water,0xff55cedf);
    }
    StoneHero *guest=s->state.party+2;
    if (guest->maximum) {
        portrait(s,2,4,312);
        int hp=(int)(80*guest->hp/guest->maximum);
        box(s,48,392-hp,3,hp,0xffffbd18);
    }
    StoneImage *a=art(s,2,bank-1);
    int start=71+(int)lround(s->state.heading*192/360);
    if (a && a->width==192 && a->height==14)
        for (int y=0;y<14;y++) for (int x=0;x<42;x++)
            s->pixels[(266+y)*320+139+x]=s->game.palettes[2][a->pixels[y*192+(start+x)%192]];
}

static void show_map(Stone *s) {
    StoneImage *paper=art(s,0,134);
    if (!paper || paper->width!=96 || paper->height!=200) return;
    for (int y=0;y<400;y++) for (int x=0;x<320;x++)
        s->pixels[y*320+x]=s->game.palettes[2][paper->pixels[(y%200)*96+x%96]];
    blit(s,0,113,244,20,-1);
    blit(s,0,116,240,0,254);
    blit(s,0,115,260,307,254);
    StoneImage *arrows=art(s,0,123);
    if (arrows && arrows->width==40 && arrows->height==54)
        for (int j=0;j<54;j++) for (int i=0;i<40;i++) {
            int y=j<27 ? 373+j : j-27;
            uint8_t v=arrows->pixels[j*40+i];
            if (v!=254) s->pixels[y*320+104+i]=s->game.palettes[2][v];
        }
    blit(s,0,124,0,162,254);
    blit(s,0,125,228,162,254);
    box(s,0,0,244,2,0xffd49b44);
    box(s,0,398,244,2,0xffd49b44);
    box(s,0,0,2,400,0xffd49b44);
    box(s,242,0,2,400,0xffd49b44);
    const char *names[]={"WALL","DOOR","OBJECT","THE PARTY"};
    const uint32_t colors[]={0xff20130b,0xff5ebfb6,0xffc7aa56,0xfffcf4da};
    for (int i=0;i<4;i++) {
        box(s,247,30+17*i,4,7,colors[i]);
        label(s,names[i],256,28+17*i);
    }
    for (int i=-21;i<=23;i++) for (int j=-23;j<=22;j++) {
        int x=(int)s->state.x+i+s->pan_x,y=(int)s->state.y+j+s->pan_y;
        if (x<0 || x>=(int)s->map.width || y<0 || y>=(int)s->map.height) continue;
        if (!(s->state.seen[s->state.level][32*x+y/8] & (1u<<(y%8)))) continue;
        int px=121+5*j,py=198+8*i;
        box(s,px,py,5,8,colors[0]);
        if (stone_walkable(&s->map,x,y)) box(s,px,py,4,7,0xff925539);
        if (gd_door_index(&s->map,x,y)>=0) box(s,px,py,4,7,colors[1]);
    }
    for (unsigned i=0;i<s->map.placement_count;i++) {
        const GdPlacement *p=s->map.placements+i;
        int x=p->x_fixed>>16,y=p->y_fixed>>16;
        if (!p->in_bounds || p->hidden || p->kind!=GD_PLACEMENT_OBJECT ||
            !(s->state.seen[s->state.level][32*x+y/8] & (1u<<(y%8)))) continue;
        int px=121+5*(y-(int)s->state.y-s->pan_y),py=198+8*(x-(int)s->state.x-s->pan_x);
        if (px>=5 && px<237 && py>=30 && py<389) box(s,px,py,3,4,colors[2]);
    }
    int px=121-5*s->pan_y,py=198-8*s->pan_x;
    if (px>=5 && px<237 && py>=30 && py<389) {
        box(s,px,py,4,6,colors[3]);
        double a=s->state.heading*SP_PI/180;
        box(s,px+1+(int)(sin(a)*5),py+2-(int)(cos(a)*7),2,3,0xffffcc39);
    }
    char name[128];
    if (gd_text(&s->game,1163+s->state.level,name,sizeof name)) label(s,name,68,38);
}

static void show_pack(Stone *s) {
    blit(s,2,3,0,0,-1);
    blit(s,2,3,240,0,-1);
    for (int n=0;n<(s->state.party[2].maximum ? 3 : 2);n++) {
        StoneHero *h=s->state.party+n;
        int x=n==2 ? 0 : 80+80*n;
        blit(s,2,0,x,0,-1);
        blit(s,1,h->portrait,x+2,16,-1);
        blit(s,2,5,x+55,16,254);
        StoneImage *status=art(s,2,6);
        if (status && status->width==16 && status->height==120)
            for (int j=0;j<24;j++) for (int k=0;k<16;k++) {
                uint8_t c=status->pixels[16*j+k];
                if (c!=254) s->pixels[(16+j)*320+x+66+k]=s->game.palettes[2][c];
            }
        label(s,h->name,x+10,2);
        blit(s,2,11+h->sex,x,100,254);
        if (h->items[17]==142 || h->items[17]==144) item(s,h->items[17],x+32,117);
        unsigned armor=h->items[16];
        if (armor<s->game.object_definitions.count) {
            unsigned icon=s->game.object_definitions.bytes[4+armor*65+45];
            blit(s,1,s->game.equipment_art_base+icon,x+1,100,254);
        }
        for (int hand=0;hand<2;hand++) {
            unsigned id=h->items[14+hand];
            if (id>=s->game.object_definitions.count) continue;
            unsigned icon=s->game.object_definitions.bytes[4+id*65+45];
            blit(s,1,s->game.equipment_art_base+icon,x+(hand ? 44 : 2),104,254);
        }
        for (int i=0;i<12;i++)
            item(s,h->items[i],x+4+18*(i%4),297+(i/4)*34);
    }
    if (s->selected>=0 && s->selected<12) {
        unsigned id=s->state.party[s->inventory].items[s->selected];
        if (id<s->game.object_definitions.count) {
            char str[33]={0};
            memcpy(str,s->game.object_definitions.bytes+4+65*id,32);
            box(s,75,94,170,16,0xff004443);
            label(s,str,82,96);
        }
    }
}

static void centered(Stone *s,const char *text,int cx,int y,bool dark) {
    uint8_t *font,width[128],key;
    unsigned w,h;
    if (!gd_decode_font(&s->game,dark ? 1 : 0,&font,width,&w,&h,&key)) return;
    int x=cx;
    unsigned length=0;
    for (const char *p=text;*p;p++) length+=width[(unsigned char)*p&127];
    x-=(int)length/2;
    while (*text) {
        unsigned ch=(uint8_t)*text++&127;
        for (unsigned j=0;j<h;j++) for (unsigned i=0;i<w;i++) {
            uint8_t v=font[(ch*h+j)*w+i];
            if (v!=key && x+i<320 && y+j<400)
                s->pixels[(y+j)*320+x+i]=dark ? 0xff140b08 : s->game.palettes[2][v];
        }
        x+=width[ch];
    }
    free(font);
}

static void card(Stone *s,int x,int y,const char *text) {
    blit(s,7,26,x,y,254);
    int top=y+55;
    for (const char *p=text;*p;p++) if (*p==' ') top-=6;
    while (*text) {
        char part[24];
        int n=0;
        while (*text && *text!=' ' && n<22) part[n++]=*text++;
        part[n]=0;
        centered(s,part,x+24,top,true);
        top+=12;
        if (*text==' ') text++;
    }
}

static void attributes(Stone *s,StoneHero *h,int x,int y) {
    blit(s,7,20,x,y,254);
    for (unsigned i=0;i<10;i++) {
        char row[36],key[12];
        unsigned value=i<6 ? h->stats[i] : i==6 ? h->age : i==7 ? 10 : i==8 ? h->levels[0] : h->hp;
        if (!gd_text(&s->game,i==9 ? 62 : 52+i,key,sizeof key)) continue;
        snprintf(row,sizeof row,"%s  %u",key,value);
        centered(s,row,x+24,y+3+i*11+(i>=6 ? 6 : 0),true);
    }
}

static void creation(Stone *s) {
    const StoneCreation *c=&s->create;
    StoneHero *h=s->state.party+c->slot;
    StoneStep step=c->step;
    blit(s,7,24,0,0,-1);
    blit(s,7,25,0,200,-1);
    if (step==FORESEE) {
        for (int j=0;j<2;j++) {
            StoneHero *hero=s->state.party+j;
            int x=109+53*j;
            if (c->ready[j]) {
                blit(s,7,20,x,91,254);
                blit(s,1,hero->portrait,x,112,-1);
                char shortname[8];
                snprintf(shortname,sizeof shortname,"%.7s",hero->name);
                centered(s,shortname,x+24,94,true);
            } else card(s,x,91,"FORESEE THIS CHAR.");
        }
        card(s,268,276,c->ready[0] && c->ready[1] ? "WATCH THE FUTURE" : "QUIT");
        return;
    }
    char prompt[64];
    if (gd_text(&s->game,43+step-SEX+(step>=KEEP),prompt,sizeof prompt)) centered(s,prompt,160,4,false);
    if (step>SEX) blit(s,7,12+h->sex,3,276,254);
    if (step>RACE) blit(s,7,h->race,56,276,254);
    if (step==CLASS) {
        for (int j=0;j<2;j++) if (h->classes[j]<6) blit(s,7,6+h->classes[j],109+53*j,276,254);
        if (h->classes[0]!=255) card(s,215,276,"DONE");
    }
    if (step>CLASS) {
        blit(s,7,6+h->classes[0],109,276,254);
        if (h->classes[1]<6) {
            char names[48]={0};
            for (int j=0;j<3 && h->classes[j]<6;j++) {
                char name[14];
                if (gd_text(&s->game,26+h->classes[j],name,sizeof name)) {
                    if (j) strcat(names," / ");
                    strcat(names,name);
                }
            }
            centered(s,names,160,259,false);
        }
    }
    if (step>ALIGN) blit(s,7,14+h->alignment,162,276,254);
    if (step>FACE) {
        blit(s,7,20,215,276,254);
        blit(s,1,h->portrait,215,297,-1);
    }
    static const char *const back[]={"","","NEW HERO","REVIEW SEX","REVIEW RACE","REVIEW CLASS",
                                     "REVIEW ALIGN.","REVIEW FACE"};
    if (step<=ROLL) card(s,268,276,step==CLASS && h->classes[0]!=255 ? "RESTART CLASS" : back[step]);
    else attributes(s,h,268,276);
    if (step==SEX) {
        blit(s,7,12,109,91,254);
        blit(s,7,13,162,91,254);
    } else if (step<=FACE) {
        static const int top[]={13,67,91,91,67,13};
        for (int i=0;i<6;i++) {
            int x=3+53*i,y=top[i];
            if (!stone_available(s,i)) blit(s,7,21,x,y,254);
            else if (step==FACE) {
                blit(s,7,20,x,y,254);
                blit(s,1,s->game.portrait_base+h->sex*72+c->page*6+i,x,y+21,-1);
            } else blit(s,7,i+(step==RACE ? 0 : step==CLASS ? 6 : 14),x,y,254);
        }
        if (step==FACE) card(s,215,276,"MORE");
    } else if (step==ROLL) {
        blit(s,7,22,83,91,254);
        attributes(s,h,136,91);
        card(s,189,91,"ACCEPT");
        centered(s,"CLICK ATTRIBUTE CARD TO ACCEPT",160,227,false);
    } else if (step==KEEP) {
        card(s,109,91,"KEEP");
        card(s,162,91,"DELETE");
    } else {
        blit(s,7,20,136,91,254);
        blit(s,1,h->portrait,136,112,-1);
        centered(s,h->name,160,222,false);
        centered(s,"ENTER TO CONFIRM",160,245,false);
    }
}

/* CODE.2 +38a52..38a9c selects the scroll. +2faf9 uses COLORS
   slot 65 plus the RES9 index. Hold the decoded page in the framebuffer. */
bool stone_read(Stone *s,unsigned id) {
    unsigned index=id==211 ? 28 : id==513 ? 12 : id==514 ? 13 : 0;
    uint8_t *pixels;
    if (!index || 65+index>=s->game.palette_count || !gd_stone_handout(&s->game,index,&pixels)) return false;
    /* DOS capture rounds VGA channels to nearest. The shared palette
       reader truncates, but its high six bits preserve the source value. */
    uint32_t colors[256];
    for (unsigned i=0;i<256;i++) {
        uint32_t rgb=s->game.palettes[65+index][i];
        colors[i]=0xff000000u;
        for (unsigned shift=0;shift<24;shift+=8) {
            unsigned channel=(rgb>>(shift+2))&63;
            colors[i]|=((channel*255+31)/63)<<shift;
        }
    }
    for (unsigned i=0;i<320*400;i++) s->pixels[i]=colors[pixels[i]];
    free(pixels);
    s->handout=index;
    return true;
}

void stone_render(Stone *s) {
    if (s->handout) return;
    if (s->create.step) {creation(s);return;}
    if (s->state.village.npc && s->state.village.npc<85) {
        stone_village_draw(s);
        if (SDL_GetTicks()<s->until) centered(s,s->message,160,386,false);
        return;
    }
    if (s->state.woman) {
        stone_lost_draw(s);
        if (SDL_GetTicks()<s->until) centered(s,s->message,160,386,false);
        return;
    }
    if (s->state.seer>=373 && s->state.seer<=380) {
        Uint64 now=SDL_GetTicks();
        unsigned step=s->drawing && now>s->drawing ? (unsigned)((now-s->drawing)/120) : 0;
        if (step>=42) s->drawing=0;
        stone_seer_draw(&s->game,s->pixels,s->drawing ? 378 : s->state.seer,
                        s->state.party[0].name,s->state.party[1].name,
                        s->state.party[0].portrait,s->state.party[1].portrait);
        if (s->drawing && !stone_drawing(&s->game,s->pixels,step)) s->drawing=0;
        return;
    }
    hud(s);
    if (s->automap) show_map(s);
    else if (s->inventory>=0) {
        show_pack(s);
        if (s->sack_open) {
            label(s,"SACK",248,169);
            for (unsigned i=0;i<8;i++) {
                int x=242+19*(i%4),y=189+34*(i/4);
                box(s,x,y,18,33,0xff412719);
                box(s,x+1,y+1,16,31,0xff130b04);
                if (!(s->state.sack_taken&(1u<<i))) item(s,s->supplies[i],x+1,y+1);
            }
        }
        const StoneHero *h=s->state.party+s->inventory;
        char line[48];
        snprintf(line,sizeof line,"HP %u/%u",h->hp,h->maximum);
        label(s,line,244,40);
        if (h->race!=10) {
            snprintf(line,sizeof line,"WATER %u",h->water);
            label(s,line,244,58);
        }
        for (int i=0;i<3 && h->classes[i]<6;i++) {
            snprintf(line,sizeof line,"XP %u",h->xp[i]);
            if (h->race!=6) label(s,line,244,76+18*i);
        }
    }
    else {
        world(s);
        if (stone_heat(s)) {
            for (int y=4;y<260;y++) for (int x=32;x<288;x++) {
                uint32_t *p=s->pixels+320*y+x;
                *p=0xff000000u|((*p&0xfefefeu)>>1)|0x800000;
            }
        }
        if (s->state.village.npc>=85) stone_village_draw(s);
        if (s->state.line) stone_talk_draw(&s->game,s->pixels,s->state.line,s->state.party[s->state.speaker].portrait);
    }
    if (s->state.held!=65535 && !s->automap)
        item(s,s->state.held,s->cursor_x>304 ? 304 : s->cursor_x,s->cursor_y>368 ? 368 : s->cursor_y);
    if (!s->state.party[0].hp && !s->state.party[1].hp) {
        box(s,42,110,236,36,0xff170904);
        label(s,"YOUR PARTY HAS FALLEN",99,116);
        label(s,"F9 TO RESTORE",115,130);
    } else if (s->scroll_item) {
        box(s,48,384,224,16,0xff170904);
        centered(s,"SELECT PORTRAIT",160,386,false);
    } else if (SDL_GetTicks()<s->until && s->inventory<0 && !s->state.line) {
        box(s,58,385,204,14,0xff170904);
        centered(s,s->message,160,386,false);
    }
}

void stone_close(Stone *s) {
    stone_silence(s->voice);
    stone_score_stop(s->score);
    gd_free_map(&s->map);
    for (unsigned i=0;i<1373;i++) free(s->textures[i].pixels);
    if (s->images) for (unsigned i=0;i<s->game.image_count;i++) free(s->images[i].pixels);
    free(s->create.image);
    free(s->images);
    free(s->workspace.storage);
    gd_close(&s->game);
}

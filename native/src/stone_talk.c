#include "stone_talk.h"
#include "stone.h"

#include <stdlib.h>
#include <string.h>

/* Geometry from DOS arrival. The 8x16 tiles in RES2/16 form a 13-column
   atlas stored one tile after another. Rows 0..4 include both halves of
   the side ornament and the top and bottom scarabs. */
enum { LINE = 12, LIMIT = 144, MAX_LINES = 15 };

typedef struct {
    uint32_t *screen;
    const uint32_t *palette;
    uint8_t *tiles, *font, sizes[128], key;
} Panel;

static uint8_t *image(GameData *g, unsigned archive, unsigned slot, unsigned w, unsigned h) {
    for (unsigned i = 0; i < g->image_count; ++i) {
        const GdImageRef *r = g->images+i;
        if (r->archive == archive && r->index == slot && r->width == w && r->height*r->count == h) {
            uint8_t *p;
            return gd_decode_image(g, i, &p, &w, &h) ? p : NULL;
        }
    }
    return NULL;
}

static void stamp(Panel *p, const uint8_t *src, unsigned x, unsigned y,
                  unsigned w, unsigned h, unsigned key) {
    for (unsigned j = 0; j < h; ++j)
        for (unsigned i = 0; i < w; ++i) {
            unsigned index = *src++;
            if (index != key) p->screen[(y+j)*320+x+i] = p->palette[index];
        }
}

static void tile(Panel *p, unsigned id, unsigned x, unsigned y) {
    stamp(p, p->tiles+128*id, x, y, 8, 16, 254);
}

static void border(Panel *p, unsigned bottom) {
    /* DOS varies the teal fill. Keep variation stable across redraws. */
    unsigned seed = 1;
    for (unsigned y = 32; y < bottom+16; y += 16) {
        unsigned ty = y > bottom-16 ? bottom-16 : y;
        for (unsigned x = 80; x < 240; x += 8) {
            seed = seed*1664525u+1013904223u;
            tile(p, (seed >> 16)&3, x, ty);
        }
        tile(p, 5, 72, ty);
        tile(p, 6, 240, ty);
        if (ty == bottom-16) break;
    }
    for (unsigned x = 80; x < 240; x += 8) {
        tile(p, 40, x, 16);
        tile(p, x%16 ? 14 : 27, x, bottom);
    }
    tile(p, 13, 72, 16);
    tile(p, 26, 240, 16);
    tile(p, 39, 72, bottom);
    tile(p, 52, 240, bottom);
    for (unsigned i = 0; i < 5; ++i) {
        tile(p, 15+i, 140+i*8, 0);
        tile(p, 28+i, 140+i*8, 16);
        tile(p, 41+i, 140+i*8, bottom);
        tile(p, 54+i, 140+i*8, bottom+16);
        for (unsigned j = 0; j < 3; ++j) {
            unsigned y = (bottom+32)/2-40+16*i;
            tile(p, 7+13*i+j, 56+8*j, y);
            tile(p, 10+13*i+j, 240+8*j, y);
        }
    }
}

typedef struct {
    const char *start, *end;
    unsigned width;
} Row;

static unsigned wrap(Panel *p, const char *s, Row *rows, unsigned capacity, unsigned limit) {
    unsigned n = 0;
    while (*s) {
        while (*s == ' ') ++s;
        if (!*s) break;
        if (n == capacity) return 0;
        Row row = {.start=s};
        unsigned width = 0;
        while (*s) {
            unsigned c = (unsigned char)*s;
            if (c >= 128 || !p->sizes[c]) return 0;
            width += p->sizes[c];
            if (width > limit) break;
            ++s;
            if (!*s || *s == ' ') {
                row.end = s;
                row.width = width;
            }
        }
        if (!row.end) return 0;
        rows[n++] = row;
        s = row.end;
    }
    return n;
}

static void print_rows(Panel *p, const Row *rows, unsigned count, unsigned center, unsigned left, unsigned top, unsigned step) {
    for (unsigned i = 0; i < count; ++i) {
        unsigned x = center ? center-(rows[i].width+1)/2 : left;
        for (const char *s = rows[i].start; s < rows[i].end; ++s) {
            unsigned c = (unsigned char)*s;
            stamp(p, p->font+c*8*LINE, x, top+step*i, 8, LINE, p->key);
            x += p->sizes[c];
        }
    }
}

static bool plural(char *text);

bool stone_talk_draw(GameData *game, uint32_t *pixels, unsigned text_id, unsigned portrait_resource) {
    Panel p = {.screen=pixels, .palette=game->palettes[2]};
    unsigned w, h;
    char text[1024];
    if (!gd_text(game, text_id, text, sizeof text) || !plural(text)
        || !gd_decode_font(game, 0, &p.font, p.sizes, &w, &h, &p.key)) return false;
    Row rows[MAX_LINES];
    unsigned count = wrap(&p, text, rows, MAX_LINES, LIMIT);
    uint8_t *portrait = image(game, 1, portrait_resource, 48, 80);
    p.tiles = image(game, 2, 16, 8, 1040);
    bool ok = count && portrait && p.tiles && w == 8 && h == LINE;
    if (ok) {
        border(&p, 138+LINE*count);
        stamp(&p, portrait, 136, 36, 48, 80, 256);
        print_rows(&p, rows, count, 160, 0, 126, LINE);
    }
    free(p.tiles);
    free(p.font);
    free(portrait);
    return ok;
}

/* Only the initial, no-helm path is understood. Like dialogue.c, script
   targets index the words AFTER the count. Here op 19 has its target
   first and op 38 supplies the text offset. Fail closed on other branches. */
typedef struct {
    unsigned id[8], count;
} Exchange;

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1]<<8; }

static bool seer_script(GameData *g, Exchange *e) {
    const uint8_t *data;
    size_t size;
    if (!gd_entry(&g->dialogue_archive, g->dialogue_base+1, &data, &size)
        || size < 2 || word(data)*2u != size-2 || word(data) != 815) return false;
    const uint8_t *s = data+2;
    if (word(s) != 39 || word(s+4) != 25 || word(s+6) != 373
        || word(s+8) != 23 || word(s+10) != 0
        || word(s+76) != 9 || word(s+78) != 20
        || word(s+82) != 46 || word(s+84) != 143 || word(s+90) != 24) return false;
    unsigned base = word(s+6), pc = word(s+92), target = 0;
    bool drawing = false;
    e->count = 0;
    for (unsigned step = 0; step < 64 && pc >= 65 && pc <= 134; ++step) {
        unsigned op = word(s+pc*2);
        ++pc;
        switch (op) {
        case 17: break;
        case 18: /* Presentation routine, including the drawing in the sand. */
            if (word(s+pc*2) == 510) drawing = true;
            ++pc;
            break;
        case 2:
            if (e->count >= 8) return false;
            e->id[e->count++] = base+word(s+pc*2+2);
            pc += 2;
            break;
        case 19:
            if (e->count >= 8 || word(s+pc*2+4) != 38) return false;
            target = word(s+pc*2);
            e->id[e->count++] = base+word(s+pc*2+6);
            pc += 4;
            break;
        case 20: ++pc; break; /* remove previous choice */
        case 24: pc = word(s+pc*2); break;
        case 14: case 7: pc = target; target = 0; break; /* single response */
        case 10:
            if (!drawing || word(s+pc*2) != 30) return false;
            ++pc; /* flag 30 is represented by reaching the drawing */
            break;
        case 21:
            if (!drawing || e->count != 8) return false;
            for (unsigned i = 0; i < e->count; ++i)
                if (e->id[i] != base+i) return false;
            return true;
        default: return false;
        }
    }
    return false;
}

bool stone_seer_next(GameData *game, unsigned *line) {
    Exchange e;
    if (*line < 373 || *line > 380 || !seer_script(game, &e)) return false;
    unsigned index = *line-373;
    *line = index+1 == e.count ? 381 : e.id[index+1];
    return true;
}

/* The supported party always has two members. Keep the plural alternative
   of each T string, including spaces within the selected phrase. */
static bool plural(char *text) {
    while ((text = strchr(text, '[')) != NULL) {
        char *bar = strchr(text, '|');
        char *end = strchr(text, ']');
        if (!bar || !end || bar > end) return false;
        size_t n = (size_t)(bar-text-1);
        memmove(text, text+1, n);
        text += n;
        memmove(text, end+1, strlen(end+1)+1);
    }
    return true;
}

bool stone_seer_draw(GameData *game, uint32_t *pixels, unsigned line,
                     const char *first_name, const char *second_name,
                     unsigned portrait_a, unsigned portrait_b) {
    /* COLORS 19 reproduces the captured DOS portrait and background.
       Several slots share these colors. The exact DOS slot is unknown. */
    Panel p = {.screen=pixels, .palette=game->palettes[19]};
    Exchange e;
    unsigned w, h;
    char text[1024];
    if (line < 373 || line > 380 || !seer_script(game, &e)
        || !gd_text(game, e.id[line-373], text, sizeof text) || !plural(text)
        || !gd_decode_font(game, 0, &p.font, p.sizes, &w, &h, &p.key)) return false;
    bool reply = line == 373 || line == 375 || line == 377;
    char message[1088];
    const char *speaker = line == 380 ? second_name : first_name;
    snprintf(message, sizeof message, "%.18s: %s", speaker, text);
    Row rows[6];
    unsigned count = wrap(&p, reply ? text : message, rows, 6, reply ? 128 : 260);
    uint8_t *trim = image(game, 2, 39, 8, 80);
    uint8_t *back = image(game, 2, 40, 320, 400), *art = NULL;
    uint8_t *first = image(game, 1, portrait_a, 48, 80);
    uint8_t *second = image(game, 1, portrait_b, 48, 80);
    unsigned frame = line >= 379 ? 21 : 0;
    bool ok = count && back && trim && first && second && w == 8 && h == LINE
        && gd_dialogue_image(game, frame, 136, 200, &art);
    if (ok) {
        stamp(&p, back, 0, 0, 320, 400, 256);
        stamp(&p, art, 11, 8, 136, 200, 256);
        /* 8x16 lintel and base tiles. Top four rows clip above the frame. */
        for (unsigned i = 0; i < 19; ++i) {
            unsigned part = i == 0 ? 1 : i == 18 ? 3 : 2;
            stamp(&p, trim+part*128+32, 3+8*i, 0, 8, 12, 254);
            stamp(&p, trim+part*128, 3+8*i, 204, 8, 16, 254);
        }
        stamp(&p, first, 93, 311, 48, 80, 256);
        stamp(&p, second, 179, 311, 48, 80, 256);
        print_rows(&p, rows, count, 0, reply ? 172 : 29, reply ? 30 : 222, 10);
    }
    free(art);
    free(trim);
    free(back);
    free(first);
    free(second);
    free(p.font);
    return ok;
}

bool stone_drawing(GameData *game,uint32_t *pixels,unsigned step) {
    const uint8_t *script;
    size_t size;
    if (step>=42 || !gd_entry(&game->dialogue_archive,game->dialogue_base+1,&script,&size)
        || size!=1632 || word(script+2+2*510)!=44) return false;
    const uint8_t *cmd=script+2+2*(511+5*step);
    unsigned frame=word(cmd+2),y=word(cmd+4),x=word(cmd+6);
    if (word(cmd)!=16 || word(cmd+8)!=17 || frame>21) return false;
    unsigned w=frame>=12 ? 136 : frame>=7 ? 40 : 64;
    unsigned h=frame>=12 ? 200 : frame>=7 ? 60 : 124;
    uint8_t *art=NULL;
    if (x+w>320 || y+h>400 || !gd_dialogue_image(game,frame,w,h,&art)) return false;
    Panel p={.screen=pixels,.palette=game->palettes[19]};
    stamp(&p,art,x,y,w,h,255);
    free(art);
    return true;
}

/* RES9/588 first contact, before recruitment or any return branches.
   Validate the first choices, their targets and the guarded map grant. */
static const uint8_t *lost_script(GameData *game) {
    const uint8_t *data;
    size_t size;
    if (!gd_entry(&game->dialogue_archive,game->dialogue_base+22,&data,&size) ||
        size!=914 || word(data)!=456) return NULL;
    const uint8_t *p=data+2;
    static const unsigned head[]={39,294,25,868,23,309};
    static const unsigned menu[]={19,72,1,32,0,31,1,38,2,19,84,2,38,4,24,54};
    static const unsigned grant[]={9,102,98,6,513,10,102,20,1,20,2};
    for (unsigned i=0;i<6;i++) if (word(p+2*i)!=head[i]) return NULL;
    for (unsigned i=0;i<16;i++) if (word(p+2*(56+i))!=menu[i]) return NULL;
    for (unsigned i=0;i<11;i++) if (word(p+2*(91+i))!=grant[i]) return NULL;
    for (unsigned i=0;i<3;i++) {
        unsigned pc=(unsigned[]){76,86,116}[i];
        if (word(p+pc*2)!=2 || word(p+pc*2+2)!=i || word(p+pc*2+4)!=(i==2 ? 9 : 3+2*i)) return NULL;
    }
    static const unsigned join[]={5,7,10,7,22,71,10,40,21};
    for (unsigned i=0;i<9;i++) if (word(p+2*(156+i))!=join[i]) return NULL;
    return p;
}

static unsigned preference(const StoneHero party[2],unsigned cls) {
    for (unsigned j=0;j<2;j++) if (party[j].hp)
        for (int i=0;i<3;i++) if (party[j].classes[i]==cls) return j;
    return 2;
}

static unsigned question(Stone *s,unsigned index,unsigned *speaker) {
    const StoneHero *party=s->state.party;
    *speaker=party[0].hp ? 0 : 1;
    if (index==0 || index==2) {
        /* Conditions 32 and 31 select Paladin then Ranger. The later
           question prefers Fighter then Thief. Condition 38 is general. */
        static const unsigned classes[]={1,2,0,5};
        for (unsigned j=0;j<2;j++) {
            unsigned found=preference(party,classes[index+j]);
            if (found<2) {*speaker=found;return 868+3*index+j;}
        }
        return 870+3*index;
    }
    return index==1 ? 872 : 872+2*index;
}

static bool lost_text(Panel *p,Stone *s,unsigned id,const char *name,int y,unsigned *height) {
    char text[1024],line[1060];
    Row rows[18];
    if (!gd_text(&s->game,id,text,sizeof text) || !plural(text)) return false;
    if (name) snprintf(line,sizeof line,"%.17s: %s",name,text);
    unsigned count=wrap(p,name ? line : text,rows,18,name ? 260 : 127);
    if (!count || y+10*count>(name ? 295u : 210u)) return false;
    print_rows(p,rows,count,0,name ? 29 : 171,y,10);
    *height=count*10+2;
    return true;
}

bool stone_lost_draw(Stone *s) {
    GameData *g=&s->game;
    Expedition *e=&s->state;
    const uint8_t *script=lost_script(g);
    Panel p={.screen=s->pixels,.palette=g->palettes[19]};
    unsigned w,h;
    if (!script || !gd_decode_font(g,0,&p.font,p.sizes,&w,&h,&p.key)) return false;
    uint8_t *back=image(g,2,40,320,400),*trim=image(g,2,39,8,80),*art=NULL;
    bool ok=back && trim && w==8 && h==LINE && gd_dialogue_image(g,word(script+10),96,200,&art);
    s->choice_y=0;
    if (ok) {
        stamp(&p,back,0,0,320,400,256);
        stamp(&p,art,39,8,96,200,256);
        for (unsigned i=0;i<14;i++) {
            unsigned part=i==0 ? 1 : i==13 ? 3 : 2;
            stamp(&p,trim+part*128+32,31+8*i,0,8,12,254);
            stamp(&p,trim+part*128,31+8*i,204,8,16,254);
        }
        static const unsigned questions[]={0,0,0,1,1,2,2,3,3,4,4,5};
        static const unsigned responses[]={0,0,871,0,873,0,877,0,879,0,881,883};
        unsigned reply=responses[e->woman],index=questions[e->woman];
        unsigned speaker=0,height=0,id=question(s,index,&speaker);
        for (unsigned i=0;i<2;i++) if (!reply || i==speaker) {
            uint8_t *face=image(g,1,e->party[i].portrait,48,80);
            if (!face) {ok=false;break;}
            stamp(&p,face,i ? 179 : 93,311,48,80,256);
            free(face);
        }
        ok=ok && lost_text(&p,s,id,e->party[speaker].name,222,&height);
        if (ok && reply) ok=lost_text(&p,s,reply,NULL,30,&height);
        if (ok && (e->woman==LOST_MENU || e->woman==LOST_DECIDE || e->woman==LOST_RECONSIDER)) {
            s->choice_y=222+height;
            id=question(s,index+1,&speaker);
            ok=lost_text(&p,s,id,e->party[speaker].name,s->choice_y,&height);
        }
    }
    free(back);
    free(trim);
    free(art);
    free(p.font);
    return ok;
}

void stone_lost_choose(Stone *s,unsigned choice) {
    Expedition *e=&s->state;
    s->until=0;
    if (!lost_script(&s->game)) return;
    switch (e->woman) {
    case LOST_MENU:e->woman=choice ? LOST_MAP : LOST_INJURY;break;
    case LOST_INJURY:e->woman=LOST_DIRECTIONS;break;
    case LOST_DIRECTIONS:e->woman=LOST_MAP;break;
    case LOST_MAP:
        if (!(e->flags[102/8]&(1u<<(102%8)))) {
            if (e->held!=65535 || s->game.object_definitions.count<=513) {
                stone_notice(s,"FREE THE CURSOR BEFORE TAKING THE MAP");
                return;
            }
            e->held=513;
            e->flags[102/8]|=1u<<(102%8);
        }
        e->woman=LOST_OFFER;
        break;
    case LOST_OFFER:e->woman=LOST_REPLY;break;
    case LOST_REPLY:e->woman=LOST_DECIDE;break;
    case LOST_DECIDE:e->woman=choice ? LOST_ACCEPT : LOST_STAY;break;
    case LOST_STAY:e->woman=LOST_RECONSIDER;break;
    case LOST_RECONSIDER:e->woman=choice ? LOST_TRAVEL : LOST_ACCEPT;break;
    case LOST_TRAVEL:e->woman=0;break;
    case LOST_ACCEPT:
        if (!stone_recruit(s)) {stone_notice(s,"CHECK THE ORIGINAL CODE.2 FILE");return;}
        e->flags[0]|=1u<<7;
        e->flags[5]|=1;
        e->woman=0;
        break;
    }
    if (!e->woman) e->flags[123/8]|=1u<<(123%8);
}

/* CODE.2 +28e02/+28e1f select two op 43 layouts. The statues
   use four frames at +287f4. Cycle them without touching combat RNG. */
static bool world_speech(Stone *s,Panel *p,unsigned frame) {
    bool statue=s->state.village.npc<98;
    if (frame!=(statue ? 373u : 526u)) return false;
    unsigned width=statue ? 48 : 96,height=statue ? 80 : 200;
    if (statue && s->interactive) frame+=(SDL_GetTicks()/330)%4;
    char text[1024];
    Row rows[MAX_LINES];
    uint8_t *portrait=NULL;
    unsigned count=gd_text(&s->game,s->state.village.reply,text,sizeof text)
        ? wrap(p,text,rows,statue ? MAX_LINES : 10,150) : 0;
    p->palette=s->game.palettes[2];
    p->tiles=image(&s->game,2,16,8,1040);
    bool ok=count && p->tiles && gd_dialogue_image(&s->game,frame,width,height,&portrait);
    if (ok) {
        border(p,height+58+LINE*count);
        stamp(p,portrait,statue ? 134 : 112,36,width,height,256);
        print_rows(p,rows,count,160,0,height+46,LINE);
    }
    free(p->tiles);
    free(portrait);
    return ok;
}

/* Original conversation frame. The portrait banks in this group use two
   widths and two heights. Page long replies inside the right-hand panel. */
bool stone_village_draw(Stone *s) {
    GameData *g=&s->game;
    Expedition *e=&s->state;
    StoneVillage *v=&e->village;
    Panel p={.screen=s->pixels,.palette=g->palettes[19]};
    const uint8_t *data;
    size_t size;
    unsigned w,h;
    if (!v->npc || !stone_village_valid(g,e)
        || !gd_entry(&g->dialogue_archive,g->dialogue_base+v->npc-49,&data,&size)
        || !gd_decode_font(g,0,&p.font,p.sizes,&w,&h,&p.key)) return false;
    const uint8_t *a=data+2;
    if ((v->npc>=85 && v->npc<=90) || (v->npc>=98 && v->npc<=106)) {
        s->more=false;
        bool ok=w==8 && h==LINE && world_speech(s,&p,word(a+10));
        free(p.font);
        return ok;
    }
    uint8_t *back=image(g,2,40,320,400),*trim=image(g,2,39,8,80),*art=NULL;
    unsigned width=(v->npc==53 || v->npc==58 || v->npc==72 || v->npc==81) ? 136 : 96;
    unsigned height=(v->npc==51 || v->npc==57 || v->npc==59 || v->npc==62 || v->npc==68 || v->npc==71 || v->npc==80 || v->npc==81) ? 200 : 150;
    unsigned frame=word(a+10);
    if (v->npc==59 && !stone_flag(e,86)) frame+=13;
    if (v->npc==80 && v->reply==1075) frame+=11;
    if (v->npc==71) frame+=12;
    if (v->npc==81 && stone_flag(e,54) && !v->reply && !v->local) frame+=13;
    bool ok=back && trim && w==8 && h==LINE && gd_dialogue_image(g,frame,width,height,&art);
    s->more=false;
    memset(s->choice_bottom,0,sizeof s->choice_bottom);
    if (ok) {
        unsigned x=width==136 ? 11 : 39,y=height==200 ? 8 : 40;
        stamp(&p,back,0,0,320,400,256);
        stamp(&p,art,x,y,width,height,256);
        for (unsigned i=0;i<width/8+2;i++) {
            unsigned part=i==0 ? 1 : i==width/8+1 ? 3 : 2;
            stamp(&p,trim+part*128+32,x-8+8*i,y-8,8,12,254);
            stamp(&p,trim+part*128,x-8+8*i,y+height-4,8,16,254);
        }
        unsigned speaker=e->party[0].hp ? 0 : 1;
        for (unsigned i=0;i<2;i++) if (!v->reply || (v->ask && i==speaker)) {
            uint8_t *face=image(g,1,e->party[i].portrait,48,80);
            if (!face) {ok=false;break;}
            stamp(&p,face,i ? 179 : 93,311,48,80,256);
            free(face);
        }
        /* A long founder name can push the Vistani handoff below the
           frame. First tighten the gaps, then abbreviate only the label. */
        const char *name=e->party[speaker].name;
        char initial[]={name[0],'.',0};
        for (unsigned attempt=0;ok && attempt<3;attempt++) {
            if (attempt) stamp(&p,back+222*320,0,222,320,76,256);
            unsigned top=222,n=0;
            for (unsigned i=0;ok && i<SP_CHOICES;i++) {
                if (v->reply ? (i || !v->ask) : !v->menu[i]) continue;
                unsigned id=v->reply ? v->ask : word(a+6)+word(a+2*(v->menu[i]+4));
                unsigned used=0;
                ok=lost_text(&p,s,id,attempt==2 ? initial : name,top,&used);
                if (!ok) break;
                top+=used-(attempt ? 2 : 0);
                s->choice_bottom[n++]=top;
            }
            if (ok || attempt==2) break;
            ok=true;
        }
        if (ok && v->reply) {
            char text[1024];
            Row rows[80];
            unsigned count=gd_text(g,v->reply,text,sizeof text) && plural(text)
                ? wrap(&p,text,rows,80,127) : 0;
            unsigned first=16*v->page;
            if (first>=count) ok=false;
            else {
                s->more=count-first>16;
                print_rows(&p,rows+first,s->more ? 16 : count-first,0,171,28,10);
                if (s->more) {
                    Row dots={"...",NULL,0};
                    dots.end=dots.start+3;
                    print_rows(&p,&dots,1,0,278,188,10);
                }
            }
        }
    }
    free(back);
    free(trim);
    free(art);
    free(p.font);
    return ok;
}

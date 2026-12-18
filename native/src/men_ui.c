#include "men_ui.h"
#include "campaign.h"
#include "men_movie.h"
#include <SDL3/SDL_keycode.h>
#include <stdlib.h>
#include <string.h>

static int le(const uint8_t *p) { return p[0]+256*p[1]; }
static const char *const race_name[]={"Human","Half-Elf","Halfling","Gnome","Dwarf","Elf","Centaur","Kenku","Drow"};
static const char *const class_name[]={"Fighter","Paladin","Ranger","Cleric","Mage","Thief","Fighter/Mage","Fighter/Cleric"};
static const char *const align_name[]={"Lawful Good","Lawful Neutral","Neutral Good","True Neutral","Chaotic Good","Chaotic Neutral"};
static const int jobs[]={0,3,4,7,6};

/* These byte ranges match the shared rules tables. Equipment is a different
   15 x 6 array of 14 signed object IDs. Read only the classes supported by
   campaign_create_member. Never call campaign_npc with an 88-byte NPC row. */
bool men_ui_tables(MenData *d) {
    const uint8_t *a,*b;
    size_t n;
    if (!men_file(d,"CODE.1",&a,&n) || n!=294203 ||
        !men_file(d,"CODE.2",&b,&n) || n!=650385 ||
        memcmp(a+257856,"HALF-ELF",8) || memcmp(b+565009,"QUICKSAVE",9)) return false;
    OriginalTables *t=&men_game(d)->original;
    memcpy(t->creation_bounds,a+264912,72);
    memcpy(t->creation_modifiers,a+265020,36);
    memcpy(t->creation_ages,a+265164,18);
    memcpy(t->creation_dice,a+265210,6);
    memcpy(t->dexterity_armor+1,a+265191,19);
    memcpy(t->strength_attack,b+566595,25);
    memcpy(t->strength_damage,b+566620,25);
    memcpy(t->mage_slots,b+564416,160);
    memcpy(t->priest_slots,b+564576,160);
    memcpy(t->wisdom_bonus,b+564344,56);
    memcpy(t->intelligence_tiers,b+564207,21);
    for (int i=0;i<41;i++) t->creation_constitution[i]=(int8_t)a[264504+i*4];
    for (int i=0;i<6;i++) {
        for (int j=0;j<6;j++) t->creation_minima[i][j]=a[265074+i+j*15];
        for (int j=0;j<20;j++) t->xp_thresholds[i][j]=le(a+264672+40*i+j*2);
    }
    t->starting_kit_count=0;
    for (int c=0;c<5;c++) for (int r=0;r<6;r++) {
        const int group[]={0,3,4,7,8};
        const uint8_t *p=a+265352+(group[c]*6+r)*28;
        OriginalStartingKit kit={r,c,0,{0}};
        for (int k=0;k<14;k++) {
            int id=le(p+k*2);
            if (id!=65535 && id>=523) return false;
            if (k>=4 && id==65535) break;
            kit.items[kit.count++]=id==65535?-1:id;
        }
        if (kit.count>4 || kit.items[2]>=0) t->starting_kits[t->starting_kit_count++]=kit;
    }
    return true;
}

void men_ui_init(MenUI *u,unsigned seed) {
    memset(u,0,sizeof *u);
    u->seed=seed?seed:1;
    u->cursor=0;
    u->slot=-1;
    for (int i=0;i<4;i++) for (int k=0;k<24;k++) u->hero[i].items[k]=-1;
}

bool men_ui_valid(const MenUI *u) {
    if ((unsigned)u->mode>MEN_AUTOMAP || (unsigned)u->selected>=4 || u->slot < -1 ||
        u->slot>=24 || (unsigned)u->cursor>4 || (unsigned)u->field>6 ||
        (unsigned)u->stage>7 || !memchr(u->message,0,sizeof u->message)) return false;
    for (int i=0;i<4;i++) {
        const MenHero *h=&u->hero[i];
        if (!memchr(h->name,0,sizeof h->name) || (unsigned)h->portrait>=216 ||
            (unsigned)h->race>=(i<2?6:9) || (unsigned)h->job>=8 || (unsigned)h->alignment>=6 ||
            (unsigned)h->sex>1 || (unsigned)h->max_hp>32767 || h->hp>h->max_hp ||
            h->hp < -32768 || (unsigned)h->level>20) return false;
        for (int k=0;k<24;k++) if (h->items[k]<-1 || h->items[k]>=523) return false;
        for (int k=0;k<6;k++) if ((unsigned)h->stat[k]>25) return false;
    }
    return true;
}

static void armor(MenHero *h,MenData *d) {
    int ac=10;
    if ((unsigned)h->stat[1]<20) ac+=men_game(d)->original.dexterity_armor[h->stat[1]];
    for (int j=0;j<4;j++) {
        const uint8_t *item=campaign_item(men_game(d),h->items[j]);
        if (item && item[47]>=2 && item[47]<=4) ac+=(int8_t)item[52];
    }
    h->ac=ac;
}

static void import_hero(MenData *d,MenHero *h,const uint8_t *r) {
    memcpy(h->name,r,12);
    h->sex=r[19];
    h->portrait=r[18]+48*h->sex;
    h->race=r[20];
    h->job=(r[21]==0 && r[22]==4)?6:r[21];
    h->alignment=r[26];
    h->hp=le(r+28); h->max_hp=le(r+30);
    h->level=le(r+32); h->secondary_level=r[22]==255?0:le(r+34);
    h->xp=le(r+38)+(le(r+40)&32767)*65536;
    for (int j=0;j<6;j++) h->stat[j]=r[51+2*j];
    h->exceptional=r[63];
    for (int k=0;k<21;k++) h->items[k>=14 && k<=17 ? k-14 : k<14 ? k+4 : k]=
        (int16_t)le(r+64+2*k);
    /* Each DOS book contains eight tiers with 18 entries each. Keep
       the first 80 of each book until the upper tiers are supported. */
    memcpy(h->spells,r+106,80);
    memcpy(h->spells+80,r+250,80);
    armor(h,d);
}

bool men_ui_companion(MenUI *u,MenData *d,int slot,int companion) {
    const uint8_t *save;
    size_t n;
    if (slot<2 || slot>=4 || u->hero[slot].name[0] || (unsigned)companion>=8 ||
        !men_file(d,"CODE.2",&save,&n) || n!=650385) return false;
    MenHero old=u->hero[slot];
    import_hero(d,&u->hero[slot],save+614900+1052*companion);
    if (!men_ui_valid(u) || !strcmp(u->hero[slot].name,u->hero[5-slot].name)) {
        u->hero[slot]=old;
        return false;
    }
    return true;
}

/* Import only the founding pair from the distribution's Quick Start slot.
   DOS inventory entries are 14 bag/accessory words before the two hands. */
bool men_ui_quick(MenUI *u,MenData *d) {
    const uint8_t *save;
    size_t n;
    if (!men_file(d,"SAVE01/SAVE.DAT",&save,&n) || n!=27959 ||
        le(save+106)!=1 || le(save+110+2)!=4 || le(save+114+2)!=6) return false;
    MenUI q;
    men_ui_init(&q,u->seed);
    for (int i=0;i<2;i++) {
        const uint8_t *r=save+13193+1052*i;
        MenHero *h=&q.hero[i];
        import_hero(d,h,r);
    }
    q.mode=MEN_PLAY;
    if (!men_ui_valid(&q)) return false;
    *u=q;
    return true;
}

/* 35004 XP occurs in CODE.1 and splits 17502/17502 in the Quick Start.
   Replace the Strahd import's forced book with the Menzo kit entry. */
static bool roll(MenUI *u,MenData *d) {
    MenHero *h=&u->hero[u->selected];
    GameData *g=men_game(d);
    Campaign rng={.random=u->seed};
    CampaignMember m;
    int c=0;
    while (c<5 && h->job!=jobs[c]) c++;
    if (c==5 || !campaign_create_member(&rng,g,&m,h->race,(CreationClass)c)) return false;
    u->seed=rng.random;
    h->hp=h->max_hp=m.max_hp;
    h->level=m.levels[0]; h->secondary_level=m.levels[1]; h->xp=m.experience[0];
    h->exceptional=m.exceptional_strength;
    for (int j=0;j<6;j++) h->stat[j]=m.attributes[j];
    for (int k=0;k<24;k++) h->items[k]=-1;
    for (size_t j=0;j<g->original.starting_kit_count;j++) {
        const OriginalStartingKit *kit=g->original.starting_kits+j;
        if (kit->race!=h->race || kit->profession!=c) continue;
        static const int slot[]={3,2,0,1};
        for (int k=0;k<kit->count;k++) h->items[k<4?slot[k]:k]=kit->items[k];
    }
    memset(h->spells,255,sizeof h->spells);
    /* CODE.2 C+1b665 sets the initialise flag. C+1b2f0 and C+1b334
       prepare the two three-tier tables at D+10590 and D+1059c. */
    bool mage=h->job==4 || h->job==6;
    if (mage || h->job==3 || h->job==7) {
        const uint8_t *code;
        size_t bytes;
        if (!men_file(d,"CODE.2",&code,&bytes) || bytes!=650385) return false;
        int level=h->secondary_level?h->secondary_level:h->level;
        if (level<1 || level>20) return false;
        if (mage) h->items[4]=52;
        for (int tier=0;tier<3;tier++) {
            int remaining=g->original.mage_slots[level-1][tier];
            for (int j=0;j<4;j++) {
                int id=code[604340+(mage?0:12)+4*tier+j];
                if (id==255) continue;
                if (id>=18) return false;
                h->spells[(mage?0:80)+18*tier+id]=(!mage || remaining-- > 0)?0x11:0;
            }
        }
    }
    armor(h,d);
    return true;
}

/* Safe full rest only. The caller excludes hostile and hazardous areas.
   The 18-entry tier stride differs from campaign.c's ten entries. */
void men_ui_rest(MenUI *u) {
    int elapsed=0;
    for (int i=0;i<4;i++) {
        MenHero *h=&u->hero[i];
        if (h->hp<=0) continue;
        /* CODE.2 C+559e, C+55cd. Three HP per full day. */
        int days=(h->max_hp-h->hp+2)/3;
        if (elapsed<1440*days) elapsed=1440*days;
        h->hp=h->max_hp;
        int mage=0;
        for (int j=0;j<160;j++) {
            unsigned state=h->spells[j];
            int plan=state&15, missing=plan-(int)(state>>4);
            if (plan==15 || !missing) continue;
            /* C+5246, C+564d, C+577c. Rest advances in ten minute
               intervals. Priests refresh after strictly over 720. */
            if (missing>0 && j>=80 && elapsed<730) elapsed=730;
            if (missing>0 && j<80) {
                if (!mage) { mage=480; missing--; }
                mage+=10*(1+j/18)*missing;
            }
            h->spells[j]=17*plan;
        }
        if (elapsed<mage) elapsed=mage;
    }
    u->stage=0;
    if (elapsed) snprintf(u->message,sizeof u->message,"Rested %d hours %d minutes",elapsed/60,elapsed%60);
    else snprintf(u->message,sizeof u->message,"The party is rested.");
}

static void adjust(MenData *d,MenHero *h,int field,int delta) {
    CampaignMember m={.race=h->race,.classes={h->job,255,255},
        .levels={h->level,h->secondary_level,0},.max_hp=h->max_hp,
        .exceptional_strength=h->exceptional};
    if (h->job>=6) {
        m.classes[0]=0;
        m.classes[1]=h->job==6?4:3;
    }
    for (int i=0;i<6;i++) m.attributes[i]=h->stat[i];
    campaign_creation_adjust(men_game(d),&m,field,delta);
    for (int i=0;i<6;i++) h->stat[i]=m.attributes[i];
    h->exceptional=m.exceptional_strength;
    h->max_hp=h->hp=m.max_hp;
    armor(h,d);
}

static int creation(MenUI *u,MenData *d,int k,int x,int y) {
    MenHero *h=&u->hero[u->selected];
    int s=u->stage;
    if (k==SDLK_ESCAPE) {
        if (s) u->stage--;
        else if (u->selected) { u->selected=0; u->stage=7; }
        else u->mode=MEN_MENU;
        return 1;
    }
    if (!k && s==5 && y>=34 && y<34+7*39) {
        if ((y-34)%39>=24) return 1;
        u->field=(y-34)/39;
        adjust(d,h,u->field,x<160?-1:1);
        return 1;
    }
    if (!k) k=y>=359 ? (x<88?SDLK_ESCAPE:x<206 && (s==5 || s==7)?SDLK_R:SDLK_RETURN) :
                         x<160?SDLK_LEFT:SDLK_RIGHT;
    int move=(k==SDLK_LEFT || k==SDLK_UP)?-1:(k==SDLK_DOWN || k==SDLK_RIGHT);
    if (s==6) {
        size_t n=strlen(h->name);
        if (k==SDLK_BACKSPACE && n) h->name[n-1]=0;
        if (n<12 && ((k>='a' && k<='z') || (k>='0' && k<='9') || (k==' ' && n))) {
            h->name[n]=(char)(k>='a'?k-32:k);
            h->name[n+1]=0;
        }
        if (!n || (u->selected && !strcmp(h->name,u->hero[0].name))) return 1;
        const uint8_t *code;
        size_t bytes;
        if (men_file(d,"CODE.2",&code,&bytes) && bytes==650385)
            for (int j=0;j<8;j++) if (!strncmp(h->name,(const char*)code+614900+1052*j,13)) return 1;
    }
    if (s==0 && move) { h->sex^=1; h->portrait=h->sex*48; }
    if (s==1 && move) { h->race=(h->race+move+6)%6; h->job=0; }
    if (s==2 && move) {
        int c=0;
        while (c<5 && jobs[c]!=h->job) c++;
        for (int j=0;j<5;j++) {
            c=(c+move+5)%5;
            if (campaign_creation_class(men_game(d),h->race,(CreationClass)c)) {
                h->job=jobs[c];
                break;
            }
        }
    }
    if (s==3 && move) h->alignment=(h->alignment+move+6)%6;
    if (s==4 && move) {
        int n=h->sex?30:36;
        h->portrait=h->sex*48+(h->portrait%48+move+n)%n;
    }
    if (s==5 && (k==SDLK_UP || k==SDLK_DOWN)) u->field=(u->field+move+7)%7;
    if (s==5 && (k==SDLK_LEFT || k==SDLK_RIGHT)) adjust(d,h,u->field,move);
    if (s==5 && k==SDLK_R) roll(u,d);
    if (s==7 && k==SDLK_R) { *h=(MenHero){0}; u->stage=0; }
    if (k!=SDLK_RETURN && k!=SDLK_KP_ENTER) return 1;
    if (s==4 && ((u->selected && h->portrait==u->hero[0].portrait) || !roll(u,d))) return 1;
    if (++u->stage==8) {
        u->stage=0;
        if (u->selected) { u->selected=0; u->mode=MEN_PLAY; return 2; }
        u->selected=1;
        u->hero[1].portrait=1;
    }
    return 1;
}

static bool fits(GameData *g,int id,int slot) {
    if (slot>=4 || id<0) return true;
    const uint8_t *p=campaign_item(g,id);
    if (!p) return false;
    return slot==2?p[47]==4:slot==3?p[47]==3:p[47]!=3 && p[47]!=4;
}

static int inventory(MenUI *u,MenData *d,int k,int x,int y) {
    if (k==SDLK_TAB || (!k && x<80 && y>=287)) {
        u->field^=1;
    } else if (k>='1' && k<='4' && u->hero[k-'1'].name[0]) {
        u->selected=k-'1';
    } else if (k==SDLK_I || k==SDLK_ESCAPE || (!k && (x<80 || x>=240))) {
        u->mode=MEN_PLAY;
        u->slot=-1;
    } else if (!k) {
        int i=x/80-1+2*(u->selected/2), col=x%80;
        MenHero *h=&u->hero[i];
        if (!h->name[0]) return 1;
        int slot=y<100?-1:y>=296?4+u->field*12+(y-296)/35*4+col*4/80:
            col<23?0:col>55?1:y<152?3:2;
        if (slot>=24) return 1;
        if (slot<0) { u->selected=i; u->slot=-1; }
        else if (u->slot<0) {
            u->selected=i;
            if (h->items[slot]>=0) { u->slot=slot; u->cursor=i; }
        } else {
            MenHero *src=&u->hero[u->cursor];
            int a=src->items[u->slot], b=h->items[slot];
            /* C+13cbd accepts either order. Retain the helm's slot,
               including when the crest or gem came from another pack. */
            if (a==163 || a==164 || b==163 || b==164) {
                int *helm=a>b?src->items+u->slot:h->items+slot;
                int *part=a>b?h->items+slot:src->items+u->slot;
                if ((*helm==163 && *part==122) || (*helm==164 && *part==17)) {
                    *part=-1;
                    ++*helm;
                    armor(h,d);
                    armor(src,d);
                    u->slot=-1;
                    if (*helm==164) {
                        u->mode=MEN_PLAY;
                        return 19;
                    }
                    return 1;
                }
            }
            if (fits(men_game(d),a,slot) && fits(men_game(d),b,u->slot)) {
                h->items[slot]=a;
                src->items[u->slot]=b;
                armor(h,d);
                armor(src,d);
            }
            u->slot=-1;
        }
    }
    return 1;
}

static bool priest(const MenHero *h) { return h->job==3 || h->job==7; }
static bool caster(const MenHero *h) { return priest(h) || h->job==4 || h->job==6; }

/* The original book covers the current portrait. Keep the world active.
   Show every prepared first-tier entry, dispatch only implemented effects. */
static int spell_list(const MenHero *h,int ids[18]) {
    int count=0, base=priest(h)?80:0;
    for (int i=base;i<base+18;i++)
        if (h->spells[i]!=255 && h->spells[i]>=16) ids[count++]=i;
    return count;
}

static int portrait_x(int i) { return ((int[]){57,215,4,268})[i]; }
static int portrait_y(int i) { return i<2?301:312; }

static int spell_input(MenUI *u,int k,int x,int y) {
    MenHero *h=&u->hero[u->selected];
    int ids[18],n=spell_list(h,ids);
    if (!k) {
        int left=portrait_x(u->selected),top=portrait_y(u->selected)+12;
        if (x>=left-2 && x<left+51 && y>=top && y<top+60 && (y-top)/12<n) {
            u->field=(y-top)/12;
            k=SDLK_RETURN;
        } else k=SDLK_ESCAPE;
    }
    if (k==SDLK_B || k==SDLK_ESCAPE) u->stage=0;
    if (n && k==SDLK_UP) u->field=(u->field+n-1)%n;
    if (n && k==SDLK_DOWN) u->field=(u->field+1)%n;
    if (k>='1' && k<='5' && k-'1'<n) { u->field=k-'1'; k=SDLK_RETURN; }
    if (n && (k==SDLK_RETURN || k==SDLK_KP_ENTER)) {
        int id=ids[u->field%n];
        if (id==0 || id==5 || id==81) {
            u->stage=0;
            return id==0?9:8;
        }
        snprintf(u->message,sizeof u->message,"Spell not supported in this build");
    }
    return 1;
}

static void open_book(MenUI *u) {
    if (caster(&u->hero[u->selected])) { u->stage=1; u->field=0; }
    else snprintf(u->message,sizeof u->message,"No spell book");
}

static void open_pack(MenUI *u) {
    u->mode=MEN_INVENTORY;
    u->slot=-1;
    u->field=0;
}

int men_ui_input(MenUI *u,MenData *d,int k,int x,int y) {
    if (!k && ((unsigned)x>=320 || (unsigned)y>=400)) return 1;
    if (u->mode==MEN_MENU) {
        if (k==SDLK_ESCAPE) return 5;
        if (k==SDLK_UP) u->cursor=(u->cursor+4)%5;
        if (k==SDLK_DOWN) u->cursor=(u->cursor+1)%5;
        if (!k && x>=20 && x<157 && y>=293 && y<373) { u->cursor=(y-293)/16; k=SDLK_RETURN; }
        if (k==SDLK_Q) return men_ui_quick(u,d)?2:1;
        if (k==SDLK_N) { u->cursor=2; k=SDLK_RETURN; }
        if (k==SDLK_RETURN || k==SDLK_KP_ENTER) {
            if (u->cursor==2) {
                men_ui_init(u,u->seed);
                u->mode=MEN_CREATE;
                return 1;
            }
            return ((int[]){4,3,1,1,5})[u->cursor];
        }
        return 1;
    }
    if (u->mode==MEN_CREATE) return creation(u,d,k,x,y);
    if (u->mode==MEN_INVENTORY) return inventory(u,d,k,x,y);
    if (u->mode==MEN_AUTOMAP) {
        if (k==SDLK_M || k==SDLK_ESCAPE || (!k && x>=240)) u->mode=MEN_PLAY;
        else if (k==SDLK_UP || (!k && y<32)) { if (u->map_x>0) u->map_x--; }
        else if (k==SDLK_DOWN || (!k && y>=368)) { if (u->map_x<127) u->map_x++; }
        else if (k==SDLK_LEFT || (!k && x<18)) { if (u->map_y>0) u->map_y--; }
        else if (k==SDLK_RIGHT || (!k && x>=222)) { if (u->map_y<127) u->map_y++; }
        else if (k==SDLK_HOME || !k) u->map_x=u->map_y=-1;
        return 1;
    }
    if (u->stage==1) return spell_input(u,k,x,y);
    if (k==SDLK_B) { open_book(u); return 1; }
    if (k==SDLK_M || (!k && x>=111 && x<131 && y>=324 && y<353)) {
        u->map_x=u->map_y=-1;
        u->mode=MEN_AUTOMAP;
        return 1;
    }
    if (k==SDLK_I) { open_pack(u); return 1; }
    if (k>='1' && k<='4' && u->hero[k-'1'].name[0]) { u->selected=k-'1'; return 1; }
    if (!k && y>=261) {
        if (x>=136 && x<184 && y>=294 && y<366) return 10+(y-294)/24*3+(x-136)/16;
        int i=x<54?2:x<106?0:x>=266?3:x>=214?1:-1;
        if (i>=0 && u->hero[i].name[0]) {
            u->selected=i;
            if (y<portrait_y(i)) {
                if (caster(&u->hero[i]) && x>=portrait_x(i)+16 && x<portrait_x(i)+32) {
                    open_book(u);
                    return 1;
                }
                return 7;
            }
            open_pack(u);
        }
        return 1;
    }
    return 0;
}

enum { WHITE=0xfffef9ddU, GOLD=0xffffc05bU, INK=0xff190c19U };
static void box(uint32_t *f,int x,int y,int w,int h,uint32_t color) {
    for (int j=0;j<h;j++) if ((unsigned)(y+j)<400)
        for (int i=0;i<w;i++) if ((unsigned)(x+i)<320) f[(y+j)*320+x+i]=color;
}

int men_text(MenData *d,uint32_t *f,int x,int y,int width,uint32_t color,const char *msg) {
    static uint8_t font[128*8*12],spacing[128],key;
    static unsigned w,h;
    if (!w) {
        uint8_t *p=NULL;
        if (!gd_decode_font(men_game(d),0,&p,spacing,&w,&h,&key)) return y;
        if (w!=8 || h!=12) { free(p); w=0; return y; }
        memcpy(font,p,sizeof font);
        free(p);
    }
    int px=x;
    while (*msg && y<400) {
        unsigned c=(unsigned char)*msg++;
        if (c=='\n' || c==' ') {
            int need=spacing[' '];
            for (const char *q=msg;*q && *q!=' ' && *q!='\n';q++) need+=spacing[*q&127];
            if (c=='\n' || px+need>x+width) { px=x; y+=12; continue; }
        }
        if (c<32 || c>=128) continue;
        if (c>='a' && c<='z') c-=32;
        if (px+spacing[c]>x+width) { px=x; y+=12; }
        for (int v=0;v<12;v++) for (int i=0;i<8;i++) {
            uint8_t index=font[96*c+v*8+i];
            if (index!=key && index!=8 && (unsigned)(px+i)<320 && (unsigned)(y+v)<400)
                f[(y+v)*320+px+i]=index==0?INK:color;
        }
        px+=spacing[c];
    }
    return y+12;
}

static void title(MenUI *u,MenData *d,uint32_t *f) {
    men_blit(d,f,0,11,24,0,0,-1);
    men_blit(d,f,0,12,24,4,267,0);
    int w,h;
    const uint8_t *p=men_image(d,0,13,&w,&h);
    if (p && w==96 && h==80) for (int j=u->cursor*16;j<u->cursor*16+16;j++)
        for (int i=0;i<96;i++) if (p[j*96+i]!=0)
            f[(293+j)*320+40+i]=men_game(d)->palettes[24][p[j*96+i]];
    men_text(d,f,8,2,130,WHITE,"Q   Quick Start");
}

/* Each selection uses one original CGEN frame and CGEN50's embedded
   palette. Decode on stage changes only and discard the movie bytes. */
static bool chapel(MenData *d,uint32_t *f,int stage) {
    static const int source[]={1,3,5,8,51,36,38,40};
    static const int index[]={14,9,0,0,23,0,0,0};
    static int loaded=-1;
    static uint32_t cached[320*400],palette[256];
    if (loaded!=stage) {
        MenMovie m={0};
        char path[40];
        snprintf(path,sizeof path,"CGEN/CGEN%02d.DFA",source[stage]);
        bool ok=true;
        if (!palette[0]) {
            ok=men_movie_open(&m,men_game(d),"CGEN/CGEN50.DFA") && men_movie_next(&m,cached);
            if (ok) memcpy(palette,m.palette,sizeof palette);
        }
        if (ok) ok=men_movie_open(&m,men_game(d),path);
        memcpy(m.palette,palette,sizeof palette);
        for (int j=0;ok && j<=index[stage];j++) ok=men_movie_next(&m,cached);
        free(m.data);
        loaded=ok?stage:-1;
        if (!ok) return false;
    }
    memcpy(f,cached,sizeof cached);
    return true;
}

static void creation_draw(MenUI *u,MenData *d,uint32_t *f) {
    const MenHero *h=&u->hero[u->selected];
    const char *titles[]={"Choose sex","Choose race","Choose class","Choose alignment",
        "Choose portrait","Attributes","Enter name","Keep character"};
    const char *values[]={h->sex?"Female":"Male",race_name[h->race],class_name[h->job],
        align_name[h->alignment],"Portrait","R   Reroll",h->name,h->name};
    char buf[128];
    if (!chapel(d,f,u->stage)) men_blit(d,f,9,7,2,0,0,-1);
    snprintf(buf,sizeof buf,"Character %d   /   %s",u->selected+1,titles[u->stage]);
    box(f,0,0,320,24,INK);
    men_text(d,f,94,6,222,GOLD,buf);
    if (u->stage==4 || u->stage>=6) {
        men_blit(d,f,1,720+h->portrait,2,136,109,-1);
        if (u->stage==4 && u->selected && h->portrait==u->hero[0].portrait)
            men_text(d,f,124,199,112,GOLD,"Already chosen");
    }
    if (u->stage==5) {
        static const char *labels[]={"Strength","Dexterity","Constitution","Intelligence","Wisdom","Charisma","Hit Points"};
        for (int j=0;j<7;j++) {
            snprintf(buf,sizeof buf,"%s      %d",labels[j],j==6?h->max_hp:h->stat[j]);
            if (j==0 && h->exceptional) snprintf(buf,sizeof buf,"Strength      18/%02d",h->exceptional);
            box(f,31,34+39*j,123,24,INK);
            men_text(d,f,38,40+39*j,116,u->field==j?GOLD:WHITE,buf);
        }
    }
    if (u->stage==6 || u->stage==7) {
        snprintf(buf,sizeof buf,"%s %s  %s\n%s\nHP %d   AC %d   LEVEL %d",
                 h->sex?"Female":"Male",race_name[h->race],class_name[h->job],align_name[h->alignment],
                 h->hp,h->ac,h->level);
        box(f,82,209,171,56,INK);
        men_text(d,f,98,220,150,WHITE,buf);
    }
    box(f,0,315,320,85,INK);
    snprintf(buf,sizeof buf,"<    %s    >",values[u->stage]);
    men_text(d,f,117,322,197,GOLD,buf);
    const char *hint=u->stage==5?"Up / Down   Choose     Left / Right   Adjust":
        u->stage==6?"Type a unique name up to 12 letters":u->stage==7?"":"Left / Right   Change selection";
    men_text(d,f,76,340,235,WHITE,hint);
    men_text(d,f,25,373,58,WHITE,"Esc Back");
    if (u->stage==7) men_text(d,f,130,373,80,WHITE,"R Delete");
    if (u->stage==5) men_text(d,f,130,373,80,WHITE,"R Reroll");
    men_text(d,f,243,373,77,GOLD,u->stage==7?"Enter Keep":"Enter Next");
}

static void icon(MenData *d,uint32_t *f,int id,int x,int y) {
    const uint8_t *p=campaign_item(men_game(d),id);
    if (id==52) men_blit(d,f,2,204,2,x,y,1);
    else if (p) men_blit(d,f,1,campaign_item_icon(p),2,x,y,254);
}

static void pack(MenUI *u,MenData *d,uint32_t *f) {
    box(f,0,0,320,400,0xff000000);
    men_blit(d,f,2,2,2,0,0,255);
    men_blit(d,f,2,2,2,240,0,255);
    for (int j=0;j<2;j++) {
        int i=j+2*(u->selected/2), x=80+80*j;
        MenHero *h=&u->hero[i];
        if (!h->name[0]) continue;
        men_text(d,f,x+5,1,72,i==u->selected?GOLD:WHITE,h->name);
        men_blit(d,f,1,720+h->portrait,2,x+3,16,-1);
        men_blit(d,f,2,h->sex?17:12,2,x,111,255);
        men_blit(d,f,2,10,2,x,296,255);
        char hp[24];
        snprintf(hp,sizeof hp,"HP\n%d\nAC\n%d",h->hp,h->ac);
        men_text(d,f,x+56,18,24,WHITE,hp);
        for (int k=0;k<4;k++) {
            const uint8_t *p=campaign_item(men_game(d),h->items[k]);
            if (p) men_blit(d,f,1,360+campaign_item_icon(p),2,x+(int[]){4,53,0,0}[k],113,254);
        }
        int start=4+12*u->field;
        for (int k=0;k<12 && start+k<24;k++) icon(d,f,h->items[start+k],x+5+18*(k%4),297+34*(k/4));
    }
    if (u->slot>=0) {
        char label[41];
        campaign_item_name(men_game(d),u->hero[u->cursor].items[u->slot],label);
        box(f,30,94,260,17,INK);
        men_text(d,f,35,97,250,GOLD,label);
    }
    men_text(d,f,8,20,68,WHITE,"Esc\nBack\n\n1-4 Party");
    men_text(d,f,8,310,68,GOLD,u->field?"Tab\nBag 2/2":"Tab\nBag 1/2");
    MenHero *h=&u->hero[u->selected];
    char stats[128];
    snprintf(stats,sizeof stats,"%s\n%s\nLevel %d\nXP %d\n\nSTR %d\nDEX %d\nCON %d\nINT %d\nWIS %d\nCHA %d",
        race_name[h->race],class_name[h->job],h->level,h->xp,h->stat[0],h->stat[1],h->stat[2],
        h->stat[3],h->stat[4],h->stat[5]);
    men_text(d,f,248,35,70,WHITE,stats);
}

/* DOS displays increasing grid Y to the right, X downwards. Register
   observed cells only, stopping at the first wall on each sightline. */
static void discover(MenUI *u,const MenMap *m,int level,int x,int y,int facing) {
    int dx=(int[]){-1,0,1,0}[facing],dy=(int[]){0,1,0,-1}[facing];
    for (int side=-6;side<=6;side++) for (int step=0;step<=6;step++) {
        int i=x+step*dx+step*side*dy/6;
        int j=y+step*dy-step*side*dx/6;
        if ((unsigned)i>=m->grid.width || (unsigned)j>=m->grid.height || i>=128 || j>=128) break;
        u->seen[level][i*16+j/8]|=1u<<(j%8);
        if (!men_passable(m,i,j)) break;
    }
}

static void map_draw(MenUI *u,MenData *d,uint32_t *f,int level,int x,int y,int facing,const MenMap *m) {
    box(f,0,0,320,400,INK);
    for (int i=0;i<3;i++) for (int j=0;j<2;j++) men_blit(d,f,0,133,2,i*96,j*200,-1);
    men_blit(d,f,0,112,2,244,20,-1);
    men_blit(d,f,0,115,2,240,0,254);
    men_blit(d,f,0,123,2,0,165,254);
    men_blit(d,f,0,124,2,225,165,254);
    men_blit(d,f,0,122,2,101,-27,254);
    men_blit(d,f,0,122,2,101,373,254);
    if (!m || (unsigned)level>=56) return;
    char line[80];
    if (gd_text(men_game(d),885+level,line,sizeof line))
        men_text(d,f,119-2*(int)strlen(line),38,180,WHITE,line);
    const int labels[]={357,359,360,362,365};
    const uint32_t colors[]={INK,GOLD,level==0 ? 0xff19501e:0xffc5956c,0xff61dfff,WHITE};
    for (int j=0;j<5;j++) {
        box(f,247,30+20*j,5,8,colors[j]);
        if (gd_text(men_game(d),labels[j],line,sizeof line)) men_text(d,f,256,28+20*j,60,WHITE,line);
    }
    int cx=u->map_x<0?x:u->map_x,cy=u->map_y<0?y:u->map_y;
    for (unsigned i=0;i<m->grid.width && i<128;i++) for (unsigned j=0;j<m->grid.height && j<128;j++) {
        if (!(u->seen[level][i*16+j/8] & (1u<<(j%8)))) continue;
        int px=120+((int)j-cy)*5,py=200+((int)i-cx)*8;
        if (px<16 || px>220 || py<52 || py>366) continue;
        int label=gd_door_index(&m->grid,i,j)>=0?1:men_event(m,i,j,8)?3:
            (m->grid.cells[j*m->grid.width+i]&63)?0:2;
        box(f,px,py,5,8,colors[label]);
    }
    int px=120+(y-cy)*5,py=200+(x-cx)*8;
    if (px>=16 && px<=220 && py>=52 && py<=366) {
        box(f,px,py,5,8,WHITE);
        box(f,px+1+((int[]){0,4,0,-4})[facing],py+2+((int[]){-6,0,6,0})[facing],3,4,0xffff459a);
    }
    u->map_x=cx;
    u->map_y=cy;
}

void men_ui_draw(MenUI *u,bool disguised,MenData *d,uint32_t *f,int level,int x,int y,int facing,const MenMap *m) {
    facing&=3;
    if (u->mode==MEN_MENU) { title(u,d,f); return; }
    if (u->mode==MEN_CREATE) { creation_draw(u,d,f); return; }
    if (u->mode==MEN_INVENTORY) { pack(u,d,f); return; }
    if (m && (unsigned)level<56 && u->mode==MEN_PLAY) discover(u,m,level,x,y,facing);
    if (u->mode==MEN_AUTOMAP) { map_draw(u,d,f,level,x,y,facing,m); return; }
    int w,h;
    const uint8_t *p=men_image(d,2,188,&w,&h);
    if (p && w==320 && h==400) for (int j=0;j<400;j++) for (int i=0;i<320;i++) {
        if (j>=5 && j<261 && i>=32 && i<288) { i=287; continue; }
        f[j*320+i]=men_game(d)->palettes[2][p[j*320+i]];
    }
    p=men_image(d,2,187,&w,&h);
    if (p && w==192 && h==14) for (int j=0;j<14;j++) for (int i=0;i<40;i++)
        f[(266+j)*320+140+i]=men_game(d)->palettes[2][p[192*j+(facing*48+72+i)%192]];
    /* C+16bb0 and C+21484. Disguise faces are numbered separately
       for each sex. Keep the saved portraits for observations. */
    int male=36,female=48+30;
    for (int j=0;j<4;j++) {
        const MenHero *pc=&u->hero[j];
        if (!pc->name[0]) continue;
        int px=portrait_x(j),py=portrait_y(j);
        int face=pc->portrait;
        if (disguised) face=pc->race==8?face%96:pc->sex?female++:male++;
        men_blit(d,f,1,720+face,2,px,py,-1);
        int hp=pc->max_hp>0?80*pc->hp/pc->max_hp:0;
        box(f,px+44,py,4,80,0xff651629);
        if (hp>0 && hp<=80) box(f,px+44,py+80-hp,4,hp,0xffea8936);
        icon(d,f,pc->items[0],px,py-36);
        icon(d,f,pc->items[1],px+31,py-36);
        if (caster(pc)) men_blit(d,f,2,priest(pc)?205:209,2,px+16,py-36,1);
        if (u->stage==1 && j==u->selected) {
            int ids[18],n=spell_list(pc,ids);
            men_blit(d,f,2,201,2,px-2,py-1,1);
            if (!n) men_text(d,f,px,py+18,47,WHITE,"No spells");
            for (int i=0;i<n && i<5;i++) {
                char label[80];
                int id=ids[i]+(priest(pc)?133:69);
                if (gd_text(men_game(d),id,label,sizeof label)) {
                    if (ids[i]==81) strcpy(label,"Cure Light");
                    men_text(d,f,px-2,py+12+i*12,52,u->field==i?GOLD:WHITE,label);
                }
            }
        }
    }
    men_blit(d,f,2,203,2,193,266,255);
    if (u->message[0]) {
        box(f,35,220,250,38,INK);
        men_text(d,f,39,222,242,WHITE,u->message);
    }
}

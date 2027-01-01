/* Included by main.c after the existing tapestry and serif drawing helpers. */
#ifndef MIST_COMBAT_BUILD
#define MIST_COMBAT_BUILD "v0.3.0-beta.2"
#endif

static int journal_size(const CombatJournal *j) {
    return j->total<LOG_LIMIT ? (int)j->total : LOG_LIMIT;
}
static int journal_page(const CombatJournal *j) { return j->detailed ? 4 : 11; }

static void journal_scroll(CombatJournal *j,int row) {
    int last=journal_size(j)-journal_page(j);
    j->first=row<last ? row : last;
    if (j->first<0) j->first=0;
}

static void open_journal(App *a,bool direct) {
    CombatJournal *j=&a->journal;
    j->open=true;
    j->direct=direct;
    j->notice[0]=0;
    journal_scroll(j,LOG_LIMIT);
}

/* No path, profile settings, player names or save payload in the report. */
static bool export_journal(App *a) {
    CombatJournal *j=&a->journal;
    bool asc=ascending_display(a);
    size_t cap=512+768*journal_size(j);
    char *text=malloc(cap);
    if (!text) return false;
    size_t used=snprintf(text,cap,asc ?
        "MistEngine " MIST_COMBAT_BUILD " / Strahd / Enhanced / Detailed / Ascending AC\n"
        "Simulation seconds since first event (includes rest). Party numbers are positions at the time.\n"
        "Attack = d20 + base + signed modifiers. Meet or beat AC. Automatic results use the checked die (including party die bonuses).\n"
        : "MistEngine " MIST_COMBAT_BUILD " / Strahd / Enhanced / Detailed\n"
        "Simulation seconds since first event (includes rest). Party numbers are positions at the time. Weapon and STR adjust the required roll. Die bonuses adjust d20.\n");
    for (uint64_t k=j->total-journal_size(j);k<j->total;++k) {
        const CombatEvent *e=j->events+k%LOG_LIMIT;
        char line[2*sizeof e->line+1];
        size_t n=0;
        for (size_t i=0;e->line[i];++i) {
            unsigned char who=e->party_name[i];
            if (!who) line[n++]=e->line[i];
            else if (!i || e->party_name[i-1]!=who) { line[n++]='#'; line[n++]='0'+who; }
        }
        line[n]=0;
        int length=snprintf(text+used,cap-used,"\n%llu  +%.3fs  %s\n",(unsigned long long)k+1,
            e->tick*CAMPAIGN_TICK_SECONDS,line);
        if (length<0 || (size_t)length>=cap-used) { free(text); return false; }
        used+=length;
        for (int r=0;r<3;++r) {
            const char *detail=history_row(e,r,asc);
            if (!*detail) continue;
            length=snprintf(text+used,cap-used,"  %s\n",detail);
            if (length<0 || (size_t)length>=cap-used) { free(text); return false; }
            used+=length;
        }
    }
    bool ok=save_combat_export(a->save_path,a->game.directory,text,used,j->notice);
    free(text);
    return ok;
}

static void journal_input(App *a,SDL_Event event) {
    CombatJournal *j=&a->journal;
    int row=j->first, page=journal_page(j);
    j->notice[0]=0;
    if (event.type==SDL_EVENT_MOUSE_WHEEL) {
        float dy=event.wheel.y*(event.wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
        row+=dy>0 ? -1 : dy<0 ? 1 : 0;
    } else switch (event.key.key) {
    case SDLK_UP: --row; break;
    case SDLK_DOWN: ++row; break;
    case SDLK_HOME: row=0; break;
    case SDLK_END: row=LOG_LIMIT; break;
    case SDLK_PAGEUP: row-=page; break;
    case SDLK_PAGEDOWN: row+=page; break;
    case SDLK_D:
        if (!event.key.repeat) {
            j->detailed=!j->detailed;
            if (row+page>=journal_size(j)) row=LOG_LIMIT;
        }
        break;
    case SDLK_E:
        if (event.key.repeat) break;
        if (!j->detailed) strcpy(j->notice,"Press D for Detailed mode before exporting.");
        else if (!j->total) strcpy(j->notice,"There are no events to export.");
        else if (!export_journal(a)) strcpy(j->notice,"Could not write to the save folder.");
        break;
    }
    journal_scroll(j,row);
}

/* Preserve event paging. Long summaries use two lines in the same row. */
static int journal_summary(App *a,const char *s,int y,uint32_t color) {
    if (reading_width(s,18)<=754) {
        reading(a,135,y,754,21,0,s,color);
        return 21;
    }
    char first[sizeof(((CombatEvent *)0)->line)];
    size_t n=strlen(s)/2;
    while (s[n] && s[n]!=' ') ++n;
    if (!s[n]) n=strlen(s)/2;
    memcpy(first,s,n);
    first[n]=0;
    reading(a,135,y,754,16,0,first,color);
    reading(a,135,y+16,754,16,0,s+n+(s[n]==' '),color);
    return 32;
}

static void render_journal(App *a) {
    const CombatJournal *j=&a->journal;
    const uint32_t gold=0xffffd795,cream=0xffffefd3,ink=0xff21151d;
    static const uint32_t colors[]={0xffffc2ab,0xffd0e6ff,0xffcdf6c3,0xffffdf93,0xffffefd3};
    box(a,0,0,SCREEN_W,SCREEN_H,ink);
    inventory_backdrop(a,(Viewport){40,24,880,552});
    reading(a,69,39,300,30,0,"Combat history",gold);
    reading(a,410,46,480,19,2,j->detailed ? "Detailed    /    D   Player view" : "Player view    /    D   Detailed",cream);
    box(a,66,82,828,1,0xffcf985d);
    int size=journal_size(j),end=j->first+journal_page(j);
    if (end>size) end=size;
    if (!size) reading(a,70,270,820,22,1,j->disabled ? "History unavailable." : "No combat recorded yet.",cream);
    for (int i=j->first;i<end;++i) {
        int y=95+(i-j->first)*(j->detailed ? 101 : 36);
        uint64_t k=j->total-size+i;
        const CombatEvent *e=j->events+k%LOG_LIMIT;
        char stamp[32];
        unsigned sec=(unsigned)(e->tick*CAMPAIGN_TICK_SECONDS);
        snprintf(stamp,sizeof stamp,"%02u:%02u",sec/60,sec%60);
        reading(a,67,y+2,61,17,0,stamp,gold);
        int height=journal_summary(a,e->line,y,colors[e->kind]);
        if (j->detailed) {
            int line=y+height+3;
            for (int r=0;r<3;++r) {
                const char *detail=history_row(e,r,ascending_display(a));
                if (!*detail) continue;
                reading(a,135,line,754,18,0,detail,cream);
                line+=19;
            }
            if (i+1<end) box(a,135,y+92,754,1,0xffab6554);
        }
    }
    box(a,66,499,828,1,0xffcf985d);
    char range[80];
    snprintf(range,sizeof range,"%d - %d of %d",size ? j->first+1 : 0,end,size);
    reading(a,68,511,220,18,0,range,gold);
    reading(a,295,511,594,18,2,"Wheel or arrows    /    PgUp    PgDn    Home    End",cream);
    reading(a,68,541,590,18,0,*j->notice ? j->notice : j->detailed ? "E   Export detailed history" :
            "D   View calculations and export options",gold);
    reading(a,665,541,222,18,2,j->direct ? "Esc   Resume" : "Esc   Pause menu",cream);
}

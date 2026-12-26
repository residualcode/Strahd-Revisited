/* Included after the Enhanced reading primitives. The first line can serve
   as a heading. Offsets refer to printable glyphs in the original font. */
enum { PAGE_ROWS=14, PAPER_X=146, PAPER_Y=126, PAPER_STEP=25 };
static char *page_text(App *a) {
    return a->book.count?a->book.entries[a->book.current]:NULL;
}
static void page_reset(PageEditor *e) {
    free(e->undo);
    *e=(PageEditor){0};
}
static int page_width(const char *s,int n) {
    int w=0;
    for (int i=0;i<n;i++) w+=dialogue_glyphs[(unsigned char)s[i]-32].advance;
    return (w*20+21)/22;
}
static int page_end(const char *s,int first) {
    int last=first,space=-1,width=0;
    while (s[last] && s[last]!='\n') {
        int next=dialogue_glyphs[(unsigned char)s[last]-32].advance;
        if ((width+next)*20>655*22) return space>first?space:last;
        width+=next;
        if (s[last++]==' ') space=last;
    }
    return last;
}
static int page_next(const char *s,int end) { return end+(s[end]=='\n'); }
static int page_row(const char *s,int pos) {
    int row=0,first=0;
    for (;;) {
        int end=page_end(s,first);
        if (!s[end] || pos<page_next(s,end)) return row;
        first=page_next(s,end);
        ++row;
    }
}
static int page_start(const char *s,int row) {
    int i=0;
    while (row-->0 && s[i]) i=page_next(s,page_end(s,i));
    return i;
}
static void page_move(PageEditor *e,const char *s,int pos,bool extend) {
    int length=(int)strlen(s);
    e->cursor=pos<0?0:pos>length?length:pos;
    if (!extend) e->mark=e->cursor;
    int row=page_row(s,e->cursor);
    if (row<e->scroll || row>=e->scroll+PAGE_ROWS) e->scroll=(row/PAGE_ROWS)*PAGE_ROWS;
}
static void page_replace(App *a,const char *insert) {
    PageEditor *e=&a->editor;
    Notebook *b=&a->book;
    char *s=page_text(a);
    int left=SDL_min(e->mark,e->cursor),right=SDL_max(e->mark,e->cursor);
    size_t old=strlen(s),len=strlen(insert),n=old-(right-left)+len;
    if (n>BOOK_TEXT || b->bytes-old+n>BOOK_BYTES) { e->message="Entry full. Start another entry."; return; }
    char *next=malloc(n+1);
    if (!next) { e->message="Out of memory. Text unchanged.";return; }
    memcpy(next,s,left);
    memcpy(next+left,insert,len);
    memcpy(next+left+len,s+right,old-right+1);
    free(e->undo);
    e->undo=s;
    b->entries[b->current]=next;
    b->bytes=b->bytes-old+n;
    page_move(e,next,left+(int)len,false);
}
static void page_insert(App *a,const char *text) {
    size_t len=strlen(text);
    if (len>BOOK_TEXT) { a->editor.message="Paste too large";return; }
    char *s=malloc(len+1);
    if (!s) { a->editor.message="Out of memory";return; }
    size_t n=0;
    for (size_t i=0;i<len;i++) {
        unsigned char c=text[i];
        if (c=='\r' && text[i+1]=='\n') continue;
        if (c=='\r') c='\n';
        if (c=='\t') c=' ';
        if ((c<32 && c!='\n') || c>126) {
            a->editor.message="This font supports basic Latin only.";
            free(s);
            return;
        }
        s[n++]=c;
    }
    s[n]=0;
    if (n) page_replace(a,s);
    free(s);
}
static void page_open(App *a,SDL_Window *w,bool direct) {
    PageEditor *e=&a->editor;
    page_reset(e);
    e->direct=direct;
    e->open=true;
    if (!a->book.count && !book_add(&a->book,"",0)) e->message="Cannot create entry";
    if (w && !SDL_StartTextInput(w)) e->message="Keyboard text input unavailable";
}
static void page_change(App *a,int delta) {
    PageEditor *e=&a->editor;
    Notebook *b=&a->book;
    if (!delta) {
        if (!book_add(b,"",0)) { e->message="Cannot create entry";return; }
        b->current=b->count-1;
    } else if (delta<0 && b->current) b->current--;
    else if (delta>0 && b->current+1<b->count) b->current++;
    else return;
    free(e->undo);
    e->undo=NULL;
    e->mark=e->cursor=e->scroll=0;
}
static void page_render(App *a) {
    PageEditor *e=&a->editor;
    char *s=page_text(a),text[768];
    const uint32_t ink=0xff37221b,gold=0xffedc881,red=0xff6a2421;
    box(a,0,0,SCREEN_W,SCREEN_H,0xff180f12);
    inventory_backdrop(a,(Viewport){46,20,868,560});
    box(a,99,81,762,428,0xff341c18);
    box(a,104,86,752,418,0xffac7947);
    box(a,107,89,746,412,0xffddbe86);
    box(a,118,99,724,392,0xffead19e);
    box(a,477,89,6,412,0xffdfc28b);
    box(a,132,110,696,369,0xffead19e);
    reading(a,110,37,390,28,0,"The Adventurer's Journal",gold);
    snprintf(text,sizeof text,"<   Entry %u of %u   >",s?a->book.current+1:0,a->book.count);
    reading(a,579,41,254,21,1,text,gold);
    if (s) {
        int first=page_start(s,e->scroll),caret=page_row(s,e->cursor);
        for (int j=0;j<PAGE_ROWS;j++) {
            int end=page_end(s,first),y=PAPER_Y+j*PAPER_STEP;
            int lo=SDL_max(first,SDL_min(e->cursor,e->mark)),hi=SDL_min(end,SDL_max(e->cursor,e->mark));
            if (hi>lo) box(a,PAPER_X+page_width(s+first,lo-first),y,page_width(s+lo,hi-lo),22,0xffc7a06c);
            snprintf(text,sizeof text,"%.*s",end-first,s+first);
            reading(a,PAPER_X,y,667,20,0,text,first?ink:red);
            if (j+e->scroll==caret) box(a,PAPER_X+page_width(s+first,e->cursor-first),y,2,21,red);
            if (!s[end]) break;
            first=page_next(s,end);
        }
        snprintf(text,sizeof text,"Page %d / %d",1+e->scroll/PAGE_ROWS,1+page_row(s,(int)strlen(s))/PAGE_ROWS);
        reading(a,345,476,266,16,1,text,red);
    }
    static const char *titles[]={"Previous","Next","New entry","Delete entry","Close"};
    for (int i=0;i<5;i++)
        reading(a,102+152*i,517,148,19,1,titles[i],gold);
    const char *hint=e->confirm?"Delete this entry?    Y confirm    Esc cancel":e->message?e->message:
        "PgUp / PgDn   Turn page      Ctrl + N   New      Esc   Close      Save your game to keep notes";
    reading(a,86,547,788,17,1,hint,0xffffedcb);
}
static bool page_event(App *a,SDL_Renderer *renderer,SDL_Event event) {
    PageEditor *e=&a->editor;
    Notebook *b=&a->book;
    char *s=page_text(a);
    SDL_Keycode key=event.type==SDL_EVENT_KEY_DOWN?event.key.key:0;
    if (e->confirm) {
        if (key==SDLK_ESCAPE || key==SDLK_N) e->confirm=false;
        if (key==SDLK_Y && s) {
            b->bytes-=strlen(s)+1;
            free(s);
            --b->count;
            memmove(b->entries+b->current,b->entries+b->current+1,(b->count-b->current)*sizeof *b->entries);
            if (b->current && b->current>=b->count) --b->current;
            free(e->undo);e->undo=NULL;
            e->confirm=false;
            e->scroll=e->cursor=e->mark=0;
        }
        return false;
    }
    if (key==SDLK_ESCAPE) return true;
    if (key || event.type==SDL_EVENT_TEXT_INPUT) e->message=NULL;
    bool cmd=key && (event.key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI));
    bool shift=key && (event.key.mod&SDL_KMOD_SHIFT);
    if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_LEFT
        && SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
        int x=event.button.x,y=event.button.y;
        if (y>=507 && y<545 && x>=102 && x<862) {
            switch ((x-102)/152) {
            case 0: page_change(a,-1);break;
            case 1: page_change(a,1);break;
            case 2: page_change(a,0);break;
            case 3: e->confirm=s!=NULL;break;
            case 4: return true;
            }
        } else if (y>=35 && y<70 && x>=579 && x<833) page_change(a,x<706?-1:1);
        else if (s && y>=PAPER_Y && y<PAPER_Y+PAPER_STEP*PAGE_ROWS) {
            int first=page_start(s,e->scroll+(y-PAPER_Y)/PAPER_STEP),end=page_end(s,first),p=first;
            while (p<end && PAPER_X+page_width(s+first,p+1-first)<=x) ++p;
            page_move(e,s,p,false);
        }
        return false;
    }
    if (cmd && key==SDLK_N) {page_change(a,0);return false;}
    if (!s) return false;
    if (event.type==SDL_EVENT_TEXT_INPUT) {page_insert(a,event.text.text);return false;}
    if (event.type==SDL_EVENT_MOUSE_WHEEL) {
        int last=page_row(s,(int)strlen(s));
        e->scroll=SDL_clamp(e->scroll-(int)(3*event.wheel.y),0,last/PAGE_ROWS*PAGE_ROWS);
        return false;
    }
    if (!key) return false;
    int len=(int)strlen(s),p=e->cursor,lo=SDL_min(p,e->mark),hi=SDL_max(p,e->mark);
    if (cmd && (key==SDLK_C || key==SDLK_X)) {
        if (hi>lo) {
            char saved=s[hi];s[hi]=0;
            bool ok=SDL_SetClipboardText(s+lo);
            s[hi]=saved;
            if (ok && key==SDLK_X) page_replace(a,"");
        }
    } else if (cmd && key==SDLK_V) {
        char *clip=SDL_GetClipboardText();
        if (clip) page_insert(a,clip);
        SDL_free(clip);
    } else if (cmd && key==SDLK_Z && e->undo) {
        b->bytes=b->bytes-len+strlen(e->undo);
        b->entries[b->current]=e->undo;e->undo=s;
        page_move(e,page_text(a),(int)strlen(page_text(a)),false);
    } else if (cmd && key==SDLK_A) {e->mark=0;page_move(e,s,len,true);}
    else if (cmd && key==SDLK_DELETE) e->confirm=true;
    else if (cmd && (key==SDLK_LEFT || key==SDLK_RIGHT)) page_change(a,key==SDLK_LEFT?-1:1);
    else if (key==SDLK_RETURN || key==SDLK_KP_ENTER) page_replace(a,"\n");
    else if (key==SDLK_BACKSPACE || key==SDLK_DELETE) {
        if (lo==hi) e->mark=key==SDLK_BACKSPACE?SDL_max(p-1,0):SDL_min(p+1,len);
        if (e->mark!=p) page_replace(a,"");
    } else if (key==SDLK_LEFT || key==SDLK_RIGHT)
        page_move(e,s,key==SDLK_LEFT?(shift?p:lo)-(shift||lo==hi):(shift?p:hi)+(shift||lo==hi),shift);
    else if (key==SDLK_HOME || key==SDLK_END || key==SDLK_UP || key==SDLK_DOWN ||
             key==SDLK_PAGEUP || key==SDLK_PAGEDOWN) {
        int row=page_row(s,p),first=page_start(s,row);
        if (key==SDLK_HOME) p=cmd?0:first;
        else if (key==SDLK_END) p=cmd?len:page_end(s,first);
        else {
            int step=(key==SDLK_UP?-1:key==SDLK_DOWN?1:key==SDLK_PAGEUP?-PAGE_ROWS:PAGE_ROWS);
            int next=page_start(s,SDL_max(0,row+step));
            p=SDL_min(next+p-first,page_end(s,next));
        }
        page_move(e,s,p,shift);
    }
    return false;
}

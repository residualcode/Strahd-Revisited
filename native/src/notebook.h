/* Supplemental player writing. Never part of adventure_fields or a simulation hash. */
enum { BOOK_TEXT=65535, BOOK_ENTRIES=16384, BOOK_PINS=CHART_AREAS*CHART_SIDE*CHART_SIDE,
       BOOK_BYTES=32*1024*1024 };
typedef struct {
    char **entries;
    ChartNote *pins;
    unsigned count,current,capacity,note_count,note_capacity,bytes;
    uint32_t speakers;
    bool damaged;
} Notebook;
static inline void book_clear(Notebook *b) {
    for (unsigned i=0;i<b->count;i++) free(b->entries[i]);
    free(b->entries);
    free(b->pins);
    *b=(Notebook){0};
}
static inline bool book_add(Notebook *b,const char *s,size_t n) {
    if (b->count>=BOOK_ENTRIES || n>BOOK_TEXT || n+1>BOOK_BYTES-b->bytes) return false;
    if (b->count==b->capacity) {
        unsigned cap=b->capacity?2*b->capacity:8;
        char **next=realloc(b->entries,cap*sizeof *next);
        if (!next) return false;
        b->entries=next;
        b->capacity=cap;
    }
    char *text=malloc(n+1);
    if (!text) return false;
    memcpy(text,s,n);
    text[n]=0;
    b->entries[b->count++]=text;
    b->bytes+=n+1;
    return true;
}
static inline bool book_pin(Notebook *b,ChartNote n) {
    if (b->note_count>=BOOK_PINS) return false;
    if (b->note_count==b->note_capacity) {
        unsigned cap=b->note_capacity?2*b->note_capacity:64;
        ChartNote *next=realloc(b->pins,cap*sizeof *next);
        if (!next) return false;
        b->pins=next;
        b->note_capacity=cap;
    }
    b->pins[b->note_count++]=n;
    return true;
}

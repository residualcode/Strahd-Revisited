/* Slot + exact native payload identity. Stage writing before publishing the save.
   An interrupted save leaves the old payload selecting its previous generation. */
static bool book_path(char *out,const char *slot,const SaveCodec *c) {
    uint64_t id=UINT64_C(14695981039346656037);
    for (size_t i=0;i<c->offset;i++) id=(id^c->bytes[i])*UINT64_C(1099511628211);
    int n=snprintf(out,SAVE_PATH_SIZE,"%s.%016llx.book",slot,(unsigned long long)id);
    return n>0 && n<SAVE_PATH_SIZE;
}
static bool book_atomic(const char *path,const uint8_t *data,size_t size) {
    char tmp[SAVE_PATH_SIZE];
    FILE *f=open_temp(path,tmp);
    if (!f) return false;
    bool ok=fwrite(data,1,size,f)==size && !fflush(f);
    if (fclose(f)) ok=false;
    if (ok) ok=publish(tmp,path,true)==SAVE_OK;
    remove_temp(tmp);
    return ok;
}
enum { BOOK_MAX_WIRE=BOOK_BYTES+BOOK_PINS*sizeof(ChartNote)+64 };
static uint8_t *book_read_bytes(const char *path,size_t *size) {
    if (file_status(path)!=SAVE_OCCUPIED) return NULL;
    FILE *f=open_read(path);
    if (!f) return NULL;
    long n=fseek(f,0,SEEK_END)?-1:ftell(f);
    uint8_t *data=n>=28 && n<=BOOK_MAX_WIRE?malloc((size_t)n):NULL;
    if (data && (fseek(f,0,SEEK_SET) || fread(data,1,n,f)!=(size_t)n)) { free(data);data=NULL; }
    fclose(f);
    if (data) *size=n;
    return data;
}
static bool book_backup_path(char *backup,const char *path) {
    int n=snprintf(backup,SAVE_PATH_SIZE,"%s.previous",path);
    return n>0 && n<SAVE_PATH_SIZE;
}
static bool book_store(const char *slot,const SaveCodec *c,const Notebook *b) {
    char path[SAVE_PATH_SIZE],backup[SAVE_PATH_SIZE];
    if (!book_path(path,slot,c) || !book_backup_path(backup,path)) return false;
    SaveResult status=file_status(path);
    if (status!=SAVE_EMPTY && status!=SAVE_OCCUPIED) return false;
    if (status==SAVE_EMPTY && !b->count && !b->note_count && !b->speakers
        && file_status(backup)==SAVE_EMPTY) return true;
    size_t pins=b->note_count*sizeof(ChartNote),size=28+pins+b->bytes;
    if (size>BOOK_MAX_WIRE) return false;
    uint8_t *data=calloc(1,size);
    if (!data) return false;
    memcpy(data,"MBOOK01",7);
    little_endian(data+12,4,b->speakers,false);
    little_endian(data+16,4,b->count,false);
    little_endian(data+20,4,b->current,false);
    little_endian(data+24,4,b->note_count,false);
    if (pins) memcpy(data+28,b->pins,pins);
    size_t pos=28+pins;
    for (unsigned i=0;i<b->count;i++) {
        size_t n=strlen(b->entries[i])+1;
        if (n>size-pos) { free(data);return false; }
        memcpy(data+pos,b->entries[i],n);
        pos+=n;
    }
    little_endian(data+8,4,crc32(UINT32_MAX,data+12,size-12),false);
    bool ok=pos==size;
    if (ok && status==SAVE_OCCUPIED && !b->damaged) {
        size_t oldsize=0;
        uint8_t *old=book_read_bytes(path,&oldsize);
        if (old && oldsize==size && !memcmp(data,old,size)) { free(old);free(data);return true; }
        ok=old && book_atomic(backup,old,oldsize);
        free(old);
    }
    if (ok) ok=book_atomic(path,data,size);
    free(data);
    return ok;
}
static bool book_decode(Notebook *b,uint8_t *data,size_t size) {
    if (memcmp(data,"MBOOK01",8) ||
        little_endian(data+8,4,0,true)!=crc32(UINT32_MAX,data+12,size-12)) return false;
    b->speakers=little_endian(data+12,4,0,true);
    unsigned count=little_endian(data+16,4,0,true),pins=little_endian(data+24,4,0,true);
    b->current=little_endian(data+20,4,0,true);
    if (count>BOOK_ENTRIES || (b->current && b->current>=count) || pins>BOOK_PINS ||
        pins>(size-28)/sizeof(ChartNote)) return false;
    size_t pos=28;
    for (unsigned i=0;i<pins;i++) {
        ChartNote n;
        memcpy(&n,data+pos,sizeof n);
        pos+=sizeof n;
        if (n.level>=CHART_AREAS || n.x>=CHART_SIDE || n.y>=CHART_SIDE || !n.label[0] ||
            n.label[CHART_LABEL]) return false;
        for (char *p=n.label;*p;p++) if (*p<32 || *p>126) return false;
        if (!book_pin(b,n)) return false;
    }
    for (unsigned i=0;i<count;i++) {
        uint8_t *end=memchr(data+pos,0,size-pos);
        if (!end) return false;
        for (uint8_t *p=data+pos;p<end;p++) if (*p!='\n' && (*p<32 || *p>126)) return false;
        if (!book_add(b,(char *)data+pos,end-(data+pos))) return false;
        pos=end-data+1;
    }
    return pos==size;
}
static void book_load(Notebook *b,const char *directory,unsigned slot,SaveCodec c) {
    char native[SAVE_PATH_SIZE],path[SAVE_PATH_SIZE],backup[SAVE_PATH_SIZE];
    c.offset=c.size;
    if (!slot_path(directory,slot,native) || !book_path(path,native,&c)
        || !book_backup_path(backup,path)) return;
    /* A missing current generation is recoverable too. Only try the
       previous generation belonging to this exact slot and payload. */
    if (file_status(path)==SAVE_EMPTY && file_status(backup)==SAVE_EMPTY) return;
    for (int attempt=0;attempt<2;attempt++) {
        size_t size=0;
        uint8_t *data=book_read_bytes(attempt?backup:path,&size);
        bool ok=data && book_decode(b,data,size);
        free(data);
        if (ok) { b->damaged=attempt!=0;return; }
        book_clear(b);
    }
    b->damaged=true;
}

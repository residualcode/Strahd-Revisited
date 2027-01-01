/* Private, opt-in. Timestamps on the main thread only. Worker bands
   overlap, so their wall time belongs to one inclusive scene interval. */
enum { FRAME_HISTORY=36000, FRAME_WINDOW=120 };
typedef struct {
    Uint64 begin,input,simulation,render,upload,submit,present,end;
    Uint64 actors,world,scene;
    unsigned area,profile,width,height,refresh;
    int vsync;
    char backend[24];
    unsigned participants,lights,rain,hostiles;
    Uint64 join;
    double x,y,yaw,pitch;
    char graphics[FX_COUNT+1];
} FrameTiming;

typedef struct {
    Uint64 origin,number;
    FrameTiming sample[FRAME_HISTORY];
} FrameHistory;

static FrameTiming *measuring_frame;

static int compare_interval(const void *a,const void *b) {
    Uint64 x=*(const Uint64 *)a,y=*(const Uint64 *)b;
    return (x>y)-(x<y);
}

/* Calculate rolling figures at export time, never while playing. */
static void export_frames(const FrameHistory *history,const char *path,const char *original) {
    Uint64 first=history->number>FRAME_HISTORY ? history->number-FRAME_HISTORY : 0;
    size_t size=640*(size_t)(history->number-first)+512;
    char *text=malloc(size);
    if (!text) return;
    size_t used=snprintf(text,size,
        "frame,elapsed_us,profile,area,backend,width,height,hz_x100,vsync,input_us,simulation_us,actors_us,"
        "draw_us,world_us,scene_us,upload_us,submit_us,present_us,limit_us,return_interval_us,fps120,p95_us,p99_us,"
        "loop_us,participants,join_us,lights,rain_pct,hostiles,x,y,yaw,pitch,graphics\n");
    Uint64 intervals[FRAME_WINDOW]={0},last=0,sum=0;
    for (Uint64 i=first;i<history->number;i++) {
        const FrameTiming *t=&history->sample[i%FRAME_HISTORY];
        Uint64 interval=last ? t->present-last : 0;
        last=t->present;
        unsigned n=(unsigned)(i-first);
        if (n>FRAME_WINDOW) n=FRAME_WINDOW;
        if (n) {
            unsigned slot=(i-first-1)%FRAME_WINDOW;
            sum-=intervals[slot];
            intervals[slot]=interval;
            sum+=interval;
        }
        Uint64 sorted[FRAME_WINDOW]={0};
        memcpy(sorted,intervals,n*sizeof(*sorted));
        qsort(sorted,n,sizeof(*sorted),compare_interval);
#define FRAME_US(dt) ((unsigned long long)((dt)/1000))
        int len=snprintf(text+used,size-used,
            "%llu,%llu,%u,%u,%s,%u,%u,%u,%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%u,%llu,%llu,"
            "%llu,%u,%llu,%u,%u,%u,%.5f,%.5f,%.6f,%.6f,%s\n",
            (unsigned long long)i,FRAME_US(t->begin-history->origin),t->profile,t->area,t->backend,
            t->width,t->height,t->refresh,t->vsync,FRAME_US(t->input-t->begin),
            FRAME_US(t->simulation-t->input),FRAME_US(t->actors),FRAME_US(t->render-t->simulation),
            FRAME_US(t->world),FRAME_US(t->scene),FRAME_US(t->upload-t->render),
            FRAME_US(t->submit-t->upload),FRAME_US(t->present-t->submit),FRAME_US(t->end-t->present),
            FRAME_US(interval),sum ? (unsigned)(n*1000000000ULL/sum) : 0,
            FRAME_US(sorted[n ? (95*n-1)/100 : 0]),FRAME_US(sorted[n ? (99*n-1)/100 : 0]),
            FRAME_US(t->end-t->begin),t->participants,FRAME_US(t->join),t->lights,t->rain,
            t->hostiles,t->x,t->y,t->yaw,t->pitch,t->graphics);
#undef FRAME_US
        if (len<=0 || (size_t)len>=size-used) { free(text); return; }
        used+=len;
    }
    char result[96];
    if (!save_frame_trace(path,original,text,used,result)) fprintf(stderr,"Frame export failed.\n");
    free(text);
}

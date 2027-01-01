/* Transient, per active map. The largest shipped placement list has 90
   actors. No pointers into maps, save records, or shared combat state. */
enum { HUNT_ACTORS=96, HUNT_MEMORY=64, HUNT_RADIUS=20, HUNT_SIDE=41,
       HUNT_CELLS=HUNT_SIDE*HUNT_SIDE, HUNT_LIMIT=640, HUNT_PATH=40,
       HUNT_BUDGET=2 };
typedef struct {
    int32_t x,y;
    uint32_t record;
    uint8_t type, life, next, length, retry, stalled;
    bool visible, grid, pending, reserved, provoked;
    uint8_t path[HUNT_PATH];
} HuntTrack;
typedef struct { double x,y,r; } HuntBox;
typedef struct {
    HuntTrack tracks[HUNT_ACTORS];
    unsigned cursor, remaining;
    /* Shared by successive searches on the simulation thread. */
    uint16_t queue[HUNT_CELLS];
    uint8_t back[HUNT_CELLS];
    HuntBox blocks[HUNT_ACTORS+1];
#ifdef HUNT_DIAGNOSTICS
    unsigned searches, visited, largest, reused, failed, strides;
#endif
} HuntState;

#ifndef MIST_OPENING_SCENE_H
#define MIST_OPENING_SCENE_H

/* CODE.2 +21f70. This is a presentation camera. The adventuring party
   stays at its last pickup until the original load boundary. */
enum { MIST_STILLS = 22, MIST_LOAD = 20 };
typedef enum { MIST_IDLE, MIST_WALK, MIST_WAIT, MIST_NIGHT, MIST_FILM } MistStage;
typedef struct {
    MistStage stage;
    double x, y, elapsed;
    int heading;
    unsigned axis, hour, frame;
    bool stepping;
} Mist;

static int mist_turn(int h, int target) {
    if (target == 90) {
        if (h >= 85 && h <= 95) return 90;
        if (h > 90 && h < 270) return h-10;
        return h > 80 ? 90 : h+10;
    }
    if (target == 270) {
        if (h >= 265 && h <= 275) return 270;
        if (h < 90) return 275;
        return h > 270 ? h-10 : h+10;
    }
    if (target == 180) {
        if (h >= 175 && h <= 185) return 180;
        return h > 180 ? h-10 : h+10;
    }
    if (!target) return h < 10 || h > 355 ? 0 : h-10;
    /* Final turn to original bearing 213. */
    if (h >= 210 && h <= 220) return 213;
    if (h >= 180 && h < 210) return h+10 >= 210 ? 213 : h+10;
    h = (h+350)%360;
    return h <= 220 ? 213 : h;
}

static void mist_walk(Mist *m) {
    while (m->axis < 3) {
        int goal = m->axis == 0 ? 23 : 7;
        double *coordinate = m->axis == 0 ? &m->x : &m->y;
        int target = m->axis == 0 ? ((int)m->x > 23 ? 90 : 270)
                   : m->axis == 1 ? ((int)m->y > 7 ? 180 : 0) : 213;
        /* Keep the same movement direction through the last step. */
        if (m->stepping && *coordinate == goal+0.5) {
            m->stepping = false;
            ++m->axis;
            continue;
        }
        if (m->heading != target) {
            m->heading = mist_turn(m->heading,target);
            return;
        }
        if (m->axis < 2) {
            int tile = (int)*coordinate;
            *coordinate = tile+0.5;
            if (tile != goal) {
                m->stepping = true;
                *coordinate += tile < goal ? 1 : -1;
                return;
            }
        }
        ++m->axis;
    }
    m->stage = MIST_WAIT;
}

#endif

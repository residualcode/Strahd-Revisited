#ifndef MIST_ATMOSPHERE_H
#define MIST_ATMOSPHERE_H

/* The host resolves light identities and line of sight. The compositor
   only reads view data, a visible depth plane and camera-local sources. */
#include <math.h>
#include <stdint.h>
#include <stdbool.h>

enum { ATM_LIGHTS = 4, ATM_RADIUS = 3, ATM_CELLS = 2*ATM_RADIUS+1 };
typedef struct {
    float forward, right, up, strength;
    int x0, y0;
    bool visible[ATM_CELLS][ATM_CELLS];
} AtmosLight;

typedef struct {
    unsigned lighting, fog, volume, count;
    bool outside;
    float phase;
    AtmosLight lights[ATM_LIGHTS];
} Atmosphere;

static inline float atm_unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static inline unsigned atm_byte(float x) { return x > 255 ? 255 : (unsigned)(x+0.5f); }

/* Smooth periodic ridges anchored to world coordinates. */
static inline float atm_ridge(float x) {
    float p = x-floorf(x);
    float t = 4*p*(1-p);
    return t*t;
}

static inline float atm_bank(float x, float y, float z, float phase) {
    float ground = atm_unit(1.0f-z*1.35f);
    float wisps = atm_ridge(0.083f*x+0.127f*y+0.14f*z+phase)
                * atm_ridge(0.19f*x-0.09f*y-0.41f*z-phase*0.5f);
    return (0.18f+ground*ground)*(0.18f+wisps);
}

static inline bool atm_lit(const AtmosLight *l, float x, float y) {
    int u = (int)floorf(x)-l->x0, v = (int)floorf(y)-l->y0;
    return (unsigned)u < ATM_CELLS && (unsigned)v < ATM_CELLS && l->visible[v][u];
}

static void atmosphere_apply(const Atmosphere *field, const SceneCamera *camera,
                             uint32_t *pixels, unsigned stride, const float *depth) {
    float dx = (float)cos(camera->yaw), dy = (float)sin(camera->yaw);
    float ox = (float)camera->x, oy = (float)camera->y, eye = (float)camera->eye_height;
    float strength = field->lighting == 1 ? 0.54f : 1.0f;
    float scattering = field->volume == 1 ? 0.52f : 1.0f;
    for (unsigned y = 0; y < camera->height; ++y) {
        SceneSlope slope = scene_slope(camera,y+0.5);
        if (slope.forward <= 0) continue;
        float rise = (float)(slope.rise/slope.forward);
        float step = (float)(1/(camera->focal*slope.forward));
        for (unsigned x = 0; x < camera->width; ++x) {
            float right = (x+0.5f-0.5f*camera->width)*step;
            float d = depth[y*camera->width+x];
            float rx = dx-dy*right, ry = dy+dx*right;
            float warm = 0, haze = 0, glow = 0;
            for (unsigned j = 0; j < field->count; ++j) {
                const AtmosLight *l = &field->lights[j];
                if (field->lighting && fabsf(l->forward-d) < ATM_RADIUS) {
                    float f = l->forward-d, r = l->right-d*right, h = l->up-d*rise;
                    float dist2 = f*f+r*r+h*h;
                    /* Bias into the viewer's cell for samples exactly on masonry. */
                    if (dist2 < 9 && atm_lit(l,ox+rx*(d-0.002f),oy+ry*(d-0.002f))) {
                        float t = 1-dist2/9;
                        warm += l->strength*t*t/(1+dist2*1.35f);
                    }
                }
                if (field->volume) {
                    /* Compact scattering lobe, clipped at the visible surface.
                       Only a source with a clear path to the eye can contribute. */
                    float k = (l->forward+right*l->right+rise*l->up)/(1+right*right+rise*rise);
                    if (k <= 0 || k > d+0.45f) continue;
                    float u = k-l->forward, v = k*right-l->right, w = k*rise-l->up;
                    float dist2 = u*u+v*v+w*w;
                    if (dist2 < 0.42f) {
                        float t = 1-dist2/0.42f;
                        glow += l->strength*t*t*atm_unit((d-k+0.45f)*1.5f)/(1+dist2*25);
                    }
                }
            }
            if (field->fog && d > 1.6f) {
                float reach = d < 16 ? d : 16;
                float fade = (reach-1.6f)/(reach+3.5f);
                float low = atm_unit(1-eye-rise*reach);
                float sky = 1-0.72f*atm_unit(rise*4);
                haze = fade*sky*(0.46f+0.17f*low);
            }
            if (field->fog == 1) haze *= 0.55f;
            if (field->volume && field->outside && d > 1.6f) {
                /* A bounded midpoint integral through moving ground mist.
                   Low takes one sample, high takes three. */
                float end = d < 12 ? d : 12;
                float length = end-1.6f;
                float mid = 1.6f+0.5f*length;
                float sum = atm_bank(ox+rx*mid,oy+ry*mid,eye+rise*mid,field->phase);
                if (field->volume == 2) {
                    length *= 1.0f/3;
                    float a = mid-length, b = mid+length;
                    sum += atm_bank(ox+rx*a,oy+ry*a,eye+rise*a,field->phase);
                    sum += atm_bank(ox+rx*b,oy+ry*b,eye+rise*b,field->phase);
                }
                haze += sum*length*0.097f*scattering;
            }
            if (!(warm || glow || haze)) continue;
            uint32_t p = pixels[y*stride+x];
            float r = (p>>16)&255, g = (p>>8)&255, b = p&255;
            float lit = strength*warm;
            r += (r*1.12f+24)*lit;
            g += (g*0.54f+10)*lit;
            b += (b*0.12f+2)*lit;
            haze = haze > 0.62f ? 0.62f : haze;
            glow *= scattering*(1+haze);
            r += (142-r)*haze + glow*106;
            g += (151-g)*haze + glow*63;
            b += (171-b)*haze + glow*24;
            pixels[y*stride+x] = 0xff000000u | atm_byte(r)<<16 | atm_byte(g)<<8 | atm_byte(b);
        }
    }
}
#endif

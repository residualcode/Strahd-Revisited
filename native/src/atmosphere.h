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
    float radius2, axis_f, axis_r;
    int x0, y0;
    bool fire;
    uint32_t hue; /* Zero preserves the original hearth response. */
    bool visible[ATM_CELLS][ATM_CELLS];
} AtmosLight;

typedef struct {
    unsigned lighting, fog, volume, count, fall;
    bool outside;
    float phase, rain, wet, daybeam, beam_left, beam_right;
    float ground, drift_x, drift_y;
    bool layered, particles;
    const float *edge;
    bool taper_boundary;
    unsigned veils;
    float veil_time;
    float night;
    bool woods;
    const Woodland *region, *drifting;
    AtmosLight lights[ATM_LIGHTS+9];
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

/* Integrate two moving layers against the actual fog face, including
   silhouettes behind it. The strongest opacity begins at the wall. */
static inline float poison_bank(float x,float y,float z,float phase) {
    float bend=atm_ridge(.19f*x-.13f*y+.28f*z+phase);
    float roll=atm_ridge(.061f*x+.175f*y+.36f*z-.5f*phase+.21f*bend);
    float wisp=atm_ridge(.37f*x+.29f*y-.54f*z+phase+.25f*roll);
    return .44f*roll+.34f*bend+.22f*wisp;
}

/* Conservative horizontal bounds in the same forward/right basis as
   scene_slope. Widen to the whole view when the beam crosses the eye. */
static void beam_span(Atmosphere *f,const SceneCamera *camera) {
    float dx=cos(camera->yaw),dy=sin(camera->yaw);
    f->beam_left=INFINITY;
    f->beam_right=-INFINITY;
    for (unsigned j=0;j<4;j++) {
        float along=(j&1) ? 2.1f : 0;
        float x=23.5f+.29f*along+((j&2) ? .34f : -.34f)-camera->x;
        float y=6+along-camera->y;
        float forward=x*dx+y*dy;
        if (forward<=.01f) {
            f->beam_left=-INFINITY;
            f->beam_right=INFINITY;
            return;
        }
        float right=(x*dy-y*dx)/forward;
        f->beam_left=fminf(f->beam_left,right);
        f->beam_right=fmaxf(f->beam_right,right);
    }
}

static void atmosphere_apply(const Atmosphere *field, const SceneCamera *camera,
                             uint32_t *pixels, unsigned stride, const float *depth,
                             unsigned first, unsigned end) {
    float dx = (float)cos(camera->yaw), dy = (float)sin(camera->yaw);
    float ox = (float)camera->x, oy = (float)camera->y, eye = (float)camera->eye_height;
    float strength = field->lighting == 1 ? 0.54f : 1.0f;
    float scattering = field->volume == 1 ? 0.52f : 1.0f;
    for (unsigned y = first; y < end; ++y) {
        SceneSlope slope = scene_slope(camera,y+0.5);
        if (slope.forward <= 0) continue;
        float rise = (float)(slope.rise/slope.forward);
        float step = (float)(1/(camera->focal*slope.forward));
        for (unsigned x = 0; x < camera->width; ++x) {
            float right = (x+0.5f-0.5f*camera->width)*step;
            float d = depth[y*camera->width+x];
            float rx = dx+dy*right, ry = dy-dx*right;
            float warm = 0, haze = 0, glow = 0, red=0, green=0, blue=0;
            for (unsigned j = 0; j < field->count; ++j) {
                const AtmosLight *l = &field->lights[j];
                if (field->lighting && fabsf(l->forward-d) < ATM_RADIUS) {
                    float f = l->forward-d, r = l->right-d*right, h = l->up-d*rise;
                    float dist2 = f*f+r*r+h*h;
                    /* Bias into the viewer's cell for samples exactly on masonry. */
                    float radius2=l->radius2 ? l->radius2 : 9;
                    if (dist2 < radius2 && atm_lit(l,ox+rx*(d-0.002f),oy+ry*(d-0.002f))) {
                        float t = 1-dist2/radius2;
                        if (l->axis_f || l->axis_r)
                            t*=atm_unit(1.3f-.72f*(l->axis_f*f+l->axis_r*r));
                        float power=l->strength*t*t/(1+dist2*1.35f);
                        if (!l->hue) warm+=power;
                        else {
                            red+=power*(l->hue>>16&255);
                            green+=power*(l->hue>>8&255);
                            blue+=power*(l->hue&255);
                        }
                    }
                }
                if (field->volume && !l->hue) {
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
            float edge=field->edge ? field->edge[x] : 0;
            if (!(field->ground || field->daybeam || field->wet || field->rain || red || warm || glow || haze || edge || field->woods || field->drifting || field->region)) continue;
            uint32_t p = pixels[y*stride+x];
            float r = (p>>16)&255, g = (p>>8)&255, b = p&255;
            if (field->daybeam>0 && right>=field->beam_left && right<=field->beam_right) {
                /* Closest visible point to a narrow sloping beam. The
                   depth limit clips the light against walls and sprites. */
                float u=ox-23.5f-.29f*(oy-6), v=eye-2.29f+.94f*(oy-6);
                float du=rx-.29f*ry, dv=rise+.94f*ry;
                float t=fminf(d,fmaxf(0,-(u*du+v*dv)/(.0001f+du*du+dv*dv)));
                float along=oy+ry*t-6;
                if (along>0 && along<2.1f) {
                    float side=u+du*t, height=v+dv*t;
                    float lobe=atm_unit(1-(side*side+height*height)*32/(1+along));
                    float shaft=field->daybeam*atm_unit(1.25f-along*.60f)*lobe*lobe;
                    r+=shaft*45; g+=shaft*62; b+=shaft*85;
                }
            }
            if (red) {
                /* Local pigment response. No screen flash, and no
                   white additive wash over bright original spell art. */
                float peak=fmaxf(red,fmaxf(green,blue));
                if (peak>430) {
                    float scale=430/peak;
                    red*=scale; green*=scale; blue*=scale;
                }
                r+=strength*red*(.39f+.0017f*r)*(1-r/256);
                g+=strength*green*(.39f+.0017f*g)*(1-g/256);
                b+=strength*blue*(.39f+.0017f*b)*(1-b/256);
            }
            /* Plain Woods still have ground mist, even with no optional
               lights or fog. Leave those colours untouched until the veil. */
            if (warm || glow || haze) {
                float lit = strength*warm;
                r += (r*1.12f+24)*lit;
                g += (g*0.54f+10)*lit;
                b += (b*0.12f+2)*lit;
                if (field->region) haze*=field->region->haze*(1-.63f*field->night);
                haze = haze > 0.62f ? 0.62f : haze;
                glow *= scattering*(1+haze);
                r += (142-r)*haze + glow*106;
                g += (151-g)*haze + glow*63;
                b += (171-b)*haze + glow*24;
            }
            if (field->region) {
                float daylight=1-field->night, sun=field->region->warmth*daylight;
                float cool=(1-field->region->warmth)*daylight;
                r*=1+.09f*sun-.14f*cool;
                g*=1+.10f*sun-.04f*cool;
                b*=1-.04f*sun+.13f*cool;
            }
            if (field->drifting && d>2) {
                float reach=fminf(d,14), z=eye+rise*reach;
                if (z<1.6f) {
                    float bank=atm_bank(ox+rx*reach,oy+ry*reach,z,field->phase);
                    float amount=atm_unit((reach-2)*.14f)*atm_unit(1.6f-z)
                        *(.025f+field->drifting->mist*.24f)*(.18f+bank);
                    float light=.98f-.72f*field->night;
                    unsigned air=field->drifting->air;
                    r+=(((air>>16)&255)*light-r)*amount;
                    g+=(((air>>8)&255)*light-g)*amount;
                    b+=((air&255)*light-b)*amount;
                }
            }
            if (field->woods && d>1.3f) {
                float reach=fminf(d,16), z=eye+rise*reach;
                float air=atm_unit((reach-1.3f)*.085f);
                float low=z < 1.3f ? atm_unit(1.3f-z)*atm_bank(ox+rx*reach,oy+ry*reach,z,field->phase) : 0;
                float lum=1-.71f*field->night;
                if (field->region) {
                    unsigned c=field->region->air;
                    float veil=air*field->region->mist*(1+low*.5f);
                    r+=(((c>>16)&255)*lum-r)*veil;
                    g+=(((c>>8)&255)*lum-g)*veil;
                    b+=((c&255)*lum-b)*veil;
                } else {
                    float veil=air*(.48f+low*.3f);
                    r+=(69*lum-r)*veil; g+=(82*lum-g)*veil; b+=(90*lum-b)*veil;
                }
            }
            /* A second, much lower component of the existing veil. Sample
               above the visible foot of the ray. The field bends around
               broad ridges instead of marching along a single world axis. */
            if (field->ground && d>1.65f && rise<.22f) {
                float reach=fminf(17,d)*.91f, z=eye+rise*reach;
                if (z<1.17f) {
                    float u=ox+rx*reach-field->drift_x;
                    float v=oy+ry*reach-field->drift_y;
                    float curl=atm_ridge(.081f*u-.133f*v+.013f*field->drift_x);
                    float bank=atm_ridge(.052f*u+.044f*v+.155f*curl+.16f*z);
                    if (field->layered)
                        bank*=.46f+.54f*atm_ridge(.152f*v+.044f*u+.31f*curl-.2f*z+.12f*field->drift_y);
                    float low=atm_unit((.52f+.42f*bank+.22f*curl-z)*1.75f);
                    float veil=field->ground*atm_unit((reach-1.5f)*.16f)*low*low*bank;
                    float light=1-.58f*field->night;
                    r+=(150*light-r)*veil; g+=(161*light-g)*veil; b+=(168*light-b)*veil;
                }
            }
            if (field->wet && fabsf(eye+rise*d)<.012f) {
                /* Matte ground only. Leave vertical surfaces and silhouettes clear. */
                float damp=field->wet*(.09f+.10f*atm_ridge(.77f*(ox+rx*d)+.46f*(oy+ry*d)));
                r*=1-damp; g*=1-.76f*damp; b*=1-.46f*damp;
            }
            if (field->rain) {
                float veil=field->rain*atm_unit((d-2)*.061f)*.24f;
                float dusk=1-.73f*field->night;
                r+=(76*dusk-r)*veil; g+=(87*dusk-g)*veil; b+=(104*dusk-b)*veil;
            }
            if (edge<0 && d>=-edge-.002f) {
                /* Distant trunks rooted beyond the opening, never in the
                   collision map. Projection shares the original column ray. */
                float behind=3-edge;
                float strand=atm_ridge((ox+rx*behind)*1.23f+(oy+ry*behind)*.72f);
                float low=atm_unit(1.3f-(eye+rise*behind)*.24f);
                float shadow=.14f+.42f*atm_unit((strand-.82f)*6)*low;
                float tint=(1-.63f*field->night)*(1-shadow);
                r+=(47*tint-r)*low*.68f; g+=(64*tint-g)*low*.68f; b+=(62*tint-b)*low*.68f;
            }
            if (edge>0 && d>edge-2.6f) {
                float wx=ox+rx*edge, wy=oy+ry*edge, z=eye+rise*edge;
                float back=poison_bank(wx,wy,z,field->phase);
                float near=fmaxf(.05f,edge-1.1f);
                float front=poison_bank(ox+rx*near,oy+ry*near,eye+rise*near,field->phase+1);
                float veil=atm_unit(1+(d-edge)/2.6f);
                float layer=atm_unit(1.55f-.48f*z+.6f*(back-.5f));
                /* On the two church maps fade the last eight cells of
                   the perimeter query. Actual collision and sprite depth
                   still use the original edge. */
                if (field->taper_boundary) veil*=atm_unit((32-edge)*.125f);
                float amount=layer*veil*veil*(.61f+.22f*front+.16f*back);
                float light=(.48f+.68f*back+.32f*front)*(1-.68f*field->night);
                if (field->veils) {
                    /* Two depths moving against the wind. Every phase term
                       completes whole periods before veil_time wraps. Keep
                       nearby actors legible in front of the actual contact. */
                    float t=field->veil_time;
                    float far=edge+2.35f;
                    float deep=poison_bank(ox+rx*far,oy+ry*far,eye+rise*far,-t);
                    float bent=.48f*deep+.34f*back+.18f*front;
                    float band=atm_ridge(.41f*z+.96f*bent+.25f*t);
                    float fog=.47f+.25f*bent+.11f*band+.17f*front;
                    if (field->veils==2) {
                        float close=fmaxf(.08f,edge-.64f);
                        float coil=atm_ridge(.513f*(ox+rx*close)-.23f*(oy+ry*close)
                                           +1.14f*(eye+rise*close)+.5f*t+.5f*deep);
                        fog+=.077f*(coil-.5f)*band;
                    }
                    float opacity=atm_unit(.57f+.38f*fog+.14f*band);
                    float extent=atm_unit(1.57f-.37f*z+.28f*(deep-.5f));
                    amount=extent*veil*veil*opacity;
                    light=(.28f+.79f*fog)*(1-.66f*field->night);
                    r+=(153*light-r)*amount; g+=(164*light-g)*amount; b+=(177*light-b)*amount;
                } else {
                    r+=(126*light-r)*amount; g+=(158*light-g)*amount; b+=(155*light-b)*amount;
                }
            }
            pixels[y*stride+x] = 0xff000000u | atm_byte(r)<<16 | atm_byte(g)<<8 | atm_byte(b);
        }
    }
}
#endif

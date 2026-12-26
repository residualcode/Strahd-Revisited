#include "church_seals.h"

/* Indexed by the original five-cell vault footprints in church_yard.h. */
enum VaultHouse { PARISH, HOUSE, LOST };
static const uint8_t vault_house[9]={LOST,PARISH,HOUSE,PARISH,LOST,HOUSE,PARISH,HOUSE,LOST};

static uint32_t crypt_pixel(const RoofFace *f,float u,float v,float light) {
    unsigned id=f->age;
    unsigned house=vault_house[id];
    bool lost=house==LOST;
    unsigned x=(unsigned)(int)((u+5)*52),y=(unsigned)(int)((v+1)*52);
    unsigned n=sky_hash(x,y),patch=sky_hash(x/9+id,y/8);
    float k=f->shade*light*(.77f+.0013f*n+.00061f*patch);
    unsigned paint=0x5b5e69;
    if (f->colour==1) {
        float a=fabsf(u);
        if (v<.52f && a<2.22f) {
            float s=u*(house==HOUSE ? 3.2f : 2.7f);
            s=fabsf(s-floorf(s)-.5f);
            float arch=fmaxf(s*.42f,v-.27f+(house==HOUSE ? s*.29f : s*s*.49f));
            if (v<.067f || v>.46f) k*=.60f;
            else if (arch<.138f) k*=v<.14f ? .55f : .32f;
            else if (arch<.164f) k*=1.38f;
            else if (v>.37f) k*=.74f;
        } else if (v>.52f) {
            if (f->detail) {
                uint32_t seal=seal_pixel(u,v,k,n,id==2);
                if (seal) return seal;
            }
            float dist=u*u+(v-1.024f)*(v-1.024f);
            if (dist<.117f) {
                if (dist>.085f) k*=dist>.102f ? .51f : 1.47f;
                else if (a>.028f && fabsf(v-1.024f)>.031f) k*=.31f;
            } else if (fabsf(a-.96f)<.25f && v<.99f-.82f*fabsf(a-.96f)) k*=.59f;
        }
    } else if (f->colour==2) {
        if (v<.035f) k*=.53f;
        if (v>.081f) k*=1.18f;
    } else if (v<.19f) k*=.75f;
    /* Short staggered courses, ash under drips and grouped lichen. */
    unsigned row=y/8,phase=x+sky_hash(row,id)%16;
    if (!(y%8) || phase%17==0) k*=.62f;
    else if (y%8==1 && n>69) k*=1.17f;
    if (sky_hash(phase/17+id,row)<70) k*=.81f;
    if (sky_hash(x/4,id)<36) k*=.79f;
    if (lost) k*=.83f;
    unsigned run=sky_hash(x/11+id,14);
    if (run<(lost ? 145u : 65u) && patch+n/3>185 && v<(lost ? 1.51f : .51f)) {
        paint=n>165 ? 0x686b34 : 0x444b2c;
    }
    return roof_colour(paint,k);
}

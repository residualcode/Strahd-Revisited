#include "men_movie.h"
#include <stdlib.h>
#include <string.h>

static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }
static unsigned dword(const uint8_t *p) { return word(p)+(word(p+2)<<16); }

bool men_movie_open(MenMovie *m, GameData *g, const char *path) {
    free(m->data);
    memset(m,0,sizeof *m);
    GdMedia file={0};
    if (!gd_open_media(g,path,&file)) return false;
    m->size=file.size;
    m->data=malloc(file.size);
    bool ok=m->data && file.size>=20 && gd_read_media(&file,0,m->data,m->size);
    gd_close_media(&file);
    if (!ok || memcmp(m->data,"DFIA",4) || word(m->data+8)!=320)
        return false;
    m->height=word(m->data+10);
    if (m->height!=200 && m->height!=400) return false;
    m->offset=dword(m->data+16);
    m->remaining=word(m->data+6);
    /* C+2d76d measures time in hundredths, using the millisecond
       interval from the DFIA header. Reject implausible delays. */
    m->delay=dword(m->data+12);
    if (!m->delay || m->delay>1000) m->delay=100;
    return m->offset<=m->size && m->remaining;
}

/* DFIA flags run low bit first. Reference copies can overlap their output. */
static bool delta(uint8_t *out,size_t cap,const uint8_t *b,size_t n,bool tsw,bool literal) {
    size_t pos=tsw?8:literal?4:2;
    if (n<pos) return false;
    unsigned count=pos>=4?dword(b):word(b);
    size_t x=tsw?dword(b+4):0;
    unsigned flags=0,bits=tsw?1:2;
    if (x>cap) return false;
    for (unsigned i=0;i<count;i++) {
        if (literal) {
            if (n-pos<2) return false;
            unsigned size=2*b[pos];
            x+=2*b[pos+1];
            pos+=2;
            if (x>cap || size>cap-x || size>n-pos) return false;
            memcpy(out+x,b+pos,size);
            x+=size;
            pos+=size;
            continue;
        }
        if (!(i%(16/bits))) {
            if (n-pos<2) return false;
            flags=word(b+pos);
            pos+=2;
        }
        if (n-pos<2) return false;
        unsigned op=flags&((1u<<bits)-1),token=word(b+pos);
        flags>>=bits;
        pos+=2;
        if (op==2) {
            if (token>cap-x) return false;
            x+=token;
        } else if (op==1) {
            unsigned back=2*(token&8191),size=2*(2+(token>>13));
            if (!back || back>x || size>cap-x) return false;
            while (size--) { out[x]=out[x-back]; x++; }
        } else if (!op && cap-x>=2) {
            out[x++]=token&255;
            out[x++]=token>>8;
        } else return false;
    }
    return pos==n || (!literal && n-pos==2);
}

bool men_movie_next(MenMovie *m,uint32_t *frame) {
    if (!m->remaining) return false;
    while (m->offset<=m->size && m->size-m->offset>=12) {
        const uint8_t *tag=m->data+m->offset,*b=tag+12;
        size_t n=dword(tag+4);
        if (n>m->size-m->offset-12) return false;
        m->offset+=12+n;
        if (!memcmp(tag,"EOFR",4)) {
            /* CINEM6 has 200 scanlines. Expand vertically to the same
               framebuffer as the 400-line opening and descent. */
            unsigned stride=m->height*80;
            for (unsigned y=0;y<400;y++) {
                unsigned row=y*m->height/400;
                for (unsigned x=0;x<320;x++)
                    frame[y*320+x]=m->palette[m->planes[(x&3)*stride+row*80+x/4]];
            }
            m->remaining--;
            m->frame++;
            return true;
        }
        if (!memcmp(tag,"PAL1",4) && n==768) {
            for (int i=0;i<256;i++,b+=3) {
                if ((b[0]|b[1]|b[2])>63) return false;
                m->palette[i]=0xff000000u|(b[0]*255/63<<16)|(b[1]*255/63<<8)|(b[2]*255/63);
            }
        } else if (!memcmp(tag,"BLCK",4) && n==1) memset(m->planes,*b,sizeof m->planes);
        else {
            bool tsw=!memcmp(tag,"TSW1",4),literal=!memcmp(tag,"TDLT",4);
            if ((!tsw && !literal && memcmp(tag,"DSW1",4)) ||
                !delta(m->planes,m->height*320,b,n,tsw,literal)) return false;
        }
    }
    return false;
}

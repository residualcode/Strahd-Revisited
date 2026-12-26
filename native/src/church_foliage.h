/* A draw-only colour pass. No changes to the archive, projected attack
   masks, sprite order or placement data. Keep every marker texel. */
static void yard_sprite(Billboard *b,const GdPlacement *p,unsigned style) {
    if (p->kind!=GD_PLACEMENT_AUXILIARY) return;
    unsigned key=p->record_offset*2654435761u;
    key^=key>>16;
    b->twig=(uint8_t)key;
    if (p->type_id==85 || p->type_id==119) {
        b->yard=(style>=4 ? 8 : 5)+(key%3);
        return;
    }
    if (p->type_id<60 || p->type_id>67) return;
    b->yard=1;
    style&=3;
    if (style>1) {
        b->yard=key%10<3 ? 1 : key%10<(style==3 ? 6u : 8u) ? 2 : 3;
        /* Thin from the margins. Never increase coverage in a lane. */
        b->width_scale*=.72+.028*((key>>8)%11);
        b->texel_size*=.80+.02*((key>>14)%11);
    }
}

static inline uint32_t yard_ink(const Billboard *b,const BillboardRow *row,
                                unsigned col,int upper,uint32_t colour) {
    unsigned v=(unsigned)row->v,seed=b->twig;
    unsigned n=(col*173u+v*2917u+seed*479u);
    n=(n^(n>>7))*2654435761u>>24;
    if (b->yard>=5) {
        /* Recessed edge, basal lichen and different stone families.
           No writing is painted over the original engraving. */
        unsigned kind=(b->yard-5)%3;
        unsigned stone=kind==0 ? 0x665238 : kind==1 ? 0x38344a : 0x373d42;
        if (b->yard>=8) {
            /* Preserve the source alpha and carved lettering. Only vary
               the stain along a broken runoff line and the buried foot. */
            unsigned seam=(col/3+v/8+seed)%11;
            if (v>105+seed%9 && n+seam*9>153)
                return aura_mix(colour,n>214 ? 0x666435 : 0x303524,112);
            if (seam==1 && n>88) return aura_mix(colour,0x211c23,69);
        }
        if (v>113 && n>100) stone=0x343b25;
        return aura_mix(colour,stone,32+(n>>3)+(v>113 ? 40 : 0));
    }
    unsigned g=(colour>>8)&255,r=(colour>>16)&255,l=(r+2*g+(colour&255))>>2;
    if (g>r && b->yard>=2) {
        int x=(int)col-(int)(upper ? b->canopy->anchor_x : b->anchor);
        int h=128-(int)v+88*upper;
        /* Keep the small signed lateral bend signed through division.
           With an unsigned seed, -4 became a half-range offset. */
        int bend=((h/6+(int)seed)%9-4)/2+((seed&1) ? 1 : -1)*h/16;
        int branch=abs(x-bend);
        int split=(h+(x>0 ? 11 : 0)+(int)(seed%16))%38;
        int delta=abs(split-branch*3/4);
        unsigned clump=((col/6)*137u+(v/7)*53u+seed*7u)%97;
        if (branch<2 || (delta<3 && branch<44)) {
            return 0xff000000u+((l>>2)+17)*0x010101u+0x080400u;
        }
        if (b->yard==3 ? clump>11 || n>127 : clump>59 && n>51) return 0;
    }
    if (g<=r) return aura_mix(colour,0x231e21,89);
    unsigned k=(l*5+g*2)>>3;
    unsigned red=(k*(b->yard==1 ? 64 : 82))>>7;
    return 0xff000000u | ((red+9)<<16) | (((k>>1)+14)<<8) | ((k*5>>4)+13);
}

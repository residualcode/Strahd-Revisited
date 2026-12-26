/* Original intaglio, carved into the north gable. Blank cells leave
   the oxblood field exposed. No text or game symbol is attached. */
static const char rider[30][34]={
"                                 ",
"                                 ",
"          s                      ",
"           s    gg               ",
"            s  gsss              ",
"             s sskk              ",
"              gdssg    g         ",
"      g      gssddsgggs          ",
"      sd    ssdggsssd            ",
"     ssssk kdsgrrrgs             ",
"    sskssddksdggrggd             ",
"   sssddsssdssdgrgd              ",
"   dkd kssdggkdggddssssdd  dd    ",
"   dd  sssddgssdddssssssdsdss    ",
"      ssssddgrssgrdsssdsssd ds   ",
"      sssddsgrsdrgssssddssd  dd  ",
"      dsssssgrdrrgssdddddd   ss  ",
"   sssdssdddgdddggddddssd    ds  ",
"  sd  ddssddssddddd  dssd   dd   ",
"   gd  sssdd   gd    dsds   d    ",
"      sd  dd        ds dds       ",
"     sd    ds      ds   ssd      ",
"     g     ds     dg     ds      ",
"          ds              ds     ",
"         dg                g     ",
"                                 ",
"                                 ",
"                                 ",
"                                 ",
"                                 "};
static uint32_t seal_pixel(float u,float v,float k,unsigned n,bool horse) {
    float x=u/(horse ? .53f : .308f), y=(v-(horse ? 1.142f : 1.024f))/(horse ? .502f : .302f);
    float d=x*x+y*y;
    if (d>=1) return 0;
    unsigned paint=0x663333;
    if (d>.81f) {
        k*=y>0 ? .8f : 1.13f;
        paint=d>.92f || d<.84f ? 0x28272c : horse ? 0x9d8159 : 0x83818a;
        if (n<28 || (x<-.76f && y<-.15f)) paint=0x434044;
    } else if (horse) {
        char mark=rider[(int)((1-y)*15)][(int)((x+1)*16.5f)];
        if (mark=='s') paint=0xc6c2b0;
        if (mark=='g') paint=0xbb9450;
        if (mark=='d') paint=0x88868a;
        if (mark=='k') paint=0x232125;
        if (mark=='r') paint=0x8b3830;
    } else {
        /* Pointed escutcheon with the tips of the crescent down. */
        if (y>.61f || fabsf(x)>.61f || y<fabsf(x)*.73f-.72f) paint=0x36363f;
        else if (x*x+(y-.025f)*(y-.025f)<.223f && x*x+(y+.266f)*(y+.266f)>.175f)
            paint=0xc0beba;
    }
    if (n<15) paint=0x59575a;
    return roof_colour(paint,k);
}

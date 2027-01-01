/* Right arm, dorsal view. The arm is connected through the elbow and
   wrist, with a rotating palm and independent metacarpal and finger rays.
   Project a shallow relief buffer to the actual ANM raster. */
typedef struct { double x,y,z; } HeartPt;
typedef struct { int wx,wy,ex,ey; double angle,spread,bend; } HeartPose;
enum { HH_SLEEVE=1,HH_BAND,HH_PIPING,HH_SKIN,HH_NAIL,HH_RING };
static HeartPt heart_offset(HeartPt origin,double x,double y,double z) {
    return (HeartPt){origin.x+x,origin.y+y,origin.z+z};
}
static HeartPt heart_local(HeartPt p,double u,double v,double h,double angle) {
    return heart_offset(p,u*cos(angle)-v*sin(angle),u*sin(angle)+v*cos(angle),h);
}
static void heart_bone(HeartFilm *f,HeartPt a,HeartPt b,double r,double s,int kind) {
    double dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
    double m=fmax(r,s)+1;
    int x0=heart_bound(fmin(a.x,b.x)-m,319),x1=heart_bound(fmax(a.x,b.x)+m,319);
    int y0=heart_bound((fmin(a.y,b.y)-m)/.6,255),y1=heart_bound((fmax(a.y,b.y)+m)/.6,255);
    double norm=dx*dx+dy*dy;
    for (int j=y0;j<=y1;j++) for (int i=x0;i<=x1;i++) {
        double x=i-a.x,y=j*.6-a.y;
        double t=norm>.001?heart_sat((x*dx+y*dy)/norm):0;
        double w=r+(s-r)*t;
        x-=dx*t; y-=dy*t;
        double h=w*w-x*x-y*y;
        if (h<=0) continue;
        int k=j*320+i;
        double z=a.z+dz*t+sqrt(h)*(kind==HH_SKIN?.82:.61);
        if (z>f->relief[k]) { f->relief[k]=z;f->material[k]=kind; }
    }
}
static void heart_arm(HeartFilm *f,HeartPt w,HeartPt elbow) {
    /* The lifted sleeve pinches behind the cuff. */
    double a=atan2(w.y-elbow.y,w.x-elbow.x);
    HeartPt cuff=heart_local(w,-7,0,-1,a);
    heart_bone(f,elbow,cuff,19,12,HH_SLEEVE);
    for (int n=0;n<3;n++) {
        HeartPt p=heart_local(w,-16-n*8,0,2,a);
        heart_bone(f,heart_local(p,1,-10,0,a),heart_local(p,-3,10,0,a),4,4.2,HH_SLEEVE);
    }
    for (int j=0;j<256;j++) for (int i=0;i<320;i++) {
        int k=j*320+i;
        double u=(i-w.x)*cos(a)+(j*.6-w.y)*sin(a);
        double v=(j*.6-w.y)*cos(a)-(i-w.x)*sin(a);
        double z=144-v*v;
        if (z<=0 || u>2) continue;
        double h=sqrt(z);
        double d=u+.22*h;
        if (d>1 || d<-11) continue;
        f->relief[k]=w.z+h*.78+.6;
        f->material[k]=d<-9 || d>-.4 ? HH_PIPING:HH_BAND;
    }

}

static HeartPose heart_pose(int t) {
    static const HeartPose rise[]={
        {113,212,88,182,-1.23,.25,.35},{115,207,89,182,-1.21,.29,.32},
        {119,201,91,184,-1.18,.34,.29},{125,194,93,185,-1.13,.42,.25},
        {133,185,95,186,-1.06,.53,.19},{143,174,97,186,-.95,.68,.13},
        {154,163,99,185,-.83,.80,.08},{163,153,100,184,-.70,.91,.05},
        {170,145,101,182,-.58,.98,.04},{175,139,102,180,-.48,1,.04},
        {178,136,102,178,-.42,.97,.05},{180,135,102,176,-.39,.93,.08},
        {181,135,102,174,-.38,.88,.12},{182,135,101,172,-.38,.83,.17},
        {183,136,100,171,-.39,.78,.26},{184,136,99,170,-.40,.73,.39},
        {184,136,98,169,-.41,.69,.55},{183,137,97,168,-.42,.64,.71},
        {182,137,96,167,-.43,.60,.84},{181,138,96,166,-.44,.57,.94},
        {180,138,96,166,-.45,.54,1}
    };
    static const HeartPose release[]={
        {180,138,96,166,-.45,.54,.97},{180,138,96,166,-.45,.55,.92},
        {181,138,96,167,-.44,.56,.85},{181,138,97,168,-.43,.58,.76},
        {181,138,98,169,-.42,.60,.66},{181,138,98,170,-.41,.62,.56},
        {181,139,99,171,-.40,.65,.47},{181,140,99,172,-.39,.68,.39},
        {181,141,100,174,-.38,.70,.32},{181,142,100,175,-.37,.72,.28},
        {181,143,100,176,-.36,.74,.25},{181,144,100,177,-.35,.75,.23}
    };
    if (t>=65) return release[heart_bound(t-65,SDL_arraysize(release)-1)];
    return rise[heart_bound(t-22,SDL_arraysize(rise)-1)];
}
static void heart_sculpt(HeartFilm *f,HeartPose p) {
    double a=p.angle,b=p.bend;
    HeartPt w={160,126,9},e={160+p.ex-p.wx,126+p.ey-p.wy,10};
    memset(f->relief,0,sizeof f->relief);
    memset(f->material,0,sizeof f->material);
    heart_arm(f,w,e);
    /* Heel, thenar muscle and fan of tendons on the back of the hand. */
    heart_bone(f,heart_local(w,-2,0,-2,a),heart_local(w,17,-1,-3,a),10.1,14.4,HH_SKIN);
    heart_bone(f,heart_local(w,8,0,2.4,a),heart_local(w,21,0,1.5+b*1.8,a),8.1,12.6,HH_SKIN);
    heart_bone(f,heart_local(w,8,-6,-2,a),heart_local(w,16,-11,-1,a),5,6,HH_SKIN);
    HeartPt root=heart_local(w,14,-10,-1,a);
    HeartPt joint=heart_local(w,19+3*b,-16-4*p.spread,0,a);
    HeartPt tip=heart_local(w,31-6*b,-21-6*p.spread+2*b,-3-b,a);
    heart_bone(f,root,joint,6.1,4.5,HH_SKIN);
    heart_bone(f,joint,tip,4.65,3.3,HH_SKIN);
    heart_bone(f,heart_local(w,22,-9,4.1+b*1.5,a),heart_local(w,21,9,4+b*1.6,a),6.4,6.6,HH_SKIN);
    heart_bone(f,heart_local(w,11,-4,4,a),heart_local(w,15,7,5,a),6.3,6.5,HH_SKIN);
    HeartPt joints[4],bases[4],ends[4];
    for (int n=0;n<4;n++) {
        static const double base[]={28,30,28,24},normal[]={-11,-3.35,4.1,11};
        static const double fan[]={-.30,-.04,.18,.46},len[]={25.8,28.6,26,20},width[]={3.77,3.95,3.69,3.1};
        double v=normal[n],s=width[n],curl=heart_sat(b*(.91+.06*n));
        HeartPt k=heart_local(w,base[n],v,3.3+5.3*curl,a);
        HeartPt tendon=heart_local(w,9,v*.6,3.1,a);
        heart_bone(f,tendon,k,5.65,s+1.45,HH_SKIN);
        double direction=a+fan[n]*p.spread;
        HeartPt pip=heart_local(k,len[n]*(.49-.18*curl),0,.87+2.3*curl,direction);
        double dipAngle=direction+(.07-.08*n)*p.spread+(.32-.09*n)*curl;
        HeartPt dip=heart_local(pip,len[n]*(.31-.25*curl),0,-1.4-4.1*curl,dipAngle);
        HeartPt end=heart_local(dip,len[n]*(.22-.29*curl),0,-2-3.1*curl,dipAngle-.2*curl);
        joints[n]=pip; bases[n]=k; ends[n]=dip;
        heart_bone(f,k,pip,s+.22,s-.58,HH_SKIN);
        heart_bone(f,pip,pip,s-.07+.4*curl,s-.07+.4*curl,HH_SKIN);
        heart_bone(f,k,k,s+1.02+.58*curl,s+1.02+.58*curl,HH_SKIN);
        heart_bone(f,pip,dip,s-.46,s-.88,HH_SKIN);
        heart_bone(f,dip,end,s-.57,s-1.09,HH_SKIN);
        if (curl<.63) heart_bone(f,heart_offset(dip,0,0,s*.47),heart_offset(end,0,0,s*.4),s*.51,s*.42,HH_NAIL);
    }
    for (int y=1;y<256;y++) for (int x=1;x<319;x++) {
        int k=y*320+x,m=f->material[k];
        if (!m) continue;
        double z=f->relief[k];
        HeartInk *dst=f->frame+51*320+k;
        double nx=(f->relief[k-1]-f->relief[k+1])*.5;
        double ny=(f->relief[k-320]-f->relief[y==255?k:k+320])*.833;
        double diffuse=(-.71*nx-.53*ny+.46)/sqrt(1+nx*nx+ny*ny);
        double u=(x-w.x)*cos(a)+(y*.6-w.y)*sin(a);
        double v=(y*.6-w.y)*cos(a)-(x-w.x)*sin(a);
        double l=heart_sat(.095+.59*diffuse+.015*(z-8)-.006*v);
        if (m==HH_SKIN && u>12 && u<30) {
            double tendon=sin(.86*v+.048*u+.29*sin(.36*u));
            l=heart_sat(l+(.092*tendon-.031)*heart_sat((30-u)*.3));
        }
        if (m==HH_SKIN && u>21) {
            l+=.04;
            for (int n=0;n<4;n++) {
                double d=hypot(x-joints[n].x,y*.6-joints[n].y);
                double bendline=(x-joints[n].x)*cos(a)+(y*.6-joints[n].y)*sin(a);
                if (d<3.5 && fabs(bendline+.5-.1*d*d)<.65) l-=.13+.12*b;
                if (d<3.6 && bendline>1.3) l-=.16*b;
                if (d<3 && bendline>0 && bendline<1.3)l+=.13*b;
                if (hypot(x-ends[n].x,y*.6-ends[n].y)<1.9 && b<.6) l+=.07;
                double knuckle=hypot(x-bases[n].x,y*.6-bases[n].y);
                if (knuckle<3.9) l+=(.04+.19*b)*(1-knuckle/4.);
            }
            l=heart_sat(l-.003*fmax(0,u-31));
        }
        /* A narrow gold band encircles the proximal phalanx. */
        if (m==HH_SKIN) {
            double ax=x-bases[2].x,ay=y*.6-bases[2].y,angle=a+.18*p.spread;
            double along=ax*cos(angle)+ay*sin(angle),across=ay*cos(angle)-ax*sin(angle);
            if (fabs(across)<3.65 && fabs(along+.067*across*across-5.0)<1.17) {
                m=HH_RING;
                l=heart_sat(.32+.45*l-.06*across+(fabs(across+1)<.9?.29:0));
            }
        }
        if (m==HH_SKIN || m==HH_NAIL) {
            static const HeartInk skin[]={0x250c15,0x401420,0x591925,0x712329,0x8d322e,0xa5412c,0xbd5229,0xd66a2c,0xe68838,0xf6a849,0xffcb70};
            if (m==HH_NAIL) l=heart_sat(l*.74+.22);
            *dst=skin[heart_bound((int)(l*10.99),10)];
        } else if (m==HH_RING || m==HH_PIPING) {
            *dst=heart_rgb(98+155*l,39+166*l,9+93*l);
        } else {
            double q=m==HH_SLEEVE? .79:1.23;
            double dye=q*(22+l*161+12*sin(.57*u+.08*v));
            *dst=heart_rgb(dye*1.07,dye*.91,dye+4);
        }
    }
}

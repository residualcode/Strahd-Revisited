/* Layout in square pixels. Reproject each costume panel at its own
   depth. The backing plane and the CINE07 head stay in camera space. */

typedef struct {
    HeartFilm *film;
    HeartInk *canvas;
    int tick;
    double cx,zoom,tx,ty,grip,lean,roll,drop,tilt;
    HeartPose arm;
} HeartStage;
static double heart_shoulder(HeartStage *stage,double x) {
    return stage->lean*2.4+stage->roll*(x<0?-.134:.061)*fmin(80,fabs(x));
}
static double heart_X(HeartStage *stage,double u){return (u-stage->tx)*stage->zoom+stage->cx;}
static double heart_Y(HeartStage *stage,double u,double v){return ((v+heart_shoulder(stage,u))*stage->zoom+stage->ty)/.6;}
#define EACH for(int j=0;j<256;j++)for(int i=0;i<320;i++)
#define VIEW double x=(i-stage->cx)/stage->zoom+stage->tx,y=(j*.6-stage->ty)/stage->zoom
#define HERE VIEW; y-=heart_shoulder(stage,x)
#define ink stage->canvas[j*320+i]
#define P(c,...) heart_path(stage,(c),0,(double[]){__VA_ARGS__},sizeof((double[]){__VA_ARGS__})/sizeof(double)/2)
#define L(c,w,...) heart_path(stage,(c),(w),(double[]){__VA_ARGS__},sizeof((double[]){__VA_ARGS__})/sizeof(double)/2)
static void heart_path(HeartStage *stage,HeartInk c,double w,const double *p,int n){
 double x[64],y[64];
 if(n>64)return;
 double lo=300,hi=-1;
 for(int k=0;k<n;k++){x[k]=heart_X(stage,p[k*2]);y[k]=heart_Y(stage,p[k*2],p[2*k+1]);lo=fmin(lo,y[k]);hi=fmax(hi,y[k]);}
 if(w>0){
  double r=w*.5*stage->zoom;
  for(int k=1;k<n;k++){
   double a=x[k-1],b=y[k-1],dx=x[k]-a,dy=(y[k]-b)*.6,m=dx*dx+dy*dy+.000001;
   for(int j=fmax(0,fmin(b,y[k])-r*1.67);j<=fmin(255,fmax(b,y[k])+r*1.67);j++){
    for(int i=fmax(0,fmin(a,x[k])-r);i<=fmin(319,fmax(a,x[k])+r);i++){
     double u=i-a,v=(j-b)*.6,t=heart_sat((u*dx+v*dy)/m);
     u-=dx*t;v-=dy*t;if(u*u+v*v<=r*r)ink=c;
    }
   }
  }
  return;
 }
 for(int j=fmax(0,lo);j<=fmin(255,hi);j++){
  double b[64];int l=0;
  for(int k=0,a=n-1;k<n;a=k++)if((y[k]>j)!=(y[a]>j)){
   double v=x[k]+(x[a]-x[k])*(j-y[k])/(y[a]-y[k]);int h=l++;
   while(h&&b[h-1]>v){b[h]=b[h-1];h--;}b[h]=v;
  }
  for(int k=0;k+1<l;k+=2)for(int i=fmax(0,ceil(b[k]));i<320&&i<b[k+1];i++)ink=c;
 }
}
static double heart_band(double x,double m,double w){return heart_sat(1-fabs(x-m)/w);}
static HeartInk heart_ramp(const HeartInk *array,double level){return array[heart_bound((int)floor(level+.5),12)];}
static const HeartInk linen[]={0x0d0911,0x1a161e,0x28232c,0x36303f,0x453e4b,0x514b59,0x625965,0x716773,0x827781,0x948990,0xa89b9c,0xc2b1ad,0xeccdc1};
static const HeartInk lit[]={0x110b10,0x1f141a,0x332127,0x492c30,0x613b38,0x76473e,0x965945,0xb9714b,0xd58446,0xec9941,0xffb335,0xffcc59,0xffe994};
static const HeartInk flesh[]={0x13080e,0x210b14,0x36111b,0x521921,0x6a2227,0x7d2827,0x953025,0xad3f1f,0xcb5a20,0xdb7523,0xfa9521,0xffbb39,0xffda73};
static const HeartInk dark[]={0x030308,0x08070b,0x0d0b12,0x141119,0x19161f,0x211e2a,0x2a2633,0x35303f,0x423e4d,0x514b5d,0x635b6d,0x83778c,0x9a8d9b};
static const HeartInk wine[]={0x0b0409,0x19060c,0x260911,0x310d15,0x41101e,0x561324,0x671828,0x771729,0x901b30,0xa32534,0xbc313b,0xd9464d,0xee6f53};
static double heart_arc(double x,double a,double b){return heart_sat((x-a)/(b-a));}
static HeartInk heart_cloth(double light,double warmth){
 HeartInk c=heart_ramp(linen,light);
 if(warmth>0)c=heart_mix(c,heart_ramp(lit,light+.9),heart_sat(warmth));
 return c;
}
/* Tailoring stock. Use the actual RES9 blouse from the cast pose and
   the 298 drawing, avoiding the red waist and the blue face and hands.
   The yoke, gathering, bias of the grain and sweep of each arm are new. */
static double heart_textile(HeartStage *stage,double u,double v) {
 int sx=64+(int)round(u*.263),sy=heart_bound(44+(v-85)*.41,80);
 HeartInk c=stage->film->coat[sy*128+heart_bound(sx,127)];
 int i=86+heart_bound((int)round(u*.34)+16,32)-16;
 int j=heart_bound(79+(v-85)*.83,140);
 int h=stage->film->weave[j*144+i];
 return (heart_luma(c)-112)*.009+(h-106)*.012;
}
static double heart_gather(HeartStage *stage,double u,double v){
 double d=u-(34),e=v-112,r=hypot(d,e);
 double fade=heart_arc(r,40,9);
 if(!stage->grip||!fade)return 0;
 double a=e+.60*d,b=e+.24*d,c=e-.51*d;
 double pinch=3.25*heart_band(a,-7,2.1)-2.5*heart_band(a,-4,2.5)+1.9*heart_band(b,-2,2)-3.4*heart_band(b,1,1.6)+
  2.5*heart_band(c,8,2.5)-3.2*heart_band(c,11,2)+2*heart_band(b,16,3)-2.3*heart_band(b,19,3);
 return stage->grip*1.35*pinch*fade;
}
static void heart_doublet(HeartStage *stage){
 EACH{
  HERE;
  /* The front seam pivots behind the lifted forearm. */
  int s=x>0;
  double u=(x-.024*(y-85)+stage->lean*.076*(y-94))/(s?1.08:1.115);
  double v=y-1+(s?0:-2)+stage->grip*(s?1:2.5);
  double d=fabs(u);
  double top=64+14*heart_arc(d,14,39)+.24*fmax(d-39,0)+.023*pow(fmax(d-59,0),2);
  double width=82+4*heart_arc(v,99,142)-.020*pow(fmax(0,106-v),2);
  if(v<top||d>width)continue;
  double h=v-top;
  double seam=56+5*heart_arc(v,97,135)-.18*fmax(v-137,0)+4*heart_arc(v,111,85);
  double line=d-seam,edge=width-d;
  double w=u+.015*(v-90)+1.6*heart_arc(v,97,150);
  double r=hypot(w-30,v-112);
  w+=stage->grip*heart_arc(r,40,6)*(30-w)*.28;
  double l=7.6-2.1*s+heart_textile(stage,w,v)*.62+1.25*heart_band(d,28,21)-3*heart_arc(d,36,57);
  double turn=v-84;
  if(line<=0){
   /* Fold crests broaden over the rib cage and tighten at the shoulder. */
   double t=w+(s?-1:1)*(.13*turn-.0025*turn*turn);
   l+=1.5*heart_band(fabs(t),14,4)-1.4*heart_band(fabs(t),10,2.2);
   l+=1.2*heart_band(t,-25,4)-1.5*heart_band(t,-30,3);
   l+=1.8*heart_band(t,32,4)-1.5*heart_band(t,28,2.4);
   l-=1.4*heart_band(d+.18*turn,49,6)+2.4*heart_band(d-.10*turn,42,1.9)*heart_arc(v,131,92);
   l-=1.8*heart_arc(v,122,157)+2.6*heart_arc(h,14,1);
   double vel=94-.18*d;
   l-=1.72*heart_arc(y-vel,6,0);

   l-=1.09*heart_arc(u,9,38)+1.4*heart_arc(y,125,155);

   l+=heart_gather(stage,w,v);
   if(stage->grip && s) {
    double r=hypot(x-32,y-113);
    l+=stage->grip*(1.63*heart_band(y+.68*x,133,2.4)-1.96*heart_band(y+.68*x,136,2.8)
        +1.25*heart_band(y-.19*x,117,1.9)-1.35*heart_band(y-.19*x,120,2.5))*heart_arc(r,28,8);
   }
   l+=.34*heart_textile(stage,w+2*heart_band(v,110,12),v+6);
   l-=2.2*heart_band(w,0,1.4);l+=1.1*heart_band(w,-1.7,1);
   l+=.85*heart_band(w,4,1)+.6*heart_band(w,-5,1);
   l-=1.2;
   double shrug=heart_arc(fabs(u),5,24);
   double bias=(s?-1:1)*.36;
   double valley=v-bias*u-.003*u*u;
   l-=1.18*heart_band(valley,100,3.8)*shrug;
   l+=1.36*heart_band(valley,95,5.6)*shrug;
   l-=heart_arc(v,123,150)*(1.2+1.3*heart_band(t,-24,8));
   if(!s && stage->roll){
    double pull=stage->roll*heart_arc(u,22,-18);
    l+=pull*(1.9*heart_band(v-u*.52,110,4)-1.5*heart_band(v-u*.52,114,2.5));
    l-=1.3*heart_band(v-u*.22,135,4)*pull;
    l-=1.5*heart_arc(u,-32,-53);
   }
   l-=1.2*heart_band(w-2,0,1.3)*heart_arc(v,109,91);
   l+=.9*heart_band(w+6,0,1.25)*heart_arc(v,117,95);
  }else{
   double a=line+1.6*heart_band(v,103,10);
   l=3.8+3.1*heart_band(a,11,13)+1.5*heart_band(a,16,5)-3.2*heart_band(line,1,4)-1.6*s;
   l-=1.5*heart_arc(v,124,145)+1.2*heart_arc(h,9,0);
   double k=v+.32*line-.015*line*line;
   l+=1.6*heart_band(k,121,3)-2.3*heart_band(k,125,2.5);
   l+=1.2*heart_band(v-.45*line,100,4)-1.4*heart_band(v-.45*line,105,1.6);
   l-=2.1*heart_band(v+.69*line,145,3.8);
   l+=1.4*heart_band(v+.69*line,141,3.2);
   if(!s)l+=1.9*heart_band(edge,4,7);
   l-=1.5*heart_arc(edge,4,0);
  }
  double warm=s?0:.28*heart_arc(d,14,49)+.71*heart_arc(edge,26,2);
  ink=heart_cloth(l,warm);
  if(line>0&&line<1.6)ink=heart_shade(ink,.55);
  if(!s&&edge<1.6)ink=heart_ramp(lit,11-5*heart_arc(v,110,146));
  if(s&&edge<1)ink=0x342e45;
  if(h<3)ink=heart_ramp(dark,3+heart_arc(h,0,3)*3);
 }
}
static void heart_mantle(HeartStage *stage){
 /* RES9 332 and 373. Crescent of standing velvet behind the head. */
 P(0x040309,-106,153,-99,111,-94,92,-86,83,-67,76,-47,71,-40,64,-53,57,-67,57,-63,48,-53,39,-40,33,-20,28,15,26,36,29,55,36,66,45,73,55,61,54,51,58,43,66,49,70,78,76,93,85,101,97,107,117,112,154,60,154,44,91,0,90,-42,90,-60,154);
 P(0x250814,-65,55,-57,46,-46,40,-23,34,19,31,41,34,57,41,68,51,56,52,45,59,25,78,11,83,-14,83,-41,61,-51,55);
 P(0x511420,-62,53,-53,45,-39,40,-22,37,-24,67,-46,54);
 P(0x3c0d19,22,34,44,36,60,45,66,51,56,51,43,60,25,72);
 P(0x7d1b25,-57,50,-40,43,-23,41,-30,53,-42,49);
 P(0x641420,29,37,48,40,63,50,48,47,31,52);
 P(0x200811,-50,52,-41,52,-26,56,-23,68,-37,58);
 P(0x0b050d,23,70,36,54,50,50,42,56,40,64,23,81);
 P(0x322d3b,-67,56,-57,44,-41,35,-22,30,-32,34,-47,41,-56,49,-62,53);
 P(0x241e2a,21,28,37,30,54,37,67,47,71,54,62,45,50,40);
 L(0xba5530,1,-66,55,-57,44,-42,35,-34,33);
 L(0x82768b,1,30,29,42,32,54,37,65,45,72,54);
 L(0x8c2930,1,68,52,56,53,46,59);
 /* Rounded masses of the cloak and the red underside at the opening. */
 for(int side=-1;side<=1;side+=2){
  EACH{
   HERE;
   double d=x*side,v=y-(side<0?1:0);
   double top=63+.22*d+.018*pow(fmax(0,d-76),2);
   double width=104+5*heart_arc(v,96,148)-.012*pow(fmax(0,117-v),2);
   double edge=width-d;
   double seam=44+12*heart_arc(v,88,152)+3*heart_band(v,110,25);
   if(d<seam||v<top||edge<0)continue;
   double q=d-.19*(v-85),h=v-top;
   q+=side*(2.7*heart_arc(v,78,143)+2.4*heart_band(v,92,12));
   q-=stage->grip*heart_arc(v,143,94)*(side<0?4:-1);
   double l=3.8+3.1*heart_band(q,79,9)+2*heart_band(q,88,6)-2.1*heart_band(q,69,4);
   l+=2.4*heart_band(h,6,6)-2*heart_arc(v,102,155)-1.2*heart_band(q,84,2.3);
   l+=1.72*heart_band(q,65,6)-1.4*heart_band(q,72,3);
   l+=.5*heart_textile(stage,q-71,v);
   if(side>0)l-=1;
   ink=heart_ramp(dark,l);
   if(edge<1.6)ink=side>0?0x4f4152:0x9a502c;
   double r=d-seam;
   if(r<9)ink=heart_ramp(wine,2+5*heart_band(r,3,4)+2*heart_band(h,10,19)-2*heart_arc(v,114,155));
   if(r<1.4)ink=0x180810;
  }
 }
 P(0x0a080f,-98,97,-85,82,-68,75,-52,70,-43,63,-23,67,12,76,41,62,60,71,84,78,96,89,86,85,68,85,55,92,28,90,8,97,-3,99,-25,91,-55,90,-70,86,-87,88);
 P(0x262330,-94,90,-80,81,-60,76,-44,68,-26,80,-9,89,-19,89,-49,82,-80,84);
 P(0x3c3540,-91,89,-78,81,-60,77,-39,78,-55,79,-70,81);
 P(0x241e2b,12,88,42,69,63,73,88,81,66,78,50,78,31,85);
 P(0x141019,50,82,70,79,87,82,74,82,60,86,49,89,26,89);
 L(0x721528,3,-86,89,-67,85,-47,86,-24,90,-3,97,18,93,39,88,59,88,72,84,88,84);
 L(0xc13438,1,-85,87,-68,84,-46,85,-23,89,-4,95);
 L(0x481221,1,13,96,36,91,54,90);
 L(0xeb8438,1.3,-101,108,-98,96,-92,88,-84,82,-74,79);
 L(0x7d7086,1,59,74,78,78,90,84,97,91);
}
static void heart_trim(HeartStage *stage) {
   P(0x150810,-62,56,-47,53,-35,54,-23,60,-38,55,-48,55);
   P(0x54121f,33,50,45,43,59,46,48,45,40,48);
   L(0x641420,1.6,-53,47,-46,45,-38,44);
   P(0x211e2c,-86,88,-70,85,-57,89,-63,92,-76,90);
   P(0x39303e,-84,88,-73,86,-63,88,-73,88);
   P(0x431022,-55,87,-42,88,-26,92,-12,96,-37,92,-45,93);
   L(0x564756,1.2,-85,86,-71,83,-51,83,-39,84);
   L(0x351e2b,2.7,66,85,57,88,44,90,35,93);
   P(0x140c15,-53,51,-42,49,-29,51,-27,55,-42,52);
   P(0x2d0b14,38,47,51,46,60,48,49,48);
   P(0x282133,37,77,52,75,63,76,51,77,35,81);
   P(0x171420,48,82,63,79,79,81,66,81,48,85,32,87);
   L(0x443545,1.2,38,80,52,76,60,76);
   L(0x7d1f24,1.1,-50,89,-46,93,-49,106,-50,114);
   L(0x411326,1.4,47,94,49,101,52,116);
   L(0x3e3139,.95,-67,87,-72,95,-74,101);
}
static void heart_neck(HeartStage *stage){
 /* Under the ear the sternomastoid drops obliquely to the hollow of the throat.
    Its far counterpart falls behind the edge of the standing leaf. */
 double m=1.05;
 double off=-6*stage->drop;
 EACH{
  HERE;
  double v=(y-55)/m+55,u=(x-off*heart_arc(y,86,52))/m;
  if(v<39||v>87-.61*fabs(u))continue;
  double d=fabs(u),w=16+.092*fabs(v-58)+.078*pow(fmax(v-64,0),2);
  if(d>w)continue;
  double h=u+.48*(v-55),l=4.46+1.41*heart_band(u,-1,8)+.39*heart_band(v-u*.21,73,4);
  l+=1.9*heart_band(u-.48*(v-55),-16,3)-1.2*heart_band(u-.52*(v-55),-10,2);
  l+=.9*heart_band(h,16,2)-.9*heart_band(h,12,2)-1.25*heart_arc(u,4,16);
  l+=3.8*heart_arc(-u,9,17)-1.9*heart_arc(v,70,79);
  double shade=5+stage->drop*8+.45*155+6-(u-6)*(u-6)*.035+stage->tilt*u-heart_shoulder(stage,x);
  l-=2.86*heart_arc(y,shade+3,shade-1);
  if(u<-14&&v<70)l+=1.7;
  ink=heart_ramp(flesh,l);
 }
 /* Front leaves share the light of the original CINE07 costume. */
  P(0x130c14,-49,55,-24,56,-17,73,-4,84,4,88,-3,93,-27,80);
  P(0x332832,-32,56,-21,60,-15,73,-3,85,-13,80,-25,70);
  P(0xa65229,-27,58,-20,63,-16,73,-7,82,-17,77);
  L(0xd38c47,1.1,-28,58,-21,64,-16,74,-5,84);
  P(0x0b070d,44,55,33,57,19,66,14,77,2,86,-1,94,15,87,30,75);
  P(0x322930,32,57,23,71,13,82,2,87,12,77,18,65);
  L(0x6a5560,1.3,35,56,25,62,18,70,14,77,3,85);
  P(0x4b1322,-47,56,-34,61,-30,68,-17,80,-12,84,-29,76);
  L(0x4b1121,2.1,43,59,30,75,19,82);
}
static void heart_regalia(HeartStage *stage){
 double ox=-2+stage->grip*1.4,oy=95+stage->grip*1.2;
 for(int k=-1;k<=1;k+=2){
  for(int n=0;n<12;n++){
   double a=n*2,b=a+1.7,v=oy-4-.56*a+.004*a*a;
   L(0x2e0d11,2.6,ox+k*a,v+1,ox+k*b,v+.2);
   L(k<0?0xc17b27:0x9c461a,1.45,ox+k*a,v,ox+k*b,v-.85);
   L(k<0?0xffdb68:0xf59938,.95,ox+k*a,v-.4,ox+k*(a+.62),v-.66);
  }
 }
 EACH{
  HERE;
  double v=y-oy,u=x-ox+(.028+.04*stage->lean)*v;
  if(v>11){
   double q=fmod(v-11,13.)-4;
   if(hypot(u,q)<2.1)ink=0x29121a;
   if(hypot(u+.46,q+.55)<1.32)ink=q<-.46?0xf9ac43:0x913617;
   continue;
  }
  double s=1.12;
  double r=(fmax(fabs(u)*.85+fabs(v)*.46,.68*fabs(v))+.1*fabs(u))/s;
  if(fabs(u-1)*.86+fabs(v-1.6)*.54<7)ink=heart_shade(ink,.42);
  if(r>6.2)continue;
  double h=-u-v*.56;
  if(r>5.6)ink=0x36141b;
  else if(r>4.1)ink=heart_ramp(lit,8+.69*h+2*heart_band(v,4,1.8));
  else if(r>3.32)ink=0x510815;
  else ink=heart_ramp(wine,6+.7*h+3*heart_band(u-v*.42,1.2,1.5));
  if(fabs(u+1)+fabs(v+2)<1.24)ink=0xffd778;
 }
}
static void heart_visage(HeartStage *stage){
 EACH{
  VIEW;
  double hx=-2+stage->drop*1.6,hy=5+stage->drop*8.4;
  double scale=.45,tilt=stage->tilt;
  double dx=x-hx,dy=y-hy;
  int sx=round(162+(dx*cos(tilt)+dy*sin(tilt))/scale);
  int sy=round(51+(dy*cos(tilt)-dx*sin(tilt))/(scale*.6));
  /* A simple oval aperture onto the runtime plate. */
  double u=(sx-160)/64.,v=(sy-160)/144.;
  if(sy<51){
   double r=(51-sy)/26.;
   if(r<1&&abs(sx-159)<44*sqrt(1-r*r))ink=0x050408;
  }else if(u*u+v*v<=1){
   ink=heart_face(stage->film,sx,sy,stage->tick);
   if(sy>288)ink=heart_shade(ink,1-.34*heart_arc(sy,288,303));
  }
 }
}
static void heart_clutch(HeartStage *stage){
 HeartFilm *film=stage->film;
 HeartPose pose=stage->arm;
 heart_sculpt(film,pose);
 double wx=pose.wx-183,wy=pose.wy;
 EACH{
  VIEW;
  int u=round((x-wx)+160),v=round(((y-wy)+126)/.6);
  if(u<1||u>=319||v<1||v>=256)continue;
  int k=u+320*v,mat=film->material[k];
  if(mat){
   ink=film->frame[k+320*51];
   if(mat==HH_SLEEVE || mat==HH_BAND){
    double ang=atan2(pose.ey-pose.wy,pose.wx-pose.ex);
    double a=(u-160)*cos(ang)-(v*.6-126)*sin(ang);
    double b=(u-160)*sin(ang)+(v*.6-126)*cos(ang);
    double p=a+b*.23;
    double shade=heart_luma(ink)/18.+1.2*heart_band(p,-19,2)-2.4*heart_band(p,-22,2)+2*heart_band(p,-28,4)-2*heart_band(p,-30,2);
    shade+=.96*heart_band(b,-9,3)-1.38*heart_band(b,-5+.12*a,2.3);
    shade+=1.36*heart_band(p,-37,4)-1.54*heart_band(p,-34,3);
    double pinch=heart_arc(p,-21,-44);
    shade+=pinch*(1.9*heart_band(a-.52*b,-51,3.8)-2.46*heart_band(a-.52*b,-47,2.4)
           +2.65*heart_band(a+.38*b,-57,4.2)-1.98*heart_band(a+.38*b,-61,2.5));
    if(mat==HH_BAND)shade+=1.2;
    ink=heart_cloth(shade,.54*heart_arc(b,3,-11));
    if(mat==HH_SLEEVE&&b< -11 && a<-11)ink=heart_mix(ink,0xe39c69,.36);
    if(mat==HH_BAND&&hypot(a+7,b+2)<2.2)ink=b<-2?0xf9aa3b:0x682516;
   }
  }else{
   int shadow=0;
   for(int n=1;n<=6;n++)if(k>=321*n&&film->material[k-321*n])shadow++;
   /* At contact the finger pads land first. The heel still casts
      a more diffuse shadow until it follows them onto the doublet. */
   double touch=heart_ease(29,33,stage->tick)*heart_arc(u,171,202);
   if(shadow)ink=heart_shade(ink,1-(.19+.45*heart_ease(31,35,stage->tick)+.2*touch)*shadow/6.);
   if(stage->grip>.15 && x>25 && x<49 && y>102 && y<136){
    /* Broken ridges between the fingers, in the dark of the grasp. */
    double edge=stage->grip*heart_arc(x,49,32);
    double pleat=y-(123-.46*(x-39));
    double fold=heart_band(pleat,-11,1.5)+heart_band(pleat,-3,1.4)+heart_band(pleat,6,1.9);
    ink=heart_mix(ink,fold>.4?0x746c80:0x100c10,edge*(fold>.4?fold*.75:.63));
   }
  }
 }
}

static const HeartInk *heart_draw(HeartFilm *film,int t) {
    /* The lower arm catches up after the shoulder. The cloth settles first
       on release, then the chin lifts and the eyes come back into light. */
    double lean=heart_ease(19,35,t)*(1-heart_ease(72,88,t));
    double roll=(.63*heart_ease(20,32,t)+.37*heart_ease(34,42,t))*(1-heart_ease(67,86,t));
    double drop=(.68*heart_ease(19,32,t)+.32*heart_ease(34,45,t))*(1-heart_ease(73,89,t));
    HeartPose arm=heart_pose(t);
    HeartStage scene={film,film->canvas,t,183,1,0,0,
        heart_ease(32,35,t)*arm.bend*(1-heart_ease(70,79,t)),lean,roll,drop,
        .102*drop-.023*heart_ease(12,17,t)*(1-heart_ease(18,23,t)),arm};
    HeartStage *stage=&scene;
    if (t>=HEART_CUT) {
        stage->cx=160;stage->zoom=2.08;stage->tx=1;stage->ty=-17;
    }
    memset(film->frame,0,sizeof film->frame);
    EACH {
        if (t<HEART_CUT) ink=heart_chamber(film,i,j,10);
        else {
            double l=heart_luma(film->hurt[(51+j*2/3)*320+231+(i<160?i/2:(319-i)/2)])*(i<160?.43:.71);
            ink=heart_rgb(l*.84,l*.91,l+10);
            if(i<36)ink=heart_mix(ink,heart_chamber(film,96+i/2,36+j/2,38),heart_arc(i,36,13));
        }
    }
    heart_doublet(stage);
    heart_mantle(stage);
    heart_trim(stage);
    heart_neck(stage);
    heart_regalia(stage);
    heart_visage(stage);
    if(t>=22 && t<HEART_CUT) heart_clutch(stage);
    double light=heart_ease(0,5,t)*(1-heart_ease(98,103,t));
    EACH {
        HeartInk c=ink;
        if(light<1)c=heart_shade(c,light);
        film->frame[(j+51)*320+i]=film->lut[heart_index(c)];
    }
    return film->frame;
}
#undef EACH
#undef VIEW
#undef HERE
#undef ink
#undef L
#undef P

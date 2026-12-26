/* The private M005B study's cross sections, rebuilt from the player's
   original directional images. No copied textures or model data. */
#ifndef MIST_ASSASSIN_MODEL_H
#define MIST_ASSASSIN_MODEL_H

enum { VOX_N=48, VOX_HALF=24, VOX_SCALE=3, VOX_W=64*VOX_SCALE, VOX_H=128*VOX_SCALE };
struct AssassinModel {
    const GdSprite *art[4];
    const uint32_t *palette;
    uint16_t grid[128][VOX_N][VOX_N], cloth;
    float depth[VOX_H][VOX_W];
    uint16_t pixels[VOX_H][VOX_W];
    GdSprite view;
    unsigned cells, angle, action;
    double co, si;
};

static uint16_t voxel_sample(const AssassinModel *m, int pose, int x, int y) {
    const GdSprite *p=m->art[pose];
    int u=x+p->anchor_x;
    if (u<0 || (unsigned)u>=p->width) return 0;
    uint16_t k=p->texels[y*p->width+u];
    return y>=112 && m->palette[k&255]==0xff2c2c2cu ? 0 : k;
}

static void voxel_span(AssassinModel *m, int x, int y, double center, double radius,
                       uint16_t front, uint16_t back) {
    int lo=(int)lround(center-radius),hi=(int)lround(center+radius);
    for (int z=lo;z<=hi;++z) {
        if (z<=-VOX_HALF || z>=VOX_HALF-1) continue;
        uint16_t *p=&m->grid[y][x+VOX_HALF][z+VOX_HALF];
        if (!*p) ++m->cells;
        *p=z<center && back ? back : front;
    }
}

static double voxel_arch(double x,double radius) { return sqrt(fmax(0,1-x*x/(radius*radius))); }

/* Local coordinates in source pixels. X points right, Y down, Z forward.
   All volumes are formed once. The walk cycle in the opening uses pose 0. */
static void voxel_build(AssassinModel *m) {
    for(int y=24;y<127;y++)for(int x=-23;x<=23;x++){
        uint16_t f=voxel_sample(m,0,x,y), b=voxel_sample(m,2,-x,y);
        uint32_t color=m->palette[f&255];
        /* The train flares behind the walking figure independently of the legs. */
        if(y>=48 && y<=107 && b){
            double flare=fmax(0,y-76)*.18;
            voxel_span(m,x,y,-4-flare-3*voxel_arch(x,11+flare)+.9*cos(x*.85),1.65,b,b);
        }
        if(!f)continue;
        int accent=(x==-5 && y>=47 && y<=86) || (x>=-6 && x<=-4 && y>=59 && y<72 && (color&255)>90)
                  || (x>=-9 && x<=-1 && y>=72 && y<=74 && (color>>16&255)>115)
                  || (x>=-8 && x<=-3 && y>=74 && y<=86 && (color>>16&255)>95);
        uint16_t base=accent?m->cloth:f;
        if(x==-5 && y>=47 && y<=71 && (color&255)<90) base=f;
        if(y<48){
            double t=voxel_arch(y-40,14)*voxel_arch(x,6.6);
            voxel_span(m,x,y,3,1+5*t,base,b);
        }else if(y<80){
            double shoulder=voxel_arch(y-56,11);
            double radius=voxel_arch(x,9+3*shoulder);
            if(abs(x)<9 || y<60)voxel_span(m,x,y,0,1+6*radius,base,b);
            if(y>=56 && y<=68 && abs(x)<=9 && abs(x)>=4)
                voxel_span(m,x,y,-4,2.5,base,b);
            if(x<=-6 && y>=56 && y<78){
                double v=fmin(1,(y-56)/18.);
                voxel_span(m,x,y,2+11*v,1.4+3.1*voxel_arch(x+8,3),base,b);
            }
            if(x>=8 && y>=59)voxel_span(m,x,y,1-.28*(y-59),2.6,base,b);
        }else if((x>=-9 && x<0 && y<111)||(x<0 && y>=111)){
            voxel_span(m,x,y,-2-fmin(12,(y-80)*.37),1.1+2.7*voxel_arch(x+6,3),base,b);
        }else if(x>=0 && x<=8 && (y<98 || x>1)){
            double stride= fmin(11,(y-80)*.66);
            voxel_span(m,x,y,1+stride+fmax(0,y-121)*.7,1+3.5*voxel_arch(x-5,y>=108?2:4.7),base,b);
        }else if(y<106)voxel_span(m,x,y,-5-(y-80)*.23,1.65,base,b);
        if(accent)voxel_span(m,x,y,17,y>=74&&y<81?2:0.65,f,f);
        if(y>=71 && y<=79 && x>=-8 && x<=-6)voxel_span(m,x,y,14,2.4,f,f);
    }
}

typedef struct { double x,y,d; } VoxelPoint;
static VoxelPoint voxel_project(const AssassinModel *m, int x, int y, int z) {
    /* Bend the upper body about the feet on the game's live pose changes. */
    double lean = m->action==NPC_HIT ? -5 : m->action==NPC_COMMITTED ? 6 : m->action==NPC_WINDUP ? -2 : 0;
    double forward=z+lean*(126-y)/90.0;
    double d=forward*m->co-x*m->si;
    return (VoxelPoint){(32+x*m->co+forward*m->si)*VOX_SCALE,
                        (y+d*.10)*VOX_SCALE,d-.10*y};
}

/* Project only exposed faces into a small depth-tested indexed view. The
   high bits store illumination, applied after ordinary scene shading. */
static void voxel_face(AssassinModel *m,VoxelPoint p,VoxelPoint u,VoxelPoint v,uint16_t k) {
    u.x-=p.x; u.y-=p.y; u.d-=p.d;
    v.x-=p.x; v.y-=p.y; v.d-=p.d;
    double det=u.x*v.y-u.y*v.x;
    if (fabs(det)<1e-8) return;
    int x0=(int)fmax(0,floor(p.x+fmin(0,u.x)+fmin(0,v.x)));
    int x1=(int)fmin(VOX_W,ceil(p.x+fmax(0,u.x)+fmax(0,v.x)));
    int y0=(int)fmax(0,floor(p.y+fmin(0,u.y)+fmin(0,v.y)));
    int y1=(int)fmin(VOX_H,ceil(p.y+fmax(0,u.y)+fmax(0,v.y)));
    for (int j=y0;j<y1;++j) for (int i=x0;i<x1;++i) {
        double x=i+.5-p.x,y=j+.5-p.y;
        double a=(x*v.y-y*v.x)/det,b=(u.x*y-u.y*x)/det;
        if (a< -1e-7 || a>1.0000001 || b< -1e-7 || b>1.0000001) continue;
        double d=p.d+u.d*a+v.d*b;
        if (d>m->depth[j][i]) {
            m->depth[j][i]=(float)d;
            m->pixels[j][i]=k;
        }
    }
}

static void voxel_turn(AssassinModel *m,unsigned angle,unsigned action) {
    m->angle=angle;
    m->action=action;
    m->si=sin(-PI*angle/12);
    m->co=cos(-PI*angle/12);
    int sx=m->si>0?-1:1,sz=m->co>0?1:-1;
    memset(m->pixels,0,sizeof(m->pixels));
    for (int y=0;y<VOX_H;++y) for (int x=0;x<VOX_W;++x) m->depth[y][x]=-1000;
    for (int y=1;y<128;++y) for (int i=1;i<VOX_N-1;++i) for (int j=1;j<VOX_N-1;++j) {
        uint16_t k=m->grid[y][i][j];
        if (!k) continue;
        int x=i-VOX_HALF, z=j-VOX_HALF;
        int dx=x+(sx>0), dz=z+(sz>0);
        if (!m->grid[y-1][i][j])
            voxel_face(m,voxel_project(m,x,y,z),voxel_project(m,x+1,y,z),voxel_project(m,x,y,z+1),k|512);
        if (!m->grid[y][i][j+sz])
            voxel_face(m,voxel_project(m,x,y,dz),voxel_project(m,x+1,y,dz),voxel_project(m,x,y+1,dz),k);
        if (!m->grid[y][i+sx][j]) {
            uint16_t side=voxel_sample(m,sx>0?3:1,sx*z,y);
            if (side && abs(x)>3 && z<16 && (z>=-4 || y>=86 || y<47)) k=side;
            voxel_face(m,voxel_project(m,dx,y,z),voxel_project(m,dx,y,z+1),voxel_project(m,dx,y+1,z),k|1024);
        }
    }
    /* Preserve the original ground contact independently of the view tilt. */
    int bottom=VOX_H-1;
    while (bottom>0) {
        int x=0;
        while (x<VOX_W && !m->pixels[bottom][x]) ++x;
        if (x<VOX_W) break;
        --bottom;
    }
    int shift=126*VOX_SCALE-1-bottom;
    if (shift && abs(shift)<VOX_H) {
        int top=shift>0?shift:0;
        memmove(m->pixels[top],m->pixels[top-shift],(VOX_H-abs(shift))*sizeof(m->pixels[0]));
        memset(m->pixels[shift>0?0:VOX_H+shift],0,abs(shift)*sizeof(m->pixels[0]));
    }
    /* The ground shadow is painted into the original pose. It is
       excluded from the solid voxels above. Restore its indexed mask
       behind the feet after rotation, retaining scene depth and shading. */
    const GdSprite *pose=m->art[((angle+3)/6)%4];
    for (int y=112*VOX_SCALE;y<VOX_H;++y) for (int x=0;x<VOX_W;++x) {
        int col=x/VOX_SCALE-VOX_W/(2*VOX_SCALE)+pose->anchor_x;
        if ((unsigned)col>=pose->width || m->pixels[y][x]) continue;
        uint16_t k=pose->texels[y/VOX_SCALE*pose->width+col];
        if (k && m->palette[k&255]==0xff2c2c2cu) m->pixels[y][x]=k;
    }
    m->view=(GdSprite){&m->pixels[0][0],VOX_W,VOX_W/2,true,true,VOX_H};
}

static const GdSprite *assassin_view(App *a) {
    if (!effect(a,FX_MODELS) || !opening_encounter(a) || a->campaign.assassin_hp<=0
        || a->campaign.assassin>=a->map.placement_count || a->hide_original_entities) return NULL;
    GdPlacement p=a->map.placements[a->campaign.assassin];
    if (p.hidden || p.kind!=GD_PLACEMENT_NPC || p.type_id!=9) return NULL;
    AssassinModel *m=a->model;
    if (!m) {
        const GdSprite *faces[4];
        for (unsigned i=0;i<4;i++) {
            unsigned id;
            p.frame_offset=2*i;
            if (!gd_placement_sprite(&a->game,&p,NULL,&id) || !(faces[i]=gd_sprite(&a->game,id))
                || !faces[i]->has_pixels) return NULL;
        }
        m=calloc(1,sizeof(*m));
        if (!m) return NULL;
        a->model=m;
        memcpy(m->art,faces,sizeof(faces));
        m->palette=a->game.palettes[gd_map_palette(&a->game,22)];
        m->cloth=voxel_sample(m,0,0,54);
        for (unsigned i=0;i<256;i++) if (m->palette[i]==0xff383838u) m->cloth=(uint16_t)(256+i);
        voxel_build(m);
    }
    if (!m->cells) return NULL;
    double heading=atan2(a->y-p.y_fixed/65536.,a->x-p.x_fixed/65536.)-PI/2+a->opening_pose.heading*PI/4;
    unsigned angle=(unsigned)((lround(heading*12/PI)%24+24)%24);
    if (!m->view.has_pixels || m->angle!=angle || m->action!=(unsigned)a->opening_pose.phase)
        voxel_turn(m,angle,a->opening_pose.phase);
    return &m->view;
}
#endif

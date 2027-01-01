/* Root the trunks in occupied boundary cells. Tapered strips cross at
   fixed world angles, including when viewed from above or edge-on. */
static void dry_limb(RoofFrame *r,const SceneCamera *c,RoofVertex a,RoofVertex b,float w,float tip,unsigned rgb) {
    RoofFace bark={.material=METAL,.colour=rgb,.shade=1};
    for (int j=0;j<2;j++) {
        RoofVertex l=a,h=a,u=b,v=b;
        if (j) {l.y-=w;h.y+=w;u.y+=tip;v.y-=tip;}
        else {l.x-=w;h.x+=w;u.x+=tip;v.x-=tip;}
        roof_face(r,c,bark,l,h,u,v);
        bark.shade=.78f;
    }
}

static void dry_tree(RoofFrame *r,const SceneCamera *c,float x,float y,float height,int seed,int outward) {
    float dx=x-c->x,dy=y-c->y;
    if (dx*r->dx+dy*r->dy< -3 || fabsf(dx*r->dy-dy*r->dx)>2*(dx*r->dx+dy*r->dy)+8) return;
    /* Four stock trunk anchors sit just inside vault walls. Keep their
       roots within player clearance and branch out beyond the eaves. */
    if (outward) x=roundf(x)+outward*.21f;
    RoofVertex base={x,y,0,0,0};
    /* Six continuous tapered sides at the three monumental perimeter
       trees. Share each end ring and keep it in front of the wall. */
    bool old=r->polish && height>7.5f && x>2;
    for (int i=0;i<7;i++) {
        unsigned key=sky_hash(seed,i);
        RoofVertex next={x+((int)key-128)*.0028f,y+((int)sky_hash(i,seed)-128)*.0024f,
                         (i+1)*height/7,0,0};
        float w=.035f+(7-i)*.024f;
        if (outward) {
            w*=.62f;
            next.x=x+outward*(fminf(.30f,.11f*i)+fabsf(next.x-x)*.35f);
        }
        if (old) {
            if (x>78) next.x=fminf(next.x,78.90f);
            if (y>62) next.y=fminf(next.y,62.89f);
            if (y<2) next.y=fmaxf(next.y,1.10f);
            static const float ring[7][2]={{1,0},{.5f,.866f},{-.5f,.866f},
                {-1,0},{-.5f,-.866f},{.5f,-.866f},{1,0}};
            RoofFace bark={.material=BARK,.age=seed};
            for (int k=0;k<6;k++) {
                float b=i ? w : .282f,t=w-.024f;
                bark.shade=.67f+.088f*((k+3)%6);
#define TRUNK(p,j,s) (RoofVertex){p.x+s*ring[j][0],p.y+s*ring[j][1],p.z,j*.17f,p.z}
                roof_face(r,c,bark,TRUNK(base,k,b),TRUNK(base,k+1,b),
                          TRUNK(next,k+1,t),TRUNK(next,k,t));
#undef TRUNK
            }
        } else dry_limb(r,c,base,next,w,w-.024f,0x443832);
        if (i>=2) for (int k=0;k<2;k++) {
            float angle=i*2.39f+.1f*seed+k*2.87f;
            float vx=cosf(angle),vy=sinf(angle);
            RoofVertex p=base;
            for (int t=0;t<3;t++) {
                float len=(.43f+.0013f*key)*(1-.11f*(i-2));
                RoofVertex q=p;
                q.x+=vx*len; q.y+=vy*len;
                if (outward && q.z<4 && (q.x-x)*outward<.15f)
                    q.x=x+outward*(.15f+fabsf(vx)*len);
                q.z+=.08f+.0024f*sky_hash(t+seed,k+2*i);
                dry_limb(r,c,p,q,.074f-.02f*t,.052f-.02f*t,0x393133);
                RoofVertex twig=q;
                twig.x+=vy*.31f; twig.y-=vx*.31f; twig.z+=.57f;
                if (outward && q.z<4 && (twig.x-x)*outward<.15f) twig.x=x+outward*.15f;
                dry_limb(r,c,q,twig,.026f,.004f,0x4c4039);
                if (old && dx*dx+dy*dy<324 && t==1 && (i+k)%2==0) {
                    RoofVertex spur=twig;
                    spur.x+=vx*.41f; spur.y+=vy*.41f; spur.z+=.25f;
                    dry_limb(r,c,twig,spur,.015f,.003f,0x372e29);
                }
                p=q; vx+=.28f*vy; vy-=.29f*vx;
            }
        }
        base=next;
    }
}

static void neglected_ground(RoofFrame *r,const SceneCamera *c,const App *a) {
    bool graves=a->level==8;
    static const float trees[][3]={
        {.92f,21,6.1f},{36,.92f,7.2f},{79.08f,39,6.4f},{.92f,51,7.7f},{50,63.08f,6.2f},
        {18.98f,15.94f,6.6f},{28.02f,16.98f,7.2f},{44.98f,16.98f,6.3f},{48.01f,37.98f,7.4f},{35.98f,50.02f,6.7f}};
    for (int i=graves ? 5 : 0;i<(graves ? 10 : 5);i++) {
        float x=trees[i][0],y=trees[i][1];
        if (!material(a,(int)x,(int)y)) continue;
        /* On the original painted perimeter keep the trunk just inside
           the ray plane, still within the player clearance. */
        if (!graves) {
            x=SDL_clamp(x,1.14f,78.86f); y=SDL_clamp(y,1.14f,62.86f);
        }
        dry_tree(r,c,x,y,trees[i][2],13+i*29,graves ? (i==6 || i==8 ? -1 : 1) : 0);
    }
    if (r->yard && a->soil->orchard==3 && !graves) {
        /* Beyond the road, clear of the two reciprocal transfers. */
        dry_tree(r,c,67.5f,62.93f,8.35f,193,0);
        dry_tree(r,c,78.93f,35.8f,7.7f,75,0);
        dry_tree(r,c,7.5f,1.08f,8.2f,138,0);
    }
    if (!graves) {
        /* Thorn growth follows the sheltered wall, clear of the doorway. */
        for (int j=0;j<20;j++) {
            float x=j<10 ? 9.18f+.83f*j : 30.32f+.76f*(j-10);
            grave_thorns(r,c,x,31.25f,71*j);
        }
        for (int j=0;j<18;j++) {
            float x=j&1 ? 17.76f : 30.23f,y=31.4f+.58f*j;
            grave_thorns(r,c,x,y,37*j);
        }
        return;
    }
    for (unsigned i=0;i<a->map.placement_count;i++) {
        const GdPlacement *p=&a->map.placements[i];
        if (!p->in_bounds || p->hidden || (p->type_id!=85 && p->type_id!=119)) continue;
        float x=p->x_fixed/65536.f,y=p->y_fixed/65536.f;
        if ((x-c->x)*r->dx+(y-c->y)*r->dy< -1) continue;
        grave_thorns(r,c,x+(i&1 ? .44f : -.44f),y+.24f,i);
        if (r->polish && i%4==1)
            grave_thorns(r,c,x-.47f,y+.77f,21+i);
        if (i%3) continue;
        RoofVertex root={x-.22f,y+.46f,.024f,0,0};
        RoofVertex end={x+.46f,y+.81f,.07f,0,0};
        dry_limb(r,c,root,end,.052f,.015f,0x453531);
    }
    /* Bent iron stubs only on the two solid northern gate piers. */
    for (int k=0;k<2;k++) {
        float x=k ? 37.5f : 24.5f;
        for (int i=0;i<11;i++) {
            float u=x-2.25f+i*.45f;
            if (i==2+k || i==8) continue;
            RoofVertex a0={u,5.02f,2.52f,0,0};
            RoofVertex b={u+.038f*(i%4),5.03f,3.14f+.13f*(i%3),0,0};
            dry_limb(r,c,a0,b,.039f,.013f,0x28272d);
        }
    }
}

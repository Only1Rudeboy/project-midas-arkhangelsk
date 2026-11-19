/* port_ray3d.h (control_v14): a 3D line through the level's real rooms.
 *
 * Used by port_controlpatch.c (every Control roof gun, 007); generic (any
 * level's live room/portal graph) for later users. Header-only (static
 * functions) so the offline harnesses that #include a port file get it too.
 *
 * A segment a->b (world units) is walked from a known start room through the
 * live portal graph (g_BgPortals, terminated by offset_portal == NULL; no
 * count is assumed): at each step the nearest portal of the current room that
 * the segment crosses (convex portal polygon in BG units = world *
 * room_data_float1) moves it on into the neighbouring room. Every room passed
 * is listed with the fraction where the segment enters it. The BG triangles of
 * each listed room (bg.c bgTestBulletHitBackground: the test player bullets
 * use) plus the room's secondary (translucent: grilles, glass) list then
 * give the first wall hit. A segment changes rooms only through a
 * portal, so a line that leaves a room through a wall stays "in" that room and
 * that room's own wall stops it; the caller additionally requires the walk to
 * end in the target's room. Fail closed (caller keeps the stock result): a
 * listed room whose BG is not loaded, a degenerate portal, more than R3D_MAX
 * rooms, no portal table.
 *
 * No fabsf/expf here (libultra math.h, x87 stack: see port_trainpatch.c).
 */
#ifndef PORT_RAY3D_H
#define PORT_RAY3D_H
#define R3D_MAX 16
#define R3D_CDTYPES 0x1B   /* = the stock autogun/guard sight test: objects, doors, chrs, path blockers */
typedef struct { s32 n, endRoom, bad; s32 room[R3D_MAX]; f32 t0[R3D_MAX]; } R3dWalk;
enum { R3D_OK=0, R3D_BAD_OVERFLOW=1, R3D_BAD_PORTAL=2, R3D_BAD_NOTABLE=3 };
extern f32 room_data_float1;
static f32 r3dAbs(f32 x) { return x<0?-x:x; }
/* segment a->b (BG units) through portal p: 1 + fraction t, else 0; -1 degenerate */
static s32 r3dPortalCross(s32 p,const coord3d *a,const coord3d *b,f32 *t) {
    bg_portal_entry *pe=g_BgPortals[p].offset_portal;
    const coord3d *P=&pe->point; s32 n=pe->numPoints,i; f32 nx=0,ny=0,nz=0,d1,d2,u,x,y,z,sgn=0;
    if(n<3 || n>32) return -1;
    for(i=0;i<n;i++) {   /* Newell normal: robust for any planar polygon */
        const coord3d *c=&P[i],*e=&P[(i+1)%n];
        nx+=(c->f[1]-e->f[1])*(c->f[2]+e->f[2]); ny+=(c->f[2]-e->f[2])*(c->f[0]+e->f[0]); nz+=(c->f[0]-e->f[0])*(c->f[1]+e->f[1]);
    }
    if(nx*nx+ny*ny+nz*nz<1e-6f) return -1;
    d1=nx*(a->f[0]-P[0].f[0])+ny*(a->f[1]-P[0].f[1])+nz*(a->f[2]-P[0].f[2]);
    d2=nx*(b->f[0]-P[0].f[0])+ny*(b->f[1]-P[0].f[1])+nz*(b->f[2]-P[0].f[2]);
    if((d1>0 && d2>0) || (d1<0 && d2<0) || d1==d2) return 0;
    u=d1/(d1-d2);
    x=a->f[0]+(b->f[0]-a->f[0])*u; y=a->f[1]+(b->f[1]-a->f[1])*u; z=a->f[2]+(b->f[2]-a->f[2])*u;
    for(i=0;i<n;i++) {   /* inside the (convex) polygon: same side of every edge */
        const coord3d *c=&P[i],*e=&P[(i+1)%n];
        f32 ex=e->f[0]-c->f[0],ey=e->f[1]-c->f[1],ez=e->f[2]-c->f[2],qx=x-c->f[0],qy=y-c->f[1],qz=z-c->f[2];
        f32 s=nx*(ey*qz-ez*qy)+ny*(ez*qx-ex*qz)+nz*(ex*qy-ey*qx);
        if(s==0) continue;
        if(sgn==0) sgn=s>0?1.0f:-1.0f;
        else if((s>0?1.0f:-1.0f)!=sgn) return 0;
    }
    *t=u; return 1;
}
/* walk world-space a->b from room start */
static void r3dWalk(s32 start,const coord3d *wa,const coord3d *wb,R3dWalk *w) {
    coord3d a,b; f32 sc=room_data_float1,tprev=0.0f; s32 cur=start,last=-1,step,p;
    w->n=1;w->room[0]=start;w->t0[0]=0.0f;w->endRoom=start;w->bad=R3D_OK;
    if(!g_BgPortals) { w->bad=R3D_BAD_NOTABLE; return; }
    a.x=wa->x*sc;a.y=wa->y*sc;a.z=wa->z*sc;b.x=wb->x*sc;b.y=wb->y*sc;b.z=wb->z*sc;
    for(step=0;step<64;step++) {
        s32 best=-1; f32 bt=2.0f;
        for(p=0;g_BgPortals[p].offset_portal!=NULL;p++) {
            f32 t; s32 r;
            if(p==last || (g_BgPortals[p].connectedRoom1!=cur && g_BgPortals[p].connectedRoom2!=cur)) continue;
            r=r3dPortalCross(p,&a,&b,&t);
            if(r<0) { w->bad=R3D_BAD_PORTAL; return; }
            if(r && t>=tprev-1e-5f && t<bt) { bt=t; best=p; }
        }
        if(best<0) break;
        cur=(g_BgPortals[best].connectedRoom1==cur)?g_BgPortals[best].connectedRoom2:g_BgPortals[best].connectedRoom1;
        last=best; tprev=bt;
        if(w->n>=R3D_MAX) { w->bad=R3D_BAD_OVERFLOW; return; }
        w->room[w->n]=cur;w->t0[w->n]=bt;w->n++;
    }
    if(step==64) { w->bad=R3D_BAD_OVERFLOW; return; }
    w->endRoom=cur;
}
static s32 r3dRoomReady(s32 r) {
    s_room_info *ri;
    if(r<=0 || r>=g_MaxNumRooms) return 0;
    ri=&g_BgRoomInfo[r];
    return ri->vertices && ri->model_bin_loaded && ri->vtx_batch_bounds && ri->num_vtx_batch_bounds>0 && ri->ptr_expanded_mapping_info;
}
static s32 r3dAllReady(const R3dWalk *w) { s32 i; for(i=0;i<w->n;i++) if(!r3dRoomReady(w->room[i])) return 0; return 1; }
/* nearest BG hit of from->to in room r as a fraction of the segment (2 = none) */
static f32 r3dBgHitFrac(coord3d *from,coord3d *to,s32 r) {
    HitThing hit; f32 sc=room_data_float1,dx,dy,dz,hx,hy,hz,seg,d;
    memset(&hit,0,sizeof hit);
    if(!bgTestBulletHitBackground(from,to,r,&hit)) return 2.0f;
    dx=(to->x-from->x)*sc;dy=(to->y-from->y)*sc;dz=(to->z-from->z)*sc;
    hx=hit.hitpos.x-from->x*sc;hy=hit.hitpos.y-from->y*sc;hz=hit.hitpos.z-from->z*sc;
    seg=dx*dx+dy*dy+dz*dz;d=hx*hx+hy*hy+hz*hz;
    if(seg<=0 || hx*dx+hy*dy+hz*dz<0 || d>=seg) return 2.0f;
    return sqrtf(d/seg);
}
/* nearest hit of from->to with the room's SECONDARY (translucent) list: grilles,
 * glass panes and other see-through BG. The stock bullet test only walks the
 * primary list, so a 3D line would otherwise pass them; here they block.
 * Walks G_VTX / TRI1 / TRI4 up to G_ENDDL (bounded by the list's size).
 * Fraction of the segment, 2 = none (or no secondary list loaded). */
extern bool intersectRayTriangle(Vertex *,Vertex *,Vertex *,coord3d *,coord3d *,coord3d *,coord3d *,HitThing *);
static f32 r3dSecHitFrac(coord3d *from,coord3d *to,s32 r) {
    s_room_info *ri=&g_BgRoomInfo[r]; Gfx *g=(Gfx *)ri->ptr_secondary_expanded_mapping_info;
    Vertex *slot[16]; coord3d f,t,d,*org=&ptr_bgdata_room_fileposition_list[r].pos; f32 sc=room_data_float1,best=2.0f,seg;
    s32 c,k,ncmd=ri->usize_secondary_DL_binary>0?ri->usize_secondary_DL_binary/8:16384;
    if(!g || !ri->vertices) return 2.0f;
    for(k=0;k<16;k++) slot[k]=NULL;
    f.x=from->x*sc;f.y=from->y*sc;f.z=from->z*sc;t.x=to->x*sc;t.y=to->y*sc;t.z=to->z*sc;
    d.x=t.x-f.x;d.y=t.y-f.y;d.z=t.z-f.z;seg=d.x*d.x+d.y*d.y+d.z*d.z;
    if(seg<=0) return 2.0f;
    for(c=0;c<ncmd;c++) {
        u32 w0=g[c].words.w0,w1=g[c].words.w1; s32 op=(s8)(w0>>24),tri[4][3],nt=0,j;
        if(op==(s8)G_ENDDL) break;
        if(op==G_VTX) {
            s32 n=((w0>>20)&15)+1,idx=(w0>>16)&15;
            Vertex *base=(Vertex *)((u8 *)ri->vertices+(w1&0xffffff));
            for(k=0;k<n && idx+k<16;k++) slot[idx+k]=base+k;
            continue;
        }
        if(op==(s8)G_TRI1) { tri[0][0]=((w1>>16)&255)/10;tri[0][1]=((w1>>8)&255)/10;tri[0][2]=(w1&255)/10;nt=1; }
        else if(op==(s8)0xB1) {   /* G_TRI4 (GE F3D) */
            for(k=0;k<4;k++) { s32 x=(w1>>(k*8))&15,y=(w1>>(k*8+4))&15,z=(w0>>(k*4))&15; if(!(x|y|z)) continue; tri[nt][0]=x;tri[nt][1]=y;tri[nt][2]=z;nt++; }
        }
        for(j=0;j<nt;j++) {
            HitThing h; f32 hx,hy,hz,dd;
            if(tri[j][0]>15 || tri[j][1]>15 || tri[j][2]>15 || !slot[tri[j][0]] || !slot[tri[j][1]] || !slot[tri[j][2]]) continue;
            memset(&h,0,sizeof h);
            if(!intersectRayTriangle(slot[tri[j][0]],slot[tri[j][1]],slot[tri[j][2]],org,&f,&t,&d,&h)) continue;
            hx=h.hitpos.x-f.x;hy=h.hitpos.y-f.y;hz=h.hitpos.z-f.z;dd=hx*hx+hy*hy+hz*hz;
            if(hx*d.x+hy*d.y+hz*d.z<0 || dd>=seg) continue;
            dd=sqrtf(dd/seg); if(dd<best) best=dd;
        }
    }
    return best;
}
/* first BG hit (primary + secondary list) over every walked room (fraction, 2 = none); *room = that room */
static f32 r3dBgFirst(coord3d *a,coord3d *b,const R3dWalk *w,s32 *room) {
    f32 best=2.0f,t; s32 i;
    if(room) *room=-1;
    for(i=0;i<w->n;i++) {
        t=r3dBgHitFrac(a,b,w->room[i]); if(t<best) { best=t; if(room) *room=w->room[i]; }
        t=r3dSecHitFrac(a,b,w->room[i]); if(t<best) { best=t; if(room) *room=w->room[i]; }
    }
    return best;
}
/* first crossing of a->b with the collision prism of a prop in the walked rooms
 * (stock edges, 3D height check as the stock "over or under"), fraction, 2 = none */
static f32 r3dPropsHitFrac(coord3d *a,coord3d *b,const R3dWalk *w,PropRecord *skip1,PropRecord *skip2,PropRecord *skip3) {
    s32 rooms[R3D_MAX+1],i; s16 *ip; f32 best=2.0f;
    coord2d sa,sb,pa,pb;
    for(i=0;i<w->n;i++) rooms[i]=w->room[i];
    rooms[w->n]=-1;
    roomGetProps(rooms);
    sa.f[0]=a->x;sa.f[1]=a->z;sb.f[0]=b->x;sb.f[1]=b->z;
    for(ip=ptr_list_object_lookup_indices;ip && *ip>=0;ip++) {
        PropRecord *pr=&g_Props[*ip]; struct rect4f *poly=NULL; s32 n=0; f32 top=0,bot=0;
        if(pr==skip1 || pr==skip2 || pr==skip3 || !propIsOfCdType(pr,R3D_CDTYPES)) continue;
        chraiGetCollisionBounds(pr,&poly,&n,&top,&bot);
        if(!poly || n<=0) continue;
        if(n>4) n=4;   /* rect4f holds 4 corners (stock prisms are quads) */
        for(i=0;i<n;i++) {
            s32 j=(i+1)%n; f32 t,y;
            if(!doSegmentsIntersect(a->x,a->z,b->x,b->z,poly->points[i].f[0],poly->points[i].f[1],poly->points[j].f[0],poly->points[j].f[1])) continue;
            pa=poly->points[i];pb=poly->points[j];
            t=calculateSegmentIntersectionFraction(&sa,&sb,&pa,&pb);
            if(t<0) t=0; if(t>1) t=1;
            y=a->y+(b->y-a->y)*t;
            if(y>bot && y<top && t<best) best=t;
        }
    }
    return best;
}
/* the room a point is in: walk up from a floor point of known room (feet) to it */
static s32 r3dRoomAbove(s32 floorRoom,const coord3d *floorPt,const coord3d *pt) {
    R3dWalk w; r3dWalk(floorRoom,floorPt,pt,&w);
    return w.bad?-1:w.endRoom;
}
#endif

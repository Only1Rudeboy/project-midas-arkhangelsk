/* control_v14 offline harness helper: every ROM room's live buffers.
 * rooms_<bg>.pack (extract_rom.py) holds each room's inflated point table and
 * display lists as the ROM stores them (big-endian). Here they become what the
 * port's room loader leaves in g_BgRoomInfo: host-order vertices (s16 fields,
 * colour bytes as is), host-order Gfx words, and bg.c's vertex batch bounds.
 * trAllFirst is the INDEPENDENT wall test of the v14 tests: every triangle of
 * every loaded room (primary and secondary list), double precision
 * Moller-Trumbore, no room walk - a line it finds blocked went through
 * something, whatever the runtime walk believed. */
#ifndef CONTROL_V14_TROOM_H
#define CONTROL_V14_TROOM_H
typedef struct { s32 room, nv, np, ns, nb, on; u8 *vtx; Gfx *pri, *sec; RoomVtxBatchBounds *b; } TRoom;
static TRoom trooms[256]; static s32 ntrooms;
static u32 trbe(const u8 *p) { return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3]; }
static Gfx *trDl(const u8 *src, s32 n) {
    Gfx *g; s32 i;
    if(n<=0) return NULL;
    g=calloc(n/8+1,sizeof *g);
    for(i=0;i<n/8;i++){g[i].words.w0=trbe(src+i*8);g[i].words.w1=trbe(src+i*8+4);}
    return g;
}
/* bg.c bgBuildRoomVtxBounds, same algorithm */
static s32 trBounds(TRoom *t) {
    s32 n=0,c; bg_room_data *r=&ptr_bgdata_room_fileposition_list[t->room];
    if(!t->pri) return 0;
    for(c=0;(s8)(t->pri[c].words.w0>>24)!=(s8)0xb8;c++) if((s8)(t->pri[c].words.w0>>24)==G_VTX) n++;
    t->b=calloc(n+1,sizeof *t->b); n=0;
    for(c=0;(s8)(t->pri[c].words.w0>>24)!=(s8)0xb8;c++){
        RoomVtxBatchBounds *b; u32 cnt,i; s32 k; const Vtx *v;
        if((s8)(t->pri[c].words.w0>>24)!=G_VTX) continue;
        b=&t->b[n++];b->gdlindex=c;b->pad02=0;
        for(k=0;k<3;k++){b->min[k]=0x7fff;b->max[k]=-0x8000;}
        cnt=((((t->pri[c].words.w0>>16)&0xFF)>>4)&0xf)+1;v=(const Vtx *)(t->vtx+(t->pri[c].words.w1&0xffffff));
        for(i=0;i<cnt;i++)for(k=0;k<3;k++){if(b->min[k]>v[i].v.ob[k])b->min[k]=v[i].v.ob[k];if(b->max[k]<v[i].v.ob[k])b->max[k]=v[i].v.ob[k];}
        for(k=0;k<3;k++)if(b->min[k]==b->max[k])b->max[k]++;
        b->min[0]+=(s32)r->pos.x;b->max[0]+=(s32)r->pos.x;b->min[1]+=(s32)r->pos.y;b->max[1]+=(s32)r->pos.y;b->min[2]+=(s32)r->pos.z;b->max[2]+=(s32)r->pos.z;
    }
    return n;
}
static TRoom *trFind(s32 room) { s32 i; for(i=0;i<ntrooms;i++) if(trooms[i].room==room) return &trooms[i]; return NULL; }
/* publish (on=1) / drop (on=0) one room in g_BgRoomInfo */
static void trSet(s32 room, s32 on) {
    TRoom *t=trFind(room); s_room_info *ri;
    if(!t) return;
    ri=&g_BgRoomInfo[room]; t->on=on;
    if(!on){ri->model_bin_loaded=0;ri->vertices=NULL;ri->ptr_expanded_mapping_info=NULL;ri->ptr_secondary_expanded_mapping_info=NULL;ri->vtx_batch_bounds=NULL;ri->num_vtx_batch_bounds=0;return;}
    ri->vertices=(Vtx *)t->vtx;ri->ptr_expanded_mapping_info=t->pri;ri->ptr_secondary_expanded_mapping_info=t->sec;
    ri->usize_point_index_binary=t->nv;ri->usize_primary_DL_binary=t->np;ri->usize_secondary_DL_binary=t->ns;
    ri->model_bin_loaded=1;ri->vtx_batch_bounds=t->b;ri->num_vtx_batch_bounds=t->nb;
}
/* load every room of the pack except skipA/skipB (rooms a hook serves), publish them all */
static s32 trLoadPack(const char *path, s32 skipA, s32 skipB) {
    u32 size,n,i,o=8; u8 *d=readFile(path,&size);
    check(size>=8 && !memcmp(d,"RPK1",4),"room pack");
    n=trbe(d+4);
    for(i=0;i<n;i++){
        u32 r=trbe(d+o),nv=trbe(d+o+4),np=trbe(d+o+8),ns=trbe(d+o+12),v; TRoom *t; const u8 *src=d+o+16;
        o+=16+nv+np+ns; check(o<=size,"room pack size");
        if((s32)r==skipA || (s32)r==skipB) continue;
        check(ntrooms<256,"room pack count");
        t=&trooms[ntrooms++]; memset(t,0,sizeof *t); t->room=r; t->nv=nv; t->np=np; t->ns=ns;
        t->vtx=malloc(nv+16);
        for(v=0;v+16<=nv;v+=16){s32 k;for(k=0;k<12;k+=2){u16 h=(u16)((src[v+k]<<8)|src[v+k+1]);memcpy(t->vtx+v+k,&h,2);}memcpy(t->vtx+v+12,src+v+12,4);}
        t->pri=trDl(src+nv,np); t->sec=trDl(src+nv+np,ns);
        t->nb=trBounds(t);
        trSet(r,1);
    }
    return ntrooms;
}
/* ---- independent triangle test ---- */
static s32 trSegTri(const double *o,const double *dd,const double *a,const double *b,const double *c,double *tout) {
    double e1[3],e2[3],p[3],q[3],s[3],det,inv,u,v,t; s32 k;
    for(k=0;k<3;k++){e1[k]=b[k]-a[k];e2[k]=c[k]-a[k];}
    p[0]=dd[1]*e2[2]-dd[2]*e2[1];p[1]=dd[2]*e2[0]-dd[0]*e2[2];p[2]=dd[0]*e2[1]-dd[1]*e2[0];
    det=e1[0]*p[0]+e1[1]*p[1]+e1[2]*p[2];
    if(det>-1e-12 && det<1e-12) return 0;
    inv=1.0/det; for(k=0;k<3;k++) s[k]=o[k]-a[k];
    u=(s[0]*p[0]+s[1]*p[1]+s[2]*p[2])*inv; if(u<0||u>1) return 0;
    q[0]=s[1]*e1[2]-s[2]*e1[1];q[1]=s[2]*e1[0]-s[0]*e1[2];q[2]=s[0]*e1[1]-s[1]*e1[0];
    v=(dd[0]*q[0]+dd[1]*q[1]+dd[2]*q[2])*inv; if(v<0||u+v>1) return 0;
    t=(e2[0]*q[0]+e2[1]*q[1]+e2[2]*q[2])*inv; if(t<0||t>1) return 0;
    *tout=t; return 1;
}
static void trDlTris(const Gfx *g,s32 nbytes,const u8 *vb,const coord3d *org,const double *o,const double *dd,double *best,s32 *hitRoom,s32 room) {
    const u8 *slot[16]={0}; s32 c,k,ncmd=nbytes>0?nbytes/8:1<<20;
    if(!g||!vb) return;
    for(c=0;c<ncmd;c++){
        u32 w0=g[c].words.w0,w1=g[c].words.w1; s32 op=(s8)(w0>>24),tri[4][3],nt=0,j;
        if(op==(s8)0xb8) break;
        if(op==0x04){s32 n=((w0>>20)&15)+1,idx=(w0>>16)&15;for(k=0;k<n&&idx+k<16;k++)slot[idx+k]=vb+(w1&0xffffff)+16*k;continue;}
        if(op==(s8)0xbf){tri[0][0]=((w1>>16)&255)/10;tri[0][1]=((w1>>8)&255)/10;tri[0][2]=(w1&255)/10;nt=1;}
        else if(op==(s8)0xb1){for(k=0;k<4;k++){s32 x=(w1>>(k*8))&15,y=(w1>>(k*8+4))&15,z=(w0>>(k*4))&15;if(!(x|y|z))continue;tri[nt][0]=x;tri[nt][1]=y;tri[nt][2]=z;nt++;}}
        for(j=0;j<nt;j++){
            double P[3][3],t; s32 m;
            for(m=0;m<3;m++){const s16 *s=(const s16 *)slot[tri[j][m]];if(!s) goto next;P[m][0]=s[0]+org->x;P[m][1]=s[1]+org->y;P[m][2]=s[2]+org->z;}
            if(trSegTri(o,dd,P[0],P[1],P[2],&t) && t<*best){*best=t;if(hitRoom)*hitRoom=room;}
            next:;
        }
    }
}
/* first crossing (fraction of a->b, world units) with any triangle of any published room; 2 = none */
static double trAllFirst(const coord3d *a,const coord3d *b,s32 *hitRoom) {
    double o[3],dd[3],best=2.0; s32 r; f32 sc=room_data_float1;
    o[0]=a->x*sc;o[1]=a->y*sc;o[2]=a->z*sc;dd[0]=b->x*sc-o[0];dd[1]=b->y*sc-o[1];dd[2]=b->z*sc-o[2];
    if(hitRoom)*hitRoom=-1;
    for(r=1;r<g_MaxNumRooms;r++){
        s_room_info *ri=&g_BgRoomInfo[r];
        if(!ri->model_bin_loaded||!ri->vertices) continue;
        trDlTris(ri->ptr_expanded_mapping_info,ri->usize_primary_DL_binary,(const u8 *)ri->vertices,&ptr_bgdata_room_fileposition_list[r].pos,o,dd,&best,hitRoom,r);
        trDlTris(ri->ptr_secondary_expanded_mapping_info,ri->usize_secondary_DL_binary,(const u8 *)ri->vertices,&ptr_bgdata_room_fileposition_list[r].pos,o,dd,&best,hitRoom,r);
    }
    return best;
}
#endif

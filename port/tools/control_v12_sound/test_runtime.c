/* control_v12 sound offline real-ROM regression (v7 base + v8/v9 runtime + v10 sight + v11 shots + v12 hatch/lift sounds). NOT the game; no SDL or startup.
 * Production stan/BG/setup converters, the real stan finder/walker, the real
 * stock pad binder and the Control hook, at Control's real scale.
 * Passes: 0 = 141-portal fixture + compiled setup, 1 = real ROM BG (141
 * portals) + real ROM setup, 2 = 148-portal fixture, 3 = fail-closed cases.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "../../src/port_controlpatch.c"
#include "frametiming.h"
u32 g_PortHwWork[PORTHW_WORK_COUNT];
static struct StanPrefixRecord *fixture;
extern int memcmp(const void *,const void *,size_t);
extern char *strstr(const char *,const char *);
#include "../../../assets/obseg/setup/UsetupcontrolZ.c"

_Static_assert(PROP_VERTDOOR==176,"Natalya blast door model");
_Static_assert(PROP_ROOFGUN==98,"room 85 roof gun model");
_Static_assert(sizeof(kCp93Dl)<=4096*8,"room 93 DL fits bg.c controlScratch");
_Static_assert(sizeof(kCp85Dl)<=4096*8,"room 85 DL fits bg.c controlScratch");

stagesetup g_CurrentSetup;
s_room_info g_BgRoomInfo[400];
bg_room_data *ptr_bgdata_room_fileposition_list;
bg_portal_data_entry *g_BgPortals;
s32 g_MaxNumRooms;
static bg_room_data stockrooms[96];
static bg_portal_data_entry stockportals[PORTMAX];
static struct {u8 n,pad[3];f32 p[4][3];} oldportal={4,{0},{{-1886,113,-485},{-1960,113,-483},{-1960,0,-483},{-1886,0,-485}}};
void *portAllocHigh(u32 n) { return calloc(1,n); }
static f32 padScale;
f32 get_room_data_float2(void) { return padScale; }
void ge_dbg_vec(const char *t,const f32 *v,s32 n) {}
char *tokenFind(s32 index,const char *str) {return NULL;}
void setCurrentRoom(s32 room) {}
static s32 fails;
static void check(s32 ok,const char *why) {if(!ok){fprintf(stderr,"FAIL: %s\n",why);exit(1);}}
/* teleport stubs: Bond, camera, stage, spawn adjust, console */
static struct player tplayer; static PropRecord tbond;
struct player *g_CurrentPlayer;
enum CAMERAMODE g_CameraMode;
static s32 tstage=LEVELID_CONTROL, trefuse, tadj, tprints;
static char tlast[256];
s32 lvlGetCurrentStageToLoad(void){return tstage;}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **st,f32 facing,bool b){
    s32 i; tadj++;
    if(trefuse>0){trefuse--;return FALSE;}
    /* refuse any spot within 30 units of a live guard pad, like a chr overlap */
    for(i=231;i<=232;i++){f32 dx=pos->x-g_CurrentSetup.pads[i].pos.x,dz=pos->z-g_CurrentSetup.pads[i].pos.z;
        if(dx*dx+dz*dz<30*30) return FALSE;}
    return TRUE;}
void portConPrintf(s32 m,const char *fmt,...){va_list ap;va_start(ap,fmt);vsnprintf(tlast,sizeof tlast,fmt,ap);va_end(ap);tprints++;}
void portConLogf(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);}
/* v8 runtime stubs: same contracts as the game's functions */
s32 alarm_timer; s32 g_ClockTimer;
void alarmActivate(void){if(alarm_timer<1)alarm_timer=1;}
bool alarmIsActive(void){return alarm_timer>0;}
static void stockAlarmTick(void){if(alarm_timer>0){alarm_timer+=g_ClockTimer;if(CHROBJ_GAS_TIMER<alarm_timer)alarm_timer=0;}}
static DIFFICULTY tdiff=DIFFICULTY_AGENT; static s32 tlocked;
DIFFICULTY lvlGetSelectedDifficulty(void){return tdiff;}
s32 lvlGetControlsLockedFlag(void){return tlocked;}
ALBank *g_musicSfxBufferPtr;
/* sound mock. The v8 hum (ENGINE_ROOM_SFX) keeps the v9..v11 single-state
 * counters; every other id gets a state from a pool with the engine's
 * contracts: sndPlaySfx writes the state into *pending and remembers that
 * back-pointer; disposing a state (sndDeactivate here, a stage-unload kill,
 * a voice steal) clears the owner's handle if it still names the state
 * (snd.c sndUnlinkClearSound). A post to a state that is not live = leak/bug. */
static s32 tsndPlays,tsndStops,tsndVol=-1,tsndPlaying,tsndId=-1,tpans;
static u8 tsndState[64];
#define TSND_POOL 8
static struct { u8 blob[64]; s32 live, id, vol, pans, posts, life; f32 pitch; coord3d pan; ALSoundState **owner; } tsp[TSND_POOL];
static s32 tspPlays[400], tspStops[400], tspBad, tspFull;
static s32 tspIdx(ALSoundState *st){for(s32 i=0;i<TSND_POOL;i++)if(st==(ALSoundState *)tsp[i].blob)return i;return -1;}
static void tspDispose(s32 i){if(tsp[i].owner && *tsp[i].owner==(ALSoundState *)tsp[i].blob)*tsp[i].owner=NULL;tsp[i].live=0;tsp[i].owner=NULL;}
static s32 tspLive(s32 id){s32 n=0;for(s32 i=0;i<TSND_POOL;i++)if(tsp[i].live && (id<0||tsp[i].id==id))n++;return n;}
static s32 tspFind(s32 id){for(s32 i=0;i<TSND_POOL;i++)if(tsp[i].live && tsp[i].id==id)return i;return -1;}
static void tspEngineTick(void){for(s32 i=0;i<TSND_POOL;i++)if(tsp[i].live && tsp[i].life>0 && --tsp[i].life==0)tspDispose(i);}   /* one-shots end (0.23 s) */
static void tspKillAll(void){for(s32 i=0;i<TSND_POOL;i++)if(tsp[i].live)tspDispose(i);}   /* lv.c portSndKillAllSfx */
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b,s16 id,ALSoundState *pending){
    if(id==ENGINE_ROOM_SFX){tsndPlays++;tsndId=id;tsndPlaying=1;if(pending)*(ALSoundState **)pending=(ALSoundState *)tsndState;return (ALSoundState *)tsndState;}
    for(s32 i=0;i<TSND_POOL;i++)if(!tsp[i].live){memset(&tsp[i],0,sizeof tsp[i]);tsp[i].live=1;tsp[i].id=id;tsp[i].vol=-1;tsp[i].pitch=1.0f;
        tsp[i].owner=(ALSoundState **)pending;tsp[i].life=id==DOOR_LOCK_SFX?14:-1;if(pending)*(ALSoundState **)pending=(ALSoundState *)tsp[i].blob;if(id>=0&&id<400)tspPlays[id]++;return (ALSoundState *)tsp[i].blob;}
    tspFull++;return NULL;}
u8 sndGetPlayingState(ALSoundState *st){s32 i;if(st==(ALSoundState *)tsndState)return tsndPlaying;i=tspIdx(st);if(i>=0&&!tsp[i].live)tspBad++;return i>=0&&tsp[i].live;}
void sndDeactivate(ALSoundState *st){s32 i;if(st==(ALSoundState *)tsndState){tsndPlaying=0;tsndStops++;return;}
    i=tspIdx(st);if(i<0||!tsp[i].live){tspBad++;return;}if(tsp[i].id>=0&&tsp[i].id<400)tspStops[tsp[i].id]++;tspDispose(i);}
void sndCreatePostEvent(ALSoundState *st,s16 ev,s32 v){s32 i;if(st==(ALSoundState *)tsndState){if(ev==AL_SNDP_VOL_EVT)tsndVol=v;return;}
    i=tspIdx(st);if(i<0||!tsp[i].live){tspBad++;return;}tsp[i].posts++;
    if(ev==AL_SNDP_VOL_EVT)tsp[i].vol=v;else if(ev==AL_SNDP_PITCH_EVT){union{s32 i;f32 f;}u;u.i=v;tsp[i].pitch=u.f;}}
void portSndApplyPan(ALSoundState *st,coord3d *pos){s32 i;tpans++;i=tspIdx(st);if(i<0)return;if(!tsp[i].live){tspBad++;return;}tsp[i].pans++;tsp[i].pan=*pos;}
static s32 tdistReal;   /* v12 tests: the real propobj.c distance volume from Bond (else full, as v9..v11) */
s32 sub_GAME_7F053894(coord3d *pos,f32 lo,f32 hi){f32 dx,dy,dz,d;if(!tdistReal)return 0x7fff;
    dx=tbond.pos.x-pos->x;dy=tbond.pos.y-pos->y;dz=tbond.pos.z-pos->z;d=sqrtf(dx*dx+dy*dy+dz*dz);
    if(d<=200.0f)return 0x7fff;if(hi<=d)return 0;if(lo<=d)return (s32)(((hi-d)*10000.0f)/(hi-lo));
    return 0x7fff-(s32)((sqrtf(d-200.0f)*22767.0f)/sqrtf(lo-200.0f));}
static s32 tcacheFreed;
void portRoomCacheRoomFreed(s32 room){if(room==93)tcacheFreed++;}
static ChrRecord tg3chr; static PropRecord tg3prop; static s32 tspawns,tspawnPad,tspawnBody,tspawnAi,tspawnRefuse,tgive,truns,tdoorAct;
static coord3d trunPos;
AIRecord *ailistFindById(s32 id){static u8 ai[8];tspawnAi=id;return (AIRecord *)ai;}
PropRecord *chrSpawnAtPad(ChrRecord *self,s32 body,s32 head,s32 pad,AIListRecord *ai,s32 flags){
    if(tspawnRefuse){tspawnRefuse--;return NULL;}
    tspawns++;tspawnPad=pad;tspawnBody=body;memset(&tg3chr,0,sizeof tg3chr);memset(&tg3prop,0,sizeof tg3prop);
    tg3prop.type=PROP_TYPE_CHR;tg3prop.chr=&tg3chr;tg3chr.chrnum=5000;tg3chr.prop=&tg3prop;tg3prop.pos=g_CurrentSetup.pads[pad].pos;tg3prop.stan=g_CurrentSetup.pads[pad].stan;return &tg3prop;}
PropRecord *chrGiveWeapon(ChrRecord *c,s32 prop,ITEM_IDS item,s32 f){static PropRecord w;if(c==&tg3chr && prop==PROP_CHRMP5K && item==ITEM_MP5K)tgive++;return &w;}
void doorActivate(DoorRecord *d,DOORSTATE st){if(st==DOORSTATE_OPENING)tdoorAct++;}
bool chrIsNotDeadOrShot(ChrRecord *c){return 1;}
s32 chrHasStoppedOrPatroling(ChrRecord *c){return 1;}
void sub_GAME_7F024CF8(ChrRecord *c,coord3d *pos){if(c==&tg3chr){truns++;trunPos=*pos;}}
bool objIsHealthy(ObjectRecord *o){return 1;}
static s32 tcoll;
void chrobjCollisionRelated(ObjectRecord *o){tcoll++;}

extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
static void *readFile(const char *path,u32 *size) {
    FILE *f=fopen(path,"rb");check(f!=NULL,"input file");
    fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    void *p=malloc(*size);check(fread(p,1,*size,f)==*size,"input read");fclose(f);return p;
}
static PadRecord scaledPads[232];   /* 231 stock + terminator */
static BoundPadRecord scaledBounds[198];
static stagesetup romSetup;
static void scaleSetup(s32 useRom) {
    g_CurrentSetup=useRom?romSetup:UsetupcontrolZ;
    memcpy(scaledPads,g_CurrentSetup.pads,sizeof scaledPads);
    memcpy(scaledBounds,g_CurrentSetup.boundpads,sizeof scaledBounds);
    for(s32 i=0;i<231;i++)for(s32 j=0;j<3;j++)scaledPads[i].pos.f[j]*=padScale;
    for(s32 i=0;i<197;i++) {
        for(s32 j=0;j<3;j++)scaledBounds[i].pos.f[j]*=padScale;
        scaledBounds[i].bbox.xmin*=padScale;scaledBounds[i].bbox.xmax*=padScale;
        scaledBounds[i].bbox.ymin*=padScale;scaledBounds[i].bbox.ymax*=padScale;
        scaledBounds[i].bbox.zmin*=padScale;scaledBounds[i].bbox.zmax*=padScale;
    }
    g_CurrentSetup.pads=scaledPads;g_CurrentSetup.boundpads=scaledBounds;
}
static StandTile *floorAt(PadRecord *p,s32 room) {
    u8 r[2]={room,0xff};return stanFindTileBelowPos(&p->pos,room<0?NULL:r,NULL);
}
static StandTile *floorXZ(f32 x,f32 z,s32 room) {
    coord3d p={.x=x*padScale,.y=0,.z=z*padScale};u8 r[2]={room,0xff};return stanFindTileBelowPos(&p,room<0?NULL:r,NULL);
}
/* Walk authored (a)->(b) through linked tiles with the real stan walker. */
static StandTile *walk(f32 ax,f32 az,f32 bx,f32 bz) {
    StandTile *t=floorXZ(ax,az,-1);
    if(!t) return NULL;
    if(!walkTilesBetweenPoints_NoCallback(&t,ax*padScale,az*padScale,bx*padScale,bz*padScale)) return NULL;
    return t;
}
/* Static display-list validation: loads in range, TRI indices loaded, ends b8. */
static void checkDl(const u8 *dl,u32 dlsize,u32 vtxbytes,const char *name) {
    s32 loaded[16]; u32 o, tris=0; s32 ended=0;
    for(s32 i=0;i<16;i++)loaded[i]=0;
    for(o=0;o<dlsize;o+=8) {
        u32 w0=(dl[o]<<24)|(dl[o+1]<<16)|(dl[o+2]<<8)|dl[o+3], w1=(dl[o+4]<<24)|(dl[o+5]<<16)|(dl[o+6]<<8)|dl[o+7];
        u32 op=w0>>24;
        if(op==0x04){u32 n=((w0>>20)&15)+1,idx=(w0>>16)&15,off=w1&0xffffff;
            check((w1>>24)==0x0e && (w0&0xffff)==n*16 && idx+n<=16 && off%16==0 && off+n*16<=vtxbytes,name);
            for(u32 i=0;i<n;i++)loaded[idx+i]=1;}
        else if(op==0xb1){for(s32 k=0;k<4;k++){s32 a=(w1>>(k*8+4))&15,b=(w1>>(k*8))&15,c=(w0>>(k*4))&15;
            if(!(a|b|c))continue;check(loaded[a]&&loaded[b]&&loaded[c],name);tris++;}}
        else if(op==0xbf){s32 a=((w1>>16)&255)/10,b=((w1>>8)&255)/10,c=(w1&255)/10;if(w1)check(loaded[a]&&loaded[b]&&loaded[c],name);tris++;}
        else if(op==0xb8){ended=1;break;}
        else check(op==0xe7||op==0xba||op==0xb9||op==0xfc||op==0xbb||op==0xb7||op==0xb6||op==0xfb||op==0xc0,name);
    }
    check(ended && o+8==dlsize,name);
    printf("PASS DL %s: %u bytes, %u triangles, vertex table %u bytes\n",name,dlsize,tris,vtxbytes);
}
/* ---- v9 runtime: hatch + lift, 3D fans, hum, panel (007), guard 3 (007) */
static u8 *tvb,*tref; static Gfx *tgdl; static RoomVtxBatchBounds *tbounds; static s32 tnbounds;
static struct BulletImpact timpacts[BULLET_IMPACT_BUFFER_LEN];
struct BulletImpact *g_BulletImpactBuffer=timpacts;
struct coord3d *getRoomPositionByIndex(s32 room){return &ptr_bgdata_room_fileposition_list[room].pos;}
/* bg.c bgBuildRoomVtxBounds, same algorithm, on the test's buffers */
static s32 tbuildBounds(RoomVtxBatchBounds *out){
    s32 n=0;bg_room_data *r=&ptr_bgdata_room_fileposition_list[93];
    for(s32 c=0;(s8)(tgdl[c].words.w0>>24)!=(s8)0xb8;c++){
        if((s8)(tgdl[c].words.w0>>24)!=G_VTX)continue;
        RoomVtxBatchBounds *b=&out[n++];b->gdlindex=c;b->pad02=0;
        for(s32 k=0;k<3;k++){b->min[k]=0x7fff;b->max[k]=-0x8000;}
        u32 cnt=((((tgdl[c].words.w0>>16)&0xFF)>>4)&0xf)+1;const Vtx *v=(const Vtx *)(tvb+(tgdl[c].words.w1&0xffffff));
        for(u32 i=0;i<cnt;i++)for(s32 k=0;k<3;k++){if(b->min[k]>v[i].v.ob[k])b->min[k]=v[i].v.ob[k];if(b->max[k]<v[i].v.ob[k])b->max[k]=v[i].v.ob[k];}
        for(s32 k=0;k<3;k++)if(b->min[k]==b->max[k])b->max[k]++;
        b->min[0]+=(s32)r->pos.x;b->max[0]+=(s32)r->pos.x;b->min[1]+=(s32)r->pos.y;b->max[1]+=(s32)r->pos.y;b->min[2]+=(s32)r->pos.z;b->max[2]+=(s32)r->pos.z;
    }
    return n;
}
static void tloadRoom93(void){   /* fresh copy = a room (re)load through the real hook (host byte order) */
    s32 sz=0;
    tvb=malloc(sizeof kCp93Vtx);check(portControlRoomData(93,0,tvb,sizeof kCp93Vtx,&sz)==1 && sz==(s32)sizeof kCp93Vtx,"room 93 vertex stream");
    if(!tref){tref=malloc(sz);memcpy(tref,tvb,sz);}
    if(!tgdl){tgdl=malloc(sizeof kCp93Dl);for(u32 i=0;i<sizeof kCp93Dl/8;i++){const u8 *d=kCp93Dl+i*8;
        tgdl[i].words.w0=(d[0]<<24)|(d[1]<<16)|(d[2]<<8)|d[3];tgdl[i].words.w1=(d[4]<<24)|(d[5]<<16)|(d[6]<<8)|d[7];}}
    g_BgRoomInfo[93].vertices=(Vtx *)tvb;g_BgRoomInfo[93].model_bin_loaded=1;g_BgRoomInfo[93].ptr_expanded_mapping_info=tgdl;
    g_BgRoomInfo[93].usize_point_index_binary=sizeof kCp93Vtx;g_BgRoomInfo[93].room_rendered=1;
    if(!tbounds)tbounds=malloc(4096*sizeof *tbounds);
    tnbounds=tbuildBounds(tbounds);g_BgRoomInfo[93].vtx_batch_bounds=tbounds;g_BgRoomInfo[93].num_vtx_batch_bounds=tnbounds;
}
static void tticks(s32 n){for(s32 i=0;i<n;i++){portControlTick();stockAlarmTick();tspEngineTick();}}
static PropRecord tgunprop,tdoorprop; static u8 tcollblk[64];
static void tgunInit(void){   /* what prop.c/setupAutogun leave on the live record */
    AutogunRecord *g=s_cpGunRec;PadRecord *p=&g_CurrentSetup.pads[233];
    memset(&tgunprop,0,sizeof tgunprop);tgunprop.obj=(ObjectRecord *)g;tgunprop.type=PROP_TYPE_OBJ;
    tgunprop.pos=p->pos;tgunprop.stan=p->stan;g->prop=&tgunprop;g->runtime_pos=p->pos;
    g->aimdist=900.0f;g->rot_related=3.14159f;g->unk98=0.2f;g->unk90=g->rot_related;g->unk9C=0.2f;g->is_active=0;
    g->ptr_allocated_collisiondata_block=(void *)tcollblk;
    memset(&tdoorprop,0,sizeof tdoorprop);tdoorprop.obj=(ObjectRecord *)s_cpDoorRec;s_cpDoorRec->prop=&tdoorprop;
    s_cpDoorRec->frac=0;s_cpDoorRec->maxFrac=1.0f;
}
static const s16 *tob(s32 i){return (const s16 *)(tvb+kCpAnimVtx[i].idx*16);}
static s32 tgrpMoved(s32 grp){s32 m=0;for(s32 i=0;i<CP_NANIMVTX;i++)if(kCpAnimVtx[i].grp==grp && memcmp(tvb+kCpAnimVtx[i].idx*16,tref+kCpAnimVtx[i].idx*16,16))m++;return m;}
static s32 tgrpCount(s32 grp){s32 m=0;for(s32 i=0;i<CP_NANIMVTX;i++)if(kCpAnimVtx[i].grp==grp)m++;return m;}
static s32 tstaticTouched(void){s32 o=0;for(u32 v=0;v<sizeof kCp93Vtx/16;v++){if(v>=CP_ANIM_V0 && v<CP_ANIM_V0+CP_NANIMVTX)continue;
    s32 panel=0;for(s32 i=0;i<CP_NPANELVTX;i++)if(kCpPanelVtx[i].idx==v)panel=1;
    if(panel){if(memcmp(tvb+v*16,tref+v*16,12))o++;}else if(memcmp(tvb+v*16,tref+v*16,16))o++;}return o;}
/* every moving vertex where the pose says (independent re-computation, double precision) */
static s32 tposeErr(const CpPose *P,f32 fan){
    s32 bad=0;
    for(s32 i=0;i<CP_NANIMVTX;i++){s32 g=kCpAnimVtx[i].grp;double x=kCpAnimVtx[i].fx,y=kCpAnimVtx[i].fy,a=0;
        if(g==CP_G_BOLTS)x-=P->bolt;
        if(g==CP_G_LEAF_W||g==CP_G_BOLTS)a=P->phiW;if(g==CP_G_LEAF_E)a=-P->phiE;if(g==CP_G_FAN0)a=fan;if(g==CP_G_FAN1)a=fan+CP_FAN_PHASE;
        if(a!=0){double r=a*3.14159265358979/180,px=kCpAnimPivot[g][0],py=kCpAnimPivot[g][1],dx=x-px,dy=y-py;x=px+dx*cosf((f32)r)-dy*sinf((f32)r);y=py+dx*sinf((f32)r)+dy*cosf((f32)r);}
        if(g==CP_G_CARRIAGE)y+=P->carr;if(g==CP_G_RAM_STAGE2)y+=P->carr*0.5;
        const s16 *o=tob(i);double ex=o[0]-x,ey=o[1]-y;if(ex<0)ex=-ex;if(ey<0)ey=-ey;if(ex>0.51||ey>0.51||o[2]!=kCpAnimVtx[i].z){if(bad<4)printf("pose: vertex %d grp %d at %d,%d,%d want %.3f,%.3f,%d ex %.3f ey %.3f\n",kCpAnimVtx[i].idx,g,o[0],o[1],o[2],x,y,kCpAnimVtx[i].z,ex,ey);bad++;}}
    return bad;
}
static s32 tboundsFresh(void){static RoomVtxBatchBounds fresh[4096];s32 n=tbuildBounds(fresh);
    return n==tnbounds && memcmp(fresh,g_BgRoomInfo[93].vtx_batch_bounds,n*sizeof *fresh)==0;}
static void timpact(s32 slot,s32 room,f32 x,f32 y,f32 z,PropRecord *prop){
    struct coord3d *rp=getRoomPositionByIndex(93);struct BulletImpact *b=&timpacts[slot];
    memset(b,0,sizeof *b);b->room=room;b->prop=prop;
    for(s32 k=0;k<4;k++){b->vertex_list[k].v.ob[0]=(s16)(x-rp->x+(k&1));b->vertex_list[k].v.ob[1]=(s16)(y-rp->y+(k>>1));b->vertex_list[k].v.ob[2]=(s16)(z-rp->z);}
}
static void tbondAt(s32 pad){tbond.pos=g_CurrentSetup.pads[pad].pos;tbond.stan=g_CurrentSetup.pads[pad].stan;}
static s32 tgunProtected(AutogunRecord *g){ObjectRecord *o=(ObjectRecord *)g;return (o->flags&PROPFLAG_INVINCIBLE) && (o->flags2&PROPFLAG2_SHOOTTHROUGH) && g->aimdist<0 && !g->is_active;}
/* ---- v10: roof gun 3D sight. Stand-ins with the game's contracts:
 * bg.c bgTestBulletHitBackground (nearest hit along the forward ray, scaled
 * room units, every TRI1/TRI4 of the room's live DL + vertices, real
 * line_tri_intersect.c), chrprop.c roomGetProps, chr.c propIsOfCdType,
 * chrai.c chraiGetCollisionBounds on a small prop table. The stock floor
 * test is the real stan.c stanTestLineUnobstructed on the ROM stan. */
extern bool intersectRayTriangle(Vertex *,Vertex *,Vertex *,coord3d *,coord3d *,coord3d *,coord3d *,HitThing *);
f32 room_data_float1=1.0f; s32 g_GlobalTimer;
#define TNPROPS 4
PropRecord g_Props[TNPROPS]; static s16 tpropIdx[TNPROPS+2]; s16 *ptr_list_object_lookup_indices=tpropIdx; s32 num_obj_position_data_entries;
static struct { s32 on; struct rect4f poly; f32 top,bot; } tpb[TNPROPS];
static s32 tbgCalls;
void roomGetProps(s32 *rooms){s32 n=0;for(s32 i=0;i<TNPROPS;i++)if(tpb[i].on)tpropIdx[n++]=i;tpropIdx[n]=-1;}
s32 propIsOfCdType(PropRecord *p,s32 cd){s32 i=p-g_Props;return i>=0 && i<TNPROPS && tpb[i].on && (cd&CDTYPE_OBJS);}
void chraiGetCollisionBounds(PropRecord *p,struct rect4f **poly,s32 *edges,f32 *top,f32 *bot){s32 i=p-g_Props;
    if(i<0||i>=TNPROPS||!tpb[i].on){*edges=0;return;}*poly=&tpb[i].poly;*edges=4;*top=tpb[i].top;*bot=tpb[i].bot;}
void chraiGetCollisionBoundsWithoutY(PropRecord *p,struct rect4f **poly,s32 *edges){f32 a,b;chraiGetCollisionBounds(p,poly,edges,&a,&b);}
/* authored box (x0..x1, z0..z1, y0..y1) as a prop prism in world units */
static void tbox(s32 i,f32 x0,f32 x1,f32 z0,f32 z1,f32 y0,f32 y1){f32 s=padScale;tpb[i].on=1;
    tpb[i].poly.points[0].f[0]=x0*s;tpb[i].poly.points[0].f[1]=z0*s;tpb[i].poly.points[1].f[0]=x1*s;tpb[i].poly.points[1].f[1]=z0*s;
    tpb[i].poly.points[2].f[0]=x1*s;tpb[i].poly.points[2].f[1]=z1*s;tpb[i].poly.points[3].f[0]=x0*s;tpb[i].poly.points[3].f[1]=z1*s;
    tpb[i].bot=y0*s;tpb[i].top=y1*s;g_Props[i].type=PROP_TYPE_OBJ;}
bool bgTestBulletHitBackground(coord3d *from,coord3d *to,s32 room,HitThing *hit){
    s_room_info *ri=&g_BgRoomInfo[room];coord3d f,t,d;Gfx *gdl=ri->ptr_expanded_mapping_info;u8 *vb=(u8 *)ri->vertices;
    Vertex *base=NULL;s32 vo=0,found=0;double best=1e30;coord3d *rp=&ptr_bgdata_room_fileposition_list[room].pos;
    if(!ri->vtx_batch_bounds||!gdl||!vb)return 0;tbgCalls++;
    f.x=from->x*room_data_float1;f.y=from->y*room_data_float1;f.z=from->z*room_data_float1;
    t.x=to->x*room_data_float1;t.y=to->y*room_data_float1;t.z=to->z*room_data_float1;d.x=t.x-f.x;d.y=t.y-f.y;d.z=t.z-f.z;
    for(s32 c=0;;c++){u32 w0=gdl[c].words.w0,w1=gdl[c].words.w1,op=w0>>24;s32 tri[4][3],nt=0;
        if(op==0xb8)break;
        if(op==0x04){vo=(w0>>16)&15;base=(Vertex *)(vb+(w1&0xffffff));continue;}
        if(op==0xbf){tri[0][0]=((w1>>16)&255)/10;tri[0][1]=((w1>>8)&255)/10;tri[0][2]=(w1&255)/10;nt=1;}
        else if(op==0xb1){for(s32 k=0;k<4;k++){s32 a=(w1>>(k*8))&15,b=(w1>>(k*8+4))&15,cc=(w0>>(k*4))&15;if(!(a|b|cc))continue;tri[nt][0]=a;tri[nt][1]=b;tri[nt][2]=cc;nt++;}}
        for(s32 k=0;k<nt;k++){HitThing h;memset(&h,0,sizeof h);
            if(intersectRayTriangle(base+tri[k][0]-vo,base+tri[k][1]-vo,base+tri[k][2]-vo,rp,&f,&t,&d,&h)){
                double dx=h.hitpos.x-f.x,dy=h.hitpos.y-f.y,dz=h.hitpos.z-f.z,dd=dx*dx+dy*dy+dz*dz;
                if(dd<best){best=dd;*hit=h;found=1;}}}
    }
    return found;
}
static Gfx *t85gdl;static u8 *t85vb;static RoomVtxBatchBounds t85b[1];
static void tloadRoom85(void){
    if(!t85gdl){t85gdl=malloc(sizeof kCp85Dl);for(u32 i=0;i<sizeof kCp85Dl/8;i++){const u8 *d=kCp85Dl+i*8;
        t85gdl[i].words.w0=(d[0]<<24)|(d[1]<<16)|(d[2]<<8)|d[3];t85gdl[i].words.w1=(d[4]<<24)|(d[5]<<16)|(d[6]<<8)|d[7];}
        t85vb=malloc(sizeof kCp85Vtx);for(u32 v=0;v<sizeof kCp85Vtx/16;v++){const u8 *src=kCp85Vtx+v*16;u8 *dd=t85vb+v*16;
            for(s32 k=0;k<12;k+=2){u16 h=(u16)((src[k]<<8)|src[k+1]);memcpy(dd+k,&h,2);}memcpy(dd+12,src+12,4);}}
    g_BgRoomInfo[85].vertices=(Vtx *)t85vb;g_BgRoomInfo[85].model_bin_loaded=1;g_BgRoomInfo[85].ptr_expanded_mapping_info=t85gdl;
    g_BgRoomInfo[85].vtx_batch_bounds=t85b;g_BgRoomInfo[85].num_vtx_batch_bounds=1;
}
/* the autogun's sight decision (propobj.c), stock or v10 */
static s32 tgunSees(PropRecord *b,s32 v10,s32 *viaRay){
    AutogunRecord *g=s_cpGunRec;ObjectRecord *go=(ObjectRecord *)g;PropRecord *gp=&tgunprop;
    f32 dx=b->pos.x-gp->pos.x,dz=b->pos.z-gp->pos.z,h=sqrtf(dx*dx+dz*dz);StandTile *ct=gp->stan;s32 stock,r;
    if(viaRay)*viaRay=0;
    if(g->aimdist<0 || h>g->aimdist) return 0;
    if(!(go->flags&(PROPFLAG_NO_AMMO|PROPFLAG_INMOTION)) && (sinf(g->unk90)*dx+cosf(g->unk90)*dz)<=cosf(70*3.14159265f/180)*h) return 0;
    stock=stanTestLineUnobstructed(&ct,gp->pos.x,gp->pos.z,b->pos.x,b->pos.z,0x1B,gp->pos.y,gp->pos.y,b->pos.y,b->pos.y)!=0 && ct==b->stan;
    if(!v10) return stock;
    r=portControlGunSight(go,gp,b,1,stock);
    if(viaRay)*viaRay=r && !stock;
    return r;
}
static s32 tbondXZ(f32 x,f32 z,s32 room,f32 eye){StandTile *t=floorXZ(x,z,room);if(!t||t->room!=room)return 0;
    tbond.stan=t;tbond.pos.x=x*padScale;tbond.pos.z=z*padScale;tbond.pos.y=stanGetPositionYValue(t,tbond.pos.x,tbond.pos.z)+eye;return 1;}
/* barrel (pitch pivot -> tip, +-16 lateral, +-11.5 deg sway) inside room-93 geometry when aimed at Bond's chest */
static s32 tbarrelInWall(f32 *depth){
    f32 s=padScale;coord3d p=tgunprop.pos,c=tbond.pos,a,b;HitThing h;s32 bad=0;p.y-=CP_SIGHT_EYE_DY*s;c.y-=CP_SIGHT_CHEST_DY;
    f32 dx=c.x-p.x,dy=c.y-p.y,dz=c.z-p.z,hz=sqrtf(dx*dx+dz*dz),L=54.6f*s;
    for(s32 sw=-1;sw<=1;sw++)for(s32 lat=-1;lat<=1;lat++){f32 cp=hz/sqrtf(hz*hz+dy*dy),sp=dy/sqrtf(hz*hz+dy*dy),f0x=hz>0?dx/hz:0,f0z=hz>0?dz/hz:1,cs=cosf(sw*0.2f),sn=sinf(sw*0.2f);
        f32 fx=f0x*cs+f0z*sn,fz=f0z*cs-f0x*sn;   /* no atan2: implicit in libultra math.h (x87 stack) */a=p;a.x+=lat*16*s*fz;a.z-=lat*16*s*fx;b=a;b.x+=L*cp*fx;b.y+=L*sp;b.z+=L*cp*fz;
        memset(&h,0,sizeof h);if(bgTestBulletHitBackground(&a,&b,93,&h)){f32 hx=h.hitpos.x/room_data_float1-a.x,hy=h.hitpos.y/room_data_float1-a.y,hzz=h.hitpos.z/room_data_float1-a.z,d=sqrtf(hx*hx+hy*hy+hzz*hzz);
            if(d<L){bad=1;if(L-d>*depth)*depth=L-d;}}}
    return bad;
}
static void sightTests(void){
    AutogunRecord *g=s_cpGunRec;ObjectRecord *go=(ObjectRecord *)g;f32 s=padScale;s32 v,ray;
    static ObjectRecord other;
    room_data_float1=1.0f/padScale;memset(tpb,0,sizeof tpb);go->flags&=~PROPFLAG_INMOTION;   /* fresh setup record */
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tloadRoom85();tgunInit();
    g->aimdist=2000.0f;g->rot_related=219.25f*3.14159265f/180;g->unk88=4*3.14159265f;g->unk8C=-4*3.14159265f;g->unk98=0;
    s_cpDoorRec->frac=0;tdoorprop.pos.x=kCpDoorPos[0]*s;tdoorprop.pos.z=kCpDoorPos[2]*s;
    /* blast door: closed prism over the doorway (props slot 0 = the door) */
    tbox(0,-1405,-1292,140,147,0,151);
    g_ClockTimer=1;tbondAt(231);tticks(2);
    check(s_cpRt.gunState==CP_GUN_RETRACTED && !(go->flags&PROPFLAG_INMOTION),"v10 stowed: no all-round latch");
    /* stowed: every spot unseen, hook passes the stock value through */
    {s32 seen=0;for(f32 x=-1490;x<=-1160;x+=12)for(f32 z=146;z<=455;z+=12)if(tbondXZ(x,z,93,160))seen+=tgunSees(&tbond,1,NULL);
     check(seen==0,"stowed gun never sees Bond (v10 code path)");}
    tbondXZ(-1214,404,93,160);check(portControlGunSight(go,&tgunprop,&tbond,1,0)==0 && portControlGunSight(go,&tgunprop,&tbond,1,1)==1 && tbgCalls==0,"stowed: hook = stock value, no ray");
    alarmActivate();tticks(CP_SEQ_END+5);
    check(s_cpRt.gunState==CP_GUN_ACTIVE && (go->flags&PROPFLAG_INMOTION),"active: all-round latch set at once");
    g->unk90=g->rot_related;
    /* other autoguns: stock result unchanged for every combination */
    for(s32 y=0;y<2;y++)for(s32 st=0;st<2;st++)check(portControlGunSight(&other,&tgunprop,&tbond,y,st)==st,"other autogun: stock result");
    puts("PASS v10 hook: stowed = stock (never sees), other guns = stock, latch at activation");
    /* floor grid of room 93, standing (eye 160) and crouched (eye 60) */
    for(s32 pose=0;pose<2;pose++){f32 eye=pose?60:160;s32 n=0,v9=0,v10n=0,near=0,nearV9=0,nearV10=0,viaRay=0,wall9=0,wall10=0;f32 dep9=0,dep10=0;
        s32 missN=0;f32 mx[8],mz[8];
        for(f32 x=-1490;x<=-1160;x+=6)for(f32 z=146;z<=455;z+=6){
            if(!tbondXZ(x,z,93,eye))continue;n++;
            /* v9 = stock autogun without the latch */
            go->flags&=~PROPFLAG_INMOTION;s32 a=tgunSees(&tbond,0,NULL);go->flags|=PROPFLAG_INMOTION;
            g_GlobalTimer+=CP_SIGHT_TICKS;s32 b=tgunSees(&tbond,1,&ray);
            f32 dx=x+1214,dz=z-404;s32 isNear=dx*dx+dz*dz<120*120;
            if(getenv("CP10_MAP") && *getenv("CP10_MAP")){static FILE *mf;if(!mf)mf=fopen(getenv("CP10_MAP"),"w");check(mf!=NULL,"map file");
                coord3d e=tgunprop.pos,c=tbond.pos;HitThing hh;e.y-=CP_SIGHT_EYE_DY*s;c.y-=CP_SIGHT_CHEST_DY;memset(&hh,0,sizeof hh);s32 bb=cpBgBlocks(&e,&c,93);if(bb)bgTestBulletHitBackground(&e,&c,93,&hh);
                fprintf(mf,"%d %.0f %.0f %d %d %d %d %.1f %.1f %.1f\n",pose,x,z,a,b,ray,bb,hh.hitpos.x/room_data_float1/s,hh.hitpos.y/room_data_float1/s,hh.hitpos.z/room_data_float1/s);fflush(mf);}
            v9+=a;v10n+=b;viaRay+=ray;if(isNear){near++;nearV9+=a;nearV10+=b;if(!b&&missN<8){mx[missN]=x;mz[missN]=z;missN++;}}
            check(!(a&&!b),"v10 sees everything the stock gun saw");
            if(a&&tbarrelInWall(&dep9))wall9++;if(b&&tbarrelInWall(&dep10))wall10++;
        }
        printf("PASS v10 room 93 floor (%s, eye %.0f): %d spots, stock v9 sees %d (%.0f%%), v10 sees %d (%.0f%%, %d via 3D ray); within 120 of the gun v9 %d/%d, v10 %d/%d\n",
            pose?"crouched":"standing",eye,n,v9,100.0*v9/n,v10n,100.0*v10n/n,viaRay,nearV9,near,nearV10,near);
        for(s32 i=0;i<missN;i++)printf("  v10 unseen near the gun: (%.0f %.0f) %s\n",mx[i],mz[i],kCpSightWhy[(tbondXZ(mx[i],mz[i],93,eye),cpSightRay(&tgunprop,&tbond))]);
        printf("PASS v10 barrel check (pivot->tip vs room-93 triangles, +-16 lateral, +-11.5 deg sway): aimed spots with barrel in geometry v9 %d (max %.1f), v10 %d (max %.1f) world units\n",wall9,dep9,wall10,dep10);
        check(nearV10>=near*95/100,"former blind zone under the gun: >=95% seen");
        check(v10n>=v9+n/10,"room 93 floor: v10 sees clearly more than v9 (the rest is behind the machine block)");
        check(dep10<=dep9+0.5f || dep10<1.0f,"barrel never deeper in a wall than v9");
    }
    /* named former blind spots: N, E, SE right under the gun, NE corner, standing + crouched */
    {static const f32 spots[][2]={{-1214,440},{-1180,404},{-1185,375},{-1175,440},{-1240,430},{-1200,420}};
     for(u32 i=0;i<sizeof spots/sizeof spots[0];i++)for(s32 pose=0;pose<2;pose++){
        if(!tbondXZ(spots[i][0],spots[i][1],93,pose?60:160)){printf("  (no floor at %.0f %.0f)\n",spots[i][0],spots[i][1]);continue;}
        go->flags&=~PROPFLAG_INMOTION;g->unk90=g->rot_related;s32 a=tgunSees(&tbond,0,NULL);go->flags|=PROPFLAG_INMOTION;
        g_GlobalTimer+=CP_SIGHT_TICKS;v=tgunSees(&tbond,1,&ray);
        printf("PASS v10 spot (%.0f %.0f) %s: v9 %s, v10 %s%s\n",spots[i][0],spots[i][1],pose?"crouched":"standing",a?"sees":"blind",v?"sees":"BLIND",ray?" (3D ray)":"");
        check(v,"former blind spot seen");}}
    /* fire decision: stock fires on is_active, set from the same LOS; the hook result drives hasLineOfSight -> unkBC */
    /* behind the closed blast door / other rooms */
    {s32 seen85=0,n85=0,other=0,stock85=0;s_cpDoorRec->frac=0;
     for(f32 x=-1500;x<=-1200;x+=8)for(f32 z=-40;z<=138;z+=8)if(tbondXZ(x,z,85,160)){n85++;g_GlobalTimer+=CP_SIGHT_TICKS;seen85+=tgunSees(&tbond,1,&ray);stock85+=!ray && tgunSees(&tbond,1,NULL);if(ray)check(0,"door closed: no 3D sight into room 85");}
     check(n85>20,"room 85 floor samples");
     printf("PASS v10 door closed: 3D ray adds nothing in room 85 (%d samples; stock floor line alone, unchanged from v9: %d)\n",n85,stock85);
     static const s32 rr[]={80,87,88,90,91};
     for(u32 k=0;k<5;k++)for(StandTile *t=firststaninroom[rr[k]];t && t->room==rr[k] && cpTileSize(t);t=(void *)((u8 *)t+cpTileSize(t))){
        tbond.stan=t;/* tile centre */
        f32 cx=0,cz=0;s32 np=STAN_PTCOUNT(t->tail.half);for(s32 e=0;e<np;e++){cx+=t->points[e].x;cz+=t->points[e].z;}
        tbond.pos.x=cx/np/level_scale;tbond.pos.z=cz/np/level_scale;tbond.pos.y=stanGetPositionYValue(t,tbond.pos.x,tbond.pos.z)+160;
        g_GlobalTimer+=CP_SIGHT_TICKS;other+=tgunSees(&tbond,1,NULL);}
     check(other==0,"rooms 80/87/88/90/91: never seen");
     /* door open: only through the doorway */
     s_cpDoorRec->frac=1.0f;tbox(0,-1405,-1292,140,147,151,302);   /* raised */
     s32 open85=0,blocked=0;
     for(f32 x=-1500;x<=-1200;x+=8)for(f32 z=-40;z<=138;z+=8)if(tbondXZ(x,z,85,160)){
        g_GlobalTimer+=CP_SIGHT_TICKS;s32 r=tgunSees(&tbond,1,&ray);open85+=ray;
        coord3d e=tgunprop.pos,c=tbond.pos;e.y-=CP_SIGHT_EYE_DY*s;c.y-=CP_SIGHT_CHEST_DY;
        if(ray && !cpThroughDoorway(&e,&c,s))blocked++;(void)r;}
     check(blocked==0,"room 85: 3D sight only through the doorway");
     printf("PASS v10 room 85, door open: %d/%d spots seen by the 3D ray, all through the doorway; rooms 80/87/88/90/91 never\n",open85,n85);
     check(tbondXZ(-1348,86,85,160),"pad 236 floor");g_GlobalTimer+=CP_SIGHT_TICKS;v=tgunSees(&tbond,1,NULL);
     printf("PASS v10 pad 236 (room 85, in line with the doorway): door open -> %s\n",v?"seen":"not seen");
     /* door open in frac but its prism still down (half open): prop blocks */
     tbox(0,-1405,-1292,140,147,0,151);g_GlobalTimer+=CP_SIGHT_TICKS;tgunSees(&tbond,1,&ray);
     check(!ray,"door prism in the way blocks the 3D ray");
     s_cpDoorRec->frac=0;}
    /* an object between gun and Bond blocks; a low one under the line does not */
    {check(tbondXZ(-1185,375,93,160),"SE spot");g_GlobalTimer+=CP_SIGHT_TICKS;check(tgunSees(&tbond,1,NULL),"SE seen");
     tbox(1,-1205,-1190,385,395,0,300);g_GlobalTimer+=CP_SIGHT_TICKS;check(!tgunSees(&tbond,1,NULL),"tall crate on the line blocks");
     tbox(1,-1205,-1190,385,395,0,20);g_GlobalTimer+=CP_SIGHT_TICKS;check(tgunSees(&tbond,1,NULL),"low crate under the line does not");
     tpb[1].on=0;}
    /* rate limit: same spot within CP_SIGHT_TICKS reuses the result; moving forces a recompute */
    {s32 c0;tbondXZ(-1185,375,93,160);g_GlobalTimer+=CP_SIGHT_TICKS;portControlGunSight(go,&tgunprop,&tbond,1,0);c0=s_cpRt.sightRays;
     g_GlobalTimer++;portControlGunSight(go,&tgunprop,&tbond,1,0);g_GlobalTimer++;check(portControlGunSight(go,&tgunprop,&tbond,1,0)==1 && s_cpRt.sightRays==c0,"ray cached for a few ticks");
     tbond.pos.x+=4*s;portControlGunSight(go,&tgunprop,&tbond,1,0);check(s_cpRt.sightRays==c0+1,"Bond moved: ray recomputed");
     g_GlobalTimer+=CP_SIGHT_TICKS;portControlGunSight(go,&tgunprop,&tbond,1,0);check(s_cpRt.sightRays==c0+2,"after CP_SIGHT_TICKS: ray recomputed");
     puts("PASS v10 rate limit: one ray per 4 ticks unless Bond moves more than 6 units");}
    /* fail safe: room 93 bounds missing, room 85 unloaded, animation broken -> stock */
    {tbondXZ(-1185,375,93,160);RoomVtxBatchBounds *kb=g_BgRoomInfo[93].vtx_batch_bounds;g_BgRoomInfo[93].vtx_batch_bounds=NULL;g_GlobalTimer+=CP_SIGHT_TICKS;
     check(portControlGunSight(go,&tgunprop,&tbond,1,0)==0,"room 93 BG not ready: stock (not seen)");g_BgRoomInfo[93].vtx_batch_bounds=kb;
     s_cpDoorRec->frac=1.0f;tbox(0,-1405,-1292,140,147,151,302);tbondXZ(-1348,86,85,160);
     g_BgRoomInfo[85].model_bin_loaded=0;g_GlobalTimer+=CP_SIGHT_TICKS;check(portControlGunSight(go,&tgunprop,&tbond,1,0)==0,"room 85 unloaded: stock");
     g_BgRoomInfo[85].model_bin_loaded=1;s_cpDoorRec->frac=0;tbox(0,-1405,-1292,140,147,0,151);
     tbondXZ(-1185,375,93,160);s_cpRt.animBad=1;g_GlobalTimer+=CP_SIGHT_TICKS;check(portControlGunSight(go,&tgunprop,&tbond,1,0)==0,"animation fail-closed: stock");s_cpRt.animBad=0;
     tbond.pos.y=tgunprop.pos.y+50;g_GlobalTimer+=CP_SIGHT_TICKS;check(portControlGunSight(go,&tgunprop,&tbond,1,0)==0,"never up into the shaft");
     tbondXZ(-1185,375,93,160);g_GlobalTimer+=CP_SIGHT_TICKS;check(portControlGunSight(go,&tgunprop,&tbond,0,0)==0,"yaw limits still apply");
     tstage=LEVELID_TRAIN;check(portControlGunSight(go,&tgunprop,&tbond,1,0)==0,"other level: stock");tstage=LEVELID_CONTROL;}
    /* hatch shaft and cracks: rays from the eye to every point of the shaft box interior are not used (Bond never there);
       rays to points just outside room 93's walls (other side) are blocked by the walls */
    {s32 leak=0,tot=0;coord3d e=tgunprop.pos;e.y-=CP_SIGHT_EYE_DY*s;
     for(f32 x=-1480;x<=-1170;x+=10)for(f32 y=10;y<=250;y+=40){static const f32 zs[2]={130,470};
        for(s32 k=0;k<2;k++){coord3d c={.x=x*s,.y=y*s,.z=zs[k]*s};tot++;if(!(k==0 && x>-1405 && x<-1292 && y<151) && !cpBgBlocks(&e,&c,93))leak++;}}
     for(f32 z=150;z<=450;z+=10)for(f32 y=10;y<=250;y+=40){static const f32 xs[2]={-1500,-1150};
        for(s32 k=0;k<2;k++){coord3d c={.x=xs[k]*s,.y=y*s,.z=z*s};tot++;if(!cpBgBlocks(&e,&c,93))leak++;}}
     printf("PASS v10 walls: %d/%d rays from the gun to points behind room 93's walls blocked (doorway excluded)\n",tot-leak,tot);
     check(leak==0,"no ray through room 93's walls or cracks");}
    alarm_timer=0;g_ClockTimer=0;cpRuntimeReset();memset(tpb,0,sizeof tpb);
    puts("PASS v10 roof gun 3D sight: 360 deg once active, ray + prop blocking, door/doorway, rooms, cache, fail-safe");
}
/* ---- v11: roof gun shots. tStockShot = propobj.c autogun fire, line for line
 * (muzzle from the model when on screen, floor walk prop->muzzle, stan line
 * along the aim with cdtypes 2, end on the floor-edge line, back 26), using
 * the real stan.c. Damage rule (propobj.c): |Bond-muzzle| <= |end-muzzle|. */
static void tLineLine(coord3d *p1,coord3d *p2,coord3d *p3,coord3d *d,coord3d *r){   /* chraction.c chrlvLineLineIntersection */
    f32 den=(d->f[2]*(p2->f[0]-p1->f[0]))-(d->f[0]*(p2->f[2]-p1->f[2]));
    if(den!=0.0f){f32 v=(((p1->f[2]-p3->f[2])*(p2->f[0]-p1->f[0]))+((p3->f[0]-p1->f[0])*(p2->f[2]-p1->f[2])))/den;
        r->f[0]=p3->f[0]+d->f[0]*v;r->f[1]=p3->f[1]+d->f[1]*v;r->f[2]=p3->f[2]+d->f[2]*v;}
    else if(d->f[0]==0.0f && d->f[2]==0.0f)*r=*p3; else *r=*p1;
}
/* aim at Bond's chest from runtime_pos (as the autogun), muzzle from the model:
 * body pivot (authored y 280.8) + 50 along the barrel + 16.3 lateral (both signs) */
static void tAim(coord3d *dir,coord3d *muz,s32 lat,s32 onscreen){
    f32 s=padScale;AutogunRecord *g=s_cpGunRec;coord3d rp=g->runtime_pos;
    f32 dx=tbond.pos.x-rp.x,dy=tbond.pos.y-rp.y-20.0f,dz=tbond.pos.z-rp.z,h=sqrtf(dx*dx+dz*dz),l=sqrtf(dx*dx+dy*dy+dz*dz);
    dir->x=dx/l;dir->y=dy/l;dir->z=dz/l;
    *muz=tgunprop.pos;
    if(onscreen){f32 fx=h>0?dx/h:0,fz=h>0?dz/h:1;muz->y-=(287.0f-280.8f)*s;
        muz->x+=50*s*dir->x+lat*16.3f*s*fz;muz->y+=50*s*dir->y;muz->z+=50*s*dir->z-lat*16.3f*s*fx;}
}
extern bool getCollisionEdge_maybe(coord3d *,coord3d *);
extern void stanResetHits(void);
static s32 tStockShot(coord3d *dir,coord3d *m,coord3d *end,StandTile **hit,s32 onscreen){
    StandTile *t=tgunprop.stan;
    if(onscreen && !walkTilesBetweenPoints_NoCallback(&t,tgunprop.pos.x,tgunprop.pos.z,m->x,m->z)) *m=tgunprop.pos;
    end->x=m->x+dir->x*65536.0f;end->y=m->y+dir->y*65536.0f;end->z=m->z+dir->z*65536.0f;*hit=NULL;
    stanResetHits();
    if(stanTestLineUnobstructed(&t,m->x,m->z,end->x,end->z,2,100.0f,100.0f,0.0f,1.0f)==0){coord3d a,b;
        getCollisionEdge_maybe(&a,&b);tLineLine(&a,&b,m,dir,end);*hit=t;
        end->x-=26.0f*dir->x;end->y-=26.0f*dir->y;end->z-=26.0f*dir->z;}
    return 0;
}
static s32 tHits(coord3d *m,coord3d *end){f32 bx=tbond.pos.x-m->x,by=tbond.pos.y-m->y,bz=tbond.pos.z-m->z,ex=end->x-m->x,ey=end->y-m->y,ez=end->z-m->z;
    return bx*bx+by*by+bz*bz<=ex*ex+ey*ey+ez*ez;}
/* one shot at the current tbond: stock (v10) and v11 outcome over muzzle variants (on screen +-lateral, off screen) */
static void tShot(s32 *stockAll,s32 *v11All,s32 *stockAny){
    AutogunRecord *g=s_cpGunRec;ObjectRecord *go=(ObjectRecord *)g;
    *stockAll=1;*v11All=1;if(stockAny)*stockAny=0;
    for(s32 v=0;v<3;v++){coord3d dir,m,end,e2;StandTile *ht;s32 on=v<2,lat=v==0?1:-1;
        tAim(&dir,&m,lat,on);tStockShot(&dir,&m,&end,&ht,on);
        s32 a=tHits(&m,&end);if(!a)*stockAll=0;if(a&&stockAny)*stockAny=1;
        e2=end;portControlGunShot(go,&tgunprop,&m,&dir,&e2,&ht);
        if(!tHits(&m,&e2))*v11All=0;}
}
static void shotTests(void){
    AutogunRecord *g=s_cpGunRec;ObjectRecord *go=(ObjectRecord *)g;f32 s=padScale;s32 sa,va,ray;
    static ObjectRecord other;
    room_data_float1=1.0f/padScale;memset(tpb,0,sizeof tpb);go->flags&=~PROPFLAG_INMOTION;
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tloadRoom85();tgunInit();
    g->aimdist=2000.0f;g->rot_related=219.25f*3.14159265f/180;g->unk88=4*3.14159265f;g->unk8C=-4*3.14159265f;g->unk98=0;
    s_cpDoorRec->frac=0;tbox(0,-1405,-1292,140,147,0,151);
    g_ClockTimer=1;tbondAt(231);tticks(2);
    /* stowed: shot end untouched */
    {coord3d d={.x=0,.y=-1,.z=0},e={.x=1,.y=2,.z=3};StandTile *ht=(StandTile *)&other;tbondXZ(-1185,375,93,160);
     portControlGunShot(go,&tgunprop,&e,&d,&e,&ht);check(e.x==1 && e.y==2 && e.z==3 && ht==(StandTile *)&other,"stowed gun: shot untouched");}
    alarmActivate();tticks(CP_SEQ_END+5);check(s_cpRt.gunState==CP_GUN_ACTIVE,"v11 gun active");g->unk90=g->rot_related;
    /* other autoguns and upward aims: untouched */
    {coord3d d={.x=0.6f,.y=-0.8f,.z=0},e={.x=1,.y=2,.z=3};StandTile *ht=NULL;portControlGunShot(&other,&tgunprop,&e,&d,&e,&ht);
     check(e.x==1 && e.y==2 && e.z==3 && !ht,"other autogun: shot untouched");
     coord3d up={.x=0.6f,.y=0.8f,.z=0};portControlGunShot(go,&tgunprop,&e,&up,&e,&ht);check(e.x==1 && e.y==2 && e.z==3,"upward aim: stock (never into the shaft)");}
    puts("PASS v11 hook: stowed, other guns, upward aims keep the stock shot");
    /* room 93 floor, every spot the gun sees: does the shot reach Bond? */
    for(s32 pose=0;pose<2;pose++){f32 eye=pose?60:160;s32 seen=0,viaRay=0,stockOk=0,v11Ok=0,rayStock=0,rayV11=0,miss=0;
        for(f32 x=-1490;x<=-1160;x+=6)for(f32 z=146;z<=455;z+=6){
            if(!tbondXZ(x,z,93,eye))continue;
            g_GlobalTimer+=CP_SIGHT_TICKS;if(!tgunSees(&tbond,1,&ray))continue;
            seen++;viaRay+=ray;tShot(&sa,&va,NULL);stockOk+=sa;v11Ok+=va;if(ray){rayStock+=sa;rayV11+=va;}
            if(!va && miss<6){miss++;printf("  v11 seen but shot blocked: (%.0f %.0f) %s\n",x,z,pose?"crouched":"standing");}
        }
        printf("PASS v11 room 93 shots (%s): %d spots seen; stock shot reaches Bond at %d (%.0f%%), v11 at %d (%.0f%%); seen only via 3D ray: stock %d/%d, v11 %d/%d\n",
            pose?"crouched":"standing",seen,stockOk,100.0*stockOk/seen,v11Ok,100.0*v11Ok/seen,rayStock,viaRay,rayV11,viaRay);
        check(v11Ok>=seen*97/100,"v11: shots reach Bond wherever the gun sees him (>=97%)");
        check(rayV11>=viaRay*97/100,"v11: former blind spots now hit");
    }
    {static const f32 spots[][2]={{-1214,440},{-1180,404},{-1185,375},{-1175,440},{-1240,430},{-1200,420}};
     for(u32 i=0;i<sizeof spots/sizeof spots[0];i++)for(s32 pose=0;pose<2;pose++){s32 any;
        check(tbondXZ(spots[i][0],spots[i][1],93,pose?60:160),"spot floor");tShot(&sa,&va,&any);
        printf("PASS v11 spot (%.0f %.0f) %s: stock shot %s, v11 shot %s\n",spots[i][0],spots[i][1],pose?"crouched":"standing",sa?"hits":(any?"hits only for some muzzle positions":"BLOCKED (invisible wall)"),va?"hits":"BLOCKED");
        check(va,"v11 shot reaches the former blind spot");}}
    /* where does the stock shot end? (the cause): first spots seen only via the 3D ray */
    {s32 shown=0;for(f32 x=-1490;x<=-1160 && shown<3;x+=6)for(f32 z=146;z<=455 && shown<3;z+=6){
        if(!tbondXZ(x,z,93,160))continue;g_GlobalTimer+=CP_SIGHT_TICKS;if(!tgunSees(&tbond,1,&ray)||!ray)continue;
        coord3d dir,m,end;StandTile *ht;tAim(&dir,&m,1,1);tStockShot(&dir,&m,&end,&ht,1);if(tHits(&m,&end))continue;shown++;
        f32 bx=tbond.pos.x-m.x,by=tbond.pos.y-m.y,bz=tbond.pos.z-m.z,ex=end.x-m.x,ey=end.y-m.y,ez=end.z-m.z;
        printf("PASS v11 cause, Bond at (%.0f %.0f): stock shot ends %.0f units from the muzzle at (%.0f %.0f %.0f) authored (floor-edge line%s), Bond is %.0f away -> no damage\n",
            x,z,sqrtf(ex*ex+ey*ey+ez*ez),end.x/s,end.y/s,end.z/s,ht?"":", no tile",sqrtf(bx*bx+by*by+bz*bz));}
     check(shown>0,"cause reproduced");}
    /* behind walls / closed door / objects: blocked */
    {s32 n=0,hit=0;s_cpDoorRec->frac=0;tbox(0,-1405,-1292,140,147,0,151);
     for(f32 x=-1500;x<=-1200;x+=8)for(f32 z=-40;z<=138;z+=8)if(tbondXZ(x,z,85,160)){n++;s32 any;tShot(&sa,&va,&any);
        /* v11 end vs Bond on every muzzle variant */
        coord3d dir,m,e;StandTile *ht;tAim(&dir,&m,1,1);e=m;portControlGunShot(go,&tgunprop,&m,&dir,&e,&ht);hit+=tHits(&m,&e);}
     check(hit==0,"door closed: no v11 shot reaches room 85");
     printf("PASS v11 door closed: 0/%d shots into room 85 reach Bond\n",n);
     s_cpDoorRec->frac=1.0f;tbox(0,-1405,-1292,140,147,151,302);s32 seen=0,ok=0,bad=0;
     for(f32 x=-1500;x<=-1200;x+=8)for(f32 z=-40;z<=138;z+=8)if(tbondXZ(x,z,85,160)){
        coord3d dir,m,e;StandTile *ht;tAim(&dir,&m,1,1);e=m;portControlGunShot(go,&tgunprop,&m,&dir,&e,&ht);s32 h=tHits(&m,&e);
        g_GlobalTimer+=CP_SIGHT_TICKS;s32 v=tgunSees(&tbond,1,&ray);seen+=v;ok+=v&&h;
        coord3d ee=tgunprop.pos,c=tbond.pos;ee.y-=CP_SIGHT_EYE_DY*s;c.y-=CP_SIGHT_CHEST_DY;if(h && !cpThroughDoorway(&ee,&c,s))bad++;}
     check(bad==0,"door open: shots into room 85 only through the doorway");
     check(ok>=seen*95/100,"door open: seen spots in 85 are hit");
     printf("PASS v11 door open: room 85 spots seen %d, hit %d; no hit outside the doorway line\n",seen,ok);
     s_cpDoorRec->frac=0;tbox(0,-1405,-1292,140,147,0,151);
     /* other rooms */
     static const s32 rr[]={80,87,88,90,91};s32 oh=0,on=0;
     for(u32 k=0;k<5;k++)for(StandTile *t=firststaninroom[rr[k]];t && t->room==rr[k] && cpTileSize(t);t=(void *)((u8 *)t+cpTileSize(t))){
        f32 cx=0,cz=0;s32 np=STAN_PTCOUNT(t->tail.half);for(s32 e=0;e<np;e++){cx+=t->points[e].x;cz+=t->points[e].z;}
        tbond.stan=t;tbond.pos.x=cx/np/level_scale;tbond.pos.z=cz/np/level_scale;tbond.pos.y=stanGetPositionYValue(t,tbond.pos.x,tbond.pos.z)+160;
        coord3d dir,m,e;StandTile *ht;tAim(&dir,&m,1,1);if(dir.y>=0)continue;on++;e=m;portControlGunShot(go,&tgunprop,&m,&dir,&e,&ht);oh+=tHits(&m,&e);}
     check(oh==0,"no shot through room 93 walls into rooms 80/87/88/90/91");
     printf("PASS v11 walls: 0/%d shots at Bond in rooms 80/87/88/90/91 get through\n",on);
     tbondXZ(-1185,375,93,160);tShot(&sa,&va,NULL);check(va,"SE spot hit");
     tbox(1,-1205,-1190,385,395,0,300);tShot(&sa,&va,NULL);check(!va,"tall crate on the line stops the shot");
     tbox(1,-1205,-1190,385,395,0,20);tShot(&sa,&va,NULL);check(va,"low crate under the line does not");tpb[1].on=0;
     puts("PASS v11 blocking: closed door, walls, objects stop shots; low objects don't");}
    /* fail-safe: rooms not ready -> stock end */
    {coord3d dir,m,end,e2;StandTile *ht,*h2;tbondXZ(-1185,375,93,160);tAim(&dir,&m,1,1);tStockShot(&dir,&m,&end,&ht,1);
     e2=end;h2=ht;g_BgRoomInfo[85].model_bin_loaded=0;portControlGunShot(go,&tgunprop,&m,&dir,&e2,&h2);g_BgRoomInfo[85].model_bin_loaded=1;
     check(!memcmp(&e2,&end,sizeof end) && h2==ht,"room 85 not loaded: stock shot");
     RoomVtxBatchBounds *kb=g_BgRoomInfo[93].vtx_batch_bounds;g_BgRoomInfo[93].vtx_batch_bounds=NULL;e2=end;portControlGunShot(go,&tgunprop,&m,&dir,&e2,&h2);g_BgRoomInfo[93].vtx_batch_bounds=kb;
     check(!memcmp(&e2,&end,sizeof end),"room 93 not ready: stock shot");
     s_cpRt.animBad=1;e2=end;portControlGunShot(go,&tgunprop,&m,&dir,&e2,&h2);s_cpRt.animBad=0;check(!memcmp(&e2,&end,sizeof end),"fail-closed: stock shot");
     tstage=LEVELID_TRAIN;e2=end;portControlGunShot(go,&tgunprop,&m,&dir,&e2,&h2);tstage=LEVELID_CONTROL;check(!memcmp(&e2,&end,sizeof end),"other level: stock shot");}
    alarm_timer=0;g_ClockTimer=0;cpRuntimeReset();memset(tpb,0,sizeof tpb);
    puts("PASS v11 roof gun shots: 3D bullet line from the pivot, same blocking as the sight, stock elsewhere");
}
/* ---- control_v12: hatch/lift sounds ------------------------------------
 * Native copy of the ROM's sfx bank (sfx.ctl, big-endian SGI 'B1'), laid out
 * like alBnkfNew leaves it, so the bank check runs on the real ROM entries. */
static ALBank *trombank;
static u32 tbe32(const u8 *p){return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
static ALBank *tloadSfxBank(const char *path){
    u32 n;u8 *c=readFile(path,&n);u32 bank,inst;s32 cnt;ALInstrument *in;ALBank *b;
    check(n==0x5BC0 && c[0]==0x42 && c[1]==0x31,"sfx.ctl from the ROM (B1, 0x5BC0 bytes)");
    bank=tbe32(c+4);inst=tbe32(c+bank+12);cnt=(s16)((c[inst+14]<<8)|c[inst+15]);
    in=calloc(1,sizeof(ALInstrument)+cnt*sizeof(ALSound *));in->soundCount=cnt;
    for(s32 i=0;i<cnt;i++){u32 so=tbe32(c+inst+16+4*i),env=tbe32(c+so),km=tbe32(c+so+4),wt=tbe32(c+so+8);
        ALSound *sd=calloc(1,sizeof *sd);ALEnvelope *e=calloc(1,sizeof *e);ALKeyMap *k=calloc(1,sizeof *k);ALWaveTable *w=calloc(1,sizeof *w);
        e->attackTime=tbe32(c+env);e->decayTime=tbe32(c+env+4);e->releaseTime=tbe32(c+env+8);e->attackVolume=c[env+12];e->decayVolume=c[env+13];
        memcpy(k,c+km,6);w->len=tbe32(c+wt+4);w->type=c[wt+8];sd->envelope=e;sd->keyMap=k;sd->wavetable=w;sd->sampleVolume=c[so+13];in->soundArray[i]=sd;}
    b=calloc(1,sizeof(ALBank)+4*sizeof(void *));b->instCount=1;b->sampleRate=(s32)tbe32(c+bank+4);b->instArray[0]=in;
    return b;
}
static ALSound *tsfx(s32 id){return ((struct ALBankAlt_s *)trombank)->instArray[0]->soundArray[id];}
static s32 tv12Plays(void){return tspPlays[CP_SND_CLACK_SFX]+tspPlays[CP_SND_HISS_SFX]+tspPlays[CP_SND_MOTOR_SFX];}
static void tsndClear(void){tspKillAll();memset(tspPlays,0,sizeof tspPlays);memset(tspStops,0,sizeof tspStops);tspBad=0;tspFull=0;}
static void tsndStage(DIFFICULTY d){   /* a fresh Control stage: engine kill-all at unload, then setup */
    tspKillAll();alarm_timer=0;cpRuntimeReset();tdiff=d;tloadRoom93();tloadRoom85();tgunInit();tbondAt(231);
    memset(&tplayer,0,sizeof tplayer);tplayer.prop=&tbond;g_CurrentPlayer=&tplayer;tlocked=0;g_ClockTimer=1;g_musicSfxBufferPtr=trombank;
    memset(tspPlays,0,sizeof tspPlays);memset(tspStops,0,sizeof tspStops);tspBad=0;tspFull=0;
}
/* the v9 sequence, one 60 Hz tick at a time, against the plan */
static void tsndRun(s32 *firstClack,s32 *hissOn,s32 *hissOff,s32 *motorOn,s32 *motorOff,s32 *carrErr,s32 *maxLive,f32 *pmin,f32 *pmax,s32 *volErr){
    s32 prevH=0,prevM=0;f32 s=padScale;
    *firstClack=*hissOn=*hissOff=*motorOn=*motorOff=-1;*carrErr=0;*maxLive=0;*pmin=9;*pmax=0;*volErr=0;
    alarmActivate();
    for(s32 i=0;i<CP_SEQ_END+60;i++){
        s32 h,m,c,t;tticks(1);t=s_cpRt.seqTick;
        h=tspFind(CP_SND_HISS_SFX);m=tspFind(CP_SND_MOTOR_SFX);c=tspFind(CP_SND_CLACK_SFX);
        if(c>=0 && *firstClack<0)*firstClack=t;
        if((h>=0)!=prevH){if(h>=0)*hissOn=t;else *hissOff=t;prevH=h>=0;}
        if((m>=0)!=prevM){if(m>=0)*motorOn=t;else *motorOff=t;prevM=m>=0;}
        if(tspLive(-1)>*maxLive)*maxLive=tspLive(-1);
        if(m>=0 && s_cpSnd.postTick%CP_SND_POST_TICKS==1){CpPose P;cpSeqPose(t,&P);
            f32 cy=(kCpPadPos[2][1]+CP_GUN_DROP+P.carr)*s;
            if(cpAbs(tsp[m].pan.y-cy)>0.01f || cpAbs(tsp[m].pan.y-tgunprop.pos.y)>0.01f || cpAbs(tsp[m].pan.x-kCpPadPos[2][0]*s)>0.01f || cpAbs(tsp[m].pan.z-kCpPadPos[2][2]*s)>0.01f)(*carrErr)++;
            if(tsp[m].pitch<*pmin)*pmin=tsp[m].pitch;if(tsp[m].pitch>*pmax)*pmax=tsp[m].pitch;}
        if(h>=0 && s_cpSnd.postTick%CP_SND_POST_TICKS==1){CpSndPlan pl;cpSndPlan(t,&pl);coord3d q={.x=pl.pos[1][0]*s,.y=pl.pos[1][1]*s,.z=pl.pos[1][2]*s};
            if(tsp[h].vol!=(s32)(sub_GAME_7F053894(&q,400,1100)*pl.gain[1]))(*volErr)++;}
    }
}
static void soundTests(void){
    s32 fc,hOn,hOff,mOn,mOff,cerr,maxl,verr;f32 pmin,pmax;CpSndPlan pl;
    /* the ROM bank: ids resolve (game id N = SGI sound N-1) to the decoded samples */
    check(tsfx(CP_SND_CLACK_SFX)->envelope->decayTime!=-1 && tsfx(CP_SND_CLACK_SFX)->wavetable->len==1432,"DOOR_LOCK_SFX: one-shot, 1432 ADPCM bytes (0.23 s)");
    check(tsfx(CP_SND_HISS_SFX)->envelope->decayTime==-1 && tsfx(CP_SND_HISS_SFX)->wavetable->len==2808,"GAS_LEAK_SFX: looping (held), 2808 bytes");
    check(tsfx(CP_SND_MOTOR_SFX)->envelope->decayTime==-1 && tsfx(CP_SND_MOTOR_SFX)->wavetable->len==6868,"CAMERA_ZOOM_LOOP_SFX: looping (held), 6868 bytes");
    check(tsfx(ENGINE_ROOM_SFX)->envelope->decayTime==-1,"index convention: the v8 hum ENGINE_ROOM_SFX is a held loop too");
    {const char *w="";g_musicSfxBufferPtr=trombank;if(!cpSndBankOk(&w))printf("bank check: %s\n",w);check(cpSndBankOk(&w),"stock ROM bank accepted");g_musicSfxBufferPtr=NULL;}
    puts("PASS v12 ROM sfx bank: DOOR_LOCK 222 one-shot, GAS_LEAK 193 + CAMERA_ZOOM_LOOP 255 held loops");
    /* plan: gains/pitch per tick */
    {s32 bad=0;for(s32 t=0;t<CP_SEQ_END+5;t++){cpSndPlan(t,&pl);
        if((pl.gain[1]>0)!=(t>=kCpSeq[1][0] && t<kCpSeq[3][1]))bad++;
        if((pl.gain[2]>0)!=(t>=kCpSeq[3][0] && t<kCpSeq[3][1]))bad++;
        if(pl.gain[1]>CP_SND_HISS_GAIN+1e-4f||pl.gain[2]>CP_SND_MOTOR_GAIN+1e-4f||pl.pitch<CP_SND_MOTOR_PITCH0-1e-4f||pl.pitch>CP_SND_MOTOR_PITCH1+1e-4f)bad++;}
     check(bad==0,"plan: hiss from the first leaf to the ram out, motor while the lift travels, gains/pitch in range");
     cpSndPlan(63,&pl);f32 g63=pl.gain[1];cpSndPlan(114,&pl);f32 g114=pl.gain[1];cpSndPlan(174,&pl);f32 g174=pl.gain[1],p174=pl.pitch;cpSndPlan(120,&pl);
     check(g63>CP_SND_HISS_GAIN*0.95f && g114<CP_SND_HISS_GAIN*0.5f && g174>CP_SND_HISS_GAIN*0.95f && p174>CP_SND_MOTOR_PITCH1-0.01f && pl.pitch<CP_SND_MOTOR_PITCH0+0.1f,"hiss loudest mid-stroke, motor pitch rises with carriage speed");
     cpSndPlan(233,&pl);check(pl.gain[1]<CP_SND_HISS_GAIN*0.1f && pl.gain[2]<CP_SND_MOTOR_GAIN*0.15f,"both loops fade out before they stop");}
    puts("PASS v12 sound plan (state machine -> gain/pitch per tick)");
    /* -- Agent, Bond in 93: clack once, hiss, motor at the carriage, all off at the end */
    tdistReal=1;
    tsndStage(DIFFICULTY_AGENT);tticks(120);check(tv12Plays()==0,"no alarm: no hatch/lift sound");
    tsndRun(&fc,&hOn,&hOff,&mOn,&mOff,&cerr,&maxl,&pmin,&pmax,&verr);
    printf("v12 run: clack %d, hiss %d..%d, motor %d..%d, pitch %.2f..%.2f, max live %d\n",fc,hOn,hOff,mOn,mOff,pmin,pmax,maxl);
    check(fc==CP_SND_CLACK_T && tspPlays[CP_SND_CLACK_SFX]==1,"bolt clack once, as the bolts reach their stops");
    check(hOn==kCpSeq[1][0] && hOff==CP_SEQ_END && tspPlays[CP_SND_HISS_SFX]==1 && tspStops[CP_SND_HISS_SFX]==1,"hiss from the first leaf to the ram fully out, one start, one stop");
    check(mOn==kCpSeq[3][0] && mOff==CP_SEQ_END && tspPlays[CP_SND_MOTOR_SFX]==1 && tspStops[CP_SND_MOTOR_SFX]==1,"motor while the carriage travels, one start, one stop");
    check(cerr==0,"motor emitter follows the carriage (= the gun on it) every tick");
    check(pmin>=CP_SND_MOTOR_PITCH0-1e-4f && pmax>CP_SND_MOTOR_PITCH1-0.02f && pmax<=CP_SND_MOTOR_PITCH1+1e-4f,"motor pitch follows the carriage speed");
    check(verr==0,"hiss volume = distance volume x planned gain");
    check(maxl<=3 && tspLive(-1)==0 && tspBad==0 && tspFull==0,"at most 3 sounds, none left over, no post to a dead state");
    check(s_cpRt.gunState==CP_GUN_ACTIVE,"sequence itself unchanged (gun active)");
    tticks(300);check(tv12Plays()==3 && tspLive(-1)==0,"after the lift is down: silent, nothing restarted");
    alarmActivate();tticks(60);check(tv12Plays()==3,"a later alarm: the hatch is open, no new sounds");
    puts("PASS v12 Agent: clack once at the bolt stops, hiss 0.5..3.9 s, motor 1.9..3.9 s at the carriage, clean stop, no leaks");
    /* -- 007 (panel alarm path) and 00 Agent: same sounds */
    tsndStage(DIFFICULTY_007);tsndRun(&fc,&hOn,&hOff,&mOn,&mOff,&cerr,&maxl,&pmin,&pmax,&verr);
    check(fc==CP_SND_CLACK_T && hOn==kCpSeq[1][0] && mOn==kCpSeq[3][0] && hOff==CP_SEQ_END && mOff==CP_SEQ_END && tspLive(-1)==0 && tspBad==0,"007: same sounds");
    tsndStage(DIFFICULTY_00);tsndRun(&fc,&hOn,&hOff,&mOn,&mOff,&cerr,&maxl,&pmin,&pmax,&verr);
    check(fc==CP_SND_CLACK_T && hOn==kCpSeq[1][0] && mOn==kCpSeq[3][0] && tspLive(-1)==0 && tspBad==0,"00 Agent: same sounds");
    puts("PASS v12 all difficulties");
    /* -- watch pause mid-hiss: loops stop at once, nothing plays while paused, resume restarts */
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+60);check(tspFind(CP_SND_HISS_SFX)>=0,"hiss at 1 s");
    tplayer.watch_animation_state=WATCH_ANIMATION_0x4;tticks(1);check(tspLive(-1)==0,"watch opening: every sound stopped at once");
    g_ClockTimer=0;{s32 p=tv12Plays(),t=s_cpRt.seqTick;tticks(90);check(tv12Plays()==p && tspLive(-1)==0 && s_cpRt.seqTick==t,"paused: frozen, silent");}
    tplayer.watch_animation_state=WATCH_ANIMATION_0x0;g_ClockTimer=1;tticks(1);check(tspFind(CP_SND_HISS_SFX)>=0 && tspPlays[CP_SND_HISS_SFX]==2,"resume: hiss back on the first tick");
    tticks(CP_SEQ_END);check(tspLive(-1)==0 && tspBad==0 && tspPlays[CP_SND_MOTOR_SFX]==1,"sequence finishes cleanly after a pause");
    /* pause before the bolts stop: the clack comes after the resume, once */
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+20);tplayer.watch_animation_state=WATCH_ANIMATION_0x4;g_ClockTimer=0;tticks(40);
    check(tspPlays[CP_SND_CLACK_SFX]==0,"no clack while paused");tplayer.watch_animation_state=WATCH_ANIMATION_0x0;g_ClockTimer=1;tticks(20);
    check(tspPlays[CP_SND_CLACK_SFX]==1,"clack once after the resume, at the stops");
    puts("PASS v12 pause: loops stop and resume, sequence frozen, no clack while paused");
    /* -- GE_TICKHZ sub-ticks (clock 0, not paused): loops untouched, no extra starts */
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+130);
    {s32 p=tv12Plays();for(s32 i=0;i<40;i++){g_ClockTimer=(i&1);tticks(1);}g_ClockTimer=1;
     check(tv12Plays()==p && tspFind(CP_SND_HISS_SFX)>=0 && tspFind(CP_SND_MOTOR_SFX)>=0,"sub-ticks: loops keep playing, no restarts");}
    puts("PASS v12 raised tick rate: sub-ticks leave the loops alone");
    /* -- Bond elsewhere: silent; enters mid-sequence: loops start, no late clack */
    tsndStage(DIFFICULTY_AGENT);tbond.stan=NULL;for(s32 i=0;i<231;i++)if(g_CurrentSetup.pads[i].stan && g_CurrentSetup.pads[i].stan->room==80){tbondAt(i);break;}
    check(tbond.stan && tbond.stan->room==80,"Bond in room 80");
    alarmActivate();tticks(1+50);check(tv12Plays()==0,"Bond outside 93/85: silent");
    tbondAt(231);tticks(1);check(tspPlays[CP_SND_CLACK_SFX]==0 && tspFind(CP_SND_HISS_SFX)>=0,"Bond back in 93: hiss on, no late clack");
    tbondAt(236);tticks(1);check(tspFind(CP_SND_HISS_SFX)>=0,"room 85 (next door): still heard");
    {CpSndPlan q;coord3d e;cpSndPlan(s_cpRt.seqTick,&q);e.x=q.pos[1][0]*padScale;e.y=q.pos[1][1]*padScale;e.z=q.pos[1][2]*padScale;
     tticks(2);check(tsp[tspFind(CP_SND_HISS_SFX)].vol<(s32)(0x7fff*CP_SND_HISS_GAIN) && tsp[tspFind(CP_SND_HISS_SFX)].vol>0,"quieter from room 85 (distance volume)");(void)e;}
    tbondAt(231);
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+150);check(tspLive(-1)==2,"hiss + motor at 2.5 s");
    tplayer.bonddead=1;tticks(1);check(tspLive(-1)==0,"Bond dies: silent");tticks(200);check(tspLive(-1)==0,"dead: nothing restarts");
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+150);tlocked=1;tticks(1);check(tspLive(-1)==0,"controls locked (cutscene): silent");tlocked=0;
    puts("PASS v12 Bond outside 93/85, back in 93, in 85 (quieter), dead, cutscene");
    /* -- level exit / stage unload / voice steal / room reload */
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+150);
    tstage=LEVELID_TRAIN;tticks(1);check(tspLive(-1)==0 && tspBad==0,"other level: our sounds stopped");tstage=LEVELID_CONTROL;
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+150);tspKillAll();
    check(!s_cpSnd.st[CP_SND_HISS] && !s_cpSnd.st[CP_SND_MOTOR],"engine kill-all clears our handles (back-pointer)");
    cpRuntimeReset();check(tspBad==0,"stage reset after the kill: no deactivate on a dead state");
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+80);
    {s32 h=tspFind(CP_SND_HISS_SFX);check(h>=0,"hiss");tspDispose(h);
     tticks(1);check(tspPlays[CP_SND_HISS_SFX]==2,"voice stolen: hiss restarted");
     tspDispose(tspFind(CP_SND_HISS_SFX));tticks(CP_SND_RETRY_TICKS-2);check(tspPlays[CP_SND_HISS_SFX]==2,"a second steal at once: no restart spam");
     tticks(2);check(tspPlays[CP_SND_HISS_SFX]==3,"restart after the retry gap");}
    {s32 p=tv12Plays();u8 *old=tvb;tloadRoom93();check(tvb!=old,"room 93 reloaded");tticks(1);check(tv12Plays()==p && tspFind(CP_SND_HISS_SFX)>=0,"room reload: sounds keep going, no restart");}
    tticks(CP_SEQ_END);check(tspLive(-1)==0 && tspBad==0,"clean end");
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+150);cpRuntimeReset();check(tspLive(-1)==0 && tspBad==0,"stage reset mid-sequence stops our sounds");
    puts("PASS v12 level exit, unload kill, voice steal (rate-limited restart), room reload, reset");
    /* -- fail closed */
    puts("EXPECTED-ERRORS-BEGIN");fflush(stdout);
    tsndStage(DIFFICULTY_AGENT);((s16 *)(tvb+kCpAnimVtx[200].idx*16))[0]+=1;tticks(5);alarmActivate();tticks(300);
    check(s_cpRt.animBad && tv12Plays()==0,"hatch animation failed closed: no sound");
    tsndStage(DIFFICULTY_AGENT);alarmActivate();tticks(1+100);check(tspLive(-1)==1,"hiss");((s16 *)(tvb+kCpAnimVtx[200].idx*16))[0]+=1;tticks(2);
    check(s_cpRt.animBad && tspLive(-1)==0,"fail closed mid-sequence: sounds stop");
    tsndStage(DIFFICULTY_AGENT);g_musicSfxBufferPtr=NULL;alarmActivate();tticks(300);check(tv12Plays()==0 && s_cpSnd.bank<0,"no sfx bank: silent");
    tsndStage(DIFFICULTY_AGENT);{ALEnvelope *e=tsfx(CP_SND_HISS_SFX)->envelope;s32 keep=e->decayTime;e->decayTime=1000;
     alarmActivate();tticks(300);check(tv12Plays()==0 && s_cpSnd.bank<0,"bank layout not stock (hiss not a held loop): silent");e->decayTime=keep;}
    tsndStage(DIFFICULTY_AGENT);{s16 keep=((ALInstrument *)trombank->instArray[0])->soundCount;((ALInstrument *)trombank->instArray[0])->soundCount=200;
     alarmActivate();tticks(300);check(tv12Plays()==0,"bank too small: silent");((ALInstrument *)trombank->instArray[0])->soundCount=keep;}
    puts("EXPECTED-ERRORS-END");
    check(tspBad==0 && tspLive(-1)==0,"no leaks after the fail-closed cases");
    puts("PASS v12 fail closed: hatch animation off (before/mid), no bank, foreign bank layout");
    tdistReal=0;tsndStage(DIFFICULTY_AGENT);tspKillAll();g_ClockTimer=0;alarm_timer=0;tdiff=DIFFICULTY_AGENT;
}
static void runtimeTests(void){
    AutogunRecord *g=s_cpGunRec;f32 s=padScale,drop=CP_GUN_DROP*s,home;
    ObjectRecord *go=(ObjectRecord *)g;u32 flags0,flags20;
    coord3d panel={.x=-1326*s,.y=92*s,.z=269*s},wall={.x=-1326*s,.y=92*s,.z=269*s};
    CpPose P;
    check(g && s_cpDoorRec && g->pad==233 && s_cpDoorRec->pad==197,"runtime keeps our door/gun records");
    for(s32 i=0;i<CP_NANIMVTX;i++)check(kCpAnimVtx[i].idx==CP_ANIM_V0+i && kCpAnimVtx[i].grp>0 && kCpAnimVtx[i].grp<CP_NGRP,"moving tail contiguous, grouped");
    {s32 nb=0;for(s32 c=0;c<tnbounds;c++){u32 f=(tgdl[tbounds[c].gdlindex].words.w1&0xffffff)/16;if(f>=CP_ANIM_V0)nb++;}(void)nb;}
    /* -- Agent: stowed, hatch closed, fans turn, hum */
    memset(timpacts,0,sizeof timpacts);for(s32 i=0;i<BULLET_IMPACT_BUFFER_LEN;i++)timpacts[i].room=-1;
    cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tgunInit();home=tgunprop.pos.y;flags0=go->flags;flags20=go->flags2;
    {s32 nb=0;for(s32 c=0;c<tnbounds;c++)if((tgdl[tbounds[c].gdlindex].words.w1&0xffffff)/16>=CP_ANIM_V0)nb++;check(nb==CP_ANIM_NBATCH,"CP_ANIM_NBATCH matches the DL");}
    tbondAt(231);g_ClockTimer=1;alarm_timer=0;tsndPlays=tsndStops=0;tcacheFreed=0;
    tticks(1);
    check(cpAbs(tgunprop.pos.y-(home+drop))<0.01f && cpAbs(g->runtime_pos.y-(home+drop))<0.01f && tcoll>0,"roof gun starts stowed CP_GUN_DROP up on its lift (prop+runtime pos, collision updated)");
    check(tgunProtected(g) && !(flags0&PROPFLAG_INVINCIBLE) && !(flags20&PROPFLAG2_SHOOTTHROUGH),"stowed gun: invincible + shoot-through, cannot see Bond, inactive");
    tticks(59);
    check(g->unkB8==-1 && cpAbs(g->unk90-CP_GUN_RETRACT_YAW)<1e-4f && g->unk9C==0 && tgunProtected(g),"stowed gun parked SW, pitch 0, still protected");
    for(s32 grp=CP_G_LEAF_W;grp<=CP_G_BEACON_LENS;grp++)check(tgrpMoved(grp)==0,"no alarm: hatch closed, bolts in, lift up, lamp steady (rest geometry)");
    check(cpAbs(s_cpRt.fanAng-CP_FAN_DPS)<0.01f && tgrpMoved(CP_G_FAN0)>=tgrpCount(CP_G_FAN0)*3/4 && tgrpMoved(CP_G_FAN1)>=tgrpCount(CP_G_FAN1)*3/4 && tcacheFreed>=30,"fans: 100 deg/s, 3D rotor vertices moved, room cache invalidated");
    cpSeqPose(0,&P);check(tposeErr(&P,s_cpRt.appliedFan)==0,"every moving vertex at its posed place (independent check)");
    for(s32 i=0;i<CP_NANIMVTX;i++)if(kCpAnimVtx[i].grp<=CP_G_FAN1){const s16 *o=tob(i);f32 px=kCpAnimPivot[kCpAnimVtx[i].grp][0],py=kCpAnimPivot[kCpAnimVtx[i].grp][1];
        f32 r0=sqrtf((kCpAnimVtx[i].fx-px)*(kCpAnimVtx[i].fx-px)+(kCpAnimVtx[i].fy-py)*(kCpAnimVtx[i].fy-py)),r1=sqrtf((o[0]-px)*(o[0]-px)+(o[1]-py)*(o[1]-py));
        check(cpAbs(r0-r1)<0.75f,"rotor vertices stay on their circle about the hub axis");}
    check(tstaticTouched()==0,"runtime touches only the moving tail");
    check(tboundsFresh(),"BG hit bounds refreshed = a fresh bg.c build of the posed vertices");
    check(tsndPlays==1 && tsndId==ENGINE_ROOM_SFX && tsndPlaying && tsndVol==(s32)(0x7fff*CP_HUM_GAIN) && tpans>0,"hum: engine-room loop at 40% while Bond is in 93");
    tsndPlaying=0;tticks(1);check(tsndPlays==2,"hum restarts when the sample ends");
    {s32 w=s_cpRt.animWrites;g_BgRoomInfo[93].room_rendered=0;g_BgRoomInfo[93].room_neighbor_to_rendered=0;tticks(20);
     check(s_cpRt.animWrites==w,"fans not rewritten while room 93 is not drawn");g_BgRoomInfo[93].room_rendered=1;tticks(1);check(s_cpRt.animWrites==w+1,"rewritten once drawn again");}
    puts("PASS v9 stowed gun (protected, inactive), hatch closed, 3D fans 100 deg/s (only tail vertices, bounds refreshed) + hum");
    /* bullet marks: fan disc marks dropped while the rotors turn; hatch marks on the alarm */
    timpact(0,93,kCpFanDisc[0][0]+5,kCpFanDisc[0][1],277,NULL);
    timpact(1,93,kCpFanDisc[1][0]-6,kCpFanDisc[1][1]+3,279,NULL);
    timpact(2,93,-1223,300,400,NULL);      /* hatch underside */
    timpact(3,93,-1326,60,200,NULL);       /* elsewhere in 93 */
    timpact(4,85,kCpFanDisc[0][0],kCpFanDisc[0][1],277,NULL);
    timpact(5,93,kCpFanDisc[0][0],kCpFanDisc[0][1],277,&tgunprop);
    tticks(1);check(timpacts[0].room==-1 && timpacts[1].room==-1 && timpacts[2].room==93 && timpacts[3].room==93 && timpacts[4].room==85 && timpacts[5].room==93,
        "turning rotors drop their BG bullet marks only");
    portControlBgHit(&panel,0x173,93);tticks(5);
    check(s_cpRt.ventOn && !alarmIsActive() && tsndPlaying,"Agent: panel shot does not stop ventilation or raise the alarm");
    {portControlBgHit(&wall,0x173,85);check(s_cpRt.ventOn,"other room ignored");}
    check(tspawns==0,"Agent: no third guard");
    tbondAt(236);tticks(1);check(!tsndPlaying && tsndStops==1,"hum stops when Bond leaves room 93");
    tbondAt(231);
    /* -- stock alarm on Agent: bolts -> hatch -> lift -> active (all difficulties) */
    alarmActivate();tticks(1);
    check(s_cpRt.seqState==CP_SEQ_RUNNING && s_cpRt.seqTick==0 && timpacts[2].room==-1 && timpacts[3].room==93,"alarm starts the hatch sequence, hatch bullet marks dropped");
    {s32 t,maxBoltLeafOverlap=0,gunEarly=0,sync=0,hit=0,leafBeforeBolt=0,lowerBeforeOpen=0;
     for(t=1;t<=CP_SEQ_END;t++){
        timpact(6,93,-1223,300,400,NULL);
        tticks(1);
        cpSeqPose(t,&P);
        if(s_cpRt.seqTick!=t){check(0,"sequence tick follows the clock");}
        if(tposeErr(&P,s_cpRt.appliedFan))check(0,"posed hatch/lift vertices every tick");
        if(!tboundsFresh())check(0,"bounds refreshed every tick");
        if(timpacts[6].room!=-1)hit++;
        if(P.phiE>0 && P.bolt<CP_BOLT_TRAVEL-0.001f)leafBeforeBolt++;
        if(P.carr<0 && (P.phiW<CP_HATCH_DEG-0.001f||P.phiE<CP_HATCH_DEG-0.001f))lowerBeforeOpen++;
        if(cpAbs(tgunprop.pos.y-(home+(CP_GUN_DROP+P.carr)*s))>0.01f)sync++;
        if(t<CP_SEQ_END && !tgunProtected(g))gunEarly++;
        (void)maxBoltLeafOverlap;
     }
     check(leafBeforeBolt==0 && lowerBeforeOpen==0,"order: bolts fully out before a leaf moves, both leaves fully open before the lift moves");
     check(sync==0,"gun rides the carriage (same rounding) the whole way");
     check(gunEarly==0,"gun stays invincible, shoot-through and inactive until the lift is down");
     check(hit==0,"bullet marks in the shaft dropped while the hatch moves");}
    check(s_cpRt.gunState==CP_GUN_ACTIVE && s_cpRt.seqState==CP_SEQ_DONE,"after 3.9 s: lift down, gun active");
    check(cpAbs(tgunprop.pos.y-home)<0.001f && cpAbs(g->runtime_pos.y-home)<0.001f && g->aimdist==900.0f && g->rot_related==3.14159f && g->unk98==0.2f,
          "gun at its v7 position, aim distance/yaw/pitch restored");
    check(go->flags==(flags0|PROPFLAG_INMOTION) && go->flags2==flags20,"gun protection bits removed again (stock flags + v10 all-round latch)");
    for(s32 i=0;i<CP_NANIMVTX;i++)if(kCpAnimVtx[i].grp==CP_G_CARRIAGE)check(tob(i)[1]==kCpAnimVtx[i].y-CP_GUN_DROP,"carriage fully down by CP_GUN_DROP");
    {f32 y=tgunprop.pos.y;g->aimdist=123;tticks(30);check(tgunprop.pos.y==y && g->aimdist==123,"active gun left to the stock autogun code");}
    check(tspawns==0,"Agent alarm: no third guard");
    check(tstaticTouched()==0,"still only the moving tail touched");
    puts("PASS v9 hatch sequence: bolts 0.5 s, leaves 0.5..1.9 s, lift 1.9..3.9 s, gun protected until down, synced, restored (Agent)");
    /* room reload mid-sequence and after: pose re-applied */
    alarm_timer=0;cpRuntimeReset();tloadRoom93();tgunInit();alarmActivate();tticks(150);
    {u8 *old=tvb;tloadRoom93();check(tvb!=old,"new buffer");tticks(1);cpSeqPose(s_cpRt.seqTick,&P);
     check(tposeErr(&P,s_cpRt.appliedFan)==0 && tboundsFresh(),"room reload mid-sequence: pose and bounds re-applied");}
    tticks(100);check(s_cpRt.gunState==CP_GUN_ACTIVE,"sequence completes after the reload");
    memcpy(tvb,tref,sizeof kCp93Vtx);tnbounds=tbuildBounds(tbounds);tticks(1);cpSeqPose(CP_SEQ_END,&P);
    check(tposeErr(&P,s_cpRt.appliedFan)==0 && tboundsFresh(),"same-buffer reload (rest data back): open pose re-applied");
    puts("PASS v9 room reload (new and same buffer) re-applies hatch/lift/fan pose and bounds");
    /* -- 007: panel shot -> vent off, short alarm, guard 3 through the door, gun */
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_007;tloadRoom93();tgunInit();tbondAt(231);tsndStops=0;tsndPlaying=0;tspawns=0;tgive=0;tdoorAct=0;truns=0;
    tticks(30);check(tsndPlaying && s_cpRt.gunState==CP_GUN_RETRACTED,"007: running ventilation, gun stowed");
    {coord3d miss={.x=-1200*s,.y=92*s,.z=269*s};portControlBgHit(&miss,0x173,93);check(s_cpRt.ventOn,"hit outside the panel box ignored");
     portControlBgHit(&panel,0x8d9,93);check(s_cpRt.ventOn,"other texture ignored");}
    portControlBgHit(&panel,0x173,93);
    check(!s_cpRt.ventOn && alarmIsActive() && alarm_timer==CHROBJ_GAS_TIMER-CP_SHORT_ALARM && !tsndPlaying,"007 panel shot: ventilation off, hum off, short alarm");
    tticks(1);
    for(s32 i=0;i<CP_NPANELVTX;i++){const u8 *v=tvb+kCpPanelVtx[i].idx*16,*o=kCp93Vtx+kCpPanelVtx[i].idx*16;check(v[12]==o[12]*2/5 && v[13]==o[13]*2/5,"panel lamps dimmed");}
    {f32 a0=s_cpRt.fanAng;tticks(90);check(s_cpRt.fanSpeed>0 && s_cpRt.fanSpeed<CP_FAN_DPS*0.6f && s_cpRt.fanAng>a0,"fans spin down");}
    check(tspawns==1 && tspawnPad==236 && tspawnBody==0 && tspawnAi==2 && tgive==1 && tdoorAct==1,"007 alarm: third guard spawned on pad 236 (body 0, AI 2, MP5K), our door opened");
    check(tg3chr.hearingscale==0.01f && tg3chr.visionrange==100.0f && tg3chr.padpreset1==-1 && tg3chr.chrpreset1==-1,"third guard: chr-10 template stats");
    check(truns==0,"guard 3 waits while the door is closed");
    puts("PASS v9 007 panel: vent off + hum off + 5 s alarm; guard 3 spawned in 85, blast door opening");
    tticks(120);check(s_cpRt.fanSpeed==0,"fans stopped");
    tticks(40);check(truns==1 && trunPos.x==g_CurrentSetup.pads[237].pos.x && trunPos.z==g_CurrentSetup.pads[237].pos.z,
                     "door never reported open (stub): guard 3 runs to pad 237 after the 4 s timeout");
    {f32 a=s_cpRt.fanAng;s32 w=s_cpRt.animWrites;tticks(30);check(s_cpRt.fanAng==a && !tsndPlaying && s_cpRt.animWrites==w,"stopped fans stay stopped, no hum, no rewrites");}
    check(s_cpRt.gunState==CP_GUN_ACTIVE,"007 panel alarm also runs the hatch and lowers the gun");
    check(alarmIsActive(),"short alarm still on at ~4.9 s");tticks(20);
    check(!alarmIsActive(),"short alarm over after 5 s");
    tloadRoom93();tticks(1);
    for(s32 i=0;i<CP_NPANELVTX;i++){const u8 *v=tvb+kCpPanelVtx[i].idx*16,*o=kCp93Vtx+kCpPanelVtx[i].idx*16;check(v[12]==o[12]*2/5,"panel dark again after a room reload");}
    cpSeqPose(CP_SEQ_END,&P);check(tposeErr(&P,s_cpRt.fanAng)==0,"stopped fan angle + open hatch re-applied after a room reload");
    alarmActivate();tticks(10);check(tspawns==1,"only one third guard per stage");
    puts("PASS v9 room reload re-applies panel/fans/hatch; one reinforcement only");
    /* 007 door open path + Bond too close to the spawn pad */
    alarm_timer=0;cpRuntimeReset();tloadRoom93();tgunInit();tspawns=0;truns=0;
    tbondAt(236);tbond.pos.x+=50*s;alarmActivate();tticks(30);check(tspawns==0,"no spawn next to Bond in room 85");
    tbondAt(231);tspawnRefuse=2;tticks(3);check(tspawns==1,"spawn retried after refusal");
    tticks(10);check(truns==0,"waits for the door");
    s_cpDoorRec->frac=0.85f;tticks(1);check(truns==1,"runs once the door is 80% open");
    puts("PASS v9 guard 3: not next to Bond, retries, waits for the door");
    tdiff=DIFFICULTY_AGENT;
    /* fail closed */
    puts("EXPECTED-ERRORS-BEGIN");fflush(stdout);
    alarm_timer=0;cpRuntimeReset();tloadRoom93();tgunInit();
    ((s16 *)(tvb+kCpAnimVtx[200].idx*16))[0]+=1;
    {u8 *snap=malloc(sizeof kCp93Vtx);memcpy(snap,tvb,sizeof kCp93Vtx);
     tticks(5);alarmActivate();tticks(300);
     check(s_cpRt.animBad && memcmp(snap,tvb,sizeof kCp93Vtx)==0,"foreign room-93 moving vertex: animation off, nothing written");
     check(s_cpRt.gunState==CP_GUN_RETRACTED && tgunProtected(g) && cpAbs(tgunprop.pos.y-(home+drop))<0.01f && s_cpRt.seqState==CP_SEQ_IDLE,
           "fail closed: hatch stays shut, gun stays stowed, protected and inactive even on an alarm");free(snap);}
    alarm_timer=0;cpRuntimeReset();tloadRoom93();tgunInit();tticks(2);
    {s32 k;for(k=0;k<tnbounds;k++)if((tgdl[tbounds[k].gdlindex].words.w1&0xffffff)/16>=CP_ANIM_V0)break;
     s16 keep=tbounds[k].gdlindex;tbounds[k].gdlindex=0;   /* not a G_VTX */
     alarmActivate();tticks(20);
     check(s_cpRt.animBad && s_cpRt.gunState==CP_GUN_RETRACTED && tgunProtected(g),"bounds table not ours: fail closed");
     for(s32 i=0;i<CP_NANIMVTX;i++)check(memcmp(tvb+kCpAnimVtx[i].idx*16,tref+kCpAnimVtx[i].idx*16,16)==0,"rest pose put back on a bounds mismatch");
     tbounds[k].gdlindex=keep;}
    puts("EXPECTED-ERRORS-END");
    /* paused clock: no runtime work */
    alarm_timer=0;cpRuntimeReset();tloadRoom93();g_ClockTimer=0;tcacheFreed=0;tticks(10);check(tcacheFreed==0 && s_cpRt.gunState==CP_GUN_OFF,"paused: no runtime work");
    g_ClockTimer=1;tstage=LEVELID_TRAIN;cpRuntimeReset();tticks(10);check(s_cpRt.gunState==CP_GUN_OFF,"Train: runtime inert");tstage=LEVELID_CONTROL;
    g_ClockTimer=0;alarm_timer=0;tdiff=DIFFICULTY_AGENT;
    puts("PASS v9 runtime fail-closed (foreign vertex, bounds layout), pause and other-level inert");
    sightTests();
    shotTests();
    soundTests();
}
int main(int argc,char **argv) {
    u32 size,bgsize;
    check(argc==5,"stan, BG, setup and sfx.ctl inputs required");
    trombank=tloadSfxBank(argv[4]);
    checkDl(kCp85Dl,sizeof kCp85Dl,sizeof kCp85Vtx,"room85");
    checkDl(kCp93Dl,sizeof kCp93Dl,sizeof kCp93Vtx,"room93");
    u32 setupSize;u8 *setup=readFile(argv[3],&setupSize);
    check(romfileSetupConvert(setup,setupSize,"UsetupcontrolZ",NULL),"production ROM setup conversion");
    for(s32 i=0;i<10;i++)((u32 *)&romSetup)[i]=((u32 *)setup)[i]?(u32)(setup+((u32 *)setup)[i]):0;
    for(s32 i=0;romSetup.pads[i].plink;i++)romSetup.pads[i].plink=(char *)(setup+(u32)romSetup.pads[i].plink);
    for(s32 i=0;romSetup.boundpads[i].plink;i++)romSetup.boundpads[i].plink=(char *)(setup+(u32)romSetup.boundpads[i].plink);
    fixture=readFile(argv[1],&size);
    check(romfileStanConvert((u8 *)fixture,size,"Tbg_arec_all_p_stanZ",NULL),"production ROM stan conversion");
    u8 *originalBg=readFile(argv[2],&bgsize);
    check(romfileBgConvert(originalBg,bgsize,"bg/bg_arec_all_p.seg"),"production ROM BG conversion");
    const f32 controlScale=0.49886572f;
    for(s32 pass=0;pass<4;pass++) {
        g_portStanFromRom=1;stanDetermineEOF(fixture,0,(u8 *)fixture);stanLoadFile(fixture);
        /* Same order as load_bg_file: stock stan load, BG scale, Control hook. */
        setLevelScale(controlScale);padScale=1.0f/controlScale;scaleSetup(pass==1);
        printf("SCALES pad %.9g stan %.9g product %.9g\n",padScale,level_scale,padScale*level_scale);
        check((padScale*level_scale>0.999999f && padScale*level_scale<1.000001f),"Control reciprocal scales");
        StandTile *before[231];
        for(s32 i=0;i<231;i++)before[i]=floorAt(&scaledPads[i],-1);
        for(s32 i=44;i<=51;i++)check(before[i]!=NULL,"stock autogun pads 44..51 have floors");
        check(before[48] && before[229],"stock critical pads have floors");
        for(s32 i=0;i<231;i++)init_pathtable_something(&scaledPads[i],scaledPads[i].plink,&scaledPads[i].stan);
        check(scaledPads[44].stan && scaledPads[48].stan && scaledPads[229].stan,"real stock pad binder succeeds before hook");
        /* Stock: no way from room 85 north into the courtyard. */
        check(!floorXZ(-1348,240,-1),"stock courtyard north of 85 has no floor");
        memset(stockrooms,0,sizeof stockrooms);memset(stockportals,0,sizeof stockportals);
        for(s32 i=1;i<92;i++)stockrooms[i].pPriMappingBin=(void *)1;
        s32 n=pass==2?148:141;
        for(s32 i=0;i<n;i++)stockportals[i].offset_portal=(bg_portal_entry *)&oldportal;
        ptr_bgdata_room_fileposition_list=stockrooms;g_BgPortals=stockportals;g_MaxNumRooms=92;
        if(pass==1) {
            ptr_bgdata_room_fileposition_list=(bg_room_data *)(originalBg+(((u32 *)originalBg)[1]&0xffffff));
            g_BgPortals=(bg_portal_data_entry *)(originalBg+(((u32 *)originalBg)[2]&0xffffff));
            for(n=0;g_BgPortals[n].offset_portal;n++)
                g_BgPortals[n].offset_portal=(bg_portal_entry *)(originalBg+((u32)g_BgPortals[n].offset_portal&0xffffff));
            check(n==141,"real ROM BG has 141 portals");
            check(ptr_bgdata_room_fileposition_list[85].pPriMappingBin && !ptr_bgdata_room_fileposition_list[93].pPriMappingBin,"real ROM room table: 85 present, 93 free");
        }
        portControlLevelBegin(LEVELID_CONTROL,fixture);check(s_cpPrepared,"real ROM stan prepared");
        if(pass==3) {
            StandTile *stockStart=standTileStart;
            puts("EXPECTED-ERRORS-BEGIN");fflush(stdout);
            /* Bad incoming scale must reject without changing either subsystem. */
            setLevelScale(1.0f);portControlBgReady();
            check(!s_cpLive && standTileStart==stockStart && g_MaxNumRooms==92 &&
                  g_BgPortals==stockportals,"inconsistent scale fails closed before reload");
            setLevelScale(controlScale);
            /* Occupied room slot 93 must reject before touching stan. */
            stockrooms[93].pPriMappingBin=(void *)1;portControlBgReady();
            check(!s_cpLive && standTileStart==stockStart && g_MaxNumRooms==92,"occupied room 93 slot fails closed");
            stockrooms[93].pPriMappingBin=NULL;
            /* Malformed candidate floor: the real finder must reject and the
             * stock image must be re-indexed, no half-live portals or stan. */
            for(s32 j=0;j<CP_NTILES;j++) {
                StandTile *tile=(void *)(s_cpStan+s_cpFirstOff+s_cpFloorOff+j*0x20);
                for(s32 k=0;k<3;k++)tile->points[k].y=1;
            }
            portControlBgReady();
            check(!s_cpLive && standTileStart==stockStart && g_MaxNumRooms==92 &&
                  g_BgPortals==stockportals && ptr_bgdata_room_fileposition_list==stockrooms &&
                  !firststaninroom[93] && level_scale==controlScale,
                  "missing candidate floor rolls back stan and leaves stock BG untouched");
            check(floorAt(&scaledPads[44],-1)!=NULL,"rollback preserves stock autogun floor");
            check(!floorXZ(-1348,240,-1),"rollback: no room 93 floor");
            /* setup hook is a no-op while not live */
            portControlSetup();check(g_CurrentSetup.pads==scaledPads,"setup unchanged when not live");
            portControlLevelBegin(LEVELID_CONTROL,fixture);
            puts("EXPECTED-ERRORS-END");
            puts("PASS fail-closed: scale, occupied slot 93, missing floor (rollback to stock stan/index/scale)");
        }
        portControlBgReady();check(s_cpLive,"real ROM hook live");
        check(level_scale==controlScale,"hook preserves Control collision scale");
        check(g_MaxNumRooms==94,"g_MaxNumRooms 94");
        check(firststaninroom[93] && !firststaninroom[94],"room 93 indexed, no room 94");
        check(g_BgPortals[n].connectedRoom1==85 && g_BgPortals[n].connectedRoom2==93 && !g_BgPortals[n+1].offset_portal,"portal appended at live n, terminator after");
        for(s32 i=0;i<n;i++) check(g_BgPortals[i].offset_portal==(pass==1?g_BgPortals[i].offset_portal:(bg_portal_entry *)&oldportal),"stock portals kept");
        check(ptr_bgdata_room_fileposition_list[93].pPointTableBin==ptr_bgdata_room_fileposition_list[85].pPointTableBin,"room 93 uses room 85's origin record");
        check(!ptr_bgdata_room_fileposition_list[92].pPriMappingBin,"stock end slot 92 empty");
        for(s32 i=0;i<231;i++) {
            StandTile *after=floorAt(&scaledPads[i],-1);
            check((before[i]!=NULL)==(after!=NULL),"all stock pad floor availability preserved");
            if(before[i])check(before[i]->id==after->id && before[i]->room==after->room,"all stock floor IDs preserved");
        }
        /* room 85 tile IDs and count are unchanged; 93 has CP_NTILES */
        {s32 c85=0,c93=0;for(StandTile *t=firststaninroom[85];t && t->room==85;t=(void *)((u8 *)t+cpTileSize(t)))c85++;
         for(StandTile *t=firststaninroom[93];t && *(u32 *)t && t->room==93;t=(void *)((u8 *)t+cpTileSize(t)))c93++;
         check(c93==CP_NTILES,"room 93 tile count");printf("PASS stan: room 85 tiles %d, room 93 tiles %d\n",c85,c93);}
        /* Walkability through the door, and walls stay closed */
        {StandTile *t=walk(-1348,60,-1348,240);check(t && t->room==93,"walk 85 -> 93 through the blast door");
         t=walk(-1348,240,-1348,60);check(t && t->room==85,"walk 93 -> 85 through the blast door");
         t=walk(-1240,200,-1200,400);check(t && t->room==93,"walk inside 93 (east of the unit)");
         t=walk(-1440,390,-1250,420);check(t && t->room==93,"walk inside 93 (north of the unit)");
         check(!walk(-1450,100,-1450,250),"85 north wall west of the door stays closed");
         check(!walk(-1250,100,-1250,250),"85 north wall east of the door stays closed");
         check(!walk(-1330,230,-1330,300),"ventilation unit blocks walking");
         check(!walk(-1300,400,-1300,520),"93 north wall closed (room 88/90 side)");
         check(!walk(-1400,300,-1540,300),"93 west wall closed (room 80 side)");
         check(!walk(-1200,300,-1100,300),"93 east wall closed (room 87 side)");
         puts("PASS walk: 85<->93 via door; 85/93 walls and the unit block");}
        for(s32 i=0;i<231;i++)init_pathtable_something(&scaledPads[i],scaledPads[i].plink,&scaledPads[i].stan);
        for(s32 i=0;i<197;i++)init_pathtable_something((PadRecord *)&scaledBounds[i],scaledBounds[i].plink,&scaledBounds[i].stan);
        for(s32 i=44;i<=51;i++)check(scaledPads[i].stan!=NULL,"real binder keeps stock autogun pad floors 44..51");
        check(scaledPads[48].stan && scaledPads[229].stan,"real stock pad binder preserves critical floors");
        portControlSetup();check(g_CurrentSetup.pads!=scaledPads,"setup published, not aborted");
        for(s32 i=231;i<231+CP_NPADS;i++) {
            PadRecord *p=&g_CurrentSetup.pads[i];
            check(p->stan && p->stan->room==kCpPadRoom[i-231],"new pad on its room's floor (real finder)");
            check(p->plink && !strcmp(p->plink,kCpPadNames[i-231]),"new pad name");
            printf("PASS pad %d room %d pos (%.1f %.1f %.1f) look (%.3f %.3f %.3f)\n",i,p->stan->room,
                   p->pos.x/padScale,p->pos.y/padScale,p->pos.z/padScale,p->look.x,p->look.y,p->look.z);
        }
        check(!g_CurrentSetup.pads[231+CP_NPADS].plink && !g_CurrentSetup.boundpads[198].plink,"pad/boundpad terminators");
        check(g_CurrentSetup.pads[236].stan->room==85 && g_CurrentSetup.pads[237].stan->room==93 && g_CurrentSetup.pads[235].stan->room==93,
              "guard-3 spawn in 85, target and armour in 93");
        {StandTile *t=walk(kCpPadPos[5][0],kCpPadPos[5][2],kCpPadPos[6][0],kCpPadPos[6][2]);
         check(t && t->room==93,"guard-3 spawn -> target walkable through the blast door (real walker)");
         puts("PASS guard-3 route 236 (room 85) -> 237 (room 93) walkable");}
        check(g_CurrentSetup.pads[233].up.y<-0.99f,"sentry pad upside down (ceiling)");
        {   /* Door boundpad: replicate setupDoor/sub_GAME_7F00324C with the real walker */
            BoundPadRecord *b=&g_CurrentSetup.boundpads[197];
            check(b->stan && b->stan->room==93,"door boundpad floor");
            f32 nx=b->up.y*b->look.z-b->up.z*b->look.y,ny=b->up.z*b->look.x-b->up.x*b->look.z,nz=b->up.x*b->look.y-b->up.y*b->look.x;
            f32 cx=b->pos.x+((b->bbox.xmin+b->bbox.xmax)*nx+(b->bbox.ymin+b->bbox.ymax)*b->up.x+(b->bbox.zmin+b->bbox.zmax)*b->look.x)*0.5f;
            f32 cy=b->pos.y+((b->bbox.xmin+b->bbox.xmax)*ny+(b->bbox.ymin+b->bbox.ymax)*b->up.y+(b->bbox.zmin+b->bbox.zmax)*b->look.y)*0.5f;
            f32 cz=b->pos.z+((b->bbox.xmin+b->bbox.xmax)*nz+(b->bbox.ymin+b->bbox.ymax)*b->up.z+(b->bbox.zmin+b->bbox.zmax)*b->look.z)*0.5f;
            StandTile *t=b->stan;
            check(walkTilesBetweenPoints_NoCallback(&t,b->pos.x,b->pos.z,cx,cz)!=0,"door pad -> bbox centre walkable");
            StandTile *s1=t,*s2=t;
            walkTilesBetweenPoints_NoCallback(&s1,cx,cz,cx+nx*50,cz+nz*50);
            walkTilesBetweenPoints_NoCallback(&s2,cx,cz,cx-nx*50,cz-nz*50);
            check(s1 && s2 && ((s1->room==93 && s2->room==85)||(s1->room==85 && s2->room==93)),"door side rooms are 85 and 93");
            f32 w=(b->bbox.ymax-b->bbox.ymin)/padScale,hgt=(b->bbox.zmax-b->bbox.zmin)/padScale;
            printf("PASS door boundpad 197: centre (%.1f %.1f %.1f) span X %.1f..%.1f, %.1f wide %.1f high, sides %d/%d\n",
                   cx/padScale,cy/padScale,cz/padScale,(b->pos.x+b->bbox.ymin)/padScale,(b->pos.x+b->bbox.ymax)/padScale,w,hgt,s1->room,s2->room);
            check(w>112.9f && w<113.2f && hgt>150.9f && hgt<151.1f,"door size = stock blast door");
        }
        check(!memcmp(scaledPads,g_CurrentSetup.pads,sizeof(PadRecord)*231),"scaled stock pads unchanged");
        check(!memcmp(scaledBounds,g_CurrentSetup.boundpads,sizeof(BoundPadRecord)*197),"scaled stock boundpads unchanged");
        s32 count=0,doors=0,guns=0,guards=0,armours=0;
        BodyArmourRecord *stockArmour=NULL;
        for(PropDefHeaderRecord *h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(void *)((u32 *)h+sizepropdef(h))) {
            if(count>=293) {
                if(h->type==PROPDEF_DOOR){DoorRecord *d=(void *)h;check(d->obj==176 && d->pad==197 && !d->keyflags && d->doorType==4 && !d->linkedDoorOffset,"new blast door record");doors++;}
                if(h->type==PROPDEF_AUTOGUN){AutogunRecord *a=(void *)h;check(a->obj==98 && a->pad==233 && a->padID==234 && !(a->flags2&0x10) && a->flags==4,"new roof gun record");guns++;}
                if(h->type==PROPDEF_GUARD){GuardRecord *g=(void *)h;check(g->chrnum==34+guards && g->PadID==231+guards && g->AIListID==2 && g->health==10 && g->BodyID==0,"new guard record");guards++;}
                if(h->type==PROPDEF_DOOR) check(((DoorRecord *)h)->obj!=144,"no model 144 doors added");
                if(h->type==PROPDEF_ARMOUR){BodyArmourRecord *a=(void *)h;
                    check(stockArmour && a->obj==PROP_BODYARMOUR && a->pad==235 && (a->flags2&0x70)==0x70 &&
                          a->flags==stockArmour->flags && (a->flags2&~0x70u)==(stockArmour->flags2&~0x70u) &&
                          !memcmp((u8 *)a+sizeof(ObjectRecord),(u8 *)stockArmour+sizeof(ObjectRecord),sizeof(*a)-sizeof(ObjectRecord)),
                          "new body armour: stock clone on pad 235, 007 only");armours++;}
            } else if(h->type==PROPDEF_ARMOUR && !stockArmour) stockArmour=(void *)h;
            else if(h->type==PROPDEF_GUARD) check(((GuardRecord *)h)->chrnum!=34 && ((GuardRecord *)h)->chrnum!=35,"stock has no chr 34/35");
            count++;
        }
        check(count==CP_RECORDS && doors==1 && guns==1 && guards==2 && armours==1,"300 setup records: +door +roof gun +armour +2 guards +2 MP5K");
        printf("PASS ROM stan + real finder + Control scale; %d portals%s; setup completed (300 records, armour 007-only)\n",n,pass==1?" real BG + real setup":" fixture BG + compiled setup");
        if(pass==1 && getenv("CP8_DUMP")) {   /* audit: live stan polygons for the overview */
            FILE *f=fopen(getenv("CP8_DUMP"),"w");check(f!=NULL,"dump file");
            static const s32 dumpRooms[]={80,85,87,88,90,91,93};
            for(s32 r=0;r<7;r++) for(StandTile *t=firststaninroom[dumpRooms[r]];t && t->room==dumpRooms[r] && cpTileSize(t);t=(void *)((u8 *)t+cpTileSize(t))) {
                fprintf(f,"%d %06x",t->room,t->id);
                for(s32 e=0;e<STAN_PTCOUNT(t->tail.half);e++)fprintf(f," %d %d %d",t->points[e].x,t->points[e].z,t->points[e].link?1:0);
                fputc('\n',f);
            }
            fclose(f);
        }
        if(pass==1) {   /* teleport: control_wachstube */
            memset(&tplayer,0,sizeof tplayer);memset(&tbond,0,sizeof tbond);
            tplayer.prop=&tbond;g_CurrentPlayer=&tplayer;g_CameraMode=CAMERAMODE_FP;tplayer.vv_theta=123;
            check(portControlConCmd("control_wachstube",NULL)==1,"console command accepted");
            portControlTick();
            check(tbond.stan && tbond.stan->room==93,"teleport lands in room 93");
            f32 bx=tbond.pos.x/padScale,bz=tbond.pos.z/padScale;
            check(bx>-1405 && bx<-1292 && bz>170 && bz<230 && tplayer.vv_theta==0.0f,"just inside the blast door, facing into 93");
            check(strstr(tlast,"Lueftungsraum")!=NULL,"teleport console message");
            printf("PASS teleport: room %d (%.0f %.0f) theta %.0f: %s",tbond.stan->room,bx,bz,tplayer.vv_theta,tlast);
            tbond.stan=NULL;tbond.pos.x=tbond.pos.z=0;tprints=0;
            trefuse=3;portControlConCmd("control_wachstube",NULL);portControlTick();
            check(tbond.stan && tbond.stan->room==93 && tprints==1 && strstr(tlast,"Lueftungsraum"),"teleport fallback (aim pad) lands in 93");
            printf("PASS teleport fallback: room 93 (%.0f %.0f)\n",tbond.pos.x/padScale,tbond.pos.z/padScale);
            trefuse=10;tprints=0;portControlConCmd("control_wachstube",NULL);portControlTick();
            check(tprints==1 && strstr(tlast,"kein freier Platz"),"no-spot error message");
            tplayer.bonddead=1;portControlConCmd("control_wachstube",NULL);portControlTick();
            check(strstr(tlast,"geht gerade nicht")!=NULL,"dead/cutscene message");tplayer.bonddead=0;
            tstage=LEVELID_TRAIN;check(portControlConCmd("control_wachstube",NULL)==0,"other level: not handled");tstage=LEVELID_CONTROL;
            puts("PASS teleport fallbacks and error messages");
            runtimeTests();
        }
    }
    /* Non-Control level: hooks are inert */
    portControlLevelBegin(LEVELID_TRAIN,fixture);
    check(!s_cpLevel && !s_cpPrepared && !s_cpLive,"Train: Control patch inert");
    g_MaxNumRooms=92;portControlBgReady();check(g_MaxNumRooms==92,"Train BG untouched");
    {u8 buf[16];s32 sz;check(portControlRoomData(85,0,buf,16,&sz)==0,"Train: no room stream override");}
    puts("PASS Train/other levels: Control patch inert");
    puts("ALL control_v12 sound runtime tests PASS");
    return 0;
}

/* control_v14 offline real-ROM regression (v7 base + v8/v9 runtime + v10 roof-gun sight + v11 roof-gun shots + v12 extras + v13 fan matrix tail). NOT the game; no SDL or startup.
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
_Static_assert(sizeof(kCp93Dl)<=4096*8,"room 93 DL (incl. the v13 fan tail) fits bg.c controlScratch");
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
s32 alarm_timer; s32 g_ClockTimer; f32 g_GlobalTimerDelta;
/* v13: render thread (video.c) stand-ins; tdeltaSet: the next ticks use g_GlobalTimerDelta as set (else = g_ClockTimer, as lv.c at tickhz 60) */
static s32 tasync,tdeltaSet; static u32 tsubmit;
s32 portRenderAsyncActive(void){return tasync;}
u32 portRenderSubmitCount(void){return tsubmit;}
void alarmActivate(void){if(alarm_timer<1)alarm_timer=1;}
bool alarmIsActive(void){return alarm_timer>0;}
static void stockAlarmTick(void){if(alarm_timer>0){alarm_timer+=g_ClockTimer;if(CHROBJ_GAS_TIMER<alarm_timer)alarm_timer=0;}}
static DIFFICULTY tdiff=DIFFICULTY_AGENT; static s32 tlocked;
DIFFICULTY lvlGetSelectedDifficulty(void){return tdiff;}
/* control_v23 (room 93 lamp; tested in light_v23): one player, no stock light shot out, glow slots always refused */
s32 getPlayerCount(void){return 1;}
bool check_if_imageID_is_light(s32 imageID){return imageID==0x567;}
s32 portLightDarkenedInRoom(s32 room,u8 *mark,s32 n){(void)room;if(mark&&n>0)memset(mark,0,n);return 0;}
s32 portBulletSparkFree(void){return 20;}
static s32 tglowAsks;
s_bullet_spark *portBulletSparkGlow(coord3d *p,f32 h,s16 r,u8 cr,u8 cg,u8 cb,u8 ca,s16 l){(void)p;(void)h;(void)r;(void)cr;(void)cg;(void)cb;(void)ca;(void)l;tglowAsks++;return NULL;}
s32 portBulletSparkGlowKeep(s_bullet_spark *sp,const coord3d *p,u8 a){(void)sp;(void)p;(void)a;return 0;}
void portBulletSparkGlowRelease(s_bullet_spark *sp,const coord3d *p){(void)sp;(void)p;}
s32 lvlGetControlsLockedFlag(void){return tlocked;}
ALBank *g_musicSfxBufferPtr;
static s32 tsndPlays,tsndStops,tsndVol=-1,tsndPlaying,tsndId=-1,tpans;
static u8 tsndState[64];
/* sound mock. The v8 hum (ENGINE_ROOM_SFX) keeps the v9..v11 single-state
 * counters; every other id gets a state from a pool with the engine's
 * contracts: sndPlaySfx writes the state into *pending and remembers that
 * back-pointer; disposing a state (sndDeactivate here, a stage-unload kill,
 * a voice steal) clears the owner's handle if it still names the state
 * (snd.c sndUnlinkClearSound). A post to a state that is not live = leak/bug. */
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
/* v14 Part A stand-ins: top text window (hudmsg.c), language, gas-style damage (bondview.c) */
s32 display_upper_text_window; static s32 ttopN,tlangDe; static char ttop[8][256];
void hudmsgTopShow(char *t){if(ttopN<8){strncpy(ttop[ttopN],t,255);}ttopN++;display_upper_text_window++;}
s32 portLangCfg(void){return tlangDe;}
/* v17: every non-Control-roof autogun goes to portSight17GunSight (port_caverns15.c, tested in sight_v17); here: stock */
s32 portSight17GunSight(ObjectRecord *o,PropRecord *g,PropRecord *p,s32 yawOk,s32 stockLos){(void)o;(void)g;(void)p;(void)yawOk;return stockLos;}
static f32 tdmg; static s32 tdmgN;
void record_damage_kills(f32 d,f32 vx,f32 vz,s32 pid,s32 armor){tdmg+=d;tdmgN++;check(armor==0,"air damage: armour not used");}
static s32 tflash,tmspark,tsmoke,tfxBad; static coord3d tfxPos;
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
/* Static display-list validation: loads in range, TRI indices loaded, ends b8.
 * v13 (tail=1): the room list ends G_DL(seg 14 + CP_FAN_TAIL_OFF), G_ENDDL; the
 * fan tail follows: 4 x (G_MTX push/mul -> our matrix k, loads inside the fan
 * vertex block, G_POPMTX), G_ENDDL at the very end. */
static void checkDl(const u8 *dl,u32 dlsize,u32 vtxbytes,const char *name,s32 tail) {
    s32 loaded[16]; u32 o, tris=0, ttris=0, mtx=0, pop=0, sawdl=0, ends=0; s32 intail=0;
    for(s32 i=0;i<16;i++)loaded[i]=0;
    for(o=0;o<dlsize;o+=8) {
        u32 w0=(dl[o]<<24)|(dl[o+1]<<16)|(dl[o+2]<<8)|dl[o+3], w1=(dl[o+4]<<24)|(dl[o+5]<<16)|(dl[o+6]<<8)|dl[o+7];
        u32 op=w0>>24;
        if(op==0x04){u32 n=((w0>>20)&15)+1,idx=(w0>>16)&15,off=w1&0xffffff;
            check((w1>>24)==0x0e && (w0&0xffff)==n*16 && idx+n<=16 && off%16==0,name);
            if(!intail)check(off+n*16<=vtxbytes,name);
            else check(off>=CP_FAN_VTX_OFF && off+n*16<=CP_FAN_MTX_OFF,name);
            for(u32 i=0;i<n;i++)loaded[idx+i]=1;}
        else if(op==0xb1){for(s32 k=0;k<4;k++){s32 a=(w1>>(k*8+4))&15,b=(w1>>(k*8))&15,c=(w0>>(k*4))&15;
            if(!(a|b|c))continue;check(loaded[a]&&loaded[b]&&loaded[c],name);if(intail)ttris++;else tris++;}}
        else if(op==0xbf){s32 a=((w1>>16)&255)/10,b=((w1>>8)&255)/10,c=(w1&255)/10;if(w1)check(loaded[a]&&loaded[b]&&loaded[c],name);tris++;}
        else if(op==0xb8){ends++;if(!tail || intail)break;check(sawdl,name);intail=1;for(s32 i=0;i<16;i++)loaded[i]=0;}
        else if(op==0x06){check(tail && !intail && !sawdl && w0==0x06000000u && w1==0x0e000000u+CP_FAN_TAIL_OFF,name);
            u32 n0=(dl[o+8]<<24)|(dl[o+9]<<16)|(dl[o+10]<<8)|dl[o+11];check((n0>>24)==0xb8,"G_DL is the last command of the room list");sawdl=1;}
        else if(op==0x01){check(intail && w0==0x01040040u && w1==0x0e000000u+CP_FAN_MTX_OFF+mtx*64 && mtx==pop,name);mtx++;}
        else if(op==0xbd){check(intail && w1==0 && ++pop==mtx,name);}
        else check(op==0xe7||op==0xba||op==0xb9||op==0xfc||op==0xbb||op==0xb7||op==0xb6||op==0xfb||op==0xc0,name);
    }
    check(o+8==dlsize && ends==(tail?2u:1u),name);
    if(tail){check(mtx==4 && pop==4 && ttris==CP_FAN_TAIL_TRIS && sawdl,name);
        printf("PASS DL %s: %u bytes, %u room triangles + fan tail %u triangles under 4 matrices, vertex table %u + %u bytes\n",name,dlsize,tris,ttris,vtxbytes,CP_FAN_NVTX*16);}
    else printf("PASS DL %s: %u bytes, %u triangles, vertex table %u bytes\n",name,dlsize,tris,vtxbytes);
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
    g_BgRoomInfo[93].usize_point_index_binary=sizeof kCp93Vtx;g_BgRoomInfo[93].usize_primary_DL_binary=sizeof kCp93Dl;g_BgRoomInfo[93].room_rendered=1;
    if(!tbounds)tbounds=malloc(4096*sizeof *tbounds);
    tnbounds=tbuildBounds(tbounds);g_BgRoomInfo[93].vtx_batch_bounds=tbounds;g_BgRoomInfo[93].num_vtx_batch_bounds=tnbounds;
}
static void tticks(s32 n){for(s32 i=0;i<n;i++){if(!tdeltaSet)g_GlobalTimerDelta=(f32)(tlocked?0:g_ClockTimer);portControlTick();stockAlarmTick();tspEngineTick();}}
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
static void ventTests(void); static void sentryTests(void); static void lightTests(void); static void wreckTests(void); static void rangeTests(void); static void soundTests(void); static void fanTests(void);
/* v12: static vertices keep position/uv/alpha; their colours follow the light model (tstaticColourErr) */
static s32 tstaticTouched(void){s32 o=0;for(u32 v=0;v<sizeof kCp93Vtx/16;v++){if(v>=CP_ANIM_V0 && v<CP_ANIM_V0+CP_NANIMVTX)continue;
    if(memcmp(tvb+v*16,tref+v*16,12) || tvb[v*16+15]!=tref[v*16+15])o++;}return o;}
/* v12 red alarm light, reference implementation of the spec (integer, exact) */
static void ttint(const u8 *in,u8 *out,s32 L){s32 r=in[0]*(320+L)/320,gg=in[1]*(1024-18*L)/1024,b=in[2]*(1024-19*L)/1024;out[0]=r>255?255:r;out[1]=gg;out[2]=b;}
static s32 tstaticColourErr(s32 L,s32 ventOn){s32 o=0;for(u32 v=0;v<CP_ANIM_V0;v++){u8 w[3];const u8 *r=tref+v*16;memcpy(w,r+12,3);
    s32 panel=0;for(s32 i=0;i<CP_NPANELVTX;i++)if(kCpPanelVtx[i].idx==v)panel=1;
    if(panel && !ventOn && r[12]>40){w[0]=r[12]*2/5;w[1]=r[13]*2/5;w[2]=r[14]*2/5;}
    if(L)ttint(w,w,L);if(memcmp(tvb+v*16+12,w,3))o++;}return o;}
double sqrt(double); double fabs(double); double exp(double); double sin(double); double cos(double); double fmod(double,double); double atan2(double,double); double fmin(double,double);   /* not declared by the game's math.h in this build */
/* v12 cylinder kinematics, double precision, from the leaf hinge and the header pivots */
static void tcylPose(s32 sd,double phi,double *c,double *s_,double *ext,double *bx,double *by){
    const f32 *k=kCpCyl[sd];s32 lg=sd?CP_G_LEAF_E:CP_G_LEAF_W;double hx=kCpAnimPivot[lg][0],hy=kCpAnimPivot[lg][1];
    double a=(sd?-phi:phi)*3.14159265358979/180,ca=cos(a),sa=sin(a);
    double Bx=hx+(k[2]-hx)*ca-(k[3]-hy)*sa,By=hy+(k[2]-hx)*sa+(k[3]-hy)*ca;
    double L0=sqrt((k[2]-k[0])*(k[2]-k[0])+(k[3]-k[1])*(k[3]-k[1])),L=sqrt((Bx-k[0])*(Bx-k[0])+(By-k[1])*(By-k[1]));
    double ux0=(k[2]-k[0])/L0,uy0=(k[3]-k[1])/L0,ux=(Bx-k[0])/L,uy=(By-k[1])/L;
    *c=ux0*ux+uy0*uy;*s_=ux0*uy-uy0*ux;*ext=L-L0;if(bx)*bx=Bx;if(by)*by=By;}
/* v12: drawn cylinders stay rigid: body vertices keep their distance to the
 * wall pivot A, rod vertices to the rod-eye pin B (which rides on the leaf);
 * returns the worst deviation (whole-unit rounding allows <= 0.71) */
static double tcylRigid(const CpPose *P){double worst=0;
    for(s32 i=0;i<CP_NANIMVTX;i++){s32 g=kCpAnimVtx[i].grp,sd=g>=CP_G_CYL_E_BODY;double c,s_,e,bx,by,px,py,px0,py0;
        if(g<CP_G_CYL_W_BODY||g>CP_G_CYL_E_ROD)continue;
        tcylPose(sd,sd?P->phiE:P->phiW,&c,&s_,&e,&bx,&by);
        if(g==CP_G_CYL_W_ROD||g==CP_G_CYL_E_ROD){px=bx;py=by;px0=kCpCyl[sd][2];py0=kCpCyl[sd][3];}else{px=px0=kCpCyl[sd][0];py=py0=kCpCyl[sd][1];}
        const s16 *o=tob(i);double d1=sqrt((o[0]-px)*(o[0]-px)+(o[1]-py)*(o[1]-py)),d0=sqrt((kCpAnimVtx[i].fx-px0)*(kCpAnimVtx[i].fx-px0)+(kCpAnimVtx[i].fy-py0)*(kCpAnimVtx[i].fy-py0));
        if(fabs(d1-d0)>worst)worst=fabs(d1-d0);}
    return worst;}
/* every moving vertex where the pose says (independent re-computation, double precision) */
static s32 tposeErr(const CpPose *P){
    s32 bad=0;
    for(s32 i=0;i<CP_NANIMVTX;i++){s32 g=kCpAnimVtx[i].grp;double x=kCpAnimVtx[i].fx,y=kCpAnimVtx[i].fy,a=0;
        if(g==CP_G_BOLTS)x-=P->bolt;
        if(g==CP_G_LEAF_W||g==CP_G_BOLTS)a=P->phiW;if(g==CP_G_LEAF_E)a=-P->phiE;
        if(a!=0){double r=a*3.14159265358979/180,px=kCpAnimPivot[g][0],py=kCpAnimPivot[g][1],dx=x-px,dy=y-py;x=px+dx*cosf((f32)r)-dy*sinf((f32)r);y=py+dx*sinf((f32)r)+dy*cosf((f32)r);}
        if(g==CP_G_CARRIAGE||g==CP_G_CARR_BEACON)y+=P->carr;if(g==CP_G_RAM_STAGE2)y+=P->carr*0.5;
        if(g>=CP_G_CYL_W_BODY&&g<=CP_G_CYL_E_ROD){double c,s_,e,ax,ay;tcylPose(g>=CP_G_CYL_E_BODY,g>=CP_G_CYL_E_BODY?P->phiE:P->phiW,&c,&s_,&e,NULL,NULL);
            ax=kCpCyl[g>=CP_G_CYL_E_BODY][0];ay=kCpCyl[g>=CP_G_CYL_E_BODY][1];
            if(g==CP_G_CYL_W_ROD||g==CP_G_CYL_E_ROD){const f32 *k=kCpCyl[g>=CP_G_CYL_E_BODY];x+=(k[2]-k[0])/k[4]*e;y+=(k[3]-k[1])/k[4]*e;}
            {double dx=x-ax,dy=y-ay;x=ax+dx*c-dy*s_;y=ay+dx*s_+dy*c;}}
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
/* sentries: probe from the gun's height so rooms with floors above y 0 are sampled too */
static s32 tbondXZh(f32 x,f32 z,s32 room,f32 eye,f32 ytop){coord3d p={.x=x*padScale,.y=ytop,.z=z*padScale};u8 rr[2]={room,0xff};StandTile *t=stanFindTileBelowPos(&p,rr,NULL);if(!t||t->room!=room)return 0;
    tbond.stan=t;tbond.pos.x=x*padScale;tbond.pos.z=z*padScale;tbond.pos.y=stanGetPositionYValue(t,tbond.pos.x,tbond.pos.z)+eye;return 1;}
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
    check(cpAbs(s_cpRt.fanAng-CP_FAN_DPS)<0.01f && s_cpRt.animWrites==1,"v13 fans: 100 deg/s, no room vertex writes (matrix tail), only the initial rest pose write");
    cpSeqPose(0,&P);check(tposeErr(&P)==0,"every moving vertex at its posed place (independent check)");
    check(tstaticTouched()==0,"runtime touches only the moving tail");
    check(tboundsFresh(),"BG hit bounds refreshed = a fresh bg.c build of the posed vertices");
    check(tsndPlays==1 && tsndId==ENGINE_ROOM_SFX && tsndPlaying && tsndVol==(s32)(0x7fff*CP_HUM_GAIN) && tpans>0,"hum: engine-room loop at 40% while Bond is in 93");
    tsndPlaying=0;tticks(1);check(tsndPlays==2,"hum restarts when the sample ends");
    {s32 w=s_cpRt.animWrites;tticks(20);check(s_cpRt.animWrites==w,"v13: turning fans never rewrite room vertices");}
    puts("PASS v9 stowed gun (protected, inactive), hatch closed, v13 fans 100 deg/s by matrix (no vertex writes) + hum");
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
    check(s_cpEvCount[CP_EV_BOLTS_START]==1 && s_cpEvLast==CP_EV_BOLTS_START,"v12 event: bolts start fires with the alarm");
    {s32 t,maxBoltLeafOverlap=0,gunEarly=0,sync=0,hit=0,leafBeforeBolt=0,lowerBeforeOpen=0,evBad=0,cylBad=0,pushBad=0;double rig=0,lprev[2]={-1,-1},extMax[2]={0,0},extMin[2]={0,0};
     for(t=1;t<=CP_SEQ_END;t++){
        s32 ev;
        timpact(6,93,-1223,300,400,NULL);
        tticks(1);
        cpSeqPose(t,&P);
        if(s_cpRt.seqTick!=t){check(0,"sequence tick follows the clock");}
        if(tposeErr(&P))check(0,"posed hatch/lift vertices every tick");
        for(ev=0;ev<CP_EV_COUNT;ev++)if(s_cpEvCount[ev]!=(cpEvTick(ev)<=t))evBad++;
        {double r=tcylRigid(&P);if(r>rig)rig=r;}
        for(s32 sd=0;sd<2;sd++){double c,s_,e,phi=sd?P.phiE:P.phiW;tcylPose(sd,phi,&c,&s_,&e,NULL,NULL);
            if(e>extMax[sd])extMax[sd]=e;if(e<extMin[sd])extMin[sd]=e;
            if(phi>12 && lprev[sd]>=0 && e<lprev[sd]-1e-9)pushBad++;   /* pushes: rod only extends while the leaf opens */
            lprev[sd]=e;
            if(cpAbs(P.cyl[sd][0]-(f32)c)>1e-4f||cpAbs(P.cyl[sd][1]-(f32)s_)>1e-4f||cpAbs(P.cyl[sd][2]-(f32)e)>1e-3f)cylBad++;}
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
     check(hit==0,"bullet marks in the shaft dropped while the hatch moves");
     check(evBad==0,"v12 events: bolts/leaves/lift start+stop fire exactly once, on their tick");
     check(cylBad==0,"v12 cylinders: runtime pose (float) = independent double kinematics, every tick");
     check(rig<=0.75,"v12 cylinders: drawn bodies rigid about the wall pivot, rods rigid about the leaf pin (rounding only)");
     printf("  cylinders: max rigidity deviation %.3f units; rod stroke W %.2f..%.2f, E %.2f..%.2f units\n",rig,extMin[0],extMax[0],extMin[1],extMax[1]);
     check(pushBad==0 && extMax[0]>8 && extMax[1]>8 && extMin[0]>-0.25 && extMin[1]>-0.25,"v12 cylinders: rods extend > 8 units as the leaves open (dead-centre dip < 0.25)");}
    check(s_cpRt.gunState==CP_GUN_ACTIVE && s_cpRt.seqState==CP_SEQ_DONE,"after 3.9 s: lift down, gun active");
    check(cpAbs(tgunprop.pos.y-home)<0.001f && cpAbs(g->runtime_pos.y-home)<0.001f && g->aimdist==900.0f && g->rot_related==3.14159f && g->unk98==0.2f,
          "gun at its v7 position, aim distance/yaw/pitch restored");
    check(go->flags==(flags0|PROPFLAG_INMOTION) && go->flags2==flags20,"gun protection bits removed again (stock flags + v10 all-round latch)");
    for(s32 i=0;i<CP_NANIMVTX;i++)if(kCpAnimVtx[i].grp==CP_G_CARRIAGE||kCpAnimVtx[i].grp==CP_G_CARR_BEACON)check(tob(i)[1]==kCpAnimVtx[i].y-CP_GUN_DROP,"carriage (and v12 beacon) fully down by CP_GUN_DROP");
    {f32 y=tgunprop.pos.y;g->aimdist=123;tticks(30);check(tgunprop.pos.y==y && g->aimdist==123,"active gun left to the stock autogun code");}
    check(tspawns==0,"Agent alarm: no third guard");
    check(tstaticTouched()==0,"still only the moving tail touched");
    puts("PASS v9 hatch sequence: bolts 0.5 s, leaves 0.5..1.9 s, lift 1.9..3.9 s, gun protected until down, synced, restored (Agent)");
    /* room reload mid-sequence and after: pose re-applied */
    alarm_timer=0;cpRuntimeReset();tloadRoom93();tgunInit();alarmActivate();tticks(150);
    {u8 *old=tvb;tloadRoom93();check(tvb!=old,"new buffer");tticks(1);cpSeqPose(s_cpRt.seqTick,&P);
     check(tposeErr(&P)==0 && tboundsFresh(),"room reload mid-sequence: pose and bounds re-applied");}
    tticks(100);check(s_cpRt.gunState==CP_GUN_ACTIVE,"sequence completes after the reload");
    memcpy(tvb,tref,sizeof kCp93Vtx);tnbounds=tbuildBounds(tbounds);tticks(1);cpSeqPose(CP_SEQ_END,&P);
    check(tposeErr(&P)==0 && tboundsFresh(),"same-buffer reload (rest data back): open pose re-applied");
    puts("PASS v9 room reload (new and same buffer) re-applies hatch/lift pose and bounds");
    /* -- 007: panel shot -> vent off, short alarm, guard 3 through the door, gun */
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_007;tloadRoom93();tgunInit();tbondAt(231);tsndStops=0;tsndPlaying=0;tspawns=0;tgive=0;tdoorAct=0;truns=0;
    tticks(30);check(tsndPlaying && s_cpRt.gunState==CP_GUN_RETRACTED,"007: running ventilation, gun stowed");
    {coord3d miss={.x=-1200*s,.y=92*s,.z=269*s};portControlBgHit(&miss,0x173,93);check(s_cpRt.ventOn,"hit outside the panel box ignored");
     portControlBgHit(&panel,0x8d9,93);check(s_cpRt.ventOn,"other texture ignored");}
    {s32 f0=tflash,m0=tmspark;ttopN=0;
     for(s32 h=1;h<CP_VENT_HITS;h++){portControlBgHit(&panel,0x173,93);
        check(s_cpRt.ventOn && !alarmIsActive() && s_cpRt.ventHits[0]==h && s_cpRt.ventFlicker==CP_VENT_FLICKER,"v14 007: panel hit h/6 sparks + flickers, unit keeps running");
        check(tflash==f0+h && tmspark>=m0+3*h,"v14: sparks on every panel hit");
        tticks(1);}
     check(ttopN==0 && s_cpRt.ventDead==0,"v14: no warning before the unit is destroyed");}
    portControlBgHit(&panel,0x173,93);
    check(s_cpRt.ventDead==1 && s_cpRt.ventGone[0] && s_cpRt.ventStage==5 && s_cpRt.airState==1,"v14: 6th hit destroys unit 1 (1 of 1 live: critical stage, air countdown armed)");
    check(!s_cpRt.ventOn && alarmIsActive() && alarm_timer==CHROBJ_GAS_TIMER-CP_SHORT_ALARM && !tsndPlaying,"007 panel shot: ventilation off, hum off, short alarm");
    tticks(1);
    for(s32 i=0;i<CP_NPANELVTX;i++){const u8 *v=tvb+kCpPanelVtx[i].idx*16,*o=kCp93Vtx+kCpPanelVtx[i].idx*16;u8 w[3]={o[12]*2/5,o[13]*2/5,o[14]*2/5};ttint(w,w,s_cpRt.tintL);check(memcmp(v+12,w,3)==0,"panel lamps dimmed (under the red alarm light)");}
    {f32 a0=s_cpRt.fanAng;tticks(90);check(s_cpRt.fanSpeed>0 && s_cpRt.fanSpeed<CP_FAN_DPS*0.6f && s_cpRt.fanAng>a0,"fans spin down");}
    check(tspawns==1 && tspawnPad==236 && tspawnBody==0 && tspawnAi==2 && tgive==1 && tdoorAct==1,"007 alarm: third guard spawned on pad 236 (body 0, AI 2, MP5K), our door opened");
    check(tg3chr.hearingscale==0.01f && tg3chr.visionrange==100.0f && tg3chr.padpreset1==-1 && tg3chr.chrpreset1==-1,"third guard: chr-10 template stats");
    check(truns==0,"guard 3 waits while the door is closed");
    puts("PASS v9 007 panel: vent off + hum off + 5 s alarm; guard 3 spawned in 85, blast door opening");
    tticks(120);check(s_cpRt.fanSpeed==0,"fans stopped");
    tticks(40);check(truns==1 && trunPos.x==g_CurrentSetup.pads[237].pos.x && trunPos.z==g_CurrentSetup.pads[237].pos.z,
                     "door never reported open (stub): guard 3 runs to pad 237 after the 4 s timeout");
    {f32 a=s_cpRt.fanAng;s32 w=s_cpRt.animWrites,nchg=0;for(s32 k=0;k<30;k++){s32 l0=s_cpRt.tintL;tticks(1);if(s_cpRt.tintL!=l0)nchg++;}
     check(s_cpRt.fanAng==a && !tsndPlaying && s_cpRt.animWrites-w<=nchg,"stopped fans stay stopped, no hum, no rewrites (except alarm light level changes)");}
    check(s_cpRt.gunState==CP_GUN_ACTIVE,"007 panel alarm also runs the hatch and lowers the gun");
    check(alarmIsActive(),"short alarm still on at ~4.9 s");tticks(20);
    check(!alarmIsActive(),"short alarm over after 5 s");
    tloadRoom93();tticks(1);
    for(s32 i=0;i<CP_NPANELVTX;i++){const u8 *v=tvb+kCpPanelVtx[i].idx*16,*o=kCp93Vtx+kCpPanelVtx[i].idx*16;u8 w[3]={o[12]*2/5,o[13]*2/5,o[14]*2/5};ttint(w,w,s_cpRt.tintL);check(memcmp(v+12,w,3)==0,"panel dark again after a room reload");}
    cpSeqPose(CP_SEQ_END,&P);check(tposeErr(&P)==0,"open hatch re-applied after a room reload (stopped fans: matrix angle kept)");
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
    lightTests();
    wreckTests();
    rangeTests();
    soundTests();
    fanTests();
    ventTests();
    sentryTests();
}

/* ---- v12 lights: carriage beacon (sweeps while the carriage travels) and
 * the red alarm light on room 93's vertex colours (static + moving parts). */
static s32 tisEmitter(s32 g){return g==CP_G_BEACON_LENS||g==CP_G_CARR_BEACON;}
static s32 ttailColourErr(s32 L){s32 o=0;for(s32 i=0;i<CP_NANIMVTX;i++){s32 g=kCpAnimVtx[i].grp;if(tisEmitter(g))continue;u8 w[3];
    ttint(tref+kCpAnimVtx[i].idx*16+12,w,L);if(L==0)memcpy(w,tref+kCpAnimVtx[i].idx*16+12,3);if(memcmp(tvb+kCpAnimVtx[i].idx*16+12,w,3))o++;}return o;}
static s32 tbeaconOffErr(void){s32 o=0;for(s32 i=0;i<CP_NANIMVTX;i++){if(kCpAnimVtx[i].grp!=CP_G_CARR_BEACON)continue;const u8 *r=tref+kCpAnimVtx[i].idx*16,*v=tvb+kCpAnimVtx[i].idx*16;
    for(s32 k=12;k<15;k++)if(v[k]!=(u8)(r[k]*0.15f))o++;}return o;}
/* direction (x,z) of the brightest lens vertex . sweep direction */
static double tbeaconDot(double a){s32 best=-1,bv=-1;for(s32 i=0;i<CP_NANIMVTX;i++){if(kCpAnimVtx[i].grp!=CP_G_CARR_BEACON)continue;
    double dx=kCpAnimVtx[i].fx-kCpCarrBeacon[0],dz=kCpAnimVtx[i].z-kCpCarrBeacon[1];if(dx*dx+dz*dz<0.25)continue;
    s32 v=tvb[kCpAnimVtx[i].idx*16+12];if(v>bv){bv=v;best=i;}}
    if(best<0)return -2;double dx=kCpAnimVtx[best].fx-kCpCarrBeacon[0],dz=kCpAnimVtx[best].z-kCpCarrBeacon[1],r=sqrt(dx*dx+dz*dz);return (dx*cos(a)+dz*sin(a))/r;}

/* ---- v12 wreck: stock effect stand-ins (record what the runtime asks for) */
s_bullet_spark *bullet_spark_create(coord3d *p,s32 type,f32 size,s16 room){tflash++;tfxPos=*p;if(type!=4||room<1||room>=g_MaxNumRooms||size<10||size>30)tfxBad++;return NULL;}
s_moving_bullet_spark *bullet_moving_spark_create(coord3d *p,coord3d *v,s32 type,f32 size,f32 floorY,s16 room){tmspark++;
    if(type!=3||room<1||room>=g_MaxNumRooms||floorY!=0.0f||size<3||size>10||v->y<-0.6f||v->y>2.1f||v->x*v->x+v->z*v->z>3.6f*3.6f||v->x*v->x+v->z*v->z<0.9f||p->x!=tfxPos.x||p->y!=tfxPos.y||p->z!=tfxPos.z)tfxBad++;return NULL;}
void explosionCreateSmoke(coord3d *p,StandTile *stan,s16 type,u8 *rooms,s32 flags){tsmoke++;if(type!=2||!stan||flags)tfxBad++;}
/* = matrixmath.c matrix_4x4_set_rotation_around_y (not linked here) */
static void tRotY(f32 a,Mtxf *m){memset(m,0,sizeof *m);m->m[0][0]=cosf(a);m->m[0][2]=-sinf(a);m->m[1][1]=1;m->m[2][0]=sinf(a);m->m[2][2]=cosf(a);m->m[3][3]=1;}
static void wreckTests(void){
    AutogunRecord *g=s_cpGunRec;ObjectRecord *go=(ObjectRecord *)g;f32 s=padScale;static ObjectRecord other;
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tloadRoom85();tgunInit();g_ClockTimer=1;tbondAt(231);
    alarmActivate();tticks(CP_SEQ_END+5);check(s_cpRt.gunState==CP_GUN_ACTIVE,"v12 wreck: gun active");
    f32 home=tgunprop.pos.y;
    {Mtxf m,m0;tRotY(1.0f,&m);m.m[3][0]=5;m.m[3][1]=6;m.m[3][2]=7;m0=m;
     portControlGunTilt(go,&m);check(memcmp(&m,&m0,sizeof m)==0,"v12 wreck: live gun drawn untouched");}
    g->unk90=1.0f;g->unk9C=2*3.14159265f-0.8f;tflash=tmspark=tsmoke=tfxBad=0;   /* stock keeps angles in [0,2pi): 0.8 rad down */
    double wTgt=cpWreckDroop(1.0f);   /* v12 point 5: droop never above the barrel range */
    double wP0=-0.8<cpGunPitchLimit(1.0f)?-0.8:cpGunPitchLimit(1.0f);
    ((PropDefHeaderRecord *)go)->state|=PROPSTATE_DESTROYED;go->flags|=PROPFLAG_NO_AMMO|PROPFLAG_IS_DRONE_GUN;   /* = stock objExplode + damage code */
    tticks(1);
    check(s_cpRt.wreck && (go->flags2&PROPFLAG2_NOFALL),"v12 wreck: destroyed gun detected, PROPFLAG2_NOFALL set (never falls)");
    {s32 pitchBad=0,kBad=0,mono=0,posBad=0,mtxBad=0;f32 kp=-1;
     for(s32 t=2;t<=200;t++){tticks(1);s32 wt=s_cpRt.wreckTick;
        double wantP=wt<CP_WRECK_PITCH_TICKS?wP0+(wTgt-wP0)*wt/(double)CP_WRECK_PITCH_TICKS:wTgt;
        if(fabs(cpWrapPi(g->unk9C)-wantP)>1e-4 || g->unk9C<0 || g->unk9C>=2*3.14159265f)pitchBad++;
        double u=wt<CP_WRECK_PITCH_TICKS?-1:(wt-CP_WRECK_PITCH_TICKS)/(double)CP_WRECK_TAU,wantK=u<0?0:1-(1+u)*exp(-u);
        if(fabs(s_cpRt.wreckK-wantK)>2e-3||s_cpRt.wreckK>1.0f)kBad++;
        if(s_cpRt.wreckK<kp)mono++;kp=s_cpRt.wreckK;
        if(tgunprop.pos.y!=home||g->unk90!=1.0f)posBad++;
        if(t%9==0){   /* the drawn yaw node: game matrix RotY(yaw+pi/2) at the joint, then the hook */
            Mtxf m;double k=s_cpRt.wreckK,yaw=1.0;tRotY(1.0f+M_PI_2F,&m);m.m[3][0]=5;m.m[3][1]=6;m.m[3][2]=7;
            portControlGunTilt(go,&m);
            /* independent double: Rodrigues nose about a=(cos,0,-sin), then roll about f=(sin,0,cos) */
            double f[3]={sin(yaw),0,cos(yaw)},a[3]={cos(yaw),0,-sin(yaw)};
            for(s32 r=0;r<3;r++){double v[3];Mtxf q;tRotY(1.0f+M_PI_2F,&q);for(s32 c=0;c<3;c++)v[c]=q.m[r][c];
                for(s32 ax=0;ax<2;ax++){double *uu=ax?f:a,th=(ax?CP_WRECK_ROLL:CP_WRECK_NOSE)*k,cc=cos(th),ss=sin(th),d=uu[0]*v[0]+uu[1]*v[1]+uu[2]*v[2];
                    double x[3]={uu[1]*v[2]-uu[2]*v[1],uu[2]*v[0]-uu[0]*v[2],uu[0]*v[1]-uu[1]*v[0]};for(s32 c=0;c<3;c++)v[c]=v[c]*cc+x[c]*ss+uu[c]*d*(1-cc);}
                for(s32 c=0;c<3;c++)if(fabs(m.m[r][c]-v[c])>1e-4){mtxBad++;printf("  mtx r%d c%d %f vs %f k %f\n",r,c,m.m[r][c],v[c],k);}}
            if(m.m[3][0]!=5||m.m[3][1]!=6||m.m[3][2]!=7){mtxBad++;puts("  mtx T");}
            double by=-m.m[0][1];if(by>-sin(CP_WRECK_NOSE*k)*0.98||by<-sin(CP_WRECK_NOSE*k)-1e-4){mtxBad++;printf("  mtx by %f %f\n",by,k);}   /* barrel = model -X: tips down by ~the nose angle (the roll is about the level barrel line) */
            for(s32 r=0;r<3;r++)for(s32 c=0;c<3;c++){double d=0;for(s32 i=0;i<3;i++)d+=m.m[r][i]*m.m[c][i];if(fabs(d-(r==c))>1e-4){mtxBad++;printf("  mtx o %d %d %f\n",r,c,d);}}}}
     check(pitchBad==0,"v12 wreck: barrel settles the short way to the droop (min(-0.35, barrel range)) in 0.2 s, stock [0,2pi) angles");
     check(kBad==0 && mono==0,"v12 wreck: sag = critically damped (1-(1+t/tau)e^-t/tau), monotonic, never past the proven pose");
     check(s_cpRt.wreckK>0.999f,"v12 wreck: fully sagged after 3.3 s");
     check(posBad==0,"v12 wreck: gun stays on the carriage (position, yaw) - no floating, no falling");
     check(mtxBad==0,"v12 wreck: drawn yaw node = independent tilt (barrel 17 deg down, roll 8 deg), rigid, joint fixed");}
    {Mtxf m,m0;tRotY(1.0f,&m);m0=m;portControlGunTilt(&other,&m);check(memcmp(&m,&m0,sizeof m)==0,"v12 wreck: other autoguns drawn untouched");}
    /* effects over the first 20 s and the next 20 s */
    cpRuntimeReset();
    alarm_timer=0;tloadRoom93();tgunInit();alarmActivate();tticks(CP_SEQ_END+5);
    tflash=tmspark=tsmoke=tfxBad=0;((PropDefHeaderRecord *)go)->state|=PROPSTATE_DESTROYED;
    tticks(CP_WRECK_BUSY);
    {s32 f1=tflash,m1=tmspark,s1=tsmoke;
     printf("  wreck first 20 s: %d spark bursts (%d sparks), %d smoke puffs\n",f1,m1,s1);
     check(f1>=13 && f1<=67 && m1>=4*f1 && m1<=7*f1 && s1>=7 && s1<=9,"v12 wreck: busy first 20 s: spark bursts every 0.3-1.5 s (4-7 sparks + flash), smoke every 2.5 s");
     check(fabs(tfxPos.y-(home-CP_WRECK_JOINT_DY*s))<1e-3 && tfxPos.x==tgunprop.pos.x && tfxPos.z==tgunprop.pos.z,"v12 wreck: effects at the torn mount");
     tticks(1200);
     printf("  wreck next 20 s: %d spark bursts, %d smoke puffs\n",tflash-f1,tsmoke-s1);
     check(tflash-f1>=3 && tflash-f1<=11 && tsmoke-s1>=3 && tsmoke-s1<=5,"v12 wreck: then now and then (sparks every 2-6 s, smoke every 5 s)");
     check(tfxBad==0,"v12 wreck: stock spark/flash/smoke types, sizes, speeds, room 93, floor cut-off");
     g_BgRoomInfo[93].room_rendered=0;g_BgRoomInfo[93].room_neighbor_to_rendered=0;s32 f2=tflash,s2=tsmoke;tticks(900);
     check(tflash==f2 && tsmoke==s2,"v12 wreck: no effects spawned while room 93 is not drawn");g_BgRoomInfo[93].room_rendered=1;}
    ((PropDefHeaderRecord *)go)->state&=~PROPSTATE_DESTROYED;go->flags&=~(PROPFLAG_NO_AMMO|PROPFLAG_IS_DRONE_GUN);go->flags2&=~PROPFLAG2_NOFALL;
    alarm_timer=0;g_ClockTimer=0;cpRuntimeReset();
    check(!s_cpRt.wreck,"v12 wreck: state cleared on level reset");
    puts("PASS v12 wreck: destroyed roof gun stays on the carriage, sags crooked (proven pose), sparks and smokes at the mount");
}

/* ---- v12 point 5: barrel range ------------------------------------------ */
#define TPI 3.14159265358979
static f32 tnanf(void){volatile f32 z=0.0f;return z/z;}
static double tlimRef(double yaw){   /* independent: table node min of [i, i+1] deg */
    double d=fmod(yaw*180.0/TPI,360.0);if(d<0)d+=360.0;s32 i=(s32)d;if(i>359)i=0;
    double a=kCpGunPitchMax[i],b=kCpGunPitchMax[(i+1)%360];return a<b?a:b;}
static double twrap(double a){while(a>TPI)a-=2*TPI;while(a<=-TPI)a+=2*TPI;return a;}
static void rangeTests(void){
    AutogunRecord *g=s_cpGunRec;ObjectRecord *go=(ObjectRecord *)g;f32 s=padScale;static ObjectRecord other;
    const double TAU=2*TPI;
    /* table */
    {s32 bad=0,n=0;double mn=9;for(s32 i=0;i<360;i++){double v=kCpGunPitchMax[i];if(v>0.5+1e-6||v<-TPI/2-1e-6)bad++;if(v<0.5-1e-6)n++;if(v<mn)mn=v;}
     check(bad==0,"v12 range: table within [-pi/2, 0.5]");
     {s32 wb=0,wl=0;for(s32 i=0;i<360;i++){double m=fmin(CP_WRECK_PITCH,fmin(kCpGunPitchMax[i],kCpGunPitchMax[(i+1)%360]));if(kCpWreckDroop[i]>m+1e-6||kCpWreckDroop[i]<-TPI/2-1e-6)wb++;if(kCpWreckDroop[i]<m-1e-6)wl++;}
      check(wb==0,"v12 range: wreck droop <= min(-0.35, limit) for every yaw");printf("PASS v12 wreck droop table: -0.35 or the limit; %d deg of yaw lower still for the sag\n",wl);}
     printf("PASS v12 range table: %d of 360 deg of yaw limited, strictest %.2f rad (%.0f deg down)\n",n,mn,-mn*180/TPI);
     s32 lb=0;for(double y=-20;y<20;y+=0.000731){double r=tlimRef(y),l=cpGunPitchLimit((f32)y);if(fabs(r-l)>1e-6 && fabs(fmod(fabs(y)*180/TPI,1.0))>1e-4)lb++;}
     check(lb==0,"v12 range: limit = min(node i, node i+1), any yaw incl. negative / > 2pi");
     check(cpGunPitchLimit(tnanf())<=mn+1e-6 && cpGunPitchLimit(1e9f)<=mn+1e-6,"v12 range: NaN / huge yaw -> strictest limit");}
    room_data_float1=1.0f/padScale;memset(tpb,0,sizeof tpb);go->flags&=~PROPFLAG_INMOTION;
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tloadRoom85();tgunInit();
    g->aimdist=2000.0f;g->rot_related=219.25f*3.14159265f/180;g->unk88=4*3.14159265f;g->unk8C=-4*3.14159265f;g->unk98=0;
    s_cpDoorRec->frac=0;tdoorprop.pos.x=kCpDoorPos[0]*s;tdoorprop.pos.z=kCpDoorPos[2]*s;tbox(0,-1405,-1292,140,147,0,151);
    g_ClockTimer=1;tbondAt(231);tticks(2);
    /* stowed: hook does nothing */
    {g->unk90=0;g->unk9C=0.3f;portControlGunAim(go);check(g->unk9C==0.3f,"v12 range: stowed gun untouched");}
    alarmActivate();tticks(CP_SEQ_END+5);check(s_cpRt.gunState==CP_GUN_ACTIVE,"v12 range: gun active");
    {g->unk90=0;g->unk9C=0.3f;g->unkA0=0.02f;portControlGunAim(&other);check(g->unk9C==0.3f && g->unkA0==0.02f,"v12 range: other autoguns untouched");}
    /* every yaw (0.03 deg steps) x stock-convention pitches: clamped exactly to the limit, below it untouched */
    {static const double P[]={0.0,0.3,0.5,TAU-0.1,TAU-0.4,TAU-0.7,TAU-0.9,TAU-1.2,TAU-1.5,3*TPI/2};s32 bad=0,clamped=0,kept=0,n=0;
     for(double y=0;y<TAU;y+=0.0005)for(u32 k=0;k<sizeof P/sizeof P[0];k++){f32 p0=(f32)P[k],v0=0.02f;g->unk90=(f32)y;g->unk9C=p0;g->unkA0=v0;portControlGunAim(go);n++;
        double lim=tlimRef(y),w=twrap(g->unk9C);
        if(w>lim+1e-5 || g->unk9C<0 || g->unk9C>=TAU)bad++;
        if(twrap(p0)<=lim+1e-6){if(g->unk9C!=p0 || g->unkA0!=v0)bad++;else kept++;}
        else{if(fabs(w-lim)>1e-5 || g->unkA0!=0)bad++;else clamped++;}}
     printf("PASS v12 range hook: %d poses (every 0.03 deg of yaw x 10 pitches): %d clamped to the limit (pitch speed stopped), %d untouched\n",n,clamped,kept);
     check(bad==0,"v12 range: hook clamps exactly, leaves legal poses bit-identical");}
    /* stock-like turn: from the rest pose (SW, level) round through north to the NE corner and back */
    {s32 bad=0,held=0;f32 yaw=g->rot_related,pt=0;g->unk90=yaw;g->unk9C=0;g->unkA0=0;
     for(s32 t=0;t<600;t++){f32 ty=t<300?0.6f:g->rot_related,dy=(f32)twrap(ty-g->unk90);g->unk90=(f32)fmod(g->unk90+(dy>0.03f?0.03f:dy<-0.03f?-0.03f:dy)+TAU,TAU);
        f32 dp=(f32)twrap(pt-g->unk9C);g->unk9C=(f32)fmod(g->unk9C+(dp>0.02f?0.02f:dp<-0.02f?-0.02f:dp)+TAU,TAU);g->unkA0=dp>0?0.02f:-0.02f;
        portControlGunAim(go);if(twrap(g->unk9C)>tlimRef(g->unk90)+1e-5)bad++;if(twrap(g->unk9C)<-0.05)held++;}
     check(bad==0 && held>50 && fabs(twrap(g->unk9C))<1e-4,"v12 range: turning round past the walls, the barrel dips under the limit and comes back level");
     printf("PASS v12 range turn: rest (SW) -> NE corner -> rest, %d ticks held down by the walls, level again at rest\n",held);}
    /* coverage: every floor spot, v11 (no range) vs v12 */
    for(s32 pose=0;pose<2;pose++){f32 eye=pose?60:160;s32 n=0,v11=0,v12=0,lost=0,bad=0;
        for(f32 x=-1490;x<=-1160;x+=6)for(f32 z=146;z<=455;z+=6){if(!tbondXZ(x,z,93,eye))continue;n++;
            s_cpRt.rangeOff=1;g_GlobalTimer+=CP_SIGHT_TICKS;s32 a=tgunSees(&tbond,1,NULL);
            s_cpRt.rangeOff=0;g_GlobalTimer+=CP_SIGHT_TICKS;s32 b=tgunSees(&tbond,1,NULL);v11+=a;v12+=b;
            if(a&&!b){if(lost<6){coord3d rp=go->runtime_pos;double dx=tbond.pos.x-rp.x,dyy=tbond.pos.y-rp.y-CP_SIGHT_CHEST_DY,dz=tbond.pos.z-rp.z,yy=atan2(dx,dz);
                printf("  v12 lost (%.0f %.0f): needs pitch %.2f at yaw %.0f deg, limit %.2f\n",x,z,atan2(dyy,sqrt(dx*dx+dz*dz)),fmod(yy*180/TPI+360,360),tlimRef(yy));}lost++;}
            if(b&&!a)bad++;}
        printf("PASS v12 range coverage room 93 (%s): %d spots, v11 sees %d, v12 sees %d (lost %d)\n",pose?"crouched":"standing",n,v11,v12,lost);
        check(bad==0,"v12 range: never sees more than v11");check(lost*100<=n,"v12 range: at most 1% of the floor lost");}
    {s32 n=0,v11=0,v12=0;s_cpDoorRec->frac=1.0f;tbox(0,-1405,-1292,140,147,151,302);
     for(f32 x=-1500;x<=-1200;x+=8)for(f32 z=-40;z<=138;z+=8)if(tbondXZ(x,z,85,160)){n++;
        s_cpRt.rangeOff=1;g_GlobalTimer+=CP_SIGHT_TICKS;v11+=tgunSees(&tbond,1,NULL);s_cpRt.rangeOff=0;g_GlobalTimer+=CP_SIGHT_TICKS;v12+=tgunSees(&tbond,1,NULL);}
     printf("PASS v12 range coverage room 85 (door open): %d spots, v11 sees %d, v12 sees %d\n",n,v11,v12);
     s_cpDoorRec->frac=0;tbox(0,-1405,-1292,140,147,0,151);}
    /* named former blind spots (v10) stay seen */
    {static const f32 spots[][2]={{-1214,440},{-1180,404},{-1185,375},{-1175,440},{-1240,430},{-1200,420}};s32 ok=0,n=0;
     for(u32 i=0;i<sizeof spots/sizeof spots[0];i++)for(s32 pose=0;pose<2;pose++){if(!tbondXZ(spots[i][0],spots[i][1],93,pose?60:160))continue;n++;g_GlobalTimer+=CP_SIGHT_TICKS;ok+=tgunSees(&tbond,1,NULL);}
     check(ok==n,"v12 range: the v10 named spots (N, E, SE, NE corner) are still seen");printf("PASS v12 range: v10 named spots %d/%d still seen\n",ok,n);}
    /* destroyed under the limit, both ways round */
    {g->unk90=0.6f;g->unk9C=(f32)(TAU+tlimRef(0.6));((PropDefHeaderRecord *)go)->state|=PROPSTATE_DESTROYED;s32 bad=0;
     for(s32 t=0;t<300;t++){tticks(1);if(twrap(g->unk9C)>tlimRef(0.6)+1e-5)bad++;}
     check(bad==0 && fabs(twrap(g->unk9C)-cpWreckDroop(0.6f))<1e-4,"v12 range: destroyed facing the NE wall: droop stays under the limit");
     ((PropDefHeaderRecord *)go)->state&=~PROPSTATE_DESTROYED;go->flags2&=~PROPFLAG2_NOFALL;}
    alarm_timer=0;g_ClockTimer=0;cpRuntimeReset();
    puts("PASS v12 range: roof gun barrel held clear of walls/shaft/mechanism at every yaw; sight = aim = shot line");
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
static void lightTests(void){
    g_ClockTimer=1;alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tloadRoom85();tgunInit();tbondAt(231);
    check(tgrpCount(CP_G_CARR_BEACON)>=24,"v12 beacon lens vertices in the moving tail");
    tticks(20);
    check(s_cpRt.tintL==0 && tstaticColourErr(0,1)==0 && ttailColourErr(0)==0 && tbeaconOffErr()==0,"v12 light: no alarm: generated colours, beacon dark");
    alarmActivate();
    {s32 lmin=99,lmax=0,stepBad=0,colBad=0,tailBad=0,bOn=0,bOff=0,bBad=0,swings=0,dir=1,ext=0;double worstDot=1;
     for(s32 t=1;t<=600;t++){s32 l0=s_cpRt.tintL,L;tticks(1);L=s_cpRt.tintL;
        if(L-l0>CP_TINT_RATE||l0-L>CP_TINT_RATE)stepBad++;
        if(t>40){if(L<lmin)lmin=L;if(L>lmax)lmax=L;}
        /* swings of >= 8 levels (hysteresis): a flash = one up + one down */
        if(t==1)ext=L; else if(dir>0 && L>ext)ext=L; else if(dir<0 && L<ext)ext=L;
        if(dir>0 && ext-L>=8){swings++;dir=-1;ext=L;} else if(dir<0 && L-ext>=8){swings++;dir=1;ext=L;}
        if(t%7==0){if(tstaticColourErr(L,1))colBad++;if(ttailColourErr(L))tailBad++;}
        s32 st=s_cpRt.seqTick,lift=s_cpRt.seqState==CP_SEQ_RUNNING && st>=kCpSeq[3][0] && st<kCpSeq[3][1];
        if(lift){double d=tbeaconDot((st-kCpSeq[3][0])*(double)CP_BEACON_RAD_PER_TICK);if(d<worstDot)worstDot=d;bOn++;}
        else{if(tbeaconOffErr())bBad++;bOff++;}}
     check(stepBad==0,"v12 red light: level changes <= CP_TINT_RATE per tick (fades, no hard cuts)");
     check(lmax==CP_TINT_MAX && lmin>=CP_TINT_MAX*4/10,"v12 red light: swells 55..100 % (flicker dips <= 8 %), never off during the alarm");
     printf("  red light: level %d..%d of %d over 10 s, %d swings >= 8 levels (%.2f flashes/s)\n",lmin,lmax,CP_TINT_MAX,swings,swings/2/10.0);
     check(swings/2<=12,"v12 red light: <= 1.2 bright/dark cycles per second (far below the 3 Hz flash limit)");
     check(colBad==0,"v12 red light: every static room-93 vertex colour = spec tint of its generated colour");
     check(tailBad==0,"v12 red light: moving parts tinted the same (emitters excluded)");
     printf("  carriage beacon: on %d ticks (lift travel), off %d; brightest lens vertex within acos(%.3f) of the sweep\n",bOn,bOff,worstDot);
     check(bOn==kCpSeq[3][1]-kCpSeq[3][0] && bBad==0,"v12 beacon: on exactly while the carriage travels, dark amber otherwise");
     check(worstDot>=0.9,"v12 beacon: bright sector follows the 1.5 rev/s sweep");}
    {u8 *old=tvb;tloadRoom93();check(tvb!=old,"new buffer");tticks(1);
     check(tstaticColourErr(s_cpRt.tintL,1)==0 && ttailColourErr(s_cpRt.tintL)==0,"v12 red light re-applied after a room reload mid-alarm");}
    alarm_timer=0;tticks(CP_TINT_MAX/CP_TINT_RATE+2);
    {s32 o=0;for(u32 v=0;v<CP_ANIM_V0;v++)if(memcmp(tvb+v*16,tref+v*16,16))o++;
     check(s_cpRt.tintL==0 && o==0 && ttailColourErr(0)==0 && tbeaconOffErr()==0,"v12 alarm over: light fades out, every room-93 vertex colour restored byte-exact");}
    {s32 w=s_cpRt.lightWrites;tticks(30);check(s_cpRt.lightWrites==w,"v12: no colour writes once restored");}
    /* 007 panel shot under the alarm: dimmed lamps tinted too, restored to dimmed */
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_007;tloadRoom93();tgunInit();tbondAt(231);tticks(5);
    {f32 s=get_room_data_float2();coord3d panel={.x=(kCpPanelBox[0]+kCpPanelBox[1])/2*s,.y=(kCpPanelBox[2]+kCpPanelBox[3])/2*s,.z=(kCpPanelBox[4]+kCpPanelBox[5])/2*s};
     for(s32 h=0;h<CP_VENT_HITS;h++){portControlBgHit(&panel,0x173,93);tticks(1);}}
    tticks(60);check(!s_cpRt.ventOn && s_cpRt.tintL>0 && tstaticColourErr(s_cpRt.tintL,0)==0,"v12 007 panel shot: dark panel lamps under the red light");
    tticks(400);check(!alarmIsActive() && s_cpRt.tintL==0 && tstaticColourErr(0,0)==0,"v12 short alarm over: red gone, panel lamps stay dark");
    /* fail closed: a static vertex that is not ours stops the light, no writes */
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tgunInit();tticks(2);
    {s16 *ob=(s16 *)(tvb+100*16);ob[0]+=7;alarmActivate();s32 w=s_cpRt.lightWrites;tticks(30);
     check(s_cpRt.lightBad && s_cpRt.lightWrites==w && s_cpRt.tintL==0,"v12 light: foreign static vertex -> red light off, no colour writes");ob[0]-=7;}
    alarm_timer=0;g_ClockTimer=0;cpRuntimeReset();
    puts("PASS v12 lights: carriage beacon sweeps while travelling; red alarm light swells, re-applied on reload, restored exactly, fail-closed");
}
/* ---- control_v14: fan matrix tail + room 93 vertex snapshot ------------- */
/* gfx_pc.cpp gfx_sp_matrix decode (fixed point), double */
static void tmtxDecode(const u32 *w,double m[4][4]){
    for(s32 i=0;i<4;i++)for(s32 j=0;j<4;j+=2){s32 ip=(s32)w[i*2+j/2];u32 fp=w[8+i*2+j/2];
        m[i][j]=(double)(s32)(((u32)ip&0xffff0000u)|(fp>>16))/65536.0;m[i][j+1]=(double)(s32)(((u32)ip<<16)|(fp&0xffffu))/65536.0;}}
static s8 tfanPart[CP_FAN_NVTX];
/* which matrix (part 0..3) draws each fan vertex: walk the tail copy in a slot */
static s32 tfanParts(const u8 *slot){s32 part=-1,mt=0;memset(tfanPart,-1,sizeof tfanPart);
    const Gfx *g=(const Gfx *)(slot+CP_FAN_TAIL_OFF);
    for(s32 c=0;c<CP_FAN_TAIL_CAP/8;c++){u32 w0=g[c].words.w0,w1=g[c].words.w1,op=w0>>24;
        if(op==0xb8)return mt;
        if(op==0x01){part=(s32)((w1&0xffffff)-CP_FAN_MTX_OFF)/64;mt++;}
        else if(op==0xbd)part=-1;
        else if(op==0x04){u32 n=((w0>>20)&15)+1,v0=((w1&0xffffff)-CP_FAN_VTX_OFF)/16;for(u32 i=0;i<n;i++){if(tfanPart[v0+i]>=0&&tfanPart[v0+i]!=part)return -1;tfanPart[v0+i]=(s8)part;}}}
    return -1;}
/* room-local position of fan vertex v as the renderer computes it (matrix from the slot) */
static void tfanPos(const u8 *slot,s32 v,double out[3]){double m[4][4];const s16 *ob=(const s16 *)(slot+CP_FAN_VTX_OFF+v*16);
    tmtxDecode((const u32 *)(slot+CP_FAN_MTX_OFF+tfanPart[v]*64),m);
    for(s32 k=0;k<3;k++)out[k]=ob[0]*m[0][k]+ob[1]*m[1][k]+ob[2]*m[2][k]+m[3][k];}
/* the exact intended position: rest (tail units / K + centre), rotor parts turned by deg about the fan axis */
static void tfanWant(s32 v,double deg,double out[3]){const u8 *src=kCpFanVtx+v*16;s32 p=tfanPart[v];const f32 *c=kCpFanCentre[p>>1];
    double x=(s16)((src[0]<<8)|src[1])/(double)CP_FAN_K,y=(s16)((src[2]<<8)|src[3])/(double)CP_FAN_K,z=(s16)((src[4]<<8)|src[5])/(double)CP_FAN_K;
    if(p&1){double a=deg*3.14159265358979/180,ca=cos(a),sa=sin(a),xx=x*ca-y*sa;y=x*sa+y*ca;x=xx;}
    out[0]=x+c[0];out[1]=y+c[1];out[2]=z+c[2];}
static void fanTests(void){
    u8 *slot,*slot2;s32 nr[4]={0,0,0,0};FILE *csv=NULL;const char *cp=getenv("TFAN_CSV");
    alarm_timer=0;cpRuntimeReset();tdiff=DIFFICULTY_AGENT;tloadRoom93();tgunInit();tbondAt(231);g_ClockTimer=1;tasync=0;tdeltaSet=0;
    check(s_cpSnapOk==1 && s_cpSnap[0],"v13: snapshot ring allocated when room 93 went live");
    /* hook contract */
    check(portControlVtxSeg(85,tvb)==tvb && portControlVtxSeg(93,NULL)==NULL,"v13 hook: other rooms / no buffer untouched");
    tstage=LEVELID_TRAIN;s_cpLive=0;check(portControlVtxSeg(93,tvb)==tvb,"v13 hook: not live -> live buffer");s_cpLive=1;tstage=LEVELID_CONTROL;
    tticks(1);slot=portControlVtxSeg(93,tvb);
    check(slot && slot!=tvb && memcmp(slot,tvb,CP_FAN_VTX_OFF)==0,"v13 snapshot: room vertices = live buffer");
    check(s_cpTail.ok && memcmp(slot+CP_FAN_TAIL_OFF,tgdl+CP_FAN_DL_MAIN_BYTES/8,s_cpTail.n*8)==0 && s_cpTail.n*8==(s32)sizeof kCp93Dl-CP_FAN_DL_MAIN_BYTES,"v13 snapshot: tail copy = the list's tail after its G_ENDDL");
    check(tfanParts(slot)==4,"v13 tail: 4 matrices, every fan vertex drawn by exactly one");
    for(s32 v=0;v<CP_FAN_NVTX;v++){check(tfanPart[v]>=0,"v13 tail: every fan vertex is loaded");nr[(s32)tfanPart[v]]++;}
    printf("  fan tail vertices: fan0 static %d rotor %d, fan1 static %d rotor %d; %d triangles\n",nr[0],nr[1],nr[2],nr[3],CP_FAN_TAIL_TRIS);
    /* rigid, wobble-free rotation: every frame, every vertex where the exact rotation puts it */
    {double worstRot=0,worstStat=0,worstR=0,worstZ=0,v12Round=0,cdev=0,c0r=-1;s32 frames=0;
     if(cp)csv=fopen(cp,"w");
     if(csv)fprintf(csv,"frame,angle_deg,step_deg,rotor_max_err,radius_max_dev,centroid_r_fan0,v12_round_err\n");
     /* 144 Hz: lv.c field accumulator -> g_ClockTimer 1,0,1,0,0,... and a 0.41667-field delta every tick */
     double acc=0;f32 prev=s_cpRt.fanAng;double stepMin=1e9,stepMax=-1;
     tdeltaSet=1;
     /* centroid over the unique rotor points (batches repeat shared vertices) */
     static u8 tuniq[CP_FAN_NVTX];
     for(s32 v=0;v<CP_FAN_NVTX;v++){tuniq[v]=tfanPart[v]==1;for(s32 u=0;u<v && tuniq[v];u++)if(tfanPart[u]==1 && tuniq[u] && memcmp(kCpFanVtx+u*16,kCpFanVtx+v*16,6)==0)tuniq[v]=0;}
     for(s32 f=0;f<1440;f++){
        acc+=60.0/144.0;g_ClockTimer=(s32)acc;acc-=g_ClockTimer;g_GlobalTimerDelta=60.0f/144.0f;
        tticks(1);slot=portControlVtxSeg(93,tvb);frames++;
        double ang=s_cpRt.fanAng,step=ang-prev;if(step<-180)step+=360;prev=s_cpRt.fanAng;
        if(f>0){if(step<stepMin)stepMin=step;if(step>stepMax)stepMax=step;}
        double fe=0,fr=0,cx=0,cy=0;s32 nc=0;
        for(s32 v=0;v<CP_FAN_NVTX;v++){double got[3],want[3];s32 p=tfanPart[v];
            tfanPos(slot,v,got);tfanWant(v,(p>>1)?ang+CP_FAN_PHASE:ang,want);
            double e=sqrt((got[0]-want[0])*(got[0]-want[0])+(got[1]-want[1])*(got[1]-want[1])+(got[2]-want[2])*(got[2]-want[2]));
            const f32 *c=kCpFanCentre[p>>1];
            if(p&1){if(e>worstRot)worstRot=e;if(e>fe)fe=e;
                double r1=sqrt((got[0]-c[0])*(got[0]-c[0])+(got[1]-c[1])*(got[1]-c[1])),r0=sqrt((want[0]-c[0])*(want[0]-c[0])+(want[1]-c[1])*(want[1]-c[1]));
                if(fabs(r1-r0)>worstR)worstR=fabs(r1-r0);if(fabs(r1-r0)>fr)fr=fabs(r1-r0);if(fabs(got[2]-want[2])>worstZ)worstZ=fabs(got[2]-want[2]);
                /* what v9..v12 did: the same rotated point rounded to whole units */
                {double rx=want[0]-(s32)(want[0]>=0?want[0]+0.5:want[0]-0.5),ry=want[1]-(s32)(want[1]>=0?want[1]+0.5:want[1]-0.5),re=sqrt(rx*rx+ry*ry);if(re>v12Round)v12Round=re;}
                if(p==1 && tuniq[v]){cx+=got[0]-c[0];cy+=got[1]-c[1];nc++;}}
            else if(e>worstStat)worstStat=e;}
        double cr=sqrt(cx*cx+cy*cy)/nc;if(c0r<0)c0r=cr;if(fabs(cr-c0r)>cdev)cdev=fabs(cr-c0r);
        if(csv)fprintf(csv,"%d,%.5f,%.5f,%.6f,%.6f,%.6f,%.4f\n",f,ang,f?step:0.0,fe,fr,cr,v12Round);}
     if(csv)fclose(csv);
     tdeltaSet=0;g_ClockTimer=1;
     check(worstRot<0.05 && worstR<0.05 && worstZ<0.05,"v13 rotors: every vertex within 0.05 units of the exact rigid rotation, every frame (radius and depth constant)");
     check(worstStat<0.05,"v13 static fan parts: where authored (1/16 unit vertices), every frame");
     printf("  rotor centroid: %.5f from the axis, drift %.6f\n",c0r,cdev);check(cdev<0.005 && c0r<0.05,"v13 rotors: vertex centroid sits on the axis and does not drift (no wobble)");
     check(stepMin>0.6943 && stepMax<0.6946,"v13 144 Hz: the rotor turns the same 0.694 deg on every tick (no 60 Hz field stepping)");
     printf("PASS v13 fans: %d frames at 144 Hz, rotor error max %.4f (radius %.4f, depth %.4f), static %.4f, centroid on axis %.4f (drift %.5f), step %.4f..%.4f deg; v9..v12 whole-unit rounding would be up to %.3f units\n",
            frames,worstRot,worstR,worstZ,worstStat,c0r,cdev,stepMin,stepMax,v12Round);}
    /* paused / controls locked: no motion; 60 Hz: 1.667 deg per field */
    {f32 a=s_cpRt.fanAng;g_ClockTimer=0;tticks(30);check(s_cpRt.fanAng==a,"v13 paused: fans hold");tlocked=1;g_ClockTimer=1;tticks(10);tlocked=0;check(s_cpRt.fanAng==a,"v13 controls locked: fans hold");
     g_ClockTimer=1;tticks(1);check(cpAbs(s_cpRt.fanAng-a-CP_FAN_DPS/60.0f)<1e-3f || cpAbs(s_cpRt.fanAng+360.0f-a-CP_FAN_DPS/60.0f)<1e-3f,"v13 60 Hz: one field = 1.667 deg");}
    /* render thread on: ring keyed by the submit count; a frame in flight keeps its slot and its matrices */
    {u8 *s5,*s6,*s7,*s9;u32 m5[16];s32 r;tasync=1;tsubmit=5;
     s5=portControlVtxSeg(93,tvb);memcpy(m5,s5+CP_FAN_MTX_OFF+64,64);r=s_cpFan.refreshes;
     check(portControlVtxSeg(93,tvb)==s5 && s_cpFan.refreshes==r,"v13 ring: same frame, same slot, no second copy");
     tticks(1);tsubmit=6;s6=portControlVtxSeg(93,tvb);tticks(1);tsubmit=7;s7=portControlVtxSeg(93,tvb);
     check(s5!=s6 && s6!=s7 && s5!=s7,"v13 ring: consecutive frames in different slots");
     check(memcmp(s5+CP_FAN_MTX_OFF+64,m5,64)==0 && memcmp(s6+CP_FAN_MTX_OFF+64,m5,64)!=0,"v13 ring: building the next frames leaves the in-flight frame's rotor matrix alone");
     tsubmit=9;s9=portControlVtxSeg(93,tvb);check(s9==s5,"v13 ring: slot reused after CP_SNAP_N frames");
     tasync=0;}
    /* red alarm light reaches the fans too */
    {s32 L0=s_cpRt.tintL,bad=0;s_cpRt.tintL=24;slot=portControlVtxSeg(93,tvb);
     for(s32 v=0;v<CP_FAN_NVTX;v++){u8 w[3];ttint(kCpFanVtx+v*16+12,w,24);if(memcmp(slot+CP_FAN_VTX_OFF+v*16+12,w,3))bad++;}
     check(bad==0,"v13: fan vertex colours follow the red alarm light (same integer tint)");
     s_cpRt.tintL=0;slot=portControlVtxSeg(93,tvb);bad=0;for(s32 v=0;v<CP_FAN_NVTX;v++)if(memcmp(slot+CP_FAN_VTX_OFF+v*16+12,kCpFanVtx+v*16+12,4))bad++;
     check(bad==0,"v13: fan colours restored byte-exact after the alarm");s_cpRt.tintL=L0;}
    /* panel shot (007): rotors spin down and stop, matrices follow */
    {g_ClockTimer=1;s_cpRt.ventOn=0;tticks(200);check(s_cpRt.fanSpeed==0,"v13: spun down");f32 a=s_cpRt.fanAng;slot=portControlVtxSeg(93,tvb);slot2=portControlVtxSeg(93,tvb);
     check(memcmp(slot+CP_FAN_MTX_OFF,slot2+CP_FAN_MTX_OFF,256)==0 && s_cpFan.lastAng[0]==a,"v13: stopped rotors keep their angle");s_cpRt.ventOn=1;}
    /* fail closed */
    puts("EXPECTED-ERRORS-BEGIN");
    {s32 tb=s_cpFan.tailBad;u32 keep=tgdl[CP_FAN_DL_MAIN_BYTES/8+0].words.w1;tgdl[CP_FAN_DL_MAIN_BYTES/8].words.w1+=64;s_cpTail.list=NULL;slot=portControlVtxSeg(93,tvb);
     check(((u32 *)(slot+CP_FAN_TAIL_OFF))[0]==0xb8000000u && s_cpFan.tailBad==tb+1,"v13: foreign tail (wrong matrix) -> G_ENDDL, fans not drawn, room still drawn");
     tgdl[CP_FAN_DL_MAIN_BYTES/8].words.w1=keep;s_cpTail.list=NULL;slot=portControlVtxSeg(93,tvb);check(((u32 *)(slot+CP_FAN_TAIL_OFF))[0]!=0xb8000000u,"v13: tail back once the list is ours again");}
    {Gfx keep=tgdl[CP_FAN_DL_MAIN_BYTES/8-2];tgdl[CP_FAN_DL_MAIN_BYTES/8-2].words.w1=0x0e000000u;s_cpTail.list=NULL;slot=portControlVtxSeg(93,tvb);
     check(((u32 *)(slot+CP_FAN_TAIL_OFF))[0]==0xb8000000u,"v13: room list without our G_DL -> no tail");tgdl[CP_FAN_DL_MAIN_BYTES/8-2]=keep;s_cpTail.list=NULL;}
    {s32 ok=s_cpSnapOk,sz=0;u8 *buf=malloc(sizeof kCp93Dl);s_cpSnapOk=0;
     check(portControlRoomData(93,1,buf,sizeof kCp93Dl,&sz)==1 && buf[CP_FAN_DL_MAIN_BYTES-16]==0xe7 && buf[CP_FAN_DL_MAIN_BYTES-8]==0xb8,"v13: no snapshot memory -> served list without the tail branch");
     check(portControlVtxSeg(93,tvb)==tvb,"v13: no snapshot memory -> live vertices");
     s_cpSnapOk=ok;check(portControlRoomData(93,1,buf,sizeof kCp93Dl,&sz)==1 && buf[CP_FAN_DL_MAIN_BYTES-16]==0x06,"v13: with snapshots the branch is served");free(buf);}
    puts("EXPECTED-ERRORS-END");
    check(tstaticTouched()==0,"v13: room 93 static vertices untouched by the fan path");
    alarm_timer=0;g_ClockTimer=0;cpRuntimeReset();
    puts("PASS v13 fan matrix tail: snapshot ring (render thread), red light, spin-down, fail-closed");
}
/* ---- v14 Part A: "destroy air ventilation units" (007) ---- */
struct objective_entry *objective_ptrs[OBJECTIVES_MAX];
static s32 tobjStatus(void){s32 st=-1;for(s32 n=0;n<OBJECTIVES_MAX;n++)objective_ptrs[n]=NULL;objective_ptrs[3]=s_cpObjRec;
    check(portControlObjectiveStatus(3,&st)==1,"objective status handled for our record");
    {s32 x=-1;check(portControlObjectiveStatus(2,&x)==0,"other objective slots: stock");}
    return st;}
static void tventStage(DIFFICULTY d){alarm_timer=0;cpRuntimeReset();tdiff=d;tloadRoom93();tgunInit();tbondAt(231);g_ClockTimer=1;
    tplayer.bonddead=0;tlocked=0;g_CameraMode=CAMERAMODE_FP;display_upper_text_window=0;ttopN=0;tdmg=0;tdmgN=0;tticks(2);}
static void tventHit(const coord3d *p,s32 tex,s32 room,s32 n){for(s32 i=0;i<n;i++){portControlBgHit((coord3d *)p,tex,room);display_upper_text_window=0;tticks(1);}}
static s32 tlatin1Ok(const char *t){for(const unsigned char *p=(const unsigned char *)t;*p;p++)if(*p!='\n' && (*p<0x20 || (*p>=0x7f && *p<0xa0)))return 0;return 1;}
static void ventTests(void){
    f32 s=padScale; coord3d panel={.x=(kCpPanelBox[0]+kCpPanelBox[1])/2*s,.y=(kCpPanelBox[2]+kCpPanelBox[3])/2*s,.z=(kCpPanelBox[4]+kCpPanelBox[5])/2*s};
    /* stage table: monotonic, last unit always critical, t=5: one stage per unit */
    for(s32 t=1;t<=CP_VENT_PLANNED;t++){s32 prev=0;for(s32 d=1;d<=t;d++){s32 st=cpVentStage(d,t);
        check(st>=1 && st<=5 && st>=prev && (d==t)==(st==5),"warning stage: 1..5, rising, 5 only for the last unit");
        if(t==5)check(st==d,"5 units: stages 1,2,3,4,5");prev=st;}}
    check(cpVentStage(0,5)==0 && cpVentStage(1,0)==0,"no stage before a unit dies / without a target");
    /* texts: 5 warnings + 2 air texts, EN/DE, <= 150 bytes, Latin-1, DE in the Sie form */
    check(CP_MSG_N==7,"7 top texts (5 warnings + one-minute + air out)");
    for(s32 m=0;m<CP_MSG_N;m++)for(s32 l=0;l<2;l++){const char *t=kCpVentMsg[m][l];size_t n=strlen(t);
        check(n>0 && n<=150 && t[n-1]=='\n' && tlatin1Ok(t),"top text <= 150 bytes, Latin-1, newline-terminated");
        if(l){check(!strstr(t," du ") && !strstr(t,"Du ") && !strstr(t," dich") && !strstr(t," dein") && !strstr(t,"Dein"),"German texts: Sie form, never du");}
        printf("PASS text %d %s (%2zu bytes): %s",m,l?"DE":"EN",n,t);}
    check(strstr(kCpVentMsg[CP_MSG_AIR_OUT][1],"Begeben Sie sich")!=NULL,"German imperative in the Sie form");
    check(!strcmp(portControlLang(CP_OBJ_TEXT),"destroy air ventilation units\n") && portControlLang(CP_OBJ_TEXT-1)==NULL && portControlLang(CP_OBJ_TEXT+2)!=NULL && !strncmp(portControlLang(CP_OBJ_TEXT+2),"Boris: ",7) && portControlLang(CP_OBJ_TEXT+3)==NULL,"objective text EN (Larec.45), Larec.47 = v16 Boris line, other slots stock");
    check(CP_NAT_AIR_TEXT==CP_OBJ_TEXT+1 && !strncmp(portControlLang(CP_NAT_AIR_TEXT),"Natalya: ",9),"v16: Natalya air-out line EN (Larec.46)");
    puts("PASS v14 warning stages and texts");
    /* Agent: v8 behaviour, nothing counts */
    tventStage(DIFFICULTY_AGENT);tventHit(&panel,0x173,93,10);
    check(s_cpRt.ventHitsTotal==0 && s_cpRt.ventDead==0 && s_cpRt.airState==0 && s_cpRt.ventOn && s_cpRt.panelShot && ttopN==0,"Agent: panel hits keep the v8 behaviour (no unit destroyed, no texts, no air shortage)");
    tticks(CP_AIR_DELAY+600);check(tdmgN==0,"Agent: never an air drain");
    tventStage(DIFFICULTY_00);tventHit(&panel,0x173,93,10);check(s_cpRt.ventDead==0 && tdmgN==0,"00 Agent: same");
    puts("PASS v14 Agent/00 Agent: v8 panel behaviour, no objective effects");
    /* 007, the live table (1 unit): 6 hits, critical text, objective complete, air after 2 min */
    tventStage(DIFFICULTY_007);tlangDe=0;
    check(tobjStatus()==OBJECTIVESTATUS_INCOMPLETE,"objective incomplete at start");
    check(s_cpRt.ventLive==0 || s_cpRt.ventTarget==1,"target = live units");
    tventHit(&panel,0x173,93,CP_VENT_HITS-1);check(s_cpRt.ventDead==0 && tobjStatus()==OBJECTIVESTATUS_INCOMPLETE && ttopN==0,"5 hits: still running");
    tventHit(&panel,0x173,93,1);
    check(s_cpRt.ventLive==1 && s_cpRt.ventTarget==1 && s_cpRt.ventDead==1 && tobjStatus()==OBJECTIVESTATUS_COMPLETE,"6th hit: unit destroyed, objective complete");
    check(ttopN==1 && !strcmp(ttop[0],kCpVentMsg[4][0]),"critical warning shown in the top text box (EN)");
    tventHit(&panel,0x173,93,3);check(s_cpRt.ventHitsTotal==CP_VENT_HITS && ttopN==1,"hits on a destroyed unit change nothing");
    {s32 t0=s_cpRt.airTick;tticks(CP_AIR_DELAY-CP_AIR_WARN_AT-t0-5);check(s_cpRt.airState==1 && ttopN==1,"no warning before 1 min");
     display_upper_text_window=0;tticks(10);check(s_cpRt.airState==2 && ttopN==2 && !strcmp(ttop[1],kCpVentMsg[CP_MSG_AIR_WARN][0]),"one-minute warning at 1:00");
     g_ClockTimer=0;{s32 a=s_cpRt.airTick;tticks(5000);check(s_cpRt.airTick==a && tdmgN==0,"paused (no ticks): the air clock stands");}g_ClockTimer=1;
     display_upper_text_window=0;tticks(CP_AIR_DELAY-s_cpRt.airTick-1);check(s_cpRt.airState==2 && tdmgN==0,"no drain before 2:00");
     display_upper_text_window=0;tticks(1);if(getenv("TDBG"))printf("air %d tick %d dmg %d top %d\n",s_cpRt.airState,s_cpRt.airTick,tdmgN,ttopN);check(s_cpRt.airState==3 && tdmgN==1 && ttopN==3 && !strcmp(ttop[2],kCpVentMsg[CP_MSG_AIR_OUT][0]),"2:00: air out text, first drain");}
    tticks(CP_AIR_PERIOD*5);check(tdmgN==6 && tdmg>0.299f && tdmg<0.301f,"a drain every 4 s, 0.05 each (armour not used)");
    tlocked=1;tticks(CP_AIR_PERIOD*3);check(tdmgN==6,"cutscene / controls locked: no drain");tlocked=0;
    g_CameraMode=CAMERAMODE_NONE;tticks(CP_AIR_PERIOD*3);check(tdmgN==6,"camera not first person (ending): no drain");g_CameraMode=CAMERAMODE_FP;
    tplayer.bonddead=1;tticks(CP_AIR_PERIOD*3);check(tdmgN==6,"Bond dead: no drain");tplayer.bonddead=0;
    tticks(CP_AIR_PERIOD+1);check(tdmgN==7,"resumes afterwards (a full period later, never a burst)");
    {s32 safe=-1;for(s32 i=0;g_CurrentSetup.pads[i].plink;i++)if(g_CurrentSetup.pads[i].stan && g_CurrentSetup.pads[i].stan->room==s_cpSafeRoom){safe=i;break;}
     check(s_cpSafeRoom>0 && safe>=0,"exit lift room known from the setup");
     tbondAt(safe);tticks(CP_AIR_PERIOD*4);check(tdmgN==7 && s_cpRt.airInSafe,"exit lift room: Bond can breathe");
     tbondAt(231);tticks(CP_AIR_PERIOD+1);check(tdmgN==8,"outside again: drain resumes");
     printf("PASS v14 air shortage: 1:00 warning, 2:00 drain every 4 s (0.05), paused/locked/ending/dead/exit-lift room %d: none\n",s_cpSafeRoom);}
    tloadRoom93();tticks(CP_AIR_PERIOD+1);check(tdmgN==9 && s_cpRt.ventDead==1,"room 93 reload keeps the state");
    /* restart / reload / death = a new stage: everything back to stock */
    alarm_timer=0;cpRuntimeReset();tloadRoom93();tgunInit();tticks(CP_AIR_DELAY+CP_AIR_PERIOD*3);
    check(s_cpRt.ventDead==0 && s_cpRt.airState==0 && s_cpRt.ventOn && tdmgN==9 && tobjStatus()==OBJECTIVESTATUS_INCOMPLETE,"restart: units, objective and air reset");
    puts("PASS v14 007 unit: 6 hits, objective complete, warning, air shortage; reload keeps, restart resets");
    /* control_v16: accessors and the console shortcut control_luft */
    check(!portControlAirOut() && portControlExitPad()==168 && portControlSafeRoom()==s_cpSafeRoom,"v16: air not out after a restart; exit pad 168 / room accessors");
    tventStage(DIFFICULTY_007);
    check(portControlConCmd("control_luft",NULL)==1 && s_cpCmdPend==2,"v16: control_luft queued on 007");
    {s32 d0=tdmgN;tticks(1);check(s_cpRt.ventDead==s_cpRt.ventTarget && s_cpRt.ventTarget>0 && s_cpRt.airState==2 && !portControlAirOut(),"v16: control_luft: every live unit destroyed the normal way, countdown at its end");
     display_upper_text_window=0;tticks(1);check(s_cpRt.airState==3 && portControlAirOut() && tdmgN==d0+1,"v16: the air runs out on the next tick (v14 text + drain)");}
    portControlConCmd("control_luft",NULL);tticks(1);check(s_cpRt.airState==3,"v16: control_luft again: no change");
    tdiff=DIFFICULTY_AGENT;check(!portControlAirOut(),"v16: air-out accessor is 007 only");tdiff=DIFFICULTY_007;
    tventStage(DIFFICULTY_AGENT);check(portControlConCmd("control_luft",NULL)==1 && s_cpCmdPend==0 && s_cpRt.airState==0,"v16: control_luft below 007: refused (handled, nothing queued)");
    tstage=LEVELID_TRAIN;check(portControlConCmd("control_luft",NULL)==0,"v16: control_luft other level: not handled");tstage=LEVELID_CONTROL;
    puts("PASS v16 accessors + control_luft");
    /* German */
    tventStage(DIFFICULTY_007);tlangDe=1;tventHit(&panel,0x173,93,CP_VENT_HITS);check(ttopN==1 && !strcmp(ttop[0],kCpVentMsg[4][1]),"German top text");tlangDe=0;
    /* override 5 with 1 live unit: clamped, logged (fail closed) */
    tventStage(DIFFICULTY_007);s_cpVentOverride=5;cpRuntimeReset();tticks(1);tventHit(&panel,0x173,93,1);
    check(s_cpRt.ventTarget==1,"override 5 with one live unit: target clamped to 1");s_cpVentOverride=CP_VENT_TARGET_OVERRIDE;
    /* the full plan: 5 units, target 5, every one of the 120 orders */
    {static const f32 anyBox[6]={-1e6f,1e6f,-1e6f,1e6f,-1e6f,1e6f};
     static const CpVentDef plan[5]={{"room 93 air handling unit",CP_ROOM,0x173,CP_VENT_HITS,kCpPanelBox},{"test unit A",80,0x999,CP_VENT_HITS,anyBox},
        {"test unit B",87,0x999,CP_VENT_HITS,anyBox},{"test unit C",88,0x999,CP_VENT_HITS,anyBox},{"test unit D",90,0x999,CP_VENT_HITS,anyBox}};
     s32 perm[5]={0,1,2,3,4},orders=0;coord3d far={.x=0,.y=0,.z=0};
     s_cpVent=plan;s_cpVentN=5;s_cpVentOverride=5;
     for(s32 k=1;k<5;k++)check(ptr_bgdata_room_fileposition_list[plan[k].room].pPriMappingBin!=NULL,"test unit rooms exist in the ROM room table");
     for(;;){
        tventStage(DIFFICULTY_007);tobjStatus();
        check(s_cpRt.ventLive==5 && s_cpRt.ventTarget==5,"5 live units, target 5");
        for(s32 k=0;k<5;k++){const CpVentDef *u=&plan[perm[k]];
            tventHit(perm[k]?&far:&panel,u->texnum,u->room,CP_VENT_HITS);
            check(s_cpRt.ventDead==k+1 && s_cpRt.ventStage==k+1 && ttopN==k+1 && !strcmp(ttop[k],kCpVentMsg[k][0]),"k-th unit (any order): warning stage k, its text");
            {s32 d93=0;for(s32 q=0;q<=k;q++)if(perm[q]==0)d93=1;check(s_cpRt.ventOn==!d93,"room 93 ventilation stops exactly when its own unit dies");}
            check((tobjStatus()==OBJECTIVESTATUS_COMPLETE)==(k==4) && (s_cpRt.airState!=0)==(k==4),"objective and air only after the last unit");
        }
        check(!s_cpRt.ventOn,"room 93 ventilation off once its unit is down");
        orders++;
        {s32 i=3;while(i>=0 && perm[i]>perm[i+1])i--;if(i<0)break;s32 j=4;while(perm[j]<perm[i])j--;s32 x=perm[i];perm[i]=perm[j];perm[j]=x;
         for(s32 a=i+1,b=4;a<b;a++,b--){x=perm[a];perm[a]=perm[b];perm[b]=x;}}
     }
     check(orders==120,"all 120 orders");
     /* target 3 of 5 */
     s_cpVentOverride=3;tventStage(DIFFICULTY_007);tventHit(&far,0x999,88,CP_VENT_HITS);tventHit(&far,0x999,80,CP_VENT_HITS);tventHit(&panel,0x173,93,CP_VENT_HITS);
     check(s_cpRt.ventDead==3 && s_cpRt.ventStage==5 && tobjStatus()==OBJECTIVESTATUS_COMPLETE && s_cpRt.airState==1,"target 3: stages 1,3,5, complete");
     s_cpVent=kCpVentDef;s_cpVentN=CP_NVENT;s_cpVentOverride=CP_VENT_TARGET_OVERRIDE;
     printf("PASS v14 5-unit plan: %d orders, warning stage = units destroyed, objective + air after the 5th; target switchable (3 of 5)\n",orders);}
    tventStage(DIFFICULTY_AGENT);
}
/* ---- v14 Part B: every stock Control roof gun like room 93's ---- */
#include "troom.h"
static const char *tpackPath;
static PropRecord tsenprop[CP_NSENTRY];
static void tsenInit(DIFFICULTY d){
    alarm_timer=0;cpRuntimeReset();tdiff=d;tloadRoom93();tloadRoom85();tgunInit();tbondAt(231);g_ClockTimer=1;memset(tpb,0,sizeof tpb);
    for(s32 i=0;i<s_cpSenN;i++){AutogunRecord *g=s_cpSen[i].g;const CpSentryGeo *G=&kCpSentry[s_cpSen[i].geo];PadRecord *p=&g_CurrentSetup.pads[G->pad];
        u32 *keepg=(u32 *)g;(void)keepg;
        memset(&tsenprop[i],0,sizeof tsenprop[i]);tsenprop[i].obj=(ObjectRecord *)g;tsenprop[i].type=PROP_TYPE_OBJ;tsenprop[i].pos=p->pos;tsenprop[i].stan=p->stan;
        tsenprop[i].rooms[0]=p->stan?p->stan->room:G->room;tsenprop[i].rooms[1]=0xff;
        g->prop=&tsenprop[i];g->runtime_pos=p->pos;g->aimdist=2000.0f;g->rot_related=g->unk90=0.0f;g->unk9C=0.0f;g->unk98=0;g->unkA0=0;
        ((PropDefHeaderRecord *)g)->state&=~PROPSTATE_DESTROYED;((ObjectRecord *)g)->flags&=~PROPFLAG_INMOTION;((ObjectRecord *)g)->flags2&=~PROPFLAG2_NOFALL;
        {CpSentry *S=&s_cpSen[i];AutogunRecord *gg=S->g;s32 geo=S->geo;memset(S,0,sizeof *S);S->g=gg;S->geo=geo;S->sightLast=-1;S->shotLast=-1;}
        g_BgRoomInfo[tsenprop[i].rooms[0]].room_rendered=1;}
    tticks(1);}
static s32 tsenStock(s32 i){PropRecord *gp=&tsenprop[i];StandTile *ct=gp->stan;f32 dx=tbond.pos.x-gp->pos.x,dz=tbond.pos.z-gp->pos.z;
    if(dx*dx+dz*dz>s_cpSen[i].g->aimdist*s_cpSen[i].g->aimdist)return 0;
    return stanTestLineUnobstructed(&ct,gp->pos.x,gp->pos.z,tbond.pos.x,tbond.pos.z,0x1B,gp->pos.y,gp->pos.y,tbond.pos.y,tbond.pos.y)!=0 && ct==tbond.stan;}
static s32 tsenSees(s32 i,s32 stock){g_GlobalTimer+=CP_SIGHT_TICKS;return portControlGunSight((ObjectRecord *)s_cpSen[i].g,&tsenprop[i],&tbond,1,stock);}
static double tsenLim(s32 geo,double yaw,s32 lower){const CpSentryGeo *G=&kCpSentry[geo];double d=fmod(yaw*180.0/3.14159265358979,360.0);if(d<0)d+=360.0;s32 i=(s32)d;if(i>359)i=0;
    double a=lower?G->pitchMin[i]:G->pitchMax[i],b=lower?G->pitchMin[(i+1)%360]:G->pitchMax[(i+1)%360];return lower?(a>b?a:b):(a<b?a:b);}
static void sentryTests(void){
    s32 nstock=0,nok=0;
    /* every ROM room's live buffers (85/93: the hook's own, loaded by tloadRoom85/93) */
    check(tpackPath!=NULL,"room pack input");
    if(!ntrooms){trLoadPack(tpackPath,85,93);printf("PASS ROM room pack: %d rooms live (+ 85/93 from the hook)\n",ntrooms);}
    for(s32 i=0;i<ntrooms;i++)trSet(trooms[i].room,1);
    /* matched by content: every stock roof-gun record (model 98) except room 93's own */
    {PropDefHeaderRecord *h;for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(void *)((u32 *)h+sizepropdef(h)))
        if(h->type==PROPDEF_AUTOGUN && ((AutogunRecord *)h)->obj==PROP_ROOFGUN && (AutogunRecord *)h!=s_cpGunRec)nstock++;}
    check(nstock>0 && s_cpSenN==nstock && CP_NSENTRY==nstock,"every stock roof gun matched by content");
    for(s32 i=0;i<s_cpSenN;i++)nok+=kCpSentry[s_cpSen[i].geo].ok;
    printf("PASS sentry match: %d of %d stock roof guns (%d with a proven barrel range)\n",s_cpSenN,nstock,nok);
    /* Agent: hooks pass the stock values through, no latch, no clamp */
    tsenInit(DIFFICULTY_AGENT);
    for(s32 i=0;i<s_cpSenN;i++){AutogunRecord *g=s_cpSen[i].g;coord3d dir={.x=0,.y=-1,.z=0},end={.x=1,.y=2,.z=3};StandTile *ht=(StandTile *)1;
        check(!(((ObjectRecord *)g)->flags&PROPFLAG_INMOTION),"Agent: no 360 deg latch");
        check(tsenSees(i,0)==0 && tsenSees(i,1)==1,"Agent: sight = stock");
        {volatile f32 want=cpStockAngle(-1.55f);g->unk9C=want;portControlGunAim((ObjectRecord *)g);check(g->unk9C==want,"Agent: no pitch clamp");}
        portControlGunShot((ObjectRecord *)g,&tsenprop[i],NULL,&dir,&end,&ht);check(end.x==1 && end.y==2 && end.z==3 && ht==(StandTile *)1,"Agent: shot = stock");}
    puts("PASS sentries Agent: sight, aim and shots stock");
    /* 007 */
    tsenInit(DIFFICULTY_007);
    {s32 Ts=0,T3=0,Tp=0,Tsh=0,Tsp=0,Tr=0;
    for(s32 i=0;i<s_cpSenN;i++){
        CpSentry *S=&s_cpSen[i];const CpSentryGeo *G=&kCpSentry[S->geo];AutogunRecord *g=S->g;ObjectRecord *o=(ObjectRecord *)g;
        s32 samples=0,st=0,s3=0,a3=0,pen=0,rej=0,shots=0,shotPen=0,reach=0,shots3=0,reach3=0,aimable=0,clampBad=0,clampN=0;
        check(o->flags&PROPFLAG_INMOTION,"007: 360 deg awareness from the start");
        for(s32 eyeK=0;eyeK<2;eyeK++)for(s32 r=1;r<g_MaxNumRooms;r++)
            for(StandTile *t=firststaninroom[r];t && t->room==r && cpTileSize(t);t=(StandTile *)((u8 *)t+cpTileSize(t))){
                s32 np=STAN_PTCOUNT(t->tail.half);f32 cx=0,cz=0;for(s32 k=0;k<np;k++){cx+=t->points[k].x;cz+=t->points[k].z;}cx/=np;cz/=np;
                for(s32 q=0;q<5;q++){f32 x=cx,z=cz,dx,dz;s32 stock,v;
                    if(q){x=cx+(t->points[(q-1)%np].x-cx)*0.5f;z=cz+(t->points[(q-1)%np].z-cz)*0.5f;}
                    dx=x*padScale-tsenprop[i].pos.x;dz=z*padScale-tsenprop[i].pos.z;if(dx*dx+dz*dz>g->aimdist*g->aimdist)continue;
                    if(!tbondXZh(x,z,r,eyeK?60:160,tsenprop[i].pos.y) || tbond.stan!=t)continue;
                    samples++;stock=tsenStock(i);v=tsenSees(i,stock);if(!stock && cpSenCanAim(i,&tbond) && getenv("TDBG")){static s32 hist[16];hist[S->sightWhy&15]++;if(samples%500==0){for(s32 q=0;q<16;q++)printf("%d:%d ",q,hist[q]);puts("");}}
                    if(cpSenCanAim(i,&tbond))aimable++;else{rej++;check(!v,"out of barrel range: never seen");}
                    if(v && stock){st++;   /* the 3D line on its own (what the gun would get without the floor test) */
                        if(cpSenRay(i,&tbond)==CP_SW_OK){coord3d chest=tbond.pos,eye;chest.y-=CP_SIGHT_CHEST_DY;cpSenEye(S,&chest,&eye);a3++;
                            if(trAllFirst(&eye,&chest,NULL)<0.995){pen++;if(pen<4)printf("PENETRATION (3D alone) pad %d to (%.0f %.0f) room %d\n",G->pad,x,z,r);}}}
                    if(v && !stock){coord3d chest=tbond.pos,eye;chest.y-=CP_SIGHT_CHEST_DY;check(cpSenEye(S,&chest,&eye),"eye");s3++;
                        double f=trAllFirst(&eye,&chest,NULL);if(f<0.995){pen++;if(pen<4)printf("PENETRATION pad %d to (%.0f %.0f) room %d f %.3f\n",G->pad,x,z,r,f);}}
                    if(v){coord3d chest=tbond.pos,dir,end,o3;StandTile *ht=NULL;f32 L,bd;chest.y-=CP_SIGHT_CHEST_DY;
                        dir.x=chest.x-g->runtime_pos.x;dir.y=chest.y-g->runtime_pos.y;dir.z=chest.z-g->runtime_pos.z;L=sqrtf(dir.x*dir.x+dir.y*dir.y+dir.z*dir.z);dir.x/=L;dir.y/=L;dir.z/=L;
                        end.x=g->runtime_pos.x+dir.x*65535;end.y=g->runtime_pos.y+dir.y*65535;end.z=g->runtime_pos.z+dir.z*65535;
                        {s32 before=S->shots3d;portControlGunShot(o,&tsenprop[i],NULL,&dir,&end,&ht);if(S->shots3d==before)continue;}
                        shots++;
                        {f32 py=tsenprop[i].pos.y-CP_SIGHT_EYE_DY*padScale;coord3d rp=g->runtime_pos;if(rp.y>py){f32 tt=(rp.y-py)/(-dir.y);o3.x=rp.x+dir.x*tt;o3.y=py;o3.z=rp.z+dir.z*tt;}else o3=rp;}
                        if(trAllFirst(&o3,&end,NULL)<1.0){shotPen++;if(shotPen<4)printf("SHOT PENETRATION pad %d to (%.0f %.0f)\n",G->pad,x,z);}
                        bd=sqrtf((chest.x-o3.x)*(chest.x-o3.x)+(chest.y-o3.y)*(chest.y-o3.y)+(chest.z-o3.z)*(chest.z-o3.z));
                        {f32 ex=end.x-o3.x,ey=end.y-o3.y,ez=end.z-o3.z;if(sqrtf(ex*ex+ey*ey+ez*ez)+CP_SHOT_BACKOFF>=bd-20.0f){reach++;if(!stock)reach3++;}}if(!stock)shots3++;}
                }
            }
        /* barrel: pitch held inside the proven [min, max] at every yaw (independent table reference) */
        for(s32 yd=0;yd<360;yd++)for(f32 p=-1.55f;p<=0.6f;p+=0.05f){f32 yaw=(yd+0.37f)*3.14159265f/180;double lo,hi,w;volatile f32 want=cpStockAngle(p);
            g->unk90=yaw;g->unk9C=want;g->unkA0=0;portControlGunAim(o);clampN++;
            if(!G->ok){if(g->unk9C!=want)clampBad++;continue;}   /* not proven: stock pitch untouched */
            lo=tsenLim(S->geo,yaw,1);hi=tsenLim(S->geo,yaw,0);w=twrap(g->unk9C);
            if(w>hi+1e-4 || w<lo-1e-4 || (p<=hi && p>=lo && fabs(w-p)>1e-4))clampBad++;}
        printf("PASS sentry pad %d (room %d): %d spots in range, in barrel range %d, out %d; seen stock %d (3D line alone agrees on %d), extra via 3D %d, 0 through walls (%d); "
               "shots %d, 0 through walls (%d), reaching Bond %d (after a 3D sighting %d/%d); barrel %s: %d poses, %d wrong\n",
               G->pad,G->room,samples,aimable,rej,st,a3,s3,pen,shots,shotPen,reach,reach3,shots3,G->ok?"clamped to the proven range":"range not provable, stock pitch kept",clampN,clampBad);
        check(pen==0 && shotPen==0 && clampBad==0,"sentry: 0 wall penetrations (sight, shots); barrel in its proven range / stock where not provable");
        check(reach3==shots3,"sentry: after a 3D sighting the 3D shot reaches Bond");
        Ts+=st;T3+=s3;Tp+=pen;Tsh+=shots;Tsp+=shotPen;Tr+=reach;
    }
    printf("PASS sentries 007 total: seen stock %d, via 3D %d, shots %d (reach %d), penetrations %d/%d\n",Ts,T3,Tsh,Tr,Tp,Tsp);}
    /* wreck: every difficulty, every gun (proven or not) */
    for(s32 dd=0;dd<2;dd++){
        tsenInit(dd?DIFFICULTY_007:DIFFICULTY_AGENT);
        for(s32 i=0;i<s_cpSenN;i++){CpSentry *S=&s_cpSen[i];const CpSentryGeo *G=&kCpSentry[S->geo];AutogunRecord *g=S->g;ObjectRecord *o=(ObjectRecord *)g;
            s32 f0=tflash,m0=tsmoke,b0=tfxBad;f32 yaw=0.8f;
            g->unk90=yaw;g->unk9C=cpStockAngle(G->ok?(f32)tsenLim(S->geo,yaw,0)-0.05f:-0.6f);
            ((PropDefHeaderRecord *)g)->state|=PROPSTATE_DESTROYED;tticks(1);
            check(S->wreck && (o->flags2&PROPFLAG2_NOFALL),"destroyed: wreck, stays mounted");
            tticks(900);if(getenv("TDBG"))printf("wreck pad %d sparks %d smokes %d flash %d/%d smoke %d/%d bad %d/%d room %d stan %p\n",G->pad,S->sparks,S->smokes,tflash,f0,tsmoke,m0,tfxBad,b0,tsenprop[i].rooms[0],(void*)tsenprop[i].stan);
            check(S->sparks>=3 && S->smokes>=2 && tflash>f0 && tsmoke>m0 && tfxBad==b0,"wreck sparks and smokes at its mount (valid room)");
            if(S->tilt){s32 d=cpYawDeg(yaw);check(G->ok && G->droop[d]<=1.0f && fabs(twrap(g->unk9C)-G->droop[d])<1e-4 && g->unk90==yaw,"sags to its proven droop, yaw kept");}
            check(dd==0 || tsenSees(i,1)==1,"a wreck: hooks stock (no 3D)");
            g_BgRoomInfo[tsenprop[i].rooms[0]].room_rendered=0;{s32 sp=S->sparks;tticks(900);check(S->sparks==sp,"wreck room not on screen: no particles");}
            g_BgRoomInfo[tsenprop[i].rooms[0]].room_rendered=1;
            printf("PASS sentry pad %d wreck (%s): %d sparks, %d smokes, %s\n",G->pad,dd?"007":"Agent",S->sparks,S->smokes,S->tilt?"hangs crooked (proven droop)":"no sag (not proven at that yaw)");}
    }
    /* fail closed */
    puts("EXPECTED-ERRORS-BEGIN");
    tsenInit(DIFFICULTY_007);
    {s32 gi=-1;for(s32 i=0;i<s_cpSenN;i++)if(kCpSentry[s_cpSen[i].geo].ok){gi=i;break;}
     check(gi>=0,"at least one gun with a proven range");
     if(gi>=0){CpSentry *S=&s_cpSen[gi];const CpSentryGeo *G=&kCpSentry[S->geo];s32 found=0,er;
        /* a 3D-only spot */
        for(s32 r=1;r<g_MaxNumRooms && !found;r++)for(StandTile *t=firststaninroom[r];t && t->room==r && cpTileSize(t) && !found;t=(StandTile *)((u8 *)t+cpTileSize(t))){
            s32 np=STAN_PTCOUNT(t->tail.half);f32 cx=0,cz=0;for(s32 k=0;k<np;k++){cx+=t->points[k].x;cz+=t->points[k].z;}
            if(tbondXZ(cx/np,cz/np,r,160) && tbond.stan==t && tsenSees(gi,0))found=1;   /* stock value forced 0: the 3D line decides */}
        check(found,"a spot the 3D line sees (stock floor value forced off)");
        er=tsenprop[gi].rooms[0];
        {s_room_info keep=g_BgRoomInfo[er];g_BgRoomInfo[er].model_bin_loaded=0;g_BgRoomInfo[er].vertices=NULL;
         check(!tsenSees(gi,0) && S->sightWhy==CP_SW_UNLOADED,"a walked room not loaded: not seen");g_BgRoomInfo[er]=keep;}
        check(tsenSees(gi,0),"room back: seen");
        {bg_portal_data_entry *pk=g_BgPortals;g_BgPortals=NULL;check(!tsenSees(gi,0),"no portal table: not seen");g_BgPortals=pk;}
        {coord3d chest=tbond.pos,eye;chest.y-=CP_SIGHT_CHEST_DY;cpSenEye(S,&chest,&eye);f32 mx=(eye.x+chest.x)/2/padScale,mz=(eye.z+chest.z)/2/padScale,my=(eye.y+chest.y)/2/padScale;
         tbox(2,mx-8,mx+8,mz-8,mz+8,my-40,my+40);check(!tsenSees(gi,0) && S->sightWhy==CP_SW_PROP,"object on the line blocks");tpb[2].on=0;check(tsenSees(gi,0),"object gone: seen");}
        tstage=LEVELID_TRAIN;check(tsenSees(gi,0)==0 && tsenSees(gi,1)==1,"other level: stock");tstage=LEVELID_CONTROL;
        /* moved pad: that gun alone unmatched */
        {u32 off[CP_NSENTRY];s32 geo[CP_NSENTRY],n=s_cpSenN,m;coord3d keep=g_CurrentSetup.pads[G->pad].pos;
         for(s32 i=0;i<n;i++){off[i]=s_cpSenOff[i];geo[i]=s_cpSenOffGeo[i];}
         g_CurrentSetup.pads[G->pad].pos.x+=2.0f*padScale;s_cpSenN=0;
         for(s32 i=0;i<n;i++)cpSenMatch((PropDefHeaderRecord *)((u32 *)g_CurrentSetup.propDefs+off[i]),off[i],padScale);
         m=s_cpSenN;g_CurrentSetup.pads[G->pad].pos=keep;
         check(m==n-1,"moved pad: that gun stock, the others matched");
         s_cpSenN=0;for(s32 i=0;i<n;i++)cpSenMatch((PropDefHeaderRecord *)((u32 *)g_CurrentSetup.propDefs+off[i]),off[i],padScale);
         check(s_cpSenN==n,"pad back: all matched");for(s32 i=0;i<n;i++)check(s_cpSenOffGeo[i]==geo[i],"same table rows");
         cpSenPublish((u32 *)g_CurrentSetup.propDefs);}
        tsenInit(DIFFICULTY_007);
        printf("PASS sentry fail-closed (pad %d): unloaded room, no portals, object, other level, moved pad\n",G->pad);}}
    puts("EXPECTED-ERRORS-END");
    for(s32 i=0;i<ntrooms;i++)trSet(trooms[i].room,0);
    tloadRoom93();tloadRoom85();tsenInit(DIFFICULTY_AGENT);
}
int main(int argc,char **argv) {
    u32 size,bgsize;
    check(argc==6,"stan, BG, setup, sfx.ctl and room pack inputs required");tpackPath=argv[5];
    trombank=tloadSfxBank(argv[4]);
    checkDl(kCp85Dl,sizeof kCp85Dl,sizeof kCp85Vtx,"room85",0);
    checkDl(kCp93Dl,sizeof kCp93Dl,sizeof kCp93Vtx,"room93",1);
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
        s32 count=0,doors=0,guns=0,guards=0,armours=0,objs=0,objEnds=0,maxMenu=-1,ourMenu=-1;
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
                if(h->type==PROPDEF_OBJECTIVE_START){struct objective_entry *o=(void *)h;check(o->text==CP_OBJ_TEXT && o->difficulty==DIFFICULTY_007 && o==s_cpObjRec,"v14 objective record: text Larec.45, 007 only");ourMenu=o->menu;objs++;}
                if(h->type==PROPDEF_OBJECTIVE_END){check(objs==1,"v14 objective END right after it");objEnds++;}
            } else if(h->type==PROPDEF_ARMOUR && !stockArmour) stockArmour=(void *)h;
            else if(h->type==PROPDEF_OBJECTIVE_START && (s32)((struct objective_entry *)h)->menu>maxMenu) maxMenu=((struct objective_entry *)h)->menu;
            else if(h->type==PROPDEF_GUARD) check(((GuardRecord *)h)->chrnum!=34 && ((GuardRecord *)h)->chrnum!=35,"stock has no chr 34/35");
            count++;
        }
        check(count==CP_RECORDS+(s_cpObjRec?2:0) && doors==1 && guns==1 && guards==2 && armours==1,"setup records: +door +roof gun +armour +2 guards +2 MP5K (+ v14 objective start/end)");
        check(s_cpObjRec!=NULL && objs==1 && objEnds==1 && ourMenu==maxMenu+1,"v14: ventilation objective appended after the last stock objective (found by content)");
        printf("PASS ROM stan + real finder + Control scale; %d portals%s; setup completed (%d records, armour 007-only, objective %c \"destroy air ventilation units\" 007-only)\n",n,pass==1?" real BG + real setup":" fixture BG + compiled setup",count,'A'+ourMenu);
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
    puts("ALL control_v14 runtime tests PASS");
    return 0;
}

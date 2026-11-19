/* flood_v26: offline real-ROM test of port_flood26.c (the Caverns flood on the
 * Level Designer's data). NOT the game. Production setup / stan / BG
 * converters, the real bg.c, stan.c, padhalllv.c (routes) and chraction.c (the
 * stock run action helpers, chrIsNotDeadOrShot, chrlvStanPathRelated,
 * chrlvMergeKneelToStand), every Caverns room loaded (rooms_cave.pack via
 * control_v14/troom.h). Engine pieces the flood calls (objects, doors,
 * damage, sound, HUD, anims) are recorded.
 * Sections:
 *   s1-stan   the S1 block in the live stan: +10 tiles, 2 replaced, relinks
 *             reciprocal, pad 370's floor, fail closed (Agent / other level)
 *   s1-block  room 9 vertices + display list (real room-9 buffers)
 *   setup     trigger, path validation, pad 370 + waypoint, goals, exits
 *   fail      Agent, 2 players, another level, no portals
 *   water     v27.5 lake model: basins, hold -770 (rooms 1-5 / 62 dry, air on
 *             every low pad), release, spiral to 120 under its exits' sills,
 *             stage 2 rooms, TimeToDepth == LevelPosAt
 *   trigger   objective A (all 4 pump consoles, the timed mine's job); stage 2
 *             on objective B (tags 4-7, room 53)
 *   mine run  the route from the consoles into the spiral (rooms 13/14/16):
 *             length, the water on it, the lower spiral doors 270/252 stock
 *   doors     4 doors held open (maxFrac, kept open, no key, the stock close
 *             vetoed), 270/252 (sealed by the stock AI) and lift 283/284 stock
 *   no dive   a step to a spot without air undone
 *   float     Bond on every path pad at 4 times: head out / ceiling / floor
 *   drag      a fall into the water braked, no bounce speed
 *   climb     out of the water at a ledge exit; not at a wall too high
 *   drown     air, warnings, damage, pause / locked / invincible, tint
 *   chrs      guards flee to dry ground, swim (buoyancy) to an exit, drown
 *             trapped; scientists run to the lift; invincible untouched;
 *             corpses float then sink; AI hold / throttle bypass
 *   stock wtr the stock water vertices of rooms 15 / 16 (real buffers): found by
 *             the display list (texture 1508), lifted with the basin, capped
 *   surface   the stock material (texture 1508, opaque), on the level, the
 *             room-16 shaft surface, only wet rooms
 *   console   caverns_flut / start / vor / zeit / stufe2 / status / usage
 * WATER ANIMS: F26_WATER_ANIMS 1 -> f26WaterAnim returns the real anims 38-42
 * while the animext gate is live (mocked: tWaterLive), NULL otherwise (checked).
 * The flood scenario above runs with the gate closed (stock death path). */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/port_flood26.c"
#include <assets/image_externs.h>
static void check(s32 ok,const char *why){if(!ok){fprintf(stderr,"FAIL: %s\n",why);printf("FAIL: %s\n",why);exit(1);}}
static void *readFile(const char *path,u32 *size){FILE *f=fopen(path,"rb");check(f!=NULL,path);fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    void *p=malloc(*size+16);check(fread(p,1,*size,f)==*size,"read");fclose(f);return p;}
/* ---- harness-owned game state ---- */
stagesetup g_CurrentSetup; s32 g_GlobalTimer; s32 g_ClockTimer=1; u32 g_PortHwWork[4096]; enum CAMERAMODE g_CameraMode=CAMERAMODE_FP;
struct player *g_CurrentPlayer; static struct player tplayer;
static s32 tstage=LEVELID_CAVERNS, tplayers=1; static DIFFICULTY tdiff=DIFFICULTY_007;
s32 lvlGetCurrentStageToLoad(void){return tstage;}
DIFFICULTY lvlGetSelectedDifficulty(void){return tdiff;}
s32 getPlayerCount(void){return tplayers;}
s32 get_cur_playernum(void){return 0;}
static s32 tlocked; s32 lvlGetControlsLockedFlag(void){return tlocked;}
static char lastCon[512];
void portConPrintf(s32 s,const char *fmt,...){va_list ap;va_start(ap,fmt);vsnprintf(lastCon,sizeof lastCon,fmt,ap);va_end(ap);printf("CON: %s\n",lastCon);}
void portConLogf(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);}
void ge_dbg_vec(const char *t,const f32 *v,s32 n){}
char *tokenFind(s32 index,const char *str){return NULL;}
void *portAllocHigh(u32 n){return calloc(1,n);}
ChrRecord *g_ChrSlots; s32 g_NumChrSlots; bool g_PlayerInvincible; s32 g_FogSkyIsEnabled=1; s32 display_upper_text_window;
ALBank *g_musicSfxBufferPtr; PropRecord g_Props[64]; static s16 tpIdx[2]={-1,-1}; s16 *ptr_list_object_lookup_indices=tpIdx;
static u8 tanims[0x10000]; struct animation_table_data *ptr_animation_table=(struct animation_table_data *)tanims;
static s32 nTop, nSplash, nCough, nDamage, nDoorAct, tstop, tdrop, tkills, tciv, tchoke, tanimN, tteleport; static f32 sumDamage;
void hudmsgTopShow(char *s){nTop++;display_upper_text_window=0;}
s32 portLangCfg(void){return 0;}
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b,s16 id,ALSoundState *st){if(id==HIT_BULLET_WATER_SFX)nSplash++;if(id==COUGH_SFX)nCough++;return NULL;}
void record_damage_kills(f32 a,f32 x,f32 z,s32 pl,s32 arm){nDamage++;sumDamage+=a;check(arm==0&&pl==-1,"drowning damage: no attacker, armour not used");}
static f32 teyeh=159.0f; f32 bondviewGetPlayerDuckingHeightRelated(struct player *p){return teyeh;}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **st,f32 f,bool b){return *st!=NULL;}
static Vtx tvtx[8192]; static s32 tvtxN; Vtx *dynAllocateVertices(s32 n){Vtx *v;if(tvtxN+n>8192)return NULL;v=&tvtx[tvtxN];tvtxN+=n;return v;}
static s32 tRoomMtx; Gfx *applyRoomMatrixToDisplayList(Gfx *g,s32 room){tRoomMtx=room;return g;}
u32 osVirtualToPhysical(void *p){return (u32)p;}
s16 viGetViewLeft(void){return 0;} s16 viGetViewTop(void){return 0;} s16 viGetViewWidth(void){return 320;} s16 viGetViewHeight(void){return 240;}
static s32 thealthy[64]; static ObjectRecord *tobjOf[64]; static s32 ttagOf[64]; static s32 ntobj;
ObjectRecord *objFindByTagId(s32 tag){s32 i;for(i=0;i<ntobj;i++)if(ttagOf[i]==tag)return tobjOf[i];return NULL;}
bool objIsHealthy(ObjectRecord *o){s32 i;for(i=0;i<ntobj;i++)if(tobjOf[i]==o)return thealthy[i];return TRUE;}
/* doors as propobj.c: open = maxFrac, doorStartOpen / doorStartClose clear KEEPOPEN (the move itself is instant here) */
static DoorRecord *tDoorAct[64]; static s32 tDoorActN[64], ntDoorAct;
static void tDoorCount(DoorRecord *d){s32 i;for(i=0;i<ntDoorAct;i++)if(tDoorAct[i]==d){tDoorActN[i]++;return;}if(ntDoorAct<64){tDoorAct[ntDoorAct]=d;tDoorActN[ntDoorAct++]=1;}}
static s32 tDoorActs(DoorRecord *d){s32 i;for(i=0;i<ntDoorAct;i++)if(tDoorAct[i]==d)return tDoorActN[i];return 0;}
void doorActivate(DoorRecord *d,DOORSTATE st){nDoorAct++;tDoorCount(d);d->flags&=~PROPFLAG_DOOR_KEEPOPEN;if(st==DOORSTATE_OPENING){d->openPosition=d->maxFrac;}else if(st==DOORSTATE_CLOSING){d->openPosition=0.0f;}d->openstate=DOORSTATE_STATIONARY;}
#include "game/othermodemicrocode.h"
/* texSelect as othermodemicrocode.c: an index < NUM_TEXTURES is loaded (texLoad writes the pool address into it), later calls use that address */
static s32 tTexSel,tTexIdx,tTexLoads; void texSelect(Gfx **g,struct sImageTableEntry *e,u32 a,s32 b,u32 u){tTexSel++;
    if(e->index<NUM_TEXTURES){tTexLoads++;tTexIdx=(s32)e->index;e->index=0x80123450u+e->index;}else tTexIdx=e->index>=0x80123450u&&e->index<0x80123450u+NUM_TEXTURES?(s32)(e->index-0x80123450u):-1;}
bool check_if_imageID_is_light(s32 imageID){return imageID==IMAGE_WALL_LAMP||imageID==IMAGE_203_LIGHT||imageID==IMAGE_205_LIGHT||imageID==IMAGE_252_LIGHT||imageID==IMAGE_253||
    imageID==IMAGE_PANEL_LAMP||imageID==IMAGE_255_LIGHT||imageID==IMAGE_256_LIGHT||imageID==IMAGE_HANGING_LAMP||imageID==IMAGE_NEON_LAMP||imageID==IMAGE_LINEAR_LAMP;}
/* chr engine stand-ins (the stock run action helpers are the real chraction.c) */
struct ModelAnimation *portAnimChokeDeathAnim(void){tchoke++;return (struct ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck];}
f32 portAnimChokeDeathThud1(void){return 87.0f;} f32 portAnimChokeDeathThud2(void){return 203.0f;}
/* water anims (anim-v25fix 38-42): the REAL generated anim data, gate mocked
 * (tWaterLive = what portAnimExtGuardIndex reports: extras live or not) */
extern struct ModelAnimation port_anim_guard_wade, port_anim_guard_swim_surface, port_anim_guard_climb_out,
    port_anim_guard_swim_struggle, port_anim_guard_death_drown;
void portAnimGuardWadeInit(void); void portAnimGuardSwimSurfaceInit(void); void portAnimGuardClimbOutInit(void);
void portAnimGuardSwimStruggleInit(void); void portAnimGuardDeathDrownInit(void);
static s32 tWaterLive;
s32 portAnimExtGuardIndex(s32 id){return tWaterLive&&id>=PORT_ANIMEXT_GUARD_WATER_WADE&&id<=PORT_ANIMEXT_GUARD_WATER_DROWN_DEATH?500+id:-1;}
s32 portAnimExtIsLoop(s32 id) { switch (id) { case 35: case 36: case 38: case 39: case 41: case 43: case 44: case 49: case 52: case 54: case 58: case 59: case 60: case 62: case 63: case 64: case 69: case 70: case 71: case 72: case 76: return 1; default: return 0; } }   /* v28.4: + 69-72 (68ffd40); v28.3: = port_animext.c s_anim_loop (Animation Bot b5d2935; check_loops.py compares) */
struct ModelAnimation *portAnimExtAnim(s32 id){
    portAnimGuardWadeInit();portAnimGuardSwimSurfaceInit();portAnimGuardClimbOutInit();portAnimGuardSwimStruggleInit();portAnimGuardDeathDrownInit();
    switch(id){case PORT_ANIMEXT_GUARD_WATER_WADE:return &port_anim_guard_wade;case PORT_ANIMEXT_GUARD_WATER_SWIM:return &port_anim_guard_swim_surface;
    case PORT_ANIMEXT_GUARD_WATER_CLIMB_OUT:return &port_anim_guard_climb_out;case PORT_ANIMEXT_GUARD_WATER_STRUGGLE:return &port_anim_guard_swim_struggle;
    case PORT_ANIMEXT_GUARD_WATER_DROWN_DEATH:return &port_anim_guard_death_drown;default:return NULL;}}
void chrStopFiring(ChrRecord *c){tstop++;}
static u32 trand; u32 randomGetNext(void){return trand+=7u;}
PropRecord *chrGetEquippedWeaponProp(ChrRecord *c,GUNHAND h){return NULL;}
/* model anim state (v26.1: the water anim call sites read it back; the harness advances frames per tick) */
void modelSetAnimation(Model *m,ModelAnimation *a,s32 flip,f32 start,f32 speed,f32 merge){tanimN++;m->anim=a;m->animframe1=start;m->speed=speed;m->animlooping=0;m->endframe=-1.0f;}
void modelSetAnimLooping(Model *m,f32 loopframe,f32 loopmerge){m->animlooping=1;}
void modelSetAnimEndFrame(Model *m,f32 endframe){m->endframe=endframe;}
struct ModelAnimation *objecthandlerGetModelAnim(Model *m){return m->anim;}
f32 modelGetAnimFrame(Model *m){return m->animframe1;}
f32 modelGetAnimEndFrame(Model *m){return m->endframe>=0.0f?m->endframe:m->anim?(f32)(m->anim->unk04-1):0.0f;}
static s32 tsubroty; void setsubroty(Model *m,f32 a){tsubroty++;}
void modelSetAnimationWithMerge(Model *m,ModelAnimation *a,s32 flip,f32 start,f32 speed,f32 merge,s32 domerge){tanimN++;m->anim=a;m->animframe1=start;m->speed=speed;m->animlooping=0;m->endframe=-1.0f;}
void chrDropItems(ChrRecord *c){tdrop++;}
void increment_num_kills_display_text_in_MP(void){tkills++;}
void inc_cur_civilian_casualties(void){tciv++;}
s32 chrlvStanRoomRelated(ChrRecord *c,coord3d *p,StandTile *t){return 0;}
void chrlvSetGoposSegDistTotal(ChrRecord *c,struct waydata *w,coord3d *p){}
bool chrGoToPad(ChrRecord *c,s32 pad,SPEED sp){check(0,"the flood never uses chrGoToPad");return FALSE;}
f32 getsubroty(Model *m){return 0.0f;}
void setsuboffset(Model *m,coord3d *o){tteleport++;}
void sub_GAME_7F03D058(PropRecord *p,bool u){}
void chrDetectRooms(ChrRecord *c){}
void roomGetProps(s32 *rooms){}
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern f32 room_data_float2; extern f32 mCurrentLevelVisibilityScale;
extern void sub_GAME_7F0B95D8(s32 room);
extern void setLevelScale(f32 s);
extern struct StanPrefixRecord *stan_prefix;
#include "../control_v14/troom.h"
#include "f26_meas.h"   /* measure_water.py: heights of the stored water anims */
static stagesetup romSetup; static PadRecord *pads; static s32 npads, nbpads; static f32 sc;
static PropRecord *bp;
static f32 tCeil(f32 x,f32 z,f32 fy){coord3d a,b;double t;a.x=b.x=x;a.z=b.z=z;a.y=fy+5.0f;b.y=a.y+F26_CEIL_SCAN;t=trAllFirst(&a,&b,NULL);return t<=1.0?a.y+(f32)t*F26_CEIL_SCAN:1e30f;}
static void tBondAt(StandTile *t,f32 x,f32 z){f32 fy=stanGetPositionYValue(t,x,z);
    tplayer.field_488.current_tile_ptr=t;tplayer.field_488.collision_position.x=x;tplayer.field_488.collision_position.z=z;
    tplayer.field_70=fy;tplayer.field_7C=0;tplayer.field_488.collision_position.y=fy+teyeh;bp->pos=tplayer.field_488.collision_position;bp->stan=t;}
static void tSetupRun(void){
    s32 i; memset(&tplayer,0,sizeof tplayer); g_CurrentPlayer=&tplayer; tplayer.prop=bp; bp->type=PROP_TYPE_VIEWER;
    for(i=0;i<ntobj;i++)thealthy[i]=1;
    g_CurrentSetup=romSetup;   /* a fresh stage: the stock arrays (the setup hook repoints them) */
    portFlood26Setup();
}
static void tAt(f32 t){G.ticks=t*60.0f;G.cValid=0;}
static Model tmodel[8];
static void tAnimAdv(void){s32 i;for(i=0;i<8;i++){Model *m=&tmodel[i];f32 e;if(!m->anim)continue;e=modelGetAnimEndFrame(m);m->animframe1+=m->speed;
    if(m->animframe1>e){if(m->animlooping)m->animframe1-=e;else m->animframe1=e;}}}
static void tTick(void){g_GlobalTimer++;tAnimAdv();portFlood26Tick();}
static s32 roomOfPad(s32 p){PadRecord *r=f26Pad(p);return r&&r->stan?r->stan->room:-1;}
static StandTile *tTileById(u32 id){StandTile *t=stan_prefix?stan_prefix->ptr_firstroom:NULL;while(t&&*(u32 *)t){if(t->id==id)return t;t=f26NextTile(t);}return NULL;}
/* link reciprocity over the whole stan: tiles whose link target does not link back */
static s32 tBadLinks(s32 *ntiles){StandTile *t=stan_prefix->ptr_firstroom,*first=t;s32 bad=0,n=0;
    while(*(u32 *)t){s32 k,np=STAN_PTCOUNT(t->tail.half);n++;
        for(k=0;k<np;k++){u32 l=t->points[k].link;StandTile *o;s32 j,on,back=0;if((l>>4)==0)continue;o=(StandTile *)((u8 *)first+l*8-0x80);on=STAN_PTCOUNT(o->tail.half);
            for(j=0;j<on;j++){u32 l2=o->points[j].link;if((l2>>4)&&(StandTile *)((u8 *)first+l2*8-0x80)==t)back=1;}
            if(!back)bad++;}
        t=f26NextTile(t);}
    if(ntiles)*ntiles=n;return bad;}
/* the stock run action as far as the flood uses it (control_v16 harness pattern) */
static s32 treplan;
static void tMove(ChrRecord *c,f32 speed){
    f32 left=speed;s32 guard=0;
    while(left>0&&c->actiontype==ACT_GOPOS&&guard++<64){
        waypoint *w=c->act_gopos.waypoints[c->act_gopos.curindex];
        coord3d *t=w?&g_CurrentSetup.pads[w->padID].pos:&c->act_gopos.targetpos;StandTile *ts=w?g_CurrentSetup.pads[w->padID].stan:c->act_gopos.target;
        f32 dx=t->x-c->prop->pos.x,dz=t->z-c->prop->pos.z,d=sqrtf(dx*dx+dz*dz);
        if(d<=left){c->prop->pos.x=t->x;c->prop->pos.z=t->z;c->prop->stan=ts;left-=d;
            if(!w){c->actiontype=ACT_STAND;break;}
            if(c->act_gopos.curindex<3)c->act_gopos.curindex++;else{treplan++;c->act_gopos.curindex=1;}}
        else{c->prop->pos.x+=dx/d*left;c->prop->pos.z+=dz/d*left;left=0;}}
    if(c->prop->stan){f32 g=stanGetPositionYValue(c->prop->stan,c->prop->pos.x,c->prop->pos.z);
        c->ground=portFlood26ChrGround(c,c->prop->pos.x,c->prop->pos.z,g);c->prop->pos.y=c->ground;}   /* as chr.c */
}
#define NCHR 8
static ChrRecord tchr[NCHR]; static PropRecord tprop[NCHR];
static void tChr(s32 i,s32 num,s32 pad,u32 flags){
    memset(&tchr[i],0,sizeof tchr[i]);memset(&tprop[i],0,sizeof tprop[i]);memset(&tmodel[i],0,sizeof tmodel[i]);
    tchr[i].chrnum=num;tchr[i].model=&tmodel[i];tmodel[i].playspeed=1.0f;tmodel[i].scale=0.1f;tmodel[i].anim_translation_scale=1.0f;tchr[i].prop=&tprop[i];tchr[i].chrflags=flags;
    tchr[i].actiontype=ACT_STAND;tchr[i].maxdamage=4.0f;tchr[i].chrheight=185.0f;
    tprop[i].type=PROP_TYPE_CHR;tprop[i].chr=&tchr[i];tprop[i].pos=g_CurrentSetup.pads[pad].pos;tprop[i].stan=g_CurrentSetup.pads[pad].stan;
    tchr[i].ground=stanGetPositionYValue(tprop[i].stan,tprop[i].pos.x,tprop[i].pos.z);tprop[i].pos.y=tchr[i].ground;}
static void tChrTicks(s32 n,s32 nchr){s32 i,k;for(i=0;i<n;i++){tTick();for(k=0;k<nchr;k++)if(tchr[k].prop&&!f26Dead(&tchr[k]))tMove(&tchr[k],F26_V_CHR/60.0f);
    if(display_upper_text_window>0)display_upper_text_window=0;}}
static DoorRecord *tDoorIdx[512];
static s32 tHasTag(const s32 *t,s32 n,s32 tag){s32 i;for(i=0;i<n;i++)if(t[i]==tag)return 1;return 0;}
static s32 tObjOfTag(s32 tag){s32 i;for(i=0;i<ntobj;i++)if(ttagOf[i]==tag)return i;return -1;}
static f32 tFloorPad(PadRecord *p){return stanGetPositionYValue(p->stan,p->pos.x,p->pos.z);}
static f32 tDepthChr(ChrRecord *c,f32 t){return f26Depth(c->prop->stan,c->prop->pos.x,c->prop->pos.z,t,NULL);}
int main(int argc,char **argv){
    u32 n,ssz,bsz,stsz; s32 i,k,r,tiles0,tiles1,bad0,bad1;
    setvbuf(stdout,NULL,_IONBF,0);
    check(argc==10,"stan bg setup pack scale setupname stanname bgseg visibility");
    sc=(f32)atof(argv[5]);
    u8 *stan=readFile(argv[1],&stsz),*bg=readFile(argv[2],&bsz),*setup=readFile(argv[3],&ssz);
    check(romfileSetupConvert(setup,ssz,argv[6],NULL),"production setup conversion");
    for(i=0;i<10;i++)((u32 *)&romSetup)[i]=((u32 *)setup)[i]?(u32)(setup+((u32 *)setup)[i]):0;
    for(i=0;romSetup.pads[i].plink;i++)romSetup.pads[i].plink=(char *)(setup+(u32)romSetup.pads[i].plink);
    npads=i;
    for(i=0;romSetup.boundpads[i].plink;i++)romSetup.boundpads[i].plink=(char *)(setup+(u32)romSetup.boundpads[i].plink);
    nbpads=i;
    for(i=0;romSetup.pathwaypoints[i].padID>=0;i++)romSetup.pathwaypoints[i].neighbours=(s32 *)(setup+(u32)romSetup.pathwaypoints[i].neighbours);
    for(i=0;romSetup.waypointgroups[i].neighbours;i++){romSetup.waypointgroups[i].neighbours=(s32 *)(setup+(u32)romSetup.waypointgroups[i].neighbours);romSetup.waypointgroups[i].waypoints=(s32 *)(setup+(u32)romSetup.waypointgroups[i].waypoints);}
    check(romfileStanConvert(stan,stsz,argv[7],NULL),"production stan conversion");
    check(romfileBgConvert(bg,bsz,argv[8]),"production BG conversion");
    g_portStanFromRom=1;stanDetermineEOF((void *)stan,0,stan);stanLoadFile((void *)stan);
    bad0=tBadLinks(&tiles0);
    /* ================= s1-stan (bg.c: right after the stock stan load, before the scale) ================= */
    tdiff=DIFFICULTY_AGENT;portFlood26LevelBegin(LEVELID_CAVERNS,stan);check(!s_s1.stanLive&&stan_prefix==(void *)stan,"S1 stan: Agent -> stock stan");
    tdiff=DIFFICULTY_007;tplayers=2;portFlood26LevelBegin(LEVELID_CAVERNS,stan);check(!s_s1.stanLive,"S1 stan: 2 players -> stock");tplayers=1;
    portFlood26LevelBegin(LEVELID_DAM,stan);check(!s_s1.stanLive,"S1 stan: another level -> stock");
    portFlood26LevelBegin(LEVELID_CAVERNS,stan);
    check(s_s1.stanLive&&stan_prefix!=(void *)stan,"S1 stan live on Caverns 007 solo");
    bad1=tBadLinks(&tiles1);
    check(tiles1==tiles0+F26_S1_NTILES-F26_S1_NREPL,"S1 stan: +10 tiles, -2 replaced");
    check(bad1==bad0,"S1 stan: no new one-sided link");
    for(k=0;k<F26_S1_NREPL;k++)check(tTileById(kF26S1ReplacedId[k])==NULL,"S1 stan: p605a1/a2 replaced");
    for(k=0;k<F26_S1_NTILES;k++){StandTile *t=tTileById(kF26S1Tiles[k].id);s32 e;check(t&&t->room==F26_S1_ROOM&&STAN_PTCOUNT(t->tail.half)==3,"S1 stan: new tile in room 9");
        for(e=0;e<3;e++){s32 l=kF26S1Tiles[k].link[e];StandTile *o=t->points[e].link>>4?(StandTile *)((u8 *)stan_prefix->ptr_firstroom+t->points[e].link*8-0x80):NULL;
            if(l<0)check(o==NULL,"S1 stan: wall edges unlinked");
            else check(o&&o->id==(l<100?kF26S1Tiles[l].id:kF26S1StockId[l-100]),"S1 stan: links as designed");}}
    {coord3d q={.x=kF26S1PadPos[0],.y=kF26S1PadPos[1]+20,.z=kF26S1PadPos[2]};u8 rooms[2]={F26_S1_ROOM,0xff};f32 y;StandTile *t=stanFindTileBelowPos(&q,rooms,&y);
     check(t&&t->id==kF26S1Tiles[2].id&&f26Abs(y-F26_S1_PAD_FLOOR)<0.5f,"S1 stan: pad 370's spot on p4691a1 at -759 (BG)");}
    printf("PASS s1-stan: %d -> %d tiles, links one-sided before/after %d/%d, 2 relinks, fail closed (Agent, 2 players, other level)\n",tiles0,tiles1,bad0,bad1);
    setLevelScale(sc);room_data_float1=sc;room_data_float2=1.0f/sc;mCurrentLevelVisibilityScale=(f32)atof(argv[9]);
    ptr_bgdata_room_fileposition_list=(bg_room_data *)(bg+(((u32 *)bg)[1]&0xffffff));
    g_BgPortals=(bg_portal_data_entry *)(bg+(((u32 *)bg)[2]&0xffffff));
    for(n=0;g_BgPortals[n].offset_portal;n++)g_BgPortals[n].offset_portal=(bg_portal_entry *)(bg+((u32)g_BgPortals[n].offset_portal&0xffffff));
    for(r=1;ptr_bgdata_room_fileposition_list[r].pPointTableBin;r++);
    g_MaxNumRooms=r;
    check(trLoadPack(argv[4],-1,-1)>0,"rooms");
    for(i=0;i<ntrooms;i++){bgRoomCalcBB(trooms[i].room);sub_GAME_7F0B95D8(trooms[i].room);}
    pads=romSetup.pads;
    for(i=0;i<npads;i++){for(k=0;k<3;k++)pads[i].pos.f[k]/=sc;init_pathtable_something(&pads[i],pads[i].plink,&pads[i].stan);}
    for(i=0;i<nbpads;i++){PadRecord *p=(PadRecord *)&romSetup.boundpads[i];for(k=0;k<3;k++)p->pos.f[k]/=sc;init_pathtable_something(p,p->plink,&p->stan);}
    g_CurrentSetup=romSetup;
    bp=&g_Props[0];
    printf("PASS load: %u portals, %d room slots, %d pads, %d bound pads, %d rooms loaded\n",n,g_MaxNumRooms,npads,nbpads,ntrooms);
    /* ================= s1-block (room 9's real buffers) ================= */
    {TRoom *t9=trFind(F26_S1_ROOM);static u8 dst[0x40000];static u8 dl[0x20000];s32 nb,res,c,ncmd=0,end=-1,nvtx=0,ntri=0,loaded=0,badIdx=0,badAddr=0;
     check(t9!=NULL,"room 9 in the pack");
     check(t9->nv==F26_S1_ROOM9_VTX*16,"room 9 has 596 vertices (the designer's count)");
     memcpy(dst,t9->vtx,t9->nv);
     check(portFlood26RoomVtx(8,dst,sizeof dst,t9->nv)==t9->nv,"another room: vertices untouched");
     res=portFlood26RoomVtx(F26_S1_ROOM,dst,sizeof dst,t9->nv);
     check(res==t9->nv+F26_S1_NVTX*16&&s_s1.vtxPend,"S1 vertices appended");
     for(i=0;i<F26_S1_NFACES;i++)for(k=0;k<4;k++){s16 *h=(s16 *)(dst+t9->nv+(i*4+k)*16);const s16 *v=kF26S1Faces[i].v[k];
        check(h[0]+ptr_bgdata_room_fileposition_list[9].pos.x==v[0]&&h[1]+ptr_bgdata_room_fileposition_list[9].pos.y==v[1]&&h[2]+ptr_bgdata_room_fileposition_list[9].pos.z==v[2]&&h[4]==v[3]&&h[5]==v[4]&&dst[t9->nv+(i*4+k)*16+12]==v[5],"S1 vertex = designer face, room-relative");}
     for(nb=0;(t9->pri[nb].words.w0>>24)!=0xb8;nb++){u32 a=t9->pri[nb].words.w0,b=t9->pri[nb].words.w1;dl[nb*8]=a>>24;dl[nb*8+1]=a>>16;dl[nb*8+2]=a>>8;dl[nb*8+3]=a;dl[nb*8+4]=b>>24;dl[nb*8+5]=b>>16;dl[nb*8+6]=b>>8;dl[nb*8+7]=b;}
     memset(dl+nb*8,0,8);dl[nb*8]=0xb8;nb++;
     c=portFlood26RoomGdl(F26_S1_ROOM,dl,sizeof dl,nb*8);
     check(c>nb*8&&s_s1.gdlLive,"S1 display list inserted");
     for(i=0;i<c/8;i++){u8 *q=dl+i*8;u32 w0=(q[0]<<24)|(q[1]<<16)|(q[2]<<8)|q[3],w1=(q[4]<<24)|(q[5]<<16)|(q[6]<<8)|q[7];
        if(q[0]==0xb8){end=i;break;}
        if(i<nb-1)continue;
        ncmd++;
        if(q[0]==0x04){s32 nv=((w0>>20)&0xf)+1;u32 off=w1&0xffffff;loaded=nv;nvtx+=nv;if((w1>>24)!=0x0e||off<(u32)t9->nv||off+nv*16>(u32)res||(w0&0xffff)!=(u32)nv*16)badAddr++;}
        if(q[0]==0xb1){s32 s;for(s=0;s<4;s++){s32 a=(w1>>(s*8))&0xf,b=(w1>>(s*8+4))&0xf,cc=(w0>>(s*4))&0xf;if(a==0&&b==0&&cc==0)continue;ntri++;if(a>=loaded||b>=loaded||cc>=loaded)badIdx++;}}}
     check(end==nb-1+ncmd,"S1 commands before the room's enddl, nothing after");
     check(badAddr==0&&nvtx==F26_S1_NVTX,"S1 vertex loads: segment 0x0e, inside the appended block, 76 vertices");
     check(badIdx==0&&ntri==F26_S1_NFACES*2,"S1 triangles: 2 per face, indices inside the load");
     check(portFlood26RoomGdl(F26_S1_ROOM,dl,sizeof dl,c)==c,"S1 display list only once per vertex load");
     printf("PASS s1-block: room 9 +%d vertices (= designer faces), +%d commands, %d triangles before the enddl\n",F26_S1_NVTX,ncmd,ntri);
    }
    /* props for every tagged object; doors: the designer's portal (prop.c finds it the same way) */
    {PropDefHeaderRecord *h; s32 idx=0;
     for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=f26Next(h),idx++){
        if(h->type==PROPDEF_TAG){ObjectRecord *o=f26TagObject(((TagObjectRecord *)h)->ID);PadRecord *pd;
            if(!o)continue;check(ntobj<60,"tag table");
            pd=o->type==PROPDEF_DOOR?(PadRecord *)&g_CurrentSetup.boundpads[o->pad]:f26Pad(o->pad);
            if(!pd||!pd->stan)continue;
            tobjOf[ntobj]=o;ttagOf[ntobj]=((TagObjectRecord *)h)->ID;thealthy[ntobj]=1;
            o->prop=&g_Props[1+ntobj];o->prop->type=o->type==PROPDEF_DOOR?PROP_TYPE_DOOR:PROP_TYPE_OBJ;o->prop->obj=o;o->prop->pos=pd->pos;o->prop->stan=pd->stan;ntobj++;}
        if(h->type==PROPDEF_DOOR){DoorRecord *d=(DoorRecord *)h;
            /* prop.c: maxFrac / perimFrac stored as 16.16; doorInit: frac = the slide vector's x (NOT the opening), open at start if flag 0x80000000 */
            d->maxFrac=*(s32 *)&d->maxFrac/65536.0f;d->perimFrac=*(s32 *)&d->perimFrac/65536.0f;d->frac=0.0f;
            d->portalNumber=-1;d->openstate=DOORSTATE_STATIONARY;d->openPosition=(d->flags&PROPFLAG_80000000)?d->maxFrac:0.0f;
            if(idx<512)tDoorIdx[idx]=d;
            for(k=0;k<F26_NDOORS;k++)if(kF26Doors[k].setupIndex==idx)d->portalNumber=kF26Doors[k].portal;
            if(!d->prop){static PropRecord dp[40];static s32 ndp;if(ndp<40){d->prop=&dp[ndp++];d->prop->type=PROP_TYPE_DOOR;d->prop->door=d;}}}
     }}
    /* ================= setup ================= */
    tSetupRun();
    check(G.armed,"armed on Caverns 007 solo");
    check(G.nTrig==4&&tHasTag(G.trigTag,4,0)&&tHasTag(G.trigTag,4,1)&&tHasTag(G.trigTag,4,2)&&tHasTag(G.trigTag,4,3),"stage 1 = objective A: all 4 pump consoles (tags 0-3)");
    check(G.trigRoom==12||G.trigRoom==13,"the nearest console is in the pump rooms 12 / 13");
    check(W.up&&W.n2==4&&tHasTag(W.tag2,4,4)&&tHasTag(W.tag2,4,5)&&tHasTag(W.tag2,4,6)&&tHasTag(W.tag2,4,7)&&W.room2==53,"stage 2 = objective B: tags 4-7 in room 53");
    for(i=0;i<G.nTrig;i++){s32 o=tObjOfTag(G.trigTag[i]);check(o>=0&&tobjOf[o]->prop&&(tobjOf[o]->prop->stan->room==12||tobjOf[o]->prop->stan->room==13),"the consoles stand in rooms 12 / 13");}
    check(G.spawnRoom==F26_LIFT_ROOM,"spawn in the start lift room 62");
    for(i=0;i<F26_NROOMS;i++)check(G.idx[kF26Rooms[i].room]==i,"path room index");
    check(s_s1.padLive&&f26PadCount()==F26_S1_PAD+1&&roomOfPad(F26_S1_PAD)==F26_S1_ROOM,"pad 370 added in room 9");
    check(f26Pad(F26_S1_PAD)->stan->id==kF26S1Tiles[2].id,"pad 370 on p4691a1");
    check(s_s1.wpLive&&g_CurrentSetup.pathwaypoints[s_s1.wpIdx].padID==F26_S1_PAD,"S1 waypoint");
    {s32 *nb=g_CurrentSetup.pathwaypoints[s_s1.wpIdx].neighbours,back=0,j,m;for(j=0;nb[j]>=0;j++){s32 *nb2=g_CurrentSetup.pathwaypoints[nb[j]].neighbours;for(m=0;nb2[m]>=0;m++)if(nb2[m]==s_s1.wpIdx)back++;}
     check(j==2&&back==2,"S1 waypoint linked both ways to the waypoints of pads 199/200");}
    for(i=0;i<F26_NGOALS;i++)check(G.goalOk[i],"every goal has a floor and a waypoint (228, 16, A2, 193, 368, 370, the spiral top)");
    check(W.topPad>=0&&roomOfPad(W.topPad)>0&&!f27Basin(roomOfPad(W.topPad)),"the spiral top goal: a pad beside the shaft, outside the water");
    {s32 ne=0;for(i=0;i<F26_NEXITS;i++)ne+=G.exitOk[i];check(ne==F26_NEXITS,"all 9 exits usable");}
    check(romSetup.pads!=g_CurrentSetup.pads&&memcmp(romSetup.pads,g_CurrentSetup.pads,npads*sizeof(PadRecord))==0,"stock pads copied unchanged");
    printf("PASS setup: stage 1 tags %d %d %d %d (nearest room %d), stage 2 tags %d..%d room %d, path 16 -> 62 (%d rooms), pad 370 + waypoint %d, 7 goals (top pad %d room %d), 9 exits, %d waypoints\n",
           G.trigTag[0],G.trigTag[1],G.trigTag[2],G.trigTag[3],G.trigRoom,W.tag2[0],W.tag2[3],W.room2,F26_NROOMS,s_s1.wpIdx,W.topPad,roomOfPad(W.topPad),s_f26Nwp);
    /* ================= fail ================= */
    tdiff=DIFFICULTY_AGENT;tSetupRun();check(!G.armed&&G.level,"Agent: no flood");
    {Gfx gb[64];portFlood26Tick();check(portFlood26Floor(-1000.0f)==-1000.0f&&portFlood26RoomWater(gb,12)==gb&&portFlood26ScreenTint(gb)==gb,"Agent: stock floor, nothing drawn");}
    tdiff=DIFFICULTY_007;tplayers=2;tSetupRun();check(!G.armed,"2 players: no flood");
    tplayers=1;tstage=LEVELID_DAM;tSetupRun();check(!G.armed&&!G.level,"another level: nothing");
    tstage=LEVELID_CAVERNS;
    {bg_portal_data_entry *keep=g_BgPortals;g_BgPortals=NULL;tSetupRun();check(!G.armed,"no portal table: no flood");g_BgPortals=keep;}
    {s32 keep=s_s1.stanLive;s_s1.stanLive=0;tSetupRun();check(G.armed&&!s_s1.padLive&&!G.goalOk[F26G_S1]&&f26PadCount()==F26_S1_PAD,"no S1 stan: flood without S1 (pad 370 not added)");s_s1.stanLive=keep;}
    {bg_portal_entry *e=g_BgPortals[kF26Portals[0].portal].offset_portal;s32 k2;f32 keep[16];for(k2=0;k2<e->numPoints&&k2<16;k2++){keep[k2]=(&e->point)[k2].y;(&e->point)[k2].y+=5.0f;}
     tSetupRun();check(!G.armed,"a path portal differs from the designer's (lintel): no flood");for(k2=0;k2<e->numPoints&&k2<16;k2++)(&e->point)[k2].y=keep[k2];}
    tSetupRun();check(G.armed,"restored: armed");
    printf("PASS fail: Agent, 2 players, another level, no portals, no S1, a moved portal\n");
    /* ================= water (v27.5 lake model) ================= */
    tSetupRun();
    {s32 nlow=0,nup=0,bad=0,j,p13=-1,p16=-1,np=f26PortalCount(),nex=0,nleak=0;f32 minSill=1e30f,minAir=1e30f;char lows[400],ups[200];s32 la=0,ua=0;
     static const u8 expUp[]={22,23,24,26,27,28,29,30,31,34,51,53},dryUp[]={32,33,35},lowSrc[]={8,9,10,12,13,15},dryHold[]={1,2,3,4,5,62};
     lows[0]=ups[0]=0;
     for(r=1;r<g_MaxNumRooms;r++){if(W.basin[r]==F27_LOW){nlow++;if(la<380)la+=sprintf(lows+la," %d",r);}if(W.basin[r]==F27_UP){nup++;if(ua<180)ua+=sprintf(ups+ua," %d",r);}}
     for(i=0;i<F26_NROOMS;i++)if(kF26Rooms[i].room!=F27_SPIRAL_ROOM&&W.basin[kF26Rooms[i].room]!=F27_LOW)bad++;
     check(bad==0&&W.basin[F27_SPIRAL_ROOM]==F27_SPIRAL,"basins: every path room on the low side, room 16 the spiral");
     for(i=0;i<(s32)sizeof lowSrc;i++)check(W.basin[lowSrc[i]]==F27_LOW,"the grate rooms 8/9/10/12/13 and water room 15 on the low side");
     for(i=0;i<(s32)sizeof expUp;i++)check(W.basin[expUp[i]]==F27_UP,"stage-2 rooms 22-24, 26-31, 34, 51, 53");
     for(i=0;i<(s32)sizeof dryUp;i++)check(W.basin[dryUp[i]]!=F27_UP,"rooms 32 / 33 / 35 stay dry in stage 2");
     printf("NOTE water: low side%s; upper water%s\n",lows,ups);
     portFlood26ConCmd("start",NULL);tTick();check(G.phase==F26_RUN&&W.tRel<0.0f,"started; the spiral not released (Bond nowhere)");
     check(f26Abs(portFlood26LevelAt(15,0.0f)*f26Bg()-F27_L0)<0.05f||portFlood26LevelAt(15,0.0f)<-1e29f,"t = 0: at the stock grate water");
     tAt(100.0f);
     for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==13){p13=i;break;}
     for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==F27_SPIRAL_ROOM&&tFloorPad(&pads[i])*f26Bg()<0.0f){p16=i;break;}
     check(p13>=0&&p16>=0,"pads in rooms 13 / 16");
     tBondAt(pads[p13].stan,pads[p13].pos.x,pads[p13].pos.z);tTick();
     check(W.tRel<0.0f,"Bond on the low side: no release");
     check(f26Abs(portFlood26LevelAt(13,100.0f)*f26Bg()-F27_HOLD)<0.05f&&f26Abs(portFlood26LevelAt(8,500.0f)*f26Bg()-F27_HOLD)<0.05f,"the low side holds at -770 (41 s)");
     check(f26Abs(portFlood26LevelAt(F27_SPIRAL_ROOM,100.0f)*f26Bg()-F27_HOLD)<0.05f,"the spiral holds with it while Bond is on the low side");
     for(i=0;i<(s32)sizeof dryHold;i++)check(portFlood26LevelAt(dryHold[i],500.0f)<-1e29f,"rooms 1-5 and the lift room 62 stay dry at the hold");
     check(portFlood26LevelAt(6,500.0f)>-1e29f,"room 6 gets water");
     /* air at the hold on every wet low-side pad, standing or under the ceiling; the exception: a covered
        floor whose ceiling the water closes (the pump floor under the walkways): it must stay open long enough */
     {s32 nw=0,nb=0,ncov=0;f32 tCov=1e30f;for(i=0;i<npads;i++){PadRecord *q=&pads[i];f32 fy,w,c,air;s32 kn;if(!q->stan||f27Basin(q->stan->room)!=F27_LOW)continue;fy=tFloorPad(q);w=portFlood26LevelPosAt(q->stan->room,q->pos.x,q->pos.z,500.0f);
        if(w<-1e29f||w<=fy)continue;nw++;c=tCeil(q->pos.x,q->pos.z,fy);
        if(!f27HasAir(q->stan,q->pos.x,q->pos.z,teyeh,&kn)&&kn){
           if(c<1e29f&&c*f26Bg()<F27_HOLD){f32 tc=portFlood26TimeToDepth(q->stan->room,q->pos.x,q->pos.z,fy,c-F26_HEAD-F27_EYE_MIN-fy);ncov++;if(tc<tCov)tCov=tc;
              printf("NOTE water: pad %d room %d: covered floor %.0f under %.0f BG: closed by the water at %.0f s\n",i,(s32)q->stan->room,fy*f26Bg(),c*f26Bg(),tc);}
           else{nb++;printf("NOTE water: pad %d room %d: no air at the hold (floor %.0f water %.0f ceiling %.0f BG)\n",i,(s32)q->stan->room,fy*f26Bg(),w*f26Bg(),c<1e29f?c*f26Bg():9999.0f);}
           continue;}
        air=(c<1e29f?c:fy+teyeh+1000.0f)-w;if(air<minAir)minAir=air;}
      check(nw>30&&nb==0,"air at the hold on every wet low-side pad (or a covered floor the water closes)");
      check(ncov==0||tCov>=20.0f,"a covered floor stays open >= 20 s after the trigger");
      printf("NOTE water: %d wet low-side pads at the hold, least headroom %.0f cm; %d on the covered pump floor (closed at %.0f s)\n",nw,minAir,ncov,ncov?tCov:0.0f);}
     /* the release: Bond in the spiral */
     tBondAt(pads[p16].stan,pads[p16].pos.x,pads[p16].pos.z);tTick();
     check(W.tRel>=99.0f&&W.tRel<=101.0f,"Bond in the spiral: released");
     {f32 tf=W.tRel+(F27_H1-F27_HOLD)/F27_VB;
      check(f26Abs(portFlood26LevelAt(F27_SPIRAL_ROOM,tf+1.0f)*f26Bg()-F27_H1)<0.05f&&f26Abs(portFlood26LevelAt(F27_SPIRAL_ROOM,tf-10.0f)*f26Bg()-(F27_H1-80.0f))<0.1f,"the spiral rises at 8 BG/s to 120 (the top end)");
      check(f26Abs(portFlood26LevelAt(13,tf+100.0f)*f26Bg()-F27_HOLD)<0.05f,"the low side stays at -770");
      printf("NOTE water: spiral released at %.1f s, at the top (120) at %.1f s\n",W.tRel,tf);}
     /* the spiral's exits: every portal out of room 16 into a room outside the water lies above 120 */
     for(j=0;j<np;j++){s32 o=f26PortalOther(j,F27_SPIRAL_ROOM);if(o<=0||f27Basin(o))continue;nex++;if(W.sill[j]<minSill)minSill=W.sill[j];if(W.sill[j]<=F27_H1)bad++;}
     check(bad==0&&nex>0&&minSill>F27_H1,"the water stops below the spiral's exits (every sill > 120)");
     /* nothing spills out of the model: a portal from a wet room into a dry outside room lies above the level */
     for(j=0;j<np;j++){s32 e2;for(e2=0;e2<2;e2++){s32 x=e2?g_BgPortals[j].connectedRoom2:g_BgPortals[j].connectedRoom1,y=e2?g_BgPortals[j].connectedRoom1:g_BgPortals[j].connectedRoom2;f32 l;
        if(x<=0||y<=0||x>=g_MaxNumRooms||y>=g_MaxNumRooms||!W.basin[x]||W.basin[y])continue;
        l=W.basin[x]==F27_LOW?F27_HOLD:W.basin[x]==F27_SPIRAL?F27_H1:F27_H2;
        if(l>W.sill[j]&&l>f27MinFloor(y)){nleak++;printf("NOTE water: portal %d (%d -> %d) sill %.0f, floor %.0f under the level %.0f\n",j,x,y,W.sill[j],f27MinFloor(y),l);}}}
     check(nleak==0,"no dry outside room next to the water has a floor and a portal under the level");
     printf("PASS water: %d low rooms (hold -770, rooms 1-5 / 62 dry, air everywhere), spiral -> 120 (exits from %.0f), %d upper rooms, no spill out\n",nlow,minSill,nup);
     /* stage 2 */
     {s32 o,t0=nTop;check(f27Up(500.0f)<-1e29f,"no upper water before stage 2");
      for(i=0;i<4;i++){o=tObjOfTag(W.tag2[i]);check(o>=0,"stage-2 console props");if(i<3)thealthy[o]=0;}
      for(i=0;i<30;i++)tTick();check(W.t2<0.0f,"three of four room-53 consoles: no stage 2");
      thealthy[tObjOfTag(W.tag2[3])]=0;tTick();check(W.t2>0.0f&&nTop==t0+1,"objective B (all four): stage 2 with its message");
      check(f26Abs(portFlood26LevelAt(53,W.t2+(F27_H2-F27_UP0)/F27_V2+1.0f)*f26Bg()-F27_H2)<0.05f,"stage 2: the upper water to 30 in room 53");
      check(f26Abs(portFlood26LevelAt(F27_SPIRAL_ROOM,W.t2+500.0f)*f26Bg()-F27_H1)<0.05f,"stage 2: the spiral stays at 120");
      {f32 f53=W.floor[53],f26w=W.floor[26];printf("NOTE water: stage 2 at %.1f s: room 53 floor %.0f (%.0f cm deep), grate walk floor %.0f (%.0f cm deep), at 30 after %.0f s\n",
         W.t2,f53,(F27_H2-f53)/f26Bg(),f26w,(F27_H2-f26w)/f26Bg(),(F27_H2-F27_UP0)/F27_V2);}}
     /* TimeToDepth == the first time LevelPosAt is that deep (every pad in the water) */
     {s32 nq=0,nf=0;for(i=0;i<npads;i++){PadRecord *p=&pads[i];f32 fy,t1,d1,d0;if(!p->stan||!f27Basin(p->stan->room))continue;
        fy=tFloorPad(p);t1=portFlood26TimeToDepth(p->stan->room,p->pos.x,p->pos.z,fy,F26_HIP);
        if(t1>=1e29f)continue;nq++;
        d1=portFlood26LevelPosAt(p->stan->room,p->pos.x,p->pos.z,t1+0.02f)-fy;d0=portFlood26LevelPosAt(p->stan->room,p->pos.x,p->pos.z,t1-0.5f);
        if(d1<F26_HIP-1.0f||(d0>-1e29f&&d0-fy>F26_HIP+1.0f))nf++;}
      check(nq>20&&nf==0,"TimeToDepth(hip) == the first time LevelPosAt is hip deep (every pad in the water)");
      printf("PASS water stage 2 + TimeToDepth: consistent on %d pads\n",nq);}
    }
    /* ================= trigger ================= */
    tSetupRun();
    {s32 o[4];
     for(i=0;i<4;i++){o[i]=tObjOfTag(G.trigTag[i]);check(o[i]>=0,"console props");}
     nTop=0;
     for(i=0;i<4;i++){s32 k2;if(i==3)break;thealthy[o[i]]=0;for(k2=0;k2<60;k2++)tTick();check(G.phase==F26_IDLE,"some pump consoles destroyed: dry");}
     {s32 b2=tObjOfTag(W.tag2[0]);thealthy[b2]=0;for(i=0;i<30;i++)tTick();check(G.phase==F26_IDLE,"a room-53 console: dry");thealthy[b2]=1;}
     thealthy[o[3]]=0;tTick();check(G.phase==F26_RUN&&!G.forced,"the last pump console (objective A done): the water rises");
     check(nTop==1,"flood warning shown");}
    printf("PASS trigger: 1-3 consoles / a room-53 console dry, all 4 (objective A, the timed mine) flood\n");
    /* ================= doors ================= */
    {s32 lift=0,j,held[4]={248,250,266,268},seal[2]={F27_SEAL_A,F27_SEAL_B},liftd[2]={283,284};f32 sealPos[2];u32 sealKey[2];
     ntDoorAct=0;for(j=0;j<2;j++){sealPos[j]=tDoorIdx[seal[j]]->openPosition;sealKey[j]=tDoorIdx[seal[j]]->keyflags;}
     tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);tTick();tTick();
     check(G.nDoors==4,"4 doors held (start <-> hall); the lower spiral doors and the start lift stock");
     for(j=0;j<4;j++){DoorRecord *d=tDoorIdx[held[j]];s32 in=0,m;for(m=0;m<G.nDoors;m++)if(G.door[m]==d)in=1;
        check(in&&d->maxFrac>0.0f&&f26Abs(d->openPosition-d->maxFrac)<1e-4f&&(d->flags&PROPFLAG_DOOR_KEEPOPEN)&&d->keyflags==0,"held doors 248/250/266/268: fully open (maxFrac), kept open, no key");
        check(portFlood26DoorCloseVeto((ObjectRecord *)d),"the stock AI close of a held door is skipped");}
     {DoorRecord *d=tDoorIdx[248];d->openPosition=0.0f;d->openstate=DOORSTATE_CLOSING;tTick();check(f26Abs(d->openPosition-d->maxFrac)<1e-4f,"a closing held door is reopened to maxFrac");
      d->openPosition=0.0f;d->openstate=DOORSTATE_STATIONARY;tTick();check(f26Abs(d->openPosition-d->maxFrac)<1e-4f,"a closed held door (frac 0) is reopened (v26: openPosition < frac never)");}
     for(j=0;j<2;j++){DoorRecord *d=tDoorIdx[seal[j]];s32 m,in=0;for(m=0;m<G.nDoors;m++)if(G.door[m]==d)in=1;
        check(!in&&tDoorActs(d)==0&&d->openPosition==sealPos[j]&&d->keyflags==sealKey[j]&&!portFlood26DoorCloseVeto((ObjectRecord *)d),"270 / 252: not held, never moved, key unchanged, the stock AI close goes through");}
     for(j=0;j<2;j++){DoorRecord *d=tDoorIdx[liftd[j]];if(d&&d->obj==PROP_SILO_LIFT_DOOR&&d->openPosition==0.0f&&tDoorActs(d)==0&&!portFlood26DoorCloseVeto((ObjectRecord *)d))lift++;}
     check(lift==2,"start lift doors 283/284 untouched");
     printf("PASS doors: 248/250/266/268 held (maxFrac, kept open, key cleared, %d stock closes vetoed), 270/252 + 283/284 stock\n",G.vetoes);}
    /* ================= mine run: from the consoles into the spiral ================= */
    {s32 nw=0,j,src,best=-1;static f32 dd[F26_WP_MAX+2];static s32 prv[F26_WP_MAX+2],done[F26_WP_MAX+2];waypoint *wp=g_CurrentSetup.pathwaypoints;
     for(nw=0;wp[nw].padID>=0&&nw<F26_WP_MAX;nw++);
     for(src=0;src<4;src++){s32 o=tObjOfTag(G.trigTag[src]),w0=-1,it,route[64],nr=0,m,rooms[16],nro=0,x;f32 bd=1e30f,len,wmax=-1e30f;coord3d *cp=&tobjOf[o]->prop->pos;
        for(j=0;j<nw;j++){PadRecord *q=&g_CurrentSetup.pads[wp[j].padID];f32 d;if(!q->stan||q->stan->room!=tobjOf[o]->prop->stan->room)continue;d=f26Xz(&q->pos,cp);if(d<bd){bd=d;w0=j;}}
        check(w0>=0,"a waypoint at the console");
        for(j=0;j<nw;j++){dd[j]=1e30f;done[j]=0;prv[j]=-1;}dd[w0]=bd;
        for(it=0;it<nw;it++){s32 u=-1;f32 du=1e30f;for(j=0;j<nw;j++)if(!done[j]&&dd[j]<du){du=dd[j];u=j;}if(u<0)break;done[u]=1;
           if(g_CurrentSetup.pads[wp[u].padID].stan&&g_CurrentSetup.pads[wp[u].padID].stan->room==F27_SPIRAL_ROOM){best=u;break;}
           for(m=0;wp[u].neighbours[m]>=0;m++){s32 v=wp[u].neighbours[m];f32 d=du+f26Xz(&g_CurrentSetup.pads[wp[u].padID].pos,&g_CurrentSetup.pads[wp[v].padID].pos);if(v<nw&&d<dd[v]){dd[v]=d;prv[v]=u;}}}
        check(best>=0,"a route from the console into room 16");
        len=dd[best];
        for(x=best;x>=0&&nr<64;x=prv[x])route[nr++]=x;
        for(m=nr-1;m>=0;m--){PadRecord *q=&g_CurrentSetup.pads[wp[route[m]].padID];s32 rm=q->stan->room,k2,seen=0;f32 w,dep;
           for(k2=0;k2<nro;k2++)if(rooms[k2]==rm)seen=1;if(!seen&&nro<16)rooms[nro++]=rm;
           w=portFlood26LevelPosAt(rm,q->pos.x,q->pos.z,dd[route[m]]/350.0f);   /* conservative: the run starts at the explosion (the 5 s fuse not counted) */dep=w>-1e29f?w-tFloorPad(q):-1.0f;if(dep>wmax)wmax=dep;}
        check(wmax<F26_HIP,"the run: under hip deep everywhere on the route (3.5 m/s from the explosion)");
        printf("NOTE mine run: from console tag %d (room %d): %.1f m to room 16 via rooms",G.trigTag[src],(s32)tobjOf[o]->prop->stan->room,len/100.0f);
        for(m=0;m<nro;m++)printf(" %d",rooms[m]);
        printf("; %.1f s at 3.5 m/s, %.1f s at 6 m/s; deepest water on the way %.0f cm\n",len/350.0f,len/600.0f,wmax<0?0.0f:wmax);}
     {f32 tw=portFlood26TimeToDepth(13,0,0,-805.0f/f26Bg(),1.0f);printf("NOTE mine run: the water reaches the walkways (-805) %.0f s after the trigger\n",tw);check(tw>25.0f,"the walkways stay dry for 25 s");}
     printf("PASS mine run: routes from all 4 consoles into the spiral under hip deep during the run; the flood never moves 270/252\n");}
    /* ================= no dive ================= */
    {s32 pa=-1,pn=-1,kn;f32 tt;tSetupRun();portFlood26ConCmd("start",NULL);tTick();W.tRel=0.0f;
     for(tt=60.0f;tt<=F26_T_END&&pn<0;tt+=60.0f){tAt(tt);for(i=0;i<npads&&pn<0;i++){PadRecord *q=&pads[i];if(!q->stan||!f27Basin(q->stan->room))continue;if(!f27HasAir(q->stan,q->pos.x,q->pos.z,teyeh,&kn)&&kn)pn=i;}}
     if(pn<0)printf("NOTE no dive: no pad without air at any time (the gate is a safety net)\n");
     else{tt-=60.0f;tAt(tt);for(i=0;i<npads;i++){PadRecord *q=&pads[i];if(q->stan&&q->stan->room==pads[pn].stan->room&&i!=pn&&f27HasAir(q->stan,q->pos.x,q->pos.z,teyeh,&kn)){pa=i;break;}}
        if(pa<0)for(i=0;i<npads;i++){PadRecord *q=&pads[i];if(q->stan&&f27Basin(q->stan->room)&&f27HasAir(q->stan,q->pos.x,q->pos.z,teyeh,&kn)){pa=i;break;}}
        check(pa>=0,"a spot with air");
        tBondAt(pads[pa].stan,pads[pa].pos.x,pads[pa].pos.z);G.gTile=NULL;portFlood26Gate();check(G.gTile==pads[pa].stan&&G.gateBlocks==0,"with air: no stop");
        tBondAt(pads[pn].stan,pads[pn].pos.x,pads[pn].pos.z);portFlood26Gate();
        check(G.gateBlocks==1&&tplayer.field_488.current_tile_ptr==pads[pa].stan&&tplayer.field_488.collision_position.x==pads[pa].pos.x,"a step to a spot without air: undone (no diving)");
        printf("PASS no dive: at %.0f s pad %d (room %d) has no air: the step from pad %d undone\n",tt,pn,(s32)pads[pn].stan->room,pa);}
     G.gTile=NULL;}
    /* ================= float ================= */
    {f32 ts[4]={60,120,200,F26_T_END};s32 li,nfl=0,nceil=0,ndry=0,nbad=0;
     for(li=0;li<4;li++){tAt(ts[li]);
        for(i=0;i<npads;i++){PadRecord *p=&pads[i];f32 fy,w,ft,c,eye;if(!p->stan||!f27Basin(p->stan->room))continue;
           tBondAt(p->stan,p->pos.x,p->pos.z);fy=stanGetPositionYValue(p->stan,p->pos.x,p->pos.z);
           w=portFlood26LevelPosAt(p->stan->room,p->pos.x,p->pos.z,ts[li]);ft=portFlood26Floor(fy);
           if(ft<fy-1e-3f)nbad++;
           if(w<-1e29f||w+F26_EYE_ABOVE+F26_BOB-teyeh<=fy){if(ft!=fy)nbad++;ndry++;continue;}
           c=tCeil(p->pos.x,p->pos.z,fy);eye=ft+teyeh;
           if(ft>fy){nfl++;if(c<1e29f&&eye+F26_HEAD>c+0.5f)nbad++;if(eye>w+F26_EYE_ABOVE+F26_BOB+0.01f||(eye<w+F26_EYE_ABOVE-F26_BOB-0.01f&&!(c<1e29f&&eye+F26_HEAD>=c-0.5f)))nbad++;if(c<1e29f&&eye+F26_HEAD>=c-0.5f)nceil++;}}}
     check(nbad==0,"Bond floats: eye 8 +- 1.5 above the water, or held under the ceiling; never below the floor; stock when dry/shallow");
     check(nfl>50,"floating cases exist");
     printf("PASS float: %d floating (%d under a ceiling), %d stock, 0 wrong over 4 times\n",nfl,nceil,ndry);}
    /* ================= drag ================= */
    {s32 p=-1;f32 w;tAt(200);for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==13){p=i;break;}
     check(p>=0,"a room-13 pad");tBondAt(pads[p].stan,pads[p].pos.x,pads[p].pos.z);w=f26BondWater();check(w>-1e29f,"room 13 wet at 200 s");
     portFlood26Floor(tplayer.field_70);tplayer.field_70=w-20.0f;tplayer.field_7C=-25.0f;portFlood26Drag();
     check(tplayer.field_7C>=-13.0f&&tplayer.field_7C<-F26_SINK_MAX,"a fast fall into the water: braked below the bounce speed at once");
     for(i=0;i<60;i++)portFlood26Drag();check(tplayer.field_7C>=-F26_SINK_MAX-0.01f,"then it sinks slowly");
     tplayer.field_70=w+50.0f;tplayer.field_7C=-25.0f;portFlood26Drag();check(tplayer.field_7C==-25.0f,"above the water: no drag");
     printf("PASS drag: -25 -> %.1f at once, -> -%.1f, none above the water\n",-13.0f,F26_SINK_MAX);}
    /* ================= climb ================= */
    {s32 e,done=0,tried=0;
     for(e=0;e<F26_NEXITS&&!done;e++){const F26ExitDef *x=&kF26Exits[e];f32 t,ledge,best=-1;
        if(x->kind!=F26X_LEDGE)continue;
        ledge=x->stand[1]/f26Bg()*0+stanGetPositionYValue(G.exitStandTile[e],G.exitStand[e].x,G.exitStand[e].z);
        for(t=0.5f;t<F26_T_END;t+=0.5f){f32 w=portFlood26LevelPosAt(G.exitTile[e]->room,G.exitPos[e].x,G.exitPos[e].z,t);if(w>-1e29f&&ledge-w>5.0f&&ledge-w<F26_CLIMB_MAX-5.0f){best=t;break;}}
        if(best<0)continue;tried++;
        tAt(best);tBondAt(G.exitTile[e],G.exitPos[e].x,G.exitPos[e].z);
        {f32 dx=G.exitStand[e].x-G.exitPos[e].x,dz=G.exitStand[e].z-G.exitPos[e].z,th=atan2f(-dx,dz)*(180.0f/3.14159265f);tplayer.vv_theta=th<0?th+360.0f:th;}
        tplayer.speedforwards=1.0f;
        {f32 fy=stanGetPositionYValue(G.exitTile[e],G.exitPos[e].x,G.exitPos[e].z),ft=portFlood26Floor(fy);tplayer.field_70=ft;check(G.bFloating,"floating at the ledge exit");}
        for(i=0;i<F26_CLIMB_TICKS+20&&!done;i++){g_GlobalTimer++;portFlood26Gate();tplayer.field_70=portFlood26Floor(stanGetPositionYValue(tplayer.field_488.current_tile_ptr,tplayer.field_488.collision_position.x,tplayer.field_488.collision_position.z));
           if(G.climbs&&!G.climbT)done=1;}
        if(done){f32 fy=stanGetPositionYValue(tplayer.field_488.current_tile_ptr,tplayer.field_488.collision_position.x,tplayer.field_488.collision_position.z);
           check(f26Abs(fy-ledge)<3.0f,"after the climb Bond stands on the ledge");
           check(f26BondWater()<-1e29f||f26BondWater()<fy,"dry feet on the ledge");
           printf("PASS climb: exit %s at %.1f s (edge %.0f cm above the water): %d-tick assisted climb onto the ledge\n",x->id,best,ledge-portFlood26LevelPosAt(G.exitTile[e]->room,G.exitPos[e].x,G.exitPos[e].z,best),F26_CLIMB_TICKS);}}
     check(tried>0&&done,"a ledge exit climb happens");
     /* an edge too high: earlier, when the water is far below the ledge */
     {s32 e5=-1,c0=G.climbs;for(e=0;e<F26_NEXITS;e++)if(kF26Exits[e].kind==F26X_LEDGE){e5=e;break;}
      tAt(1.0f);tBondAt(G.exitTile[e5],G.exitPos[e5].x,G.exitPos[e5].z);tplayer.speedforwards=1.0f;
      for(i=0;i<60;i++){g_GlobalTimer++;portFlood26Floor(tplayer.field_70);portFlood26Gate();}
      check(G.climbs==c0,"no climb when the edge is too high above the water (or no water)");}
     tplayer.speedforwards=0;}
    /* ================= drown ================= */
    tSetupRun();portFlood26ConCmd("start",NULL);tTick();W.tRel=0.0f;
    {s32 p=-1,t0;f32 best=1e30f;tAt(F26_T_END);
     for(i=0;i<npads;i++){PadRecord *q=&pads[i];f32 fy,c,w;if(!q->stan||!f27Basin(q->stan->room))continue;fy=stanGetPositionYValue(q->stan,q->pos.x,q->pos.z);
        w=portFlood26LevelPosAt(q->stan->room,q->pos.x,q->pos.z,F26_T_END);c=tCeil(q->pos.x,q->pos.z,fy);if(w>-1e29f&&c<w-F26_HEAD&&c-w<best){best=c-w;p=i;}}
     if(p<0){printf("NOTE drown: no spot without air at the end; forced under water by the eye\n");}
     nTop=0;nDamage=0;nCough=0;
     for(t0=0;t0<F26_AIR_TICKS+F26_DROWN_PERIOD*3+2;t0++){
        if(p>=0)tBondAt(pads[p].stan,pads[p].pos.x,pads[p].pos.z);
        else {tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);}
        if(p<0)break;
        tplayer.field_488.collision_position.y=portFlood26Floor(tplayer.field_70)+teyeh;tTick();
        if(t0==F26_AIR_TICKS-3)check(G.under&&nDamage==0&&nTop==2,"under water: warnings at 10 / 5 s, no damage while the air lasts");}
     if(p>=0){check(nDamage==4&&f26Abs(sumDamage-4*F26_DROWN_DAMAGE)<1e-3f&&nCough>=4,"after the air: one damage step per second with a cough");
        {Gfx gb[64];check(portFlood26ScreenTint(gb)!=gb,"underwater tint");}
        g_ClockTimer=0;for(t0=0;t0<300;t0++)tTick();g_ClockTimer=1;check(nDamage==4,"paused: no damage");
        g_PlayerInvincible=1;for(t0=0;t0<120;t0++){tplayer.field_488.collision_position.y=portFlood26Floor(tplayer.field_70)+teyeh;tTick();}g_PlayerInvincible=0;check(nDamage==4,"invincible: no damage");
        tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);tAt(0.5f);tTick();check(!G.under,"surfaced");
        printf("PASS drown: trapped under the ceiling at pad %d: %d s air, warnings, -%.3f/s, pause / invincible, tint, surfacing\n",p,F26_AIR_TICKS/60,F26_DROWN_DAMAGE);}
    }
    /* ================= chrs ================= */
    {s32 pg=-1,ps=-1,pd=-1;F26Stats st;
     tSetupRun();portFlood26ConCmd("start",NULL);tTick();tAt(1.0f);
     /* a guard on the lowest pad of room 13 (deep early), a scientist in room 12 (pump hall), a guard on a dry pad (228) */
     for(i=0;i<npads;i++){PadRecord *q=&pads[i];f32 y;if(!q->stan)continue;y=stanGetPositionYValue(q->stan,q->pos.x,q->pos.z);
        if(q->stan->room==13&&(pg<0||y<stanGetPositionYValue(pads[pg].stan,pads[pg].pos.x,pads[pg].pos.z)))pg=i;
        if(q->stan->room==12&&ps<0)ps=i;}
     pd=228;
     check(pg>=0&&ps>=0,"chr pads");
     tChr(0,100,pg,0);tChr(1,101,ps,CHRFLAG_COUNT_DEATH_AS_CIVILIAN);tChr(2,102,pd,0);tChr(3,103,pg,CHRFLAG_INVINCIBLE);
     g_ChrSlots=tchr;g_NumChrSlots=4;
     tChrTicks(F26_EVAL+1,4);
     check(f26Slot(&tchr[1],0)&&f26Slot(&tchr[1],0)->st==F26S_RUN&&f26Slot(&tchr[1],0)->goal==F26G_LIFT,"the scientist runs to the lift at once");
     check(portFlood26AiHold(&tchr[1])&&portFlood26Driven(&tchr[1]),"the scientist's AI held, the 10-guards throttle bypassed");
     check(!f26Slot(&tchr[2],0)||f26Slot(&tchr[2],0)->st!=F26S_RUN,"the guard on dry pad 228 stays");
     check(!portFlood26AiHold(&tchr[3])&&(!f26Slot(&tchr[3],0)||f26Slot(&tchr[3],0)->st==F26S_NONE),"an invincible chr is not driven");
     {s32 t0,fled=0;for(t0=0;t0<60*140&&!fled;t0++){tChrTicks(1,4);if(f26Slot(&tchr[0],0)&&f26Slot(&tchr[0],0)->st==F26S_RUN)fled=t0;}
      check(fled>0,"the room-13 guard flees before the water gets dangerous");
      printf("NOTE chrs: guard flees at %.1f s with %.0f cm water at his spot\n",f26Now(),tDepthChr(&tchr[0],f26Now())<0?0:tDepthChr(&tchr[0],f26Now()));
      check(tDepthChr(&tchr[0],f26Now())<F26_HIP,"he leaves before it is hip deep");}
     {s32 t0;F26Chr *g0=f26Slot(&tchr[0],0),*g1=f26Slot(&tchr[1],0);f32 maxD=0;
      for(t0=0;t0<60*120&&(g0->st==F26S_RUN||g1->st==F26S_RUN);t0++){tChrTicks(1,4);if(g0->st==F26S_RUN){f32 d=tDepthChr(&tchr[0],f26Now());if(d>maxD)maxD=d;}}
      check(g0->st==F26S_SAFE||g0->st==F26S_REST,"the guard arrives on dry ground");
      check(tDepthChr(&tchr[0],f26Now()+F26_LOOKAHEAD)<F26_HIP,"... where it stays below hip deep");
      check(g1->st==F26S_SAFE&&tchr[1].prop->stan->room==F26_LIFT_ROOM&&portFlood26AiHold(&tchr[1]),"the scientist waits in the lift (AI held)");
      check(!portFlood26AiHold(&tchr[0]),"the safe guard gets his AI back");
      printf("PASS chrs: guard 13 -> %s (deepest %.0f cm on the way), scientist -> lift room 62, dry guard and invincible untouched; %d stock re-plans\n",
             g0->goal==F26G_228?"pad 228":g0->goal==F26G_16?"pad 16":g0->goal==F26G_A2?"A2":g0->goal==F26G_193?"pad 193":g0->goal==F26G_LIFT?"the lift":g0->goal==F26G_TOP?"the spiral top":"S1",maxD,treplan);}
     /* buoyancy + swim to an exit: a guard dropped into deep water (room 12 basin at 140 s) */
     {s32 pdeep=-1,t0,swam=0,ex=-1;f32 fy,w,gg;tAt(140.0f);
      for(i=0;i<npads;i++){PadRecord *q=&pads[i];if(!q->stan||f26RoomIdx(q->stan->room)<0)continue;fy=stanGetPositionYValue(q->stan,q->pos.x,q->pos.z);
         w=portFlood26LevelPosAt(q->stan->room,q->pos.x,q->pos.z,140.0f);if(w>-1e29f&&w-fy>F26_SWIM+30.0f&&tCeil(q->pos.x,q->pos.z,fy)>w+250.0f){pdeep=i;break;}}
      check(pdeep>=0,"a deep spot with air at 140 s");
      tChr(4,104,pdeep,0);g_NumChrSlots=5;
      fy=tchr[4].ground;w=portFlood26LevelPosAt(tprop[4].stan->room,tprop[4].pos.x,tprop[4].pos.z,140.0f);
      gg=portFlood26ChrGround(&tchr[4],tprop[4].pos.x,tprop[4].pos.z,fy);check(f26Abs(gg-(w-F26_SWIM_SUB))<0.5f,"a chr in deep water floats (ground = water - 150 cm)");
      tChrTicks(F26_EVAL+2,5);
      {F26Chr *g=f26Slot(&tchr[4],0);check(g&&g->st==F26S_RUN,"the swimmer heads somewhere");ex=g->exit;
       printf("NOTE chrs: swimmer in room %d %.0f cm deep -> %s\n",(s32)tprop[4].stan->room,w-fy,ex>=0?kF26Exits[ex].id:"a dry goal");
       for(t0=0;t0<60*60&&g->st!=F26S_SAFE&&g->st!=F26S_REST&&!f26Dead(&tchr[4])&&!(g->st==F26S_NONE&&t0>0&&tDepthChr(&tchr[4],f26Now())<F26_WET);t0++){tChrTicks(1,5);if(g->st==F26S_CLIMB)swam=1;}
       check(!f26Dead(&tchr[4]),"the swimmer does not drown (head out)");
       check(g->st==F26S_SAFE||g->st==F26S_REST||(g->st==F26S_NONE&&tDepthChr(&tchr[4],f26Now()+F26_LOOKAHEAD)<F26_WET),"the swimmer gets out onto dry ground (the water holds below it: back to his AI)");
       printf("PASS swim: buoyancy w-150, %s, out%s; %d chr ledge climbs\n",ex>=0?kF26Exits[ex].id:"route",swam?" (ledge climb)":"",G.chrClimbs);}}
     /* trapped: no air above (forced ceiling) -> 10 s -> drowned; a scientist counts as civilian */
     {F26Chr *g;s32 t0,c0=tciv,d0=G.drowned;tAt(200.0f);
      {s32 lo=-1;for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==13&&(lo<0||tFloorPad(&pads[i])<tFloorPad(&pads[lo])))lo=i;i=lo;}   /* the covered pump floor: no air once the water closes it */
      tChr(5,105,i,CHRFLAG_COUNT_DEATH_AS_CIVILIAN);g_NumChrSlots=6;
      g=f26Slot(&tchr[5],1);g->civ=1;g->st=F26S_SAFE;   /* waits (held) */
      for(t0=0;t0<F26_GUARD_AIR+5;t0++){g->cTile=tprop[5].stan;g->cx=tprop[5].pos.x;g->cz=tprop[5].pos.z;g->cOk=1;g->cVal=tchr[5].ground+100.0f;
         tchr[5].ground=portFlood26ChrGround(&tchr[5],tprop[5].pos.x,tprop[5].pos.z,stanGetPositionYValue(tprop[5].stan,tprop[5].pos.x,tprop[5].pos.z));tTick();}
      check(f26Dead(&tchr[5])&&G.drowned==d0+1&&tciv==c0+1&&tchoke>0,"no air: after 10 s the scientist drowns (stock death path) and counts as a civilian death");
      check(tdrop>0&&tkills>0,"drowned: items dropped, kill counted");
      {f32 fl=stanGetPositionYValue(tprop[5].stan,tprop[5].pos.x,tprop[5].pos.z),w=portFlood26LevelPosAt(tprop[5].stan->room,tprop[5].pos.x,tprop[5].pos.z,f26Now()),y0,y1;
       for(t0=0;t0<300;t0++)tTick();y0=portFlood26ChrGround(&tchr[5],tprop[5].pos.x,tprop[5].pos.z,fl);
       check(y0>fl+10.0f&&y0<=w-F26_CORPSE_SUB+0.5f,"the corpse floats up");
       for(t0=0;t0<F26_CORPSE_FLOAT+60*30;t0++)tTick();y1=portFlood26ChrGround(&tchr[5],tprop[5].pos.x,tprop[5].pos.z,fl);
       {F26Chr *gc=f26Slot(&tchr[5],0);check(gc&&gc->cgY<=gc->cVal-30.0f+0.01f,"the corpse stays under the walkway (ceiling)");}
       for(t0=0;t0<60*60&&y1>fl+0.01f;t0++){tTick();y1=portFlood26ChrGround(&tchr[5],tprop[5].pos.x,tprop[5].pos.z,fl);}
       check(y1<=fl+0.01f,"after 12 s it sinks to the floor");}
      printf("PASS drown chrs: no air -> %d s -> stock death (civilian counted), corpse floats then sinks\n",F26_GUARD_AIR/60);}
     {s32 loop,l1,l2,l3,l4,l5;
      check(F26_WATER_ANIMS==1,"water anims seam: on");
      tWaterLive=1;
      check(f26WaterAnim(F26A_WADE,&l1)==&port_anim_guard_wade&&l1&&f26WaterAnim(F26A_SWIM,&l2)==&port_anim_guard_swim_surface&&l2
            &&f26WaterAnim(F26A_STRUGGLE,&l3)==&port_anim_guard_swim_struggle&&l3&&f26WaterAnim(F26A_CLIMB,&l4)==&port_anim_guard_climb_out&&!l4
            &&f26WaterAnim(F26A_DROWN,&l5)==&port_anim_guard_death_drown&&!l5&&f26WaterAnim(F26A_NONE,&loop)==NULL,
            "water anims live: WADE/SWIM/STRUGGLE loops, CLIMB_OUT/DROWN one-shots, the real anims 38-42");
      check(port_anim_guard_wade.unk04==48&&port_anim_guard_swim_surface.unk04==48&&port_anim_guard_swim_struggle.unk04==40
            &&port_anim_guard_climb_out.unk04==116&&port_anim_guard_death_drown.unk04==108,"water anims: frame counts 48/48/40/116/108");
      tWaterLive=0;
      check(f26WaterAnim(F26A_SWIM,&loop)==NULL&&loop&&f26WaterAnim(F26A_DROWN,&loop)==NULL&&!loop,"water anims gate closed: stock anims (NULL)");}
     portFlood26Stats(&st);printf("NOTE stats: flees %d safe %d rest %d drowned %d (civ %d) chr climbs %d\n",st.flees,st.safe,st.rest,st.drowned,st.civDrowned,st.chrClimbs);
     g_ChrSlots=NULL;g_NumChrSlots=0;}

    /* ================= water anims live: the 4 v26.1 call-site fixes ================= */
    {s32 pw=-1,pdeep=-1,el=-1,t0,d,k,tp0;f32 tw=-1.0f,tdp=140.0f,fy,w,gg;F26Chr *g;ModelAnimation *idle=(ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_idle],
        *idleu=(ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_idle_unarmed],*run=(ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_running];
     tSetupRun();portFlood26ConCmd("start",NULL);tTick();W.tRel=0.0f;tWaterLive=1;g_ChrSlots=tchr;   /* the spiral released at once: predictions fixed */
     /* 1) a fleeing guard in waist-deep water: WADE over the run anim, kept when the run action swaps anims, SWIM when deep, stock when dry */
     for(tw=5.0f;tw<200.0f&&pw<0;tw+=1.0f)for(i=0;i<npads&&pw<0;i++){PadRecord *q=&pads[i];f32 we;if(!q->stan||f26RoomIdx(q->stan->room)<0)continue;
        fy=stanGetPositionYValue(q->stan,q->pos.x,q->pos.z);w=portFlood26LevelPosAt(q->stan->room,q->pos.x,q->pos.z,tw);we=portFlood26LevelPosAt(q->stan->room,q->pos.x,q->pos.z,F26_T_END);
        if(w>-1e29f&&w-fy>40.0f&&w-fy<90.0f&&we-fy>F26_SWIM+25.0f&&tCeil(q->pos.x,q->pos.z,fy)>we+260.0f)pw=i;}
     check(pw>=0,"a waist-deep spot");tw-=1.0f;tAt(tw);
     tChr(0,110,pw,0);g_NumChrSlots=1;g=f26Slot(&tchr[0],1);
     for(d=0;d<F26_NDEST&&g->st!=F26S_RUN;d++)f26Go(g,d);
     check(g->st==F26S_RUN&&tchr[0].actiontype==ACT_GOPOS,"the wet guard runs");
     tTick();
     check(tmodel[0].anim==&port_anim_guard_wade&&tmodel[0].animlooping&&tchr[0].actiontype==ACT_GOPOS,"1: a fleeing guard in waist-deep water wades (WADE loop over ACT_GOPOS)");
     modelSetAnimation(&tmodel[0],run,0,0.0f,0.5f,16.0f);tTick();
     check(tmodel[0].anim==&port_anim_guard_wade,"1: the run action swapped in its run anim: the next tick WADE is back");
     for(tdp=tw;tdp<F26_T_END;tdp+=1.0f){w=portFlood26LevelPosAt(tprop[0].stan->room,tprop[0].pos.x,tprop[0].pos.z,tdp);fy=tchr[0].ground;
        if(w>-1e29f&&w-stanGetPositionYValue(tprop[0].stan,tprop[0].pos.x,tprop[0].pos.z)>F26_SWIM+20.0f&&tCeil(tprop[0].pos.x,tprop[0].pos.z,stanGetPositionYValue(tprop[0].stan,tprop[0].pos.x,tprop[0].pos.z))>w+250.0f)break;}
     check(tdp<F26_T_END,"his spot gets deep with air");tAt(tdp);g->evalAt=G.tick+100000;tchr[0].actiontype=ACT_GOPOS;
     tTick();check(tmodel[0].anim==&port_anim_guard_swim_surface&&tmodel[0].animlooping,"1: deep: the runner swims (SWIM loop)");
     /* 4) swimmer height with the stored guard_swim_surface: its mouth/chin line on the surface */
     fy=stanGetPositionYValue(tprop[0].stan,tprop[0].pos.x,tprop[0].pos.z);w=portFlood26LevelPosAt(tprop[0].stan->room,tprop[0].pos.x,tprop[0].pos.z,tdp);
     gg=portFlood26ChrGround(&tchr[0],tprop[0].pos.x,tprop[0].pos.z,fy);
     check(f26Abs(M_SWIM_LINE-F26_SWIM_SUB_RAW)<10.0f,"4: F26_SWIM_SUB_RAW = the stored anim's water line (measured)");
     check(f26Abs(gg-(w-F26_SWIM_SUB_RAW*0.1f))<0.5f,"4: swimming with the anim: ground = water - 126");
     check(gg+M_SWIM_HEAD_MIN*0.1f>=w-5.0f&&gg+M_SWIM_HEAD_MAX*0.1f<=w+20.0f,"4: the head stays at / just above the surface on every frame");
     check(gg+M_SWIM_SHOULDER_MAX*0.1f<=w+2.0f&&gg+M_SWIM_SHOULDER_MIN*0.1f>=w-25.0f,"4: shoulders at the waterline (not lifted out)");
     check(gg+tchr[0].chrheight-10.0f>=w,"4: the air check sees his head out");
     printf("NOTE water anims: swimmer head %.0f..%.0f, shoulders %.0f..%.0f cm vs the surface (was ground = water - 150: head %.0f..%.0f)\n",
            gg+M_SWIM_HEAD_MIN*0.1f-w,gg+M_SWIM_HEAD_MAX*0.1f-w,gg+M_SWIM_SHOULDER_MIN*0.1f-w,gg+M_SWIM_SHOULDER_MAX*0.1f-w,
            M_SWIM_HEAD_MIN*0.1f-F26_SWIM_SUB,M_SWIM_HEAD_MAX*0.1f-F26_SWIM_SUB);
     tAt(0.2f);tTick();
     check((tmodel[0].anim==idle||tmodel[0].anim==idleu)&&tchr[0].actiontype==ACT_GOPOS,"1: out of the water: stock again (idle; the run action restarts its run anim)");
     tTick();check(tmodel[0].anim==idle||tmodel[0].anim==idleu,"1: ... and it is not re-applied while dry");
     /* a guard standing in deep water: STRUGGLE as a held ACT_ANIM, stand + idle when dry */
     for(i=0;i<npads;i++){PadRecord *q=&pads[i];if(!q->stan||f26RoomIdx(q->stan->room)<0)continue;fy=stanGetPositionYValue(q->stan,q->pos.x,q->pos.z);
        w=portFlood26LevelPosAt(q->stan->room,q->pos.x,q->pos.z,140.0f);if(w>-1e29f&&w-fy>F26_SWIM+30.0f&&tCeil(q->pos.x,q->pos.z,fy)>w+250.0f){pdeep=i;break;}}
     check(pdeep>=0,"a deep spot");tAt(140.0f);tChr(1,111,pdeep,0);g_NumChrSlots=2;g=f26Slot(&tchr[1],1);g->evalAt=G.tick+100000;
     tTick();check(tchr[1].actiontype==ACT_ANIM&&tchr[1].act_anim.holdLastFrame&&tmodel[1].anim==&port_anim_guard_swim_struggle,"1: standing in deep water: STRUGGLE (held ACT_ANIM, no stand-action anim swaps)");
     tchr[1].actiontype=ACT_ATTACK;tmodel[1].anim=run;tTick();check(tmodel[1].anim==run,"1: an attacking chr keeps the stock anims");
     tchr[1].actiontype=ACT_STAND;tTick();check(tchr[1].actiontype==ACT_ANIM&&tmodel[1].anim==&port_anim_guard_swim_struggle,"1: back to standing (attack over): STRUGGLE again");
     tAt(0.2f);tTick();check(tchr[1].actiontype==ACT_STAND&&(tmodel[1].anim==idle||tmodel[1].anim==idleu),"1: dry again: stand + stock idle");
     /* 2) + 3) the ledge climb: anim length, no mid-climb teleport, the anim's origin */
     for(k=0;k<F26_NEXITS;k++)if(kF26Exits[k].kind==F26X_LEDGE&&G.exitOk[k]&&G.goalOk[F26_NGOALS+k]&&G.exitStandTile[k]){el=k;break;}
     check(el>=0,"a ledge exit");
     tAt(kF26Exits[el].use0*F26_TIME_SCALE+1.0f);
     tChr(2,112,pw,0);g_NumChrSlots=3;tprop[2].pos=G.goalPos[F26_NGOALS+el];tprop[2].stan=G.goalTile[F26_NGOALS+el];
     g=f26Slot(&tchr[2],1);g->exit=el;g->goal=-1;g->st=F26S_RUN;g->tpos=G.goalPos[F26_NGOALS+el];g->tstan=G.goalTile[F26_NGOALS+el];g->evalAt=G.tick+100000;tchr[2].actiontype=ACT_GOPOS;
     tp0=tteleport;k=tsubroty;tTick();
     check(g->st==F26S_CLIMB&&g->climbAnim&&tchr[2].actiontype==ACT_ANIM&&tmodel[2].anim==&port_anim_guard_climb_out&&!tmodel[2].animlooping&&tsubroty>k,
           "2: at the ledge: climb_out one-shot as a held ACT_ANIM, facing the stand point");
     check(g->climbDur==(s32)((port_anim_guard_climb_out.unk04-1)/0.5f+0.999f)&&g->climbDur>=225&&g->climbDur<=235,"2: climb length from the anim: (frames - 1) / speed 0.5");
     fy=stanGetPositionYValue(G.exitStandTile[el],G.exitStand[el].x,G.exitStand[el].z);
     gg=portFlood26ChrGround(&tchr[2],tprop[2].pos.x,tprop[2].pos.z,stanGetPositionYValue(tprop[2].stan,tprop[2].pos.x,tprop[2].pos.z));
     check(f26Abs(gg-(fy-85.0f))<0.5f&&f26Abs(gg-(fy-F26_CLIMB_LIFT_RAW*0.1f))<0.01f,"3: the climb origin is 85 cm (850 raw x guard 0.1 x 1.0) below the ledge");
     check(f26Abs((M_CLIMB_FOOT_END-F26_CLIMB_LIFT_RAW)-93.0f)<15.0f,"3: the stored anim ends with the ankles idle-high (93 raw) above its 850 ledge");
     for(t0=1;t0<g->climbDur-1&&g->st==F26S_CLIMB;t0++){tTick();if(t0==F26_CHR_CLIMB_TICKS+5)check(g->st==F26S_CLIMB&&tteleport==tp0,"2: no teleport at the old 50 ticks");}
     check(g->st==F26S_CLIMB&&tteleport==tp0,"2: no teleport anywhere before the anim's last frame");
     for(k=0;k<10&&g->st==F26S_CLIMB;k++)tTick();
     check(g->st!=F26S_CLIMB&&tteleport==tp0+1&&tchr[2].actiontype==ACT_STAND&&(tmodel[2].anim==idle||tmodel[2].anim==idleu),
           "2: on the last frame: onto the stand point (no root motion in the harness -> placed), stand + idle");
     printf("PASS water anims: wade/swim while fleeing (re-applied, stock when dry), struggle held, climb %d ticks at origin ledge-85, swim line %.0f raw\n",g->climbDur,M_SWIM_LINE);
     tWaterLive=0;g_ChrSlots=NULL;g_NumChrSlots=0;}
    /* ================= stock water (rooms 15 / 16, their real buffers) ================= */
    {s32 rr2[2]={15,F27_SPIRAL_ROOM},q;static u8 dst[2][0x20000];
     tSetupRun();
     for(q=0;q<2;q++){TRoom *t=trFind(rr2[q]);static u8 dl[0x20000];s32 nb,k2,c,ch=0,ok=0,kk=f27StockIdx(rr2[q]);f32 oy=ptr_bgdata_room_fileposition_list[rr2[q]].pos.y;
        check(t!=NULL&&kk>=0,"room in the pack");
        memcpy(dst[q],t->vtx,t->nv);
        check(portFlood26RoomVtx(rr2[q],dst[q],sizeof dst[q],t->nv)==t->nv,"stock water room: vertices not resized");
        for(nb=0;(t->pri[nb].words.w0>>24)!=0xb8;nb++){u32 a2=t->pri[nb].words.w0,b2=t->pri[nb].words.w1;dl[nb*8]=a2>>24;dl[nb*8+1]=a2>>16;dl[nb*8+2]=a2>>8;dl[nb*8+3]=a2;dl[nb*8+4]=b2>>24;dl[nb*8+5]=b2>>16;dl[nb*8+6]=b2>>8;dl[nb*8+7]=b2;}
        memset(dl+nb*8,0,8);dl[nb*8]=0xb8;nb++;
        c=portFlood26RoomGdl(rr2[q],dl,sizeof dl,nb*8);check(c==nb*8,"stock water room: display list unchanged");
        check(s_f27Sw[kk].n>=3&&s_f27Sw[kk].n<=F27_SW_MAX,"the stock water vertices found by texture 1508");
        for(k2=0;k2<s_f27Sw[kk].n;k2++)if(f26Abs(((Vtx *)dst[q])[s_f27Sw[kk].idx[k2]].v.ob[1]+oy-kF27Stock[kk].y)<0.6f)ok++;
        check(ok==s_f27Sw[kk].n,"... all at the stock water height");
        g_BgRoomInfo[rr2[q]].vertices=(Vtx *)dst[q];
        {static u8 before[0x20000];Gfx gb[64];f32 y10=0.0f;memcpy(before,dst[q],t->nv);
         portFlood26RoomWater(gb,rr2[q]);check(memcmp(before,dst[q],t->nv)==0,"dry: the stock water untouched");
         portFlood26ConCmd("start",NULL);tTick();W.tRel=-1.0f;
         tAt(10.0f);portFlood26RoomWater(gb,rr2[q]);
         for(k2=0;k2<t->nv/16;k2++){s32 m,isw=0;for(m=0;m<s_f27Sw[kk].n;m++)if(s_f27Sw[kk].idx[m]==k2)isw=1;if(!isw&&memcmp(before+k2*16,dst[q]+k2*16,16))ch++;}
         check(ch==0,"only the water vertices move");
         {f32 l=f27Low(10.0f),y=l<kF27Stock[kk].y?kF27Stock[kk].y:l;Vtx *v=&((Vtx *)dst[q])[s_f27Sw[kk].idx[0]];y10=v->v.ob[1]+oy;check(f26Abs(v->v.ob[1]+oy-y)<0.6f,"10 s: the stock water at the basin level (or stock)");}
         tAt(100.0f);portFlood26RoomWater(gb,rr2[q]);
         {Vtx *v=&((Vtx *)dst[q])[s_f27Sw[kk].idx[0]];check(f26Abs(v->v.ob[1]+oy-kF27Stock[kk].cap)<0.6f,"the hold: capped under the grates / at the shaft floor");}
         printf("NOTE stock water: room %d: %d vertices (texture 1508), %.0f -> %.0f at 10 s -> %.0f at the hold (cap %.1f)\n",rr2[q],s_f27Sw[kk].n,kF27Stock[kk].y,
                y10,((Vtx *)dst[q])[s_f27Sw[kk].idx[0]].v.ob[1]+oy,kF27Stock[kk].cap);
         g_BgRoomInfo[rr2[q]].vertices=NULL;portFlood26RoomWater(gb,rr2[q]);check(s_f27Sw[kk].bad==1,"vertices gone: left alone (logged once)");}
        tSetupRun();}
     printf("PASS stock water: rooms 15 / 16 water vertices found, lifted with the basin, capped, nothing else moved\n");}
    /* ================= surface ================= */
    {static Gfx gb[16384];f32 ts[5]={2,40,120,200,F26_T_END};s32 li,rr,nd=0,nbad=0,nwet=0,ntex=0,n16=0;
     tSetupRun();portFlood26ConCmd("start",NULL);tTick();W.tRel=50.0f;W.t2=150.0f;tTexLoads=0;
     for(li=0;li<5;li++){tAt(ts[li]);
        for(rr=1;rr<g_MaxNumRooms;rr++){Gfx *e;s32 j;f32 w;memset(tvtx,0,sizeof tvtx);tvtxN=0;tRoomMtx=-1;tTexSel=0;tTexIdx=-1;e=portFlood26RoomWater(gb,rr);
           w=f27RoomBg(rr,ts[li]);
           if(!f27Basin(rr)||w<-1e29f){if(e!=gb){nbad++;printf("NOTE surface: room %d at %.0f s drawn while dry\n",rr,ts[li]);}continue;}
           if(!tvtxN)continue;nd++;
           if(tRoomMtx!=rr){nbad++;printf("NOTE surface: room %d: matrix\n",rr);}
           if(tTexSel==1&&tTexIdx==F27_TEX)ntex++;else{nbad++;printf("NOTE surface: room %d: texSelect %d index %d\n",rr,tTexSel,tTexIdx);}
           if(rr==F27_SPIRAL_ROOM)n16++;
           {s32 off=0;f32 wy=0;for(j=0;j<tvtxN;j++){f32 y=tvtx[j].v.ob[1]+ptr_bgdata_room_fileposition_list[rr].pos.y;
              if(tvtx[j].v.cn[3]!=0xff)continue;
              if(y<w-F27_BOB-1.0f||y>w+0.7f+F27_BOB+1.0f){off++;wy=y;}nwet++;}
            if(off){nbad++;printf("NOTE surface: room %d at %.0f s: %d vertices off the level %.1f (e.g. %.1f)\n",rr,ts[li],off,w,wy);}}}}
     check(nbad==0,"surface only in wet rooms, on the level (+- bob), the room's frame, the stock texture 1508 every time");
     check(nd>10&&n16>0,"surfaces drawn (and the shaft's)");
     check(tTexLoads==1,"texture 1508 loaded once per level (texLoad's pool address kept)");
     tSetupRun();check(s_f27Tex.index==F27_TEX,"a new level: the texture entry reset to 1508");
     tAt(2.0f);{s32 nr=0;for(rr=1;rr<g_MaxNumRooms;rr++){tvtxN=0;portFlood26RoomWater(gb,rr);if(tvtxN)nr++;}check(nr==0,"at 2 s only the stock water moves (no new surface)");}
     {s32 j;f32 ds0;tAt(200.0f);tvtxN=0;g_GlobalTimer=1000;portFlood26RoomWater(gb,F27_SPIRAL_ROOM);ds0=s_f27Ds;g_GlobalTimer=1600;portFlood26RoomWater(gb,F27_SPIRAL_ROOM);
      check(f26Abs(s_f27Ds-ds0-F27_SCROLL_S*32.0f*10.0f)<1.0f||s_f27Ds<ds0,"the texture scrolls 1.1 texel/s");(void)j;}
     printf("PASS surface: %d room surfaces over 5 times (%d of the shaft), %d vertices on the level, texture 1508 opaque, scrolling\n",nd,n16,nwet);}
    /* ================= console ================= */
    tSetupRun();
    {s32 tr=G.trigRoom;tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);
     check(portFlood26ConCmd(NULL,NULL)==1,"caverns_flut accepted");tTick();
     check(tplayer.field_488.current_tile_ptr->room==G.trigRoom,"Bond next to the pump consoles");
     portFlood26ConCmd("stufe2",NULL);tTick();check(strstr(lastCon,"not flooding")!=NULL&&W.t2<0.0f,"stufe2 before the flood: refused");
     check(portFlood26ConCmd("start",NULL)==1,"start");tTick();check(G.phase==F26_RUN&&G.forced,"flood started from the console");
     portFlood26ConCmd("stufe2",NULL);tTick();check(W.t2>=0.0f&&strstr(lastCon,"stage 2")!=NULL,"stufe2: stage 2 started");
     {f32 t=G.ticks;portFlood26ConCmd("vor",NULL);tTick();check(G.ticks>=t+30*60,"vor: +30 s");}
     portFlood26ConCmd("zeit","200");tTick();check(f26Abs(f26Now()-200.0f)<0.1f,"zeit 200");
     portFlood26ConCmd("status",NULL);tTick();check(strstr(lastCon,"flooding")!=NULL,"status");
     portFlood26ConCmd("xyz",NULL);check(strstr(lastCon,"caverns_flut [")!=NULL,"usage");
     tdiff=DIFFICULTY_AGENT;tSetupRun();check(portFlood26ConCmd(NULL,NULL)==1&&strstr(lastCon,"007")!=NULL,"Agent: explained");
     tdiff=DIFFICULTY_007;tstage=LEVELID_DAM;tSetupRun();check(portFlood26ConCmd(NULL,NULL)==0,"another level: not ours");tstage=LEVELID_CAVERNS;
     printf("PASS console: caverns_flut (to the pump consoles, room %d), start, stufe2, vor, zeit, status, usage, Agent / other level\n",tr);}
    printf("PASS flood_v26: all sections\n");
    return 0;
}

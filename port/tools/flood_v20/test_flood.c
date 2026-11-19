/* flood_v20: offline real-ROM test of port_flood20.c (the Caverns pump hall
 * flood). NOT the game. Production setup / stan / BG converters, the real
 * bg.c (bgTestBulletHitBackground) and stan.c, every Caverns room loaded
 * (rooms_cave.pack via control_v14/troom.h). Engine pieces the flood calls
 * (objects, doors, guard hit reactions, damage, sound, HUD) are recorded.
 * Sections:
 *   setup     what the content search finds on Caverns 007 (trigger pumps,
 *             hall, doorway, shaft, dam portal, heights) + the fail-closed
 *             cases (Agent, 2 players, another level, broken setup)
 *   trigger   one pump / other pumps: dry; both trigger pumps: flood
 *   rise      the timeline (milestones, monotonic, stops at the top, pause)
 *   doors     dam door locked only once Bond is inside, the hall-shaft doors
 *             held open, the lock undone by a restart without a reload
 *   air       the vertical air test == an independent all-room triangle ray
 *   float     buoyancy on every flooded pad at several water heights
 *   gate      no way down from the shaft (every shaft pad pair), always out
 *             of the hall; a walk down the ramp stops at the water
 *   drown     breath, warnings, damage steps, invincible, pause, surfacing
 *   guards    under water: three hit reactions, the last kills; dry: nothing
 *   surface   per-room grids: only flooded rooms with the level inside, no
 *             overlap between flooded rooms, vertices inside the room
 *   console   caverns_flut / start / vor / status */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/port_flood20.c"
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
static char lastCon[256];
void portConPrintf(s32 s,const char *fmt,...){va_list ap;va_start(ap,fmt);vsnprintf(lastCon,sizeof lastCon,fmt,ap);va_end(ap);printf("CON: %s\n",lastCon);}
void portConLogf(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);}
void ge_dbg_vec(const char *t,const f32 *v,s32 n){}
char *tokenFind(s32 index,const char *str){return NULL;}
void *portAllocHigh(u32 n){return calloc(1,n);}
ChrRecord *g_ChrSlots; s32 g_NumChrSlots; bool g_PlayerInvincible; s32 g_FogSkyIsEnabled=1; s32 display_upper_text_window;
ALBank *g_musicSfxBufferPtr; PropRecord g_Props[64]; static s16 tpIdx[2]={-1,-1}; s16 *ptr_list_object_lookup_indices=tpIdx;
static s32 nTop, nSplash, nCough, nDamage, nDoorAct, nHits; static f32 sumDamage;
void hudmsgTopShow(char *s){nTop++;display_upper_text_window=0;}
s32 portLangCfg(void){return 0;}
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b,s16 id,ALSoundState *st){if(id==HIT_BULLET_WATER_SFX)nSplash++;if(id==COUGH_SFX)nCough++;return NULL;}
void record_damage_kills(f32 a,f32 x,f32 z,s32 pl,s32 arm){nDamage++;sumDamage+=a;check(arm==0&&pl==-1,"drowning damage: no attacker, armour not used");}
static f32 teyeh=159.0f; f32 bondviewGetPlayerDuckingHeightRelated(struct player *p){return teyeh;}
f32 gunItemGetDestructionAmount(ITEM_IDS it){return 0.0f;}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **st,f32 f,bool b){return TRUE;}
static Vtx tvtx[4096]; static s32 tvtxN; Vtx *dynAllocateVertices(s32 n){Vtx *v;if(tvtxN+n>4096)return NULL;v=&tvtx[tvtxN];tvtxN+=n;return v;}
static s32 tRoomMtx; Gfx *applyRoomMatrixToDisplayList(Gfx *g,s32 room){tRoomMtx=room;return g;}
u32 osVirtualToPhysical(void *p){return (u32)p;}   /* the port's identity shim */
s16 viGetViewLeft(void){return 0;} s16 viGetViewTop(void){return 0;} s16 viGetViewWidth(void){return 320;} s16 viGetViewHeight(void){return 240;}
/* objects: every tagged setup object gets a prop; doors get their portal (prop.c: the portal at the door) */
static s32 thealthy[64]; static ObjectRecord *tobjOf[64]; static s32 ttagOf[64]; static s32 ntobj;
ObjectRecord *objFindByTagId(s32 tag){s32 i;for(i=0;i<ntobj;i++)if(ttagOf[i]==tag)return tobjOf[i];return NULL;}
bool objIsHealthy(ObjectRecord *o){s32 i;for(i=0;i<ntobj;i++)if(tobjOf[i]==o)return thealthy[i];return TRUE;}
void doorActivate(DoorRecord *d,DOORSTATE st){nDoorAct++;if(st==DOORSTATE_OPENING){d->openPosition=d->frac;}else if(st==DOORSTATE_CLOSING){d->openPosition=0.0f;}d->openstate=DOORSTATE_STATIONARY;}
bool handles_shot_actors(ChrRecord *c,s32 part,coord3d *v,s32 w,bool pl){nHits++;check(part==HIT_CHEST&&!pl,"guard drowning: chest reaction, not the player's");if(c->damage>=c->maxdamage)c->actiontype=ACT_DIE;return TRUE;}
/* lightfixture.c check_if_imageID_is_light, verbatim (bg.c ray picks prefer lamps) */
bool check_if_imageID_is_light(s32 imageID){return imageID==IMAGE_WALL_LAMP||imageID==IMAGE_203_LIGHT||imageID==IMAGE_205_LIGHT||imageID==IMAGE_252_LIGHT||imageID==IMAGE_253||
    imageID==IMAGE_PANEL_LAMP||imageID==IMAGE_255_LIGHT||imageID==IMAGE_256_LIGHT||imageID==IMAGE_HANGING_LAMP||imageID==IMAGE_NEON_LAMP||imageID==IMAGE_LINEAR_LAMP;}
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern s32 g_portStanFromRom; extern f32 room_data_float2; extern f32 mCurrentLevelVisibilityScale;
extern void sub_GAME_7F0B95D8(s32 room);
#include "../control_v14/troom.h"
static stagesetup romSetup; static PadRecord *pads; static s32 npads, nbpads; static f32 sc;
static PropRecord *bp;
/* the independent air test: the first triangle of any room straight above (world) */
static f32 tCeil(f32 x,f32 z,f32 fy){coord3d a,b;double t;a.x=b.x=x;a.z=b.z=z;a.y=fy+5.0f;b.y=a.y+F20_CEIL_SCAN;t=trAllFirst(&a,&b,NULL);return t<=1.0?a.y+(f32)t*F20_CEIL_SCAN:1e30f;}
static void tBondAt(StandTile *t,f32 x,f32 z){f32 fy=stanGetPositionYValue(t,x,z);
    tplayer.field_488.current_tile_ptr=t;tplayer.field_488.collision_position.x=x;tplayer.field_488.collision_position.z=z;
    tplayer.field_70=fy;tplayer.field_488.collision_position.y=fy+teyeh;bp->pos=tplayer.field_488.collision_position;bp->stan=t;}
static void tSetLevel(f32 w){F.wHall=F.wShaft=w;F.cValid=0;}
static void tSetupRun(void){
    s32 i; memset(&tplayer,0,sizeof tplayer); g_CurrentPlayer=&tplayer; tplayer.prop=bp; bp->type=PROP_TYPE_VIEWER;
    for(i=0;i<ntobj;i++)thealthy[i]=1;
    portFlood20Setup();
}
static s32 roomOfPad(s32 p){PadRecord *r=f20Pad(p);return r&&r->stan?r->stan->room:-1;}
int main(int argc,char **argv){
    u32 n,ssz,bsz,stsz; s32 i,k,r; static u8 stanCopy[1]; (void)stanCopy;
    setvbuf(stdout,NULL,_IONBF,0);
    check(argc==10,"stan bg setup pack scale setupname stanname bgseg visibility");
    sc=(f32)atof(argv[5]);
    u8 *stan=readFile(argv[1],&stsz),*bg=readFile(argv[2],&bsz),*setup=readFile(argv[3],&ssz);
    u8 *setupOrig=malloc(ssz+16);
    check(romfileSetupConvert(setup,ssz,argv[6],NULL),"production setup conversion");
    memcpy(setupOrig,setup,ssz);
    for(i=0;i<10;i++)((u32 *)&romSetup)[i]=((u32 *)setup)[i]?(u32)(setup+((u32 *)setup)[i]):0;
    for(i=0;romSetup.pads[i].plink;i++)romSetup.pads[i].plink=(char *)(setup+(u32)romSetup.pads[i].plink);
    npads=i;
    for(i=0;romSetup.boundpads[i].plink;i++)romSetup.boundpads[i].plink=(char *)(setup+(u32)romSetup.boundpads[i].plink);
    nbpads=i;
    check(romfileStanConvert(stan,stsz,argv[7],NULL),"production stan conversion");
    check(romfileBgConvert(bg,bsz,argv[8]),"production BG conversion");
    g_portStanFromRom=1;stanDetermineEOF((void *)stan,0,stan);stanLoadFile((void *)stan);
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
    /* props for every tagged object; doors: the portal nearest to their pad (as prop.c) */
    {PropDefHeaderRecord *h; s32 idx=0, np=f20PortalCount();
     for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=f20Next(h),idx++){
        if(h->type==PROPDEF_TAG){ObjectRecord *o=f20TagObject(((TagObjectRecord *)h)->ID);PadRecord *pd;
            if(!o)continue;check(ntobj<60,"tag table");
            pd=o->type==PROPDEF_DOOR?(PadRecord *)&g_CurrentSetup.boundpads[o->pad]:f20Pad(o->pad);
            if(!pd||!pd->stan)continue;
            tobjOf[ntobj]=o;ttagOf[ntobj]=((TagObjectRecord *)h)->ID;thealthy[ntobj]=1;
            o->prop=&g_Props[1+ntobj];o->prop->type=o->type==PROPDEF_DOOR?PROP_TYPE_DOOR:PROP_TYPE_OBJ;o->prop->obj=o;o->prop->pos=pd->pos;o->prop->stan=pd->stan;ntobj++;}
        if(h->type==PROPDEF_DOOR){DoorRecord *d=(DoorRecord *)h;PadRecord *pd=(PadRecord *)&g_CurrentSetup.boundpads[d->pad];f32 best=40.0f;s32 p;
            d->portalNumber=-1;d->openstate=DOORSTATE_STATIONARY;d->openPosition=0.0f;if(!(d->frac>0.0f))d->frac=1.0f;
            if(!d->prop){static PropRecord dp[40];static s32 ndp;if(ndp<40){d->prop=&dp[ndp++];d->prop->type=PROP_TYPE_DOOR;d->prop->door=d;}}
            for(p=0;p<np;p++){f32 lo,hi,dx,dy,dz,dd;coord3d c;if(!f20PortalBox(p,&lo,&hi,&c))continue;
                dx=c.x-pd->pos.x*sc;dy=c.y-pd->pos.y*sc;dz=c.z-pd->pos.z*sc;dd=sqrtf(dx*dx+dy*dy+dz*dz);if(dd<best){best=dd;d->portalNumber=p;}}}
     }}
    /* ================= setup ================= */
    tSetupRun();
    check(F.armed,"armed on Caverns 007 solo");
    check(F.trigRoom==12&&F.nHall==2&&f20InList(F.hall,2,12)&&f20InList(F.hall,2,13),"trigger room 12, hall rooms 12+13");
    check((F.trigTag[0]==1&&F.trigTag[1]==2)||(F.trigTag[0]==2&&F.trigTag[1]==1),"trigger = the two pump controls of room 12 (tags 1, 2)");
    check(roomOfPad(f20TagObject(1)->pad)==12&&roomOfPad(f20TagObject(2)->pad)==12,"trigger objects stand in room 12");
    check(F.nTargets==4,"the inlet objective has 4 pump controls");
    check(F.nConn==1&&F.conn[0]==14&&F.shaft==16,"doorway room 14, shaft room 16");
    check(F.nDamPortal==1&&f20PortalOther(F.damPortal[0],12)==11,"one opening to the start side: room 12 -> 11");
    check(r3dAbs(F.hallFloor*sc+930.0f)<2.0f&&r3dAbs(F.sill*sc+803.0f)<2.0f&&r3dAbs(F.shaftFloor*sc+813.0f)<2.0f&&r3dAbs(F.top*sc-106.0f)<2.0f,"heights: hall -930, sill -803, shaft floor -813, top 121-15");
    printf("PASS setup: trigger tags %d+%d room %d, hall 12+13, doorway 14, shaft 16, dam 12|11; hall to sill %.1f s, spill %.1f s, together %.1f s, total %.1f s\n",
           F.trigTag[0],F.trigTag[1],F.trigRoom,F.t1/60,F.t2/60,F.t3/60,(F.t1+F.t2+F.t3)/60);
    /* fail closed */
    tdiff=DIFFICULTY_AGENT;tSetupRun();check(!F.armed&&F.level,"Agent: no flood");
    tdiff=DIFFICULTY_007;tplayers=2;tSetupRun();check(!F.armed,"2 players: no flood");
    tplayers=1;tstage=LEVELID_DAM;tSetupRun();check(!F.armed&&!F.level,"another level: nothing");
    tstage=LEVELID_CAVERNS;
    {   /* a trigger pump moved into room 13: three targets there, one in 12 -> nearest room has 1 -> no flood */
        ObjectRecord *o=f20TagObject(1);s16 keep=o->pad;o->pad=f20TagObject(0)->pad;
        tSetupRun();check(!F.armed,"nearest room with one target: no flood");o->pad=keep;
        tSetupRun();check(F.armed,"restored: armed");
    }
    {   /* no portal table */
        bg_portal_data_entry *keep=g_BgPortals;g_BgPortals=NULL;tSetupRun();check(!F.armed,"no portal table: no flood");g_BgPortals=keep;
    }
    {   /* not on 007 solo nothing ticks / floats / draws */
        Gfx gb[64];tdiff=DIFFICULTY_AGENT;tSetupRun();portFlood20Tick();
        check(portFlood20Floor(-1000.0f)==-1000.0f&&portFlood20RoomWater(gb,12)==gb&&portFlood20ScreenTint(gb)==gb,"Agent: stock floor, nothing drawn");
        tdiff=DIFFICULTY_007;
    }
    printf("PASS fail-closed: Agent, 2 players, another level, a moved pump, no portal table\n");
    /* ================= trigger ================= */
    tSetupRun();
    {s32 i0=-1,i1=-1,iA=-1,iB=-1;
     for(i=0;i<ntobj;i++){if(ttagOf[i]==F.trigTag[0])i0=i;if(ttagOf[i]==F.trigTag[1])i1=i;if(ttagOf[i]==0)iA=i;if(ttagOf[i]==3)iB=i;}
     check(i0>=0&&i1>=0&&iA>=0&&iB>=0,"pump props");
     thealthy[iA]=thealthy[iB]=0;for(i=0;i<120;i++){g_GlobalTimer++;portFlood20Tick();}check(F.phase==F20_IDLE,"the room-13 pumps do not trigger");
     thealthy[i0]=0;for(i=0;i<120;i++){g_GlobalTimer++;portFlood20Tick();}check(F.phase==F20_IDLE,"one trigger pump: dry");
     thealthy[i1]=0;g_GlobalTimer++;portFlood20Tick();check(F.phase==F20_RUN&&!F.forced,"both trigger pumps: flood");
     check(nTop==1,"flood warning shown");}
    printf("PASS trigger: room-13 pumps / one pump dry, both trigger pumps flood\n");
    /* ================= rise ================= */
    {f32 prevH=-1e30f,prevS=-1e30f,tSill=-1,tTop=-1,tFull=-1;s32 tick;
     tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);   /* Bond at the start: dry, untouched */
     for(tick=1;tick<=60*400;tick++){
        g_GlobalTimer++;portFlood20Tick();
        check(F.wHall>=prevH-1e-3f&&F.wShaft>=prevS-1e-3f,"water never falls");
        check(F.wHall<=F.top+1e-3f&&F.wShaft<=F.top+1e-3f,"never above the top");
        check(F.wShaft<=F.wHall+1e-3f||F.wShaft<=F.shaftFloor+1e-3f,"the shaft is never higher than the hall");
        if(tSill<0&&F.wHall>=F.sill)tSill=tick/60.0f;
        if(tFull<0&&F.wHall*sc>=-692.0f)tFull=tick/60.0f;
        if(tTop<0&&F.wHall>=F.top-1e-3f)tTop=tick/60.0f;
        prevH=F.wHall;prevS=F.wShaft;}
     check(tSill>0&&tTop>0&&tFull>0,"milestones reached");
     check(r3dAbs(tTop-(F.t1+F.t2+F.t3)/60.0f)<0.1f,"top at the logged total");
     {f32 h=F.wHall;g_ClockTimer=0;for(i=0;i<600;i++){g_GlobalTimer++;portFlood20Tick();}g_ClockTimer=1;check(F.wHall==h,"paused: no change");}
     printf("PASS rise: sill after %.1f s, hall ceiling (-692) under water after %.1f s, top after %.1f s; monotonic, capped, stops; pause holds\n",tSill,tFull,tTop);
    }
    /* ================= doors ================= */
    tSetupRun();
    {DoorRecord *dam;u32 orig;s32 openOk=0;
     tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);check(F.role[pads[0].stan->room]==F20_ROLE_NONE,"pad 0 on the dry side");
     portFlood20ConCmd("start");portFlood20Tick();
     check(F.nDam==1&&F.nOpen==2,"one dam door (portal 12|11), two hall-shaft doors");
     dam=F.dam[0];orig=dam->keyflags;
     for(i=0;i<60;i++){g_GlobalTimer++;portFlood20Tick();}
     check(!F.damLocked&&dam->keyflags==orig,"Bond on the dry side: the hall door is not locked (never shut out)");
     for(i=0;i<F.nOpen;i++)if(F.open[i]->openPosition>=F.open[i]->frac)openOk++;
     check(openOk==2,"hall-shaft doors held open");
     dam->openPosition=dam->frac;   /* Bond opened it */
     {s32 p; for(p=0;p<npads;p++)if(pads[p].stan&&pads[p].stan->room==12)break; tBondAt(pads[p].stan,pads[p].pos.x,pads[p].pos.z);}
     g_GlobalTimer++;portFlood20Tick();
     check(F.damLocked&&(dam->keyflags&F.lockBit)&&dam->openPosition<=0.0f,"Bond inside: the dam door closed and locked");
     check(F.lockBit&&!(orig&F.lockBit),"lock key bit no key / door of the level uses");
     F.open[0]->openPosition=0.0f;g_GlobalTimer++;portFlood20Tick();check(F.open[0]->openPosition>=F.open[0]->frac,"a closed hall-shaft door is reopened");
     {u32 lb=F.lockBit;tSetupRun();check(dam->keyflags==orig,"a restart without a reload unlocks the door");
     printf("PASS doors: dam door (portal %d) locked only with Bond inside, hall-shaft doors open, lock bit 0x%08x, restart restores\n",dam->portalNumber,lb);}
    }
    /* ================= air ================= */
    {s32 nq=0,nAbove=0;
     for(i=0;i<npads;i++){f32 fy,c1,c2;s32 ok;PadRecord *p=&pads[i];
        if(!p->stan||F.role[p->stan->room]==F20_ROLE_NONE)continue;
        fy=stanGetPositionYValue(p->stan,p->pos.x,p->pos.z);ok=f20Ceiling(p->stan,p->pos.x,p->pos.z,fy,&c1);c2=tCeil(p->pos.x,p->pos.z,fy);
        check(ok,"air test available (all rooms loaded)");
        if(!((c1>1e29f&&c2>1e29f)||r3dAbs(c1-c2)<2.0f)){printf("AIR MISMATCH pad %d room %d: %.1f vs %.1f\n",i,(s32)p->stan->room,c1,c2);check(0,"air test == independent ray");}
        nq++;if(c1<1e29f)nAbove++;}
     printf("PASS air: %d flooded pads, ceiling test == independent all-room ray (%d with geometry above within %.0f)\n",nq,nAbove,F20_CEIL_SCAN);
    }
    /* ================= float ================= */
    tSetupRun();portFlood20ConCmd("start");portFlood20Tick();
    {s32 nf=0,np2=0,npress=0;f32 lv[]={-900,-850,-780,-700,-500,-300,0,100};s32 li;
     for(li=0;li<8;li++)for(i=0;i<npads;i++){PadRecord *p=&pads[i];f32 fy,w,feet,c,eye;
        if(!p->stan||F.role[p->stan->room]==F20_ROLE_NONE)continue;
        w=lv[li]/sc;if(w>F.top)continue;tSetLevel(w);
        tBondAt(p->stan,p->pos.x,p->pos.z);fy=tplayer.field_70;feet=portFlood20Floor(fy);c=tCeil(p->pos.x,p->pos.z,fy);eye=feet+teyeh;
        check(feet>=fy-1e-3f,"never below the floor");
        if(w+F20_EYE_ABOVE-teyeh<=fy){check(feet==fy,"shallow: stock floor");continue;}
        np2++;
        if(c<1e29f&&w+F20_EYE_ABOVE+F20_HEAD>c){npress++;check(eye<=c-F20_HEAD+1e-2f||feet==fy,"held under the ceiling");}
        else{nf++;check(r3dAbs(eye-(w+F20_EYE_ABOVE))<1e-2f,"floating: eye just above the surface");}
     }
     printf("PASS float: %d deep-water spots: %d floating with the eye %.0f above the surface, %d held under a ceiling\n",np2,nf,F20_EYE_ABOVE,npress);
    }
    /* ================= gate ================= */
    {s32 a,b,nAir=0,nNo=0,nBlocked=0,nWrong=0;f32 w=-450.0f/sc;
     s32 sh[128],nsh=0;for(i=0;i<npads&&nsh<128;i++)if(pads[i].stan&&pads[i].stan->room==F.shaft)sh[nsh++]=i;
     tSetLevel(w);
     for(a=0;a<nsh;a++){PadRecord *pa=&pads[sh[a]];s32 ka;if(!f20HasAir(pa->stan,pa->pos.x,pa->pos.z,teyeh,&ka))continue;
        for(b=0;b<nsh;b++){PadRecord *pb=&pads[sh[b]];s32 kb,air;f32 fy,c,eye;
            if(a==b||pa->stan==pb->stan)continue;
            fy=stanGetPositionYValue(pb->stan,pb->pos.x,pb->pos.z);c=tCeil(pb->pos.x,pb->pos.z,fy);
            eye=f20EyeAt(fy,teyeh,w,1,c,NULL);air=fy+teyeh>=w||eye>=w;
            tBondAt(pa->stan,pa->pos.x,pa->pos.z);F.gTile=NULL;portFlood20Gate();
            tplayer.field_488.current_tile_ptr=pb->stan;tplayer.field_488.collision_position.x=pb->pos.x;tplayer.field_488.collision_position.z=pb->pos.z;
            portFlood20Gate();
            if(tplayer.field_488.current_tile_ptr==pa->stan){nBlocked++;if(air)nWrong++;}else if(!air)nWrong++;
            if(air)nAir++;else nNo++;(void)kb;}}
     check(nWrong==0,"gate == independent air test for every shaft pad pair");
     check(nNo>0&&nAir>0,"both kinds of step exist at -450");
     /* out of the hall: always */
     {s32 hp=-1,sp2=-1;for(i=0;i<npads;i++){if(pads[i].stan&&pads[i].stan->room==12&&hp<0)hp=i;if(pads[i].stan&&pads[i].stan->room==F.shaft&&sp2<0)sp2=i;}
      tSetLevel(F.top);tBondAt(pads[hp].stan,pads[hp].pos.x,pads[hp].pos.z);F.gTile=NULL;portFlood20Gate();
      tplayer.field_488.current_tile_ptr=pads[sp2].stan;portFlood20Gate();check(tplayer.field_488.current_tile_ptr==pads[sp2].stan,"from the hall (no air) every step is allowed");}
     /* a walk down the shaft pads (highest first): stops at the first spot without air */
     {s32 ord[128],m,j,reached=0,stop=-1;for(m=0;m<nsh;m++)ord[m]=sh[m];
      for(m=0;m<nsh;m++)for(j=m+1;j<nsh;j++)if(pads[ord[j]].pos.y>pads[ord[m]].pos.y){s32 t=ord[m];ord[m]=ord[j];ord[j]=t;}
      tSetLevel(w);tBondAt(pads[ord[0]].stan,pads[ord[0]].pos.x,pads[ord[0]].pos.z);F.gTile=NULL;portFlood20Gate();
      for(m=1;m<nsh;m++){PadRecord *p=&pads[ord[m]];tplayer.field_488.current_tile_ptr=p->stan;tplayer.field_488.collision_position.x=p->pos.x;tplayer.field_488.collision_position.z=p->pos.z;
         portFlood20Gate();if(tplayer.field_488.current_tile_ptr!=p->stan){stop=ord[m];break;}reached=m;}
      check(stop>=0,"the walk down is stopped");
      check(stanGetPositionYValue(pads[stop].stan,pads[stop].pos.x,pads[stop].pos.z)<w,"stopped below the water");
      printf("PASS gate: water -450: %d shaft steps checked (%d to air, %d to no air, %d undone, 0 wrong); out of the hall always; walk down stops at pad %d (floor %.0f) after %d pads\n",
             nAir+nNo,nAir,nNo,nBlocked,stop,stanGetPositionYValue(pads[stop].stan,pads[stop].pos.x,pads[stop].pos.z)*sc,reached);}
    }
    /* ================= drown ================= */
    tSetupRun();portFlood20ConCmd("start");portFlood20Tick();
    {s32 hp=-1,t0;for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==12){hp=i;break;}
     F.ticks=F.t1+F.t2+F.t3;f20Levels();tBondAt(pads[hp].stan,pads[hp].pos.x,pads[hp].pos.z);
     g_GlobalTimer++;portFlood20Tick();   /* the dam door seals (its own message) */
     nTop=0;nDamage=0;nCough=0;
     for(t0=0;t0<F20_AIR_TICKS-2;t0++){g_GlobalTimer++;portFlood20Tick();}
     check(F.under&&nDamage==0,"under water: no damage while the breath lasts");
     check(nTop==2,"10 s and 5 s warnings");
     for(t0=0;t0<F20_DROWN_PERIOD*3+2;t0++){g_GlobalTimer++;portFlood20Tick();}
     check(nDamage==4&&r3dAbs(sumDamage-4*F20_DROWN_DAMAGE)<1e-4f&&nCough>=4,"after the breath: one step per second with a cough");
     {Gfx gb[64];check(portFlood20ScreenTint(gb)!=gb,"underwater tint drawn");}
     g_ClockTimer=0;for(t0=0;t0<300;t0++){g_GlobalTimer++;portFlood20Tick();}g_ClockTimer=1;check(nDamage==4,"paused: no damage");
     tlocked=1;for(t0=0;t0<300;t0++){g_GlobalTimer++;portFlood20Tick();}tlocked=0;check(nDamage==4,"cutscene / controls locked: no damage");
     g_PlayerInvincible=1;for(t0=0;t0<300;t0++){g_GlobalTimer++;portFlood20Tick();}g_PlayerInvincible=0;check(nDamage==4,"invincible: no damage");
     tBondAt(pads[0].stan,pads[0].pos.x,pads[0].pos.z);g_GlobalTimer++;portFlood20Tick();check(!F.under,"surfaced (dry room)");
     {Gfx gb[64];check(portFlood20ScreenTint(gb)==gb,"no tint above water");}
     for(t0=0;t0<F20_AIR_TICKS/4+2;t0++){g_GlobalTimer++;portFlood20Tick();}check(F.air>=F20_AIR_TICKS,"breath back 4x as fast");
     /* splash */
     {s32 sp3=-1;for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==F.shaft){sp3=i;break;}
      tSetLevel(F.top);F.ticks=F.t1+F.t2+F.t3;tBondAt(pads[sp3].stan,pads[sp3].pos.x,pads[sp3].pos.z);tplayer.field_70=F.top+100.0f;tplayer.field_488.collision_position.y=tplayer.field_70+teyeh;
      g_GlobalTimer++;portFlood20Tick();nSplash=0;tplayer.field_70=F.top-10.0f;tplayer.field_7C=-6.0f;g_GlobalTimer++;portFlood20Tick();check(nSplash==1,"splash when falling in");}
     printf("PASS drown: %d s breath, warnings at 10/5 s, -%.3f per second after, no damage paused / locked / invincible, tint only under water, breath back, splash\n",F20_AIR_TICKS/60,F20_DROWN_DAMAGE);
    }
    /* ================= guards ================= */
    tSetupRun();portFlood20ConCmd("start");portFlood20Tick();
    {static ChrRecord gc[3];static PropRecord gp[3];s32 lo=-1,hi=-1,t0;
     for(i=0;i<npads;i++)if(pads[i].stan&&pads[i].stan->room==F.shaft){f32 y=stanGetPositionYValue(pads[i].stan,pads[i].pos.x,pads[i].pos.z);
        if(lo<0||y<stanGetPositionYValue(pads[lo].stan,pads[lo].pos.x,pads[lo].pos.z))lo=i;if(hi<0||y>stanGetPositionYValue(pads[hi].stan,pads[hi].pos.x,pads[hi].pos.z))hi=i;}
     check(roomOfPad(240)==F.shaft,"the v15 soldier pad 240 is in the shaft");
     {s32 pp[3]={lo,240,hi};for(k=0;k<3;k++){PadRecord *p=&pads[pp[k]];gc[k].prop=&gp[k];gp[k].type=PROP_TYPE_CHR;gp[k].chr=&gc[k];gp[k].pos=p->pos;gp[k].stan=p->stan;
        gc[k].ground=stanGetPositionYValue(p->stan,p->pos.x,p->pos.z);gc[k].chrheight=185.0f;gc[k].maxdamage=4.0f;gc[k].actiontype=ACT_STAND;gc[k].chrnum=100+k;}}
     gc[1].chrflags=CHRFLAG_INVINCIBLE;
     g_ChrSlots=gc;g_NumChrSlots=3;
     tSetLevel(gc[1].ground+300.0f);F.ticks=F.t1+F.t2+1.0f;   /* keep the level: no rise during the guard test */
     {f32 keepTop=F.top;F.t3=1e9f;F.top=gc[1].ground+300.0f;F.sill=F.wHall-1.0f;F.t1=0;F.t2=0;F.ticks=0;
      nHits=0;for(t0=0;t0<F20_GUARD_AIR+F20_GUARD_PERIOD*F20_GUARD_STEPS+5;t0++){g_GlobalTimer++;portFlood20Tick();}
      F.top=keepTop;}
     check(gc[0].actiontype==ACT_DIE&&nHits==3&&F.drowned==1,"the guard at the bottom drowns after 10 s in three reactions");
     check(gc[1].actiontype!=ACT_DIE,"an invincible chr does not drown");
     check(gc[2].actiontype!=ACT_DIE&&gc[2].damage==0.0f,"the guard at the top (dry) is untouched");
     g_ChrSlots=NULL;g_NumChrSlots=0;
     printf("PASS guards: under water %d s then %d hit reactions (the last kills); invincible and dry guards untouched\n",F20_GUARD_AIR/60,F20_GUARD_STEPS);
    }
    /* ================= surface ================= */
    tSetupRun();portFlood20ConCmd("start");portFlood20Tick();
    {static Gfx gb[4096];s32 rr,nd=0,ndry=0;f32 lvls[]={-900,-790,-760,-500,0,100};s32 li;
     for(li=0;li<6;li++){tSetLevel(lvls[li]/sc);
        for(rr=1;rr<g_MaxNumRooms;rr++){Gfx *e;s32 j;tvtxN=0;tRoomMtx=-1;e=portFlood20RoomWater(gb,rr);
           if(F.role[rr]==F20_ROLE_NONE){check(e==gb,"dry rooms: nothing");ndry++;continue;}
           if(e==gb)continue;
           nd++;check(tRoomMtx==rr&&tvtxN==(F20_GRID+1)*(F20_GRID+1),"grid in the room's frame");
           check(lvls[li]>F.bb[rr][2]+0.5f-3.0f&&lvls[li]<F.bb[rr][3]+3.0f,"level inside the room");
           for(j=0;j<tvtxN;j++){f32 x=tvtx[j].v.ob[0]+ptr_bgdata_room_fileposition_list[rr].pos.x,z=tvtx[j].v.ob[2]+ptr_bgdata_room_fileposition_list[rr].pos.z,y=tvtx[j].v.ob[1]+ptr_bgdata_room_fileposition_list[rr].pos.y;
              check(x>=F.bb[rr][0]-1&&x<=F.bb[rr][1]+1&&z>=F.bb[rr][4]-1&&z<=F.bb[rr][5]+1&&r3dAbs(y-lvls[li])<3.0f,"vertices on the surface inside the room");}
           check(e-gb>8*F20_GRID&&e-gb<4096,"display list size");}}
     {s32 a,b;f32 *A,*B;for(a=1;a<F20_MAX_ROOMS;a++)for(b=a+1;b<F20_MAX_ROOMS;b++){if(F.bbOk[a]!=1||F.bbOk[b]!=1)continue;A=F.bb[a];B=F.bb[b];
        if(A[0]<B[1]-0.5f&&B[0]<A[1]-0.5f&&A[4]<B[5]-0.5f&&B[4]<A[5]-0.5f&&!(A[3]<B[2]||B[3]<A[2])){printf("OVERLAP rooms %d %d\n",a,b);check(0,"flooded rooms' surfaces do not overlap");}}}
     printf("PASS surface: %d grids drawn over 6 levels, dry rooms never; vertices on the level inside the room; no overlap between rooms 12/13/14/16\n",nd);
    }
    /* ================= console ================= */
    tSetupRun();
    {s32 hp=0;tBondAt(pads[hp].stan,pads[hp].pos.x,pads[hp].pos.z);
     check(portFlood20ConCmd(NULL)==1,"caverns_flut accepted");g_GlobalTimer++;portFlood20Tick();
     check(F.role[tplayer.field_488.current_tile_ptr->room]==F20_ROLE_HALL&&tplayer.field_488.current_tile_ptr->room==12,"Bond next to the trigger pumps");
     check(portFlood20ConCmd("start")==1,"start");g_GlobalTimer++;portFlood20Tick();check(F.phase==F20_RUN&&F.forced,"flood started from the console");
     {f32 t=F.ticks;portFlood20ConCmd("vor");g_GlobalTimer++;portFlood20Tick();check(F.ticks>=t+30*60,"vor: +30 s");}
     portFlood20ConCmd("status");g_GlobalTimer++;portFlood20Tick();check(strstr(lastCon,"flooding")!=NULL,"status");
     portFlood20ConCmd("xyz");check(strstr(lastCon,"caverns_flut [")!=NULL,"usage");
     tdiff=DIFFICULTY_AGENT;tSetupRun();check(portFlood20ConCmd(NULL)==1&&strstr(lastCon,"007")!=NULL,"Agent: explained");
     tdiff=DIFFICULTY_007;tstage=LEVELID_DAM;tSetupRun();check(portFlood20ConCmd(NULL)==0,"another level: not ours");tstage=LEVELID_CAVERNS;
     printf("PASS console: caverns_flut (to room 12 at the pumps), start, vor, status, usage, Agent / other level\n");}
    (void)setupOrig;
    printf("PASS flood_v20: all sections\n");
    return 0;
}

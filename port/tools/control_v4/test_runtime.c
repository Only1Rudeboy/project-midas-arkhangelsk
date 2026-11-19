/* Standalone fixture test. This is NOT the game and does not initialize SDL.
 * Runs the production Control patch against stock compiled setup/stan and
 * the real game's stan packer, floor lookup and tile walking algorithms.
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

stagesetup g_CurrentSetup;
s_room_info g_BgRoomInfo[400];
bg_room_data *ptr_bgdata_room_fileposition_list;
bg_portal_data_entry *g_BgPortals;
s32 g_MaxNumRooms;
static bg_room_data stockrooms[96];
static bg_portal_data_entry stockportals[PORTMAX];
static struct {u8 n,pad[3];f32 p[4][3];} oldportal={4,{0},{{-1886,113,-485},{-1960,113,-483},{-1960,0,-483},{-1886,0,-485}}};
void *portAllocHigh(u32 n) { return calloc(1,n); }
f32 get_room_data_float2(void) { return 1.0f; }
void ge_dbg_vec(const char *t,const f32 *v,s32 n) {}
char *tokenFind(s32 index,const char *str) {return NULL;}
void setCurrentRoom(s32 room) {}
static void check(s32 ok,const char *why) {if(!ok){fprintf(stderr,"FAIL: %s\n",why);exit(1);}}
/* control_v4 stubs: Bond, camera, stage, spawn adjust, console */
static struct player v4player; static PropRecord v4bond;
struct player *g_CurrentPlayer;
enum CAMERAMODE g_CameraMode;
static s32 v4stage=LEVELID_CONTROL, v4refuse, v4adjcalls, v4prints;
static char v4last[256];
s32 lvlGetCurrentStageToLoad(void){return v4stage;}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **st,f32 facing,bool b){
    s32 i; v4adjcalls++;
    if(v4refuse>0){v4refuse--;return FALSE;}
    /* refuse any spot within 30 units of a live guard pad, like a chr overlap */
    for(i=231;i<=234;i++){f32 dx=pos->x-g_CurrentSetup.pads[i].pos.x,dz=pos->z-g_CurrentSetup.pads[i].pos.z;
        if(dx*dx+dz*dz<30*30) return FALSE;}
    return TRUE;}
void portConPrintf(s32 m,const char *fmt,...){va_list ap;va_start(ap,fmt);vsnprintf(v4last,sizeof v4last,fmt,ap);va_end(ap);v4prints++;}
void portConLogf(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);}
static void v4reset(void){memset(&v4player,0,sizeof v4player);memset(&v4bond,0,sizeof v4bond);
    v4bond.pos.x=-1927;v4bond.pos.z=-552;v4player.prop=&v4bond;g_CurrentPlayer=&v4player;g_CameraMode=CAMERAMODE_FP;
    v4player.vv_theta=12;v4player.vv_verta=5;v4refuse=0;v4adjcalls=0;v4stage=LEVELID_CONTROL;}
static void v4test(void){
    s32 i; PadRecord savedpads[4]; memcpy(savedpads,&g_CurrentSetup.pads[231],sizeof savedpads);
    PropDefHeaderRecord *defs=g_CurrentSetup.propDefs; bg_portal_data_entry *portals=g_BgPortals;
    v4reset();
    check(portControlConCmd("control_wachstube",NULL)==1,"v4 queue in Control");
    check(portControlConCmd("train_finale",NULL)==0,"v4 does not accept train commands");
    portControlTick();
    check(v4bond.stan && v4bond.stan->room==93,"v4 Bond in room 93");
    check(v4bond.pos.x==-2020 && v4bond.pos.z==-556,"v4 primary spot");
    check(v4player.vv_theta==270.0f && v4player.vv_verta==0.0f,"v4 facing east, level");
    check(v4player.field_488.current_tile_ptr==v4bond.stan && v4player.field_488.collision_position.x==-2020,"v4 collision fields");
    check(strstr(v4last,"Blick zur Tuer zum Start")!=NULL,"v4 German success line");
    for(i=0;i<4;i++){f32 dx=v4bond.pos.x-savedpads[i].pos.x,dz=v4bond.pos.z-savedpads[i].pos.z;check(dx*dx+dz*dz>=30*30,"v4 not on a guard pad");}
    /* tick without pending is a no-op */
    v4bond.pos.x=1;portControlTick();check(v4bond.pos.x==1,"v4 tick no-op when nothing queued");
    /* fallbacks */
    v4reset();v4refuse=1;portControlConCmd("control_wachstube",0);portControlTick();
    check(v4bond.pos.x==-2040 && v4bond.pos.z==-556 && v4player.vv_theta==270.0f && v4bond.stan->room==93,"v4 fallback 2");
    v4reset();v4refuse=2;portControlConCmd("control_wachstube",0);portControlTick();
    check(v4bond.pos.x==-2050 && v4bond.pos.z==-520 && v4player.vv_theta==0.0f && v4bond.stan->room==93,"v4 fallback 3 faces north");
    check(strstr(v4last,"Waffenkammer")!=NULL,"v4 fallback 3 message");
    v4reset();v4refuse=3;portControlConCmd("control_wachstube",0);portControlTick();
    check(v4bond.stan && v4bond.stan->room==93 && v4bond.pos.x==-2045 && v4bond.pos.z==-556,"v4 fallback 4 via pad 231 stan, 35 east of guard");
    v4reset();v4refuse=9;portControlConCmd("control_wachstube",0);portControlTick();
    check(v4bond.pos.x==-1927 && v4bond.stan==NULL && v4player.vv_theta==12 && strstr(v4last,"kein freier Platz")!=NULL,"v4 no spot: Bond stays");
    v4reset();v4player.bonddead=1;portControlConCmd("control_wachstube",0);portControlTick();
    check(v4bond.pos.x==-1927 && v4adjcalls==0 && strstr(v4last,"geht gerade nicht")!=NULL,"v4 dead refused");
    v4reset();g_CameraMode=CAMERAMODE_INTRO;portControlConCmd("control_wachstube",0);portControlTick();
    check(v4bond.pos.x==-1927 && v4adjcalls==0,"v4 cutscene refused");
    v4reset();v4stage=LEVELID_TRAIN;check(portControlConCmd("control_wachstube",0)==0,"v4 refused outside Control stage");
    v4reset();portControlConCmd("control_wachstube",0);v4stage=LEVELID_TRAIN;portControlTick();check(v4bond.pos.x==-1927,"v4 pending dropped after leaving Control");
    v4reset();g_CurrentPlayer=NULL;check(portControlConCmd("control_wachstube",0)==1 && strstr(v4last,"Bond is not ready"),"v5 no Bond handled without wrong-level hint");
    v4reset();
    check(!memcmp(savedpads,&g_CurrentSetup.pads[231],sizeof savedpads) && defs==g_CurrentSetup.propDefs && portals==g_BgPortals,"v4 pads/props/portals untouched");
}

static StandTile *find(u8 room,f32 x,f32 z) {
    coord3d pos={.x=x,.y=0,.z=z};u8 r[2]={room,0xff};f32 y;
    return stanFindTileBelowPos(&pos,r,&y);
}
static void stock(void) {
    int i;
    memset(stockrooms,0,sizeof(stockrooms));
    memset(stockportals,0,sizeof(stockportals));
    for(i=1;i<93;i++) stockrooms[i].pPriMappingBin=(void *)1;
    stockrooms[91].pos=(coord3d){.x=-1927,.y=60,.z=-552};
    for(i=0;i<148;i++) stockportals[i].offset_portal=(bg_portal_entry *)&oldportal;
    stockportals[147].connectedRoom1=84;stockportals[147].connectedRoom2=91;
    ptr_bgdata_room_fileposition_list=stockrooms;g_BgPortals=stockportals;g_MaxNumRooms=92;
    g_CurrentSetup=UsetupcontrolZ;
    g_portStanFromRom=1;
    stanDetermineEOF(fixture,0,(u8 *)fixture);
    stanLoadFile(fixture);
}
#include "../control_v5/test_bg_cases.h"
/* Optional real-ROM BG input, converted by the production loader; no game/SDL. */
extern s32 romfileBgConvert(u8 *data,u32 size,const char *name);
static void testRomBg(const char *path) {
    FILE *f=fopen(path,"rb");check(f!=NULL,"real-ROM BG input");
    fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
    u8 *bg=malloc(size);check(fread(bg,1,size,f)==size,"real-ROM BG read");fclose(f);
    check(romfileBgConvert(bg,size,"bg/bg_arec_all_p.seg"),"real-ROM BG convert");
    stock();
    ptr_bgdata_room_fileposition_list=(bg_room_data *)(bg+(((u32 *)bg)[1]&0xffffff));
    g_BgPortals=(bg_portal_data_entry *)(bg+(((u32 *)bg)[2]&0xffffff));
    g_MaxNumRooms=0;
    for(s32 i=1;ptr_bgdata_room_fileposition_list[i].pPriMappingBin;i++)g_MaxNumRooms++;
    s32 n=0;
    while(g_BgPortals[n].offset_portal) {
        g_BgPortals[n].offset_portal=(bg_portal_entry *)(bg+((u32)g_BgPortals[n].offset_portal&0xffffff));
        n++;
    }
    check(n==141 && g_MaxNumRooms==92,"real-ROM terminator=141, maxrooms=92");
    bg_portal_data_entry original[141];memcpy(original,g_BgPortals,sizeof original);
    portControlLevelBegin(LEVELID_CONTROL,fixture);portControlBgReady();
    check(s_cpLive && g_MaxNumRooms==95,"real-ROM BG rooms live");
    check(!memcmp(original,g_BgPortals,sizeof original),"real-ROM stock portals preserved");
    check(g_BgPortals[141].connectedRoom1==91 && g_BgPortals[141].connectedRoom2==93 &&
          g_BgPortals[142].connectedRoom1==93 && g_BgPortals[142].connectedRoom2==94 &&
          !g_BgPortals[143].offset_portal,"real-ROM appended at 141/142, terminator 143");
    portControlSetup();v4test();
    puts("PASS real-ROM Control BG: production conversion, n=141, rooms=92, live 93/94, append 141/142; setup and console regression");
    /* converter caches bg, so retain it until process exit */
}

int main(int argc,char **argv) {
    FILE *f=fopen(argv[1],"rb");check(f!=NULL,"fixture file");
    fseek(f,0,SEEK_END);long flen=ftell(f);rewind(f);
    fixture=malloc(flen);check(fread(fixture,1,flen,f)==flen,"fixture read");fclose(f);
    fixture->ptr_firstroom=(StandTile *)((u8 *)fixture+12);
    s32 loop,size,k,e,bridges,totalold=0,totalnew,portalcount;u8 data[65536];
    bg_portal_data_entry originalportal;
    StandTile *t,*a,*b;u8 *p;
    PropDefHeaderRecord *h;DoorRecord *da=NULL,*db=NULL;
    for(loop=0;loop<20;loop++) {
        stock();portalcount=loop<10?148:141;
        memset(&stockportals[portalcount],0,(PORTMAX-portalcount)*sizeof(stockportals[0]));
        originalportal=g_BgPortals[portalcount-1];
        if(loop==0) for(t=firststaninroom[91];t->room==91;t=(StandTile *)((u8 *)t+cpTileSize(t))) totalold++;
        portControlLevelBegin(LEVELID_CONTROL,fixture);
        check(s_cpPrepared,"stan preflight");portControlBgReady();
        check(s_cpLive && g_MaxNumRooms==95,"room registration");
        check(!memcmp(&g_BgPortals[portalcount-1],&originalportal,sizeof(originalportal)),"last stock portal unchanged");
        check(!memcmp(g_BgPortals,stockportals,portalcount*sizeof(bg_portal_data_entry)),"all stock portal records unchanged");
        check(g_BgPortals[portalcount].connectedRoom1==91 && g_BgPortals[portalcount].connectedRoom2==93,"new portal");
        bridges=0;totalnew=0;
        for(t=firststaninroom[91];t->room==91;t=(StandTile *)((u8 *)t+cpTileSize(t))) {
            totalnew++;
            for(e=0;e<STAN_PTCOUNT(t->tail.half);e++) if(t->points[e].link>>4) {
                b=(StandTile *)((u8 *)standTileStart+t->points[e].link*8);
                if(b->room==93) {
                    bridges++;
                    check(t->points[e].z>=-593 && t->points[(e+1)%STAN_PTCOUNT(t->tail.half)].z<=-519,"bridge limited to aperture");
                    k=0;for(size=0;size<3;size++) if(b->points[size].link*8+(u8 *)standTileStart==(u8 *)t)k++;
                    check(k==1,"reciprocal seam bridge");
                }
            }
        }
        check(totalnew==totalold && bridges==2,"unchanged room91 tile IDs/count, two split seam edges");
        for(k=0;k<2;k++) {
            f32 z=k?-535:-575;
            a=find(91,-1950,z);check(a!=NULL,"stock floor lookup");
            check(walkTilesBetweenPoints_NoCallback(&a,-1950,z,-2080,z)!=0,"walk from start into room93");
            check(a->room==93,"walk arrives in93");
            check(walkTilesBetweenPoints_NoCallback(&a,-2080,z,-1950,z)!=0,"walk back from93 into91");
            check(a->room==91,"walk arrives in91");
        }
        a=find(91,-1950,-605);
        check(walkTilesBetweenPoints_NoCallback(&a,-1950,-605,-2080,-605)==0,"west boundary closed south of aperture");
        a=find(91,-1950,-505);
        check(walkTilesBetweenPoints_NoCallback(&a,-1950,-505,-2080,-505)==0,"west boundary closed north of aperture");
        check(find(93,-2080,-556)!=NULL && find(93,-2060,-600)!=NULL,"placeholder floor lookup");
        for(k=0;k<3;k++) {
            f32 x=k==0?-2100:k==1?-2072:-2040;
            a=find(93,x,-530);check(a!=NULL,"room93 floor before armory");
            check(walkTilesBetweenPoints_NoCallback(&a,x,-530,x,-380)!=0 && a->room==94,"walk 93 to 94");
            check(walkTilesBetweenPoints_NoCallback(&a,x,-380,x,-530)!=0 && a->room==93,"walk 94 to 93");
        }
        for(k=0;k<2;k++) {
            f32 x=k?-2025:-2118;
            a=find(93,x,-530);
            check(walkTilesBetweenPoints_NoCallback(&a,x,-530,x,-380)==0,"north boundary closed outside armory aperture");
        }
        check(g_BgPortals[portalcount+1].connectedRoom1==93 && g_BgPortals[portalcount+1].connectedRoom2==94,"armory portal");
        if(loop==0) {
            GuardRecord *template=NULL;
            for(PropDefHeaderRecord *r=g_CurrentSetup.propDefs;r->type!=PROPDEF_END;r=(PropDefHeaderRecord *)((u32 *)r+sizepropdef(r)))
                if(r->type==PROPDEF_GUARD && ((GuardRecord *)r)->chrnum==10) template=(GuardRecord *)r;
            check(template!=NULL,"stock template exists");
            template->chrnum=34;portControlSetup();
            check(g_CurrentSetup.propDefs==UsetupcontrolZ.propDefs && g_CurrentSetup.pads==UsetupcontrolZ.pads,"colliding chr fails closed");
            template->chrnum=10;template->health=11;portControlSetup();
            check(g_CurrentSetup.propDefs==UsetupcontrolZ.propDefs && g_CurrentSetup.pads==UsetupcontrolZ.pads,"changed template fails closed");
            template->health=10;
        }
        portControlSetup();
        check(g_CurrentSetup.pads[233].stan->room==94 && g_CurrentSetup.pads[234].stan->room==94,"armory pads on94");
        check(!g_CurrentSetup.pads[235].plink && !g_CurrentSetup.boundpads[201].plink,"setup sentinels");
        check((g_CurrentSetup.boundpads[199].pos.z-g_CurrentSetup.boundpads[200].pos.z)<0.001f && (g_CurrentSetup.boundpads[199].pos.z-g_CurrentSetup.boundpads[200].pos.z)>-0.001f,"armory door anchors aligned to real face");
        check(g_CurrentSetup.pads!=UsetupcontrolZ.pads,"setup hook installed");
        check(!memcmp(g_CurrentSetup.pads,UsetupcontrolZ.pads,231*sizeof(PadRecord)),"existing pads byte identical");
        check(!memcmp(g_CurrentSetup.boundpads,UsetupcontrolZ.boundpads,197*sizeof(BoundPadRecord)),"existing boundpads byte identical");
        check(g_CurrentSetup.pads[231].stan->room==93 && g_CurrentSetup.pads[232].stan->room==93,"new pads on93");
        h=g_CurrentSetup.propDefs;k=0;size=0;
        while(h->type!=PROPDEF_END){if(k==293)da=(DoorRecord *)h;if(k==294)db=(DoorRecord *)h;
            if(k==295 || k==296) {DoorRecord *d=(DoorRecord *)h;check(d->obj==144 && d->pad==199+k-295 && d->linkedDoorOffset==(k==295?1:-1),"armory pair self-linked, correct IDs/model");}size+=sizepropdef(h);h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h));k++;}
        check(k==305,"four doors + four guards + four weapons");
        { int seen[4]={0},attached[4]={0},stockorphans=0,guards=0,weapons=0;
          int index=0; PropDefHeaderRecord *r=g_CurrentSetup.propDefs;
          const float xyz[4][3]={{-2080,0,-556},{-2060,0,-600},{-2072,0,-375},{-2108,0,-420}};
          const float look[4][3]={{1,0,0},{0.5f,0,0.87f},{0,0,-1},{1,0,0}};
          for(int j=0;j<4;j++) {
              PadRecord *pad=&g_CurrentSetup.pads[231+j];
              check(!memcmp(&pad->pos,xyz[j],12) && !memcmp(&pad->look,look[j],12),"pad coordinates/look unchanged");
          }
          for(;r->type!=PROPDEF_END;index++,r=(PropDefHeaderRecord *)((u32 *)r+sizepropdef(r))) {
              if(r->type==PROPDEF_GUARD) {
                  GuardRecord *g=(GuardRecord *)r;guards++;
                  if(g->chrnum>=34 && g->chrnum<=37) {
                      int j=g->chrnum-34;
                      check(index==297+j && !seen[j]++,"guard IDs free and appended after original weapons");
                      check(g->PadID==231+j && g->BodyID==0 && g->AIListID==2 && g->health==10 && g->ReactionTime==100,"guard fields");
                      check(g->Preset==0xffff && g->chrpreset1==0xffff && g->HeadID==-1 && !g->bitflags && !g->Data,"guard presets/flags");
                  }
              }
              if(r->type==PROPDEF_COLLECTABLE) {
                  WeaponObjRecord *g=(WeaponObjRecord *)r;weapons++;
                  if((g->flags & PROPFLAG_ASSIGNEDTOCHR) && g->pad>=34 && g->pad<=37) {
                      int j=g->pad-34;
                      check(g->obj==189 && g->weaponnum==ITEM_MP5K && g->flags==0x4000,"D5K attachment fields");
                      if(index<293) { check(!seen[j],"original orphan remains unattached during single pass");stockorphans++; }
                      else { check(index==301+j && seen[j] && !attached[j]++,"one new weapon per spawned guard"); }
                  }
              }
          }
          check(guards==46 && stockorphans==4,"42 stock guards + four guards; four original orphan weapons");
          for(int j=0;j<4;j++)check(seen[j]==1 && attached[j]==1,"exactly one guard and attachment");
          /* Re-entry must not duplicate arrays/records. */
          PropDefHeaderRecord *saved=g_CurrentSetup.propDefs;
          portControlSetup();check(saved==g_CurrentSetup.propDefs,"repeat setup hook safely no-ops");
        }
        check(da->pad==197 && db->pad==198 && da->obj==144 && db->obj==144,"matching blast door model + boundpad IDs");
        check(da->linkedDoorOffset==1 && db->linkedDoorOffset==-1,"pair linked to itself only");
        check(!memcmp(g_CurrentSetup.propDefs,UsetupcontrolZ.propDefs,((u8 *)da-(u8 *)g_CurrentSetup.propDefs)),"all stock prop records byte identical");
        check(g_CurrentSetup.ailists==UsetupcontrolZ.ailists && g_CurrentSetup.intro==UsetupcontrolZ.intro && g_CurrentSetup.pathwaypoints==UsetupcontrolZ.pathwaypoints,"no AI/intro/path edits");
        v4test();
        for(k=91;k<=94;k++) {
            if(k==92)continue;
            check(portControlRoomData(k,0,data,sizeof(data),&size)==1 && size>0,"synthetic vertices");
            check(portControlRoomData(k,1,data,sizeof(data),&size)==1 && size>0,"synthetic display list");
            check(portControlRoomData(k,1,data,size,&size)==1,"cached exact-size primary reload");
            check(portControlRoomData(k,1,data,1,&size)==-1 && size==-1,"small buffer fails explicitly");
        }
    }
    stock();portControlLevelBegin(LEVELID_TRAIN,fixture);portControlBgReady();
    check(!s_cpLive && portControlRoomData(91,0,data,sizeof(data),&size)==0,"Train/other levels untouched");
    if(argc>2)testRomBg(argv[2]);
    testBgCases();
    v4reset();s_cpCmdPend=0;v4prints=0;
    check(portControlConCmd("control_wachstube",0)==1 && strstr(v4last,"extra rooms are not live"),"v5 inactive rooms handled without wrong-level hint");
    check(v4prints==1 && !s_cpCmdPend,"v5 inactive-room error printed once, no teleport queued");
    portControlTick();check(v4bond.pos.x==-1927 && !v4adjcalls,"v5 inactive-room command never teleports");
    s_cpLevel=0;check(portControlConCmd("control_wachstube",0)==0 && v4prints==1,"v5 non-Control level flag uses generic hint only");
    puts("PASS control_v4: control_wachstube queue/tick, primary spot room 93 (-2020,-556) facing east, fallbacks 2/3/4, dead/cutscene/no-spot/other-level refusals, setup untouched; PASS control_v3: guards/D5Ks, orphan ordering, pad positions/looks, repeat hook; 20 stage reloads (10x148 and 10x141 portals); capacity/occupied-room/preflight rejection checks; 93->94->93 at three aperture positions; outside walls closed; armory pads/sentinels/door alignment; real stan walks in/both seam halves/back; walls outside aperture closed; stock route, records, AI and paths preserved; synthetic stream bounds checked; Train gated out.");
    return 0;
}

/* Offline real-ROM regression. NOT the game; no SDL or game startup.
 * Production stan/BG/setup converters, finder, stock binder and Control hook.
 * Includes compiled setup for historical parity and real ROM setup for n=141.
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
static f32 padScale;
f32 get_room_data_float2(void) { return padScale; }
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

extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
static void *readFile(const char *path,u32 *size) {
    FILE *f=fopen(path,"rb");check(f!=NULL,"input file");
    fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    void *p=malloc(*size);check(fread(p,1,*size,f)==*size,"input read");fclose(f);return p;
}
static PadRecord scaledPads[232];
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
int main(int argc,char **argv) {
    u32 size,bgsize;
    check(argc==4,"stan, BG and setup inputs required");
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
        printf("SCALES %g %g %g\n",padScale,level_scale,padScale*level_scale);
        check((padScale*level_scale>0.999999f && padScale*level_scale<1.000001f),"Control reciprocal scales");
        StandTile *before[231];
        for(s32 i=0;i<231;i++)before[i]=floorAt(&scaledPads[i],-1);
        check(before[44] && before[48] && before[229],"stock autogun/other critical pads have floors");
        for(s32 i=0;i<231;i++)init_pathtable_something(&scaledPads[i],scaledPads[i].plink,&scaledPads[i].stan);
        check(scaledPads[44].stan && scaledPads[48].stan && scaledPads[229].stan,"real stock pad binder succeeds before hook");
        /* Reproduce v5's exact failure without loading a game. */
        if(pass==0) {
            setLevelScale(1.0f);
            check(!floorAt(&scaledPads[44],-1),"v5 scale reset breaks autogun pad 44");
            init_pathtable_something(&scaledPads[44],scaledPads[44].plink,&scaledPads[44].stan);
            check(!scaledPads[44].stan,"v5 real binder loses autogun pad 44 floor");
            setLevelScale(controlScale);
        }
        memset(stockrooms,0,sizeof stockrooms);memset(stockportals,0,sizeof stockportals);
        for(s32 i=1;i<93;i++)stockrooms[i].pPriMappingBin=(void *)1;
        s32 n=pass<2?141:148;
        for(s32 i=0;i<n;i++)stockportals[i].offset_portal=(bg_portal_entry *)&oldportal;
        ptr_bgdata_room_fileposition_list=stockrooms;g_BgPortals=stockportals;g_MaxNumRooms=92;
        if(pass==1) {
            ptr_bgdata_room_fileposition_list=(bg_room_data *)(originalBg+(((u32 *)originalBg)[1]&0xffffff));
            g_BgPortals=(bg_portal_data_entry *)(originalBg+(((u32 *)originalBg)[2]&0xffffff));
            for(s32 i=0;i<n;i++)g_BgPortals[i].offset_portal=(bg_portal_entry *)(originalBg+((u32)g_BgPortals[i].offset_portal&0xffffff));
        }
        portControlLevelBegin(LEVELID_CONTROL,fixture);check(s_cpPrepared,"real ROM prepared");
        if(pass==3) {
            StandTile *stockStart=standTileStart;
            /* Bad incoming scale must reject without changing either subsystem. */
            setLevelScale(1.0f);portControlBgReady();
            check(!s_cpLive && standTileStart==stockStart && g_MaxNumRooms==92 &&
                  g_BgPortals==stockportals,"inconsistent scale fails closed before reload");
            setLevelScale(controlScale);
            /* Simulate malformed candidate floor; real finder must reject and
             * re-index the stock image, not leave half-live portals/stan. */
            for(s32 j=0;j<10;j++) {
                StandTile *tile=(void *)(s_cpStan+s_cpFirstOff+s_cpFloorOff+j*0x20);
                for(s32 k=0;k<3;k++)tile->points[k].y=1;
            }
            portControlBgReady();
            check(!s_cpLive && standTileStart==stockStart && g_MaxNumRooms==92 &&
                  g_BgPortals==stockportals && ptr_bgdata_room_fileposition_list==stockrooms &&
                  !firststaninroom[93] && !firststaninroom[94] && level_scale==controlScale,
                  "missing candidate floor rolls back stan and leaves stock BG untouched");
            check(floorAt(&scaledPads[44],-1)!=NULL,"rollback preserves stock autogun floor");
            portControlLevelBegin(LEVELID_CONTROL,fixture);
            puts("PASS fail-closed inconsistent-scale and missing-floor preflights");
        }
        portControlBgReady();check(s_cpLive,"real ROM hook live");
        check(level_scale==controlScale,"hook preserves Control collision scale");
        check(firststaninroom[93] && firststaninroom[94],"both new rooms indexed");
        if(pass==0) {
            coord3d p={.x=-2080*padScale,.y=0,.z=-556*padScale};u8 r[]={93,255};
            setLevelScale(1.0f);check(!stanFindTileBelowPos(&p,r,NULL),"v5 pad 231 no floor reproduced");
            setLevelScale(controlScale);check(stanFindTileBelowPos(&p,r,NULL)!=NULL,"v6 same pad finds floor");
        }
        for(s32 i=0;i<231;i++) {
            StandTile *after=floorAt(&scaledPads[i],-1);
            check((before[i]!=NULL)==(after!=NULL),"all stock pad floor availability preserved");
            if(before[i])check(before[i]->id==after->id && before[i]->room==after->room,"all stock floor IDs preserved");
        }
        for(s32 i=0;i<231;i++)init_pathtable_something(&scaledPads[i],scaledPads[i].plink,&scaledPads[i].stan);
        for(s32 i=0;i<197;i++)init_pathtable_something((PadRecord *)&scaledBounds[i],scaledBounds[i].plink,&scaledBounds[i].stan);
        check(scaledPads[44].stan && scaledPads[48].stan && scaledPads[229].stan,"v6 real stock pad binder preserves critical floors");
        portControlSetup();check(g_CurrentSetup.pads!=scaledPads,"setup published, not aborted");
        for(s32 i=231;i<235;i++) {
            PadRecord *p=&g_CurrentSetup.pads[i];
            check(p->stan && p->stan->room==(i<233?93:94),"guard pad correct floor room");
            printf("PASS ROM pad %d room %d scale %.9g\n",i,p->stan->room,level_scale);
        }
        for(s32 i=197;i<201;i++){
            check(g_CurrentSetup.boundpads[i].stan!=NULL,"new door boundpad floor");
            printf("PASS ROM door boundpad %d room %d\n",i,g_CurrentSetup.boundpads[i].stan->room);
        }
        check(!memcmp(scaledPads,g_CurrentSetup.pads,sizeof(PadRecord)*231),"scaled stock pads unchanged");
        check(!memcmp(scaledBounds,g_CurrentSetup.boundpads,sizeof(BoundPadRecord)*197),"scaled stock boundpads unchanged");
        s32 count=0;
        for(PropDefHeaderRecord *h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(void *)((u32 *)h+sizepropdef(h)))count++;
        check(count==305,"all 305 setup records published");
        printf("PASS ROM stan + real finder + Control scale; %d portals%s; setup completed\n",n,pass==1?" real BG + real setup":" fixture BG + compiled setup");
    }
    return 0;
}

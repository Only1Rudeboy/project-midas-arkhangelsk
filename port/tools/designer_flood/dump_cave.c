/* designer_flood: read-only geometry dump of Caverns for the flood design
 * (Level Designer, v26 draft). NOT the game, nothing is written to the ROM.
 * Loads the stock ROM's Caverns stan / BG / setup through the production
 * converters (same loader as port/tools/flood_v20/test_flood.c), runs the
 * v20 content search (portFlood20Setup) and prints one JSON document:
 * every room (stan tiles with points + links, vertex batch bounds), every
 * portal (polygon), every pad and bound pad (position, room, floor), every
 * door (bound pad, nearest portal), the intro spawn pad and what v20 found.
 * Counts are read from the data, never fixed. Units: authored = BG units. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/port_flood20.c"
#include <assets/image_externs.h>
static void check(s32 ok,const char *why){if(!ok){fprintf(stderr,"FAIL: %s\n",why);exit(1);}}
static void *readFile(const char *path,u32 *size){FILE *f=fopen(path,"rb");check(f!=NULL,path);fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    void *p=malloc(*size+16);check(fread(p,1,*size,f)==*size,"read");fclose(f);return p;}
stagesetup g_CurrentSetup; s32 g_GlobalTimer; s32 g_ClockTimer=1; u32 g_PortHwWork[4096]; enum CAMERAMODE g_CameraMode=CAMERAMODE_FP;
struct player *g_CurrentPlayer;
s32 lvlGetCurrentStageToLoad(void){return LEVELID_CAVERNS;}
DIFFICULTY lvlGetSelectedDifficulty(void){return DIFFICULTY_007;}
s32 getPlayerCount(void){return 1;}
s32 get_cur_playernum(void){return 0;}
s32 lvlGetControlsLockedFlag(void){return 0;}
void portConPrintf(s32 s,const char *fmt,...){}
void portConLogf(const char *fmt,...){}
void ge_dbg_vec(const char *t,const f32 *v,s32 n){}
char *tokenFind(s32 index,const char *str){return NULL;}
void *portAllocHigh(u32 n){return calloc(1,n);}
ChrRecord *g_ChrSlots; s32 g_NumChrSlots; bool g_PlayerInvincible; s32 g_FogSkyIsEnabled=1; s32 display_upper_text_window;
ALBank *g_musicSfxBufferPtr; PropRecord g_Props[64]; static s16 tpIdx[2]={-1,-1}; s16 *ptr_list_object_lookup_indices=tpIdx;
void hudmsgTopShow(char *s){}
s32 portLangCfg(void){return 0;}
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b,s16 id,ALSoundState *st){return NULL;}
void record_damage_kills(f32 a,f32 x,f32 z,s32 pl,s32 arm){}
f32 bondviewGetPlayerDuckingHeightRelated(struct player *p){return 159.0f;}
f32 gunItemGetDestructionAmount(ITEM_IDS it){return 0.0f;}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **st,f32 f,bool b){return TRUE;}
Vtx *dynAllocateVertices(s32 n){return NULL;}
Gfx *applyRoomMatrixToDisplayList(Gfx *g,s32 room){return g;}
u32 osVirtualToPhysical(void *p){return (u32)p;}
s16 viGetViewLeft(void){return 0;} s16 viGetViewTop(void){return 0;} s16 viGetViewWidth(void){return 320;} s16 viGetViewHeight(void){return 240;}
ObjectRecord *objFindByTagId(s32 tag){return NULL;}
bool objIsHealthy(ObjectRecord *o){return TRUE;}
void doorActivate(DoorRecord *d,DOORSTATE st){}
bool handles_shot_actors(ChrRecord *c,s32 part,coord3d *v,s32 w,bool pl){return TRUE;}
bool check_if_imageID_is_light(s32 imageID){return FALSE;}
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern s32 g_portStanFromRom; extern f32 room_data_float2; extern f32 mCurrentLevelVisibilityScale;
extern void sub_GAME_7F0B95D8(s32 room);
struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; }; /* stan.c layout */
extern struct StanPrefixRecord *stan_prefix; extern u8 list_of_tilesizes[];
#include "../control_v14/troom.h"
static stagesetup romSetup; static PadRecord *pads; static s32 npads, nbpads; static f32 sc;
/* the independent all-triangle ray (troom.h): headroom above a spot, authored units */
static double rayFrac(f32 x0,f32 y0,f32 z0,f32 x1,f32 y1,f32 z1){coord3d a,b;a.x=x0/sc;a.y=y0/sc;a.z=z0/sc;b.x=x1/sc;b.y=y1/sc;b.z=z1/sc;return trAllFirst(&a,&b,NULL);}
int main(int argc,char **argv){
    u32 n,ssz,bsz,stsz; s32 i,k,r,first;
    check(argc>=10,"stan bg setup pack scale setupname stanname bgseg visibility [probes]");
    sc=(f32)atof(argv[5]);
    u8 *stan=readFile(argv[1],&stsz),*bg=readFile(argv[2],&bsz),*setup=readFile(argv[3],&ssz);
    check(romfileSetupConvert(setup,ssz,argv[6],NULL),"production setup conversion");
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
    portFlood20Setup();
    if(argc>10){ /* probe mode: lines "x y z dx dy dz" (authored) -> first hit fraction of the all-triangle ray */
        FILE *f=fopen(argv[10],"r");f32 v[6];check(f!=NULL,"probe file");
        while(fscanf(f,"%f %f %f %f %f %f",&v[0],&v[1],&v[2],&v[3],&v[4],&v[5])==6){double t=rayFrac(v[0],v[1],v[2],v[0]+v[3],v[1]+v[4],v[2]+v[5]);printf("%.6f\n",t>1.0?2.0:t);}
        fclose(f);return 0;}
    printf("{\"scale\":%.8f,\"portal_count\":%u,\"room_slots\":%d,\"pad_count\":%d,\"bound_pad_count\":%d,\"rooms_loaded\":%d,\n",sc,n,g_MaxNumRooms,npads,nbpads,ntrooms);
    printf("\"spawn_pad\":%d,\"spawn_room\":%d,\n",f20IntroSpawnPad(),F.spawnRoom);
    printf("\"v20\":{\"armed\":%d,\"trig_room\":%d,\"hall\":[",F.armed,F.trigRoom);
    for(i=0;i<F.nHall;i++)printf("%s%d",i?",":"",F.hall[i]);
    printf("],\"conn\":[");for(i=0;i<F.nConn;i++)printf("%s%d",i?",":"",F.conn[i]);
    printf("],\"shaft\":%d,\"dam_portals\":[",F.shaft);for(i=0;i<F.nDamPortal;i++)printf("%s%d",i?",":"",F.damPortal[i]);
    printf("],\"path_portals\":[");for(i=0;i<F.nPath;i++)printf("%s%d",i?",":"",F.pathPortal[i]);
    printf("],\"hall_floor\":%.2f,\"sill\":%.2f,\"shaft_floor\":%.2f,\"top\":%.2f,\"t1\":%.3f,\"t2\":%.3f,\"t3\":%.3f,\"rate_hall\":%.1f,\"rate_spill\":%.1f,\"rate_joint\":%.1f},\n",
        F.hallFloor*sc,F.sill*sc,F.shaftFloor*sc,F.top*sc,F.t1/60,F.t2/60,F.t3/60,F20_RATE_HALL,F20_RATE_SPILL,F20_RATE_JOINT);
    printf("\"portals\":[");
    for(i=0;i<(s32)n;i++){bg_portal_entry *pe=g_BgPortals[i].offset_portal;printf("%s\n{\"i\":%d,\"a\":%d,\"b\":%d,\"pts\":[",i?",":"",i,g_BgPortals[i].connectedRoom1,g_BgPortals[i].connectedRoom2);
        for(k=0;k<pe->numPoints;k++){coord3d *P=&(&pe->point)[k];printf("%s[%.2f,%.2f,%.2f]",k?",":"",P->x,P->y,P->z);}printf("]}");}
    printf("],\n\"rooms\":[");
    first=1;
    for(r=1;r<g_MaxNumRooms;r++){s_room_info *ri=&g_BgRoomInfo[r];f32 b[6]={1e9,-1e9,1e9,-1e9,1e9,-1e9};
        for(i=0;ri->vtx_batch_bounds&&i<ri->num_vtx_batch_bounds;i++)for(k=0;k<3;k++){if(ri->vtx_batch_bounds[i].min[k]<b[k*2])b[k*2]=ri->vtx_batch_bounds[i].min[k];if(ri->vtx_batch_bounds[i].max[k]>b[k*2+1])b[k*2+1]=ri->vtx_batch_bounds[i].max[k];}
        printf("%s\n{\"room\":%d,\"geom\":%d,\"pos\":[%.2f,%.2f,%.2f],\"bb\":[%.0f,%.0f,%.0f,%.0f,%.0f,%.0f]}",first?"":",",r,trFind(r)!=NULL,ptr_bgdata_room_fileposition_list[r].pos.x,ptr_bgdata_room_fileposition_list[r].pos.y,ptr_bgdata_room_fileposition_list[r].pos.z,b[0],b[1],b[2],b[3],b[4],b[5]);first=0;}
    printf("],\n\"tiles\":[");
    {StandTile *t=stan_prefix->ptr_firstroom;s32 ti=0;
     while(*(u32 *)t){s32 pc=t->tail.hdrTail.pointCount&0xf;
        printf("%s\n{\"i\":%d,\"name\":%u,\"room\":%d,\"pts\":[",ti?",":"",ti,(u32)t->id,(s32)t->room);
        for(k=0;k<pc;k++)printf("%s[%d,%d,%d,%u]",k?",":"",t->points[k].x,t->points[k].y,t->points[k].z,(u32)t->points[k].link);
        printf("]}");ti++;t=(StandTile *)(((u8 *)t)+list_of_tilesizes[pc]);}}
    printf("],\n\"pads\":[");
    for(i=0;i<npads;i++){PadRecord *p=&pads[i];f32 y=0;s32 ok=f20PadFloor(p,&y);
        printf("%s\n{\"pad\":%d,\"pos\":[%.2f,%.2f,%.2f],\"room\":%d,\"floor\":%s}",i?",":"",i,p->pos.x*sc,p->pos.y*sc,p->pos.z*sc,p->stan?(s32)p->stan->room:-1,ok?({static char s[32];snprintf(s,32,"%.2f",y*sc);s;}):"null");}
    printf("],\n\"bound_pads\":[");
    for(i=0;i<nbpads;i++){PadRecord *p=(PadRecord *)&romSetup.boundpads[i];f32 y=0;s32 ok=f20PadFloor(p,&y);
        printf("%s\n{\"pad\":%d,\"pos\":[%.2f,%.2f,%.2f],\"room\":%d,\"floor\":%s}",i?",":"",10000+i,p->pos.x*sc,p->pos.y*sc,p->pos.z*sc,p->stan?(s32)p->stan->room:-1,ok?({static char s[32];snprintf(s,32,"%.2f",y*sc);s;}):"null");}
    printf("],\n\"doors\":[");
    {PropDefHeaderRecord *h;s32 idx=0,nd=0,np=f20PortalCount();
     for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=f20Next(h),idx++){
        if(h->type!=PROPDEF_DOOR)continue;{DoorRecord *d=(DoorRecord *)h;PadRecord *pd=(PadRecord *)&g_CurrentSetup.boundpads[d->pad];f32 best=40.0f;s32 p,bp=-1;
        for(p=0;p<np;p++){f32 lo,hi,dx,dy,dz,dd;coord3d c;if(!f20PortalBox(p,&lo,&hi,&c))continue;dx=c.x-pd->pos.x*sc;dy=c.y-pd->pos.y*sc;dz=c.z-pd->pos.z*sc;dd=sqrtf(dx*dx+dy*dy+dz*dz);if(dd<best){best=dd;bp=p;}}
        printf("%s\n{\"setup_index\":%d,\"model\":%d,\"bound_pad\":%d,\"portal\":%d,\"doorType\":%d,\"doorFlags\":%d,\"keyflags\":%u}",nd++?",":"",idx,(s32)d->obj,10000+d->pad,bp,d->doorType,d->doorFlags,d->keyflags);}}}
    printf("]}\n");
    return 0;
}

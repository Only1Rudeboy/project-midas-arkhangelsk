/* egg_v19: offline real-ROM test of port_egg19.c (the Control lift -> Jungle
 * easter egg). NOT the game. One level per run (test.sh: Control, Jungle).
 * Production setup / stan / BG converters, the real stan.c pad binding.
 * Control: cabin = the intro spawn room, its doors by content, the ride state
 *          machine (leave, return, doors closed, dwell, pause, cinema, death,
 *          a stage change already pending), the stage change to the Jungle
 *          mission entry (from front.c's real table), Agent / 2 players off.
 * Jungle:  stock without a pending ride (and on Agent / 2 players); with
 *          one: the published copy differs from the setup in exactly
 *          Natalya's pad and one appended AR33 pickup; a restart that hands
 *          the copy back appends nothing twice; every content check fails
 *          closed (moved pad, a second guard at the spawn, no template);
 *          the start pad; the pickup gives 100 (ours only); no save;
 *          spawn -> AR33 -> exit and Natalya -> spawn are connected in the
 *          setup's own waypoint graph. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/port_egg19.c"
static s32 fails;
static void check(s32 ok,const char *why){if(!ok){printf("FAIL: %s\n",why);fails++;exit(1);}}
static void *readFile(const char *path,u32 *size){FILE *f=fopen(path,"rb");check(f!=NULL,path);fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    void *p=malloc(*size+16);check(fread(p,1,*size,f)==*size,"read");fclose(f);return p;}
/* ---- harness-owned game state ---- */
stagesetup g_CurrentSetup; s32 g_GlobalTimer; u32 g_PortHwWork[4096]; enum CAMERAMODE g_CameraMode;
struct player *g_CurrentPlayer; static struct player tplayer; static PropRecord tbond;
s32 g_ClockTimer; s32 g_MainStageNum=LEVELID_NONE; s32 selected_stage=LEVELID_CONTROL; s32 briefingpage;
static s32 tstage, tplayers=1; static DIFFICULTY tdiff=DIFFICULTY_007;
s32 lvlGetCurrentStageToLoad(void){return tstage;}
DIFFICULTY lvlGetSelectedDifficulty(void){return tdiff;}
s32 getPlayerCount(void){return tplayers;}
s32 get_cur_playernum(void){return 0;}
static s32 tLoads, tLoadStage=-1, tHud, tFadeComplete; static f32 tFadeTo=-1;
void bossSetLoadedStage(LEVELID s){tLoads++;tLoadStage=s;g_MainStageNum=s;}
void currentPlayerSetFadeColour(s32 r,s32 g,s32 b,f32 f){}
void currentPlayerSetFadeFrac(f32 t,f32 f){tFadeTo=f;}
bool currentPlayerIsFadeComplete(void){return tFadeComplete;}
void hudmsgBottomShow(char *s){tHud++;}
s32 get_is_ramrom_flag(void){return 0;}
void portConPrintf(s32 s,const char *fmt,...){}
void portConLogf(const char *fmt,...){}
void ge_dbg_vec(const char *t,const f32 *v,s32 n){}
char *tokenFind(s32 index,const char *str){return NULL;}
void *portAllocHigh(u32 n){return calloc(1,n);}
#include "missions.h"   /* mission_folder_setup_entries from front.c (test.sh) */
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern s32 g_portStanFromRom; extern f32 room_data_float1, room_data_float2; extern f32 mCurrentLevelVisibilityScale;
static stagesetup romSetup; static s32 npads, nwp; static f32 scale;
static PropDefHeaderRecord *next(PropDefHeaderRecord *h){return (PropDefHeaderRecord *)((u32 *)h+sizepropdef(h));}
static s32 countType(PropDefHeaderRecord *h,s32 t){s32 n=0;for(;h->type!=PROPDEF_END;h=next(h))if(h->type==t)n++;return n;}
static s32 nearestWp(s32 pad){s32 i,b=-1;f32 bd=1e30f;PadRecord *p=&g_CurrentSetup.pads[pad];
    for(i=0;i<nwp;i++){PadRecord *q=&g_CurrentSetup.pads[romSetup.pathwaypoints[i].padID];f32 dx=q->pos.x-p->pos.x,dy=q->pos.y-p->pos.y,dz=q->pos.z-p->pos.z,d=dx*dx+dy*dy+dz*dz;
        if(q->stan&&p->stan&&q->stan->room!=p->stan->room)continue;if(d<bd){bd=d;b=i;}}
    return b;}
static s32 wpPath(s32 a,s32 b,s32 *hops){s32 *dist=malloc(nwp*sizeof(s32)),*q=malloc(nwp*sizeof(s32)),h=0,t=0,i,ok;
    for(i=0;i<nwp;i++)dist[i]=-1;dist[a]=0;q[t++]=a;
    while(h<t){s32 c=q[h++],*nb=romSetup.pathwaypoints[c].neighbours;for(i=0;nb&&nb[i]>=0;i++){s32 n=nb[i]&0xffff;if(n<nwp&&dist[n]<0){dist[n]=dist[c]+1;q[t++]=n;}}}
    ok=dist[b]>=0;*hops=dist[b];free(dist);free(q);return ok;}
/* ------------------------------------------------------------------ Control */
static void tickN(s32 n,s32 clock){s32 i;for(i=0;i<n;i++){g_ClockTimer=clock;portEgg19Tick();}}
static void setDoors(s32 state,f32 pos){s32 i;for(i=0;i<E.ndoors;i++){E.doors[i]->openstate=state;E.doors[i]->openPosition=pos;}}
static void bondIn(s32 room){static StandTile t;t=*g_CurrentSetup.pads[0].stan;t.room=room;tbond.stan=&t;}
static void controlArm(void){static PropRecord fakeDoorProp;s32 i;g_MainStageNum=LEVELID_NONE;tLoads=0;tHud=0;tFadeComplete=0;tFadeTo=-1;
    portEgg19Setup();check(E.ctl==1,"Control 007 solo: egg armed at setup");
    for(i=0;i<E.ndoors;i++)E.doors[i]->prop=&fakeDoorProp;setDoors(DOORSTATE_STATIONARY,0.0f);
    g_CameraMode=CAMERAMODE_FP;tplayer.bonddead=0;bondIn(E.cabin);}
static void controlTests(void){
    s32 sp=e19IntroSpawnPad(),jun=-1,i,other;
    for(i=0;mission_folder_setup_entries[i].folder_text_preset;i++)if(mission_folder_setup_entries[i].stage_id==LEVELID_JUNGLE)jun=i;
    tdiff=DIFFICULTY_AGENT;portEgg19Setup();check(!E.ctl,"Agent: no egg (stock lift)");
    tdiff=DIFFICULTY_007;tplayers=2;portEgg19Setup();check(!E.ctl,"2 players: no egg");tplayers=1;
    controlArm();
    printf("PASS Control setup: intro spawn pad %d (%s), cabin room %d, %d cabin door(s):",sp,g_CurrentSetup.pads[sp].plink,E.cabin,E.ndoors);
    for(i=0;i<E.ndoors;i++)printf(" bound pad %d (%s)",E.doors[i]->pad,g_CurrentSetup.boundpads[E.doors[i]->pad].plink);puts("");
    check(sp==223&&E.cabin==91&&E.ndoors==2,"ROM analysis: cabin = room 91 of pad 223 (p56n), doors on bound pads p138n1/p138n2");
    other=E.cabin==84?85:84;
    /* the start: Bond in the closed cabin for 10 s -> nothing */
    tickN(600,1);check(E.phase==E19_P_START&&tLoads==0&&tHud==0,"start: standing in the closed start lift never rides");
    /* out 100 ticks, back -> not armed */
    bondIn(other);tickN(100,1);bondIn(E.cabin);tickN(5,1);check(E.phase==E19_P_START,"a short step out does not arm");
    bondIn(other);tickN(179,1);check(E.phase==E19_P_START,"179 ticks out: not armed");
    tickN(500,0);check(E.phase==E19_P_START,"paused ticks do not count");
    tickN(1,1);check(E.phase==E19_P_ARMED,"180 ticks out: armed");
    /* other room, doors closed -> nothing */
    tickN(400,1);check(E.phase==E19_P_ARMED&&E.dwell==0,"armed, Bond elsewhere: nothing");
    /* back in, doors open / closing -> nothing */
    bondIn(E.cabin);setDoors(DOORSTATE_STATIONARY,1.0f);tickN(400,1);check(E.phase==E19_P_ARMED,"in the cabin, doors open: no ride");
    setDoors(DOORSTATE_CLOSING,0.3f);tickN(400,1);check(E.phase==E19_P_ARMED,"doors closing: no ride");
    E.doors[0]->openstate=DOORSTATE_STATIONARY;E.doors[0]->openPosition=0.0f;tickN(400,1);check(E.phase==E19_P_ARMED,"one door still closing: no ride");
    setDoors(DOORSTATE_STATIONARY,0.0f);
    g_CameraMode=CAMERAMODE_INTRO;tickN(400,1);check(E.phase==E19_P_ARMED&&E.dwell==0,"cinema camera: no ride");g_CameraMode=CAMERAMODE_FP;
    tplayer.bonddead=1;tickN(400,1);check(E.phase==E19_P_ARMED,"dead Bond: no ride");tplayer.bonddead=0;
    tickN(179,1);check(E.phase==E19_P_ARMED,"closed 179 ticks: no ride yet");
    tickN(300,0);check(E.phase==E19_P_ARMED,"paused: the dwell holds");
    tickN(1,1);check(E.phase==E19_P_RIDE&&tHud==1&&tFadeTo==1.0f&&tLoads==0,"closed 180 ticks: the ride starts (HUD line, fade to black)");
    tickN(30,1);check(tLoads==0,"no stage change before the fade completes");
    tFadeComplete=1;tickN(1,1);
    check(tLoads==1&&tLoadStage==LEVELID_JUNGLE&&selected_stage==LEVELID_JUNGLE&&briefingpage==jun&&E.pending==1&&E.phase==E19_P_DONE,"fade done: Jungle loaded through the mission entry");
    tickN(600,1);check(tLoads==1,"one stage change only");
    printf("PASS Control ride: arms after 180 ticks outside, rides after 180 ticks inside with every door closed; paused / cinema / dead / doors moving never count; Jungle = mission entry %d\n",jun);
    portEgg19MenuStart();check(E.pending==0,"a menu start drops the pending egg");
    /* a stage change already pending: fail closed, back to Control */
    controlArm();bondIn(other);tickN(180,1);bondIn(E.cabin);tickN(180,1);check(E.phase==E19_P_RIDE,"second ride started");
    g_MainStageNum=LEVELID_TITLE;tFadeComplete=1;tickN(1,1);check(tLoads==0&&E.pending==0&&tFadeTo==0.0f&&E.phase==E19_P_DONE,"stage change already pending: no egg, fade back in");
    /* death during the ride */
    controlArm();bondIn(other);tickN(180,1);bondIn(E.cabin);tickN(180,1);tplayer.bonddead=1;tFadeComplete=1;tickN(1,1);
    check(tLoads==0&&E.pending==0&&E.phase==E19_P_DONE,"Bond died during the ride: no egg");tplayer.bonddead=0;
    /* not Control any more (e.g. a later stage reusing the state) */
    controlArm();bondIn(other);tickN(180,1);tstage=LEVELID_CAVERNS;bondIn(E.cabin);tickN(400,1);check(E.phase==E19_P_ARMED&&tLoads==0,"only in Control");tstage=LEVELID_CONTROL;
    printf("PASS Control fail-closed: stage change pending, death during the ride, other stage, Agent, 2 players\n");
}
/* ------------------------------------------------------------------ Jungle */
static void jungleTests(void){
    PropDefHeaderRecord *orig=romSetup.propDefs,*h,*k; s32 ncol=countType(orig,PROPDEF_COLLECTABLE),ng=countType(orig,PROPDEF_GUARD),diffs=0,i,hops;
    s32 sp=e19IntroSpawnPad();
    PadRecord *dummy=&g_CurrentSetup.pads[0],*startp;
    /* stock */
    g_CurrentSetup.propDefs=orig;E.pending=0;portEgg19Setup();check(!E.run&&g_CurrentSetup.propDefs==orig,"no pending ride: stock Jungle");
    startp=dummy;check(!portEgg19StartPad(&startp,1)&&startp==dummy,"no pending ride: stock start");
    check(!portEgg19SuppressSave(),"no pending ride: saves stock");
    E.pending=1;tdiff=DIFFICULTY_AGENT;portEgg19Setup();check(!E.run&&g_CurrentSetup.propDefs==orig&&!E.pending,"Agent: stock Jungle, the pending ride consumed");
    E.pending=1;tdiff=DIFFICULTY_007;tplayers=2;portEgg19Setup();check(!E.run&&g_CurrentSetup.propDefs==orig,"2 players: stock Jungle");tplayers=1;
    /* the egg */
    E.pending=1;portEgg19Setup();check(E.run&&g_CurrentSetup.propDefs==(PropDefHeaderRecord *)s_e19Defs&&!E.pending,"pending ride on 007 solo: egg run");
    check(countType(g_CurrentSetup.propDefs,PROPDEF_COLLECTABLE)==ncol+1&&countType(g_CurrentSetup.propDefs,PROPDEF_GUARD)==ng,"one record more (the AR33), guards unchanged");
    for(h=orig,k=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=next(h),k=next(k)){
        s32 sz=sizepropdef(h);check(sizepropdef(k)==sz&&k->type==h->type,"same record order");
        if(memcmp(h,k,sz*4)){diffs++;check(h->type==PROPDEF_GUARD&&(GuardRecord *)k==E.nat,"only Natalya's record differs");
            {GuardRecord a=*(GuardRecord *)h,b=*(GuardRecord *)k;check(b.PadID==kE19Nat.pad,"Natalya on her egg pad");b.PadID=a.PadID;check(!memcmp(&a,&b,sizeof a),"Natalya: only the pad changed");}}}
    check(diffs==1&&(WeaponObjRecord *)k==E.gun&&next(k)->type==PROPDEF_END,"exactly Natalya changed, the AR33 appended before the end");
    check(E.gun->flags==0&&E.gun->flags2==0&&E.gun->pad==kE19Gun.pad&&E.gun->obj==PROP_CHRM16&&E.gun->weaponnum==ITEM_M16,"the AR33: an unassigned AR33 pickup on its pad, loaded on every difficulty");
    check(E.natChr==1&&E.natFrom==515,"ROM analysis: Natalya = chr 1 (the escort-failure list's chr), pad 515 next to the spawn");
    printf("PASS Jungle egg setup: Natalya chr %d (body %d) pad %d -> %d, AR33 (copy of soldier %d's) on pad %d, stock intro spawn pad %d, nothing else changed\n",
           E.natChr,E.nat->BodyID,E.natFrom,kE19Nat.pad,E.gunTplChr,kE19Gun.pad,sp);
    /* restart handing the copy back: still one AR33 */
    {WeaponObjRecord *g1=E.gun;E.pending=1;portEgg19Setup();check(E.run&&countType(g_CurrentSetup.propDefs,PROPDEF_COLLECTABLE)==ncol+1&&E.gun==g1,"a restart that hands the copy back: still one AR33");}
    /* start pad */
    startp=dummy;check(portEgg19StartPad(&startp,1)&&startp==&E.spawn,"egg: Bond's start pad replaced");
    check(startp->pos.x==g_CurrentSetup.pads[kE19Spawn.pad].pos.x&&startp->pos.z==g_CurrentSetup.pads[kE19Spawn.pad].pos.z&&startp->stan==g_CurrentSetup.pads[kE19Spawn.pad].stan&&startp->stan->room==kE19Spawn.room,"start = pad 422, room 25");
    check(startp->look.x==1.0f&&startp->look.z==0.0f,"facing east");
    startp=dummy;check(!portEgg19StartPad(&startp,0)&&startp==dummy,"no start pads: untouched");
    /* pickup */
    {WeaponObjRecord tmp;s32 q;
     check(portEgg19PickupQty(E.gun,40)==100,"our AR33 gives 100 rounds");
     for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=next(h))if(h->type==PROPDEF_COLLECTABLE&&(WeaponObjRecord *)h!=E.gun){check(portEgg19PickupQty((WeaponObjRecord *)h,40)==40,"every other weapon: stock ammo");}
     tmp=*E.gun;check(portEgg19PickupQty(&tmp,40)==40,"a copy of the record: stock");
     E.gun->weaponnum=ITEM_ROCKETLAUNCH;q=portEgg19PickupQty(E.gun,3);E.gun->weaponnum=ITEM_M16;check(q==3,"converted by the enemy-rockets cheat: stock");
     check(portEgg19SuppressSave(),"egg run: no save");}
    printf("PASS Jungle egg run: start pad 422 facing east, no intro; AR33 pickup 100 rounds (ours only); no save / cheat\n");
    /* waypoint graph: spawn -> AR33 -> exit, Natalya -> Bond */
    {s32 ws=nearestWp(kE19Spawn.pad),wn=nearestWp(kE19Nat.pad),wg=nearestWp(kE19Gun.pad),we=nearestWp(468),h1,h2,h3;
     check(ws>=0&&wn>=0&&wg>=0&&we>=0,"waypoints in every room");
     check(wpPath(ws,wg,&h1)&&wpPath(wg,we,&h2)&&wpPath(wn,ws,&h3),"connected: spawn -> AR33 -> exit, Natalya -> Bond");
     check(g_CurrentSetup.pads[468].stan->room==44,"ROM analysis: exit trigger pad 468 in room 44");
     printf("PASS Jungle paths (setup waypoint graph, %d waypoints): spawn -> AR33 %d hops, AR33 -> exit (pad 468, room 44) %d hops, Natalya -> Bond %d hops\n",nwp,h1,h2,h3);}
    /* fail closed */
    E.pending=0;portEgg19Setup();check(!E.run&&!portEgg19SuppressSave(),"next stage load without a ride: stock, saves stock");
    {f32 old=g_CurrentSetup.pads[kE19Gun.pad].pos.x;g_CurrentSetup.pads[kE19Gun.pad].pos.x+=1.0f/scale;g_CurrentSetup.propDefs=orig;E.pending=1;portEgg19Setup();
     check(!E.run&&g_CurrentSetup.propDefs==orig,"AR33 pad moved: stock Jungle");g_CurrentSetup.pads[kE19Gun.pad].pos.x=old;}
    {f32 old=g_CurrentSetup.pads[kE19Spawn.pad].pos.z;g_CurrentSetup.pads[kE19Spawn.pad].pos.z+=1.0f/scale;E.pending=1;portEgg19Setup();
     check(!E.run&&g_CurrentSetup.propDefs==orig,"spawn pad moved: stock Jungle");g_CurrentSetup.pads[kE19Spawn.pad].pos.z=old;}
    {static u32 cp[0x8000];PropDefHeaderRecord *c;s32 w=0;for(h=orig;h->type!=PROPDEF_END;h=next(h))w+=sizepropdef(h);memcpy(cp,orig,(w+1)*4);
     for(c=(PropDefHeaderRecord *)cp;c->type!=PROPDEF_END;c=next(c))if(c->type==PROPDEF_GUARD&&((GuardRecord *)c)->chrnum==2){((GuardRecord *)c)->PadID=(u16)sp;break;}
     g_CurrentSetup.propDefs=(PropDefHeaderRecord *)cp;E.pending=1;portEgg19Setup();check(!E.run&&g_CurrentSetup.propDefs==(PropDefHeaderRecord *)cp,"a second guard at the spawn: stock Jungle");
     memcpy(cp,orig,(w+1)*4);for(c=(PropDefHeaderRecord *)cp;c->type!=PROPDEF_END;c=next(c))if(c->type==PROPDEF_COLLECTABLE&&((WeaponObjRecord *)c)->weaponnum==ITEM_M16)((WeaponObjRecord *)c)->obj=PROP_CHRKALASH;
     E.pending=1;portEgg19Setup();check(!E.run,"no AR33 template: stock Jungle");
     memcpy(cp,orig,(w+1)*4);for(c=(PropDefHeaderRecord *)cp;c->type!=PROPDEF_END;c=next(c))if(c->type==PROPDEF_PROP){((ObjectRecord *)c)->pad=(s16)kE19Gun.pad;break;}
     E.pending=1;portEgg19Setup();check(!E.run,"AR33 pad taken by an object: stock Jungle");
     g_CurrentSetup.propDefs=orig;}
    printf("PASS Jungle fail-closed: moved pads, a second guard at the spawn, no AR33 template, pad taken -> stock Jungle (normal start)\n");
}
int main(int argc,char **argv){
    u32 ssz,bsz,stsz,n; s32 i,r,k,level=-1;
    setvbuf(stdout,NULL,_IONBF,0);
    check(argc==10,"stan bg setup levelid scale setupname stanname bgseg label");
    if(!strcmp(argv[4],"LEVELID_CONTROL"))level=LEVELID_CONTROL;if(!strcmp(argv[4],"LEVELID_JUNGLE"))level=LEVELID_JUNGLE;
    check(level>=0,"level");scale=(f32)atof(argv[5]);
    u8 *stan=readFile(argv[1],&stsz),*bg=readFile(argv[2],&bsz),*setup=readFile(argv[3],&ssz);
    check(romfileSetupConvert(setup,ssz,argv[6],NULL),"production setup conversion");
    for(i=0;i<10;i++)((u32 *)&romSetup)[i]=((u32 *)setup)[i]?(u32)(setup+((u32 *)setup)[i]):0;
    for(i=0;romSetup.pads[i].plink;i++)romSetup.pads[i].plink=(char *)(setup+(u32)romSetup.pads[i].plink);
    npads=i;
    if(romSetup.boundpads)for(i=0;romSetup.boundpads[i].plink;i++)romSetup.boundpads[i].plink=(char *)(setup+(u32)romSetup.boundpads[i].plink);
    for(nwp=0;romSetup.pathwaypoints&&romSetup.pathwaypoints[nwp].padID>=0;nwp++)romSetup.pathwaypoints[nwp].neighbours=(s32 *)(setup+(u32)romSetup.pathwaypoints[nwp].neighbours);
    check(romfileStanConvert(stan,stsz,argv[7],NULL),"production stan conversion");
    check(romfileBgConvert(bg,bsz,argv[8]),"production BG conversion");
    g_portStanFromRom=1;stanDetermineEOF((void *)stan,0,stan);stanLoadFile((void *)stan);
    setLevelScale(scale);room_data_float1=scale;room_data_float2=1.0f/scale;mCurrentLevelVisibilityScale=1.0f;
    ptr_bgdata_room_fileposition_list=(bg_room_data *)(bg+(((u32 *)bg)[1]&0xffffff));
    g_BgPortals=(bg_portal_data_entry *)(bg+(((u32 *)bg)[2]&0xffffff));
    for(n=0;g_BgPortals[n].offset_portal;n++)g_BgPortals[n].offset_portal=(bg_portal_entry *)(bg+((u32)g_BgPortals[n].offset_portal&0xffffff));
    for(r=1;ptr_bgdata_room_fileposition_list[r].pPointTableBin;r++);
    g_MaxNumRooms=r;
    for(i=0;i<npads;i++){for(k=0;k<3;k++)romSetup.pads[i].pos.f[k]/=scale;init_pathtable_something(&romSetup.pads[i],romSetup.pads[i].plink,&romSetup.pads[i].stan);}
    if(romSetup.boundpads)for(i=0;romSetup.boundpads[i].plink;i++){for(k=0;k<3;k++)romSetup.boundpads[i].pos.f[k]/=scale;init_pathtable_something((PadRecord *)&romSetup.boundpads[i],romSetup.boundpads[i].plink,&romSetup.boundpads[i].stan);}
    g_CurrentSetup=romSetup;
    memset(&tplayer,0,sizeof tplayer);tplayer.prop=&tbond;g_CurrentPlayer=&tplayer;
    tstage=level;tdiff=DIFFICULTY_007;tplayers=1;
    printf("PASS %s: %d pads, %d waypoints, %d rooms (production converters)\n",argv[9],npads,nwp,g_MaxNumRooms);
    if(level==LEVELID_CONTROL)controlTests();else jungleTests();
    printf("ALL %s egg_v19 checks PASS\n",argv[9]);
    return 0;
}

/* sight_v17: offline multi-level real-ROM analysis of the v17 enemy sight
 * (port_caverns15.c c15Applies / c17* / portCav15* / portSight17GunSight).
 * NOT the game. One level per run (test.sh runs Facility, Dam, Archives,
 * Bunker 1, Control, Caverns). Production setup / stan / BG converters, the
 * real bg.c / chrprop.c / propobj.c / stan.c, every ROM room loaded (troom.h),
 * the real hasHead table (generated from the assets by test.sh).
 * Per level:
 *   classify  every setup guard with the runtime rule (c17NotHostile): flags
 *             the chr's AI lists set on him (guard_flags_set_on 0x9D on his
 *             own list, chr_flags_set_on 0xA0 naming him from any list of the
 *             setup), his assigned weapon records, his body; allies,
 *             civilians, story characters must come out "stock"
 *   stock     every non-hostile chr: portCav15Sees / FireLine / GunLine hand
 *             back exactly the stock argument
 *   sight     every hostile guard at his pad, Bond (standing / crouched) on
 *             every pad 60..3000 away: 3D answer; a seen line must not pass
 *             primary level geometry (independent all-room triangle test);
 *             counts vs the stock floor line (level only)
 *   fov       unalerted: facing Bond -> as the 3D line, back to Bond -> never
 *   shots     a player-rules bullet towards every seen Bond stops exactly at
 *             the first primary triangle (independent test)
 *   autogun   portSight17GunSight from the guard's eye == the guard's 3D line
 *             (parity), outside the yaw window never, Agent stock
 *   perf      wall time of every uncached sight query; budget: all hostile
 *             guards re-tracing every C15_SIGHT_TICKS frames (the cache
 *             period) must stay under C17_BUDGET_MS per frame */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/port_caverns15.c"
#include "game/chrobjdata.h"
static void check(s32 ok,const char *why){if(!ok){fprintf(stderr,"FAIL: %s\n",why);printf("FAIL: %s\n",why);exit(1);}}
static void *readFile(const char *path,u32 *size){FILE *f=fopen(path,"rb");check(f!=NULL,path);fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    void *p=malloc(*size+16);check(fread(p,1,*size,f)==*size,"read");fclose(f);return p;}
/* ---- harness-owned game state ---- */
stagesetup g_CurrentSetup; s32 g_GlobalTimer; u32 g_PortHwWork[4096]; enum CAMERAMODE g_CameraMode;
struct player *g_CurrentPlayer; static struct player tplayer; 
static s32 tstage=LEVELID_CAVERNS; static DIFFICULTY tdiff=DIFFICULTY_007;
s32 lvlGetCurrentStageToLoad(void){return tstage;}
DIFFICULTY lvlGetSelectedDifficulty(void){return tdiff;}
s32 get_cur_playernum(void){return 0;}
void portConPrintf(s32 s,const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);puts("");}
void portConLogf(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);}
void ge_dbg_vec(const char *t,const f32 *v,s32 n){}
char *tokenFind(s32 index,const char *str){return NULL;}
void *portAllocHigh(u32 n){return calloc(1,n);}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **st,f32 f,bool b){return TRUE;}
void bondviewGetPropHeightRelatedValues(PropRecord *p,struct rect4f **poly,s32 *e,f32 *t,f32 *b){*e=0;}
void chrUpdateCollisionBounds(PropRecord *prop,rect4f **polygon,s32 *edges,f32 *y_out,f32 *ground){   /* chr.c, same diamond */
    ChrRecord *chr=prop->chr;
    if(chr->actiontype!=ACT_DIE && chr->actiontype!=ACT_DEAD){
        *edges=4;*polygon=&chr->collision_bounds;
        chr->collision_bounds.f[0]=prop->pos.x+chr->chrwidth;chr->collision_bounds.f[1]=prop->pos.z;
        chr->collision_bounds.f[2]=prop->pos.x;chr->collision_bounds.f[3]=prop->pos.z+chr->chrwidth;
        chr->collision_bounds.f[4]=prop->pos.x-chr->chrwidth;chr->collision_bounds.f[5]=prop->pos.z;
        chr->collision_bounds.f[6]=prop->pos.x;chr->collision_bounds.f[7]=prop->pos.z-chr->chrwidth;
        *ground=chr->ground;*y_out=*ground+chr->chrheight;
    } else *edges=0;
}
/* props: g_Props / room prop lists (chrai.c contract: props of the listed rooms) */
#define TNP 32
PropRecord g_Props[TNP]; static s32 tpOn[TNP]; static s16 tpIdx[TNP+1]; s16 *ptr_list_object_lookup_indices=tpIdx;
void __wrap_roomGetProps(s32 *rooms){s32 n=0,i,k;for(i=0;i<TNP;i++){if(!tpOn[i]||!g_Props[i].stan)continue;
    for(k=0;rooms[k]>=0;k++)if(rooms[k]==g_Props[i].stan->room){tpIdx[n++]=i;break;}}tpIdx[n]=-1;}
/* objects: our model boxes (chrobjGetBboxFromObjectRecord wrapped), the real detonate wrapped (counted) */
static ObjectRecord tobj[TNP]; static Model tmodel[TNP]; static struct ModelRoData_BoundingBoxRecord tbb[TNP]; static collision_data tcol[TNP];
struct ModelRoData_BoundingBoxRecord *__wrap_chrobjGetBboxFromObjectRecord(ObjectRecord *o){s32 i=o-tobj;return i>=0&&i<TNP?&tbb[i]:NULL;}
static s32 detonates, breaks;
static union ModelRwData twinrw;
union ModelRwData *__wrap_modelGetNodeRwData(Model *m,ModelNode *n){return &twinrw;}
void __wrap_sub_GAME_7F04DD68(DoorRecord *d){breaks++;twinrw.Switch.visible=FALSE;}
void __wrap_chrobjMaybeDetonateObjectIfFlags(ObjectRecord *o,f32 a,coord3d *p,ITEM_IDS it,s32 pl){detonates++;}
extern s32 romfileSetupConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileStanConvert(u8 *,u32,const char *,const u8 *);
extern s32 romfileBgConvert(u8 *,u32,const char *);
extern s32 init_pathtable_something(PadRecord *,char *,StandTile **);
extern s32 g_portStanFromRom; extern f32 room_data_float2; extern f32 mCurrentLevelVisibilityScale;
extern void sub_GAME_7F0B95D8(s32 room);
#include "../control_v14/troom.h"
/* independent primary-list test (what the player's bullets hit), fraction of a->b, 2 = none */
static double trPrimary(const coord3d *a,const coord3d *b){
    double o[3],dd[3],best=2.0; s32 r; f32 sc=room_data_float1;
    o[0]=a->x*sc;o[1]=a->y*sc;o[2]=a->z*sc;dd[0]=b->x*sc-o[0];dd[1]=b->y*sc-o[1];dd[2]=b->z*sc-o[2];
    for(r=1;r<g_MaxNumRooms;r++){s_room_info *ri=&g_BgRoomInfo[r];if(!ri->model_bin_loaded||!ri->vertices)continue;
        trDlTris(ri->ptr_expanded_mapping_info,ri->usize_primary_DL_binary,(const u8 *)ri->vertices,&ptr_bgdata_room_fileposition_list[r].pos,o,dd,&best,NULL,r);}
    return best;
}
static stagesetup romSetup; static PadRecord *pads; static s32 npads; static f32 padScale;
static ChrRecord soldier, other; static PropRecord *sp, *bp; static ChrRecord bondchr;
/* v17 stand-ins (chr.c / player.c / model.c are not linked) */
ChrRecord *g_ChrSlots; s32 g_NumChrSlots; static s32 tplayers=1; static f32 tyaw;
s32 getPlayerCount(void){return tplayers;}
f32 getsubroty(Model *m){(void)m;return tyaw;}
s32 chrHeardTargetRecently(ChrRecord *c){return c->lastheartarget60>0&&(g_GlobalTimer-c->lastheartarget60)<600;}
static ChrRecord tslots[3];
struct ChrModelFileRecord c_item_entries[HEAD_START+1];   /* hasHead as assets/obseg/chr/<body>/chrModelFileRecord.inc.c (test.sh checks) */
#include <time.h>
#include "hashead.h"   /* kHasHead[] from assets/obseg/chr (test.sh) */
extern AIListRecord g_GlobalAILists[];
extern s32 chraiitemsize(u8 *AIList, s32 offset);
#define C17_BUDGET_MS 1.0
#define C17_NEAR 60.0f
#define C17_FAR 3000.0f
static AIRecord *tAilist(s32 id){s32 i;
    if(id>=0x400&&g_CurrentSetup.ailists){for(i=0;g_CurrentSetup.ailists[i].ailist;i++)if(g_CurrentSetup.ailists[i].ID==id)return g_CurrentSetup.ailists[i].ailist;return NULL;}
    for(i=0;g_GlobalAILists[i].ailist;i++)if(g_GlobalAILists[i].ID==id)return g_GlobalAILists[i].ailist;return NULL;}
static u32 tBe32(const u8 *p){return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
/* chrflags a list sets: 0x9D (self) or 0xA0 with chr == want */
static u32 tListFlags(u8 *l,s32 self,s32 want){s32 o=0,sz,guard=0;u32 f=0;
    if(!l)return 0;
    while(l[o]!=0x04&&guard++<20000){
        if(self&&l[o]==0x9D)f|=tBe32(l+o+1);
        if(!self&&l[o]==0xA0&&l[o+1]==(u8)want)f|=tBe32(l+o+2);
        sz=chraiitemsize(l,o);if(sz<=0)break;o+=sz;}
    return f;}
static const char *kWhy17[]={"hostile","civilian","invincible","story","bodyrange","unarmed"};
int main(int argc,char **argv){
    u32 n,ssz,bsz,stsz; s32 i,r,k; f32 scale; s32 level; const char *label;
    s32 ng=0,nh=0,cls[6]={0},nauto=0;
    s32 stockTriMiss=0,samples=0,seen3=0,seenStock=0,hidden=0,above=0,pen=0,fovBack=0,fovFront=0,fovBad=0,shots=0,shotBad=0,gunPar=0,gunBad=0,stockBad=0,nonh=0;
    double tsum=0,tmax=0; s32 tq=0;
    setvbuf(stdout,NULL,_IONBF,0);
    check(argc==12,"stan bg setup pack levelid scale setupname stanname bgseg label visibility");
    label=argv[10];level=-1;
    {static const struct {const char *n;s32 id;} kL[]={{"LEVELID_FACILITY",LEVELID_FACILITY},{"LEVELID_DAM",LEVELID_DAM},{"LEVELID_ARCHIVES",LEVELID_ARCHIVES},
        {"LEVELID_BUNKER1",LEVELID_BUNKER1},{"LEVELID_CONTROL",LEVELID_CONTROL},{"LEVELID_CAVERNS",LEVELID_CAVERNS},
        {"LEVELID_SILO",LEVELID_SILO},{"LEVELID_AZTEC",LEVELID_AZTEC},{"LEVELID_JUNGLE",LEVELID_JUNGLE}};
     for(i=0;i<(s32)(sizeof kL/sizeof kL[0]);i++)if(!strcmp(kL[i].n,argv[5]))level=kL[i].id;}
    check(level>=0,"known level id");scale=(f32)atof(argv[6]);
    for(i=0;i<HEAD_START&&i<(s32)sizeof kHasHead;i++)c_item_entries[i].hasHead=kHasHead[i];
    u8 *stan=readFile(argv[1],&stsz),*bg=readFile(argv[2],&bsz),*setup=readFile(argv[3],&ssz);
    check(romfileSetupConvert(setup,ssz,argv[7],NULL),"production setup conversion");
    for(i=0;i<10;i++)((u32 *)&romSetup)[i]=((u32 *)setup)[i]?(u32)(setup+((u32 *)setup)[i]):0;
    for(i=0;romSetup.pads[i].plink;i++)romSetup.pads[i].plink=(char *)(setup+(u32)romSetup.pads[i].plink);
    npads=i;
    if(romSetup.ailists)for(i=0;romSetup.ailists[i].ailist;i++)romSetup.ailists[i].ailist=(AIRecord *)(setup+(u32)romSetup.ailists[i].ailist);
    check(romfileStanConvert(stan,stsz,argv[8],NULL),"production stan conversion");
    check(romfileBgConvert(bg,bsz,argv[9]),"production BG conversion");
    g_portStanFromRom=1;stanDetermineEOF((void *)stan,0,stan);stanLoadFile((void *)stan);
    setLevelScale(scale);room_data_float1=scale;padScale=1.0f/scale;room_data_float2=padScale;mCurrentLevelVisibilityScale=(f32)atof(argv[11]);
    ptr_bgdata_room_fileposition_list=(bg_room_data *)(bg+(((u32 *)bg)[1]&0xffffff));
    g_BgPortals=(bg_portal_data_entry *)(bg+(((u32 *)bg)[2]&0xffffff));
    for(n=0;g_BgPortals[n].offset_portal;n++)g_BgPortals[n].offset_portal=(bg_portal_entry *)(bg+((u32)g_BgPortals[n].offset_portal&0xffffff));
    for(r=1;ptr_bgdata_room_fileposition_list[r].pPointTableBin;r++);
    g_MaxNumRooms=r;
    check(trLoadPack(argv[4],-1,-1)>0,"rooms");
    for(i=0;i<ntrooms;i++){bgRoomCalcBB(trooms[i].room);sub_GAME_7F0B95D8(trooms[i].room);}
    pads=malloc((npads+1)*sizeof *pads);memcpy(pads,romSetup.pads,(npads+1)*sizeof *pads);
    for(i=0;i<npads;i++){for(k=0;k<3;k++)pads[i].pos.f[k]*=padScale;init_pathtable_something(&pads[i],pads[i].plink,&pads[i].stan);}
    g_CurrentSetup=romSetup;g_CurrentSetup.pads=pads;
    memset(&tplayer,0,sizeof tplayer);bp=&g_Props[1];tplayer.prop=bp;g_CurrentPlayer=&tplayer;bp->type=PROP_TYPE_VIEWER;tpOn[1]=0;sp=&g_Props[0];
    tstage=level;tdiff=DIFFICULTY_007;tplayers=1;portSight17Force(0);
    portCavernsSetup();
    check(V.armed,"v17 armed on 007 solo by the level setup");
    printf("PASS %s: %u portals, %d room slots, %d pads, %d rooms loaded, v17 armed\n",label,n,g_MaxNumRooms,npads,ntrooms);
    /* ---- the guards ---- */
    {PropDefHeaderRecord *h;
     for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h))){if(h->type==PROPDEF_GUARD)ng++;if(h->type==PROPDEF_AUTOGUN)nauto++;}}
    check(ng>0,"guards in the setup");
    g_ChrSlots=calloc(ng,sizeof(ChrRecord));g_NumChrSlots=ng;
    {PropDefHeaderRecord *h,*h2;s32 j=0;
     for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h))){
        GuardRecord *g=(GuardRecord *)h;ChrRecord *c;u32 fl=0;s32 armed=0;
        if(h->type!=PROPDEF_GUARD)continue;
        c=&g_ChrSlots[j++];c->chrnum=g->chrnum;c->bodynum=g->BodyID<HEAD_START?(s8)g->BodyID:(g->BodyID==0xFF?BODY_Jungle_Commando:-1);
        fl=tListFlags((u8 *)tAilist(g->AIListID),1,0);
        if(g_CurrentSetup.ailists)for(i=0;g_CurrentSetup.ailists[i].ailist;i++)fl|=tListFlags((u8 *)g_CurrentSetup.ailists[i].ailist,0,g->chrnum);
        c->chrflags=fl&(CHRFLAG_INVINCIBLE|CHRFLAG_COUNT_DEATH_AS_CIVILIAN);
        for(h2=g_CurrentSetup.propDefs;h2->type!=PROPDEF_END;h2=(PropDefHeaderRecord *)((u32 *)h2+sizepropdef(h2)))
            if(h2->type==PROPDEF_COLLECTABLE&&(((WeaponObjRecord *)h2)->flags&PROPFLAG_ASSIGNEDTOCHR)&&(s32)((WeaponObjRecord *)h2)->pad==(s32)g->chrnum)armed=1;
        c->weapons_held[0]=armed?&g_Props[9]:NULL;
        c->actiontype=ACT_STAND;c->chrheight=185.0f;c->chrwidth=20.0f;c->prop=NULL;
        {static Model tm;c->model=&tm;}
        c->aioffset=g->PadID;   /* the harness keeps the pad here */
        k=c17NotHostile(c);cls[k]++;if(!k)nh++;
        if(k)printf("  %s: chr %d (pad %d, body %d, AI 0x%x%s%s): %s -> stock sight\n",label,g->chrnum,g->PadID,(s32)g->BodyID,g->AIListID,
                    armed?", armed":", unarmed",c->chrflags?", flags set by its AI lists":"",kWhy17[k]);
     }}
    printf("PASS %s: %d guards: %d hostile (v17), stock: %d civilian, %d invincible, %d story, %d body range, %d unarmed; %d autogun records\n",
           label,ng,nh,cls[1],cls[2],cls[3],cls[4],cls[5],nauto);
    check(nh>0,"hostile guards found");
    /* ---- per guard ---- */
    for(i=0;i<ng;i++){
        ChrRecord *c=&g_ChrSlots[i];s32 pad=(s32)c->aioffset,j;PadRecord *p;coord3d eye;
        if(pad<0||pad>=npads||!pads[pad].stan)continue;
        p=&pads[pad];sp->type=PROP_TYPE_CHR;sp->chr=c;sp->pos=p->pos;sp->stan=p->stan;c->prop=sp;
        c->ground=stanGetPositionYValue(p->stan,p->pos.x,p->pos.z);sp->pos.y=c->ground+30.0f;
        eye.x=sp->pos.x;eye.z=sp->pos.z;eye.y=c->ground+c->chrheight-C15_EYE_DROP;
        if(c17NotHostile(c)){   /* allies / civilians / story: exactly stock */
            nonh++;
            for(j=0;j<npads&&j<40;j++){if(!pads[j].stan)continue;bp->stan=pads[j].stan;bp->pos=pads[j].pos;bp->pos.y=stanGetPositionYValue(pads[j].stan,pads[j].pos.x,pads[j].pos.z)+150.0f;
                c->lastseetarget60=0;tyaw=0;g_GlobalTimer+=7;
                if(portCav15Sees(c,bp,1)!=1||portCav15Sees(c,bp,0)!=0||portCav15FireLine(c,&eye,5)!=5||portCav15GunLine(c,&eye,5)!=5)stockBad++;
                {coord3d e={0},d={0,0,1};StandTile *es=NULL;if(portCav15ShotEnd(c,&eye,&d,&e,&es,ITEM_AK47))stockBad++;}}
            continue;
        }
        for(j=0;j<npads;j++){
            s32 eh;
            if(!pads[j].stan||j==pad)continue;
            for(eh=0;eh<2;eh++){
                coord3d d,chest;f32 L,ys;s32 v,st;StandTile *ms=sp->stan;struct timespec t0,t1;double us;
                bp->stan=pads[j].stan;bp->pos=pads[j].pos;bp->pos.y=stanGetPositionYValue(pads[j].stan,pads[j].pos.x,pads[j].pos.z)+(eh?90.0f:150.0f);
                d.x=bp->pos.x-eye.x;d.y=bp->pos.y-eye.y;d.z=bp->pos.z-eye.z;L=c15Len(&d);
                if(L<C17_NEAR||L>C17_FAR)continue;
                samples++;c->lastseetarget60=1;g_GlobalTimer+=C15_SIGHT_TICKS+1;
                clock_gettime(CLOCK_MONOTONIC,&t0);v=portCav15Sees(c,bp,0);clock_gettime(CLOCK_MONOTONIC,&t1);
                us=(t1.tv_sec-t0.tv_sec)*1e6+(t1.tv_nsec-t0.tv_nsec)/1e3;tsum+=us;tq++;if(us>tmax)tmax=us;
                ys=c->chrheight-C15_EYE_DROP;
                st=stanTestLineUnobstructed(&ms,sp->pos.x,sp->pos.z,bp->pos.x,bp->pos.z,0,ys,ys,0.0f,1.0f)&&ms==bp->stan;
                if(st)seenStock++;
                if(v==1){
                    seen3++;if(!st)above++;
                    chest=bp->pos;chest.y-=C15_CHEST_DY;
                    if(trPrimary(&eye,&bp->pos)<0.999&&trPrimary(&eye,&chest)<0.999){pen++;if(pen<5)printf("PENETRATION %s guard %d pad %d -> pad %d\n",label,c->chrnum,pad,j);}
                    if(eh==0){   /* fov: unalerted, facing / back */
                        f32 face=atan2f(bp->pos.x-sp->pos.x,bp->pos.z-sp->pos.z);
                        c->lastseetarget60=0;c->lastheartarget60=0;
                        tyaw=face;g_GlobalTimer+=C15_SIGHT_TICKS+1;if(portCav15Sees(c,bp,0)==1)fovFront++;else fovBad++;
                        tyaw=face+3.14159265f;g_GlobalTimer+=C15_SIGHT_TICKS+1;if(portCav15Sees(c,bp,1)==0)fovBack++;else fovBad++;
                        c->lastseetarget60=1;
                        {   /* the bullet: stops at the first primary triangle */
                            C15Bullet B;coord3d gun=eye,dir,far;double f;f32 Ld;
                            gun.y=c->ground+110.0f;
                            dir.x=bp->pos.x-gun.x;dir.y=bp->pos.y-20.0f-gun.y;dir.z=bp->pos.z-gun.z;Ld=c15Len(&dir);dir.x/=Ld;dir.y/=Ld;dir.z/=Ld;
                            if(c15BulletTrace(c,&gun,&dir,C15_SHOT_LEN,ITEM_AK47,&B)){
                                shots++;far.x=gun.x+dir.x*C15_SHOT_LEN;far.y=gun.y+dir.y*C15_SHOT_LEN;far.z=gun.z+dir.z*C15_SHOT_LEN;
                                f=trPrimary(&gun,&far);
                                {f32 ind=f<=1.0?(f32)(f*C15_SHOT_LEN):C15_SHOT_LEN;
                                 if(B.stop>ind+5.0f||(B.bgRoom>0&&B.stop<ind-5.0f)){   /* 5 world units: float noise of the stock BG hit vs the double-precision test (as the v15 survey) */
                                     double o[3],dd[3],best=2.0;s32 hr=-1,rr;f32 sc=room_data_float1;
                                     o[0]=gun.x*sc;o[1]=gun.y*sc;o[2]=gun.z*sc;dd[0]=far.x*sc-o[0];dd[1]=far.y*sc-o[1];dd[2]=far.z*sc-o[2];
                                     for(rr=1;rr<g_MaxNumRooms;rr++){s_room_info *ri=&g_BgRoomInfo[rr];if(!ri->model_bin_loaded||!ri->vertices)continue;
                                        trDlTris(ri->ptr_expanded_mapping_info,ri->usize_primary_DL_binary,(const u8 *)ri->vertices,&ptr_bgdata_room_fileposition_list[rr].pos,o,dd,&best,&hr,rr);}
                                     {HitThing ht;coord3d fa=far,ga=gun;memset(&ht,0,sizeof ht);
                                      if(hr>0&&!bgTestBulletHitBackground(&ga,&fa,hr,&ht)){stockTriMiss++;printf("  %s: the player's own room test (bg.c bgTestBulletHitBackground, room %d) misses the triangle at %.1f too: Bond's bullet passes there as well (stock)\n",label,hr,ind);}
                                      else{shotBad++;if(shotBad<5)printf("SHOT MISMATCH %s guard %d (room %d): stop %.1f (BG room %d) independent %.1f (room %d)\n",label,c->chrnum,sp->stan->room,B.stop,B.bgRoom,ind,hr);}}}}
                            }
                        }
                    }
                } else if(st)hidden++;
                if(eh==0&&(j%3)==0){   /* autogun parity: a gun at the guard's eye */
                    static PropRecord gp;static ObjectRecord go;s32 a,b2;
                    memset(&gp,0,sizeof gp);gp.type=PROP_TYPE_OBJ;gp.obj=&go;gp.pos=eye;gp.stan=sp->stan;
                    g_GlobalTimer+=C15_SIGHT_TICKS+1;a=portSight17GunSight(&go,&gp,bp,1,0);
                    b2=c15SightLineFrom(&gp,&eye,bp,&bp->pos,NULL);
                    if(b2!=C15_OK&&b2!=C15_UNLOADED&&b2!=C15_WALK&&b2!=C15_NOBG){coord3d ch=bp->pos;ch.y-=C15_CHEST_DY;s32 b3=c15SightLineFrom(&gp,&eye,bp,&ch,NULL);if(b3==C15_OK||b3==C15_UNLOADED||b3==C15_WALK||b3==C15_NOBG)b2=b3;}
                    b2=b2==C15_OK?1:(b2==C15_UNLOADED||b2==C15_WALK||b2==C15_NOBG)?0:0;
                    if(a==b2&&portSight17GunSight(&go,&gp,bp,0,1)==0)gunPar++;else{gunBad++;if(gunBad<5)printf("AUTOGUN MISMATCH %s: gun %d line %d (guard %d pad %d, Bond pad %d)\n",label,a,b2,c->chrnum,pad,j);}
                }
            }
        }
        c->prop=NULL;
    }
    {   /* Agent: autogun and guards stock */
        static PropRecord gp;static ObjectRecord go;memset(&gp,0,sizeof gp);gp.type=PROP_TYPE_OBJ;gp.obj=&go;gp.pos=pads[0].pos;gp.stan=pads[0].stan;
        tdiff=DIFFICULTY_AGENT;portCavernsSetup();check(!V.armed&&portSight17GunSight(&go,&gp,bp,1,1)==1&&portSight17GunSight(&go,&gp,bp,1,0)==0,"Agent: autogun stock");
        tdiff=DIFFICULTY_007;portCavernsSetup();
    }
    printf("PASS %s sight: %d samples (hostile guard x Bond standing/crouched on every pad %.0f..%.0f away), 3D seen %d (%d where the floor line says no), floor line seen %d, hidden by geometry %d\n",
           label,samples,C17_NEAR,C17_FAR,seen3,above,seenStock,hidden);
    printf("PASS %s fov: unalerted facing Bond sees %d / back turned never: %d (bad %d); shots %d, mismatches %d (stock room-test misses, as Bond's own bullets: %d); autogun parity %d (bad %d); non-hostile stock checks bad %d over %d chrs\n",
           label,fovFront,fovBack,fovBad,shots,shotBad,stockTriMiss,gunPar,gunBad,stockBad,nonh);
    {double mean=tq?tsum/tq:0,perFrame=nh*2.0*mean/C15_SIGHT_TICKS/1000.0;
     printf("PERF %s: %d uncached sight queries, mean %.1f us, max %.1f us; budget: %d hostile guards / %d frames x mean = %.3f ms per frame (limit %.1f)\n",
            label,tq,mean,tmax,nh,C15_SIGHT_TICKS,perFrame,C17_BUDGET_MS);
     check(perFrame<C17_BUDGET_MS,"performance budget");}
    check(pen==0,"3D sight never passes primary level geometry");
    check(shotBad==0,"bullets stop exactly at the player's BG hit");
    check(fovBad==0,"field of view: facing = 3D line, back turned = never");
    check(gunBad==0,"autogun sight = the guard rule");
    check(stockBad==0,"allies / civilians / story characters: exactly stock");
    check(seen3>0,"some sight in 3D");
    printf("ALL %s v17 checks PASS\n",label);
    return 0;
}

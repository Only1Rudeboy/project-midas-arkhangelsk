/* caverns_v15: offline real-ROM runtime test of port_caverns15.c. NOT the game.
 * Production setup / stan / BG converters, the real bg.c (bgTestBulletHitBackground),
 * chrprop.c (chrpropFindClosestBgHitRoom, chrpropAddBulletHit = the player's
 * bullet path), propobj.c (the shared per-object bullet rules) and gun.c
 * (weapon shoot-through table); every ROM room's live buffers (troom.h).
 * Unused game symbols are link stubs that abort when called (stubs.c, made by
 * test.sh). Checks: setup append by content (exactly one soldier, 007 only),
 * fail closed, 3D sight up/down with 0 primary-geometry penetration
 * (independent all-room triangle test), shots stop exactly where the player's
 * BG search stops, object rules (glass passes, bulletproof / crate / chr /
 * door stop), tint and every other chr / difficulty / level stock. */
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
static s32 nrec(void){s32 n=0;PropDefHeaderRecord *h;for(h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h)))n++;return n;}
static void bondAt(s32 pad,f32 eyeh){PadRecord *p=&pads[pad];bp->stan=p->stan;bp->pos=p->pos;bp->pos.y=stanGetPositionYValue(p->stan,p->pos.x,p->pos.z)+eyeh;}
static s32 sees(void){g_GlobalTimer+=C15_SIGHT_TICKS+1;return portCav15Sees(&soldier,bp,0);}
static void spawn(void){
    PadRecord *p=&pads[s_c15Place->pad];
    memset(&soldier,0,sizeof soldier);soldier.chrnum=S.chrnum;soldier.prop=sp;soldier.chrheight=185.0f;soldier.chrwidth=20.0f;soldier.actiontype=ACT_STAND;
    sp->type=PROP_TYPE_CHR;sp->chr=&soldier;sp->pos=p->pos;sp->stan=p->stan;soldier.ground=stanGetPositionYValue(p->stan,p->pos.x,p->pos.z);
    sp->pos.y=soldier.ground+30.0f;tpOn[0]=1;S.rec->Data=&soldier;
}
static s32 tAddObj(s32 i,s32 type,coord3d c,f32 hx,f32 hy,f32 hz,StandTile *st){   /* axis box object, world units */
    ObjectRecord *o=&tobj[i];memset(o,0,sizeof *o);memset(&g_Props[i],0,sizeof g_Props[i]);
    o->type=type;o->model=&tmodel[i];o->mtx.m[0][0]=o->mtx.m[1][1]=o->mtx.m[2][2]=o->mtx.m[3][3]=1.0f;o->runtime_pos=c;
    tbb[i].Bounds.xmin=-hx;tbb[i].Bounds.xmax=hx;tbb[i].Bounds.ymin=-hy;tbb[i].Bounds.ymax=hy;tbb[i].Bounds.zmin=-hz;tbb[i].Bounds.zmax=hz;
    g_Props[i].type=PROP_TYPE_OBJ;g_Props[i].obj=o;g_Props[i].pos=c;g_Props[i].stan=st;tpOn[i]=1;return i;}

/* ---- thorough analysis (argv[5] = "survey"): every free pad of room 16 as the soldier's spot, one forked
 * child per pad (bounded parallel), Bond on 5 points of every floor tile in range, standing + crouched ---- */
#include <unistd.h>
#include <sys/wait.h>
#include <time.h>
extern u8 list_of_tilesizes[];
static s32 tTileSize(StandTile *t){s32 n=STAN_PTCOUNT(t->tail.half);return n>=3&&n<=10?list_of_tilesizes[n]:0;}
static u32 trng=12345u; static f32 tRand(void){trng=trng*1103515245u+12345u;return ((trng>>8)&0xffff)/65535.0f*2.0f-1.0f;}
static s32 padFree(s32 p){PropDefHeaderRecord *h;
    for(h=romSetup.propDefs;h->type!=PROPDEF_END;h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h))){
        if(h->type==PROPDEF_GUARD&&((GuardRecord *)h)->PadID==p)return 0;
        if(h->type!=PROPDEF_GUARD&&sizepropdef(h)*4>=(s32)sizeof(ObjectRecord)-0x40&&!(((ObjectRecord *)h)->flags&PROPFLAG_ASSIGNEDTOCHR)&&((ObjectRecord *)h)->pad==p)return 0;}
    return 1;}
#define C15_SURVEY_TOL 5.0f   /* world units (~1.3 pad units): float noise of the stock BG hit vs the double-precision test */
static s32 surveyPad(s32 pad){
    static C15Place P; s32 samples=0,seen=0,up=0,down=0,maxdy=0,pen=0,aim=0,shots=0,bad=0,sec=0,spread=0,spreadBad=0,tiles=0,rooms[256]={0},nrooms=0,noise=0;f32 maxdev=0;
    f32 near=1e9f; coord3d gun,eye; PropDefHeaderRecord *h;
    P.pad=pad;P.pos[0]=pads[pad].pos.x/padScale;P.pos[1]=pads[pad].pos.y/padScale;P.pos[2]=pads[pad].pos.z/padScale;P.room=pads[pad].stan->room;P.where="survey";
    s_c15Place=&P;portCavernsSetup();
    if(!S.armed){printf("SURVEY pad %d: setup refused\n",pad);return 1;}
    spawn();gun=sp->pos;gun.y=soldier.ground+110.0f;eye=sp->pos;eye.y=soldier.ground+soldier.chrheight-C15_EYE_DROP;
    for(h=romSetup.propDefs;h->type!=PROPDEF_END;h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h)))if(h->type==PROPDEF_GUARD){GuardRecord *g=(GuardRecord *)h;
        if(g->PadID<npads&&pads[g->PadID].stan){f32 dx=pads[g->PadID].pos.x-sp->pos.x,dy=pads[g->PadID].pos.y-sp->pos.y,dz=pads[g->PadID].pos.z-sp->pos.z,d=sqrtf(dx*dx+dy*dy+dz*dz)/padScale;if(d<near)near=d;}}
    for(s32 r=1;r<g_MaxNumRooms&&r<139;r++)for(StandTile *t=firststaninroom[r];t&&t->room==r&&tTileSize(t);t=(StandTile *)((u8 *)t+tTileSize(t))){
        s32 np=STAN_PTCOUNT(t->tail.half),tileSeen=0;f32 cx=0,cz=0;
        for(s32 e=0;e<np;e++){cx+=t->points[e].x;cz+=t->points[e].z;}cx/=np;cz/=np;
        {f32 dx=cx/room_data_float1-sp->pos.x,dz=cz/room_data_float1-sp->pos.z;if(dx*dx+dz*dz>4000.0f*4000.0f)continue;}
        tiles++;
        for(s32 k=0;k<5;k++){
            f32 x=cx,z=cz;if(k){s32 e=(k-1)*np/4;x=(cx+t->points[e].x)*0.5f;z=(cz+t->points[e].z)*0.5f;}
            for(s32 eh=0;eh<2;eh++){
                coord3d d;f32 L,dy;
                bp->stan=t;bp->pos.x=x/room_data_float1;bp->pos.z=z/room_data_float1;bp->pos.y=stanGetPositionYValue(t,bp->pos.x,bp->pos.z)+(eh?90.0f:150.0f);
                d.x=bp->pos.x-eye.x;d.y=bp->pos.y-eye.y;d.z=bp->pos.z-eye.z;L=c15Len(&d);
                if(L>4000.0f||L<60.0f)continue;
                samples++;
                if(sees()==1){coord3d ch=bp->pos;ch.y-=C15_CHEST_DY;seen++;tileSeen=1;
                 dy=(bp->pos.y-eye.y)/padScale;if(dy>100)up++;if(dy<-100)down++;{s32 ady=(s32)(dy<0?-dy:dy);if(ady>maxdy)maxdy=ady;}
                 if(trPrimary(&eye,&bp->pos)<0.999&&trPrimary(&eye,&ch)<0.999){pen++;if(pen<4)printf("SURVEY pad %d PENETRATION sight room %d\n",pad,r);}
                 if(portCav15FireLine(&soldier,&gun,0))aim++;}
                if(L>2500.0f)continue;   /* shots: every sample within range, seen or not */
                /* the shot (aimed at the chest) + 4 spread shots of up to +-3 degrees: stop == the independent primary-list test */
                for(s32 q=0;q<5;q++){
                    C15Bullet B;coord3d dir,far;double f;f32 ind;
                    dir.x=bp->pos.x-gun.x;dir.y=bp->pos.y-20.0f-gun.y;dir.z=bp->pos.z-gun.z;L=c15Len(&dir);dir.x/=L;dir.y/=L;dir.z/=L;
                    if(q){dir.x+=tRand()*0.052f;dir.y+=tRand()*0.052f;dir.z+=tRand()*0.052f;L=c15Len(&dir);dir.x/=L;dir.y/=L;dir.z/=L;}
                    tpOn[1]=0;
                    if(!c15BulletTrace(&soldier,&gun,&dir,C15_SHOT_LEN,S.weapon,&B))continue;
                    if(q)spread++;else shots++;
                    far.x=gun.x+dir.x*C15_SHOT_LEN;far.y=gun.y+dir.y*C15_SHOT_LEN;far.z=gun.z+dir.z*C15_SHOT_LEN;
                    f=trPrimary(&gun,&far);ind=f<=1.0?(f32)(f*C15_SHOT_LEN):C15_SHOT_LEN;
                    {f32 dev=B.stop-ind;if(!(B.stop>ind+1.0f)&&!(B.bgRoom>0&&B.stop<ind-1.0f))dev=0;else if(dev<0)dev=-dev;if(dev>maxdev)maxdev=dev;
                     if(dev>C15_SURVEY_TOL){if(q)spreadBad++;else bad++;if(bad+spreadBad<4)printf("SURVEY pad %d SHOT MISMATCH stop %.1f independent %.1f bgroom %d prop %d\n",pad,B.stop,ind,B.bgRoom,B.stopProp?1:0);}
                     else if(dev>0)noise++;}
                    if(0){}
                    else if(!q){coord3d e2={.x=gun.x+dir.x*B.stop,.y=gun.y+dir.y*B.stop,.z=gun.z+dir.z*B.stop};if(trAllFirst(&gun,&e2,NULL)<0.999)sec++;}
                }
            }
        }
        if(tileSeen&&!rooms[r]){rooms[r]=1;nrooms++;}
    }
    printf("SURVEY pad %d pos %.0f %.0f %.0f: tiles %d samples %d seen %d (up %d down %d maxdy %d) aim %d rooms_seen %d nearest_guard %.0f | pen %d shots %d bad %d sec %d spread %d spreadbad %d noise %d maxdev %.2f\n",
           pad,P.pos[0],P.pos[1],P.pos[2],tiles,samples,seen,up,down,maxdy,aim,nrooms,near,pen,shots,bad,sec,spread,spreadBad,noise,maxdev);
    return pen||bad;   /* sight through primary geometry or a straight shot off the player's BG hit: fail */
}
static s32 survey(s32 jobs,s32 only){
    s32 run=0,cand=0,fail=0,st;
    for(s32 i=0;i<npads;i++){
        if(!pads[i].stan||pads[i].stan->room!=kC15Place.room||!padFree(i))continue;
        if(only>=0&&i!=only)continue;
        cand++;
        if(run>=jobs){wait(&st);run--;if(!WIFEXITED(st)||WEXITSTATUS(st))fail++;}
        if(fork()==0){s32 f=surveyPad(i);fflush(stdout);_exit(f);}
        run++;
    }
    while(run>0){wait(&st);run--;if(!WIFEXITED(st)||WEXITSTATUS(st))fail++;}
    printf("SURVEY done: %d free pads in room %d, %d children failed\n",cand,kC15Place.room,fail);
    return fail;
}
int main(int argc,char **argv){
    u32 n,ssz,bsz,stsz; s32 i,r,before;
    const f32 cavScale=0.26824287f;
    setvbuf(stdout,NULL,_IONBF,0); portSight17Force(-1);   /* v17 has its own test; here the v15 soldier alone */
    check(argc==5||argc>=6,"stan, BG, setup, room pack [survey jobs pad]");
    u8 *stan=readFile(argv[1],&stsz),*bg=readFile(argv[2],&bsz),*setup=readFile(argv[3],&ssz);
    check(romfileSetupConvert(setup,ssz,"UsetupcaveZ",NULL),"production setup conversion");
    for(i=0;i<10;i++)((u32 *)&romSetup)[i]=((u32 *)setup)[i]?(u32)(setup+((u32 *)setup)[i]):0;
    for(i=0;romSetup.pads[i].plink;i++)romSetup.pads[i].plink=(char *)(setup+(u32)romSetup.pads[i].plink);
    npads=i;
    check(romfileStanConvert(stan,stsz,"Tbg_cave_all_p_stanZ",NULL),"production stan conversion");
    check(romfileBgConvert(bg,bsz,"bg/bg_cave_all_p.seg"),"production BG conversion");
    g_portStanFromRom=1;stanDetermineEOF((void *)stan,0,stan);stanLoadFile((void *)stan);
    setLevelScale(cavScale);room_data_float1=cavScale;padScale=1.0f/cavScale;room_data_float2=padScale;mCurrentLevelVisibilityScale=1.0f;
    ptr_bgdata_room_fileposition_list=(bg_room_data *)(bg+(((u32 *)bg)[1]&0xffffff));
    g_BgPortals=(bg_portal_data_entry *)(bg+(((u32 *)bg)[2]&0xffffff));
    for(n=0;g_BgPortals[n].offset_portal;n++)g_BgPortals[n].offset_portal=(bg_portal_entry *)(bg+((u32)g_BgPortals[n].offset_portal&0xffffff));
    for(r=1;ptr_bgdata_room_fileposition_list[r].pPointTableBin;r++);
    g_MaxNumRooms=r;
    check(trLoadPack(argv[4],-1,-1)>0,"rooms");
    for(i=0;i<ntrooms;i++){bgRoomCalcBB(trooms[i].room);sub_GAME_7F0B95D8(trooms[i].room);}
    printf("PASS ROM Caverns: %u portals, %d room slots, %d pads, %d rooms loaded (real bg.c room bounds)\n",n,g_MaxNumRooms,npads,ntrooms);
    pads=malloc((npads+1)*sizeof *pads);memcpy(pads,romSetup.pads,(npads+1)*sizeof *pads);
    for(i=0;i<npads;i++){for(s32 k=0;k<3;k++)pads[i].pos.f[k]*=padScale;init_pathtable_something(&pads[i],pads[i].plink,&pads[i].stan);}
    g_CurrentSetup=romSetup;g_CurrentSetup.pads=pads;
    memset(&tplayer,0,sizeof tplayer);bp=&g_Props[1];tplayer.prop=bp;g_CurrentPlayer=&tplayer;bp->type=PROP_TYPE_VIEWER;tpOn[1]=0;sp=&g_Props[0];
    if(argc>=6&&!strcmp(argv[5],"survey"))return survey(argc>6?atoi(argv[6]):4,argc>7?atoi(argv[7]):-1)?1:0;
    /* ---- setup: exactly one soldier, by content, 007 only ---- */
    before=nrec();
    puts("EXPECTED-ERRORS-BEGIN");
    tdiff=DIFFICULTY_AGENT;portCavernsSetup();check(!S.armed && g_CurrentSetup.propDefs==romSetup.propDefs,"Agent: setup untouched");
    tdiff=DIFFICULTY_00;portCavernsSetup();check(!S.armed && g_CurrentSetup.propDefs==romSetup.propDefs,"00 Agent: setup untouched");
    tdiff=DIFFICULTY_007;tplayers=2;portCavernsSetup();check(!S.armed && g_CurrentSetup.propDefs==romSetup.propDefs,"007 with 2 players (multiplayer Caverns): setup untouched");tplayers=1;
    tdiff=DIFFICULTY_007;tstage=LEVELID_CONTROL;portCavernsSetup();check(!S.level && !S.armed && g_CurrentSetup.propDefs==romSetup.propDefs,"other level: inert");
    tstage=LEVELID_CAVERNS;
    {coord3d keep=pads[kC15Place.pad].pos;pads[kC15Place.pad].pos.x+=5.0f*padScale;portCavernsSetup();check(!S.armed && g_CurrentSetup.propDefs==romSetup.propDefs,"moved pad: no soldier");pads[kC15Place.pad].pos=keep;}
    puts("EXPECTED-ERRORS-END");
    portCavernsSetup();
    check(S.armed && g_CurrentSetup.propDefs!=romSetup.propDefs,"007: soldier appended");
    check(nrec()==before+2,"exactly two records appended (guard + weapon)");
    check(S.chrnum>=256,"chr id >= 256 (no AI list can name him)");
    {GuardRecord *g=S.rec,*t=NULL;PropDefHeaderRecord *h;for(h=romSetup.propDefs;h->type!=PROPDEF_END;h=(PropDefHeaderRecord *)((u32 *)h+sizepropdef(h)))if(h->type==PROPDEF_GUARD&&((GuardRecord *)h)->chrnum==S.tplChr)t=(GuardRecord *)h;
     check(t&&g->BodyID==t->BodyID&&g->HeadID==t->HeadID&&g->AIListID==t->AIListID&&g->health==t->health&&g->ReactionTime==t->ReactionTime&&g->PadID==kC15Place.pad,"copy of the template (body/head/AI/health/reaction), our pad");
     printf("PASS setup: %d -> %d records, soldier chr %d on pad %d, template guard %d (pad %d, body %d, head %d, AI %d), item %d\n",before,nrec(),S.chrnum,g->PadID,S.tplChr,S.tplPad,g->BodyID,g->HeadID,g->AIListID,(s32)S.weapon);}
    portCavernsSetup();check(S.armed && nrec()==before+2,"stage restart (our copy handed back): still exactly one soldier");
    puts("PASS restart: still exactly one soldier");
    spawn();
    /* ---- sight / shots from every pad of the level (Bond standing, crouched) ---- */
    {
        s32 samples=0,s3=0,up=0,down=0,pen=0,shots=0,shotBad=0,secPass=0,aimOk=0,maxdy=0; coord3d gun;
        gun=sp->pos;gun.y=soldier.ground+110.0f;
        for(i=0;i<npads;i++){
            for(s32 eh=0;eh<2;eh++){
                coord3d eye={.x=sp->pos.x,.y=soldier.ground+soldier.chrheight-C15_EYE_DROP,.z=sp->pos.z},d;f32 L,dy;s32 v;
                if(!pads[i].stan||i==kC15Place.pad)continue;
                bondAt(i,eh?90.0f:150.0f);
                d.x=bp->pos.x-eye.x;d.y=bp->pos.y-eye.y;d.z=bp->pos.z-eye.z;L=c15Len(&d);
                if(L>4000.0f||L<60.0f)continue;
                samples++;v=sees();
                if(v==1){
                    coord3d ch=bp->pos;ch.y-=C15_CHEST_DY;
                    s3++;dy=(bp->pos.y-eye.y)/padScale;if(dy>100)up++;if(dy<-100)down++;if((s32)(dy<0?-dy:dy)>maxdy)maxdy=(s32)(dy<0?-dy:dy);
                    if(trPrimary(&eye,&bp->pos)<0.999 && trPrimary(&eye,&ch)<0.999){pen++;if(pen<5)printf("PENETRATION sight to pad %d\n",i);}
                    if(portCav15FireLine(&soldier,&gun,0))aimOk++;
                    if(!eh)printf("  seen: Bond on pad %d (room %d, %.0f %.0f %.0f), height %+.0f\n",i,pads[i].stan->room,pads[i].pos.x/padScale,pads[i].pos.y/padScale,pads[i].pos.z/padScale,dy);
                }
                if(eh==0){   /* a shot along the line to Bond: stops exactly at the first primary triangle */
                    C15Bullet B;coord3d dir,far;double f;
                    dir.x=bp->pos.x-gun.x;dir.y=bp->pos.y-20.0f-gun.y;dir.z=bp->pos.z-gun.z;L=c15Len(&dir);dir.x/=L;dir.y/=L;dir.z/=L;
                    tpOn[1]=0;
                    if(!c15BulletTrace(&soldier,&gun,&dir,C15_SHOT_LEN,S.weapon,&B))continue;
                    shots++;
                    far.x=gun.x+dir.x*C15_SHOT_LEN;far.y=gun.y+dir.y*C15_SHOT_LEN;far.z=gun.z+dir.z*C15_SHOT_LEN;
                    f=trPrimary(&gun,&far);
                    {f32 ind=f<=1.0?(f32)(f*C15_SHOT_LEN):C15_SHOT_LEN;
                     if(B.stop>ind+1.0f||(B.bgRoom>0&&B.stop<ind-1.0f)){shotBad++;if(shotBad<5)printf("SHOT MISMATCH pad %d: stop %.1f independent %.1f\n",i,B.stop,ind);}
                     else{coord3d e2={.x=gun.x+dir.x*B.stop,.y=gun.y+dir.y*B.stop,.z=gun.z+dir.z*B.stop};if(trAllFirst(&gun,&e2,NULL)<0.999)secPass++;}}
                }
            }
        }
        printf("PASS sight: %d Bond samples (every pad, standing/crouched), seen in 3D %d (%d above him >100, %d below >100, max height difference %d), firing line clear %d\n",samples,s3,up,down,maxdy,aimOk);
        printf("PASS shots: %d traced, stop = the first primary-list triangle (independent all-room test) in all but %d; %d of them pass secondary-list BG (glass/grilles) like Bond's bullets\n",shots,shotBad,secPass);
        check(pen==0,"3D sight never passes primary level geometry");
        check(shotBad==0,"bullets stop exactly at the player's BG hit");
        check(s3>0 && (up>0||down>0),"sight in 3D across height differences");
    }
    /* ---- v15.1: "sees Bond but never fires" (Rudi's 007 run, ingame_ge_direct_2028.log) ----
     * The stock walk/run-and-fire attacks (m_AttackBond: TRYFiringWalk / TRYFiringRun, Bond >= 1000
     * away) carry him straight at Bond into the ramp edge. Aiming across the shaft from there his
     * muzzle is above the open shaft: the stock gun-hand test (chraction.c chrlvFireWeaponRelated,
     * 2D floor line feet -> muzzle, CDTYPE_DOORS) fails, every shot is cancelled (firecount--, no
     * muzzle flash) and he only aims - for every Bond spot he sees. Reproduced here with the real
     * stan.c; then the v15.1 gun-hand line (player-rules bullet body -> muzzle) on the same spots. */
    {
        s32 seenAt=0,stockCancel=0,fixedFire=0,fireLine=0,wallTests=0,wallStops=0,k; f32 reach=50.0f,muzzleH=110.0f;
        coord3d home=sp->pos; StandTile *homeStan=sp->stan; f32 homeGround=soldier.ground;
        for(i=0;i<npads;i++){
            f32 dx,dz,l,rr,edge; StandTile *st; coord3d mz; s32 stock;
            if(!pads[i].stan||i==kC15Place.pad)continue;
            sp->pos=home;sp->stan=homeStan;soldier.ground=homeGround;
            bondAt(i,150.0f);if(sees()!=1)continue;
            dx=bp->pos.x-sp->pos.x;dz=bp->pos.z-sp->pos.z;l=sqrtf(dx*dx+dz*dz);if(l<reach*4)continue;dx/=l;dz/=l;
            /* walk straight at Bond (the stock move test, chr.c: 0x1f, his height - 20 / 20) to where it stops */
            tpOn[0]=0;
            for(rr=5.0f;rr<l;rr+=5.0f){st=homeStan;if(!stanTestLineUnobstructed(&st,home.x,home.z,home.x+dx*rr,home.z+dz*rr,0x1f,soldier.chrheight-20.0f,20.0f,0.0f,1.0f))break;}
            edge=rr-5.0f-soldier.chrwidth;
            if(edge<0.0f){tpOn[0]=1;continue;}
            st=homeStan;check(stanTestLineUnobstructed(&st,home.x,home.z,home.x+dx*edge,home.z+dz*edge,0x1f,soldier.chrheight-20.0f,20.0f,0.0f,1.0f)&&st,"edge spot reachable");
            tpOn[0]=1;
            sp->pos.x=home.x+dx*edge;sp->pos.z=home.z+dz*edge;sp->stan=st;soldier.ground=stanGetPositionYValue(st,sp->pos.x,sp->pos.z);sp->pos.y=soldier.ground+30.0f;
            if(sees()!=1)continue;
            seenAt++;
            mz.x=sp->pos.x+dx*reach;mz.z=sp->pos.z+dz*reach;mz.y=soldier.ground+muzzleH;
            st=sp->stan;stock=stanTestLineUnobstructed(&st,sp->pos.x,sp->pos.z,mz.x,mz.z,CDTYPE_DOORS,muzzleH,muzzleH,0.0f,1.0f)!=0;
            if(!stock)stockCancel++;
            if(portCav15GunLine(&soldier,&mz,stock))fixedFire++;
            if(portCav15FireLine(&soldier,&mz,0))fireLine++;
            if(i==232)printf("  console spot (pad 232): soldier at the ramp edge %.0f from his pad, sees Bond (height %+.0f), muzzle %.0f ahead: stock gun-hand test %s, v15.1 %s, firing line to Bond %s\n",
                edge/padScale,(soldier.ground+soldier.chrheight-C15_EYE_DROP-bp->pos.y)/padScale,reach/padScale,stock?"ok":"CANCELS the shot",portCav15GunLine(&soldier,&mz,stock)?"fires":"no shot",portCav15FireLine(&soldier,&mz,0)?"clear":"blocked");
        }
        printf("PASS reproduced: Bond seen from the ramp edge on %d spots; the stock gun-hand floor test cancels the shot on %d of them (aims, never fires)\n",seenAt,stockCancel);
        check(seenAt>=10&&stockCancel*2>seenAt,"bug reproduced: seen from the ramp edge, stock gun-hand test cancels the shots");
        check(fixedFire==seenAt,"v15.1: he fires on every spot he sees Bond from (muzzle over open air)");
        check(fireLine*2>seenAt,"v15.1: the firing line from the muzzle reaches Bond on most of them");
        printf("PASS fixed: v15.1 gun-hand line fires on %d/%d, firing line (muzzle -> Bond, player rules) clear on %d\n",fixedFire,seenAt,fireLine);
        /* never through walls: muzzle beyond the level geometry in front of him -> no shot, even when the stock test passes */
        sp->pos=home;sp->stan=homeStan;soldier.ground=homeGround;
        for(k=0;k<72;k++){
            f32 a=k*(6.2831853f/72.0f),dx=sinf(a),dz=cosf(a),D,rr; s32 room; coord3d body,dir,mz; StandTile *st;
            body.x=home.x;body.z=home.z;body.y=homeGround+muzzleH;dir.x=dx;dir.y=0.0f;dir.z=dz;
            check(c15Bg(&body,&dir,600.0f,&D,&room,NULL),"BG search");
            if(room<=0||D>500.0f||D<soldier.chrwidth+30.0f)continue;
            rr=D-soldier.chrwidth-10.0f;st=homeStan;tpOn[0]=0;
            if(!stanTestLineUnobstructed(&st,home.x,home.z,home.x+dx*rr,home.z+dz*rr,0x1f,soldier.chrheight-20.0f,20.0f,0.0f,1.0f)||!st){tpOn[0]=1;continue;}
            tpOn[0]=1;
            sp->pos.x=home.x+dx*rr;sp->pos.z=home.z+dz*rr;sp->stan=st;soldier.ground=stanGetPositionYValue(st,sp->pos.x,sp->pos.z);sp->pos.y=soldier.ground+30.0f;
            mz.x=sp->pos.x+dx*reach;mz.z=sp->pos.z+dz*reach;mz.y=soldier.ground+muzzleH;
            {coord3d b2={.x=sp->pos.x,.y=mz.y,.z=sp->pos.z};f32 D2;s32 r2;check(c15Bg(&b2,&dir,reach,&D2,&r2,NULL),"BG search 2");if(r2<=0||D2>=reach-1.0f){sp->pos=home;sp->stan=homeStan;soldier.ground=homeGround;continue;}}
            wallTests++;
            if(!portCav15GunLine(&soldier,&mz,1)&&!portCav15GunLine(&soldier,&mz,0))wallStops++;
            else printf("WALL PENETRATION: muzzle beyond the wall at %d deg\n",k*5);
            sp->pos=home;sp->stan=homeStan;soldier.ground=homeGround;
        }
        check(wallTests>0&&wallStops==wallTests,"v15.1: muzzle behind level geometry never fires (stock answer overridden)");
        printf("PASS walls: muzzle behind level geometry -> no shot in %d/%d directions (also when the stock floor test passes)\n",wallStops,wallTests);
        /* a crate between his body and the muzzle stops it; another chr / Agent: stock */
        {
            coord3d mz,mid; f32 dx,dz,l;
            bondAt(232,150.0f);dx=bp->pos.x-home.x;dz=bp->pos.z-home.z;l=sqrtf(dx*dx+dz*dz);dx/=l;dz/=l;
            mz.x=home.x+dx*reach;mz.z=home.z+dz*reach;mz.y=homeGround+muzzleH;
            check(portCav15GunLine(&soldier,&mz,0)==1,"clear muzzle line on his pad");
            mid.x=home.x+dx*reach*0.6f;mid.z=home.z+dz*reach*0.6f;mid.y=mz.y;
            tAddObj(8,PROPDEF_PROP,mid,6,20,6,homeStan);
            check(portCav15GunLine(&soldier,&mz,1)==0,"crate between body and muzzle: no shot");
            tpOn[8]=0;
            puts("EXPECTED-ERRORS-BEGIN");
            memset(&other,0,sizeof other);other.chrnum=11;other.chrheight=185;other.chrwidth=20;other.actiontype=ACT_STAND;other.prop=&g_Props[6];
            g_Props[6].type=PROP_TYPE_CHR;g_Props[6].chr=&other;g_Props[6].pos=home;g_Props[6].stan=homeStan;
            check(portCav15GunLine(&other,&mz,0)==0&&portCav15GunLine(&other,&mz,1)==1,"another chr: stock gun-hand answer");
            tdiff=DIFFICULTY_AGENT;check(portCav15GunLine(&soldier,&mz,0)==0,"Agent: stock gun-hand answer");tdiff=DIFFICULTY_007;
            trSet(kC15Place.room,0);check(portCav15GunLine(&soldier,&mz,0)==0&&portCav15GunLine(&soldier,&mz,1)==1,"room not loaded: stock gun-hand answer");trSet(kC15Place.room,1);
            puts("EXPECTED-ERRORS-END");
            memset(&g_Props[6],0,sizeof g_Props[6]);
        }
        puts("PASS gun-hand line: crate between body and muzzle stops it; other chr, Agent, unloaded room -> stock");
        sp->pos=home;sp->stan=homeStan;soldier.ground=homeGround;
    }
    /* ---- object rules on a clear line ---- */
    {
        s32 found=-1; coord3d eye,mid,dir,gun; f32 L; C15Bullet B;
        eye.x=sp->pos.x;eye.z=sp->pos.z;eye.y=soldier.ground+soldier.chrheight-C15_EYE_DROP;
        for(i=0;i<npads&&found<0;i++){if(!pads[i].stan||i==kC15Place.pad)continue;bondAt(i,150.0f);
            {f32 dx=bp->pos.x-eye.x,dz=bp->pos.z-eye.z;if(dx*dx+dz*dz<300.0f*300.0f)continue;}
            if(sees()==1&&pads[i].stan->room==kC15Place.room)found=i;}
        check(found>=0,"a clear 3D line in the soldier's room");
        gun=eye;dir.x=bp->pos.x-gun.x;dir.y=bp->pos.y-gun.y;dir.z=bp->pos.z-gun.z;L=c15Len(&dir);dir.x/=L;dir.y/=L;dir.z/=L;
        mid.x=gun.x+dir.x*L*0.5f;mid.y=gun.y+dir.y*L*0.5f;mid.z=gun.z+dir.z*L*0.5f;
        printf("PASS test line: soldier eye -> Bond on pad %d (room %d), %.0f long, height %+.0f\n",found,pads[found].stan->room,L/padScale,(bp->pos.y-eye.y)/padScale);
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stop>=L-C15_BOND_R,"clear line: the bullet reaches Bond");
        tAddObj(5,PROPDEF_GLASS,mid,30,30,3,sp->stan);detonates=0;
        check(sees()==1,"glass: seen through");
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stop>=L-C15_BOND_R,"glass: the bullet passes (as Bond's)");
        {coord3d e=gun;StandTile *es=NULL;check(portCav15ShotEnd(&soldier,&gun,&dir,&e,&es,S.weapon)&&detonates==1,"glass passed takes the shot damage");}
        tobj[5].flags2|=PROPFLAG2_00100000;
        check(sees()==1,"bulletproof glass: seen through");
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stopProp==&g_Props[5]&&B.stop<L*0.6f,"bulletproof glass stops the bullet");
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,ITEM_RUGER,&B)&&B.stop>=L-C15_BOND_R,"bulletproof glass: the Cougar passes (as Bond's)");
        tobj[5].flags2&=~PROPFLAG2_00100000;tobj[5].flags|=PROPFLAG2_00020000;
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stopProp==&g_Props[5],"glass flagged 0x20000: counts as solid");
        tobj[5].flags=0;tobj[5].type=PROPDEF_PROP;
        check(sees()==0,"crate: blocks sight");
        {coord3d e=gun;StandTile *es=NULL;check(portCav15ShotEnd(&soldier,&gun,&dir,&e,&es,S.weapon)&&stanSavedColl_posData==&g_Props[5]&&c15Len(&(coord3d){.x=e.x-gun.x,.y=e.y-gun.y,.z=e.z-gun.z})<L*0.6f,"crate: stops the bullet, reported as hit prop");}
        check(!portCav15FireLine(&soldier,&gun,1),"crate: no firing line");
        tobj[5].flags2|=PROPFLAG2_SHOOTTHROUGH;
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stop>=L-C15_BOND_R,"shoot-through object: passed (as Bond's)");
        tpOn[5]=0;
        memset(&other,0,sizeof other);other.chrnum=11;other.chrheight=185;other.chrwidth=20;other.actiontype=ACT_STAND;
        g_Props[6].type=PROP_TYPE_CHR;g_Props[6].chr=&other;g_Props[6].pos=mid;g_Props[6].stan=sp->stan;other.ground=mid.y-100;other.prop=&g_Props[6];tpOn[6]=1;
        check(sees()==0,"another guard blocks sight");
        check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stopProp==&g_Props[6],"another guard stops the bullet");
        other.actiontype=ACT_DEAD;check(sees()==1,"dead guard: no block");tpOn[6]=0;
        /* ---- the door window (Bond: node Switches[3] of a skeleton_door model passes; 3 hits break it) ---- */
        {
            static DoorRecord door; static Model dm; static ModelFileHeader dh; static ModelNode dn[4]; static ModelNode *dsw[4];
            static struct ModelRoData_BoundingBoxRecord wbox; static collision_data dcol; PropRecord *dp=&g_Props[7]; f32 cx,cz,ex,ez,nl;
            memset(&door,0,sizeof door);memset(&dh,0,sizeof dh);memset(dn,0,sizeof dn);memset(&dm,0,sizeof dm);
            door.type=PROPDEF_DOOR;door.doorType=DOORTYPE_SLIDING;door.model=&dm;dm.obj=&dh;dh.Skeleton=&skeleton_door;dh.Switches=dsw;
            dsw[0]=NULL;dsw[1]=&dn[1];dsw[2]=&dn[2];dsw[3]=&dn[3];dn[2].Data=(union ModelRoData *)&wbox;
            /* the door slab: across the line at its middle, 8 thick, 120 wide, 200 high; mtx = its frame (x along the slab, z through it) */
            ex=-dir.z;ez=dir.x;nl=sqrtf(ex*ex+ez*ez);ex/=nl;ez/=nl;cx=dir.x/sqrtf(dir.x*dir.x+dir.z*dir.z);cz=dir.z/sqrtf(dir.x*dir.x+dir.z*dir.z);
            door.mtx.m[0][0]=ex;door.mtx.m[0][2]=ez;door.mtx.m[1][1]=1;door.mtx.m[2][0]=cx;door.mtx.m[2][2]=cz;door.mtx.m[3][3]=1;door.runtime_pos=mid;
            dcol.edges=4;
            {f32 hw=60,ht=4;s32 k;f32 sx[4]={-hw,hw,hw,-hw},sz[4]={-ht,-ht,ht,ht};for(k=0;k<4;k++){dcol.polygon[k].f[0]=mid.x+ex*sx[k]+cx*sz[k];dcol.polygon[k].f[1]=mid.z+ez*sx[k]+cz*sz[k];}}
            dcol.bottom=mid.y-100;dcol.top=mid.y+100;door.ptr_allocated_collisiondata_block=&dcol;door.flags=PROPFLAG_00000100;
            memset(dp,0,sizeof *dp);dp->type=PROP_TYPE_DOOR;dp->obj=(ObjectRecord *)&door;dp->pos=mid;dp->stan=sp->stan;tpOn[7]=1;
            /* window box (model space) on the line */
            wbox.Bounds.xmin=-25;wbox.Bounds.xmax=25;wbox.Bounds.ymin=-30;wbox.Bounds.ymax=30;wbox.Bounds.zmin=-2;wbox.Bounds.zmax=2;twinrw.Switch.visible=TRUE;
            check(sees()==1,"door window: seen through");
            check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stop>=L-C15_BOND_R,"door window: the bullet passes (as Bond's, node Switches[3])");
            {s32 k;for(k=0;k<3;k++){coord3d e=gun;StandTile *es=NULL;check(portCav15ShotEnd(&soldier,&gun,&dir,&e,&es,S.weapon),"window shot traced");}}
            check(door.unkbd==3&&breaks==1&&!twinrw.Switch.visible,"three window hits break it (objHit / sub_GAME_7F04DD68)");
            check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stop>=L-C15_BOND_R&&!B.shot.hits[0].prop,"broken window: passes without a hit");
            check(sees()==1,"broken window: seen through");
            twinrw.Switch.visible=TRUE;door.unkbd=0;
            wbox.Bounds.ymin=70;wbox.Bounds.ymax=95;   /* the window above the line: the line hits the door panel */
            check(sees()==0,"door panel: blocks sight");
            check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stopProp==dp&&B.stop<L*0.6f,"door panel: stops the bullet");
            wbox.Bounds.ymin=-30;wbox.Bounds.ymax=30;door.flags|=PROPFLAG2_00020000;
            check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stopProp==dp,"window of a door flagged 0x20000: solid (as Bond's)");
            door.flags&=~PROPFLAG2_00020000;dh.Skeleton=NULL;
            check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stopProp==dp,"no skeleton_door model: no window, solid");
            dcol.edges=0;check(c15BulletTrace(&soldier,&gun,&dir,L+40.0f,S.weapon,&B)&&B.stop>=L-C15_BOND_R&&sees()==1,"open door (no collision prism): passes");
            tpOn[7]=0;
            puts("PASS door window: passes like Bond's bullet (seen through), 3 hits break it, broken = no hit, panel / 0x20000 / non-window door stop, open door passes");
        }
        puts("PASS object rules: glass passes (+damage), bulletproof stops (Cougar passes), 0x20000 glass solid, crate stops/blocks, shoot-through passes, guard stops/blocks");
        /* ---- fail closed / stock ---- */
        puts("EXPECTED-ERRORS-BEGIN");
        check(sees()==1,"baseline");
        trSet(kC15Place.room,0);g_GlobalTimer+=10;check(portCav15Sees(&soldier,bp,0)==0&&portCav15Sees(&soldier,bp,1)==1,"room not loaded: stock answer");
        {coord3d e=gun;StandTile *es=NULL;check(!portCav15ShotEnd(&soldier,&gun,&dir,&e,&es,S.weapon),"room not loaded: stock shot");}
        trSet(kC15Place.room,1);
        {bg_portal_data_entry *pk=g_BgPortals;g_BgPortals=NULL;g_GlobalTimer+=10;check(portCav15Sees(&soldier,bp,0)==0,"no portal table: stock");g_BgPortals=pk;}
        tdiff=DIFFICULTY_AGENT;check(portCav15Sees(&soldier,bp,0)==0&&!portCav15Tint(&soldier),"Agent: stock, no tint");tdiff=DIFFICULTY_007;
        tstage=LEVELID_CONTROL;check(portCav15Sees(&soldier,bp,0)==0&&!portCav15Tint(&soldier),"other level: stock");tstage=LEVELID_CAVERNS;
        other.actiontype=ACT_STAND;other.prop=&g_Props[6];
        check(portCav15Sees(&other,bp,0)==0&&portCav15Sees(&other,bp,1)==1&&!portCav15Tint(&other)&&portCav15FireLine(&other,&gun,1)==1,"another chr: stock");
        {coord3d e={0};StandTile *es=NULL;check(!portCav15ShotEnd(&other,&gun,&dir,&e,&es,S.weapon)&&e.x==0,"another chr: stock shot");}
        soldier.actiontype=ACT_DEAD;check(!portCav15Tint(&soldier)&&portCav15Sees(&soldier,bp,0)==0,"dead soldier: stock");soldier.actiontype=ACT_STAND;
        puts("EXPECTED-ERRORS-END");
        check(portCav15Tint(&soldier)&&sees()==1,"007 soldier: tint + 3D");
        /* ---- v17: the same rules for every chr (007, solo), + forward field of view while unalerted ---- */
        {
            ChrRecord *g=&tslots[1]; s32 st[8],i,wall=-1; coord3d keepPos=bp->pos; StandTile *keepStan=bp->stan; f32 face;
            s32 r1,r2;
            g_ChrSlots=tslots;g_NumChrSlots=3;
            *g=soldier;g->chrnum=7;sp->chr=g;g->lastseetarget60=1;{static Model tm;g->model=&tm;}g->weapons_held[0]=&g_Props[9];g->bodynum=BODY_Jungle_Commando;
            portSight17Force(1);c17Setup();check(V.armed,"v17 armed (forced for the harness)");
            g_GlobalTimer+=10;r1=portCav15Sees(g,bp,0);g_GlobalTimer+=10;r2=portCav15Sees(g,bp,1);
            check(r1==1&&r2==1,"v17: any guard sees Bond along the soldier's 3D line (stock floor answer ignored)");
            check(!portCav15Tint(g),"v17: no tint on other guards");
            for(i=0;i<npads&&wall<0;i++){if(!pads[i].stan||i==kC15Place.pad)continue;bondAt(i,150.0f);
                {coord3d d={.x=bp->pos.x-sp->pos.x,.y=0,.z=bp->pos.z-sp->pos.z};f32 L=c15Len(&d);if(L<300||L>3000)continue;}
                sp->chr=&soldier;if(sees()!=0){sp->chr=g;continue;}sp->chr=g;
                g_GlobalTimer+=10;if(portCav15Sees(g,bp,1)==0)wall=i;}
            check(wall>=0,"v17: a guard does not see Bond behind level geometry (stock floor line said yes)");
            if(wall>=0)printf("  v17: Bond on pad %d (room %d) hidden by level geometry\n",wall,pads[wall].stan->room);
            bp->pos=keepPos;bp->stan=keepStan;
            face=atan2f(bp->pos.x-sp->pos.x,bp->pos.z-sp->pos.z);
            g->lastseetarget60=0;g->lastheartarget60=0;g->actiontype=ACT_STAND;
            tyaw=face;g_GlobalTimer+=10;check(portCav15Sees(g,bp,0)==1,"v17 stealth: unalerted guard facing Bond sees him");
            tyaw=face+3.14159265f;g_GlobalTimer+=10;check(portCav15Sees(g,bp,1)==0,"v17 stealth: unalerted guard with his back to Bond does not see him (stock would)");
            tyaw=face+1.2f;g_GlobalTimer+=10;check(portCav15Sees(g,bp,1)==0,"v17 stealth: 69 deg to the side: outside the 120 deg cone");
            tyaw=face-0.9f;g_GlobalTimer+=10;check(portCav15Sees(g,bp,0)==1,"v17 stealth: 52 deg to the side: inside the cone");
            tyaw=face+3.14159265f;g->lastheartarget60=g_GlobalTimer;g_GlobalTimer+=10;check(portCav15Sees(g,bp,0)==1,"v17: heard Bond (stock hearing): no cone, he turns as in stock");
            g->lastheartarget60=0;g->actiontype=ACT_ATTACK;g_GlobalTimer+=10;check(portCav15Sees(g,bp,0)==1,"v17: attacking: no cone");
            g->actiontype=ACT_STAND;g->lastseetarget60=5;g_GlobalTimer+=10;check(portCav15Sees(g,bp,0)==1,"v17: noticed Bond before (in this life): no cone");
            portSight17Stats(st,st+1,st+2,st+3,st+4,st+5,st+6,st+7);check(st[4]==2,"v17: field-of-view refusals counted");
            {coord3d gun=sp->pos,dir,e;StandTile *es=NULL;f32 L;gun.y=g->ground+110.0f;
             g->actiontype=ACT_ATTACK;g->act_attack.attack_item=S.weapon;{s32 a=portCav15FireLine(&soldier,&gun,7),b=portCav15FireLine(g,&gun,7);check(b!=7&&a==b,"v17: firing line = the soldier's player-rules bullet (same answer, same weapon)");}
             dir.x=bp->pos.x-gun.x;dir.y=bp->pos.y-20.0f-gun.y;dir.z=bp->pos.z-gun.z;L=c15Len(&dir);dir.x/=L;dir.y/=L;dir.z/=L;e=gun;
             check(portCav15ShotEnd(g,&gun,&dir,&e,&es,ITEM_AK47)==1,"v17: shot traced with the player's rules");
             {coord3d mz=gun;mz.x+=dir.x*40.0f;mz.z+=dir.z*40.0f;check(portCav15GunLine(g,&mz,7)==portCav15GunLine(&soldier,&mz,7)&&portCav15GunLine(g,&mz,7)!=7,"v17: gun-hand line (v15.1) for every guard");}g->actiontype=ACT_STAND;}
            /* only hostile guards: allies / civilians / story characters keep the stock sight (no cone, no 3D) */
            c_item_entries[BODY_Natalya_Skirt].hasHead=1;c_item_entries[BODY_Boris].hasHead=1;c_item_entries[BODY_Siberian_Special_Forces].hasHead=1;
            memset(V.bodyCount,0,sizeof V.bodyCount);V.bodyCount[BODY_Natalya_Skirt]=1;V.bodyCount[BODY_Boris]=1;V.bodyCount[BODY_Siberian_Special_Forces]=6;
            tyaw=face+3.14159265f;g->lastseetarget60=0;g->lastheartarget60=0;g->actiontype=ACT_STAND;
            #define T17(setup,undo,why,msg) do{setup;g_GlobalTimer+=10;check(portSight17NotHostile(g)==(why)&&portCav15Sees(g,bp,1)==1&&portCav15Sees(g,bp,0)==0&&portCav15FireLine(g,&gun,7)==7&&portCav15GunLine(g,&gun,7)==7,msg);undo;}while(0)
            {coord3d gun=sp->pos;gun.y=g->ground+110.0f;
            T17(g->chrflags|=CHRFLAG_COUNT_DEATH_AS_CIVILIAN,g->chrflags&=~CHRFLAG_COUNT_DEATH_AS_CIVILIAN,C17N_CIVILIAN,"v17: civilian / scientist (counts as civilian): stock sight, no cone, stock aim");
            T17(g->chrflags|=CHRFLAG_INVINCIBLE,g->chrflags&=~CHRFLAG_INVINCIBLE,C17N_INVINCIBLE,"v17: invincible (scripted) chr: stock");
            T17(g->bodynum=BODY_Natalya_Skirt,g->bodynum=BODY_Jungle_Commando,C17N_STORYBODY,"v17: Natalya (unique body with its own head): stock");
            T17(g->bodynum=BODY_Boris,g->bodynum=BODY_Jungle_Commando,C17N_STORYBODY,"v17: Boris (unique body with its own head): stock");
            T17(g->bodynum=-1,g->bodynum=BODY_Jungle_Commando,C17N_BODYRANGE,"v17: body id outside the body table (e.g. Natalya's jungle fatigues): stock");
            T17(g->weapons_held[0]=NULL,g->weapons_held[0]=&g_Props[9],C17N_UNARMED,"v17: unarmed chr: stock");
            T17((g->bodynum=BODY_Siberian_Special_Forces,V.bodyCount[BODY_Siberian_Special_Forces]=1),(g->bodynum=BODY_Jungle_Commando,V.bodyCount[BODY_Siberian_Special_Forces]=6),C17N_STORYBODY,"v17: a built-in-head body placed only once: unsure -> stock");}
            g->bodynum=BODY_Siberian_Special_Forces;g_GlobalTimer+=10;check(portSight17NotHostile(g)==0&&portCav15Sees(g,bp,1)==0,"v17: masked guard body (built-in head, placed 6 times): hostile, cone applies");
            g->bodynum=BODY_Jungle_Commando;g_GlobalTimer+=10;check(portSight17NotHostile(g)==0&&portCav15Sees(g,bp,1)==0,"v17: armed generic guard: hostile, cone applies");
            puts("PASS v17: only hostile guards; civilians, invincible, unique story bodies (Natalya, Boris), unknown body, unarmed -> stock");
            puts("EXPECTED-ERRORS-BEGIN");
            g->actiontype=ACT_DEAD;check(portCav15Sees(g,bp,1)==1&&portCav15Sees(g,bp,0)==0,"v17: dead: stock");g->actiontype=ACT_STAND;
            tdiff=DIFFICULTY_AGENT;portSight17Force(0);c17Setup();check(!V.armed&&portCav15Sees(g,bp,1)==1&&portCav15Sees(g,bp,0)==0,"v17: Agent: stock");
            tdiff=DIFFICULTY_00;c17Setup();check(!V.armed,"v17: 00 Agent: stock");
            tdiff=DIFFICULTY_007;tplayers=2;c17Setup();check(!V.armed,"v17: multiplayer: stock");tplayers=1;
            c17Setup();check(V.armed,"v17: 007 solo: armed by setup");
            g->lastseetarget60=5;tstage=LEVELID_CONTROL;check(portCav15Sees(g,bp,0)==1,"v17: other level: active too");tstage=LEVELID_CAVERNS;
            {ChrRecord loose=*g;sp->chr=&loose;g_GlobalTimer+=10;check(portCav15Sees(&loose,bp,1)==1&&portCav15Sees(&loose,bp,0)==0,"v17: chr outside the slot array: stock (fail closed)");sp->chr=g;}
            puts("EXPECTED-ERRORS-END");
            portSight17Force(-1);c17Setup();sp->chr=&soldier;g_ChrSlots=NULL;g_NumChrSlots=0;
            puts("PASS v17: every guard (007 solo, any level): 3D sight, player-rules aim/gun/shot, 120 deg cone until he noticed Bond; Agent/00/multiplayer/dead/unknown slot -> stock");
        }
        puts("PASS fail closed / inert: unloaded room, no portals, Agent, other level, other chr, dead -> stock; tint only on the soldier");
    }
    /* ---- the shared rule = the player's original expression ---- */
    {
        s32 t,f,nd,bad=0,cnt=0; ModelFileHeader mh; Model m; ModelNode nodes[2]; ModelNode *sw[8]={0};
        memset(&mh,0,sizeof mh);memset(&m,0,sizeof m);
        for(t=0;t<3;t++)for(f=0;f<2;f++)for(nd=0;nd<3;nd++){
            ObjectRecord o;ModelNode *hn=nd==2?NULL:&nodes[nd];bool ref;
            memset(&o,0,sizeof o);o.type=t==0?PROPDEF_GLASS:t==1?PROPDEF_TINTED_GLASS:PROPDEF_DOOR;o.flags=f?PROPFLAG2_00020000:0;
            m.obj=&mh;mh.Skeleton=t==2?(void *)&skeleton_door:NULL;mh.Switches=(void *)sw;sw[3]=&nodes[0];o.model=&m;
            ref=TRUE;if((o.flags&PROPFLAG2_00020000)==FALSE){if(o.type==PROPDEF_GLASS||o.type==PROPDEF_TINTED_GLASS)ref=FALSE;else if((o.model->obj->Skeleton==(void *)&skeleton_door)&&(hn==o.model->obj->Switches[3]))ref=FALSE;}
            if(propobjBulletCountsAsPenetration(&o,hn,TRUE)!=ref)bad++;cnt++;
        }
        check(bad==0,"shared penetration rule == the player's original expression");
        printf("PASS shared bullet rule == Bond's original expression (%d cases)\n",cnt);
    }
    puts("ALL caverns_v15 tests PASS");
    return 0;
}

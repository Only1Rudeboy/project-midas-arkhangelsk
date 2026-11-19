/* control_v7 offline real-ROM regression. NOT the game; no SDL or startup.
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
_Static_assert(sizeof(kCp93Dl)<=1024*8,"room 93 DL fits bg.c controlScratch");
_Static_assert(sizeof(kCp85Dl)<=1024*8,"room 85 DL fits bg.c controlScratch");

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
int main(int argc,char **argv) {
    u32 size,bgsize;
    check(argc==4,"stan, BG and setup inputs required");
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
        for(s32 i=231;i<235;i++) {
            PadRecord *p=&g_CurrentSetup.pads[i];
            check(p->stan && p->stan->room==93,"new pad on a room 93 floor");
            printf("PASS pad %d room %d pos (%.1f %.1f %.1f) look (%.3f %.3f %.3f)\n",i,p->stan->room,
                   p->pos.x/padScale,p->pos.y/padScale,p->pos.z/padScale,p->look.x,p->look.y,p->look.z);
        }
        check(!g_CurrentSetup.pads[235].plink && !g_CurrentSetup.boundpads[198].plink,"pad/boundpad terminators");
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
        s32 count=0,doors=0,guns=0,guards=0;
        for(PropDefHeaderRecord *h=g_CurrentSetup.propDefs;h->type!=PROPDEF_END;h=(void *)((u32 *)h+sizepropdef(h))) {
            if(count>=293) {
                if(h->type==PROPDEF_DOOR){DoorRecord *d=(void *)h;check(d->obj==176 && d->pad==197 && !d->keyflags && d->doorType==4 && !d->linkedDoorOffset,"new blast door record");doors++;}
                if(h->type==PROPDEF_AUTOGUN){AutogunRecord *a=(void *)h;check(a->obj==98 && a->pad==233 && a->padID==234 && !(a->flags2&0x10) && a->flags==4,"new roof gun record");guns++;}
                if(h->type==PROPDEF_GUARD){GuardRecord *g=(void *)h;check(g->chrnum==34+guards && g->PadID==231+guards && g->AIListID==2 && g->health==10 && g->BodyID==0,"new guard record");guards++;}
                if(h->type==PROPDEF_DOOR) check(((DoorRecord *)h)->obj!=144,"no model 144 doors added");
            } else if(h->type==PROPDEF_GUARD) check(((GuardRecord *)h)->chrnum!=34 && ((GuardRecord *)h)->chrnum!=35,"stock has no chr 34/35");
            count++;
        }
        check(count==299 && doors==1 && guns==1 && guards==2,"299 setup records: +door +roof gun +2 guards +2 MP5K");
        printf("PASS ROM stan + real finder + Control scale; %d portals%s; setup completed (299 records)\n",n,pass==1?" real BG + real setup":" fixture BG + compiled setup");
        if(pass==1 && getenv("CP7_DUMP")) {   /* audit: live stan polygons for the overview */
            FILE *f=fopen(getenv("CP7_DUMP"),"w");check(f!=NULL,"dump file");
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
        }
    }
    /* Non-Control level: hooks are inert */
    portControlLevelBegin(LEVELID_TRAIN,fixture);
    check(!s_cpLevel && !s_cpPrepared && !s_cpLive,"Train: Control patch inert");
    g_MaxNumRooms=92;portControlBgReady();check(g_MaxNumRooms==92,"Train BG untouched");
    {u8 buf[16];s32 sz;check(portControlRoomData(85,0,buf,16,&sz)==0,"Train: no room stream override");}
    puts("PASS Train/other levels: Control patch inert");
    puts("ALL control_v7 runtime tests PASS");
    return 0;
}

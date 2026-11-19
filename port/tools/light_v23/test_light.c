/* light_v23 offline harness: the room 93 ceiling lamp (control_v23). NOT the game.
 * The real port_controlpatch.c (included), the real stock lightfixture.c
 * (fixture table, lightFixtureBreak, redarken after reload) and the real
 * glass2.c (bullet-spark slots, bullet_sparks_update), on room 93 as
 * portControlRoomData serves it, at Control's real scale.
 * Usage: test_light ORIGIN_X ORIGIN_Y ORIGIN_Z   (room 85/93 origin, generate.py) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../src/port_controlpatch.c"
#include "game/glass.h"
extern double sqrt(double);

extern s_lightfixture light_fixture_table[];
extern struct s_darkened_light darkened_light_table[];
void lightFixtureInitTables(void);
void clear_light_fixturetable_in_room(s32 room_index);
void lightFixtureBreak(Gfx *hit_gfx,u32 tri_type,s32 room_index);
void redarken_lights_in_room(s32 room_index);
void extract_vertex_indices_from_triangle(Gfx *gfx,u32 tri_type,s32 *a,s32 *b,s32 *c);
extern s_bullet_spark g_BulletSparkArray[];
void bullet_sparks_update(void);

/* ---- game stand-ins (same contracts as the game's functions) */
s_room_info g_BgRoomInfo[400];
bg_room_data *ptr_bgdata_room_fileposition_list;
bg_portal_data_entry *g_BgPortals;
s32 g_MaxNumRooms=94;
static bg_room_data trooms[96];
static const f32 controlScale=0.49886572f;
f32 get_room_data_float2(void){return 1.0f/controlScale;}
f32 get_room_data_float1(void){return controlScale;}
struct coord3d *getRoomPositionByIndex(s32 room){return &ptr_bgdata_room_fileposition_list[room].pos;}
void getRoomPositionScaledByIndex(s32 room,struct coord3d *o){struct coord3d *p=getRoomPositionByIndex(room);f32 s=get_room_data_float2();o->x=p->x*s;o->y=p->y*s;o->z=p->z*s;}
void *portAllocHigh(u32 n){return calloc(1,n);}
s32 alarm_timer; s32 g_ClockTimer=1; f32 g_GlobalTimerDelta=1;
void alarmActivate(void){if(alarm_timer<1)alarm_timer=1;}
bool alarmIsActive(void){return alarm_timer>0;}
void alarmDeactivate(void){alarm_timer=0;}
static DIFFICULTY tdiff=DIFFICULTY_007; static s32 tplayers=1;
DIFFICULTY lvlGetSelectedDifficulty(void){return tdiff;}
s32 getPlayerCount(void){return tplayers;}
s32 lvlGetCurrentStageToLoad(void){return LEVELID_CONTROL;}
static u32 trng=12345,trngCalls;
u32 randomGetNext(void){trngCalls++;trng=trng*1103515245u+12345u;return trng;}
static s32 tshards;
void glassCreateShard(coord3d *pos,f32 a,f32 b){(void)pos;(void)a;(void)b;tshards++;}
static s32 tcacheFreed;
void portRoomCacheRoomFreed(s32 room){if(room==93)tcacheFreed++;}
void portGen19RoomEdited(s32 room){(void)room;}
struct player *g_CurrentPlayer;
static struct player tplayer; static PropRecord tbond; static StandTile *ttile;
struct sImageTableEntry *flareimage2; static struct sImageTableEntry tflare[4];
struct sImageTableEntry *explosion_smokeimages,*scattered_explosions;

static void check(s32 ok,const char *why){if(!ok){printf("FAIL: %s\n",why);fflush(stdout);exit(1);}}
#define CHECK(c,...) do{ if(!(c)){ printf("FAIL: " __VA_ARGS__); printf("\n"); fflush(stdout); exit(1);} }while(0)

/* ---- room 93 as the BG loader leaves it */
static u8 *tvb,*tref; static Gfx *tgdl; static RoomVtxBatchBounds *tbounds;
static s32 tbuildBounds(RoomVtxBatchBounds *out){   /* bg.c bgBuildRoomVtxBounds, as control_v14 */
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
static s32 tnfix,tlampFix,tlampTris; static Gfx *tlampHit; static u32 tlampType;
/* tex.c: a light texture (G_NOOP texnum) opens a fixture entry up to the next texture / the list end */
static void tregisterFixtures(void){
    s32 c,open=0; tnfix=0;
    clear_light_fixturetable_in_room(93);
    for(c=0;;c++){
        u32 op=tgdl[c].words.w0>>24;
        if(op==0xc0 || op==0xb8){ if(open){lightFixtureEntryEnd(&tgdl[c]);open=0;}
            if(op==0xb8)break;
            if(check_if_imageID_is_light(tgdl[c].words.w1&0xfff)){lightFixtureEntryBegin(&tgdl[c+1]);open=1;tnfix++;} }
    }
}
static void tloadRoom93(s32 sameBuffer){   /* a room (re)load through the real hook, then bg.c's redarken */
    s32 sz=0;
    if(!sameBuffer){u8 *n=malloc(sizeof kCp93Vtx);if(tvb)free(tvb);tvb=n;}
    check(portControlRoomData(93,0,tvb,sizeof kCp93Vtx,&sz)==1 && sz==(s32)sizeof kCp93Vtx,"room 93 vertex stream");
    if(!tref){tref=malloc(sz);memcpy(tref,tvb,sz);}
    if(!tgdl){tgdl=malloc(sizeof kCp93Dl);for(u32 i=0;i<sizeof kCp93Dl/8;i++){const u8 *d=kCp93Dl+i*8;
        tgdl[i].words.w0=(d[0]<<24)|(d[1]<<16)|(d[2]<<8)|d[3];tgdl[i].words.w1=(d[4]<<24)|(d[5]<<16)|(d[6]<<8)|d[7];}}
    g_BgRoomInfo[93].vertices=(Vtx *)tvb;g_BgRoomInfo[93].model_bin_loaded=1;g_BgRoomInfo[93].ptr_expanded_mapping_info=tgdl;
    g_BgRoomInfo[93].usize_point_index_binary=sizeof kCp93Vtx;g_BgRoomInfo[93].usize_primary_DL_binary=sizeof kCp93Dl;g_BgRoomInfo[93].room_rendered=1;
    if(!tbounds)tbounds=malloc(4096*sizeof *tbounds);
    g_BgRoomInfo[93].vtx_batch_bounds=tbounds;g_BgRoomInfo[93].num_vtx_batch_bounds=tbuildBounds(tbounds);
    redarken_lights_in_room(93);
}
static void tbondRoom(s32 room){ttile->room=room;}
/* the v23 part of cpRuntimeTick, in its order (test.sh checks the order there), then the game's spark update */
static void tstep(s32 n){
    for(s32 i=0;i<n;i++){
        cpLightTick();cpLampTick();cpAnimApply();cpLightApply();cpGlowTick();
        bullet_sparks_update();
        if(alarm_timer>0)alarm_timer+=g_ClockTimer;
    }
}
static s32 tfree(void){return portBulletSparkFree();}
static s32 tglowSlots(void){s32 n=0;for(s32 i=0;i<20;i++){s_bullet_spark *s=&g_BulletSparkArray[i];if(s->lifetime>0&&s->unk08==0.0f&&s->unk0C==(void *)flareimage2&&s->unk28==255&&s->unk29==246)n++;}return n;}
/* authored absolute position of static vertex i */
static void tpos(s32 i,f32 *p){const u8 *v=kCp93Vtx+i*16;struct coord3d *o=getRoomPositionByIndex(93);
    p[0]=(s16)((v[0]<<8)|v[1])+o->x;p[1]=(s16)((v[2]<<8)|v[3])+o->y;p[2]=(s16)((v[4]<<8)|v[5])+o->z;}
static s32 tinBox(const f32 *p){f32 dx=p[0]-kCpLight[0],dy=p[1]-kCpLight[1],dz=p[2]-kCpLight[2];
    return dx>=-22&&dx<=22&&dz>=-8&&dz<=8&&dy>=-2&&dy<=12;}
static s32 tisPanel(s32 i){for(s32 k=0;k<CP_NPANELVTX;k++)if(kCpPanelVtx[k].idx==i)return 1;return 0;}
/* independent reference of the lamp-off model (double precision) */
static double refOff(const f32 *p){
    double dx=kCpLight[0]-p[0],dy=kCpLight[1]-p[1],dz=kCpLight[2]-p[2],d=sqrt(dx*dx+dy*dy+dz*dz),fall,em,ex,ez,amb,f;
    if(d<1)d=1; fall=1-d/650.0; if(fall<0)fall=0; fall*=fall;
    em=dy/d*2+0.15; if(em<0)em=0; if(em>1)em=1;
    ex=p[0]-kCpDoorPos[0]; ez=p[2]-kCpDoorPos[2]; amb=1-sqrt(ex*ex+ez*ez)/260.0; if(amb<0)amb=0;
    amb=0.52+0.20*amb; f=amb*0.94/(0.94+0.45*fall*em);
    return f<0.30?0.30:(f>1?1:f);
}
static s32 refMul(s32 c,double off,s32 dim){double v=c*(1.0-(1.0-off)*dim/256.0);return (s32)(v+0.5);}
static s32 tdark[CP_ANIM_V0];
static void tmarkDark(void){static u8 m[CP_ANIM_V0];portLightDarkenedInRoom(93,m,CP_ANIM_V0);for(s32 i=0;i<CP_ANIM_V0;i++)tdark[i]=m[i];}
/* every static vertex colour = the reference (panel state p, alarm L, lamp dim), +-tol */
static s32 tcompare(s32 L,s32 dim,s32 tol,s32 panel,s32 *worst){
    s32 bad=0,w=0; tmarkDark();
    for(s32 i=0;i<CP_ANIM_V0;i++){
        const u8 *o=kCp93Vtx+i*16; u8 want[3]; f32 p[3]; tpos(i,p);
        memcpy(want,o+12,3);
        if(panel && tisPanel(i) && o[12]>40)for(s32 k=0;k<3;k++)want[k]=(u8)(o[12+k]*2/5);
        if(tdark[i])for(s32 k=0;k<3;k++)want[k]>>=2;
        if(L)cpTintRGB(want,want,L);
        for(s32 k=0;k<3;k++){s32 e=dim&&!tisPanel(i)?refMul(want[k],refOff(p),dim):want[k],d=abs(e-(s32)tvb[i*16+12+k]);if(d>w)w=d;if(d>tol)bad++;}
    }
    if(worst)*worst=w; return bad;
}
static void tsetSpark(s32 i,s32 life){s_bullet_spark *s=&g_BulletSparkArray[i];memset(s,0,sizeof *s);s->lifetime=life;s->unk08=0.5f;s->unk0C=explosion_smokeimages;s->unk06=85;}
static void tclearSparks(void){memset(g_BulletSparkArray,0,20*sizeof(s_bullet_spark));}
/* level (re)start: lv.c resets the runtime, bg.c clears the light tables at room load, sparks reset */
static void tlevelStart(DIFFICULTY d,s32 players){
    tdiff=d;tplayers=players;alarm_timer=0;
    cpRuntimeReset();
    lightFixtureInitTables();tclearSparks();
    tloadRoom93(0);tregisterFixtures();
    tbondRoom(93);
}
/* the bullet on the tube: chrprop.c order: lightFixtureBreak, then portControlBgHit */
static coord3d tlampWorld;
static void tshootLamp(void){lightFixtureBreak(tlampHit,tlampType,93);portControlBgHit(&tlampWorld,0x567,93);}

int main(int argc,char **argv){
    s32 i,k,worst,bad;
    check(argc==4,"usage: test_light ORIGIN_X ORIGIN_Y ORIGIN_Z");
    flareimage2=tflare;explosion_smokeimages=tflare+1;scattered_explosions=tflare+2;
    ptr_bgdata_room_fileposition_list=trooms;
    for(i=0;i<3;i++){trooms[85].pos.f[i]=trooms[93].pos.f[i]=(f32)atof(argv[1+i]);}
    ttile=calloc(1,sizeof(StandTile)+64);tbond.stan=ttile;tplayer.prop=&tbond;g_CurrentPlayer=&tplayer;
    s_cpLive=1;s_cpLevel=1;
    tlevelStart(DIFFICULTY_007,1);
    /* ---- 1: the lamp in the room data: fixture entries as tex.c makes them, the tube face in the lamp box */
    {
        s32 vbase=0,faceV=0,beacon=0;
        for(k=0;k<100;k++)if(light_fixture_table[k].room_index==93){
            Gfx *g;
            for(g=light_fixture_table[k].ptr_start_pertinent_DL;g<light_fixture_table[k].ptr_end_pertinent_DL;g++){
                u32 op=g->words.w0>>24;
                if(op==0x04){vbase=(g->words.w1&0xffffff)/16;continue;}
                if(op!=0xb1 && op!=0xbf)continue;
                for(s32 t=op==0xbf?0:1;t<=(op==0xbf?0:4);t++){
                    s32 a,b,c,in=0;f32 p[3];
                    extract_vertex_indices_from_triangle(g,t,&a,&b,&c);
                    if(op==0xb1 && !(a|b|c))continue;
                    s32 ix[3]={vbase+a,vbase+b,vbase+c};
                    for(s32 j=0;j<3;j++){if(ix[j]>=CP_ANIM_V0){in=-9;break;}tpos(ix[j],p);in+=tinBox(p);}
                    if(in<0){beacon++;continue;}
                    if(in==3){tlampTris++;faceV+=3;if(!tlampHit){tlampHit=g;tlampType=t;tlampFix=k;
                        f32 q[3]={0,0,0};for(s32 j=0;j<3;j++){tpos(ix[j],p);for(s32 m=0;m<3;m++)q[m]+=p[m]/3;}
                        tlampWorld.x=q[0]/controlScale;tlampWorld.y=q[1]/controlScale;tlampWorld.z=q[2]/controlScale;}}
                }
            }
        }
        CHECK(tnfix>=1 && tlampHit,"no lamp triangle in a light fixture entry of room 93 (fixtures %d)",tnfix);
        printf("PASS lamp in the room data: %d light fixture entries in room 93, %d tube triangles inside the lamp box, %d beacon (moving tail) light triangles\n",tnfix,tlampTris,beacon);
    }
    /* ---- 2: lamp lit, 007 solo, Bond in 93: room exactly as served, one steady glow slot, no RNG use */
    {
        u32 rng0=trngCalls; s_bullet_spark *g0; s32 lw0;
        tstep(1); g0=s_cpRt.glow;
        CHECK(g0 && tglowSlots()==1 && tfree()==19,"glow taken (slots %d free %d)",tglowSlots(),tfree());
        f32 s=get_room_data_float2();
        #define TNEAR(a,b) (((double)(a)-(double)(b))<1e-3 && ((double)(b)-(double)(a))<1e-3)
        CHECK(g0->unk06==93 && TNEAR(g0->unk1c,20.0*s) && g0->unk20==g0->unk1c && TNEAR(g0->unk10,kCpLight[0]*s) && TNEAR(g0->unk14,(kCpLight[1]-12.0)*s) && TNEAR(g0->unk18,kCpLight[2]*s) &&
              g0->unk2B==140 && g0->unk08==0.0f && g0->lifetime==120,"glow slot contents: room %d half %g/%g pos %g %g %g a %d life %d",g0->unk06,g0->unk1c,g0->unk20,g0->unk10,g0->unk14,g0->unk18,g0->unk2B,g0->lifetime);
        lw0=s_cpRt.lightWrites;
        for(i=0;i<600;i++){tstep(1);CHECK(s_cpRt.glow==g0 && g0->lifetime>0 && g0->age<=1,"glow steady (tick %d)",i);}
        CHECK(trngCalls==rng0,"glow uses no randomGetNext (%u calls)",trngCalls-rng0);
        CHECK(memcmp(tvb,tref,CP_ANIM_V0*16)==0,"lamp lit: static vertices exactly as served");
        CHECK(s_cpRt.lightWrites==lw0 && s_cpRt.glowSpawns==1,"lamp lit: no colour writes, one glow spawn");
        CHECK(portControlLampFactor(kCpLight[0],kCpLight[1]-100,kCpLight[2])==1.0f,"lamp factor 1 while lit");
        printf("PASS lamp lit (007 solo): room 93 exactly as served, glow = 1 spark slot (40x40 authored, alpha 140, room 93), steady for 600 ticks, 0 RNG calls\n");
    }
    /* ---- 3: glow only where Bond can see it */
    {
        tbondRoom(80);tstep(1);CHECK(!s_cpRt.glow && tfree()==20,"Bond in room 80: glow given back");
        tstep(100);CHECK(tglowSlots()==0,"Bond away: no glow");
        tbondRoom(85);tstep(1);CHECK(s_cpRt.glow && tglowSlots()==1,"Bond in room 85 (door): glow on");
        tbondRoom(93);tstep(10);CHECK(s_cpRt.glow && tglowSlots()==1,"back in 93: one glow");
        printf("PASS glow follows Bond: off in room 80 (slot freed at once), on in 85 and 93, never two\n");
    }
    /* ---- 4: spark slots: gunfire first */
    {
        s32 y0=s_cpRt.glowYields;
        tbondRoom(80);tstep(1);
        for(i=0;i<15;i++)tsetSpark(i,100000);
        tbondRoom(93);tstep(50);CHECK(!s_cpRt.glow && s_cpRt.glowSkips>0 && tfree()==5,"5 free: glow not taken");
        g_BulletSparkArray[14].lifetime=0;tstep(1);CHECK(s_cpRt.glow && tfree()==5,"6 free: glow taken");
        for(i=15;i<20;i++)if(g_BulletSparkArray[i].lifetime==0)tsetSpark(i,100000);
        CHECK(tfree()==0,"all slots busy");
        g_BulletSparkArray[0].lifetime=0;   /* a spark ends; then gunfire takes the last slot */
        tsetSpark(0,100000);tstep(1);CHECK(!s_cpRt.glow && s_cpRt.glowYields==y0+1 && tfree()==1,"no free slot: glow given back");
        for(i=0;i<10;i++)g_BulletSparkArray[i].lifetime=0;
        tstep(CP_GLOW_COOL-2);CHECK(!s_cpRt.glow,"cool-down: not retaken at once");
        tstep(3);CHECK(s_cpRt.glow,"after the cool-down: glow back");
        tclearSparks();tstep(1);CHECK(s_cpRt.glow && s_cpRt.glowLost>=1,"slots reset by the game: glow lost, taken anew");
        printf("PASS spark slots: glow needs >= %d free, gives its slot back when none is left (cool-down %d ticks), survives a spark reset\n",CP_GLOW_MIN_FREE,CP_GLOW_COOL);
        tclearSparks();tstep(1);
    }
    /* ---- 5: not 007 solo: stock shatter only; the alarm no longer relights the dead tube */
    {
        DIFFICULTY ds[4]={DIFFICULTY_AGENT,DIFFICULTY_SECRET,DIFFICULTY_00,DIFFICULTY_007}; s32 ps[4]={1,1,1,2};
        for(s32 c=0;c<4;c++){
            s32 nd,nd2=0,maxL=0; u8 dark[CP_ANIM_V0*16];
            tlevelStart(ds[c],ps[c]);tstep(5);
            CHECK(tglowSlots()==0,"no glow when not 007 solo (case %d)",c);
            tshards=0;tshootLamp();
            CHECK(!s_cpRt.lampOff && s_cpRt.lampHits==1 && tshards>0,"case %d: stock shatter, no v23 darkening (lampOff %d shards %d)",c,s_cpRt.lampOff,tshards);
            tmarkDark();nd=0;for(i=0;i<CP_ANIM_V0;i++)if(tdark[i]){f32 p[3];tpos(i,p);nd++;if(tinBox(p))nd2++;
                for(k=12;k<16;k++)CHECK(tvb[i*16+k]==(tref[i*16+k]>>2),"stock >>2 on vertex %d",i);}
            CHECK(nd>0 && nd2==nd,"case %d: %d dark vertices, %d in the lamp box",c,nd,nd2);
            tstep(200);CHECK(tglowSlots()==0,"no glow");
            memcpy(dark,tvb,CP_ANIM_V0*16);
            alarmActivate();
            for(i=0;i<300;i++){tstep(1);if(s_cpRt.tintL>maxL)maxL=s_cpRt.tintL;
                bad=tcompare(s_cpRt.tintL,0,0,0,&worst);CHECK(bad==0,"case %d alarm tick %d: %d bytes off (worst %d) - dead tube relit?",c,i,bad,worst);}
            CHECK(maxL>0,"alarm light ran");
            for(i=0;i<CP_ANIM_V0;i++)if(tdark[i]){u8 lit[3];cpTintRGB(kCp93Vtx+i*16+12,lit,s_cpRt.tintL);   /* v12 bug: the alarm wrote this */
                CHECK(2*(tvb[i*16+12]+tvb[i*16+13]+tvb[i*16+14])<lit[0]+lit[1]+lit[2],"alarm: tube vertex %d stays dark (%d %d %d vs relit %d %d %d)",i,tvb[i*16+12],tvb[i*16+13],tvb[i*16+14],lit[0],lit[1],lit[2]);}
            alarm_timer=0;tstep(200);
            CHECK(s_cpRt.tintL==0 && memcmp(tvb,dark,CP_ANIM_V0*16)==0,"case %d: after the alarm the room is as the stock shatter left it",c);
        }
        printf("PASS not 007 solo (Agent, Secret Agent, 00 Agent, 007 with 2 players): stock shatter only (tube >>2, glass), no glow; red alarm light keeps the shot tube dark, room exact after the alarm\n");
    }
    /* ---- 6: 007 solo: shot out -> flicker, fade, the room at the lamp-off level; the glow goes */
    static u8 tsteady[CP_ANIM_V0*16];
    {
        static s32 want[41]={200,200,200,200,60,60,60,60,230,230,230,230,150,150,150,150};
        s32 sp0,seen=0,cf0,lw0; u32 nd;
        tlevelStart(DIFFICULTY_007,1);tstep(5);CHECK(s_cpRt.glow,"glow on before the shot");
        sp0=tfree();tshootLamp();
        CHECK(s_cpRt.lampOff==1 && s_cpRt.lampDim==200,"007 solo: lamp off");
        CHECK(tfree()<sp0,"sparks at the tube");
        for(i=16;i<41;i++)want[i]=i>=40?256:150+((256-150)*(i-16))/(40-16);
        for(i=1;i<=45;i++){
            tstep(1);
            CHECK(s_cpRt.lampDim==want[i>40?40:i],"dim level tick %d: %d (want %d)",i,s_cpRt.lampDim,want[i>40?40:i]);
            if(s_cpRt.glow){seen++;CHECK(s_cpRt.glow->unk2B==(u8)((140*(256-s_cpRt.lampDim))/256),"glow alpha follows the tube");}
            bad=tcompare(0,s_cpRt.lampDim,2,0,&worst);CHECK(bad==0,"tick %d: %d colour bytes off the reference (worst %d)",i,bad,worst);
        }
        CHECK(!s_cpRt.glow && tglowSlots()==0 && seen>0,"glow gone once the tube is dead");
        bad=tcompare(0,256,2,0,&worst);CHECK(bad==0,"lamp out: %d bytes off (worst %d)",bad,worst);
        /* falloff, door, emitters */
        {
            double nr=0,fr=0,dr=0,br=0; s32 nn=0,fn=0,dn=0,bn=0; f32 p[3];
            tmarkDark();
            for(i=0;i<CP_ANIM_V0;i++){
                const u8 *o=kCp93Vtx+i*16; s32 sum=o[12]+o[13]+o[14]; double r,d,ed;
                if(tisPanel(i)){CHECK(!memcmp(tvb+i*16+12,o+12,3),"panel lamp vertex %d keeps its colour",i);continue;}
                if(tdark[i]||sum<30)continue;
                r=(double)(tvb[i*16+12]+tvb[i*16+13]+tvb[i*16+14])/sum;
                CHECK(r<=1.0+1e-9 && r>=0.30-0.02,"vertex %d ratio %.3f in [0.30,1]",i,r);
                tpos(i,p);d=sqrt((p[0]-kCpLight[0])*(p[0]-kCpLight[0])+(p[1]-kCpLight[1])*(p[1]-kCpLight[1])+(p[2]-kCpLight[2])*(p[2]-kCpLight[2]));
                ed=sqrt((p[0]-kCpDoorPos[0])*(p[0]-kCpDoorPos[0])+(p[2]-kCpDoorPos[2])*(p[2]-kCpDoorPos[2]));
                if(p[1]<kCpLight[1]-20 && d<150){nr+=r;nn++;}
                if(d>300){fr+=r;fn++;}
                if(ed<60){dr+=r;dn++;} else if(ed>330){br+=r;bn++;}
            }
            CHECK(nn>10&&fn>10&&dn>10&&bn>10,"vertex sets (near %d far %d door %d back %d)",nn,fn,dn,bn);
            nr/=nn;fr/=fn;dr/=dn;br/=bn;
            CHECK(nr<fr-0.02,"falloff: under the lamp darker (%.3f) than far away (%.3f)",nr,fr);
            CHECK(dr>br+0.05,"door side brighter (%.3f) than the back (%.3f)",dr,br);
            printf("PASS falloff (lamp out, colour ratio to baked): below the lamp (<150) %.2f (%d vtx), far from it (>300) %.2f (%d), at the blast door (<60) %.2f (%d), back wall (>330 from the door) %.2f (%d); min 0.30, panel lamps unchanged\n",nr,nn,fr,fn,dr,dn,br,bn);
        }
        /* the moving tail and the fans */
        {
            s32 na=0,nb=0; CpPose P0; u8 r[16];
            cpCurPose(&P0);CHECK(P0.lamp==256,"pose carries the lamp level");P0.lamp=0;
            for(i=0;i<CP_NANIMVTX;i++){
                const u8 *v=tvb+kCpAnimVtx[i].idx*16;
                cpPoseVtx(i,&P0,r); s32 gq=kCpAnimVtx[i].grp; f32 p[3]={kCpAnimVtx[i].x+getRoomPositionByIndex(93)->x,kCpAnimVtx[i].y+getRoomPositionByIndex(93)->y,kCpAnimVtx[i].z+getRoomPositionByIndex(93)->z};
                if(gq==CP_G_BEACON_LENS||gq==CP_G_CARR_BEACON){CHECK(!memcmp(v+12,r+12,3),"emitter %d unchanged",i);nb++;continue;}
                for(k=12;k<15;k++)CHECK(abs((s32)v[k]-refMul(r[k],refOff(p),256))<=2,"moving vertex %d colour %d vs %d",i,v[k],refMul(r[k],refOff(p),256));
                na++;
            }
            {u8 *b0=malloc(CP_FAN_NVTX*16),*big=malloc(CP_FAN_NVTX*16);cpFanVtxFill(b0,0,0);cpFanVtxFill(big,0,256);
             for(i=0;i<CP_FAN_NVTX;i++){const u8 *src=kCpFanVtx+i*16;for(k=12;k<15;k++)CHECK(big[i*16+k]==cpLampMul(src[k],s_cpLampF,256)&&big[i*16+k]<=src[k]&&b0[i*16+k]==src[k],"fan vertex %d",i);}
             CHECK(memcmp(b0,big,CP_FAN_NVTX*16)!=0 && s_cpLampF<255,"fans darker");free(b0);free(big);}
            CHECK(cpSnapAlloc()==1,"fan snapshots");
            {u8 *slot=s_cpSnap[0];s_cpSnapTint[0]=0;cpSnapRefresh(slot,0,tvb);
             for(i=0;i<CP_FAN_NVTX;i++){const u8 *src=kCpFanVtx+i*16;CHECK(slot[CP_FAN_VTX_OFF+i*16+12]==cpLampMul(src[12],s_cpLampF,256),"snapshot fan vertex %d",i);}
             CHECK(s_cpSnapTint[0]==(0|(256<<8)),"snapshot key holds the lamp level");}
            printf("PASS moving tail %d vertices at the lamp-off level (rest pose, +-2), %d emitter vertices unchanged; %d fan vertices x %u/255 (snapshot key = tint|lamp<<8)\n",na,nb,CP_FAN_NVTX,s_cpLampF);
        }
        /* steady: nothing recomputed */
        memcpy(tsteady,tvb,CP_ANIM_V0*16);
        cf0=tcacheFreed;lw0=s_cpRt.lightWrites;nd=s_cpRt.animWrites;
        {clock_t c0=clock();tstep(1000);double ms=(double)(clock()-c0)*1000.0/CLOCKS_PER_SEC;
         CHECK(tcacheFreed==cf0 && s_cpRt.lightWrites==lw0 && s_cpRt.animWrites==nd,"steady: no writes / cache drops (%d %d %u)",tcacheFreed-cf0,s_cpRt.lightWrites-lw0,s_cpRt.animWrites-nd);
         CHECK(memcmp(tvb,tsteady,CP_ANIM_V0*16)==0 && tglowSlots()==0 && s_cpRt.glowSpawns==1,"steady: room unchanged, glow never back");
         fprintf(stderr,"timing: 1000 steady ticks %.3f ms\n",ms);}
        CHECK(portControlLampFactor(kCpLight[0],kCpLight[1]-150,kCpLight[2])<0.75f,"lamp factor under the lamp");
        printf("PASS lamp out: flicker 200/60/230/150 then fade to 256 at tick 40, glow alpha follows and the slot is freed; 1000 steady ticks: 0 colour writes, 0 room-cache drops, glow never respawns\n");
    }
    /* ---- 7: alarm with the lamp out */
    {
        s32 maxL=0;
        alarmActivate();
        for(i=0;i<300;i++){tstep(1);if(s_cpRt.tintL>maxL)maxL=s_cpRt.tintL;bad=tcompare(s_cpRt.tintL,256,2,0,&worst);CHECK(bad==0,"alarm+lamp out tick %d: %d off (worst %d)",i,bad,worst);}
        alarm_timer=0;tstep(200);CHECK(maxL>0 && memcmp(tvb,tsteady,CP_ANIM_V0*16)==0,"after the alarm: lamp-off room exactly as before");
        printf("PASS alarm with the lamp out: red light over the dark room (+-2 every tick), tube stays dark, room exact afterwards\n");
    }
    /* ---- 8: reloads (new buffer / same buffer) heal; a second hit changes nothing */
    {
        s32 lw0;
        tloadRoom93(0);tstep(1);CHECK(memcmp(tvb,tsteady,CP_ANIM_V0*16)==0,"reload (new buffer) + stock redarken: healed in one tick");
        tloadRoom93(1);tstep(1);CHECK(memcmp(tvb,tsteady,CP_ANIM_V0*16)==0,"reload (same buffer): healed in one tick");
        lw0=s_cpRt.lightWrites;tshootLamp();tstep(5);
        CHECK(s_cpRt.lampOff==1 && s_cpRt.lampDim==256 && s_cpRt.lightWrites==lw0 && memcmp(tvb,tsteady,CP_ANIM_V0*16)==0,"second hit: nothing new");
        s_cpRt.ventOn=0;tstep(1);bad=tcompare(0,256,2,1,&worst);CHECK(bad==0,"vent off + lamp out: %d off",bad);s_cpRt.ventOn=1;tstep(1);
        CHECK(memcmp(tvb,tsteady,CP_ANIM_V0*16)==0,"vent back on: as before");
        printf("PASS room 93 reload (new and same buffer) heals in one tick (stock redarken + lamp level); second hit no-op; panel off + lamp out combine\n");
    }
    /* ---- 9: other light textures / a hit the stock code did not darken */
    {
        coord3d far; far.x=(kCpLight[0]+200)/controlScale;far.y=kCpLight[1]/controlScale;far.z=kCpLight[2]/controlScale;
        tlevelStart(DIFFICULTY_007,1);tstep(2);
        portControlBgHit(&far,0x567,93);CHECK(!s_cpRt.lampOff && s_cpRt.lampHits==0,"light texture outside the lamp box (carriage beacon): ignored");
        portControlBgHit(&tlampWorld,0x567,93);CHECK(!s_cpRt.lampOff && s_cpRt.lampHits==1,"lamp box hit, but the stock table has no dark lamp vertex: room unchanged");
        portControlBgHit(&tlampWorld,0x567,85);CHECK(!s_cpRt.lampOff,"room 85: not ours");
        tstep(5);CHECK(memcmp(tvb,tref,CP_ANIM_V0*16)==0 && s_cpRt.glow,"room as served, glow on");
        printf("PASS hits elsewhere: beacon light texture and an undarkened hit change nothing\n");
    }
    /* ---- 10: level restart restores */
    {
        tshootLamp();tstep(60);CHECK(s_cpRt.lampDim==256 && memcmp(tvb,tsteady,CP_ANIM_V0*16)==0,"shot out again: same lamp-off room");
        tlevelStart(DIFFICULTY_007,1);
        CHECK(!s_cpRt.lampOff && !s_cpRt.lampDim && !s_cpRt.glow,"reset: lamp state cleared");
        tstep(3);CHECK(memcmp(tvb,tref,CP_ANIM_V0*16)==0 && s_cpRt.glow && tglowSlots()==1,"restart: room as served, glow back");
        CHECK(portControlLampFactor(kCpLight[0],kCpLight[1]-150,kCpLight[2])==1.0f,"restart: factor 1");
        {CpPose P;u8 t[16];cpCurPose(&P);CHECK(P.lamp==0,"restart: pose lamp 0");for(i=0;i<CP_NANIMVTX;i++){cpPoseVtx(i,&P,t);CHECK(!memcmp(tvb+kCpAnimVtx[i].idx*16,t,16),"restart: moving tail = the lit pose (vertex %d)",i);}}
        CHECK(s_cpRt.glow,"glow on before the reset");cpRuntimeReset();CHECK(tglowSlots()==0 && tfree()==20,"reset gives the glow slot back");
        printf("PASS level restart: lamp lit again, room 93 as served, moving tail = lit pose, glow back; reset frees the slot\n");
    }
    printf("ALL light_v23 checks PASS\n");
    return 0;
}

/* control_v7/v8/v9: one new Control room (93, ventilation room) in the courtyard
 * north of room 85, reached through a blast door cut into 85's north wall.
 * Room 93 reuses room 85's construction (height 301, wall/pillar/ceiling
 * triangles and textures); two standard guards and a roof gun guard it.
 * BG room streaming, portal registration, packed live stan and setup copies
 * follow the Train loco lifecycle; stock ROM files are never modified.
 *
 * v8 adds (geometry/light in port_controlpatch_geo.h, behaviour below):
 *  - ceiling lamp, small details, baked vertex lighting (no stan change)
 *  - fans spin (room-93 vertex UVs) + ventilation hum while Bond is in 93
 *  - 007: shooting the control panel stops the fans/hum, short alarm
 *  - control_v12: bolt clack, hydraulic hiss and carriage motor on the hatch/lift sequence
 *  - 007: body armour in 93's SW corner (stock armour record clone)
 *  - 007: on any alarm a third soldier comes from 85 through the door
 *  - all difficulties: the roof gun starts retracted in a ceiling shaft,
 *    inactive, and slides down when an alarm goes off (any alarm)
 *
 * v9 (all moving parts are a contiguous tail of room 93's vertex buffer,
 * posed here every tick it changes, fail closed if anyone else touched them):
 *  - the roof gun sits on a lift (carriage on a 3-stage ram, guide rails)
 *    above a closed two-leaf hatch with locking bolts, hinges, hazard frame
 *    and a warning light. On an alarm: bolts retract, the leaves swing up
 *    into the shaft, the lift lowers the gun; it is invincible/shoot-through
 *    and inactive until the lift is fully down
 *  - the fans are real 3D rotors (5 blades, hub, guard grille) turning in
 *    their shrouds; bullet marks on moving parts are dropped
 *  - pad link names keep their control_v8_ prefix (setup identifiers)
 *
 * control_v13: the fans are rebuilt (round bezel, a real 50-unit duct into the
 * unit with stator and motor, fine guard grille, 7 twisted blades + spinner)
 * and no longer touch room 93's vertices. They live in the MATRIX TAIL of
 * room 93's display list (after its G_ENDDL, so no BG walker sees them): their
 * vertices are stored 16x finer than a BG unit around each fan centre and drawn
 * under a G_MTX per part (scale 1/16, rotation, centre) - the rotor turns
 * rigidly about its exact axis, nothing is re-rounded per frame (the v9..v12
 * wobble: rotated vertices rounded to whole units every tick, r <= 18.5, plus
 * the angle stepping only on whole 60 Hz fields and the draw racing the
 * in-place vertex writes when the render thread is on). Room 93's vertex
 * segment points at a per-frame snapshot (portControlVtxSeg): room vertices,
 * fan vertices, this frame's 4 matrices and a copy of the converted tail.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/prop.h"
#include "game/chrai.h"
#include "game/loadobjectmodel.h"
extern void *memset(void *, int, size_t);
extern int strcmp(const char *, const char *);
extern int memcmp(const void *, const void *, size_t);
#include "game/propobj.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/lv.h"
#include "game/bondview.h"
#include "game/objecthandler.h"
#include "game/explosion.h"
#include "game/glass.h"
#include "game/lightfixture.h"
#include "game/math_atan2f.h"
#include "game/chr.h"
#include "game/stanintersection.h"
#include "snd.h"
#include "music.h"
#include "port_controlpatch.h"
#include "port_controlpatch_geo.h"

struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; };
static s32 cpSnapAlloc(void);        /* control_v13 fan snapshots (below) */
static void cpFanLevelReset(void);
extern u8 list_of_tilesizes[];
extern void *portAllocHigh(u32 size);
extern s32 g_portStanFromRom;
extern struct StanPrefixRecord *portStanPackForProbe(struct StanPrefixRecord *file);
extern void stanDetermineEOF(struct StanPrefixRecord *file, s32 origBase, u8 *newBase);
extern void stanLoadFile(struct StanPrefixRecord *file);
extern f32 get_room_data_float2(void);
extern f32 level_scale;
extern void setLevelScale(f32 scale);
extern struct StanPrefixRecord *stan_prefix;

#define CP_ROOM 93
#define CP_SRC 85            /* room 93 copies room 85: origin, material, height */
#define CP_TILEID 0x5df700   /* new 24-bit stan IDs (checked unused) */
static s32 s_cpLevel, s_cpPrepared, s_cpLive;
static void cpPadMiss(s32 pad,const coord3d *pos,s32 room);
static u8 *s_cpStan;
static u32 s_cpStanCap;
static u32 s_cpFirstOff, s_cpFloorOff;
static bg_room_data s_cpRooms[96];
static bg_portal_data_entry s_cpPortals[PORTMAX + 1];
/* Blast-door aperture in 85's north wall, ordered 85 -> 93; the normal BG
 * portal-order pass normalizes it. Points from port_controlpatch_geo.h. */
static struct { u8 n, pad[3]; f32 p[4][3]; } s_cpPortal;
static s32 cpTileSize(StandTile *t) {
    s32 n = STAN_PTCOUNT(t->tail.half);
    return n >= 3 && n <= 10 ? list_of_tilesizes[n] : 0;
}
/* Room 85 north-wall stan edits (authored integer coordinates):
 *  - split edge (-1481,147)-(-1396,144) at the west door jamb (-1405,145)
 *  - split edge (-1320,142)-(-1192,139) at the east door jamb (-1292,142)
 *  - the stock pillar dent (-1346,136)/(-1328,135) moves onto the wall line
 *    (-1346,143)/(-1328,142): the pillar foot is cut away by the door.
 * All four touched tiles stay convex with stock (negative) winding. */
static s32 cpIsXZ(StandTilePoint *p,s32 x,s32 z) { return p->x==x && p->z==z; }
static s32 cpSplit(StandTile *t,s32 e,s32 *qx,s32 *qz) {
    StandTilePoint *a=&t->points[e], *b=&t->points[(e+1)%STAN_PTCOUNT(t->tail.half)];
    if(t->room!=CP_SRC || a->link) return 0;
    if((cpIsXZ(a,-1481,147)&&cpIsXZ(b,-1396,144))||(cpIsXZ(b,-1481,147)&&cpIsXZ(a,-1396,144))) {*qx=-1405;*qz=145;return 1;}
    if((cpIsXZ(a,-1320,142)&&cpIsXZ(b,-1192,139))||(cpIsXZ(b,-1320,142)&&cpIsXZ(a,-1192,139))) {*qx=-1292;*qz=142;return 2;}
    return 0;
}
static s32 cpMove(StandTile *t,StandTilePoint *p) {
    if(t->room!=CP_SRC) return 0;
    if(cpIsXZ(p,-1346,136)) {p->z=143;return 1;}
    if(cpIsXZ(p,-1328,135)) {p->z=142;return 2;}
    return 0;
}
/* Is a->b one of the six 85 sub-edges between the door jambs? */
static s32 cpEdge85(StandTilePoint *a,StandTilePoint *b) {
    for(s32 i=0;i<6;i++)
        if((cpIsXZ(a,kCpEdge85[i][0],kCpEdge85[i][1])&&cpIsXZ(b,kCpEdge85[i+1][0],kCpEdge85[i+1][1]))||
           (cpIsXZ(b,kCpEdge85[i][0],kCpEdge85[i][1])&&cpIsXZ(a,kCpEdge85[i+1][0],kCpEdge85[i+1][1]))) return 1;
    return 0;
}
static void cpPrepareStan(void *stanfile) {
    struct StanPrefixRecord *src;
    u8 *first,*end,*p,*nf;
    u32 *sw,*dw,bytes,out,need,regions,i;
    s32 *map=NULL, splits[3]={0,0,0}, moves[3]={0,0,0}, bridges=0, internal=0, k,e,qx,qz;
    StandTile *base=NULL;
    if (!stanfile) return;
    src=g_portStanFromRom ? stanfile : portStanPackForProbe(stanfile);
    if (!src || !src->ptr_firstroom) return;
    sw=(u32 *)src;
    for (regions=0; regions<512 && sw[2+regions]; regions++);
    if (regions==512) return;
    first=(u8 *)src->ptr_firstroom;
    s_cpFirstOff=8+(regions+1)*4;
    if (first!=(u8 *)src+s_cpFirstOff) return;
    for (p=first; *(u32 *)p; p+=cpTileSize((StandTile *)p)) {
        StandTile *t=(StandTile *)p;
        if (!cpTileSize(t) || p-first>0x70000 || t->room==CP_ROOM) {
            printf("control_v9: stan baseline rejected (tile size/room %d); stock level kept\n",t->room);return;
        }
        if (t->id>=CP_TILEID && t->id<CP_TILEID+CP_NTILES) {printf("control_v9: stan ID range occupied; stock level kept\n");return;}
        for (e=0;e<STAN_PTCOUNT(t->tail.half);e++) {
            StandTilePoint q=t->points[e];
            splits[cpSplit(t,e,&qx,&qz)]++;
            moves[cpMove(t,&q)]++;
        }
        if (t->room==CP_SRC && !base) for (e=0;e<STAN_PTCOUNT(t->tail.half);e++) if (cpSplit(t,e,&qx,&qz)==1) base=t;
    }
    if (splits[1]!=1 || splits[2]!=1 || moves[1]!=4 || moves[2]!=2 || !base) {
        printf("control_v9: room 85 stan seam mismatch splits=%d/%d moves=%d/%d; stock level kept\n",
               splits[1],splits[2],moves[1],moves[2]);
        return;
    }
    end=p; bytes=end-first;
    map=malloc((bytes/8+1)*sizeof(*map));
    if (!map) return;
    for (i=0;i<=bytes/8;i++) map[i]=-1;
    out=0;
    for (p=first;p<end;p+=cpTileSize((StandTile *)p)) {
        StandTile *t=(StandTile *)p;
        s32 extra=0;
        map[(p-first)/8]=out;
        for(e=0;e<STAN_PTCOUNT(t->tail.half);e++) extra+=cpSplit(t,e,&qx,&qz)!=0;
        if (STAN_PTCOUNT(t->tail.half)+extra>10) goto done;
        out+=list_of_tilesizes[STAN_PTCOUNT(t->tail.half)+extra];
    }
    map[bytes/8]=out;
    s_cpFloorOff=out;
    need=s_cpFirstOff+out+CP_NTILES*0x20+16;
    if ((out+CP_NTILES*0x20+0x80)/8>0xffff) goto done;
    if (need>s_cpStanCap) {
        /* portAllocHigh storage persists like Train's live packed stan. */
        u8 *b=portAllocHigh(need+4096);
        if (!b) goto done;
        s_cpStan=b; s_cpStanCap=need+4096;
    }
    memset(s_cpStan,0,need);
    nf=s_cpStan+s_cpFirstOff; dw=(u32 *)s_cpStan;
    dw[0]=sw[0]; dw[1]=(u32)(uintptr_t)nf;
    for(i=0;i<regions;i++) {
        u32 o=(u8 *)(uintptr_t)sw[2+i]-first;
        if(o>bytes || (o&7) || map[o/8]<0) goto done;
        dw[2+i]=(u32)(uintptr_t)(nf+map[o/8]);
    }
    for(p=first;p<end;p+=cpTileSize((StandTile *)p)) {
        StandTile *t=(StandTile *)p, *d=(StandTile *)(nf+map[(p-first)/8]);
        s32 remap[10],j=0,oldn=STAN_PTCOUNT(t->tail.half);
        memcpy(d,t,8);
        for(e=0;e<oldn;e++) {
            StandTilePoint pt=t->points[e];
            u32 link=pt.link;
            remap[e]=j;
            if((link>>4)!=0) {
                u32 o=link*8-0x80;
                if(o>=bytes || (o&7) || map[o/8]<0) goto done;
                pt.link=(map[o/8]+0x80)/8;
            }
            cpMove(t,&pt);
            d->points[j++]=pt;
            if(cpSplit(t,e,&qx,&qz)) {
                StandTilePoint q=pt;
                q.x=qx;q.z=qz;q.link=0;d->points[j++]=q;
            }
        }
        d->tail.half=j;
        for(k=0;k<3;k++) {
            s32 n=STAN_MID_NIB(t->tail.half,8-k*4);
            if(n>=oldn) goto done;
            d->tail.half|=remap[n]<<(4+k*4);
        }
    }
    /* Room 93 floor: constrained triangulation of the walkable outline (the
     * ventilation unit's plinth is a hole), stock winding, room-85 material. */
    for(k=0;k<CP_NTILES;k++) {
        StandTile *t=(StandTile *)(nf+s_cpFloorOff+k*0x20);
        t->id=CP_TILEID+k; t->room=CP_ROOM;
        t->mid.half=base->mid.half; t->tail.half=0x2103;
        for(e=0;e<3;e++) {t->points[e].x=kCp93Tiles[k][e][0];t->points[e].y=0;t->points[e].z=kCp93Tiles[k][e][1];}
    }
    /* Links: all shared edges inside 93, plus only the six door sub-edges of
     * 85's north wall. No other stock edge is linked to the new room. */
    for(k=0;k<CP_NTILES;k++) {
        StandTile *a=(StandTile *)(nf+s_cpFloorOff+k*0x20);
        for(e=0;e<3;e++) {
            StandTilePoint *aa=&a->points[e],*ab=&a->points[(e+1)%3];
            s32 found=0;
            for(s32 m=0;m<CP_NTILES;m++) {
                StandTile *b=(StandTile *)(nf+s_cpFloorOff+m*0x20);
                if(m==k) continue;
                for(i=0;i<3;i++) if(cpIsXZ(&b->points[(i+1)%3],aa->x,aa->z) && cpIsXZ(&b->points[i],ab->x,ab->z)) {
                    aa->link=((u8 *)b-nf+0x80)/8;found++;internal++;
                }
            }
            if(found>1) goto bad;
            if(found || !cpEdge85(aa,ab)) continue;
            for(p=nf;p<nf+s_cpFloorOff;p+=cpTileSize((StandTile *)p)) {
                StandTile *b=(StandTile *)p;
                s32 bn=STAN_PTCOUNT(b->tail.half);
                if(b->room!=CP_SRC) continue;
                for(i=0;i<bn;i++) {
                    StandTilePoint *ba=&b->points[i],*bb=&b->points[(i+1)%bn];
                    if(!ba->link && cpIsXZ(ba,ab->x,ab->z) && cpIsXZ(bb,aa->x,aa->z)) {
                        ba->link=((u8 *)a-nf+0x80)/8;aa->link=(p-nf+0x80)/8;bridges++;
                    }
                }
            }
        }
    }
    if(bridges!=6 || internal!=CP_INTERNAL_LINKS) {
bad:
        printf("control_v9: stan link mismatch bridges=%d/6 internal=%d/%d; stock level kept\n",bridges,internal,CP_INTERNAL_LINKS);
        goto done;
    }
    s_cpPrepared=1;
    printf("control_v9: prepared stan (+%d room-93 tiles, 2 split + 6 moved room-85 points, 6 reciprocal bridges)\n",CP_NTILES);
done:
    free(map);
}

void portControlLevelBegin(s32 levelid, void *stanfile) {
    s_cpLevel=(levelid==LEVELID_CONTROL);
    s_cpPrepared=s_cpLive=0;
    if(s_cpLevel) cpPrepareStan(stanfile);
}
s32 portControlMemaExtra(s32 stage) {
    return stage==LEVELID_CONTROL ? 1024*1024 : 0;
}
/* Authored (unscaled) floor checks for everything the setup hook will add:
 * guard pads 231/232, sentry pad 233 (ceiling, upside down), its aim pad
 * 234, v8 armour pad 235 (93), third-guard spawn pad 236 (room 85) and its
 * run target 237 (93), and the blast-door boundpad 197. */
static s32 cpPreflightFloors(f32 s) {
    for(s32 i=0;i<=CP_NPADS;i++) {
        const f32 *a=i<CP_NPADS?kCpPadPos[i]:kCpDoorPos;
        s32 room=i<CP_NPADS?kCpPadRoom[i]:CP_ROOM;
        coord3d pos={.x=a[0]*s,.y=a[1]*s,.z=a[2]*s};
        u8 rooms[2]={room,0xff};
        StandTile *t=stanFindTileBelowPos(&pos,rooms,NULL);
        if(!t || t->room!=room) {cpPadMiss(i<CP_NPADS?231+i:10000+197,&pos,room);return 0;}
    }
    return 1;
}
void portControlBgReady(void) {
    s32 n,saved;
    f32 savedScale=level_scale;
    if(!s_cpLevel) return;   /* other levels (Train etc.): silent no-op */
    if(!s_cpPrepared || g_MaxNumRooms!=92 || !g_BgPortals ||
       !ptr_bgdata_room_fileposition_list) {
        printf("control_v9: BG preflight rejected: level=%d prepared=%d "
               "maxrooms=%d bg=%p rooms=%p; stock level kept\n",
               s_cpLevel,s_cpPrepared,g_MaxNumRooms,(void *)g_BgPortals,
               (void *)ptr_bgdata_room_fileposition_list);
        return;
    }
    /* The live ROM has 141 portal entries; older fixtures have 148. Append
     * at the actual terminator, keeping capacity for the link and a NULL. */
    for(n=0;n<PORTMAX && g_BgPortals[n].offset_portal;n++);
    if(n<=0 || n+1>=PORTMAX || ptr_bgdata_room_fileposition_list[CP_ROOM].pPriMappingBin ||
       !ptr_bgdata_room_fileposition_list[CP_SRC].pPriMappingBin) {
        printf("control_v9: BG baseline rejected: portals=%d maxrooms=%d room93=%p room85=%p "
               "capacity=%d; stock level kept\n",n,g_MaxNumRooms,
               (void *)ptr_bgdata_room_fileposition_list[CP_ROOM].pPriMappingBin,
               (void *)ptr_bgdata_room_fileposition_list[CP_SRC].pPriMappingBin,PORTMAX);
        return;
    }
    printf("control_v9: BG baseline accepted: portals=%d maxrooms=%d room93=%p\n",
           n,g_MaxNumRooms,(void *)ptr_bgdata_room_fileposition_list[CP_ROOM].pPriMappingBin);
    if(!(savedScale*get_room_data_float2()>0.99999f &&
         savedScale*get_room_data_float2()<1.00001f)) {
        printf("control_v9: scale preflight rejected stan=%.9g pad=%.9g; stock kept\n",
               savedScale,get_room_data_float2());
        return;
    }
    /* Preflight the actual packed candidate through the engine finder before
     * exposing any BG change. On rejection reload the still-stock stan. */
    struct StanPrefixRecord *stockStan=stan_prefix;
    saved=g_portStanFromRom;g_portStanFromRom=1;
    stanDetermineEOF((struct StanPrefixRecord *)s_cpStan,0,s_cpStan);
    stanLoadFile((struct StanPrefixRecord *)s_cpStan);
    /* stanLoadFile resets collision scale to 1. BG already selected Control's
     * 0.49886572 scale before this hook: restore it so collision and pad
     * spaces stay paired (v5 bug: stock autogun pad 44 lost its floor). */
    setLevelScale(savedScale);
    g_portStanFromRom=saved;
    printf("control_v9: restored stan scale %.9g; pad scale %.9g; product %.9g\n",
           level_scale,get_room_data_float2(),level_scale*get_room_data_float2());
    if(!cpPreflightFloors(get_room_data_float2())) {
        g_portStanFromRom=1;
        stanDetermineEOF(stockStan,0,(u8 *)stockStan);
        stanLoadFile(stockStan);setLevelScale(savedScale);
        g_portStanFromRom=saved;
        printf("control_v9: candidate floor preflight rejected; stock BG/stan kept\n");
        return;
    }
    memcpy(s_cpRooms,ptr_bgdata_room_fileposition_list,(CP_ROOM+1)*sizeof(bg_room_data));
    s_cpRooms[CP_ROOM+1]=s_cpRooms[CP_ROOM]; /* preserve the stock end record */
    /* Slot 92 was the stock end-offset record, not a drawable room. The
     * stock size-calculation loop has already consumed it. Keep that unused
     * ID empty rather than trying to decompress its zero word. */
    memset(&s_cpRooms[92],0,sizeof(bg_room_data));
    memset(&g_BgRoomInfo[92],0,sizeof(s_room_info));
    s_cpRooms[CP_ROOM]=s_cpRooms[CP_SRC]; /* same vertex origin as 85; synthetic streams */
    s_cpPortal.n=4;
    memcpy(s_cpPortal.p,kCpPortal,sizeof(s_cpPortal.p));
    memcpy(s_cpPortals,g_BgPortals,(n+1)*sizeof(bg_portal_data_entry));
    s_cpPortals[n].offset_portal=(bg_portal_entry *)&s_cpPortal;
    s_cpPortals[n].connectedRoom1=CP_SRC;s_cpPortals[n].connectedRoom2=CP_ROOM;
    s_cpPortals[n].controlbytes1=s_cpPortals[n].controlbytes2=0;
    memset(&s_cpPortals[n+1],0,sizeof(s_cpPortals[n+1]));
    memset(&g_BgRoomInfo[CP_ROOM],0,sizeof(s_room_info));
    g_BgRoomInfo[CP_ROOM].csize_point_index_binary=1;
    g_BgRoomInfo[CP_ROOM].csize_primary_DL_binary=1;
    g_BgRoomInfo[CP_ROOM].cur_room_totalsize=-1;
    ptr_bgdata_room_fileposition_list=s_cpRooms;
    g_BgPortals=s_cpPortals;
    g_MaxNumRooms=CP_ROOM+1;
    s_cpLive=1;
    cpFanLevelReset();   /* control_v13: fan snapshot ring (allocated once per process), tail cache */
    printf("control_v9: live room 93 (ventilation room north of 85), portal %d (85<->93), maxrooms=%d, room heap +1024 KB\n",n,g_MaxNumRooms);
}

static u32 s_cpVtxServed;                /* room 93 vertex streams served (portControlRoomData): a reload */
s32 portControlRoomData(s32 room,s32 kind,u8 *dst,s32 len,s32 *size) {
    const u8 *src; s32 bytes,i,f;
    if(!s_cpLive || (room!=CP_SRC && room!=CP_ROOM) || kind>1) return 0;
    if(kind==0) {src=room==CP_SRC?kCp85Vtx:kCp93Vtx;bytes=room==CP_SRC?sizeof(kCp85Vtx):sizeof(kCp93Vtx);}
    else {src=room==CP_SRC?kCp85Dl:kCp93Dl;bytes=room==CP_SRC?sizeof(kCp85Dl):sizeof(kCp93Dl);}
    /* Same fixed size on first load/reloads. Never quietly fall back after
     * the portal has been committed. BG supplies separate texture scratch. */
    if(len<bytes) {*size=-1;return -1;}
    memcpy(dst,src,bytes);
    if(kind==1 && room==CP_ROOM && cpSnapAlloc()!=1) {   /* v13: no snapshots -> no fan tail branch (G_DL -> pipe sync) */
        u8 *c=dst+CP_FAN_DL_MAIN_BYTES-16;
        if(c[0]==0x06) { c[0]=0xe7;c[1]=c[2]=c[3]=0;c[4]=c[5]=c[6]=c[7]=0; }
    }
    if(kind==0 && room==CP_ROOM) s_cpVtxServed++;   /* v23: a room 93 (re)load (cpLightApply key) */
    if(kind==0) for(i=0;i<bytes;i+=16) for(f=0;f<12;f+=2) {
        u8 t=dst[i+f];dst[i+f]=dst[i+f+1];dst[i+f+1]=t;
    }
    *size=bytes;return 1;
}

static void cpPadMiss(s32 pad,const coord3d *pos,s32 room) {
    printf("control_v9: setup floor FAILED pad=%d pos=(%.9g,%.9g,%.9g) "
           "stan_scale=%.9g pad_scale=%.9g room=%d\n",
           pad,pos->x,pos->y,pos->z,level_scale,get_room_data_float2(),room);
}

/* Stock records cloned by the setup hook (indices in the 293-record list). */
#define CP_DOOR_SRC 196      /* Natalya's blast door: PROP_VERTDOOR model 176, boundpad 159 */
#define CP_DRONE_PAD 49      /* room 85's roof gun: PROPDEF_AUTOGUN model 98 on pad 49 */
#define CP_PADS 231          /* new pads 231..237 (CP_NPADS) */
#define CP_EXIT_PAD 168      /* stock exit AI: Bond in the room of pad 168 = the exit lift */
#define CP_PAD_ARMOUR (CP_PADS+4)
#define CP_PAD_G3SPAWN (CP_PADS+5)
#define CP_PAD_G3TARGET (CP_PADS+6)
#define CP_BPAD 197          /* new boundpad 197 */
#define CP_NOT007 0x70u      /* PROPFLAG2 "don't load" bits Agent/Secret Agent/00 Agent */
#define CP_RECORDS 300       /* 293 stock + door + roof gun + 2 guards + 2 MP5K + armour */
#define CP_RECORDS_V14 302   /* v14: + objective start + end (007 objective "destroy air ventilation units") */
#define CP_OBJ_TEXT 0x202D   /* Larec.45: free in EN and DE (EN: portControlLang, DE: port_lang_de.c) */
#define CP_NAT_AIR_TEXT 0x202E   /* control_v16: Larec.46, Natalya's air-out line (free in EN and DE) */
#define CP_BORIS_AIR_TEXT 0x202F /* control_v16: Larec.47, Boris's air-out line (free in EN and DE) */
static struct objective_entry *s_cpObjRec;   /* v14: our appended objective (get_status hook) */
static s32 s_cpObjMenu=-1, s_cpSafeRoom=-1;
static const char *const kCpPadNames[CP_NPADS]={"control_v8_guard_a","control_v8_guard_b","control_v8_sentry",
    "control_v8_sentry_aim","control_v8_armour","control_v8_guard3_spawn","control_v8_guard3_target"};
/* v8 runtime: the records this stage's props are built from (our copies) */
static DoorRecord *s_cpDoorRec;
static AutogunRecord *s_cpGunRec;
static struct { s32 body, head, ailist; f32 hearing, vision; } s_cpG3Tpl;
static void cpRuntimeReset(void);
/* control_v14 Part B (below): the stock roof guns */
static void cpSenMatch(PropDefHeaderRecord *h,u32 off,f32 scale);
static void cpSenPublish(u32 *defs);
static void cpSentryTick(void);
static s32 cpSenFind(ObjectRecord *o);
static s32 cpSen007(s32 i); static s32 cpSenRange(s32 i);
static void cpSenAim(s32 i);
static s32 cpSenSight(s32 i,PropRecord *player,s32 yawOk,s32 stockLos);
static void cpSenShot(s32 i,coord3d *dir,coord3d *end,StandTile **hitTile);
static s32 cpSenTilt(ObjectRecord *obj,void *yawNode);
static s32 s_cpSenN;
/* Setup runs after native pointer conversion + pad scaling, before any props
 * are counted/spawned. Only copies are edited, so restarting the stage is safe. */
void portControlSetup(void) {
    static PadRecord pads[CP_PADS+CP_NPADS+2];
    static BoundPadRecord bpads[202];
    static u32 defs[0x8000];
    DoorRecord *door=NULL;
    AutogunRecord *drone=NULL;
    BodyArmourRecord *armour=NULL;
    PropDefHeaderRecord *h;
    GuardRecord *guard=NULL;
    WeaponObjRecord *weapon=NULL;
    struct objective_entry *objtpl=NULL; PropDefHeaderRecord *objend=NULL; s32 nobj=0,maxmenu=-1,objok;
    s32 guardwords,weaponwords,endwords,doorwords,dronewords,armourwords,narmour=0;
    u32 *pd=(u32 *)g_CurrentSetup.propDefs;
    s32 w=0,count=0,sz,np=0,nb=0,i;
    f32 scale=get_room_data_float2();
    f32 y;
    s_cpDoorRec=NULL;s_cpGunRec=NULL;s_cpObjRec=NULL;s_cpSenN=0;cpSenPublish(NULL);s_cpObjMenu=-1;s_cpSafeRoom=-1;cpRuntimeReset();
    if(!s_cpLive) return;
    if(!pd || !g_CurrentSetup.pads || !g_CurrentSetup.boundpads) {
        printf("control_v9: setup missing arrays defs=%p pads=%p boundpads=%p\n",
               (void *)pd,(void *)g_CurrentSetup.pads,(void *)g_CurrentSetup.boundpads);return;
    }
    while(np<234 && g_CurrentSetup.pads[np].plink) np++;
    while(nb<200 && g_CurrentSetup.boundpads[nb].plink) nb++;
    if(np!=231 || nb!=197) { printf("control_v9: pad baseline mismatch %d/%d; setup unchanged\n",np,nb);return; }
    for(;;) {
        h=(PropDefHeaderRecord *)(pd+w);
        if(h->type==PROPDEF_END) break;
        if(count==CP_DOOR_SRC) door=(DoorRecord *)h;
        if(h->type==PROPDEF_AUTOGUN && ((AutogunRecord *)h)->pad==CP_DRONE_PAD) {
            if(drone) {printf("control_v9: two roof guns on pad %d; setup unchanged\n",CP_DRONE_PAD);return;}
            drone=(AutogunRecord *)h;
        }
        if(h->type==PROPDEF_ARMOUR) {   /* found by content: stock Control has two (pads 48, 229) */
            narmour++;
            if(!armour && ((BodyArmourRecord *)h)->obj==PROP_BODYARMOUR) armour=(BodyArmourRecord *)h;
        }
        if(h->type==PROPDEF_GUARD) {
            GuardRecord *g=(GuardRecord *)h;
            /* Fail closed on a different ROM/setup; never reuse a live ID. */
            if(g->chrnum==34 || g->chrnum==35) {printf("control_v9: setup guard ID %d occupied; setup unchanged\n",g->chrnum);return;}
            if(g->chrnum==10) guard=g;
        }
        if(h->type==PROPDEF_OBJECTIVE_START) {   /* v14: found by content, any number */
            struct objective_entry *o=(struct objective_entry *)h;
            nobj++; if(!objtpl) objtpl=o;
            if((s32)o->menu>maxmenu) maxmenu=(s32)o->menu;
            if(o->text==CP_OBJ_TEXT) {printf("control_v14: setup already uses text 0x%04x; no ventilation objective\n",CP_OBJ_TEXT);nobj=-1000;}
        }
        if(h->type==PROPDEF_OBJECTIVE_END && !objend) objend=h;
        if(h->type==PROPDEF_COLLECTABLE) {
            WeaponObjRecord *g=(WeaponObjRecord *)h;
            if(g->pad==10 && (g->flags & PROPFLAG_ASSIGNEDTOCHR)) weapon=g;
        }
        cpSenMatch(h,(u32)w,scale);   /* v14: stock roof guns by content */
        sz=sizepropdef(h);
        if(sz<=0 || w+sz>=0x7000) {printf("control_v9: invalid setup prop size=%d words=%d\n",sz,w);return;}
        w+=sz;count++;
    }
    if(count!=293 || !door || !drone) {printf("control_v9: setup prop baseline count=%d; expected 293\n",count);return;}
    /* Natalya's blast door (stock: locked until her AI unlocks tag 0x12). */
    if(door->type!=PROPDEF_DOOR || door->obj!=PROP_VERTDOOR || door->pad!=159 ||
       door->linkedDoorOffset!=0 || door->doorType!=4 || door->flags!=0x40000000) {
        printf("control_v9: blast door baseline mismatch; setup unchanged\n");return;
    }
    if(drone->type!=PROPDEF_AUTOGUN || drone->obj!=PROP_ROOFGUN || drone->pad!=CP_DRONE_PAD) {
        printf("control_v9: roof gun baseline mismatch; setup unchanged\n");return;
    }
    if(narmour!=2 || !armour) {
        printf("control_v9: body armour baseline mismatch (%d records); setup unchanged\n",narmour);return;
    }
    /* Stock prop 203 (chr 10) and its MP5K are the exact ordinary template. */
    if(!guard || !weapon || guard->BodyID!=0 || guard->AIListID!=2 ||
       guard->Preset!=0xffff || guard->chrpreset1!=0xffff || guard->HeadID!=-1 ||
       guard->bitflags || guard->health!=10 || guard->ReactionTime!=100 ||
       guard->Data || weapon->obj!=PROP_CHRMP5K || weapon->flags!=0x00004000 ||
       weapon->weaponnum!=ITEM_MP5K) {
        printf("control_v9: soldier template mismatch; setup unchanged\n");return;
    }
    guardwords=sizepropdef((PropDefHeaderRecord *)guard);
    weaponwords=sizepropdef((PropDefHeaderRecord *)weapon);
    doorwords=sizepropdef((PropDefHeaderRecord *)door);
    dronewords=sizepropdef((PropDefHeaderRecord *)drone);
    armourwords=sizepropdef((PropDefHeaderRecord *)armour);
    endwords=sizepropdef(h);
    /* Model/chr allocations count this list AFTER the hook (prop.c). */
    if(guardwords!=sizeof(*guard)/4 || weaponwords!=sizeof(*weapon)/4 ||
       doorwords!=sizeof(*door)/4 || dronewords!=sizeof(*drone)/4 || armourwords!=sizeof(*armour)/4 || endwords<=0 ||
       w+doorwords+dronewords+armourwords+2*(guardwords+weaponwords)+endwords+8>(s32)(sizeof(defs)/sizeof(defs[0]))) {
        printf("control_v9: setup append size rejected door=%d drone=%d armour=%d guards=%d weapons=%d end=%d words=%d\n",
               doorwords,dronewords,armourwords,guardwords,weaponwords,endwords,w);return;
    }
    memcpy(pads,g_CurrentSetup.pads,(np+1)*sizeof(PadRecord));
    pads[CP_PADS+CP_NPADS]=g_CurrentSetup.pads[np];      /* stock terminator after our pads */
    for(i=0;i<CP_NPADS;i++) {
        PadRecord *p=&pads[CP_PADS+i];
        u8 rooms[2]={kCpPadRoom[i],0xff};
        f32 lx=kCpPadLook[i][0],lz=kCpPadLook[i][2],ll=sqrtf(lx*lx+lz*lz);
        if(i==2) *p=g_CurrentSetup.pads[drone->pad];       /* ceiling mount: stock up (0,-1,0) */
        else {memset(p,0,sizeof(*p));p->up.y=1;}
        p->pos.x=kCpPadPos[i][0]*scale;p->pos.y=kCpPadPos[i][1]*scale;p->pos.z=kCpPadPos[i][2]*scale;
        p->look.x=lx/ll;p->look.y=0;p->look.z=lz/ll;
        p->plink=(char *)kCpPadNames[i];
        p->stan=stanFindTileBelowPos(&p->pos,rooms,&y);
        if(!p->stan || p->stan->room!=kCpPadRoom[i]) {cpPadMiss(CP_PADS+i,&p->pos,kCpPadRoom[i]);return;}
    }
    memcpy(bpads,g_CurrentSetup.boundpads,(nb+1)*sizeof(BoundPadRecord));bpads[198]=bpads[197];
    {
        BoundPadRecord *p=&bpads[CP_BPAD];
        u8 rooms[2]={CP_ROOM,0xff};
        *p=g_CurrentSetup.boundpads[door->pad];   /* same (scaled) bbox: 113 wide, 151 high */
        p->pos.x=kCpDoorPos[0]*scale;p->pos.y=kCpDoorPos[1]*scale;p->pos.z=kCpDoorPos[2]*scale;
        p->up.x=1;p->up.y=0;p->up.z=0;            /* width along the 85/93 wall (x) */
        p->look.x=0;p->look.y=1;p->look.z=0;      /* vertical shutter, as stock */
        p->plink="control_v8_blastdoor";
        p->stan=stanFindTileBelowPos(&p->pos,rooms,&y);
        if(!p->stan || p->stan->room!=CP_ROOM) {cpPadMiss(10000+CP_BPAD,&p->pos,CP_ROOM);return;}
    }
    memcpy(defs,pd,w*4);
    {   /* Same model, sizes, speeds, sound, autoclose and NO_PORTAL_CLOSE flag
         * as Natalya's door; unlocked (keyflags 0) so Bond can open it. */
        DoorRecord *d=(DoorRecord *)(defs+w);
        memcpy(d,door,doorwords*4);d->pad=CP_BPAD;d->keyflags=0;w+=doorwords;
        s_cpDoorRec=d;
    }
    {   /* Room 85's roof gun type/model, upside down on the ceiling (pad 233),
         * initially aimed at pad 234 inside the door. Loads on every
         * difficulty: the stock 0x10 (not on Agent) bit is cleared. */
        AutogunRecord *a=(AutogunRecord *)(defs+w);
        memcpy(a,drone,dronewords*4);a->pad=CP_PADS+2;a->padID=CP_PADS+3;a->flags2&=~0x10u;w+=dronewords;
        s_cpGunRec=a;
    }
    {   /* v8: stock body armour (same model/amount), SW corner of 93, 007 only */
        BodyArmourRecord *a=(BodyArmourRecord *)(defs+w);
        memcpy(a,armour,armourwords*4);a->pad=CP_PAD_ARMOUR;a->flags2|=CP_NOT007;w+=armourwords;
    }
    /* Append AFTER all stock props: stock has orphan weapon records for chr
     * 34..37; those must still see no matching chr during their normal
     * single-pass spawn. Only our later attachments see the new guards. */
    for(i=0;i<2;i++) {
        GuardRecord *g=(GuardRecord *)(defs+w);
        memcpy(g,guard,guardwords*4);g->chrnum=34+i;g->PadID=CP_PADS+i;
        w+=guardwords;
    }
    for(i=0;i<2;i++) {
        WeaponObjRecord *g=(WeaponObjRecord *)(defs+w);
        memcpy(g,weapon,weaponwords*4);g->pad=34+i;
        w+=weaponwords;
    }
    /* v14 Part A: one more objective, 007 only: "destroy air ventilation units".
     * A copy of the first stock objective record (same layout/conversion),
     * next free menu slot, our text, difficulty 007, followed directly by an
     * objective END (no criteria). Its status comes from the ventilation unit
     * table (get_status_of_objective -> portControlObjectiveStatus), so the
     * watch objectives page, "Objective N: Completed" and the exit lift's
     * all-objectives check (objectiveIsAllComplete) all use the stock code.
     * Fail closed (no objective, logged) on anything unexpected. */
    objok=objtpl && objend && nobj>0 && nobj<OBJECTIVES_MAX && maxmenu>=0 && maxmenu+1<OBJECTIVES_MAX &&
          sizepropdef((PropDefHeaderRecord *)objtpl)==(s32)(sizeof(*objtpl)/4) && sizepropdef(objend)==1;
    if(objok) {
        struct objective_entry *o=(struct objective_entry *)(defs+w);
        memcpy(o,objtpl,sizeof(*o));
        o->menu=(enum WATCH_BRIEFING_PAGE)(maxmenu+1);o->text=CP_OBJ_TEXT;o->difficulty=DIFFICULTY_007;
        w+=sizeof(*o)/4;
        memcpy(defs+w,objend,4);w+=1;
        s_cpObjRec=o;s_cpObjMenu=maxmenu+1;
    } else printf("control_v14: objective baseline mismatch (%d objectives, menu %d, template %s/%s); no ventilation objective\n",
                  nobj,maxmenu,objtpl?"ok":"missing",objend?"ok":"missing");
    memcpy(defs+w,h,endwords*4);
    /* v14: the exit lift room (stock exit AI: Bond in the room of pad 168): air is breathable there */
    if(np>CP_EXIT_PAD && g_CurrentSetup.pads[CP_EXIT_PAD].stan) s_cpSafeRoom=g_CurrentSetup.pads[CP_EXIT_PAD].stan->room;
    else printf("control_v14: exit lift pad 168 missing; air shortage has no safe room\n");
    /* third soldier (spawned on alarm): exactly the chr-10 template */
    s_cpG3Tpl.body=guard->BodyID;s_cpG3Tpl.head=guard->HeadID;s_cpG3Tpl.ailist=guard->AIListID;
    s_cpG3Tpl.hearing=guard->health/1000.0f;s_cpG3Tpl.vision=(f32)guard->ReactionTime;
    g_CurrentSetup.pads=pads;g_CurrentSetup.boundpads=bpads;
    g_CurrentSetup.propDefs=(PropDefHeaderRecord *)defs;
    cpSenPublish(defs);   /* v14: the stock records sit at the same offsets in the copy */
    printf("control_v9: setup published: blast door (model 176) on boundpad 197, roof gun (model 98) on pad 233 aiming at 234, "
           "chrs 34/35 (AI 2, MP5K) on pads 231/232, body armour (007) on pad 235, guard-3 pads 236 (room 85)/237; "
           "%d records; stan_scale=%.9g pad_scale=%.9g\n",s_cpObjRec?CP_RECORDS_V14:CP_RECORDS,level_scale,scale);
    if(s_cpObjRec) printf("control_v14: objective %c appended (menu %d, text 0x%04x \"%s\", 007 only)\n",'A'+s_cpObjMenu,s_cpObjMenu,CP_OBJ_TEXT,"destroy air ventilation units");
}

/* ------------------------------------ console test command --------------- */
/* port_console.c: control_wachstube (name kept). Same pattern as
 * train_finale: the console only queues (portControlConCmd); portControlTick
 * (lv.c, next to portTrainTick) runs it on the game thread. Bond is put just
 * inside the blast door in room 93, facing north into the room. Only Bond's
 * position/stan/view change: no doors, guards, pads, props, AI or geometry. */
extern void portConPrintf(s32 showmsg, const char *fmt, ...);
static s32 s_cpCmdPend;
static s32 cpInControl(void) {
    return s_cpLevel && s_cpLive && lvlGetCurrentStageToLoad()==LEVELID_CONTROL &&
           g_CurrentPlayer!=NULL && g_CurrentPlayer->prop!=NULL;
}
s32 portControlConCmd(const char *cmd, const char *arg) {
    s32 luft;
    (void)arg;
    if(!cmd) return 0;
    luft=strcmp(cmd,"control_luft")==0;
    if((!luft && strcmp(cmd,"control_wachstube")!=0) || !s_cpLevel ||
       lvlGetCurrentStageToLoad()!=LEVELID_CONTROL) return 0;
    if(!s_cpLive) {
        portConPrintf(1,"%s: Control is loaded, but the new room 93 is not live. Check the control_v9 BG log.",cmd);
        return 1; /* handled: do not print the console's wrong-level hint */
    }
    if(!cpInControl()) {
        portConPrintf(1,"%s: Control is loaded, but Bond is not ready.",cmd);
        return 1;
    }
    if(luft && lvlGetSelectedDifficulty()!=DIFFICULTY_007) {
        portConPrintf(1,"control_luft: the ventilation objective and the air shortage exist on 007 only.");
        return 1;
    }
    s_cpCmdPend=luft?2:1;
    return 1;
}
/* Like port_trainpatch.c tpTeleBond, but to a live-space position in room 93.
 * pos is authored*scale (the same space portControlSetup writes pads in). */
static s32 cpTeleBond(coord3d pos, StandTile *hint) {
    PropRecord *bp=g_CurrentPlayer->prop;
    u8 rooms[2]={CP_ROOM,0xff};
    StandTile *stan=hint;
    f32 y;
    if(!stan) stan=stanFindTileBelowPos(&pos,rooms,&y);
    if(!stan || stan->room!=CP_ROOM) return 0;
    if(!chrAdjustPosForSpawn(&pos,&stan,0.0f,TRUE) || !stan || stan->room!=CP_ROOM) return 0;
    bp->pos=pos;
    bp->stan=stan;
    g_CurrentPlayer->field_488.collision_position.x=pos.x;
    g_CurrentPlayer->field_488.collision_position.y=pos.y;
    g_CurrentPlayer->field_488.collision_position.z=pos.z;
    g_CurrentPlayer->field_488.current_tile_ptr=stan;
    return 1;
}
static void cpWachstube(void) {
    f32 s=get_room_data_float2();
    PropRecord *bp=g_CurrentPlayer->prop;
    coord3d pos;
    s32 k,ok=0;
    f32 theta=0.0f;
    if(g_CurrentPlayer->bonddead || g_CameraMode!=CAMERAMODE_FP) {
        printf("control_v9: control_wachstube refused (dead/cutscene)\n");
        portConPrintf(1,"control_wachstube: geht gerade nicht (Bond tot oder Zwischensequenz)\n");
        return;
    }
    for(k=0;!ok && k<3;k++) {
        pos.x=kCpWtSpots[k].x*s;pos.y=0;pos.z=kCpWtSpots[k].z*s;
        ok=cpTeleBond(pos,NULL);
        if(ok) theta=kCpWtSpots[k].theta;
        else printf("control_v9: spot %d (%d %d) refused\n",k,kCpWtSpots[k].x,kCpWtSpots[k].z);
    }
    /* Last resort: 25 units south of the sentry aim pad (between the door
     * and the ventilation unit). Only if the pad really is ours. */
    if(!ok && g_CurrentSetup.pads && g_CurrentSetup.pads[CP_PADS+3].plink &&
       strcmp(g_CurrentSetup.pads[CP_PADS+3].plink,"control_v8_sentry_aim")==0 &&
       g_CurrentSetup.pads[CP_PADS+3].stan && g_CurrentSetup.pads[CP_PADS+3].stan->room==CP_ROOM) {
        PadRecord *p=&g_CurrentSetup.pads[CP_PADS+3];
        pos.x=p->pos.x;pos.y=0;pos.z=p->pos.z-25*s;
        ok=cpTeleBond(pos,NULL);
        if(ok) theta=0.0f;
    }
    if(!ok) {
        portConPrintf(1,"control_wachstube: kein freier Platz im Lueftungsraum - Bond bleibt wo er ist\n");
        printf("control_v9: control_wachstube: no free spot\n");
        return;
    }
    g_CurrentPlayer->vv_theta=theta;   /* 0 = +z: north, into room 93 (blast door behind Bond) */
    g_CurrentPlayer->vv_verta=0.0f;
    printf("control_v9: control_wachstube: room %d (%.0f %.0f %.0f) theta %.0f\n",
           bp->stan?(s32)bp->stan->room:-1,bp->pos.x/s,bp->pos.y/s,bp->pos.z/s,theta);
    portConPrintf(1,"control_wachstube: Bond im Lueftungsraum hinter der Blast Door (Blick in den Raum) - room %d, %.0f %.0f %.0f\n",
                  bp->stan?(s32)bp->stan->room:-1,bp->pos.x/s,bp->pos.y/s,bp->pos.z/s);
}

/* ------------------------------------ v9 runtime: hatch + lift, 3D fans, hum, panel, guard 3 */
extern void portRoomCacheRoomFreed(s32 room);
extern void sub_GAME_7F024CF8(ChrRecord *self, coord3d *pos);   /* chrlv.c: ACT_RUNPOS straight to a point */
extern bool chrIsNotDeadOrShot(ChrRecord *self);
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);   /* propobj.c: distance volume, as the truck engine */
extern struct coord3d *getRoomPositionByIndex(s32 roomID);      /* bgroomtrans.c */
#define CP_FAN_DPS 100.0f       /* fan rotor speed, degrees per second */
#define CP_FAN_SPINDOWN 3.0f    /* seconds from full speed to standstill */
/* CP_FAN_PHASE (fan 1 ahead by half a blade pitch) comes from the generated header (v13) */
#define CP_HUM_SFX ENGINE_ROOM_SFX
#define CP_HUM_GAIN 0.70f       /* v18: louder (was 0.40, +4.9 dB), still under gunfire / alarms */
#define CP_HUM_NEAR 550.0f      /* v18: full volume closer to the unit area (was 400) */
#define CP_HUM_FAR 1500.0f      /* v18: audible further across 93 (was 1100) */
#define CP_SHORT_ALARM 300      /* panel alarm length, 60 Hz ticks (5 s) */
#define CP_G3_DOOR_TIMEOUT 240  /* run anyway after 4 s if the door never reports open */
#define CP_SEQ_END kCpSeq[3][1]
#define CP_LENS_PERIOD 24       /* warning light: on/off half period, ticks */
#define CP_GUN_RETRACT_YAW 3.92699f    /* barrel to the SW, the shaft's long diagonal */
enum { CP_GUN_OFF, CP_GUN_RETRACTED, CP_GUN_DEPLOYING, CP_GUN_ACTIVE };
enum { CP_G3_IDLE, CP_G3_WAITDOOR, CP_G3_RUNNING, CP_G3_DONE };
enum { CP_SEQ_IDLE, CP_SEQ_RUNNING, CP_SEQ_DONE };
typedef struct { f32 bolt, phiW, phiE; s32 carr; f32 lens; f32 cyl[2][3]; s32 bon; f32 bc, bs; s32 tint; s32 lamp; } CpPose;
/* v23: lamp = room 93 lamp dim level 0 (lit) .. CP_LAMP_DIM_MAX (out) on the moving tail's colours */
/* v12: cyl[w,e] = {cos,sin,rod extension}; bon/bc/bs = carriage beacon on + sweep direction (x,z);
 * tint = red alarm light level 0..CP_TINT_MAX on room 93's vertex colours */
#define CP_BEACON_RAD_PER_TICK (2.0f*M_PI_F*1.5f/60.0f)   /* 1.5 rev/s, like a real rotating beacon */
#define CP_TINT_MAX 32
#define CP_TINT_PERIOD 72      /* red alarm light: one slow swell per 1.2 s (0.83 Hz), never a strobe */
#define CP_TINT_RATE 3         /* level change per tick at most: fades in/out over ~0.2-0.5 s */
/* v12 hatch sequence events (edge-triggered once per run, in this order;
 * hooks for sound/light): see cpSeqEvent */
enum { CP_EV_BOLTS_START, CP_EV_BOLTS_STOP, CP_EV_LEAF_E_START, CP_EV_LEAF_W_START, CP_EV_LEAF_E_STOP, CP_EV_LEAF_W_STOP,
       CP_EV_LIFT_START, CP_EV_LIFT_STOP, CP_EV_COUNT };
#define CP_VENT_MAX 8   /* runtime slots for ventilation units (table rows) */
static struct {
    s32 ventOn, panelShot, panelAlarm, lastAlarm;
    f32 fanAng, fanSpeed;
    /* moving tail of room 93's vertex buffer */
    const u8 *animBuf;             /* buffer the pose was last written to */
    s32 animBad;                   /* someone else changed our vertices: animation off, gun stays stowed */
    s32 animWrites, boundsRefresh;
    CpPose applied; s32 appliedValid;
    s32 seqState, seqTick, seqLogged;
    ALSoundState *hum; s32 humTick;
    /* control_v12 lights */
    s32 tintL, tintTick, lightBad, lightDirty, lightWrites, beaconLogged, tintLogged;
    s32 g3State, g3Tick; PropRecord *g3;
    s32 gunState;
    u32 gunFlagsSet, gunFlags2Set;  /* protection bits we added (restored on ACTIVE) */
    f32 gunHomeY, gunHomeRtY, gunAimdist, gunYaw, gunPitch;
    /* control_v10: roof gun 3D sight (cached a few ticks) */
    s32 sightTick, sightRes, sightLogged, sightLast, sightWhy, sightLogTick;
    f32 sightBx, sightBy, sightBz;
    s32 sightRays, sightStock, sight3d;
    /* control_v11: roof gun shots on the 3D bullet line */
    s32 shotLogged, shotLogTick, shotLastBlock, shots3d, shotsStock;
    /* control_v12: destroyed roof gun (wreck): sags crooked, sparks, smokes */
    s32 wreck, wreckTick, wreckNextSpark, wreckNextSmoke, wreckSparks, wreckSmokes;
    u32 wreckRng; f32 wreckPitch0, wreckK, wreckYaw, wreckPitch;
    /* control_v12: barrel range (pitch limit per yaw) */
    s32 aimClamps, aimClampTick, aimLogTick, rangeRejects, rangeLast, rangeOff;   /* rangeOff: tests only (v11 comparison) */
    f32 shotLastLen;
    /* control_v14 Part A: ventilation units, warnings, air shortage */
    s32 ventLogged, ventTarget, ventLive, ventDead, ventStage, ventFlicker, ventHitsTotal;
    /* control_v23: room 93 ceiling lamp (007 solo): shot out -> the room darkens; glow sprite while lit */
    s32 lampOff, lampTick, lampDim, lampLogged, lampHits, darkGen;
    s_bullet_spark *glow; coord3d glowPos; s32 glowCool, glowSpawns, glowLost, glowYields, glowSkips;
    s32 ventHits[CP_VENT_MAX], ventGone[CP_VENT_MAX];
    s32 airState, airTick, airNext, airDrains, airInSafe, airLogTick;
    const char *msgPend[4]; s32 msgN;
} s_cpRt;
static u8 s_cpShadow[CP_NANIMVTX][16];   /* what we last wrote (host order) */
static u8 s_cpRest[CP_NANIMVTX][16];     /* generated rest vertex, host order (as portControlRoomData serves it) */
static s32 s_cpRestReady;
static void cpSndReset(void);   /* control_v12 sounds */
static void cpLampReset(void);   /* control_v23 (below) */
static void cpRuntimeReset(void) {
    cpSndReset();
    cpLampReset();
    memset(&s_cpRt,0,sizeof s_cpRt);
    s_cpRt.ventOn=1;
}
/* no fabsf/lroundf here: libultra math.h (an implicit float function corrupts
 * the i386 x87 stack, see port_trainpatch.c tpRound) */
static f32 cpAbs(f32 x) { return x<0?-x:x; }
static s16 cpRound(f32 x) { return (s16)(x>=0?(s32)(x+0.5f):-(s32)(-x+0.5f)); }
static s32 cpIs007(void) { return lvlGetSelectedDifficulty()==DIFFICULTY_007; }
static s32 cpBondRoom(void) {
    PropRecord *bp=g_CurrentPlayer?g_CurrentPlayer->prop:NULL;
    return bp && bp->stan ? bp->stan->room : -1;
}
/* Room 93's live vertex buffer, only if it is loaded and really ours. */
static u8 *cpRoom93Vtx(void) {
    s_room_info *ri=&g_BgRoomInfo[CP_ROOM];
    u8 *vb=(u8 *)ri->vertices;
    if(!vb || !ri->model_bin_loaded) return NULL;
    if(ri->usize_point_index_binary!=(s32)sizeof(kCp93Vtx)) return NULL;
    return vb;
}
/* ------------------------------------ control_v23: the room 93 ceiling lamp
 * The lamp (v8 geometry, stock Control linear lamp texture) is a stock light
 * fixture: a bullet on its face runs lightFixtureBreak (chrprop.c) on every
 * difficulty - tube darkened (>>2), glass shards. That stays exactly stock.
 * On 007 with one player, v23 adds what that does to the room:
 *  - lamp lit: a soft glow sprite under it (one bullet-spark slot, only while
 *    Bond is in room 93 or 85; never taken when fewer than CP_GLOW_MIN_FREE are free,
 *    given back when the slots run out)
 *  - shot out: the tube flickers twice and dies (CP_LAMP_FADE_END ticks), room
 *    93's vertex colours (static, moving tail, fans) fall to the "lamp off"
 *    level: the lamp's baked contribution taken out with the generator's own
 *    model (falloff radius, gain, downward emission), times what is left of the
 *    light - more near the blast door, where room 85's light comes in.
 *    Colours are recomputed only when that level changes (cpLightApply key).
 * Emitters keep their colour (panel lamps, hatch warning lens, carriage beacon).
 * The stock darkened-vertex table is honoured in every colour write, so the
 * red alarm light no longer relights a shot-out lamp (v12 bug). */
#define CP_LAMP_R 650.0f          /* = generate.py LIGHT_R (bake falloff radius, authored units) */
#define CP_LAMP_GAIN 0.45f        /* = generate.py LIGHT_GAIN */
#define CP_LAMP_BASE 0.94f        /* = generate.py LIGHT_BASE */
#define CP_LAMP_AMB 0.52f         /* lamp out: light left in the room, far from the door */
#define CP_LAMP_DOOR_AMB 0.20f    /* + up to this at the blast door (room 85 lights the doorway) */
#define CP_LAMP_DOOR_R 260.0f     /* authored: door spill reach */
#define CP_LAMP_MIN 0.30f
#define CP_LAMP_DIM_MAX 256
#define CP_LAMP_FADE_END 40       /* ticks: flicker, flicker, fade out */
/* lamp box around kCpLight (generate.py LAMP_BOX x +-20, z +-6, housing y 288..294; LIGHT y 284) + 2 margin */
#define CP_LAMP_BX 22.0f
#define CP_LAMP_BZ 8.0f
#define CP_LAMP_BY0 (-2.0f)
#define CP_LAMP_BY1 12.0f
#define CP_GLOW_DROP 12.0f        /* authored: glow centre below the light point (clear of the ceiling) */
#define CP_GLOW_HALF 20.0f        /* authored: glow half size (the tube is 40 x 12) */
#define CP_GLOW_RGB 255,246,228   /* fluorescent warm white */
#define CP_GLOW_A 140
#define CP_GLOW_LIFE 120          /* ticks: expires by itself if the keep-alive ever stops */
#define CP_GLOW_MIN_FREE 6        /* bullet-spark slots that must stay free for gunfire */
#define CP_GLOW_COOL 30           /* ticks before trying again after giving the slot back */
extern s32 portLightDarkenedInRoom(s32 room,u8 *mark,s32 n);                 /* lightfixture.c */
extern s32 portBulletSparkFree(void);                                          /* glass2.c */
extern s_bullet_spark *portBulletSparkGlow(coord3d *pos,f32 half,s16 room,u8 r,u8 g,u8 b,u8 a,s16 lifetime);
extern s32 portBulletSparkGlowKeep(s_bullet_spark *s,const coord3d *pos,u8 a);
extern void portBulletSparkGlowRelease(s_bullet_spark *s,const coord3d *pos);
static u8 s_cpDark[CP_ANIM_V0];          /* stock darkened static vertices of room 93 (this write) */
static u8 s_cpLampS[CP_ANIM_V0];         /* lamp-off factor x255 per static vertex */
static u8 s_cpLampA[CP_NANIMVTX];        /* ... per moving vertex (rest position) */
static u8 s_cpLampF;                     /* ... for the fans (between the two centres) */
static s32 s_cpLampReady;                /* tables built for this origin */
static f32 s_cpLampOrg[3];
static struct { const u8 *vb; u32 served; s32 L, dim, panel, darkGen, valid; u16 idx[CP_NPANELVTX+1]; u8 rgb[CP_NPANELVTX+1][3]; } s_cpLk;
static s32 cpLampGate(void) { return cpIs007() && getPlayerCount()==1; }
static f32 cpSat(f32 x) { return x<0.0f?0.0f:(x>1.0f?1.0f:x); }
/* light left at an authored position with the lamp out, 0..1 (1 = as baked) */
static f32 cpLampOffAt(f32 x,f32 y,f32 z) {
    f32 dx=kCpLight[0]-x,dy=kCpLight[1]-y,dz=kCpLight[2]-z,d=sqrtf(dx*dx+dy*dy+dz*dz),fall,em,lit,ex,ez,amb,f;
    if(d<1.0f) d=1.0f;
    fall=cpSat(1.0f-d/CP_LAMP_R); fall*=fall;                 /* generator: sat(1 - d/LIGHT_R)^2 */
    em=cpSat(dy/d*2.0f+0.15f);                                /* generator: the lamp lights downwards only */
    lit=CP_LAMP_GAIN*fall*em;                                 /* the lamp's share of the baked colour */
    ex=x-kCpDoorPos[0]; ez=z-kCpDoorPos[2];
    amb=CP_LAMP_AMB+CP_LAMP_DOOR_AMB*cpSat(1.0f-sqrtf(ex*ex+ez*ez)/CP_LAMP_DOOR_R);
    f=amb*CP_LAMP_BASE/(CP_LAMP_BASE+lit);
    return f<CP_LAMP_MIN?CP_LAMP_MIN:(f>1.0f?1.0f:f);
}
static u8 cpLamp255(f32 f) { s32 v=(s32)(f*255.0f+0.5f); return (u8)(v<0?0:(v>255?255:v)); }
/* one colour byte at lamp-off factor off255 and dim level 0..CP_LAMP_DIM_MAX (dim 0: unchanged) */
static u8 cpLampMul(u8 c,s32 off255,s32 dim) {
    s32 k=255*CP_LAMP_DIM_MAX-(255-off255)*dim;
    return (u8)(((s32)c*k+(255*CP_LAMP_DIM_MAX)/2)/(255*CP_LAMP_DIM_MAX));
}
static s32 cpIsPanelVtx(s32 i) { s32 k; for(k=0;k<CP_NPANELVTX;k++) if(kCpPanelVtx[k].idx==i) return 1; return 0; }
/* per-vertex lamp-off factors, once per room origin (only needed once the lamp is shot) */
static s32 cpLampTables(void) {
    struct coord3d *rp=getRoomPositionByIndex(CP_ROOM);
    s32 i;
    if(!rp) return 0;
    if(s_cpLampReady && s_cpLampOrg[0]==rp->x && s_cpLampOrg[1]==rp->y && s_cpLampOrg[2]==rp->z) return 1;
    for(i=0;i<CP_ANIM_V0;i++) {
        const u8 *v=kCp93Vtx+i*16;
        f32 x=(s16)((v[0]<<8)|v[1])+rp->x,y=(s16)((v[2]<<8)|v[3])+rp->y,z=(s16)((v[4]<<8)|v[5])+rp->z;
        s_cpLampS[i]=cpIsPanelVtx(i)?255:cpLamp255(cpLampOffAt(x,y,z));
    }
    for(i=0;i<CP_NANIMVTX;i++) s_cpLampA[i]=cpLamp255(cpLampOffAt(kCpAnimVtx[i].x+rp->x,kCpAnimVtx[i].y+rp->y,kCpAnimVtx[i].z+rp->z));
    s_cpLampF=cpLamp255(cpLampOffAt((kCpFanCentre[0][0]+kCpFanCentre[1][0])*0.5f+rp->x,(kCpFanCentre[0][1]+kCpFanCentre[1][1])*0.5f+rp->y,
                                    (kCpFanCentre[0][2]+kCpFanCentre[1][2])*0.5f+rp->z));
    s_cpLampOrg[0]=rp->x;s_cpLampOrg[1]=rp->y;s_cpLampOrg[2]=rp->z;s_cpLampReady=1;
    return 1;
}
/* the dim level the colour writers use: 0 unless the tables exist */
static s32 cpLampDimNow(void) { return s_cpRt.lampDim && s_cpLampReady ? s_cpRt.lampDim : 0; }
/** Light factor 0..1 the lamp leaves at an authored position right now (1 = lamp lit or not 007 solo).
 *  For later shading of chrs/props in room 93 (one model for room and actors). */
f32 portControlLampFactor(f32 x,f32 y,f32 z) {
    s32 dim=cpLampDimNow();
    if(!dim) return 1.0f;
    return 1.0f-(1.0f-cpLampOffAt(x,y,z))*(f32)dim/(f32)CP_LAMP_DIM_MAX;
}
/* dying tube: flicker, flicker, fade (dim level per tick since the shot) */
static s32 cpLampDimAt(s32 t) {
    if(t<4) return 200;
    if(t<8) return 60;
    if(t<12) return 230;
    if(t<16) return 150;
    if(t<CP_LAMP_FADE_END) return 150+((CP_LAMP_DIM_MAX-150)*(t-16))/(CP_LAMP_FADE_END-16);
    return CP_LAMP_DIM_MAX;
}
static s32 cpInLampBox(f32 x,f32 y,f32 z) {
    f32 dx=x-kCpLight[0],dy=y-kCpLight[1],dz=z-kCpLight[2];
    return cpAbs(dx)<=CP_LAMP_BX && cpAbs(dz)<=CP_LAMP_BZ && dy>=CP_LAMP_BY0 && dy<=CP_LAMP_BY1;
}
/* the stock code has darkened at least one vertex of the lamp (its face) */
static s32 cpLampBrokenByStock(void) {
    struct coord3d *rp=getRoomPositionByIndex(CP_ROOM);
    s32 i,n=portLightDarkenedInRoom(CP_ROOM,s_cpDark,CP_ANIM_V0);
    if(!n || !rp) return 0;
    for(i=0;i<CP_ANIM_V0;i++) if(s_cpDark[i]) {
        const u8 *v=kCp93Vtx+i*16;
        if(cpInLampBox((s16)((v[0]<<8)|v[1])+rp->x,(s16)((v[2]<<8)|v[3])+rp->y,(s16)((v[4]<<8)|v[5])+rp->z)) return 1;
    }
    return 0;
}
static void cpVentSparks(struct coord3d *pos,s32 room);
/* portControlBgHit: a bullet hit a light texture in room 93 (the stock break already ran) */
static void cpLampHit(struct coord3d *pos,s32 room) {
    f32 s=get_room_data_float2();
    s32 k;
    s_cpRt.darkGen++;   /* the stock table may have changed: colour writers re-read it */
    if(s_cpRt.lampOff) return;
    for(k=0;k<2;k++) { f32 d=k?1.0f:(s>0.0f?s:1.0f); if(cpInLampBox(pos->x/d,pos->y/d,pos->z/d)) break; }   /* world, or authored */
    if(k>=2) return;    /* another light texture (carriage beacon) */
    s_cpRt.lampHits++;
    if(!cpLampBrokenByStock()) { printf("control_v23: room 93 lamp hit, but the stock light table has no dark lamp vertex; room light unchanged\n"); return; }
    if(!cpLampGate()) {
        if(!s_cpRt.lampLogged) printf("control_v23: room 93 lamp shot out (stock: dark tube, glass); not 007 solo: room light unchanged\n");
        s_cpRt.lampLogged=1; return;
    }
    if(!cpLampTables()) { printf("control_v23: room 93 lamp shot out, but room 93 has no origin; room light unchanged\n"); return; }
    s_cpRt.lampOff=1;s_cpRt.lampTick=0;s_cpRt.lampDim=cpLampDimAt(0);
    cpVentSparks(pos,room);
    printf("control_v23: room 93 lamp shot out (007 solo): tube flickers and dies, room 93 darkens (falloff from the lamp, door side brighter)\n");
}
static void cpLampTick(void) {
    s32 d;
    if(!s_cpRt.lampOff) { s_cpRt.lampDim=0; return; }
    if(s_cpRt.lampTick<CP_LAMP_FADE_END) s_cpRt.lampTick+=g_ClockTimer;
    d=cpLampDimAt(s_cpRt.lampTick);
    if(d!=s_cpRt.lampDim) { s_cpRt.lampDim=d; if(d==CP_LAMP_DIM_MAX) printf("control_v23: room 93 lamp out: room at the lamp-off level\n"); }
}
static void cpGlowRelease(void) {
    if(s_cpRt.glow) portBulletSparkGlowRelease(s_cpRt.glow,&s_cpRt.glowPos);
    s_cpRt.glow=NULL;
}
/* glow sprite: only on 007 solo, lamp (still) lit, Bond in room 93 or next door in 85 (no pop at the doorway) */
static void cpGlowTick(void) {
    s32 dim=s_cpRt.lampDim,a=(CP_GLOW_A*(CP_LAMP_DIM_MAX-dim))/CP_LAMP_DIM_MAX,want,fr,r;
    r=cpBondRoom();
    want=s_cpLive && cpLampGate() && a>0 && (r==CP_ROOM || r==CP_SRC);   /* 93, or 85 looking in through the door */
    if(s_cpRt.glowCool>0) { s_cpRt.glowCool-=g_ClockTimer; if(s_cpRt.glowCool<0) s_cpRt.glowCool=0; }
    if(!want) { cpGlowRelease(); return; }
    fr=portBulletSparkFree();
    if(s_cpRt.glow) {
        if(fr==0) { cpGlowRelease(); s_cpRt.glowYields++; s_cpRt.glowCool=CP_GLOW_COOL; return; }   /* gunfire needs the slot */
        if(portBulletSparkGlowKeep(s_cpRt.glow,&s_cpRt.glowPos,(u8)a)) return;
        s_cpRt.glow=NULL; s_cpRt.glowLost++;   /* reset/reused by the game: take a new one below */
    }
    if(s_cpRt.glowCool>0) return;
    if(fr<CP_GLOW_MIN_FREE) { s_cpRt.glowSkips++; return; }
    {
        f32 s=get_room_data_float2(); u8 rgb[3]={CP_GLOW_RGB};
        if(s<=0.0f) return;
        s_cpRt.glowPos.x=kCpLight[0]*s; s_cpRt.glowPos.y=(kCpLight[1]-CP_GLOW_DROP)*s; s_cpRt.glowPos.z=kCpLight[2]*s;
        s_cpRt.glow=portBulletSparkGlow(&s_cpRt.glowPos,CP_GLOW_HALF*s,CP_ROOM,rgb[0],rgb[1],rgb[2],(u8)a,CP_GLOW_LIFE);
        if(s_cpRt.glow && !s_cpRt.glowSpawns++) printf("control_v23: room 93 lamp glow on (007 solo, one spark slot, %d free)\n",fr);
    }
}
static void cpLampReset(void) {
    cpGlowRelease();
    s_cpLk.valid=0;
}
static s32 cpVtxIs(const u8 *v,s32 x,s32 y,s32 z) {
    const s16 *ob=(const s16 *)v; return ob[0]==x && ob[1]==y && ob[2]==z;
}
static void cpRestInit(void) {
    s32 i,k;
    if(s_cpRestReady) return;
    for(i=0;i<CP_NANIMVTX;i++) {
        const u8 *src=kCp93Vtx+kCpAnimVtx[i].idx*16;
        u8 *d=s_cpRest[i];
        for(k=0;k<12;k+=2) { u16 h=(u16)((src[k]<<8)|src[k+1]); memcpy(d+k,&h,2); }
        memcpy(d+12,src+12,4);
    }
    s_cpRestReady=1;
}
static f32 cpSmooth(s32 tick,s32 ph) {
    f32 t=(f32)(tick-kCpSeq[ph][0])/(f32)(kCpSeq[ph][1]-kCpSeq[ph][0]);
    if(t<=0) return 0; if(t>=1) return 1;
    return t*t*(3.0f-2.0f*t);
}
/* hatch/lift pose at a sequence tick (mirrors control_v9/render.py seq) */
/* v12: a leaf's two cylinders at leaf angle phi (deg): the rod-eye pin B
 * swings with the leaf about its hinge; the cylinder turns about its wall
 * pivot A (cos/sin from the rest direction) and the rod slides out by the
 * length change. Mirrors control_v12/generate.py cyl_pose. */
static void cpCylPose(s32 side,f32 phi,f32 out[3]) {
    const f32 *k=kCpCyl[side];
    s32 lg=side?CP_G_LEAF_E:CP_G_LEAF_W;
    f32 hx=kCpAnimPivot[lg][0],hy=kCpAnimPivot[lg][1];
    f32 a=(side?-phi:phi)*(M_PI_F/180.0f),c=cosf(a),s=sinf(a);
    f32 bx=hx+(k[2]-hx)*c-(k[3]-hy)*s,by=hy+(k[2]-hx)*s+(k[3]-hy)*c;
    f32 ux0=(k[2]-k[0])/k[4],uy0=(k[3]-k[1])/k[4];
    f32 dx=bx-k[0],dy=by-k[1],l=sqrtf(dx*dx+dy*dy);
    f32 ux=dx/l,uy=dy/l;
    out[0]=ux0*ux+uy0*uy; out[1]=ux0*uy-uy0*ux; out[2]=l-k[4];
}
static void cpSeqPose(s32 tick,CpPose *P) {
    f32 l;
    P->bolt=CP_BOLT_TRAVEL*cpSmooth(tick,0);
    P->phiE=CP_HATCH_DEG*cpSmooth(tick,1);
    P->phiW=CP_HATCH_DEG*cpSmooth(tick,2);
    l=CP_GUN_DROP*cpSmooth(tick,3);
    P->carr=-(s32)(l+0.5f);
    P->lens=1.0f;
    P->bon=0;P->bc=1.0f;P->bs=0.0f;P->tint=0;P->lamp=0;
    cpCylPose(0,P->phiW,P->cyl[0]); cpCylPose(1,P->phiE,P->cyl[1]);
}
static void cpCurPose(CpPose *P) {
    if(s_cpRt.seqState==CP_SEQ_IDLE || s_cpRt.animBad) { cpSeqPose(0,P); P->tint=s_cpRt.animBad?0:s_cpRt.tintL; P->lamp=s_cpRt.animBad?0:cpLampDimNow(); return; }
    cpSeqPose(s_cpRt.seqTick>CP_SEQ_END?CP_SEQ_END:s_cpRt.seqTick,P);
    P->tint=s_cpRt.tintL;P->lamp=cpLampDimNow();
    /* v12: the carriage beacon turns while the carriage travels */
    if(s_cpRt.seqState==CP_SEQ_RUNNING && s_cpRt.seqTick>=kCpSeq[3][0] && s_cpRt.seqTick<kCpSeq[3][1]) {
        f32 a=(f32)(s_cpRt.seqTick-kCpSeq[3][0])*CP_BEACON_RAD_PER_TICK;
        P->bon=1;P->bc=cosf(a);P->bs=sinf(a);
    }
    /* warning light flashes while the hatch is moving and while the alarm runs */
    if(s_cpRt.seqState==CP_SEQ_RUNNING || alarmIsActive())
        P->lens=((s_cpRt.seqTick/CP_LENS_PERIOD)&1)?0.25f:1.0f;
}
/* v12 red alarm light: integer colour transform of a vertex (exact, so
 * tests can recompute it): R up to +10 %, G -56 %, B -59 % at full level */
static void cpTintRGB(const u8 *in,u8 *out,s32 L) {
    s32 r=in[0]*(320+L)/320,gg=in[1]*(1024-18*L)/1024,b=in[2]*(1024-19*L)/1024;
    out[0]=(u8)(r>255?255:r);out[1]=(u8)gg;out[2]=(u8)b;
}
/* v12 carriage beacon lens vertex: a bright sector sweeps round the lens
 * while the carriage travels; dim amber otherwise (emitter: no alarm tint) */
static void cpBeaconRGB(s32 i,const CpPose *P,u8 *rgb) {
    f32 dx=kCpAnimVtx[i].fx-kCpCarrBeacon[0],dz=(f32)kCpAnimVtx[i].z-kCpCarrBeacon[1],r2=dx*dx+dz*dz,f;
    s32 k;
    if(!P->bon) f=0.15f;
    else if(r2<0.25f) f=0.6f;
    else { f32 d=(dx*P->bc+dz*P->bs)/sqrtf(r2); f=0.2f+0.8f*(d>0?d*d:0.0f); }
    for(k=0;k<3;k++) rgb[k]=(u8)(s_cpRest[i][12+k]*f);
}
/* one moving vertex, posed, into dst (host order) */
static void cpPoseVtx(s32 i,const CpPose *P,u8 *dst) {
    s32 g=kCpAnimVtx[i].grp;
    f32 x=kCpAnimVtx[i].fx,y=kCpAnimVtx[i].fy,c=1,s=0;
    s32 rot=0;
    s16 ob[2];
    memcpy(dst,s_cpRest[i],16);
    if(g==CP_G_BOLTS) x-=P->bolt;
    if(g==CP_G_LEAF_W || g==CP_G_BOLTS) { if(P->phiW!=0) { f32 a=P->phiW*(M_PI_F/180.0f); c=cosf(a);s=sinf(a);rot=1; } }
    else if(g==CP_G_LEAF_E) { if(P->phiE!=0) { f32 a=-P->phiE*(M_PI_F/180.0f); c=cosf(a);s=sinf(a);rot=1; } }
    else if(g>=CP_G_CYL_W_BODY && g<=CP_G_CYL_E_ROD) {
        s32 sd=(g>=CP_G_CYL_E_BODY);
        const f32 *cp=P->cyl[sd],*k=kCpCyl[sd];
        if(g==CP_G_CYL_W_ROD || g==CP_G_CYL_E_ROD) { x+=(k[2]-k[0])/k[4]*cp[2]; y+=(k[3]-k[1])/k[4]*cp[2]; }
        c=cp[0];s=cp[1];rot=1;   /* about A = kCpAnimPivot[g] */
    }
    if(rot) {
        f32 px=kCpAnimPivot[g][0],py=kCpAnimPivot[g][1],dx=x-px,dy=y-py;
        x=px+dx*c-dy*s; y=py+dx*s+dy*c;
    }
    if(g==CP_G_CARRIAGE || g==CP_G_CARR_BEACON) y+=(f32)P->carr;
    else if(g==CP_G_RAM_STAGE2) y+=(f32)P->carr*0.5f;
    ob[0]=cpRound(x);ob[1]=cpRound(y);
    memcpy(dst,ob,4);
    if(g==CP_G_BEACON_LENS) { if(P->lens<1.0f) { s32 k; for(k=12;k<15;k++) dst[k]=(u8)(dst[k]*P->lens); } }
    else if(g==CP_G_CARR_BEACON) cpBeaconRGB(i,P,dst+12);
    else if(P->tint) cpTintRGB(dst+12,dst+12,P->tint);
    if(P->lamp && g!=CP_G_BEACON_LENS && g!=CP_G_CARR_BEACON) { s32 k; for(k=12;k<15;k++) dst[k]=cpLampMul(dst[k],s_cpLampA[i],P->lamp); }   /* v23 */
}
/* After a move, the BG ray test (bullets, sight) must see the parts where
 * they are drawn: re-bound the moving tail's G_VTX batches, as bg.c does. */
static s32 cpBoundsRefresh(const u8 *vb) {
    s_room_info *ri=&g_BgRoomInfo[CP_ROOM];
    Gfx *gdl=(Gfx *)ri->ptr_expanded_mapping_info;
    RoomVtxBatchBounds *b=ri->vtx_batch_bounds;
    s32 i,k,n=0,ox,oy,oz;
    if(!gdl || !b) return 0;   /* not built yet: bg.c builds them from the live vertices */
    ox=(s32)ptr_bgdata_room_fileposition_list[CP_ROOM].pos.x;
    oy=(s32)ptr_bgdata_room_fileposition_list[CP_ROOM].pos.y;
    oz=(s32)ptr_bgdata_room_fileposition_list[CP_ROOM].pos.z;
    for(i=0;i<ri->num_vtx_batch_bounds;i++) {
        Gfx *c=&gdl[b[i].gdlindex];
        u32 first,cnt;
        if((s8)(c->words.w0>>24)!=G_VTX) return -1;
        first=(c->words.w1&0x00ffffffu)/16;cnt=((((c->words.w0>>16)&0xFF)>>4)&0xf)+1;
        if(first+cnt<=CP_ANIM_V0) continue;
        if(first<CP_ANIM_V0 || first+cnt>CP_ANIM_V0+CP_NANIMVTX) return -1;
        for(k=0;k<3;k++) { b[i].min[k]=0x7fff;b[i].max[k]=-0x8000; }
        for(k=0;k<(s32)cnt;k++) {
            const s16 *ob=(const s16 *)(vb+(first+k)*16);
            s32 a;
            for(a=0;a<3;a++) { if(b[i].min[a]>ob[a]) b[i].min[a]=ob[a]; if(b[i].max[a]<ob[a]) b[i].max[a]=ob[a]; }
        }
        for(k=0;k<3;k++) if(b[i].min[k]==b[i].max[k]) b[i].max[k]++;
        b[i].min[0]+=ox;b[i].max[0]+=ox;b[i].min[1]+=oy;b[i].max[1]+=oy;b[i].min[2]+=oz;b[i].max[2]+=oz;
        n++;
    }
    return n;
}
static void cpAnimFail(s32 i,const char *why) {
    if(s_cpRt.animBad) return;
    s_cpRt.animBad=1;
    if(s_cpRt.seqState==CP_SEQ_RUNNING) s_cpRt.seqState=CP_SEQ_IDLE;
    if(s_cpRt.gunState==CP_GUN_DEPLOYING) s_cpRt.gunState=CP_GUN_RETRACTED;
    if(i>=0) printf("control_v9: room 93 %s (vertex %d); hatch animation off, roof gun stays stowed and inactive\n",why,i);
    else printf("control_v9: room 93 %s; hatch animation off, roof gun stays stowed and inactive\n",why);
}
/* Write the current pose into room 93's moving tail. Fail closed: every
 * moving vertex must still be what we (or the loader) put there. */
static void cpAnimApply(void) {
    u8 *vb=cpRoom93Vtx();
    CpPose P;
    s32 i,reload,hatchChanged,nb;
    u8 tmp[16];
    if(!vb || s_cpRt.animBad) return;
    cpRestInit();
    reload=(vb!=s_cpRt.animBuf) || !s_cpRt.appliedValid;
    for(i=0;i<CP_NANIMVTX;i++) {
        const u8 *v=vb+kCpAnimVtx[i].idx*16;
        if(!reload && memcmp(v,s_cpShadow[i],16)==0) continue;
        if(memcmp(v,s_cpRest[i],16)==0) { reload=1; continue; }   /* fresh from the loader */
        cpAnimFail(kCpAnimVtx[i].idx,"moving vertex changed by someone else");return;
    }
    cpCurPose(&P);
    hatchChanged=P.bolt!=s_cpRt.applied.bolt || P.phiW!=s_cpRt.applied.phiW || P.phiE!=s_cpRt.applied.phiE ||
                 P.carr!=s_cpRt.applied.carr || P.lens!=s_cpRt.applied.lens ||
                 P.bon!=s_cpRt.applied.bon || P.bc!=s_cpRt.applied.bc || P.bs!=s_cpRt.applied.bs || P.tint!=s_cpRt.applied.tint ||
                 P.lamp!=s_cpRt.applied.lamp;
    if(!reload && !hatchChanged) return;   /* v13: the fans never write vertices */
    for(i=0;i<CP_NANIMVTX;i++) {
        u8 *v=vb+kCpAnimVtx[i].idx*16;
        cpPoseVtx(i,&P,tmp);
        memcpy(v,tmp,16);memcpy(s_cpShadow[i],tmp,16);
    }
    nb=cpBoundsRefresh(vb);
    if(nb<0 || (nb>0 && nb!=CP_ANIM_NBATCH)) {   /* DL is not our layout: put the rest pose back */
        for(i=0;i<CP_NANIMVTX;i++) memcpy(vb+kCpAnimVtx[i].idx*16,s_cpRest[i],16);
        portRoomCacheRoomFreed(CP_ROOM);
        cpAnimFail(-1,"vertex batch bounds do not match the moving tail");return;
    }
    if(nb) s_cpRt.boundsRefresh++;
    if(reload && s_cpRt.animBuf) printf("control_v9: room 93 reloaded; hatch/lift pose re-applied\n");
    s_cpRt.animBuf=vb;s_cpRt.applied=P;s_cpRt.appliedValid=1;
    s_cpRt.animWrites++;
    portRoomCacheRoomFreed(CP_ROOM);
}
/* ------------------------------------ control_v13: fan matrix tail + room 93 vertex snapshot
 * Room 93's vertex segment (SPSEGMENT_BG_VTX) is pointed at a snapshot slot
 * for every frame that draws the room (bg.c, via portControlVtxSeg):
 *   [0, CP_FAN_VTX_OFF)            copy of the live room vertices (hatch, colours)
 *   [CP_FAN_VTX_OFF, CP_FAN_MTX_OFF) fan vertices (16x units, host order, red alarm tint)
 *   [CP_FAN_MTX_OFF, +256)         4 matrices: fan0 static, fan0 rotor, fan1 static, fan1 rotor
 *   [CP_FAN_TAIL_OFF, +CAP)        copy of the tail DL as texLoadFromGdl converted it
 * The room list ends with G_DL(seg 14 + CP_FAN_TAIL_OFF). With the render
 * thread on (tickhz != 60) frame k is drawn while tick k+1 runs: a ring of
 * CP_SNAP_N slots keyed by the submit count (as port_trainpatch.c's intro
 * snapshots) means a slot is never rewritten while a frame in flight reads
 * it, and the frame's matrices are the ones of the tick that built it.
 * Without the render thread one slot, refreshed for every frame. */
extern s32 portRenderAsyncActive(void);
extern u32 portRenderSubmitCount(void);
#define CP_SNAP_N 4
static u8 *s_cpSnap[CP_SNAP_N];
static u32 s_cpSnapKey[CP_SNAP_N];
static s32 s_cpSnapTint[CP_SNAP_N];
static s32 s_cpSnapOk=-1;             /* -1 not tried, 0 no memory (fans not drawn), 1 ring ready */
static struct { const Gfx *list; s32 size, start, n, ok; } s_cpTail;
static struct { s32 frames, refreshes, tailBad, logged; f32 lastAng[2]; } s_cpFan;
_Static_assert(G_DL==6 && G_MTX==1 && G_VTX==4 && (u8)G_POPMTX==0xbd && (u8)G_ENDDL==0xb8,"F3D opcodes of the fan tail");
_Static_assert(CP_FAN_VTX_OFF==(s32)sizeof(kCp93Vtx) && CP_FAN_MTX_OFF==CP_FAN_VTX_OFF+CP_FAN_NVTX*16 && CP_FAN_TAIL_OFF==CP_FAN_MTX_OFF+256,"fan snapshot layout");
_Static_assert((s32)sizeof(kCpFanVtx)==CP_FAN_NVTX*16 && CP_FAN_SNAP_BYTES<0x1000000,"fan vertex table");
static s32 cpRoundL(f32 x) { return x>=0?(s32)(x+0.5f):-(s32)(-x+0.5f); }
/* guMtxF2L layout exactly as gfx_pc.cpp gfx_sp_matrix reads it (host words) */
static void cpMtxF2L(f32 m[4][4],u32 *w) {
    s32 i,j;
    for(i=0;i<4;i++) for(j=0;j<4;j+=2) {
        s32 a=cpRoundL(m[i][j]*65536.0f),b=cpRoundL(m[i][j+1]*65536.0f);
        w[i*2+j/2]=((u32)a&0xffff0000u)|(((u32)b>>16)&0xffffu);
        w[8+i*2+j/2]=((u32)a<<16)|((u32)b&0xffffu);
    }
}
/* part k: 0/2 = fan 0/1 static, 1/3 = fan 0/1 rotor at deg (row vectors:
 * room-local = tail * (1/K) * Rz(deg) + centre) */
static void cpFanMtx(s32 k,f32 deg,u32 *w) {
    f32 m[4][4],c=1.0f,sn=0.0f,ik=1.0f/(f32)CP_FAN_K;
    const f32 *ct=kCpFanCentre[k>>1];
    if(k&1) { f32 a=deg*(M_PI_F/180.0f); c=cosf(a);sn=sinf(a); }
    memset(m,0,sizeof m);
    m[0][0]=c*ik;  m[0][1]=sn*ik;
    m[1][0]=-sn*ik;m[1][1]=c*ik;
    m[2][2]=ik;
    m[3][0]=ct[0];m[3][1]=ct[1];m[3][2]=ct[2];m[3][3]=1.0f;
    cpMtxF2L(m,w);
}
static void cpFanVtxFill(u8 *dst,s32 L,s32 dim) {   /* fan vertices, host order, red alarm tint level L, v23 lamp dim */
    s32 i,k;
    for(i=0;i<CP_FAN_NVTX;i++) {
        const u8 *src=kCpFanVtx+i*16; u8 *d=dst+i*16;
        for(k=0;k<12;k+=2) { u16 h=(u16)((src[k]<<8)|src[k+1]); memcpy(d+k,&h,2); }
        memcpy(d+12,src+12,4);
        if(L) cpTintRGB(src+12,d+12,L);
        if(dim) for(k=12;k<15;k++) d[k]=cpLampMul(d[k],s_cpLampF,dim);
    }
}
static s32 cpSnapAlloc(void) {
    s32 k;
    if(s_cpSnapOk>=0) return s_cpSnapOk;
    for(k=0;k<CP_SNAP_N;k++) {
        /* portAllocHigh: the renderer dereferences these (port_hostptr.h); kept for the process */
        s_cpSnap[k]=portAllocHigh(CP_FAN_SNAP_BYTES);
        if(!s_cpSnap[k]) { printf("control_v13: no memory for the room 93 snapshots (%d bytes); fans not drawn\n",CP_FAN_SNAP_BYTES);return s_cpSnapOk=0; }
        cpFanVtxFill(s_cpSnap[k]+CP_FAN_VTX_OFF,0,0);s_cpSnapTint[k]=0;s_cpSnapKey[k]=0xffffffffu;
    }
    printf("control_v13: room 93 fan snapshots ready (%d x %d bytes, %d fan triangles in the matrix tail)\n",CP_SNAP_N,CP_FAN_SNAP_BYTES,CP_FAN_TAIL_TRIS);
    return s_cpSnapOk=1;
}
/* Find and check the converted tail: right after the room list's G_ENDDL,
 * which must follow our G_DL. Every vertex load stays in the fan vertex
 * block, the 4 matrices are ours and in order, nothing branches, and it ends
 * with G_ENDDL inside the buffer and the copy capacity. Cached per list. */
static s32 cpFanTailFind(void) {
    s_room_info *ri=&g_BgRoomInfo[CP_ROOM];
    const Gfx *g=(const Gfx *)ri->ptr_expanded_mapping_info;
    s32 n=ri->usize_primary_DL_binary/8,i,j,mtx=0,pop=0;
    if(!g || n<=0) return 0;
    if(g==s_cpTail.list && ri->usize_primary_DL_binary==s_cpTail.size) return s_cpTail.ok;
    s_cpTail.list=g;s_cpTail.size=ri->usize_primary_DL_binary;s_cpTail.ok=0;
    for(i=0;i<n && (u8)(g[i].words.w0>>24)!=0xb8;i++);
    if(i>=n || i<1 || (u8)(g[i-1].words.w0>>24)!=G_DL || g[i-1].words.w1!=0x0e000000u+CP_FAN_TAIL_OFF) goto bad;
    for(j=i+1;j<n;j++) {
        u32 w0=g[j].words.w0,w1=g[j].words.w1; u8 op=(u8)(w0>>24);
        if(op==0xb8) break;
        if(op==G_VTX) {
            u32 cnt=((w0>>20)&15)+1,off=w1&0xffffffu;
            if((w1>>24)!=0x0e || off<CP_FAN_VTX_OFF || off+cnt*16>CP_FAN_MTX_OFF) goto bad;
        } else if(op==G_MTX) {
            if(((w0>>16)&0xff)!=0x04 || w1!=0x0e000000u+CP_FAN_MTX_OFF+mtx*64 || mtx!=pop) goto bad;
            mtx++;
        } else if(op==0xbd) { if(++pop!=mtx) goto bad; }
        else if(op==G_DL) goto bad;
    }
    if(j>=n || mtx!=4 || pop!=4 || (j+1-(i+1))*8>CP_FAN_TAIL_CAP) goto bad;
    s_cpTail.start=i+1;s_cpTail.n=j+1-(i+1);s_cpTail.ok=1;
    return 1;
bad:
    s_cpFan.tailBad++;
    printf("control_v13: room 93 fan tail not found or not ours (list %p, %d bytes); fans not drawn\n",(const void *)g,ri->usize_primary_DL_binary);
    return 0;
}
static void cpSnapRefresh(u8 *slot,s32 k,const void *vtx) {
    s32 L=s_cpRt.lightBad?0:s_cpRt.tintL,dim=s_cpRt.lightBad?0:cpLampDimNow(),key=L|(dim<<8),p;
    memcpy(slot,vtx,CP_FAN_VTX_OFF);
    if(s_cpSnapTint[k]!=key) { cpFanVtxFill(slot+CP_FAN_VTX_OFF,L,dim);s_cpSnapTint[k]=key; }   /* v23: tint and lamp level */
    for(p=0;p<4;p++) cpFanMtx(p,s_cpRt.fanAng+((p>>1)?CP_FAN_PHASE:0.0f),(u32 *)(slot+CP_FAN_MTX_OFF+p*64));
    if(cpFanTailFind()) memcpy(slot+CP_FAN_TAIL_OFF,(const Gfx *)g_BgRoomInfo[CP_ROOM].ptr_expanded_mapping_info+s_cpTail.start,s_cpTail.n*8);
    else { u32 *w=(u32 *)(slot+CP_FAN_TAIL_OFF); w[0]=0xb8000000u;w[1]=0; }   /* G_ENDDL: no fans */
    s_cpFan.lastAng[0]=s_cpRt.fanAng;s_cpFan.lastAng[1]=s_cpRt.fanAng+CP_FAN_PHASE;
    s_cpFan.refreshes++;
}
static void cpFanLevelReset(void) {
    s32 k;
    cpSnapAlloc();
    memset(&s_cpTail,0,sizeof s_cpTail);
    memset(&s_cpFan,0,sizeof s_cpFan);
    for(k=0;k<CP_SNAP_N;k++) s_cpSnapKey[k]=0xffffffffu;
}
/* bg.c: the vertex segment of the room about to be drawn. Room 93's list
 * (ours whenever Control is live) always gets a snapshot slot: its G_DL and
 * tail address segment 14 beyond the room vertices. */
void *portControlVtxSeg(s32 room,void *vtx) {
    s32 k;
    if(room!=CP_ROOM || !s_cpLive || !vtx || s_cpSnapOk!=1) return vtx;
    if(g_BgRoomInfo[CP_ROOM].usize_point_index_binary!=CP_FAN_VTX_OFF) return vtx;   /* not our list (served before) */
    if(portRenderAsyncActive()) {
        u32 fr=portRenderSubmitCount();
        k=(s32)(fr%CP_SNAP_N);
        if(s_cpSnapKey[k]!=fr) { cpSnapRefresh(s_cpSnap[k],k,vtx);s_cpSnapKey[k]=fr; }
    } else { k=0; cpSnapRefresh(s_cpSnap[0],0,vtx);s_cpSnapKey[0]=0xffffffffu; }
    s_cpFan.frames++;
    if(!s_cpFan.logged) { s_cpFan.logged=1; printf("control_v13: fans: 3D duct + 7-blade rotors drawn by matrix (%s)\n",portRenderAsyncActive()?"render thread: snapshot ring":"single snapshot"); }
    return s_cpSnap[k];
}
/* Bullet holes on parts that move would hang in the air: drop them. */
static s32 cpInBox(f32 x,f32 y,f32 z,const f32 *b) {
    return x>=b[0] && x<=b[1] && y>=b[2] && y<=b[3] && z>=b[4] && z<=b[5];
}
static s32 cpInDisc(f32 x,f32 y,f32 z,const f32 *d) {
    f32 dx=x-d[0],dy=y-d[1];
    return z>=d[3] && z<=d[4] && dx*dx+dy*dy<=d[2]*d[2];
}
static s32 cpClearImpacts(s32 shaft,s32 fans) {
    struct coord3d *rp;
    s32 i,k,n=0;
    if(!g_BulletImpactBuffer || !(rp=getRoomPositionByIndex(CP_ROOM))) return 0;
    for(i=0;i<BULLET_IMPACT_BUFFER_LEN;i++) {
        struct BulletImpact *bi=&g_BulletImpactBuffer[i];
        if(bi->room!=CP_ROOM || bi->prop) continue;
        for(k=0;k<4;k++) {
            f32 x=bi->vertex_list[k].v.ob[0]+rp->x,y=bi->vertex_list[k].v.ob[1]+rp->y,z=bi->vertex_list[k].v.ob[2]+rp->z;
            if((shaft && cpInBox(x,y,z,kCpShaftBox)) || (fans && (cpInDisc(x,y,z,kCpFanDisc[0]) || cpInDisc(x,y,z,kCpFanDisc[1])))) break;
        }
        if(k<4) { bi->room=-1;n++; }
    }
    return n;
}
/* v12: red alarm light level. While the alarm runs, room 93 swells red
 * once per 1.2 s (level 55..100 %) with a faint irregular flicker (<= 8 %
 * dips, 12 Hz steps); it fades in and out (CP_TINT_RATE), never strobes. */
static void cpLightTick(void) {
    s32 want=0,d;
    if(alarmIsActive() && !s_cpRt.lightBad && !s_cpRt.animBad) {   /* room data not ours: no light (fades out if on) */
        f32 ph=(f32)(s_cpRt.tintTick%CP_TINT_PERIOD)*(2.0f*M_PI_F/CP_TINT_PERIOD),I;
        u32 h=((u32)(s_cpRt.tintTick/5)+1u)*2654435761u;
        I=0.55f+0.45f*(0.5f-0.5f*cosf(ph));
        if((h>>28)<3u) I-=0.08f;
        want=(s32)(I*CP_TINT_MAX+0.5f);
        s_cpRt.tintTick+=g_ClockTimer;
    } else s_cpRt.tintTick=0;
    d=want-s_cpRt.tintL;
    if(d>CP_TINT_RATE*g_ClockTimer) d=CP_TINT_RATE*g_ClockTimer;
    if(d<-CP_TINT_RATE*g_ClockTimer) d=-CP_TINT_RATE*g_ClockTimer;
    s_cpRt.tintL+=d;
    if(s_cpRt.tintL>0 && !s_cpRt.tintLogged) { s_cpRt.tintLogged=1; printf("control_v12: alarm: room 93 red alarm light on\n"); }
    if(s_cpRt.tintL==0 && s_cpRt.tintLogged) { s_cpRt.tintLogged=0; printf("control_v12: alarm over: room 93 light restored\n"); }
}
/* Colours of room 93's static vertices: the generated colour, panel lamps
 * dark once the ventilation is shot off, then the red alarm light on top.
 * Self-healing after a room reload (which restores the generated colours);
 * only colour bytes are written, and only while every static vertex is still
 * where the generator put it (fail closed: no further colour writes). */
/* v23: our last colour write is still in place (panel lamps + the brightest vertex as witnesses) */
static s32 cpLkIntact(const u8 *vb) {
    s32 j;
    for(j=0;j<=CP_NPANELVTX;j++) if(memcmp(vb+s_cpLk.idx[j]*16+12,s_cpLk.rgb[j],3)) return 0;
    return 1;
}
static void cpLkStore(const u8 *vb,s32 L,s32 dim,s32 panel) {
    s32 j,i,best=-1,bs=-1;
    for(j=0;j<CP_NPANELVTX;j++) s_cpLk.idx[j]=kCpPanelVtx[j].idx;
    for(i=0;i<CP_ANIM_V0;i++) { const u8 *o=kCp93Vtx+i*16; s32 sum=o[12]+o[13]+o[14]; if(sum>bs && !cpIsPanelVtx(i) && !s_cpDark[i]) { bs=sum; best=i; } }
    s_cpLk.idx[CP_NPANELVTX]=(u16)(best<0?0:best);
    for(j=0;j<=CP_NPANELVTX;j++) memcpy(s_cpLk.rgb[j],vb+s_cpLk.idx[j]*16+12,3);
    s_cpLk.vb=vb;s_cpLk.served=s_cpVtxServed;s_cpLk.L=L;s_cpLk.dim=dim;s_cpLk.panel=panel;s_cpLk.darkGen=s_cpRt.darkGen;s_cpLk.valid=1;
}
/* Colours of room 93's static vertices: the generated colour, panel lamps
 * dark once the ventilation is shot off, stock shot-out light vertices dark
 * (v23: as lightfixture.c leaves them), then the red alarm light, then the
 * v23 lamp level (007 solo, lamp shot out). Self-healing after a room reload
 * (which restores the generated colours); only colour bytes are written, and
 * only while every static vertex is still where the generator put it (fail
 * closed: no further colour writes). v23: nothing is recomputed while the
 * inputs (alarm level, lamp level, panel state, stock light table, buffer,
 * reloads) are unchanged and our last write is still in place. */
static void cpLightApply(void) {
    u8 *vb=cpRoom93Vtx();
    s32 i,k,changed=0,L=s_cpRt.tintL,dim,panel,ndark;
    if(!vb || s_cpRt.lightBad) return;
    dim=cpLampDimNow();
    if(L==0 && s_cpRt.ventOn && !s_cpRt.lightDirty && !s_cpRt.ventFlicker && !dim) return;
    panel=!s_cpRt.ventOn || (s_cpRt.ventFlicker>0 && ((s_cpRt.ventFlicker/3)&1));   /* v14: per-hit flicker */
    if(s_cpLk.valid && s_cpLk.vb==vb && s_cpLk.served==s_cpVtxServed && s_cpLk.L==L && s_cpLk.dim==dim && s_cpLk.panel==panel &&
       s_cpLk.darkGen==s_cpRt.darkGen && cpLkIntact(vb)) { s_cpRt.lightDirty=(L!=0 || !s_cpRt.ventOn || s_cpRt.ventFlicker>0 || dim); return; }
    for(i=0;i<CP_ANIM_V0;i++) {
        const u8 *orig=kCp93Vtx+i*16;
        if(!cpVtxIs(vb+i*16,(s16)((orig[0]<<8)|orig[1]),(s16)((orig[2]<<8)|orig[3]),(s16)((orig[4]<<8)|orig[5]))) {
            s_cpRt.lightBad=1;s_cpRt.tintL=0;s_cpLk.valid=0;
            printf("control_v12: room 93 static vertex %d is not ours; alarm light/panel colours off\n",i);
            return;
        }
    }
    ndark=portLightDarkenedInRoom(CP_ROOM,s_cpDark,CP_ANIM_V0);   /* v23: stock shot-out lights stay dark */
    for(i=0;i<CP_ANIM_V0;i++) {
        u8 *v=vb+i*16,want[3];
        const u8 *orig=kCp93Vtx+i*16;
        memcpy(want,orig+12,3);
        if(panel) for(k=0;k<CP_NPANELVTX;k++) if(kCpPanelVtx[k].idx==i) {
            if(orig[12]>40) { want[0]=(u8)(orig[12]*2/5);want[1]=(u8)(orig[13]*2/5);want[2]=(u8)(orig[14]*2/5); }
            break;
        }
        if(ndark && s_cpDark[i]) { want[0]>>=2;want[1]>>=2;want[2]>>=2; }   /* = darken_vertex_in_room */
        if(L) cpTintRGB(want,want,L);
        if(dim && s_cpLampS[i]<255) for(k=0;k<3;k++) want[k]=cpLampMul(want[k],s_cpLampS[i],dim);
        if(memcmp(v+12,want,3)) { memcpy(v+12,want,3);changed=1; }
    }
    s_cpRt.lightDirty=(L!=0 || !s_cpRt.ventOn || s_cpRt.ventFlicker>0 || dim);
    cpLkStore(vb,L,dim,panel);
    if(changed) { s_cpRt.lightWrites++;portRoomCacheRoomFreed(CP_ROOM); }
}
static void cpHumStop(void) {
    if(s_cpRt.hum && sndGetPlayingState(s_cpRt.hum)) sndDeactivate(s_cpRt.hum);
    s_cpRt.hum=NULL;
}
static void cpHumTick(void) {
    coord3d pos;
    f32 s=get_room_data_float2();
    if(!s_cpRt.ventOn || cpBondRoom()!=CP_ROOM || lvlGetControlsLockedFlag()) { cpHumStop(); return; }
    pos.x=kCpUnitCentre[0]*s;pos.y=kCpUnitCentre[1]*s;pos.z=kCpUnitCentre[2]*s;
    if(!s_cpRt.hum || !sndGetPlayingState(s_cpRt.hum)) {   /* (re)start only once the last one ended */
        s_cpRt.hum=NULL;
        sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr,CP_HUM_SFX,(ALSoundState *)&s_cpRt.hum);
        s_cpRt.humTick=0;
    }
    if(s_cpRt.hum && (s_cpRt.humTick++%6)==0) {
        s32 vol=(s32)(sub_GAME_7F053894(&pos,CP_HUM_NEAR,CP_HUM_FAR)*CP_HUM_GAIN);
        sndCreatePostEvent(s_cpRt.hum,AL_SNDP_VOL_EVT,vol);
        portSndApplyPan(s_cpRt.hum,&pos);
    }
}
/* ---- control_v14 Part A: "destroy air ventilation units" (007) ---------
 * Data-driven unit table. Room 93's air handling unit (its control panel,
 * texture 0x173 inside kCpPanelBox) is unit 1; four more units in four new
 * rooms are planned: each is one more kCpVentDef row (room, panel texture,
 * panel box, hits), nothing else changes. A unit counts as live when its
 * room is live (room 93: s_cpLive; a planned unit: its room is in the
 * level's room table). The objective's target is the number of
 * live units (CP_VENT_TARGET_OVERRIDE 0); set the override to 5 once all
 * five exist. Order never matters: the warning stage is a function of
 * destroyed/target only, and the last unit is always the critical stage.
 * On 007 a panel takes CP_VENT_HITS bullet hits (sparks + lamp flicker each);
 * the last hit runs the v8 shutdown (fans spin down, hum off, short alarm,
 * panel lamps dark). Below 007: v8 behaviour (panel hit logged, keeps running).
 * Two minutes after the last unit dies the air runs out: a cough and a small
 * stock gas-style damage (record_damage_kills, armour not used) every 4 s,
 * except while Bond is in the exit lift room (stock exit AI pad 168), during
 * cutscenes/the ending (controls locked, camera not first person), while he
 * is dead, and while the game is paused (no ticks). It ends with the mission.
 * All state lives in s_cpRt: a restart, reload or death resets it with the
 * stage (portControlSetup -> cpRuntimeReset). */
#define CP_VENT_HITS 6                 /* bullet hits per panel (5-6 asked; 6) */
#define CP_VENT_TARGET_OVERRIDE 0      /* 0 = every live unit; 5 = the full plan */
#define CP_VENT_PLANNED 5
#define CP_VENT_FLICKER 18             /* ticks of lamp flicker per hit */
#define CP_AIR_DELAY (120*60)          /* 2 min after the last unit */
#define CP_AIR_WARN_AT (60*60)         /* "one minute of air left" warning */
#define CP_AIR_PERIOD 240              /* 4 s between drains */
#define CP_AIR_DAMAGE 0.05f            /* stock gas: 0.125 per 225 ticks; this: ~80 s from full health */
typedef struct { const char *name; s16 room, texnum, hits; const f32 *box; } CpVentDef;
static const CpVentDef kCpVentDef[]={
    {"room 93 air handling unit",CP_ROOM,0x173,CP_VENT_HITS,kCpPanelBox},
    /* planned (v15+): 4 more units in 4 new rooms, one row each */
};
#define CP_NVENT ((s32)(sizeof kCpVentDef/sizeof kCpVentDef[0]))
_Static_assert(CP_NVENT<=CP_VENT_MAX,"ventilation unit table fits the runtime state");
/* the active table / target override (the offline test installs a 5-unit table here) */
static const CpVentDef *s_cpVent=kCpVentDef;
static s32 s_cpVentN=CP_NVENT, s_cpVentOverride=CP_VENT_TARGET_OVERRIDE;
/* warning texts: [stage][en, de], Latin-1, <= 150 bytes (top text buffer) */
enum { CP_MSG_AIR_WARN=5, CP_MSG_AIR_OUT, CP_MSG_N };
static const char *const kCpVentMsg[CP_MSG_N][2]={
    {"Ventilation unit offline.\nAir circulation reduced.\n",
     "L\374ftungseinheit ausgefallen.\nLuftumw\344lzung verringert.\n"},
    {"Warning: ventilation failing.\nAir quality deteriorating.\n",
     "Warnung: L\374ftung versagt.\nDie Luftqualit\344t l\344sst nach.\n"},
    {"Warning: CO2 levels rising.\nVentilation capacity critical.\n",
     "Warnung: CO2-Werte steigen.\nL\374ftungsleistung kritisch.\n"},
    {"DANGER: ventilation near total failure.\nOxygen supply unstable.\n",
     "GEFAHR: L\374ftung vor dem Totalausfall.\nSauerstoffversorgung instabil.\n"},
    {"CRITICAL: all ventilation offline.\nOxygen levels falling.\n",
     "KRITISCH: gesamte L\374ftung ausgefallen.\nDer Sauerstoffgehalt sinkt.\n"},
    {"Oxygen running low.\nOne minute of breathable air left.\n",
     "Der Sauerstoff wird knapp.\nNur noch eine Minute Atemluft.\n"},
    {"Oxygen depleted!\nGet to the exit lift, 007!\n",
     "Sauerstoff ersch\366pft!\nBegeben Sie sich zum Ausgangslift, 007!\n"},
};
extern s32 portLangCfg(void);
extern s32 display_upper_text_window;
extern s_moving_bullet_spark *bullet_moving_spark_create(coord3d *pos,coord3d *velocity,s32 type,f32 size,f32 floorY,s16 room);   /* glass2.c (non-EU) */
static u32 s_cpFxRng=0x2545f491u;   /* panel sparks: own sequence (the wreck's stays as in v12) */
static f32 cpWreckFracX(void) { u32 x=s_cpFxRng; x^=x<<13;x^=x>>17;x^=x<<5; s_cpFxRng=x?x:1u; return (f32)(x>>8)*(1.0f/16777216.0f); }
extern void record_damage_kills(f32 damage_amount,f32 vectorx,f32 vectorz,s32 playerid,s32 affects_armor);
/* stage 1..5 for d destroyed of t: the last unit always 5 (critical) */
static s32 cpVentStage(s32 d,s32 t) {
    if(d<=0 || t<=0) return 0;
    if(d>=t || t<=1) return 5;
    return 1+((d-1)*4)/(t-1);
}
static void cpMsg(s32 m) {   /* queued: the top text window takes two at a time */
    if(m<0 || m>=CP_MSG_N) return;
    if(s_cpRt.msgN<4) s_cpRt.msgPend[s_cpRt.msgN++]=kCpVentMsg[m][0];
    printf("control_v14: top text %d queued: \"%s\"\n",m,kCpVentMsg[m][0]);
}
static void cpMsgTick(void) {
    s32 m,k;
    while(s_cpRt.msgN>0 && display_upper_text_window<2) {
        const char *en=s_cpRt.msgPend[0];
        for(m=0;m<CP_MSG_N;m++) if(kCpVentMsg[m][0]==en) break;
        hudmsgTopShow((char *)(m<CP_MSG_N?kCpVentMsg[m][portLangCfg()?1:0]:en));
        for(k=1;k<s_cpRt.msgN;k++) s_cpRt.msgPend[k-1]=s_cpRt.msgPend[k];
        s_cpRt.msgN--;
    }
}
/* live: room 93's unit while the room-93 patch is live; a planned unit once its room exists in the level's room table */
static s32 cpVentUnitLive(s32 u) {
    s32 r;
    if(u<0 || u>=s_cpVentN || u>=CP_VENT_MAX) return 0;
    r=s_cpVent[u].room;
    if(r==CP_ROOM) return s_cpLive;
    return s_cpLive && r>0 && r<g_MaxNumRooms && ptr_bgdata_room_fileposition_list && ptr_bgdata_room_fileposition_list[r].pPriMappingBin;
}
static void cpVentInit(void) {
    s32 u;
    if(s_cpRt.ventLogged) return;
    s_cpRt.ventLogged=1;s_cpRt.ventLive=0;
    for(u=0;u<s_cpVentN && u<CP_VENT_MAX;u++) if(cpVentUnitLive(u)) s_cpRt.ventLive++;
    s_cpRt.ventTarget=s_cpVentOverride>0?s_cpVentOverride:s_cpRt.ventLive;
    if(s_cpRt.ventTarget>s_cpRt.ventLive) {
        printf("control_v14: ventilation target %d > %d live units; target set to %d\n",s_cpRt.ventTarget,s_cpRt.ventLive,s_cpRt.ventLive);
        s_cpRt.ventTarget=s_cpRt.ventLive;
    }
    printf("control_v14: ventilation units: %d of %d planned live, objective target %d (%s), %d hits per panel on 007\n",
           s_cpRt.ventLive,CP_VENT_PLANNED,s_cpRt.ventTarget,s_cpVentOverride>0?"override":"= live units",CP_VENT_HITS);
}
/* objective_status.c: our objective's status (1 = handled) */
s32 portControlObjectiveStatus(s32 n,s32 *status) {
    extern struct objective_entry *objective_ptrs[];
    if(!s_cpObjRec || n<0 || n>=OBJECTIVES_MAX || objective_ptrs[n]!=s_cpObjRec || !status) return 0;
    cpVentInit();
    *status=(s_cpRt.ventTarget>0 && s_cpRt.ventDead>=s_cpRt.ventTarget)?OBJECTIVESTATUS_COMPLETE:OBJECTIVESTATUS_INCOMPLETE;
    return 1;
}
/* language.c: the English objective text (Larec.45 is empty in the ROM) */
const char *portControlLang(s32 slot) {
    if(!s_cpObjRec) return NULL;
    if(slot==CP_OBJ_TEXT) return "destroy air ventilation units\n";
    /* control_v16: Natalya's air-out line (Larec.46, empty in the ROM; DE in port_lang_de.c) */
    if(slot==CP_NAT_AIR_TEXT) return "Natalya: James, I can't breathe! I have\n           to get to the lift!\n";
    if(slot==CP_BORIS_AIR_TEXT) return "Boris: Phew, the air's getting thin in\n        here - I'm out of here!\n";
    return NULL;
}
static void cpVentShutdown(void) {   /* the v8 shutdown (unit 1, room 93) */
    s_cpRt.ventOn=0;s_cpRt.panelShot=1;
    cpHumStop();
    if(!alarmIsActive()) {   /* short alarm, never cuts a running one short */
        alarmActivate();
        alarm_timer=CHROBJ_GAS_TIMER-CP_SHORT_ALARM;
        s_cpRt.panelAlarm=1;
    }
    printf("control_v9: control panel shot: ventilation off, %s\n",s_cpRt.panelAlarm?"short alarm (5 s)":"alarm already running");
}
static void cpVentDestroyed(s32 u) {
    s32 st;
    s_cpRt.ventGone[u]=1;s_cpRt.ventDead++;
    if(s_cpVent[u].room==CP_ROOM) cpVentShutdown();
    st=cpVentStage(s_cpRt.ventDead,s_cpRt.ventTarget);
    printf("control_v14: ventilation unit %d (%s) destroyed: %d of %d, warning stage %d\n",u+1,s_cpVent[u].name,s_cpRt.ventDead,s_cpRt.ventTarget,st);
    if(st>0) { s_cpRt.ventStage=st; cpMsg(st-1); }
    if(s_cpRt.ventTarget>0 && s_cpRt.ventDead>=s_cpRt.ventTarget && s_cpRt.airState==0) {
        s_cpRt.airState=1;s_cpRt.airTick=0;
        printf("control_v14: all ventilation units destroyed: air runs out in %d s (safe: exit lift room %d)\n",CP_AIR_DELAY/60,s_cpSafeRoom);
    }
}
static void cpVentSparks(struct coord3d *pos,s32 room) {
    s32 n=3+(s32)(cpWreckFracX()*4.0f),k;
    bullet_spark_create(pos,4,12.0f+cpWreckFracX()*8.0f,room);
    for(k=0;k<n;k++) {
        coord3d v; f32 a=cpWreckFracX()*2.0f*M_PI_F,h=0.8f+cpWreckFracX()*2.0f;
        v.x=cosf(a)*h;v.z=sinf(a)*h;v.y=0.5f+cpWreckFracX()*2.0f;
        bullet_moving_spark_create(pos,&v,3,3.0f+cpWreckFracX()*4.0f,0.0f,room);
    }
}
/* chrprop.c: a bullet hit BG geometry (same place as portTrainBgHit). */
void portControlBgHit(struct coord3d *pos,s32 texnum,s32 room) {
    f32 s=get_room_data_float2();
    s32 k,u;
    if(!s_cpLive || !s_cpLevel || !pos) return;
    if(room==CP_ROOM && check_if_imageID_is_light(texnum)) cpLampHit(pos,room);   /* v23: the ceiling lamp */
    for(u=0;u<s_cpVentN && u<CP_VENT_MAX;u++) {
        const f32 *b=s_cpVent[u].box;
        if(room!=s_cpVent[u].room || texnum!=s_cpVent[u].texnum) continue;
        for(k=0;k<2;k++) {   /* BG hit positions are pad/world space; also accept authored */
            f32 d=k?1.0f:s, x=pos->x/d, y=pos->y/d, z=pos->z/d;
            if(x>=b[0] && x<=b[1] && y>=b[2] && y<=b[3] && z>=b[4] && z<=b[5]) break;
        }
        if(k<2) break;
    }
    if(u>=s_cpVentN || u>=CP_VENT_MAX || !cpVentUnitLive(u)) return;
    if(!cpIs007()) {
        if(!s_cpRt.panelShot) printf("control_v9: control panel hit (not 007: ventilation keeps running)\n");
        s_cpRt.panelShot=1;return;
    }
    cpVentInit();
    if(s_cpRt.ventGone[u]) return;
    s_cpRt.ventHits[u]++;s_cpRt.ventHitsTotal++;
    cpVentSparks(pos,room);
    s_cpRt.ventFlicker=CP_VENT_FLICKER;
    printf("control_v14: ventilation unit %d panel hit %d/%d\n",u+1,s_cpRt.ventHits[u],s_cpVent[u].hits);
    if(s_cpRt.ventHits[u]>=s_cpVent[u].hits) cpVentDestroyed(u);
    cpLightApply();
}
static s32 cpBondCanBreatheHere(void) {
    return s_cpSafeRoom>=0 && cpBondRoom()==s_cpSafeRoom;
}
static void cpAirStep(void) {
    s32 safe,blocked;
    if(s_cpRt.ventFlicker>0) { s_cpRt.ventFlicker-=g_ClockTimer; if(s_cpRt.ventFlicker<0) s_cpRt.ventFlicker=0; }
    if(s_cpRt.airState==0 || s_cpRt.airState==4) return;
    if(!g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    if(s_cpObjRec==NULL || !cpIs007()) { s_cpRt.airState=4; return; }
    s_cpRt.airTick+=g_ClockTimer;
    if(s_cpRt.airState==1 && s_cpRt.airTick>=CP_AIR_DELAY-CP_AIR_WARN_AT) { s_cpRt.airState=2; cpMsg(CP_MSG_AIR_WARN); }
    if(s_cpRt.airState==2 && s_cpRt.airTick>=CP_AIR_DELAY) {
        s_cpRt.airState=3;s_cpRt.airNext=s_cpRt.airTick;cpMsg(CP_MSG_AIR_OUT);
        printf("control_v14: air shortage: Bond loses health every %d s outside the exit lift room %d\n",CP_AIR_PERIOD/60,s_cpSafeRoom);
    }
    if(s_cpRt.airState!=3) return;
    safe=cpBondCanBreatheHere();
    blocked=g_CurrentPlayer->bonddead || lvlGetControlsLockedFlag() || g_CameraMode!=CAMERAMODE_FP;
    if(safe!=s_cpRt.airInSafe) {
        s_cpRt.airInSafe=safe;
        printf("control_v14: air shortage %s (Bond in room %d)\n",safe?"paused: exit lift room":"resumed",cpBondRoom());
    }
    if(safe || blocked) { if(s_cpRt.airNext<s_cpRt.airTick) s_cpRt.airNext=s_cpRt.airTick+CP_AIR_PERIOD; return; }
    if(s_cpRt.airTick>=s_cpRt.airNext) {
        s_cpRt.airNext=s_cpRt.airTick+CP_AIR_PERIOD;
        sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr,COUGH_SFX,NULL);
        record_damage_kills(CP_AIR_DAMAGE,0.0f,0.0f,-1,0);
        s_cpRt.airDrains++;
        if(s_cpRt.airDrains==1 || g_GlobalTimer-s_cpRt.airLogTick>=600 || g_GlobalTimer<s_cpRt.airLogTick) {
            s_cpRt.airLogTick=g_GlobalTimer;
            printf("control_v14: air shortage: Bond coughs, -%.3f health (drain %d)\n",CP_AIR_DAMAGE,s_cpRt.airDrains);
        }
    }
}
static void cpAirTick(void) { cpAirStep(); cpMsgTick(); }   /* texts queued this tick show this tick */

static void cpG3Tick(void) {
    PadRecord *sp=&g_CurrentSetup.pads[CP_PAD_G3SPAWN],*tp=&g_CurrentSetup.pads[CP_PAD_G3TARGET];
    ChrRecord *chr;
    if(!cpIs007() || s_cpRt.g3State==CP_G3_DONE) return;
    if(s_cpRt.g3State==CP_G3_IDLE) {
        PropRecord *bp=g_CurrentPlayer->prop;
        PropRecord *np;
        f32 dx,dz;
        if(!alarmIsActive()) return;
        if(!sp->plink || strcmp(sp->plink,kCpPadNames[5]) || !sp->stan || sp->stan->room!=CP_SRC ||
           !tp->plink || strcmp(tp->plink,kCpPadNames[6]) || !tp->stan || tp->stan->room!=CP_ROOM || !s_cpDoorRec) {
            printf("control_v9: third guard pads/door missing; no reinforcement\n");s_cpRt.g3State=CP_G3_DONE;return;
        }
        dx=bp->pos.x-sp->pos.x;dz=bp->pos.z-sp->pos.z;
        if(cpBondRoom()==CP_SRC && dx*dx+dz*dz<400.0f*400.0f) return;   /* never pop in next to Bond */
        np=chrSpawnAtPad(NULL,s_cpG3Tpl.body,s_cpG3Tpl.head,CP_PAD_G3SPAWN,(AIListRecord *)ailistFindById(s_cpG3Tpl.ailist),0);
        if(!np || !np->chr) {
            if((s_cpRt.g3Tick++%120)==0) printf("control_v9: third guard spawn refused (no chr slot/space); retrying\n");
            return;
        }
        chr=np->chr;
        chr->hearingscale=s_cpG3Tpl.hearing;chr->visionrange=s_cpG3Tpl.vision;
        chr->padpreset1=-1;chr->chrpreset1=-1;
        if(!chrGiveWeapon(chr,PROP_CHRMP5K,ITEM_MP5K,0)) printf("control_v9: third guard: MP5K not given\n");
        s_cpRt.g3=np;s_cpRt.g3State=CP_G3_WAITDOOR;s_cpRt.g3Tick=0;
        if(s_cpDoorRec->prop && s_cpDoorRec->frac<s_cpDoorRec->maxFrac*0.5f) doorActivate(s_cpDoorRec,DOORSTATE_OPENING);
        printf("control_v9: alarm: third guard (chr %d) spawned on pad %d in room 85, blast door opening\n",chr->chrnum,CP_PAD_G3SPAWN);
        return;
    }
    if(!s_cpRt.g3 || s_cpRt.g3->type!=PROP_TYPE_CHR || !(chr=s_cpRt.g3->chr) || !chrIsNotDeadOrShot(chr)) {
        s_cpRt.g3State=CP_G3_DONE;return;
    }
    if(s_cpRt.g3State==CP_G3_WAITDOOR) {
        s_cpRt.g3Tick+=g_ClockTimer;
        if(s_cpDoorRec->frac<s_cpDoorRec->maxFrac*0.8f && s_cpRt.g3Tick<CP_G3_DOOR_TIMEOUT) return;
        if(!chrHasStoppedOrPatroling(chr)) { s_cpRt.g3State=CP_G3_DONE; return; }   /* already reacting on his own */
        sub_GAME_7F024CF8(chr,&tp->pos);
        s_cpRt.g3State=CP_G3_DONE;
        printf("control_v9: third guard runs through the blast door into room 93\n");
    }
}
/* Roof gun: stowed on the lift above the bolted hatch, protected and inactive,
 * until an alarm runs the hatch sequence; it rides the carriage down and
 * only becomes active (and hittable) once the lift is fully down. */
static void cpGunPose(AutogunRecord *g,f32 off) {
    PropRecord *pr=g->prop;
    pr->pos.y=s_cpRt.gunHomeY+off;
    g->runtime_pos.y=s_cpRt.gunHomeRtY+off;
    if(g->ptr_allocated_collisiondata_block) chrobjCollisionRelated((ObjectRecord *)g);
}
static void cpGunHold(AutogunRecord *g) {
    g->aimdist=-1.0f;g->is_active=0;g->unkB8=-1;g->unkBC=-1;
    g->rot_related=g->unk90=CP_GUN_RETRACT_YAW;g->unk94=0;
    g->unk98=g->unk9C=0.0f;g->unkA0=0;
}
static void cpGunProtect(AutogunRecord *g) {
    ObjectRecord *o=(ObjectRecord *)g;
    o->flags|=s_cpRt.gunFlagsSet;o->flags2|=s_cpRt.gunFlags2Set;
}
static void cpGunTick(void) {
    AutogunRecord *g=s_cpGunRec;
    f32 s=get_room_data_float2();
    CpPose P;
    if(s_cpRt.gunState==CP_GUN_ACTIVE || s_cpRt.gunState<0) return;
    if(!g || !g->prop || g->prop->obj!=(ObjectRecord *)g || g->type!=PROPDEF_AUTOGUN) {
        if(s_cpRt.gunState==CP_GUN_OFF && g) { printf("control_v9: roof gun prop missing; stays as placed\n"); }
        s_cpRt.gunState=-1;return;
    }
    if(s_cpRt.gunState==CP_GUN_OFF) {   /* first tick of the stage: stow it on the lift */
        ObjectRecord *o=(ObjectRecord *)g;
        s_cpRt.gunHomeY=g->prop->pos.y;s_cpRt.gunHomeRtY=g->runtime_pos.y;
        s_cpRt.gunAimdist=g->aimdist;s_cpRt.gunYaw=g->rot_related;s_cpRt.gunPitch=g->unk98;
        s_cpRt.gunFlagsSet=PROPFLAG_INVINCIBLE&~o->flags;s_cpRt.gunFlags2Set=PROPFLAG2_SHOOTTHROUGH&~o->flags2;
        cpGunProtect(g);cpGunHold(g);cpGunPose(g,CP_GUN_DROP*s);
        s_cpRt.gunState=CP_GUN_RETRACTED;
        printf("control_v9: roof gun stowed %.1f units up on its lift; hatch closed and bolted (inactive, cannot be hit until an alarm)\n",CP_GUN_DROP*s);
        return;
    }
    cpGunHold(g);cpGunProtect(g);
    if(s_cpRt.animBad) { s_cpRt.gunState=CP_GUN_RETRACTED;cpGunPose(g,CP_GUN_DROP*s); return; }   /* fail closed: stays up, behind the hatch */
    if(s_cpRt.gunState==CP_GUN_RETRACTED) {
        if(s_cpRt.seqState==CP_SEQ_IDLE) return;
        s_cpRt.gunState=CP_GUN_DEPLOYING;
    }
    cpCurPose(&P);
    cpGunPose(g,(f32)(CP_GUN_DROP+P.carr)*s);   /* rides the carriage, same rounding */
    if(s_cpRt.seqState==CP_SEQ_DONE) {
        ObjectRecord *o=(ObjectRecord *)g;
        cpGunPose(g,0.0f);
        o->flags&=~s_cpRt.gunFlagsSet;o->flags2&=~s_cpRt.gunFlags2Set;
        g->aimdist=s_cpRt.gunAimdist;g->rot_related=s_cpRt.gunYaw;g->unk98=s_cpRt.gunPitch;
        o->flags|=PROPFLAG_INMOTION;   /* control_v10: all-round awareness from now on (stock latch, set at once) */
        s_cpRt.gunState=CP_GUN_ACTIVE;s_cpRt.sightTick=-1000;
        printf("control_v9: roof gun in position, active (lift down, hatch open; cleared %d bullet marks)\n",cpClearImpacts(1,0));
        printf("control_v10: roof gun 360 deg awareness on (still needs a clear line of sight)\n");
        {s32 i,n=0,im=0; for(i=0;i<360;i++) { if(kCpGunPitchMax[i]<0.4999f) n++; if(kCpGunPitchMax[i]<kCpGunPitchMax[im]) im=i; }
         printf("control_v12: roof gun barrel range on (%d of 360 deg of yaw limited, strictest pitch %.2f rad at %d deg)\n",n,kCpGunPitchMax[im],im);}
    }
}
/* ---- control_v12: barrel range ------------------------------------------
 * From its place right under the hatch, 42-52 units from the north and east
 * walls, the stock gun could aim its barrel into them (and, pitched far down,
 * lift its body into the wall behind). kCpGunPitchMax (generated + proven
 * offline, generate.py check 8 / reach.py) gives per degree of yaw the highest
 * pitch at which the gun, and every pitch below it down to straight down, keeps
 * clear of walls, shaft, hatch mechanism and carriage. For OUR gun only, once
 * active: the drawn pitch is clamped to it every tick (portControlGunAim,
 * after the stock turn), and a Bond the barrel cannot reach is not "seen"
 * (portControlGunSight), so sight, aim and v11 shot line stay one line.
 * Pitch convention: stock keeps angles in [0, 2pi) (down = 2pi - x); the
 * limit is compared in (-pi, pi]. */
static f32 cpWrapPi(f32 a) {
    if(!(a==a) || a>1000.0f || a<-1000.0f) return 0.0f;
    while(a>M_PI_F) a-=M_TAU_F;
    while(a<=-M_PI_F) a+=M_TAU_F;
    return a;
}
static f32 cpStockAngle(f32 a) { a=cpWrapPi(a); return a<0.0f?a+M_TAU_F:a; }   /* back to [0, 2pi) */
/* whole degree of a yaw, 0..359; -1 = not a usable angle */
static s32 cpYawDeg(f32 yaw) {
    f32 d; s32 i;
    if(!(yaw==yaw) || yaw>1000.0f || yaw<-1000.0f) return -1;
    d=yaw*(180.0f/M_PI_F);
    while(d<0.0f) d+=360.0f;
    while(d>=360.0f) d-=360.0f;
    i=(s32)d; return (i<0 || i>359)?0:i;
}
static f32 cpTabMin(const f32 *t) { f32 a=t[0]; s32 i; for(i=1;i<360;i++) if(t[i]<a) a=t[i]; return a; }
static f32 cpGunPitchLimit(f32 yaw) {
    s32 i=cpYawDeg(yaw); f32 a,b;
    if(i<0) return cpTabMin(kCpGunPitchMax);
    a=kCpGunPitchMax[i];b=kCpGunPitchMax[i==359?0:i+1];
    return a<b?a:b;
}
/* the destroyed gun's droop for this yaw (<= the limit, its sag proven clear) */
static f32 cpWreckDroop(f32 yaw) { s32 i=cpYawDeg(yaw); return i<0?cpTabMin(kCpWreckDroop):kCpWreckDroop[i]; }
static s32 cpRangeLive(ObjectRecord *obj) {
    return s_cpLive && s_cpGunRec && obj==(ObjectRecord *)s_cpGunRec && lvlGetCurrentStageToLoad()==LEVELID_CONTROL &&
           s_cpRt.gunState==CP_GUN_ACTIVE && !s_cpRt.animBad && !s_cpRt.wreck && !s_cpRt.rangeOff;
}
void portControlGunAim(struct ObjectRecord *obj) {
    AutogunRecord *g; f32 p,lim;
    {s32 k=cpSenFind(obj); if(k>=0) { if(cpSenRange(k)) cpSenAim(k); return; }}   /* v14: stock roof guns */
    if(!obj || !cpRangeLive(obj)) return;
    g=s_cpGunRec; lim=cpGunPitchLimit(g->unk90); p=cpWrapPi(g->unk9C);
    if(p<=lim) return;
    g->unk9C=cpStockAngle(lim);
    if(g->unkA0>0.0f) g->unkA0=0.0f;   /* no push into the limit */
    s_cpRt.aimClamps++;
    if((g_GlobalTimer-s_cpRt.aimClampTick>30 || g_GlobalTimer<s_cpRt.aimClampTick) &&
       (g_GlobalTimer-s_cpRt.aimLogTick>=120 || g_GlobalTimer<s_cpRt.aimLogTick)) {
        s_cpRt.aimLogTick=g_GlobalTimer;
        printf("control_v12: roof gun barrel held clear of the wall (yaw %d deg: pitch limit %.2f rad)\n",(s32)(cpStockAngle(g->unk90)*(180.0f/M_PI_F)),lim);
    }
    s_cpRt.aimClampTick=g_GlobalTimer;
}
/* ---- control_v12: destroyed roof gun ------------------------------------
 * Stock destruction stays as it is (explosion, deform; the record has no
 * RENDERPOSTBG flag so objFall never drops it). On top, for OUR gun only:
 * PROPFLAG2_NOFALL (it can never fall off the carriage), the barrel settles to
 * a fixed droop, then the turret sags crooked on its torn mount (critically
 * damped, no bounce: nose 17 deg down, rolled 8 deg; clearance to carriage,
 * beacon, hatch and cylinders proven offline for every yaw), and the wreck
 * sparks (stock moving bullet sparks + a flash) and smokes (stock smoke 2) at
 * the mount, often at first, then now and then for the rest of the level.
 * Bullet marks on the gun are stock prop impacts on its model nodes: they
 * follow the tilted nodes. */
#define CP_WRECK_PITCH (-0.35f)      /* barrel droop the dead gun settles to (rad, negative = down); lower where the
                                        barrel range / the sag need it (kCpWreckDroop, generated) */
#define CP_WRECK_PITCH_TICKS 12      /* pitch settles first ... */
#define CP_WRECK_TAU 6.0f            /* ... then the sag: k = 1-(1+t/tau)e^(-t/tau), <= 1, no overshoot */
#define CP_WRECK_NOSE 0.30f          /* rad */
#define CP_WRECK_ROLL 0.14f          /* rad */
#define CP_WRECK_BUSY 1200           /* first 20 s: sparks every 0.3-1.5 s, smoke every 2.5 s */
#define CP_WRECK_JOINT_DY 10.0f      /* authored units under the pad: the torn turret mount */
/* e^-u for 0 <= u <= 30 without expf (the game's math.h does not declare it
 * here; an implicit declaration would break the x87 stack): (e^-(u/64))^64 */
static f32 cpExpNeg(f32 u) {
    f32 x=u*(1.0f/64.0f),e=1.0f-x*(1.0f-x*(0.5f-x*(1.0f/6.0f-x*(1.0f/24.0f-x*(1.0f/120.0f-x*(1.0f/720.0f))))));
    s32 i; for(i=0;i<6;i++) e*=e; return e;
}
static u32 cpWreckRand(void) { u32 x=s_cpRt.wreckRng; x^=x<<13;x^=x>>17;x^=x<<5; s_cpRt.wreckRng=x; return x; }
static f32 cpWreckFrac(void) { return (f32)(cpWreckRand()>>8)*(1.0f/16777216.0f); }
static s32 cpWreckIsOurs(ObjectRecord *o) {
    return s_cpLive && s_cpRt.wreck && s_cpGunRec && o==(ObjectRecord *)s_cpGunRec;
}
/* nose-down about the horizontal axis across the barrel, then roll about the level
 * barrel line, applied to the 3 basis rows of a row-vector matrix (world frame) */
static void cpGunTiltMtx(f32 yaw,f32 k,Mtxf *m) {
    f32 f[3],a[3],t;
    s32 r,ax;
    f[0]=sinf(yaw);f[1]=0;f[2]=cosf(yaw);a[0]=f[2];a[1]=0;a[2]=-f[0];
    for(ax=0;ax<2;ax++) {
        const f32 *u=ax?f:a; f32 c,s;
        t=(ax?CP_WRECK_ROLL:CP_WRECK_NOSE)*k; c=cosf(t);s=sinf(t);
        for(r=0;r<3;r++) {
            f32 *v=m->m[r],d=u[0]*v[0]+u[1]*v[1]+u[2]*v[2],x0,x1,x2;
            x0=u[1]*v[2]-u[2]*v[1];x1=u[2]*v[0]-u[0]*v[2];x2=u[0]*v[1]-u[1]*v[0];
            v[0]=v[0]*c+x0*s+u[0]*d*(1-c);v[1]=v[1]*c+x1*s+u[1]*d*(1-c);v[2]=v[2]*c+x2*s+u[2]*d*(1-c);
        }
    }
}
void portControlGunTilt(struct ObjectRecord *obj,void *yawNode) {
    if(obj && yawNode && cpSenTilt(obj,yawNode)) return;   /* v14: stock roof gun wrecks */
    if(!obj || !yawNode || !cpWreckIsOurs(obj) || s_cpRt.wreckK<=0) return;
    cpGunTiltMtx(s_cpRt.wreckYaw,s_cpRt.wreckK,yawNode);
}
static void cpWreckTick(void) {
    AutogunRecord *g=s_cpGunRec;
    ObjectRecord *o=(ObjectRecord *)g;
    PropRecord *pr;
    f32 s=get_room_data_float2();
    s32 t,busy,seen;
    coord3d j;
    if(s_cpRt.gunState!=CP_GUN_ACTIVE || !g || !(pr=g->prop) || pr->obj!=o) return;
    if(!s_cpRt.wreck) {
        if(!(((PropDefHeaderRecord *)o)->state & PROPSTATE_DESTROYED)) return;
        s_cpRt.wreck=1;s_cpRt.wreckTick=0;s_cpRt.wreckK=0;
        s_cpRt.wreckYaw=g->unk90;s_cpRt.wreckPitch0=cpWrapPi(g->unk9C);   /* stock [0,2pi) -> (-pi,pi]: blend the short way */
        {f32 lim=cpGunPitchLimit(g->unk90);   /* v12 point 5: droop never above the barrel range */
         if(s_cpRt.wreckPitch0>lim) s_cpRt.wreckPitch0=lim;
         s_cpRt.wreckPitch=cpWreckDroop(g->unk90);}
        s_cpRt.wreckRng=0x9e3779b9u^(u32)g_GlobalTimer;if(!s_cpRt.wreckRng) s_cpRt.wreckRng=1;
        s_cpRt.wreckNextSpark=0;s_cpRt.wreckNextSmoke=8;s_cpRt.wreckSparks=s_cpRt.wreckSmokes=0;
        o->flags2|=PROPFLAG2_NOFALL;
        printf("control_v12: roof gun destroyed: hangs crooked on the carriage, sparks and smoke (yaw %.2f, pitch %.2f -> %.2f)\n",g->unk90,s_cpRt.wreckPitch0,s_cpRt.wreckPitch);
    }
    s_cpRt.wreckTick+=g_ClockTimer;t=s_cpRt.wreckTick;
    o->flags2|=PROPFLAG2_NOFALL;
    /* pose: pitch settles, then the sag (the stock code no longer turns a dead gun) */
    if(t<CP_WRECK_PITCH_TICKS) g->unk9C=cpStockAngle(s_cpRt.wreckPitch0+(s_cpRt.wreckPitch-s_cpRt.wreckPitch0)*(f32)t/CP_WRECK_PITCH_TICKS);
    else {
        f32 u=(f32)(t-CP_WRECK_PITCH_TICKS)/CP_WRECK_TAU;
        g->unk9C=cpStockAngle(s_cpRt.wreckPitch);
        s_cpRt.wreckK=u>30.0f?1.0f:1.0f-(1.0f+u)*cpExpNeg(u);
    }
    g->unk90=s_cpRt.wreckYaw;g->unkA0=0;g->unk94=0;
    /* effects at the torn mount, only while room 93 can be seen */
    seen=g_BgRoomInfo[CP_ROOM].room_rendered || g_BgRoomInfo[CP_ROOM].room_neighbor_to_rendered;
    busy=t<CP_WRECK_BUSY;
    j.x=pr->pos.x;j.y=pr->pos.y-CP_WRECK_JOINT_DY*s;j.z=pr->pos.z;
    if(t>=s_cpRt.wreckNextSpark) {
        s32 n=4+(s32)(cpWreckFrac()*4.0f),k;
        if(seen) {
            bullet_spark_create(&j,4,16.0f+cpWreckFrac()*10.0f,CP_ROOM);   /* flash */
            for(k=0;k<n;k++) {
                coord3d v; f32 a=cpWreckFrac()*2.0f*M_PI_F,h=1.0f+cpWreckFrac()*2.5f;
                v.x=cosf(a)*h;v.z=sinf(a)*h;v.y=-0.5f+cpWreckFrac()*2.5f;
                bullet_moving_spark_create(&j,&v,3,4.0f+cpWreckFrac()*5.0f,0.0f,CP_ROOM);
            }
            s_cpRt.wreckSparks++;
        }
        s_cpRt.wreckNextSpark=t+(busy?18+(s32)(cpWreckFrac()*72.0f):120+(s32)(cpWreckFrac()*240.0f));
    }
    if(t>=s_cpRt.wreckNextSmoke) {
        coord3d sp=j; sp.y-=2.0f*s;
        if(seen && pr->stan) { explosionCreateSmoke(&sp,pr->stan,2,pr->rooms,0); s_cpRt.wreckSmokes++; }
        s_cpRt.wreckNextSmoke=t+(busy?150:300);
    }
}
/* ---- control_v10: the roof gun's own 3D sight line ----------------------
 * Stock autoguns only "see" along the floor: a stan walk from the gun's
 * floor tile to Bond's, at the gun's height. From the ceiling of room 93
 * that walk misses most of the floor under the gun. For OUR record only
 * (s_cpGunRec, the live roof gun of room 93, once active) a failed stock test
 * gets a second chance: a real ray from the gun's head to Bond's chest
 * through the level's triangles (bg.c bullet test, rooms 93 and 85 only)
 * plus the same object/door/guard blocking the stock test uses (CDTYPE 0x1B,
 * here in 3D: the ray's height at the crossing must miss the prop's height
 * span). Bond must stand in room 93, or in room 85 with the blast door open
 * and the ray passing through its doorway. Anything unexpected = stock. */
#define CP_SIGHT_CDTYPES 0x1B   /* = the stock autogun test: objects, doors, chrs, path blockers */
#define CP_SIGHT_EYE_DY 8.0f    /* authored units below the pad: the gun's pitch pivot */
#define CP_SIGHT_CHEST_DY 20.0f /* world units below Bond's eye: where the stock gun aims */
#define CP_SIGHT_TICKS 4        /* recompute at most every 4 ticks unless Bond moved */
#define CP_SIGHT_MOVE 6.0f      /* world units of Bond movement that force a recompute */
enum { CP_SW_OK, CP_SW_ROOM, CP_SW_DOOR, CP_SW_PORTAL, CP_SW_UNLOADED, CP_SW_BG, CP_SW_PROP, CP_SW_UP, CP_SW_FAR };
static const char *const kCpSightWhy[]={"clear","Bond outside room 93/85","blast door closed","not through the doorway","rooms not loaded","level geometry","object/door/guard","above the gun","beyond aim distance"};
extern f32 room_data_float1;
static s32 cpRoomRayReady(s32 r) {
    s_room_info *ri=&g_BgRoomInfo[r];
    return ri->vertices && ri->model_bin_loaded && ri->vtx_batch_bounds && ri->num_vtx_batch_bounds>0 && ri->ptr_expanded_mapping_info;
}
/* nearest BG hit along from->to in room r closer than the segment end (bg.c returns the nearest along the infinite ray) */
static s32 cpBgBlocks(coord3d *from,coord3d *to,s32 r) {
    HitThing hit; f32 sc=room_data_float1,dx,dy,dz,hx,hy,hz,seg,d;
    memset(&hit,0,sizeof hit);
    if(!bgTestBulletHitBackground(from,to,r,&hit)) return 0;
    dx=(to->x-from->x)*sc;dy=(to->y-from->y)*sc;dz=(to->z-from->z)*sc;
    hx=hit.hitpos.x-from->x*sc;hy=hit.hitpos.y-from->y*sc;hz=hit.hitpos.z-from->z*sc;
    seg=dx*dx+dy*dy+dz*dz;d=hx*hx+hy*hy+hz*hz;
    if(hx*dx+hy*dy+hz*dz<0) return 0;            /* behind the eye (not reported by bg.c, belt and braces) */
    return d<seg*0.995f;                          /* the chest point itself is not a wall */
}
/* the ray crosses a prop's collision prism (stock edges, 3D height check) */
static s32 cpPropsBlock(coord3d *a,coord3d *b,PropRecord *gunprop,PropRecord *player) {
    s32 rooms[3]={CP_ROOM,85,-1}; s16 *ip;
    coord2d sa,sb,pa,pb;
    roomGetProps(rooms);
    sa.f[0]=a->x;sa.f[1]=a->z;sb.f[0]=b->x;sb.f[1]=b->z;
    for(ip=ptr_list_object_lookup_indices;ip && *ip>=0;ip++) {
        PropRecord *pr=&g_Props[*ip]; struct rect4f *poly=NULL; s32 n=0,i; f32 top=0,bot=0;
        if(pr==gunprop || pr==player || !propIsOfCdType(pr,CP_SIGHT_CDTYPES)) continue;
        chraiGetCollisionBounds(pr,&poly,&n,&top,&bot);
        if(!poly || n<=0) continue;
        if(n>4) n=4;   /* rect4f holds 4 corners (stock prisms are quads) */
        for(i=0;i<n;i++) {
            s32 j=(i+1)%n; f32 t,y;
            if(!doSegmentsIntersect(a->x,a->z,b->x,b->z,poly->points[i].f[0],poly->points[i].f[1],poly->points[j].f[0],poly->points[j].f[1])) continue;
            pa=poly->points[i];pb=poly->points[j];
            t=calculateSegmentIntersectionFraction(&sa,&sb,&pa,&pb);
            if(t<0) t=0; if(t>1) t=1;
            y=a->y+(b->y-a->y)*t;
            if(y>bot && y<top) return 1;   /* stock: blocked unless the line passes over or under */
        }
    }
    return 0;
}
/* XZ crossing of a->b with the doorway quad (authored kCpPortal * s), height inside it */
static s32 cpThroughDoorway(coord3d *a,coord3d *b,f32 s) {
    coord2d sa,sb,pa,pb; f32 t,y,ylo,yhi;
    pa.f[0]=kCpPortal[0][0]*s;pa.f[1]=kCpPortal[0][2]*s;pb.f[0]=kCpPortal[1][0]*s;pb.f[1]=kCpPortal[1][2]*s;
    if(!doSegmentsIntersect(a->x,a->z,b->x,b->z,pa.f[0],pa.f[1],pb.f[0],pb.f[1])) return 0;
    sa.f[0]=a->x;sa.f[1]=a->z;sb.f[0]=b->x;sb.f[1]=b->z;
    t=calculateSegmentIntersectionFraction(&sa,&sb,&pa,&pb);
    if(t<0||t>1) return 0;
    y=a->y+(b->y-a->y)*t;ylo=kCpPortal[2][1]*s;yhi=kCpPortal[0][1]*s;
    return y>ylo && y<yhi;
}
static s32 cpSightRay(PropRecord *gunprop,PropRecord *player) {
    f32 s=get_room_data_float2(); coord3d eye,chest; s32 br;
    AutogunRecord *g=s_cpGunRec; f32 dx,dz;
    if(!player->stan) return CP_SW_ROOM;
    br=player->stan->room;
    if(br!=CP_ROOM && br!=85) return CP_SW_ROOM;
    chest=player->pos;chest.y-=CP_SIGHT_CHEST_DY;
    /* control_v11: the eye sits on the gun's real aim line (runtime_pos -> chest,
     * as propobj.c aims), at most at pivot height, so sight and shot agree */
    {f32 py=gunprop->pos.y-CP_SIGHT_EYE_DY*s; coord3d rp=((ObjectRecord *)g)->runtime_pos;
     if(chest.y>=py-1.0f) return CP_SW_UP;      /* never up into the shaft */
     if(rp.y>py && rp.y>chest.y) { f32 t=(rp.y-py)/(rp.y-chest.y); eye.x=rp.x+(chest.x-rp.x)*t;eye.y=py;eye.z=rp.z+(chest.z-rp.z)*t; }
     else eye=rp;
     if(eye.y<=chest.y+1.0f) return CP_SW_UP;}
    dx=chest.x-eye.x;dz=chest.z-eye.z;
    if(g->aimdist<0 || dx*dx+dz*dz>g->aimdist*g->aimdist) return CP_SW_FAR;
    if(!cpRoomRayReady(CP_ROOM) || (br==85 && !cpRoomRayReady(85))) return CP_SW_UNLOADED;
    if(br==85) {
        if(!s_cpDoorRec || !s_cpDoorRec->prop || s_cpDoorRec->frac<=0.0f) return CP_SW_DOOR;
        if(!cpThroughDoorway(&eye,&chest,s)) return CP_SW_PORTAL;
    }
    s_cpRt.sightRays++;
    if(cpBgBlocks(&eye,&chest,CP_ROOM)) return CP_SW_BG;
    if(cpRoomRayReady(85) && cpBgBlocks(&eye,&chest,85)) return CP_SW_BG;
    if(cpPropsBlock(&eye,&chest,gunprop,player)) return CP_SW_PROP;
    return CP_SW_OK;
}
/* sight change log lines at most every 0.5 s (a change in between is logged once it has lasted) */
static s32 cpSightLogOk(void) {
    if(s_cpRt.sightLast>=0 && g_GlobalTimer-s_cpRt.sightLogTick<30 && g_GlobalTimer>=s_cpRt.sightLogTick) return 0;
    s_cpRt.sightLogTick=g_GlobalTimer; return 1;
}
/* control_v12: the barrel can point at Bond's chest (stock aim point, same atan2f as propobj.c) */
static s32 cpGunCanAim(PropRecord *player) {
    coord3d rp=((ObjectRecord *)s_cpGunRec)->runtime_pos; f32 dx=player->pos.x-rp.x,dy=player->pos.y-rp.y-CP_SIGHT_CHEST_DY,dz=player->pos.z-rp.z;
    f32 h=sqrtf(dx*dx+dz*dz);
    return cpWrapPi(atan2f(dy,h))<=cpGunPitchLimit(atan2f(dx,dz));
}
s32 portControlGunSight(ObjectRecord *obj,PropRecord *gunprop,PropRecord *player,s32 yawOk,s32 stockLos) {
    f32 mx,my,mz; s32 why;
    {s32 k=cpSenFind(obj);   /* v14: the stock Control roof guns, 007 */
     if(k>=0) return (cpSen007(k) && gunprop && gunprop->obj==obj && player)?cpSenSight(k,player,yawOk,stockLos):stockLos;}
    if(!s_cpLive || !s_cpGunRec || obj!=(ObjectRecord *)s_cpGunRec) { extern s32 portSight17GunSight(ObjectRecord *,PropRecord *,PropRecord *,s32,s32); return portSight17GunSight(obj,gunprop,player,yawOk,stockLos); }   /* every other gun: v17 (007) or stock */
    if(lvlGetCurrentStageToLoad()!=LEVELID_CONTROL || s_cpRt.gunState!=CP_GUN_ACTIVE || s_cpRt.animBad) return stockLos;
    if(!gunprop || gunprop->obj!=obj || !player) return stockLos;
    if(!s_cpRt.sightLogged) { s_cpRt.sightLogged=1;s_cpRt.sightLast=-1;printf("control_v10: roof gun 3D sight on (floor test first, then a real ray to Bond's chest)\n"); }
    if(!s_cpRt.rangeOff && !cpGunCanAim(player)) {   /* v12: outside the barrel range = not seen (stock floor line too) */
        s_cpRt.rangeRejects++;
        if(s_cpRt.rangeLast!=1 && cpSightLogOk()) { s_cpRt.rangeLast=1;s_cpRt.sightLast=0; printf("control_v10: roof gun lost Bond (%s)\n","outside the barrel range"); }
        return 0;
    }
    s_cpRt.rangeLast=0;
    if(stockLos) { s_cpRt.sightStock++; if(s_cpRt.sightLast!=1 && cpSightLogOk()) { s_cpRt.sightLast=1; printf("control_v10: roof gun sees Bond (stock floor line)\n"); } return stockLos; }
    if(!yawOk) return 0;
    mx=player->pos.x-s_cpRt.sightBx;my=player->pos.y-s_cpRt.sightBy;mz=player->pos.z-s_cpRt.sightBz;
    if(g_GlobalTimer-s_cpRt.sightTick>=CP_SIGHT_TICKS || g_GlobalTimer<s_cpRt.sightTick || mx*mx+my*my+mz*mz>CP_SIGHT_MOVE*CP_SIGHT_MOVE) {
        why=cpSightRay(gunprop,player);
        s_cpRt.sightTick=g_GlobalTimer;s_cpRt.sightBx=player->pos.x;s_cpRt.sightBy=player->pos.y;s_cpRt.sightBz=player->pos.z;
        s_cpRt.sightRes=why==CP_SW_OK;s_cpRt.sightWhy=why;
        if(s_cpRt.sightRes && s_cpRt.sightLast!=1 && cpSightLogOk()) { s_cpRt.sightLast=1; printf("control_v10: roof gun sees Bond (3D line, room %d)\n",player->stan?player->stan->room:-1); }
        else if(!s_cpRt.sightRes && s_cpRt.sightLast!=0 && cpSightLogOk()) { s_cpRt.sightLast=0; printf("control_v10: roof gun lost Bond (%s)\n",kCpSightWhy[why]); }
    }
    if(s_cpRt.sightRes) s_cpRt.sight3d++;
    return s_cpRt.sightRes;
}
/* ---- control_v11: the roof gun's shots ----------------------------------
 * The stock autogun does not trace its bullets in 3D. Each shot walks the
 * stan floor (doors only) from the muzzle along the horizontal aim; where
 * that walk leaves walkable floor (the edge of a machine footprint, the
 * room's stan border, which sits inside the walls) the shot "ends" and the
 * 3D point on that edge line is taken. Bond is hit only if he is closer than
 * that end. From the ceiling that edge is an invisible, infinitely tall
 * wall. For our roof gun only, once active, the end point is the first hit
 * of a 3D bullet line from the gun's pivot along its aim: level triangles
 * of rooms 93/85 (bg.c bullet test) and objects/doors/guards/path blockers
 * (cdtypes as the sight test). Accuracy, sway, cadence and damage stay
 * stock (propobj.c compares Bond's distance with this end as before). */
#define CP_SHOT_LEN 4000.0f    /* world units: past any wall of rooms 93/85 */
#define CP_SHOT_BACKOFF 6.0f   /* spark just in front of the hit (stock: 26 before the floor edge) */
static const char *const kCpShotWhy[]={"clear","level geometry room 93","level geometry room 85","object/door/guard"};
/* nearest BG hit of from->to in room r as a fraction of the segment (2 = none) */
static f32 cpBgHitFrac(coord3d *from,coord3d *to,s32 r) {
    HitThing hit; f32 sc=room_data_float1,dx,dy,dz,hx,hy,hz,seg,d;
    memset(&hit,0,sizeof hit);
    if(!bgTestBulletHitBackground(from,to,r,&hit)) return 2.0f;
    dx=(to->x-from->x)*sc;dy=(to->y-from->y)*sc;dz=(to->z-from->z)*sc;
    hx=hit.hitpos.x-from->x*sc;hy=hit.hitpos.y-from->y*sc;hz=hit.hitpos.z-from->z*sc;
    seg=dx*dx+dy*dy+dz*dz;d=hx*hx+hy*hy+hz*hz;
    if(seg<=0 || hx*dx+hy*dy+hz*dz<0 || d>=seg) return 2.0f;
    return sqrtf(d/seg);
}
/* first prop prism crossing of a->b (fraction, 2 = none); same rules as cpPropsBlock */
static f32 cpPropsHitFrac(coord3d *a,coord3d *b,PropRecord *gunprop,PropRecord *player) {
    s32 rooms[3]={CP_ROOM,85,-1}; s16 *ip; f32 best=2.0f;
    coord2d sa,sb,pa,pb;
    roomGetProps(rooms);
    sa.f[0]=a->x;sa.f[1]=a->z;sb.f[0]=b->x;sb.f[1]=b->z;
    for(ip=ptr_list_object_lookup_indices;ip && *ip>=0;ip++) {
        PropRecord *pr=&g_Props[*ip]; struct rect4f *poly=NULL; s32 n=0,i; f32 top=0,bot=0;
        if(pr==gunprop || pr==player || !propIsOfCdType(pr,CP_SIGHT_CDTYPES)) continue;
        chraiGetCollisionBounds(pr,&poly,&n,&top,&bot);
        if(!poly || n<=0) continue;
        if(n>4) n=4;
        for(i=0;i<n;i++) {
            s32 j=(i+1)%n; f32 t,y;
            if(!doSegmentsIntersect(a->x,a->z,b->x,b->z,poly->points[i].f[0],poly->points[i].f[1],poly->points[j].f[0],poly->points[j].f[1])) continue;
            pa=poly->points[i];pb=poly->points[j];
            t=calculateSegmentIntersectionFraction(&sa,&sb,&pa,&pb);
            if(t<0) t=0; if(t>1) t=1;
            y=a->y+(b->y-a->y)*t;
            if(y>bot && y<top && t<best) best=t;
        }
    }
    return best;
}
/* 3D bullet line from the pivot along dir: fraction of CP_SHOT_LEN to the first
 * hit (2 = none) and why; -1 = not available (stock end stays) */
static s32 cpShotTrace(PropRecord *gunprop,coord3d *dir,coord3d *origin,f32 *frac) {
    f32 s=get_room_data_float2(),t,len2; coord3d e;
    PropRecord *bp=g_CurrentPlayer?g_CurrentPlayer->prop:NULL;
    s32 why=0;
    len2=dir->x*dir->x+dir->y*dir->y+dir->z*dir->z;
    if(len2<0.81f || len2>1.21f || dir->y>=0.0f) return -1;   /* never up into the shaft */
    if(!cpRoomRayReady(CP_ROOM) || !cpRoomRayReady(85)) return -1;
    {f32 py=gunprop->pos.y-CP_SIGHT_EYE_DY*s; coord3d rp=s_cpGunRec->runtime_pos;   /* on the aim line, at most at pivot height (as the sight) */
     if(rp.y>py) { f32 t=(rp.y-py)/(-dir->y); origin->x=rp.x+dir->x*t;origin->y=py;origin->z=rp.z+dir->z*t; }
     else *origin=rp;}
    e.x=origin->x+dir->x*CP_SHOT_LEN;e.y=origin->y+dir->y*CP_SHOT_LEN;e.z=origin->z+dir->z*CP_SHOT_LEN;
    *frac=cpBgHitFrac(origin,&e,CP_ROOM); if(*frac<=1.0f) why=1;
    t=cpBgHitFrac(origin,&e,85); if(t<*frac) { *frac=t; why=2; }
    t=cpPropsHitFrac(origin,&e,gunprop,bp); if(t<*frac) { *frac=t; why=3; }
    return why;
}
void portControlGunShot(ObjectRecord *obj,PropRecord *gunprop,coord3d *muzzle,coord3d *dir,coord3d *end,StandTile **hitTile) {
    coord3d o; f32 frac=2.0f,len; s32 why;
    {s32 k=cpSenFind(obj);   /* v14: the stock Control roof guns, 007 */
     if(k>=0) { if(cpSen007(k) && gunprop && gunprop->obj==obj && dir && end && hitTile) cpSenShot(k,dir,end,hitTile); return; }}
    if(!s_cpLive || !s_cpGunRec || obj!=(ObjectRecord *)s_cpGunRec) return;   /* every other gun: stock */
    if(lvlGetCurrentStageToLoad()!=LEVELID_CONTROL || s_cpRt.gunState!=CP_GUN_ACTIVE || s_cpRt.animBad) return;
    if(!gunprop || gunprop->obj!=obj || !dir || !end || !hitTile) return;
    why=cpShotTrace(gunprop,dir,&o,&frac);
    if(why<0) { s_cpRt.shotsStock++; return; }
    if(!s_cpRt.shotLogged) { s_cpRt.shotLogged=1;s_cpRt.shotLastBlock=-1;printf("control_v11: roof gun shots follow the 3D bullet line (level triangles + objects/doors), not the floor edge\n"); }
    s_cpRt.shots3d++;
    if(frac<=1.0f) {
        len=frac*CP_SHOT_LEN;
        end->x=o.x+dir->x*(len-CP_SHOT_BACKOFF);end->y=o.y+dir->y*(len-CP_SHOT_BACKOFF);end->z=o.z+dir->z*(len-CP_SHOT_BACKOFF);
        if(len<CP_SHOT_BACKOFF) *end=o;
        *hitTile=why==2?NULL:gunprop->stan;   /* spark room; room 85 hits: no spark tile */
    } else {
        len=CP_SHOT_LEN;
        end->x=o.x+dir->x*len;end->y=o.y+dir->y*len;end->z=o.z+dir->z*len;
        *hitTile=NULL;
    }
    (void)muzzle;
    if((why!=s_cpRt.shotLastBlock || cpAbs(len-s_cpRt.shotLastLen)>200.0f) &&
       (g_GlobalTimer-s_cpRt.shotLogTick>=120 || g_GlobalTimer<s_cpRt.shotLogTick)) {
        s_cpRt.shotLogTick=g_GlobalTimer;s_cpRt.shotLastBlock=why;s_cpRt.shotLastLen=len;
        printf("control_v11: roof gun shot line %s at %.0f units\n",why?kCpShotWhy[why]:"clear to",len);
    }
}
/* ---- control_v14 Part B: every stock Control roof gun like room 93's -----
 * kCpSentry (port_controlpatch_sentry.h, generated by
 * port/tools/control_v14/sentries.py from the unmodified ROM BG + setup) lists
 * each stock roof gun's pad, authored position, stan room and the v12-method
 * barrel range + wreck droop, proven clear of the gun's REAL surroundings.
 * portControlSetup matches the live records by content (PROPDEF_AUTOGUN,
 * PROP_ROOFGUN, pad, authored position, stan room); anything else stays stock
 * (logged per gun). Room 93's own gun (s_cpGunRec) is not in this list and
 * keeps its v10-v13 code unchanged.
 * Every difficulty: a destroyed gun smokes and sparks at its torn mount like
 * room 93's wreck, and sags crooked (nose down, rolled) only if its droop is
 * proven clear for that yaw (all stock guns hang from ceilings).
 * 007 only: 360 deg awareness (stock latch, set from the start), the floor
 * test first, then a 3D ray from the gun's pivot to Bond's chest through the
 * rooms between them (port_ray3d.h, live portal graph), and shots along the
 * 3D bullet line - on every matched gun. The barrel range (pitch clamp +
 * "out of range = not seen") only where it is proven (ok=1); a gun whose
 * stock model already clips the room at rest keeps the stock pitch.
 * Accuracy, cadence, damage and reaction stay stock. */
#include "port_controlpatch_sentry.h"
#include "port_ray3d.h"
enum { CP_SW3_UNMATCHED=CP_SW_FAR+1, CP_SW3_WALKBAD, CP_SW3_NOTREACHED };
static const char *const kCpSenWhy[]={"clear","Bond's room unknown","-","not through the rooms' portals","rooms not loaded","level geometry","object/door/guard","above the gun","beyond aim distance","unmatched","portal walk failed","line leaves through a wall"};
typedef struct {
    AutogunRecord *g; s32 geo, live, setupLogged;
    s32 wreck, wreckTick, nextSpark, nextSmoke, sparks, smokes, tilt; u32 rng; f32 wPitch0, wK, wYaw, wPitch;
    s32 sightTick, sightRes, sightWhy, sightLast, sightLogTick, rays, seenStock, seen3d, rangeRejects;
    f32 bx, by, bz;
    s32 shots3d, shotsStock, shotLast, shotLogTick; f32 shotLastLen;
    s32 clamps, clampLogTick;
} CpSentry;
static CpSentry s_cpSen[CP_NSENTRY];
static u32 s_cpSenOff[CP_NSENTRY];       /* word offsets of the matched stock records (setup copy) */
static s32 s_cpSenOffGeo[CP_NSENTRY];
static s32 cpSenFind(ObjectRecord *o) {
    s32 i;
    if(!o || !s_cpLive || o==(ObjectRecord *)s_cpGunRec) return -1;
    for(i=0;i<s_cpSenN;i++) if((ObjectRecord *)s_cpSen[i].g==o) return i;
    return -1;
}
static s32 cpSenBase(s32 i) {   /* the record is the live gun prop on Control */
    CpSentry *S=&s_cpSen[i]; AutogunRecord *g=S->g;
    return g && g->prop && g->prop->obj==(ObjectRecord *)g && g->type==PROPDEF_AUTOGUN && lvlGetCurrentStageToLoad()==LEVELID_CONTROL;
}
/* 007: 360 deg + 3D sight/shots on every matched gun; the barrel range (pitch clamp, "out of range =
 * not seen") only where sentries.py proved it - a gun whose stock model already touches the room at
 * rest (low ceilings) keeps the stock pitch */
static s32 cpSen007(s32 i) { return cpSenBase(i) && cpIs007() && !s_cpSen[i].wreck; }
static s32 cpSenRange(s32 i) { return cpSen007(i) && kCpSentry[s_cpSen[i].geo].ok; }
static f32 cpTabLimit(const f32 *t,f32 yaw) {
    s32 i=cpYawDeg(yaw); f32 a,b;
    if(i<0) return cpTabMin(t);
    a=t[i];b=t[i==359?0:i+1];
    return a<b?a:b;
}
static f32 cpTabMax(const f32 *t) { f32 a=t[0]; s32 i; for(i=1;i<360;i++) if(t[i]>a) a=t[i]; return a; }
/* lower pitch bound (a gun under a low ceiling cannot pitch all the way down: its body's rear would hit it) */
static f32 cpTabFloor(const f32 *t,f32 yaw) {
    s32 i=cpYawDeg(yaw); f32 a,b;
    if(i<0) return cpTabMax(t);
    a=t[i];b=t[i==359?0:i+1];
    return a>b?a:b;
}
/* setup (portControlSetup's walk): a stock roof gun record h at word offset off */
static void cpSenMatch(PropDefHeaderRecord *h,u32 off,f32 scale) {
    AutogunRecord *a=(AutogunRecord *)h; s32 k,i;
    if(h->type!=PROPDEF_AUTOGUN || a->obj!=PROP_ROOFGUN) return;
    for(k=0;k<CP_NSENTRY;k++) if(kCpSentry[k].pad==a->pad) break;
    if(k==CP_NSENTRY) { printf("control_v14: roof gun on pad %d not in the sentry table: stock\n",a->pad); return; }
    for(i=0;i<s_cpSenN;i++) if(s_cpSenOffGeo[i]==k) { printf("control_v14: second roof gun on pad %d: stock\n",a->pad); return; }
    {   PadRecord *p=&g_CurrentSetup.pads[a->pad];
        f32 dx=p->pos.x/scale-kCpSentry[k].pos[0],dy=p->pos.y/scale-kCpSentry[k].pos[1],dz=p->pos.z/scale-kCpSentry[k].pos[2];
        if(dx*dx+dy*dy+dz*dz>0.25f || !p->stan || p->stan->room!=kCpSentry[k].room) {
            printf("control_v14: roof gun pad %d position/room differ from the table (%.1f %.1f %.1f room %d): stock\n",
                   a->pad,p->pos.x/scale,p->pos.y/scale,p->pos.z/scale,p->stan?(s32)p->stan->room:-1); return; }
    }
    if(s_cpSenN>=CP_NSENTRY) return;
    s_cpSenOff[s_cpSenN]=off;s_cpSenOffGeo[s_cpSenN]=k;s_cpSenN++;
}
static void cpSenPublish(u32 *defs) {
    s32 i;
    memset(s_cpSen,0,sizeof s_cpSen);
    if(!defs) return;
    for(i=0;i<s_cpSenN;i++) { s_cpSen[i].g=(AutogunRecord *)(defs+s_cpSenOff[i]); s_cpSen[i].geo=s_cpSenOffGeo[i]; s_cpSen[i].sightLast=-1; s_cpSen[i].shotLast=-1; }
    printf("control_v14: %d of %d stock roof guns matched by content (wreck effects all difficulties; 007: 360 deg, 3D sight/shots, barrel range)\n",s_cpSenN,CP_NSENTRY);
}
static u32 cpSenRand(CpSentry *S) { u32 x=S->rng; x^=x<<13;x^=x>>17;x^=x<<5; S->rng=x?x:1u; return x; }
static f32 cpSenFrac(CpSentry *S) { return (f32)(cpSenRand(S)>>8)*(1.0f/16777216.0f); }
static void cpSentryTick(void) {
    s32 i;
    f32 s=get_room_data_float2();
    for(i=0;i<s_cpSenN;i++) {
        CpSentry *S=&s_cpSen[i]; AutogunRecord *g=S->g; ObjectRecord *o=(ObjectRecord *)g;
        const CpSentryGeo *G=&kCpSentry[S->geo]; PropRecord *pr; s32 t,busy,seen,room; coord3d j;
        if(!cpSenBase(i)) continue;
        pr=g->prop;
        if(!S->setupLogged) {
            S->setupLogged=1;
            if(cpIs007()) {
                o->flags|=PROPFLAG_INMOTION;   /* 360 deg awareness (stock latch), from the start */
                if(G->ok) {s32 k,n=0; for(k=0;k<360;k++) if(G->pitchMax[k]<0.4999f) n++;
                 printf("control_v14: sentry pad %d (room %d): 360 deg awareness, 3D sight + shots, barrel range (%d of 360 deg limited)\n",G->pad,G->room,n);}
                else printf("control_v14: sentry pad %d (room %d): 360 deg awareness, 3D sight + shots; barrel range not provable (stock model touches the room at rest): stock pitch\n",G->pad,G->room);
            }
        }
        if(!S->wreck) {
            if(!(((PropDefHeaderRecord *)o)->state & PROPSTATE_DESTROYED)) continue;
            S->wreck=1;S->wreckTick=0;S->wK=0;S->tilt=G->ok;
            S->wYaw=g->unk90;S->wPitch0=cpWrapPi(g->unk9C);
            if(G->ok) { f32 lim=cpTabLimit(G->pitchMax,g->unk90),flo=cpTabFloor(G->pitchMin,g->unk90); s32 d=cpYawDeg(g->unk90);
                        if(S->wPitch0>lim) S->wPitch0=lim; if(S->wPitch0<flo) S->wPitch0=flo;
                        S->wPitch=d<0?CP_SEN_NO_SAG:G->droop[d];
                        if(S->wPitch>1.0f) { S->tilt=0; S->wPitch=S->wPitch0; } }   /* no sag proven at this yaw: it just dies where it points */
            else S->wPitch=S->wPitch0;
            S->rng=0x9e3779b9u^(u32)g_GlobalTimer^(u32)(G->pad*2654435761u);if(!S->rng) S->rng=1;
            S->nextSpark=0;S->nextSmoke=8;
            o->flags2|=PROPFLAG2_NOFALL;
            printf("control_v14: sentry pad %d (room %d) destroyed: %s, sparks and smoke (yaw %.2f, pitch %.2f -> %.2f)\n",
                   G->pad,G->room,S->tilt?"hangs crooked":"no sag (droop not proven)",g->unk90,S->wPitch0,S->wPitch);
        }
        S->wreckTick+=g_ClockTimer;t=S->wreckTick;
        o->flags2|=PROPFLAG2_NOFALL;
        if(S->tilt) {
            if(t<CP_WRECK_PITCH_TICKS) g->unk9C=cpStockAngle(S->wPitch0+(S->wPitch-S->wPitch0)*(f32)t/CP_WRECK_PITCH_TICKS);
            else { f32 u=(f32)(t-CP_WRECK_PITCH_TICKS)/CP_WRECK_TAU; g->unk9C=cpStockAngle(S->wPitch); S->wK=u>30.0f?1.0f:1.0f-(1.0f+u)*cpExpNeg(u); }
            g->unk90=S->wYaw;g->unkA0=0;g->unk94=0;
        }
        room=(pr->rooms[0]>0 && pr->rooms[0]!=0xff)?pr->rooms[0]:G->room;
        seen=room>0 && room<g_MaxNumRooms && (g_BgRoomInfo[room].room_rendered || g_BgRoomInfo[room].room_neighbor_to_rendered);
        busy=t<CP_WRECK_BUSY;
        j.x=pr->pos.x;j.y=pr->pos.y-CP_WRECK_JOINT_DY*s;j.z=pr->pos.z;
        if(t>=S->nextSpark) {
            s32 n=4+(s32)(cpSenFrac(S)*4.0f),k;
            if(seen) {
                bullet_spark_create(&j,4,16.0f+cpSenFrac(S)*10.0f,room);
                for(k=0;k<n;k++) {
                    coord3d v; f32 a=cpSenFrac(S)*2.0f*M_PI_F,h=1.0f+cpSenFrac(S)*2.5f;
                    v.x=cosf(a)*h;v.z=sinf(a)*h;v.y=-0.5f+cpSenFrac(S)*2.5f;
                    bullet_moving_spark_create(&j,&v,3,4.0f+cpSenFrac(S)*5.0f,0.0f,room);
                }
                S->sparks++;
            }
            S->nextSpark=t+(busy?18+(s32)(cpSenFrac(S)*72.0f):120+(s32)(cpSenFrac(S)*240.0f));
        }
        if(t>=S->nextSmoke) {
            coord3d sp=j; sp.y-=2.0f*s;
            if(seen && pr->stan) { explosionCreateSmoke(&sp,pr->stan,2,pr->rooms,0); S->smokes++; }
            S->nextSmoke=t+(busy?150:300);
        }
    }
}
static void cpSenAim(s32 i) {
    CpSentry *S=&s_cpSen[i]; AutogunRecord *g=S->g; f32 p,lim,flo;
    lim=cpTabLimit(kCpSentry[S->geo].pitchMax,g->unk90); flo=cpTabFloor(kCpSentry[S->geo].pitchMin,g->unk90); p=cpWrapPi(g->unk9C);
    if(p<=lim && p>=flo) return;
    if(p>lim) { g->unk9C=cpStockAngle(lim); if(g->unkA0>0.0f) g->unkA0=0.0f; }
    else { g->unk9C=cpStockAngle(flo); if(g->unkA0<0.0f) g->unkA0=0.0f; lim=flo; }
    S->clamps++;
    if(g_GlobalTimer-S->clampLogTick>=120 || g_GlobalTimer<S->clampLogTick) {
        S->clampLogTick=g_GlobalTimer;
        printf("control_v14: sentry pad %d barrel held clear of the room (yaw %d deg: pitch limit %.2f rad)\n",kCpSentry[S->geo].pad,(s32)(cpStockAngle(g->unk90)*(180.0f/M_PI_F)),lim);
    }
}
/* the gun's eye: on the aim line runtime_pos -> target, at most at pivot height (as room 93's) */
static s32 cpSenEye(CpSentry *S,const coord3d *target,coord3d *eye) {
    f32 s=get_room_data_float2(); PropRecord *gp=S->g->prop;
    f32 py=gp->pos.y-CP_SIGHT_EYE_DY*s; coord3d rp=((ObjectRecord *)S->g)->runtime_pos;
    if(target->y>=py-1.0f) return 0;
    if(rp.y>py && rp.y>target->y) { f32 t=(rp.y-py)/(rp.y-target->y); eye->x=rp.x+(target->x-rp.x)*t;eye->y=py;eye->z=rp.z+(target->z-rp.z)*t; }
    else *eye=rp;
    return eye->y>target->y+1.0f;
}
/* the gun's room for a point under it: walk up from its floor tile */
static s32 cpSenRoomOf(CpSentry *S,const coord3d *pt) {
    PropRecord *gp=S->g->prop; coord3d f;
    if(!gp->stan) return -1;
    f.x=pt->x;f.z=pt->z;f.y=stanGetPositionYValue(gp->stan,gp->pos.x,gp->pos.z)+1.0f;
    return r3dRoomAbove(kCpSentry[S->geo].room,&f,pt);
}
static s32 cpBondChestRoom(PropRecord *player,const coord3d *chest) {
    coord3d f;
    if(!player->stan) return -1;
    f.x=chest->x;f.z=chest->z;f.y=stanGetPositionYValue(player->stan,player->pos.x,player->pos.z)+1.0f;
    return r3dRoomAbove(player->stan->room,&f,chest);
}
static s32 cpSenRay(s32 i,PropRecord *player) {
    CpSentry *S=&s_cpSen[i]; AutogunRecord *g=S->g; coord3d eye,chest; s32 er,cr; f32 dx,dz; R3dWalk w;
    if(!player->stan) return CP_SW_ROOM;
    chest=player->pos;chest.y-=CP_SIGHT_CHEST_DY;
    if(!cpSenEye(S,&chest,&eye)) return CP_SW_UP;
    dx=chest.x-eye.x;dz=chest.z-eye.z;
    if(g->aimdist<0 || dx*dx+dz*dz>g->aimdist*g->aimdist) return CP_SW_FAR;
    er=cpSenRoomOf(S,&eye); cr=cpBondChestRoom(player,&chest);
    if(er<0 || cr<0) return CP_SW3_WALKBAD;
    r3dWalk(er,&eye,&chest,&w);
    if(w.bad) return CP_SW3_WALKBAD;
    if(w.endRoom!=cr) return CP_SW3_NOTREACHED;
    if(!r3dAllReady(&w)) return CP_SW_UNLOADED;
    S->rays++;
    if(r3dBgFirst(&eye,&chest,&w,NULL)<=0.995f) return CP_SW_BG;
    if(r3dPropsHitFrac(&eye,&chest,&w,g->prop,player,NULL)<=1.0f) return CP_SW_PROP;
    return CP_SW_OK;
}
static s32 cpSenCanAim(s32 i,PropRecord *player) {
    CpSentry *S=&s_cpSen[i]; coord3d rp=((ObjectRecord *)S->g)->runtime_pos;
    if(!kCpSentry[S->geo].ok) return 1;   /* range not proven: stock pitch, no range test */
    {
    f32 dx=player->pos.x-rp.x,dy=player->pos.y-rp.y-CP_SIGHT_CHEST_DY,dz=player->pos.z-rp.z,h=sqrtf(dx*dx+dz*dz);
    f32 p=cpWrapPi(atan2f(dy,h)),y=atan2f(dx,dz);
    return p<=cpTabLimit(kCpSentry[S->geo].pitchMax,y) && p>=cpTabFloor(kCpSentry[S->geo].pitchMin,y);
    }
}
static s32 cpSenLogOk(CpSentry *S) {
    if(S->sightLast>=0 && g_GlobalTimer-S->sightLogTick<30 && g_GlobalTimer>=S->sightLogTick) return 0;
    S->sightLogTick=g_GlobalTimer; return 1;
}
static s32 cpSenSight(s32 i,PropRecord *player,s32 yawOk,s32 stockLos) {
    CpSentry *S=&s_cpSen[i]; f32 mx,my,mz; s32 why,pad=kCpSentry[S->geo].pad;
    if(!cpSenCanAim(i,player)) {
        S->rangeRejects++;
        if(S->sightLast!=0 && cpSenLogOk(S)) { S->sightLast=0; printf("control_v14: sentry pad %d lost Bond (outside the barrel range)\n",pad); }
        return 0;
    }
    if(stockLos) { S->seenStock++; if(S->sightLast!=1 && cpSenLogOk(S)) { S->sightLast=1; printf("control_v14: sentry pad %d sees Bond (stock floor line)\n",pad); } return stockLos; }
    if(!yawOk) return 0;
    mx=player->pos.x-S->bx;my=player->pos.y-S->by;mz=player->pos.z-S->bz;
    if(g_GlobalTimer-S->sightTick>=CP_SIGHT_TICKS || g_GlobalTimer<S->sightTick || mx*mx+my*my+mz*mz>CP_SIGHT_MOVE*CP_SIGHT_MOVE || S->sightTick==0) {
        why=cpSenRay(i,player);
        S->sightTick=g_GlobalTimer?g_GlobalTimer:1;S->bx=player->pos.x;S->by=player->pos.y;S->bz=player->pos.z;
        S->sightRes=why==CP_SW_OK;S->sightWhy=why;
        if(S->sightRes && S->sightLast!=1 && cpSenLogOk(S)) { S->sightLast=1; printf("control_v14: sentry pad %d sees Bond (3D line, room %d)\n",pad,player->stan?player->stan->room:-1); }
        else if(!S->sightRes && S->sightLast!=0 && cpSenLogOk(S)) { S->sightLast=0; printf("control_v14: sentry pad %d lost Bond (%s)\n",pad,kCpSenWhy[why]); }
    }
    if(S->sightRes) S->seen3d++;
    return S->sightRes;
}
/* 3D bullet line from the pivot along dir through the walked rooms */
#define CP_SEN_SHOT_PAST 300.0f   /* world units the line is traced past Bond when nothing is hit */
static void cpSenShot(s32 i,coord3d *dir,coord3d *end,StandTile **hitTile) {
    CpSentry *S=&s_cpSen[i]; AutogunRecord *g=S->g; PropRecord *gp=g->prop;
    PropRecord *bp=g_CurrentPlayer?g_CurrentPlayer->prop:NULL;
    f32 s=get_room_data_float2(),len2,L,frac,t,bd; coord3d o,e; R3dWalk w; s32 er,why=0,hr=-1,k;
    len2=dir->x*dir->x+dir->y*dir->y+dir->z*dir->z;
    if(len2<0.81f || len2>1.21f || dir->y>=0.0f || !bp) { S->shotsStock++; return; }
    {f32 py=gp->pos.y-CP_SIGHT_EYE_DY*s; coord3d rp=g->runtime_pos;
     if(rp.y>py) { f32 tt=(rp.y-py)/(-dir->y); o.x=rp.x+dir->x*tt;o.y=py;o.z=rp.z+dir->z*tt; } else o=rp;}
    bd=sqrtf((bp->pos.x-o.x)*(bp->pos.x-o.x)+(bp->pos.y-o.y)*(bp->pos.y-o.y)+(bp->pos.z-o.z)*(bp->pos.z-o.z));
    L=bd+CP_SEN_SHOT_PAST; if(L>CP_SHOT_LEN) L=CP_SHOT_LEN;
    e.x=o.x+dir->x*L;e.y=o.y+dir->y*L;e.z=o.z+dir->z*L;
    er=cpSenRoomOf(S,&o);
    if(er<0) { S->shotsStock++; return; }
    r3dWalk(er,&o,&e,&w);
    if(w.bad) { S->shotsStock++; return; }
    for(k=0;k<w.n;k++) if(!r3dRoomReady(w.room[k])) break;   /* trace only up to the first room not loaded */
    if(k<w.n) {
        if(w.t0[k]*L<bd+CP_SHOT_BACKOFF) { S->shotsStock++; return; }   /* before Bond: stock end stays */
        L*=w.t0[k]; w.n=k; e.x=o.x+dir->x*L;e.y=o.y+dir->y*L;e.z=o.z+dir->z*L;
    }
    frac=r3dBgFirst(&o,&e,&w,&hr); if(frac<=1.0f) why=1;
    t=r3dPropsHitFrac(&o,&e,&w,gp,bp,NULL); if(t<frac) { frac=t; why=2; hr=-1; }
    S->shots3d++;
    if(frac<=1.0f) {
        f32 len=frac*L;
        end->x=o.x+dir->x*(len-CP_SHOT_BACKOFF);end->y=o.y+dir->y*(len-CP_SHOT_BACKOFF);end->z=o.z+dir->z*(len-CP_SHOT_BACKOFF);
        if(len<CP_SHOT_BACKOFF) *end=o;
        *hitTile=(why==1 && hr>0 && hr<(s32)(sizeof firststaninroom/sizeof firststaninroom[0]) && firststaninroom[hr] && firststaninroom[hr]->room==hr)?firststaninroom[hr]:NULL;   /* spark in the hit room */
        L=len;
    } else { *end=e; *hitTile=NULL; }
    if((why!=S->shotLast || cpAbs(L-S->shotLastLen)>200.0f) && (g_GlobalTimer-S->shotLogTick>=120 || g_GlobalTimer<S->shotLogTick)) {
        S->shotLogTick=g_GlobalTimer;S->shotLast=why;S->shotLastLen=L;
        printf("control_v14: sentry pad %d shot line %s %.0f units\n",kCpSentry[S->geo].pad,why==1?"level geometry at":why==2?"object/door/guard at":"clear to",L);
    }
}
static s32 cpSenTilt(ObjectRecord *obj,void *yawNode) {
    s32 i=cpSenFind(obj);
    if(i<0 || !cpSenBase(i) || !s_cpSen[i].wreck || !s_cpSen[i].tilt || s_cpSen[i].wK<=0) return i>=0;
    cpGunTiltMtx(s_cpSen[i].wYaw,s_cpSen[i].wK,yawNode);
    return 1;
}
/* v12: hatch sequence event points (bolts, leaves, lift start/stop). Called
 * once per event per run, in tick order, from cpSeqTick; the sound and light
 * extras hook in here. */
static const char *const kCpEvName[CP_EV_COUNT]={"bolts start","bolts stop","east leaf start","west leaf start","east leaf stop","west leaf stop","lift start","lift stop"};
static s32 cpEvTick(s32 ev) {
    switch(ev) {
    case CP_EV_BOLTS_START: return kCpSeq[0][0]; case CP_EV_BOLTS_STOP: return kCpSeq[0][1];
    case CP_EV_LEAF_E_START: return kCpSeq[1][0]; case CP_EV_LEAF_E_STOP: return kCpSeq[1][1];
    case CP_EV_LEAF_W_START: return kCpSeq[2][0]; case CP_EV_LEAF_W_STOP: return kCpSeq[2][1];
    case CP_EV_LIFT_START: return kCpSeq[3][0]; default: return kCpSeq[3][1];
    }
}
static s32 s_cpEvCount[CP_EV_COUNT], s_cpEvLast=-1;   /* fired per event (tests/log) */
static void cpSeqEvent(s32 ev) {
    s_cpEvCount[ev]++; s_cpEvLast=ev;
    printf("control_v12: hatch %s (tick %d)\n",kCpEvName[ev],s_cpRt.seqTick);   /* v12 hooks: sound (point 1), light (point 2) */
}
/* fire every event whose tick lies in (prev, cur]; prev<0 = run start */
static void cpSeqEvents(s32 prev,s32 cur) {
    s32 ev;
    for(ev=0;ev<CP_EV_COUNT;ev++) { s32 t=cpEvTick(ev); if(t>prev && t<=cur) cpSeqEvent(ev); }
}
/* Hatch sequence: bolts -> east leaf -> west leaf -> lift down. */
static void cpSeqTick(void) {
    s32 prev;
    if(s_cpRt.animBad || s_cpRt.seqState==CP_SEQ_DONE) return;
    if(s_cpRt.seqState==CP_SEQ_IDLE) {
        if(!alarmIsActive() && !s_cpRt.panelAlarm) return;
        s_cpRt.seqState=CP_SEQ_RUNNING;s_cpRt.seqTick=0;s_cpRt.seqLogged=0;
        memset(s_cpEvCount,0,sizeof s_cpEvCount);s_cpEvLast=-1;
        printf("control_v9: alarm: hatch bolts retract, warning light on (cleared %d bullet marks)\n",cpClearImpacts(1,0));
        cpSeqEvents(-1,0);
        return;
    }
    prev=s_cpRt.seqTick;
    s_cpRt.seqTick+=g_ClockTimer;
    cpClearImpacts(1,0);   /* marks on moving leaves would hang in the air */
    if(s_cpRt.seqLogged<1 && s_cpRt.seqTick>=kCpSeq[1][0]) { s_cpRt.seqLogged=1; printf("control_v9: hatch opens (bolts clear)\n"); }
    if(s_cpRt.seqLogged<2 && s_cpRt.seqTick>=kCpSeq[3][0]) { s_cpRt.seqLogged=2; printf("control_v9: hatch open; roof gun lowering on its lift\n"); }
    if(s_cpRt.seqTick>=CP_SEQ_END) { s_cpRt.seqTick=CP_SEQ_END;s_cpRt.seqState=CP_SEQ_DONE; }
    cpSeqEvents(prev,s_cpRt.seqTick);
}
/* ---- control_v12: hatch / lift sounds -----------------------------------
 * Positional ROM sounds on the v9 alarm sequence (all difficulties):
 *  - bolts:  DOOR_LOCK_SFX once, as the two locking bolts hit their stops
 *            (the sample is a double metallic click 55 ms apart: two bolts)
 *  - hiss:   GAS_LEAK_SFX loop from the first leaf moving until the ram is
 *            fully out; loudness follows how fast the leaves / ram move
 *  - motor:  CAMERA_ZOOM_LOOP_SFX loop (a small motor whine, pitched down to
 *            a carriage drive) while the lift travels, at the carriage, its
 *            pitch and loudness following the carriage speed
 * Same contract as the v8 hum: sfx player volume (so the game's sfx volume
 * setting applies), distance volume + stereo pan from the emitter. The loops
 * carry the engine's back-pointer (sndPlaySfx pending state), so a sound the
 * engine disposes (stage unload kill, voice steal) clears our handle itself.
 * Off = every sound stopped: outside the running sequence, Bond not in room
 * 93/85, watch open / controls locked (cutscene), Bond dead, other level,
 * patch not live, hatch animation failed closed, or the sfx bank does not
 * hold the expected sounds (checked once; then never a sound this stage). */
#define CP_SND_CLACK_SFX DOOR_LOCK_SFX
#define CP_SND_HISS_SFX GAS_LEAK_SFX
#define CP_SND_MOTOR_SFX CAMERA_ZOOM_LOOP_SFX
#define CP_SND_CLACK_GAIN 0.85f
#define CP_SND_HISS_GAIN 0.55f
#define CP_SND_MOTOR_GAIN 0.45f
#define CP_SND_HISS_FLOOR 0.30f    /* share of the hiss gain while an actuator is in its stroke but slow */
#define CP_SND_MOTOR_FLOOR 0.45f
#define CP_SND_MOTOR_PITCH0 0.45f  /* pitch ratio at standstill / full carriage speed */
#define CP_SND_MOTOR_PITCH1 0.70f
#define CP_SND_POST_TICKS 2        /* volume/pan refresh cadence (60 Hz ticks) */
#define CP_SND_RETRY_TICKS 15      /* a loop the engine ended early is restarted at most this often */
#define CP_SND_CLACK_T kCpSeq[0][1]   /* bolts at their stops (= train-v1 cpSeqEvent CP_EV_BOLTS_STOP, t30) */
#define CP_SND_CLACK_LATE 6           /* a clack later than this many ticks after the stop is dropped */
#define CP_SND_HISS_T0 kCpSeq[1][0]
#define CP_SND_HISS_T1 kCpSeq[3][1]
#define CP_SND_MOTOR_T0 kCpSeq[3][0]
#define CP_SND_MOTOR_T1 kCpSeq[3][1]
enum { CP_SND_CLACK, CP_SND_HISS, CP_SND_MOTOR, CP_SND_N };
static const s16 kCpSndId[CP_SND_N]={CP_SND_CLACK_SFX,CP_SND_HISS_SFX,CP_SND_MOTOR_SFX};
static const char *const kCpSndName[CP_SND_N]={"hatch bolts clack (DOOR_LOCK_SFX)","hydraulic hiss (GAS_LEAK_SFX)","carriage motor whir (CAMERA_ZOOM_LOOP_SFX)"};
static const s8 kCpSndLoop[CP_SND_N]={0,1,1};
static struct {
    ALSoundState *st[CP_SND_N];     /* engine-owned; cleared by the engine on dispose (back-pointer) */
    s32 on[CP_SND_N];               /* we want it playing (for on/off log lines) */
    s32 lastTry[CP_SND_N];          /* s_cpSnd.ticks of the last start (0 = none) */
    s32 ticks;                      /* running ticks while a sound may play, from 1 */
    s32 bank;                       /* 0 unchecked, 1 ok, -1 bad (silent this stage) */
    s32 clackDone, lastSeqTick, postTick;
    f32 pitch;
    s32 plays[CP_SND_N], stops[CP_SND_N];   /* counters (tests, log) */
} s_cpSnd;
/* are the three ROM sounds where we expect them? (game id N = SGI sound N-1) */
static s32 cpSndBankOk(const char **why) {
    struct ALBankAlt_s *b=(struct ALBankAlt_s *)g_musicSfxBufferPtr;
    ALInstrument *in;
    s32 k;
    if(!b || b->instCount<1 || !b->instArray[0]) { *why="no sfx bank"; return 0; }
    in=(ALInstrument *)b->instArray[0];
    for(k=0;k<CP_SND_N;k++) {
        ALSound *sd;
        if(in->soundCount<kCpSndId[k]) { *why="sfx bank too small"; return 0; }
        sd=b->instArray[0]->soundArray[kCpSndId[k]];
        if(!sd || !sd->envelope || !sd->keyMap || !sd->wavetable || sd->wavetable->len<=0) { *why="sound entry missing"; return 0; }
        if((sd->envelope->decayTime==-1)!=kCpSndLoop[k]) { *why="loop/one-shot layout not the stock bank"; return 0; }
    }
    return 1;
}
static void cpSndStop(s32 k,const char *why) {
    if(s_cpSnd.st[k] && sndGetPlayingState(s_cpSnd.st[k])!=AL_STOPPED) { sndDeactivate(s_cpSnd.st[k]); s_cpSnd.stops[k]++; }
    s_cpSnd.st[k]=NULL;s_cpSnd.lastTry[k]=0;   /* a deliberate stop: the next start is not a retry */
    if(s_cpSnd.on[k]) { s_cpSnd.on[k]=0; if(kCpSndLoop[k] && why) printf("control_v12: sound %s off (%s)\n",kCpSndName[k],why); }
}
static void cpSndStopAll(const char *why) { s32 k; for(k=0;k<CP_SND_N;k++) cpSndStop(k,why); }
static void cpSndReset(void) {
    cpSndStopAll(NULL);
    memset(&s_cpSnd,0,sizeof s_cpSnd);
    s_cpSnd.lastSeqTick=-1;
}
/* smoothstep speed of phase ph at tick t, 0..1 (1 = the stroke's top speed) */
static f32 cpSndSpeed(s32 t,s32 ph) {
    f32 u=(f32)(t-kCpSeq[ph][0])/(f32)(kCpSeq[ph][1]-kCpSeq[ph][0]);
    if(u<=0 || u>=1) return 0;
    return 4.0f*u*(1.0f-u);   /* = 6u(1-u) / 1.5 */
}
/* the sound plan at a sequence tick: gains (0 = off), pitch, emitter positions (authored) */
typedef struct { f32 gain[CP_SND_N]; f32 pitch; f32 pos[CP_SND_N][3]; } CpSndPlan;
static void cpSndPlan(s32 t,CpSndPlan *pl) {
    CpPose P;
    f32 hx=(kCpShaftBox[0]+kCpShaftBox[1])*0.5f,hz=(kCpShaftBox[4]+kCpShaftBox[5])*0.5f,cy,v;
    s32 k;
    memset(pl,0,sizeof *pl);
    cpSeqPose(t>CP_SEQ_END?CP_SEQ_END:t,&P);
    cy=kCpPadPos[2][1]+(f32)(CP_GUN_DROP+P.carr);              /* the carriage, where cpGunPose puts the gun */
    for(k=0;k<CP_SND_N;k++) { pl->pos[k][0]=hx;pl->pos[k][1]=kCpShaftBox[2];pl->pos[k][2]=hz; }   /* hatch plane */
    pl->gain[CP_SND_CLACK]=CP_SND_CLACK_GAIN;   /* used once, when the bolts stop */
    if(t>=CP_SND_HISS_T0 && t<CP_SND_HISS_T1) {
        f32 sp=cpSndSpeed(t,1),e;
        if(cpSndSpeed(t,2)>sp) sp=cpSndSpeed(t,2);
        if(cpSndSpeed(t,3)>sp) sp=cpSndSpeed(t,3);
        e=(f32)(t-CP_SND_HISS_T0+1)/6.0f; if(e>1) e=1;              /* soft valve open */
        v=(f32)(CP_SND_HISS_T1-t)/12.0f; if(v<e) e=v;                /* and close */
        pl->gain[CP_SND_HISS]=CP_SND_HISS_GAIN*(CP_SND_HISS_FLOOR+(1.0f-CP_SND_HISS_FLOOR)*sp)*e;
        if(t>=kCpSeq[3][0]) {   /* ram stroke: from the middle of the telescoping ram */
            pl->pos[CP_SND_HISS][0]=kCpPadPos[2][0];pl->pos[CP_SND_HISS][2]=kCpPadPos[2][2];
            pl->pos[CP_SND_HISS][1]=(cy+kCpShaftBox[3])*0.5f;
        }
    }
    pl->pos[CP_SND_MOTOR][0]=kCpPadPos[2][0];pl->pos[CP_SND_MOTOR][1]=cy;pl->pos[CP_SND_MOTOR][2]=kCpPadPos[2][2];
    pl->pitch=CP_SND_MOTOR_PITCH0;
    if(t>=CP_SND_MOTOR_T0 && t<CP_SND_MOTOR_T1) {
        f32 sp=cpSndSpeed(t,3),e=(f32)(CP_SND_MOTOR_T1-t)/8.0f;
        if(e>1) e=1;
        pl->gain[CP_SND_MOTOR]=CP_SND_MOTOR_GAIN*(CP_SND_MOTOR_FLOOR+(1.0f-CP_SND_MOTOR_FLOOR)*sp)*e;
        pl->pitch=CP_SND_MOTOR_PITCH0+(CP_SND_MOTOR_PITCH1-CP_SND_MOTOR_PITCH0)*sp;
    }
}
static void cpSndPost(s32 k,const f32 *apos,f32 gain) {
    f32 s=get_room_data_float2();
    coord3d pos;
    s32 vol;
    pos.x=apos[0]*s;pos.y=apos[1]*s;pos.z=apos[2]*s;
    vol=(s32)(sub_GAME_7F053894(&pos,400.0f,1100.0f)*gain);
    if(vol<0) vol=0;
    sndCreatePostEvent(s_cpSnd.st[k],AL_SNDP_VOL_EVT,vol);
    portSndApplyPan(s_cpSnd.st[k],&pos);
}
static void cpSndPitch(f32 p) {
    union { f32 f; s32 i; } u;
    if(!s_cpSnd.st[CP_SND_MOTOR] || cpAbs(p-s_cpSnd.pitch)<0.01f) return;
    u.f=p;s_cpSnd.pitch=p;
    sndCreatePostEvent(s_cpSnd.st[CP_SND_MOTOR],AL_SNDP_PITCH_EVT,u.i);   /* the slot AL_SNDP_PITCH_EVT reads as f32 (snd.c sndCreatePitchEvent) */
}
static s32 cpSndStart(s32 k,const f32 *apos,f32 gain) {
    if(s_cpSnd.lastTry[k] && s_cpSnd.ticks-s_cpSnd.lastTry[k]<CP_SND_RETRY_TICKS) return 0;
    s_cpSnd.lastTry[k]=s_cpSnd.ticks;
    s_cpSnd.st[k]=NULL;
    sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr,kCpSndId[k],(ALSoundState *)&s_cpSnd.st[k]);
    if(!s_cpSnd.st[k]) return 0;     /* no free sound state: try again later */
    s_cpSnd.plays[k]++;
    if(k==CP_SND_MOTOR) s_cpSnd.pitch=-1.0f;
    cpSndPost(k,apos,gain);          /* before it starts: sets ->vol/->pan directly */
    if(!s_cpSnd.on[k]) { s_cpSnd.on[k]=1; printf("control_v12: sound %s%s (id %d)\n",kCpSndName[k],kCpSndLoop[k]?" on":"",kCpSndId[k]); }
    return 1;
}
static void cpSndTick(void) {
    PropRecord *bp;
    const char *why=NULL;
    s32 t,k,br,post;
    CpSndPlan pl;
    if(!s_cpLive || lvlGetCurrentStageToLoad()!=LEVELID_CONTROL) { cpSndStopAll("left Control"); return; }
    bp=g_CurrentPlayer?g_CurrentPlayer->prop:NULL;
    if(!bp) { cpSndStopAll("no player"); return; }
    if(s_cpRt.animBad) why="hatch animation off";
    else if(s_cpRt.seqState!=CP_SEQ_RUNNING) why=s_cpRt.seqState==CP_SEQ_DONE?"lift down":"no alarm";
    else if(g_CurrentPlayer->bonddead) why="Bond dead";
    else if(lvlGetControlsLockedFlag()) why="controls locked";
    else if(g_CurrentPlayer->watch_animation_state!=WATCH_ANIMATION_0x0) why="paused";
    else if((br=bp->stan?(s32)bp->stan->room:-1)!=CP_ROOM && br!=85) why="Bond outside room 93/85";
    if(!why && s_cpSnd.bank==0) {
        const char *bw="?";
        s_cpSnd.bank=cpSndBankOk(&bw)?1:-1;
        if(s_cpSnd.bank<0) printf("control_v12: sound off for this stage (%s); hatch and lift run silent\n",bw);
        else printf("control_v12: sound: hatch/lift sounds ready (ids %d %d %d)\n",kCpSndId[0],kCpSndId[1],kCpSndId[2]);
    }
    if(!why && s_cpSnd.bank<0) why="sfx bank";
    t=s_cpRt.seqTick;
    if(why) {
        cpSndStopAll(why);
        if(s_cpRt.seqState==CP_SEQ_RUNNING && t>=CP_SND_CLACK_T) s_cpSnd.clackDone=1;   /* never a late clack */
        s_cpSnd.lastSeqTick=s_cpRt.seqState==CP_SEQ_RUNNING?t:-1;
        return;
    }
    if(g_ClockTimer<=0) return;      /* GE_TICKHZ sub-tick: nothing moved */
    s_cpSnd.ticks+=g_ClockTimer;
    cpSndPlan(t,&pl);
    post=(s_cpSnd.postTick++%CP_SND_POST_TICKS)==0;
    /* bolts: once, on the tick they reach their stops */
    if(!s_cpSnd.clackDone && t>=CP_SND_CLACK_T) {
        s_cpSnd.clackDone=1;
        if(t<CP_SND_CLACK_T+CP_SND_CLACK_LATE) cpSndStart(CP_SND_CLACK,pl.pos[CP_SND_CLACK],pl.gain[CP_SND_CLACK]);
    }
    if(s_cpSnd.st[CP_SND_CLACK] && sndGetPlayingState(s_cpSnd.st[CP_SND_CLACK])==AL_STOPPED) s_cpSnd.st[CP_SND_CLACK]=NULL;
    for(k=CP_SND_HISS;k<=CP_SND_MOTOR;k++) {
        if(pl.gain[k]<=0) { cpSndStop(k,k==CP_SND_HISS?"ram out":"lift down"); continue; }
        if(!s_cpSnd.st[k] || sndGetPlayingState(s_cpSnd.st[k])==AL_STOPPED) { s_cpSnd.st[k]=NULL; cpSndStart(k,pl.pos[k],pl.gain[k]); }
        else if(post) cpSndPost(k,pl.pos[k],pl.gain[k]);
    }
    cpSndPitch(pl.pitch);
    s_cpSnd.lastSeqTick=t;
}
static void cpRuntimeTick(void) {
    f32 dt;
    if(!s_cpLive || lvlGetCurrentStageToLoad()!=LEVELID_CONTROL || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    /* v13 fans: steady when the ventilation runs, spin down after the panel
     * shot. Integrated with the measured fractional tick delta on EVERY tick
     * (sub-field ticks at tickhz > 60 included; 0 while paused/locked), so the
     * angle advances evenly at any frame rate. Drawn by matrix (cpFanMtx). */
    dt=g_GlobalTimerDelta/60.0f;
    if(dt>0) {
        if(s_cpRt.ventOn) s_cpRt.fanSpeed=CP_FAN_DPS;
        else if(s_cpRt.fanSpeed>0) { s_cpRt.fanSpeed-=CP_FAN_DPS/CP_FAN_SPINDOWN*dt; if(s_cpRt.fanSpeed<0) s_cpRt.fanSpeed=0; }
        s_cpRt.fanAng+=s_cpRt.fanSpeed*dt;
        while(s_cpRt.fanAng>=360.0f) s_cpRt.fanAng-=360.0f;
    }
    if(g_ClockTimer<=0) return;                    /* paused / sub-field tick: discrete logic below runs at 60 Hz */
    if(s_cpRt.fanSpeed>0) cpClearImpacts(0,1);
    cpSeqTick();
    cpGunTick();
    cpWreckTick();
    cpLightTick();
    cpLampTick();         /* v23: room 93 lamp level */
    cpAnimApply();
    cpLightApply();
    cpGlowTick();         /* v23: lamp glow sprite */
    cpHumTick();
    cpG3Tick();
    cpAirTick();          /* v14 Part A: lamp flicker, top texts, air shortage */
    cpSentryTick();       /* v14 Part B: the stock roof guns (wrecks on every difficulty, 007 aim) */
    if(s_cpRt.panelAlarm && !alarmIsActive()) s_cpRt.panelAlarm=0;
}
/* control_v16 console "control_luft" (007): every live ventilation unit that
 * still runs is destroyed the normal way (cpVentDestroyed: shutdown, texts,
 * countdown start) and the countdown is put at its end, so the air runs out on
 * the next tick (v14 cpAirStep: "Oxygen depleted" text, Bond's drain). */
static void cpAirNow(void) {
    s32 u,n=0;
    if(!cpIs007() || !s_cpObjRec) { printf("control_v16: control_luft: no ventilation objective (007 only); nothing changed\n"); return; }
    cpVentInit();
    if(s_cpRt.airState>=3) { printf("control_v16: control_luft: the air is already out (state %d)\n",s_cpRt.airState); return; }
    for(u=0;u<s_cpVentN && u<CP_VENT_MAX;u++) if(cpVentUnitLive(u) && !s_cpRt.ventGone[u]) { cpVentDestroyed(u); n++; }
    if(s_cpRt.airState==0) {
        printf("control_v16: control_luft: objective target %d not reached after %d units; nothing more changed\n",s_cpRt.ventTarget,n);
        return;
    }
    s_cpRt.airState=2; s_cpRt.airTick=CP_AIR_DELAY;
    printf("control_v16: control_luft: %d ventilation unit(s) destroyed, countdown skipped: the air runs out now\n",n);
}
/* control_v16 (port_control16.c): the air is out on 007 in a live Control */
s32 portControlAirOut(void) {
    return s_cpLevel && s_cpLive && s_cpObjRec && s_cpRt.airState==3 && cpIs007() && lvlGetCurrentStageToLoad()==LEVELID_CONTROL;
}
s32 portControlSafeRoom(void) { return s_cpSafeRoom; }
s32 portControlExitPad(void) { return s_cpSafeRoom>=0 ? CP_EXIT_PAD : -1; }
void portControlTick(void) {
    cpRuntimeTick();
    cpSndTick();   /* control_v12: also runs while paused, to stop the loops */
    if(!s_cpCmdPend) return;
    {
    s32 c=s_cpCmdPend;
    s_cpCmdPend=0;
    if(!cpInControl()) return;
    if(c==2) cpAirNow(); else cpWachstube();
    }
}

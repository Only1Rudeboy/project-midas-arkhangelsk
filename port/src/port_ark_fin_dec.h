/* Facility Finale: the film door decoder (Rudi t867u), runtime only. The new Door Decoder v3 world prop
 * (PchrdoordecoderZ -> Data/Models/chrdoordecoder[_hq].obj, live HQ/LQ through port_models.c) goes through the
 * decoder-door scene of package 2 as one visible object:
 *   SLOT61  Bond applies the decoder to the door 61/68 (GM-17: at once, while ai_48's 3 s unlock still runs): it sits in the door reader plate on the room-61
 *           face (stock tex 684, the square plate left of the door, 34 x 35 stock), seated flush with its rear socket
 *   HAND    Alec pulls it out of the plate on his way in and carries it in his left hand (attached to the hand node)
 *   SLOT68  inside the bottling room he plugs it into the reader plate on the room-68 face: at that moment the door
 *           locks (the seal), the alarm and the beat loop start
 *   GONE    the package-4 blast of the decoder door takes it with the door (freed, nothing left floating)
 * Each state owns exactly one object; the previous one is freed first. */
#ifndef PORT_ARK_FIN_DEC_H
#define PORT_ARK_FIN_DEC_H
#include <ultra64.h>
struct ChrRecord;
struct ObjectRecord;

enum { FACEND_DEC_NONE, FACEND_DEC_SLOT61, FACEND_DEC_HAND, FACEND_DEC_SLOT68, FACEND_DEC_GONE };

/* the two reader plates (stock tex 684 quads, room 61 face z -2612 / room 68 face z -2628, x 9875..9909,
 * y 93..128): centre stock 9892 / 110.5, as auth (port_ark_geo.h transform) */
#define FACEND_DEC_PLATE_X      1889.27f
#define FACEND_DEC_PLATE_Y      (-6584.12f)
#define FACEND_DEC_PLATE61_Z    (-567.85f)
#define FACEND_DEC_PLATE68_Z    (-570.95f)
#define FACEND_DEC_PLATE_HALF   3.3f        /* half size of the plate, auth (17 stock) */
#define FACEND_DEC_REACH        11.0f       /* Alec stands this far in front of a plate to take / plug it */

typedef struct FacendDecInfo {
    s32 state, n61, nHand, n68, nGone, alive, attached, objs;   /* objs: live decoder objects of ours in the prop list */
    s32 hq;                                   /* 1 the *_hq.obj mesh is active, 0 the low-poly one, -1 stock / none */
    f32 x, y, z;                              /* the live object (auth): the plate seat or Alec's hand */
    f32 seatErr, faceDot, upDot;              /* plate states: socket centre to plate centre (auth), back axis . -n, top . up */
    s32 handNode;                             /* HAND: attached to Alec's model at his left-hand node (Switches[5]) */
    s32 takeT, plugT;                         /* ticks spent at the plate before take / plug */
    s32 seat61T;                              /* GM-17: g_GlobalTimer when it went into the room-61 plate (-1 never) */
    s32 pflags, rooms[4], rbits, flags2, regen, onTicks;   /* + runtime bits, flags2, timetoregen, ticks seen on screen */                     /* plate states: the prop's flags (2 on screen) and its first rooms */
} FacendDecInfo;

void facend_dec_reset(const char *why);                  /* level load / re-arm: frees what is still ours */
void facend_dec_forget(const char *why);                 /* stage unload / level load: drops the pointers, frees nothing */
s32  facend_dec_plug_outside(const char *why);           /* SLOT61 */
s32  facend_dec_alec_take(struct ChrRecord *alec, const char *why);   /* SLOT61 (or none) -> HAND */
s32  facend_dec_alec_plug(struct ChrRecord *alec, const char *why);   /* HAND -> SLOT68 */
void facend_dec_blast(const char *why);                  /* SLOT68 -> GONE */
s32  facend_dec_state(void);
const char *facend_dec_state_name(s32 st);
void facend_dec_spot(s32 inside, f32 *x, f32 *z, f32 *fx, f32 *fz);  /* where Alec stands for a plate, and the plate */
void facend_dec_note_ticks(s32 takeT, s32 plugT);
void facend_dec_info(FacendDecInfo *o);
/* propobj.c chrRenderHeldWeapon: the grip of the decoder in Alec's hand (NULL = not ours, keep the base matrix) */
Mtxf *portArkFinDecoderGrip(struct ObjectRecord *obj, s32 hand, Mtxf *base);
#endif

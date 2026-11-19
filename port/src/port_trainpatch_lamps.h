/* v4x: finale warning lamps only in the Trevelyan wagon (rooms 49-52; Trevelyan
 * chr 0x45 on pad 71 in room 51), on the raised centre ceiling strip, midway
 * between the door/gate frames (room 49 frames x -37/8/24, room 51 frames
 * x -92/-28/29/90, room 52 frames x -26/-6/14). (room, x, ceiling y, z) local */
#define TP_LAMP_N 5
static const s16 kTpLamp[TP_LAMP_N][4] = {{49,-15,22,0},{50,0,22,0},{51,-60,22,0},{51,60,22,0},{52,-16,22,0}};

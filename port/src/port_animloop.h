#ifndef PORT_ANIMLOOP_H
#define PORT_ANIMLOOP_H
/* v28.3 (Main): the ONE place where an animext extra gets its loop. The stored extras carry no loop flag
 * (unk07 = 0), so a cycle started with modelSetAnimation alone froze on its last frame (v28.1 heavy walk).
 * Call portAnimExtStartLoop(model, anim) right after modelSetAnimation for every extra: it looks the anim's id up
 * and loops it (modelSetAnimLooping(model, 0, 16), the stock seam merge) exactly when the Animation Bot's
 * portAnimExtIsLoop(id) says so (b5d2935: 35 36 38 39 41 43 44 49 52 54 58 59 60 62 63 64). Stock anims and
 * one-shots: nothing, returns 0. Needs port_animext.h and model.h (modelSetAnimLooping) before it. */
static inline s32 portAnimExtIdOf(const struct ModelAnimation *a) {
    s32 k;
    if (!a) return -1;
    for (k = 0; k < PORT_ANIMEXT_ANIM_COUNT; k++) if (portAnimExtAnim(k) == a) return k;
    return -1;
}
static inline s32 portAnimExtStartLoop(Model *m, struct ModelAnimation *a) {
    s32 id = portAnimExtIdOf(a);
    if (!m || id < 0 || !portAnimExtIsLoop(id)) return 0;
    modelSetAnimLooping(m, 0.0f, 16.0f);
    return 1;
}
#endif

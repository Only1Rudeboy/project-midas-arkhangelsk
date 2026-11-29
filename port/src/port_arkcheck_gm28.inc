/* GM-28 #11 (Rudi t984u): GE_ARK_FINAUTO=1 - the film finale in NORMAL play, without the console finale.
 * 007, Dam start, ark_gashall (the Facility arrival loadout: the decoder from the arrival, as in a real run), check
 * nothing is armed outside the finale corridor; then Bond at the arrival-side spot of room 61 (pad 100, the spot the
 * full walk uses); from there only pad input: the decoder drawn, the stick to the decoder door, Z. Expected: the
 * machine arms itself (no ark_finale), the decoder is refused until Alec waits ("Wait for Alec."), the vent opens on
 * the approach / the try, Alec climbs out, does the lab, waits at the door; Z opens it, Bond walks in -> the seal.
 * No GE_ARK_FACEND, no console finale, no test door opener, no invincibility. */
static void finautoSpec(void)
{
    extern void portConsoleRunLine(const char *line);
    extern f32 portArkFacendDoorOpenPos(void);
    extern s32 g_PortTrainFire;
    extern s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 next_weapon);
    extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
    f32 p[3], cx, cy, cz, nx, nz, hw, fi, fo; s32 ri, ro;
    FacendPhase ph = facend_phase();
    if (g_PlayerInvincible) { issue("finauto: g_PlayerInvincible is set"); g_PlayerInvincible = 0; }
    if (g_CurrentPlayer->bondhealth < 0.5f) g_CurrentPlayer->bondhealth = 1.0f;   /* 007 lab guards: topped up, not invincible */
    if (g_CurrentPlayer->bonddead) { issue("finauto: Bond died (phase %s, sub %d)", facend_phase_name(ph), K.sub); finish("finauto bond dead"); return; }
    if (ph != K.faLastPh) { lg("finauto: phase %s -> %s at t %d (sub %d, Bond room %d)", facend_phase_name((FacendPhase)K.faLastPh), facend_phase_name(ph), K.total, K.sub, bondRoom()); K.faLastPh = ph; }
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        lg("finauto: typed ark_gashall into the console (the Facility arrival, no finale command)");
        portConsoleRunLine("ark_gashall");
        K.sub = 1; K.t = 0; return;
    case 1:
        if (K.t < 120) return;
        bondAuth(p);
        lg("finauto: after the arrival: Bond %.1f %.1f %.1f room %d, decoder %d, phase %s, auto %d", p[0], p[1], p[2], bondRoom(), bondinvItemAvailable(ITEM_DOORDECODER), facend_phase_name(ph), facend_auto_armed());
        if (!bondinvItemAvailable(ITEM_DOORDECODER)) issue("finauto: no door decoder after the Facility arrival");
        if (bondRoom() != FACEND_ROOM(59) && bondRoom() != FACEND_ROOM(60) && bondRoom() != FACEND_ROOM(61) && ph != FACEND_PHASE_IDLE)
            issue("finauto: the finale armed outside the finale corridor (room %d, phase %s)", bondRoom(), facend_phase_name(ph));
        {   PadRecord *pd = &g_CurrentSetup.pads[ARKS_NP_D + 100]; f32 s = SC();
            if (!placeAt(pd->pos.x / s, pd->pos.y / s + 20, pd->pos.z / s, NULL)) { issue("finauto: no floor at pad 100"); finish("finauto"); return; } }
        currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_DOORDECODER);
        K.sub = 2; K.t = 0; return;
    case 2:
        if (K.t < 30) return;
        bondAuth(p);
        lg("finauto: at the room-61 arrival spot %.1f %.1f %.1f room %d: phase %s, auto %d, hatch zone %d", p[0], p[1], p[2], bondRoom(), facend_phase_name(ph), facend_auto_armed(), facend_hatch_zone_reached());
        if (ph != FACEND_PHASE_HATCH_APPROACH || !facend_auto_armed()) { issue("finauto: the finale did not arm itself in room 61 (phase %s, auto %d)", facend_phase_name(ph), facend_auto_armed()); finish("finauto arm"); return; }
        if (facend_role_chrnum(FACEND_ROLE_ALEC) < 0) issue("finauto: no Alec role after the auto-arm");
        shot("finauto_armed");
        K.sub = 3; K.t = 0; K.wp = 0; return;
    case 3:   /* the stick to the decoder door, then Z (a player tries the decoder at once) */
        if (shotBusy()) return;
        if (!portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) { issue("finauto: no decoder door"); finish("finauto"); return; }
        if (!K.wp) {
            f32 d = frSteer(cx - nx * 36.0f, cz - nz * 36.0f, 1);
            if (d < 2.5f) { g_PortGotoStickY = 0; frSteer(cx, cz, 0); g_PortGotoActive = 0; K.wp = 1; K.t = 0; bondAuth(p); lg("finauto: in front of the door at %.1f %.1f, hatch zone %d", p[0], p[2], facend_hatch_zone_reached()); }
            if (K.t > 10 * TPS) { issue("finauto: could not walk to the decoder door"); finish("finauto door"); }
            return;
        }
        frSteer(cx, cz, 0); g_PortGotoStickY = 0;
        g_PortTrainFire = K.t >= 10 && K.t < 22;   /* one press of Z */
        if (K.t == 90) {
            g_PortGotoActive = 0;
            lg("finauto: Z before Alec waits: door %.2f open, phase %s, hatch zone %d", portArkFacendDoorOpenPos(), facend_phase_name(ph), facend_hatch_zone_reached());
            if (portArkFacendDoorOpenPos() > 0.05f) issue("finauto: the decoder opened the door before Alec waited there (phase %s)", facend_phase_name(ph));
            if (!facend_hatch_zone_reached()) issue("finauto: the vent did not open on the door approach / the decoder try");
            K.sub = 4; K.t = 0; K.wp = 0;
        }
        return;
    case 4:   /* Alec: climb, lab, back to the door */
        g_PortTrainFire = 0;
        if (ph == FACEND_PHASE_WAIT_DECODER && K.t > 60) {
            ChrRecord *a = facend_role_chr(FACEND_ROLE_ALEC);
            f32 s = SC(), d = a ? sqrtf((a->prop->pos.x / s - cx) * (a->prop->pos.x / s - cx) + (a->prop->pos.z / s - cz) * (a->prop->pos.z / s - cz)) : -1.0f;
            if (!portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) return;
            d = a ? sqrtf((a->prop->pos.x / s - cx) * (a->prop->pos.x / s - cx) + (a->prop->pos.z / s - cz) * (a->prop->pos.z / s - cz)) : -1.0f;
            if (d >= 0.0f && d < 40.0f) { lg("finauto: Alec waits at the door (%.1f auth) %.1f s after the try", d, K.t / 60.0f); K.sub = 5; K.t = 0; K.wp = 0; return; }
        }
        if (K.t > 50 * TPS) { issue("finauto: Alec never got to wait at the decoder door (phase %s)", facend_phase_name(ph)); finish("finauto alec"); }
        return;
    case 5:   /* Z again: now it opens */
        if (!portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) return;
        if (!K.wp) {
            f32 d = frSteer(cx - nx * 36.0f, cz - nz * 36.0f, 1);
            if (d < 2.5f || K.t > 6 * TPS) { g_PortGotoStickY = 0; frSteer(cx, cz, 0); g_PortGotoActive = 0; K.wp = 1; K.t = 0; }
            return;
        }
        frSteer(cx, cz, 0); g_PortGotoStickY = 0;
        g_PortTrainFire = K.t >= 10 && (K.t - 10) % 240 < 12;
        if (portArkFacendDoorOpenPos() > 0.05f) { g_PortTrainFire = 0; lg("finauto: the decoder door opens %.2f s after Z (Alec waiting)", K.t / 60.0f); K.sub = 6; K.t = 0; K.wp = 0; return; }
        if (K.t > 25 * TPS) { g_PortTrainFire = 0; issue("finauto: the decoder door did not open with Alec waiting"); finish("finauto door2"); }
        return;
    case 6:   /* through the doorway -> the seal */
        if (portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) {
            f32 b[3], side, lat;
            bondAuth(b);
            side = (b[0] - cx) * nx + (b[2] - cz) * nz;
            lat = -(b[0] - cx) * nz + (b[2] - cz) * nx;
            if (portArkFacendDoorOpenPos() < 0.6f) frSteer(cx, cz, 0);
            else if (side < 4.0f && fabsf(lat) > 4.0f) frSteer(cx - nx * 30.0f, cz - nz * 30.0f, 1);
            else if (side < 40.0f) frSteer(cx + nx * 200.0f, cz + nz * 200.0f, 1);
            else { g_PortGotoActive = 0; g_PortGotoStickY = 0; }
        }
        if (ph >= FACEND_PHASE_SEAL_AND_SPRINT) {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            lg("finauto: SEAL_AND_SPRINT reached in normal play %.1f s after the door opened", K.t / 60.0f);
            shot("finauto_sealed");
            K.sub = 7; K.t = 0; return;
        }
        if (K.t > 30 * TPS) { g_PortGotoActive = 0; g_PortGotoStickY = 0; bondAuth(p); issue("finauto: no seal 30 s after the door opened (phase %s, Bond room %d)", facend_phase_name(ph), bondRoom()); finish("finauto seal"); }
        return;
    case 7:
        if (shotBusy() || K.t < 60) return;
        if (ph < FACEND_PHASE_SEAL_AND_SPRINT) issue("finauto: phase fell back to %s after the seal", facend_phase_name(ph));
        {   extern s32 portArkDoorRestartMax(void); extern s32 portArkFacendKeepOpenActs(void);
            lg("finauto: door sound: most (re)starts of one door within 1 s = %d, keep-open restarts %d", portArkDoorRestartMax(), portArkFacendKeepOpenActs());
            if (portArkDoorRestartMax() > 2) issue("finauto: a door was (re)started %d times within 1 s (stuck sound, #7)", portArkDoorRestartMax()); }
        finish(K.issues ? "finauto issues" : "finauto ok");
        return;
    }
}

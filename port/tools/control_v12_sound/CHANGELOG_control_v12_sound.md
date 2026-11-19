# control_v12 point 1: hatch / lift sounds (branch v12-sound, on c7481f2 = v11)

Positional ROM sounds on the v9 alarm sequence, all difficulties, runtime only
(`port/src/port_controlpatch.c`, block "control_v12: hatch / lift sounds",
`cpSndTick()` called from `portControlTick()`, `cpSndReset()` from
`cpRuntimeReset()`). No geometry, generator or header change.

| sound | ROM id | when (60 Hz seq ticks) | where |
|---|---|---|---|
| bolt clack | `DOOR_LOCK_SFX` 222 (one-shot, 0.23 s, two metallic clicks 55 ms apart) | once at t30 = bolts at their stops (`CP_EV_BOLTS_STOP`) | hatch plane centre |
| hydraulic hiss | `GAS_LEAK_SFX` 193 (held loop, broadband hiss, 99 % > 3 kHz; unused by stock code) | t30..t234 (`LEAF_E_START`..`LIFT_STOP`), gain 0.55 x (0.30 + 0.70 x stroke speed), soft in/out | hatch centre, then the ram middle during the lift |
| carriage motor | `CAMERA_ZOOM_LOOP_SFX` 255 (held loop, small-motor whine; unused by stock code) | t114..t234 (`LIFT_START`..`LIFT_STOP`), gain 0.45 x (0.45 + 0.55 x speed), pitch 0.45..0.70 with carriage speed | the carriage (= the gun's live position) |

Rejected candidates (decoded and analysed): DOOR_SMART_CATCH1 210 (low thud), TRAIN_SLIDE_DOOR_CATCH 192,
GUN_RIFLECOCK 50 (reads as a weapon), GAS_HISS 102 (same sample as 193 but brighter, Facility gas
association), DOOR_HYDRAL_CLOSE/OPEN 218/219 (tonal pump whine, the stock hydraulic doors),
METAL_SLIDE_LOOP 204 (too quiet), HEAVY_SINGLE_LOOP 216 (low drone, clashes with the fan hum),
MAGNETIC_HUM 246 (82 Hz hum, like the fan hum).

Off (every v12 sound stopped at once): sequence not running, Bond not in room 93/85, watch open,
controls locked, Bond dead, other level / patch not live, hatch animation failed closed, sfx bank
not the stock layout (checked once per stage: size, entries, held-loop vs one-shot envelopes).
Loops use the engine back-pointer (sndPlaySfx pending state), so a stage-unload kill or a voice steal
clears the handle; an early-ended loop restarts at most every 15 ticks. Volume = sfx player volume
event (the game's sfx volume setting applies) x distance volume (as the v8 hum), stereo pan via
portSndApplyPan. Pitch via AL_SNDP_PITCH_EVT (float in the s32 slot, as snd.c does).

Logs: `control_v12: sound: hatch/lift sounds ready (ids 222 193 255)`,
`control_v12: sound hatch bolts clack (DOOR_LOCK_SFX) (id 222)`,
`control_v12: sound hydraulic hiss (GAS_LEAK_SFX) on|off (<reason>)`,
`control_v12: sound carriage motor whir (CAMERA_ZOOM_LOOP_SFX) on|off (<reason>)`,
`control_v12: sound off for this stage (<reason>); hatch and lift run silent`.

Tools: `sfx_extract.py` (ROM sfx.ctl/tbl -> WAV, exact port of the port's aspMain ADPCM decoder,
bit-identical to an independent aifc-style decoder), `analyse.py`, `spectro.py`, `preview_mix.py`
(offline mix of the whole sequence). Tests: `test.sh <ROM>` = v11 runtime suite + v12 sound tests
(O0/O2/san) + reruns of the v9/v10/v11 suites.

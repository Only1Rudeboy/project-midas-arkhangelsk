#!/usr/bin/env python3
"""v25fix: SKEL_POSITION (joint 0) and SKEL_BASE (joint 1, the pelvis) share
mtxA channel 0. encode_anim must store the BASE rotation (the one the body is
rendered with); a stock frame (joint 0 == joint 1) must stay bit-exact."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import animfmt  # noqa: E402
from gen_death_common import ROOT, load_stocks  # noqa: E402

bad = 0
for name, doc in load_stocks("death_neck", "idle").items():
    for fr in doc["frames_data"]:
        if fr["joints"][0] != fr["joints"][1]:
            print(f"FAIL {name}: stock frame with joint 0 != joint 1"); bad += 1; break
    want = [list(map(list, fr["joints"])) for fr in doc["frames_data"]]
    for i, fr in enumerate(doc["frames_data"]):
        fr["joints"][1] = [(0x2000 + 64 * i) & 0xFFFF, 0x1234, (0xE000 - 32 * i) & 0xFFFF]
        fr["joints"][0] = [0, 0, 0]  # POSITION never carries the pelvis
    enc = animfmt.encode_anim(doc, preserve_padding=False)
    width = doc["angle_bits"]
    fbytes = doc["frame_bits"] >> 3
    mask = (0xFFFF << (16 - width)) & 0xFFFF
    for i, fr in enumerate(doc["frames_data"]):
        src = enc["frames"][i * fbytes:(i + 1) * fbytes]
        got = [animfmt.read_angle(src, width, k * width) for k in range(3)]
        exp = [v & mask for v in fr["joints"][1]]
        if [g & mask for g in got] != exp:
            print(f"FAIL {name} frame {i}: channel 0 = {got}, want BASE {exp}"); bad += 1; break
    else:
        print(f"PASS {name}: authored BASE rotation stored on channel 0 ({len(want)} frames)")
if bad:
    sys.exit(1)
print("base channel PASS")

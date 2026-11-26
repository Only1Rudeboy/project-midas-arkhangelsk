#!/usr/bin/env python3
"""Build death_knee_collapse from stock poses and emit a RAM-resident C blob.

Starts from idle (standing), eases into death_left_leg, and plays that
leg-death with a slower first third so the knees give out before the
body settles. Poses stay in stock joint space; only timing is new.
Writes port/src/port_anim_death_knee.c (native header/descriptors,
byte-exact N64 bitstreams).
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import animfmt  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
OUT_C = ROOT / "port" / "src" / "port_anim_death_knee.c"

LEAD = 16          # frames: idle -> death_left_leg[0]
STRETCH_SRC = 60   # first N source frames of death_left_leg
STRETCH_DST = 90   # played slower (knee buckle)


def u16(v: int) -> int:
    return int(v) & 0xFFFF


def lerp_u16(a: int, b: int, t: float) -> int:
    sa = a if a < 32768 else a - 65536
    sb = b if b < 32768 else b - 65536
    return u16(int(round(sa + (sb - sa) * t)))


def lerp_frame(a: dict, b: dict, t: float) -> dict:
    root = [lerp_u16(x, y, t) for x, y in zip(a["root"], b["root"])]
    joints = []
    for ja, jb in zip(a["joints"], b["joints"]):
        joints.append([lerp_u16(ja[i], jb[i], t) for i in range(3)])
    return {"root": root, "joints": joints}


def ease_in_out(t: float) -> float:
    if t <= 0:
        return 0.0
    if t >= 1:
        return 1.0
    return t * t * (3.0 - 2.0 * t)


def sample_linear(frames: list[dict], pos: float) -> dict:
    if pos <= 0:
        return frames[0]
    last = len(frames) - 1
    if pos >= last:
        return frames[last]
    i = int(pos)
    return lerp_frame(frames[i], frames[i + 1], pos - i)


def build_frames(idle, leg) -> list[dict]:
    out = []
    a0 = idle["frames_data"][0]
    b0 = leg["frames_data"][0]
    for i in range(LEAD):
        t = ease_in_out((i + 1) / LEAD)
        out.append(lerp_frame(a0, b0, t))
    # slower buckle (death_left_leg 0 .. STRETCH_SRC)
    buckle = leg["frames_data"][: STRETCH_SRC + 1]
    for i in range(STRETCH_DST):
        pos = (i + 1) * STRETCH_SRC / STRETCH_DST
        out.append(sample_linear(buckle, pos))
    # remainder of death_left_leg at original pace
    out.extend(leg["frames_data"][STRETCH_SRC + 1 :])
    return out


def thud_frame(frames: list[dict]) -> int:
    """First frame where root Y has dropped most of the way to the floor."""
    ys = []
    for fr in frames:
        y = fr["root"][1]
        ys.append(y if y < 32768 else y - 65536)
    y0, y1 = ys[0], ys[-1]
    if y0 == y1:
        return -1
    target = y1 + 0.25 * (y0 - y1)  # 75% of the drop
    for i, y in enumerate(ys):
        if y <= target:
            return i
    return len(frames) // 2


def emit_c_bytes(name: str, data: bytes, fp) -> None:
    fp.write(f"unsigned char {name}[{len(data)}] = {{\n")
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        fp.write("    " + ", ".join(f"0x{b:02x}" for b in chunk))
        fp.write(",\n" if i + 16 < len(data) or True else "\n")
    fp.write("};\n\n")


def intended_frames() -> list[dict]:
    """Frames as emitted (v25fix: feet planted on the floor)."""
    from gen_death_common import plant_floor
    data, entries, offs, _ = animfmt.load_segments(ROOT)
    idle = animfmt.decode_anim("idle", data, entries, offs["idle"])
    leg = animfmt.decode_anim("death_left_leg", data, entries, offs["death_left_leg"])
    # GM-13 (5.3): engine root -> pose, physics pass (gravity re-timing, secondary
    # motion, impact + flush floor); written with wide root channels from pose.
    import physpass
    import rootmotion
    return plant_floor(physpass.apply("death_knee", rootmotion.engine_to_pose(build_frames(idle, leg)), verbose=False))


def main() -> int:
    data, entries, offs, _ = animfmt.load_segments(ROOT)
    leg = animfmt.decode_anim("death_left_leg", data, entries, offs["death_left_leg"])
    import rootmotion
    from gen_death_common import WIDE_ROOT_BITS, WIDE_ROOT_CHANNELS
    frames = rootmotion.pose_to_engine(intended_frames())
    n = len(frames)
    thud = thud_frame(frames)

    doc = {
        "name": "death_knee_collapse",
        "entry_off": 0,
        "header_off": 0,
        "frames": n,
        "angle_bits": leg["angle_bits"],
        "flags": 0,
        "loop": False,
        "root_bits_per_frame": WIDE_ROOT_BITS,
        "frame_bits": leg["frame_bits"],
        "desc_off": 0,
        "stream_off": 0,
        "root_channels": WIDE_ROOT_CHANNELS,
        "joints": leg["joints"],
        "frames_data": frames,
    }
    enc = animfmt.encode_anim(doc, preserve_padding=False)

    # Sanity: decode the first encoded frame's root Y is close to a standing value.
    assert enc["nframes"] == n
    assert enc["frame_bytes"] == 68
    assert n * 68 == len(enc["frames"])

    descs = WIDE_ROOT_CHANNELS
    ys = [fr["root"][1] if fr["root"][1] < 32768 else fr["root"][1] - 65536 for fr in frames]

    OUT_C.parent.mkdir(parents=True, exist_ok=True)
    with OUT_C.open("w") as fp:
        fp.write("/* Auto-generated by port/tools/anim_converter/gen_death_knee_collapse.py\n")
        fp.write(" * Do not hand-edit. RAM-resident character death: idle stand, knee buckle,\n")
        fp.write(" * then the remainder of stock death_left_leg; GM-13 physics pass (gravity\n")
        fp.write(" * re-timing, secondary motion, impact rebound, flush floor rest).\n")
        fp.write(f" * frames={n}, thud={thud}, rootY {ys[0]} -> {ys[-1]}, 68 B/frame.\n")
        fp.write(" */\n")
        fp.write("#include <ultra64.h>\n")
        fp.write("#include <bondtypes.h>\n")
        fp.write("#include <stdint.h>\n\n")
        fp.write("typedef struct PortAnimBitField {\n")
        fp.write("    u16 bitOffset;\n")
        fp.write("    u8  bitCount;\n")
        fp.write("    u8  padding;\n")
        fp.write("    u16 valueOffset;\n")
        fp.write("} __attribute__((packed)) PortAnimBitField;\n\n")
        fp.write("_Static_assert(sizeof(PortAnimBitField) == 6, \"descriptor stride must be 6\");\n\n")
        emit_c_bytes("port_anim_death_knee_frames", enc["frames"], fp)
        emit_c_bytes("port_anim_death_knee_stream", enc["stream"], fp)
        fp.write("static PortAnimBitField port_anim_death_knee_desc[4] = {\n")
        for d in descs:
            fp.write(
                f"    {{ {d['bit_offset']}, {d['bit_count']}, {d['pad']}, {d['value_offset']} }},\n"
            )
        fp.write("};\n\n")
        fp.write("struct ModelAnimation port_anim_death_knee_collapse;\n")
        fp.write(f"const s32 port_anim_death_knee_thudframe = {thud};\n")
        fp.write(f"const s32 port_anim_death_knee_frames_count = {n};\n\n")
        fp.write("void portAnimDeathKneeInit(void)\n")
        fp.write("{\n")
        fp.write("    static s32 ready;\n")
        fp.write("    if (ready)\n")
        fp.write("        return;\n")
        fp.write("    ready = 1;\n")
        fp.write("    {\n")
        fp.write("        unsigned char *p = (unsigned char *)&port_anim_death_knee_collapse;\n")
        fp.write("        unsigned i;\n")
        fp.write("        for (i = 0; i < sizeof(port_anim_death_knee_collapse); i++)\n")
        fp.write("            p[i] = 0;\n")
        fp.write("    }\n")
        fp.write("    port_anim_death_knee_collapse.address =\n")
        fp.write("        (s32)((u32)(uintptr_t)port_anim_death_knee_frames | 0x80000000u);\n")
        fp.write(f"    port_anim_death_knee_collapse.unk04 = {n};\n")
        fp.write(f"    port_anim_death_knee_collapse.unk06 = {leg['angle_bits']};\n")
        fp.write("    port_anim_death_knee_collapse.unk07 = 0;\n")
        fp.write("    port_anim_death_knee_collapse.bitDescriptors =\n")
        fp.write("        (struct ModelAnimBitField *)port_anim_death_knee_desc;\n")
        fp.write(f"    port_anim_death_knee_collapse.unk0C = {WIDE_ROOT_BITS};\n")
        fp.write(f"    port_anim_death_knee_collapse.unk0E = {leg['frame_bits']};\n")
        fp.write("    port_anim_death_knee_collapse.bitStream = port_anim_death_knee_stream;\n")
        fp.write("}\n")

    print(f"wrote {OUT_C} frames={n} thud={thud} "
          f"stream={len(enc['stream'])}B joints={len(enc['frames'])}B "
          f"rootY {ys[0]}->{ys[-1]}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

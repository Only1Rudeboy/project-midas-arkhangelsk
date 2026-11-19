#!/usr/bin/env python3
"""Shared helpers for authoring RAM-resident death animations."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import animfmt  # noqa: E402
from anim_fk import s16, u16_wrap  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
PORT_SRC = ROOT / "port" / "src"

# 16-bit root channels (no sign-extend on read) so mixed/procedural
# values cannot clip the way stock 6-10 bit fields can.
WIDE_ROOT_CHANNELS = [
    {"bit_offset": 0, "bit_count": 16, "pad": 0, "value_offset": 0},
    {"bit_offset": 16, "bit_count": 16, "pad": 0, "value_offset": 0},
    {"bit_offset": 32, "bit_count": 16, "pad": 0, "value_offset": 0},
    {"bit_offset": 48, "bit_count": 16, "pad": 0, "value_offset": 0},
]
WIDE_ROOT_BITS = 64

LOWER_JOINTS = {10, 11, 12, 13, 14, 15}  # hips, knees, ankles
UPPER_JOINTS = set(range(16)) - LOWER_JOINTS


def lerp_s16(a: int, b: int, t: float) -> int:
    """Lerp a signed 16-bit translation (root X/Y/Z)."""
    sa = s16(a)
    sb = s16(b)
    return u16_wrap(int(round(sa + (sb - sa) * t)))


def lerp_u16(a: int, b: int, t: float) -> int:
    """Lerp a wrapped u16 angle along the shortest arc."""
    da = ((int(b) - int(a) + 32768) & 0xFFFF) - 32768
    return u16_wrap(int(round(int(a) + da * t)))


def lerp_frame(a: dict, b: dict, t: float) -> dict:
    root = [lerp_s16(x, y, t) for x, y in zip(a["root"], b["root"])]
    joints = []
    for ja, jb in zip(a["joints"], b["joints"]):
        joints.append([lerp_u16(ja[i], jb[i], t) for i in range(3)])
    return {"root": root, "joints": joints}


def mix_joints(a: dict, b: dict, t: float, which: set[int]) -> dict:
    """Lerp joints in `which` from a toward b; keep the rest from a. Root from a."""
    root = list(a["root"])
    joints = []
    for i, (ja, jb) in enumerate(zip(a["joints"], b["joints"])):
        if i in which:
            joints.append([lerp_u16(ja[k], jb[k], t) for k in range(3)])
        else:
            joints.append(list(ja))
    return {"root": root, "joints": joints}


def copy_frame(fr: dict) -> dict:
    return {
        "root": list(fr["root"]),
        "joints": [list(j) for j in fr["joints"]],
    }


def ease_in_out(t: float) -> float:
    if t <= 0:
        return 0.0
    if t >= 1:
        return 1.0
    return t * t * (3.0 - 2.0 * t)


def ease_in(t: float) -> float:
    if t <= 0:
        return 0.0
    if t >= 1:
        return 1.0
    return t * t


def ease_out(t: float) -> float:
    if t <= 0:
        return 0.0
    if t >= 1:
        return 1.0
    return 1.0 - (1.0 - t) * (1.0 - t)


def sample_linear(frames: list[dict], pos: float) -> dict:
    if pos <= 0:
        return copy_frame(frames[0])
    last = len(frames) - 1
    if pos >= last:
        return copy_frame(frames[last])
    i = int(pos)
    return lerp_frame(frames[i], frames[i + 1], pos - i)


def stretch(frames: list[dict], n: int, ease=None) -> list[dict]:
    if n <= 1:
        return [copy_frame(frames[0])]
    out = []
    last = len(frames) - 1
    for i in range(n):
        t = i / (n - 1)
        if ease:
            t = ease(t)
        out.append(sample_linear(frames, t * last))
    return out


def root_y(fr: dict) -> int:
    return s16(fr["root"][1])


def set_root_y(fr: dict, y: int) -> None:
    fr["root"][1] = u16_wrap(int(round(y)))


def set_root_xyz(fr: dict, x: float, y: float, z: float) -> None:
    fr["root"][0] = u16_wrap(int(round(x)))
    fr["root"][1] = u16_wrap(int(round(y)))
    fr["root"][2] = u16_wrap(int(round(z)))


def thud_frame(frames: list[dict]) -> int:
    ys = [root_y(fr) for fr in frames]
    y0, y1 = ys[0], ys[-1]
    if y0 == y1:
        return -1
    target = y1 + 0.25 * (y0 - y1)
    for i, y in enumerate(ys):
        if y <= target:
            return i
    return len(frames) // 2


def load_stocks(*names: str) -> dict:
    data, entries, offs, _ = animfmt.load_segments(ROOT)
    out = {}
    for n in names:
        if n not in offs:
            raise KeyError(n)
        out[n] = animfmt.decode_anim(n, data, entries, offs[n])
    return out


def template_from(stock: dict, frames: list[dict]) -> dict:
    return {
        "name": "custom",
        "entry_off": 0,
        "header_off": 0,
        "frames": len(frames),
        "angle_bits": stock["angle_bits"],
        "flags": 0,
        "loop": False,
        "root_bits_per_frame": WIDE_ROOT_BITS,
        "frame_bits": stock["frame_bits"],
        "desc_off": 0,
        "stream_off": 0,
        "root_channels": WIDE_ROOT_CHANNELS,
        "joints": stock["joints"],
        "frames_data": frames,
    }


def emit_c_bytes(name: str, data: bytes, fp) -> None:
    fp.write(f"unsigned char {name}[{len(data)}] = {{\n")
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        fp.write("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
    fp.write("};\n\n")


def emit_c_anim(
    *,
    out_c: Path,
    script: str,
    comment: str,
    symbol: str,
    init_fn: str,
    frames: list[dict],
    stock: dict,
    root_space: str,
) -> dict:
    """root_space: "pose" = frames carry absolute root X/Z + yaw (keyanim,
    timber pins); they are converted to the engine's per-frame deltas
    (rootmotion.pose_to_engine) before encoding. "engine" = frames already
    carry per-frame deltas (stock-derived generators); written as is."""
    import rootmotion  # noqa: E402
    if root_space not in ("pose", "engine"):
        raise ValueError(f"root_space must be 'pose' or 'engine', not {root_space!r}")
    n = len(frames)
    thud = thud_frame(frames)
    pose_frames = frames
    if root_space == "pose":
        frames = rootmotion.pose_to_engine(frames)
    doc = template_from(stock, frames)
    enc = animfmt.encode_anim(doc, preserve_padding=False)
    assert enc["nframes"] == n
    assert enc["frame_bytes"] == 68
    assert n * 68 == len(enc["frames"])
    ys = [root_y(fr) for fr in frames]
    out_c.parent.mkdir(parents=True, exist_ok=True)
    with out_c.open("w") as fp:
        fp.write(f"/* Auto-generated by {script}\n")
        fp.write(" * Do not hand-edit.\n")
        fp.write(f" * {comment}\n")
        fp.write(f" * frames={n}, thud={thud}, rootY {ys[0]} -> {ys[-1]}, 68 B/frame.\n")
        if root_space == "pose":
            pm = rootmotion.pose_metrics(pose_frames)
            fp.write(
                " * Root X/Z/yaw: per-frame engine deltas (converted from the authored pose;\n"
                f" *   intended travel {pm['net']:.1f} net / {pm['path']:.1f} path, yaw {pm['yaw_total']:.1f} deg at guard scale).\n"
            )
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
        fp.write('_Static_assert(sizeof(PortAnimBitField) == 6, "descriptor stride must be 6");\n\n')
        emit_c_bytes(f"{symbol}_frames", enc["frames"], fp)
        emit_c_bytes(f"{symbol}_stream", enc["stream"], fp)
        fp.write(f"static PortAnimBitField {symbol}_desc[4] = {{\n")
        for d in WIDE_ROOT_CHANNELS:
            fp.write(
                f"    {{ {d['bit_offset']}, {d['bit_count']}, {d['pad']}, {d['value_offset']} }},\n"
            )
        fp.write("};\n\n")
        fp.write(f"struct ModelAnimation {symbol};\n")
        fp.write(f"const s32 {symbol}_thudframe = {thud};\n")
        fp.write(f"const s32 {symbol}_frames_count = {n};\n\n")
        fp.write(f"void {init_fn}(void)\n")
        fp.write("{\n")
        fp.write("    static s32 ready;\n")
        fp.write("    if (ready)\n")
        fp.write("        return;\n")
        fp.write("    ready = 1;\n")
        fp.write("    {\n")
        fp.write(f"        unsigned char *p = (unsigned char *)&{symbol};\n")
        fp.write("        unsigned i;\n")
        fp.write(f"        for (i = 0; i < sizeof({symbol}); i++)\n")
        fp.write("            p[i] = 0;\n")
        fp.write("    }\n")
        fp.write(f"    {symbol}.address =\n")
        fp.write(f"        (s32)((u32)(uintptr_t){symbol}_frames | 0x80000000u);\n")
        fp.write(f"    {symbol}.unk04 = {n};\n")
        fp.write(f"    {symbol}.unk06 = {stock['angle_bits']};\n")
        fp.write(f"    {symbol}.unk07 = 0;\n")
        fp.write(f"    {symbol}.bitDescriptors =\n")
        fp.write(f"        (struct ModelAnimBitField *){symbol}_desc;\n")
        fp.write(f"    {symbol}.unk0C = {WIDE_ROOT_BITS};\n")
        fp.write(f"    {symbol}.unk0E = {stock['frame_bits']};\n")
        fp.write(f"    {symbol}.bitStream = {symbol}_stream;\n")
        fp.write("}\n")
    info = {
        "name": symbol,
        "frames": n,
        "thud": thud,
        "y0": ys[0],
        "y1": ys[-1],
        "path": out_c,
        "frames_data": frames,
        "pose_frames": pose_frames,
        "root_space": root_space,
    }
    print(
        f"wrote {out_c} frames={n} thud={thud} "
        f"stream={len(enc['stream'])}B joints={len(enc['frames'])}B "
        f"rootY {ys[0]}->{ys[-1]}"
    )
    return info


def plant_floor(frames: list[dict]) -> list[dict]:
    """v25fix: foot mesh of the oliveguard body >= footplant.FOOT_TOL on every
    frame as stored (ankle joints only; see footplant.plant_feet_full)."""
    from anim_fk import load_guard_skeleton
    from footplant import load_part_vertices, plant_feet_full
    model = ROOT / "assets/obseg/chr/oliveguard/Model.c"
    return plant_feet_full(frames, load_guard_skeleton(model), load_part_vertices(model),
                           load_stocks("idle")["idle"]["angle_bits"])

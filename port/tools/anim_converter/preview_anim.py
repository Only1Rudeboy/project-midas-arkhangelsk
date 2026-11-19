#!/usr/bin/env python3
"""Render a character animation as a stick/capsule preview.

Uses the oliveguard Model.c group tree (JointID, Origin, parent) and the
same matrix construction as src/game/model.c / matrixmath.c:

  header:  T(root) * Ry(yaw)
  joint:   parent * T(origin) * Rxyz(anim euler)

Euler comes from the codec's left-justified u16 angles
(angle * 2pi / 65536), matching modelAnimReadBitsAsU16Angle +
sub_GAME_7F06DEC0. Root translation and yaw: the channels hold per-frame
engine deltas (v25, rootmotion.py); load_named integrates them into a pose
the way the game loop does (rootmotion.engine_to_pose).

Default playback is 30 fps (stock death StruckAnim speed 0.5 at 60 Hz).
"""
from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import animfmt  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
OLIVEGUARD = ROOT / "assets" / "obseg" / "chr" / "oliveguard" / "Model.c"

TAU = 6.2831855
U16 = 65536.0
PLAYBACK_FPS = 30  # 0.5 frames/tick * 60 Hz

# JointID -> display name (from the oliveguard group tree, not animfmt labels)
JOINT_NAME = {
    1: "BASE",
    2: "BACK",
    3: "NECK",
    4: "RT_SHOULDER",
    5: "LF_SHOULDER",
    6: "RT_ELBOW",
    7: "LF_ELBOW",
    8: "RT_WRIST",
    9: "LF_WRIST",
    10: "RT_HIP",
    11: "LF_HIP",
    12: "RT_KNEE",
    13: "LF_KNEE",
    14: "RT_ANKLE",
    15: "LF_ANKLE",
}

# Left / right / spine for colouring (left = character's left = -X in bind).
LEFT = {5, 7, 9, 11, 13, 15}
RIGHT = {4, 6, 8, 10, 12, 14}
SPINE = {1, 2, 3}

COL_BG = (18, 18, 22)
COL_GROUND = (80, 80, 88)
COL_SPINE = (230, 230, 235)
COL_LEFT = (236, 140, 64)
COL_RIGHT = (64, 196, 220)
COL_JOINT = (250, 250, 252)
COL_HEAD = (240, 220, 180)
COL_LABEL = (180, 180, 188)
COL_TITLE = (230, 230, 230)


def s16(v: int) -> int:
    v = int(v) & 0xFFFF
    return v - 65536 if v >= 32768 else v


def u16_to_rad(v: int) -> float:
    return (int(v) & 0xFFFF) * TAU / U16


# ---------------------------------------------------------------------------
# Matrices, matching matrixmath.c (m[col][row], translation in m[3])
# ---------------------------------------------------------------------------

def mat_identity():
    return [
        [1.0, 0.0, 0.0, 0.0],
        [0.0, 1.0, 0.0, 0.0],
        [0.0, 0.0, 1.0, 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ]


def mat_pos_ry(pos, angle):
    c, s = math.cos(angle), math.sin(angle)
    return [
        [c, 0.0, -s, 0.0],
        [0.0, 1.0, 0.0, 0.0],
        [s, 0.0, c, 0.0],
        [float(pos[0]), float(pos[1]), float(pos[2]), 1.0],
    ]


def mat_pos_rxyz(pos, rot):
    """matrix_4x4_set_rotation_around_xyz then set_position."""
    ax, ay, az = rot
    cx, sx = math.cos(ax), math.sin(ax)
    cy, sy = math.cos(ay), math.sin(ay)
    cz, sz = math.cos(az), math.sin(az)
    sin_x_sin_z = sx * sz
    cos_x_sin_z = cx * sz
    sin_x_cos_z = sx * cz
    cos_x_cos_z = cx * cz
    return [
        [cy * cz, cy * sz, -sy, 0.0],
        [(sin_x_cos_z * sy) - cos_x_sin_z, (sin_x_sin_z * sy) + cos_x_cos_z, sx * cy, 0.0],
        [(cos_x_cos_z * sy) + sin_x_sin_z, (cos_x_sin_z * sy) - sin_x_cos_z, cx * cy, 0.0],
        [float(pos[0]), float(pos[1]), float(pos[2]), 1.0],
    ]


def mat_mul(lhs, rhs):
    """matrix_4x4_multiply_homogeneous(parent, local, dst)."""
    r = mat_identity()
    for i in range(3):
        for j in range(4):
            v = lhs[0][i] * rhs[j][0] + lhs[1][i] * rhs[j][1] + lhs[2][i] * rhs[j][2]
            if j == 3:
                v += lhs[3][i]
            r[j][i] = v
    return r


def mat_pos(m):
    return (m[3][0], m[3][1], m[3][2])


def mat_axis_y(m):
    """Local +Y in world (column 1)."""
    return (m[1][0], m[1][1], m[1][2])


# ---------------------------------------------------------------------------
# Skeleton from oliveguard Model.c
# ---------------------------------------------------------------------------

def load_guard_skeleton(path: Path) -> list[dict]:
    import re

    text = path.read_text()
    groups = {}
    for m in re.finditer(
        r"ModelRoData_GroupRecord (GroupRecord_\w+)\s*=\s*\{(.*?)\};",
        text,
        re.S,
    ):
        body = m.group(2)
        origin = re.search(r"\{([^}]+)\},\s*//origin", body)
        jid = re.search(r"(0x[0-9A-Fa-f]+),\s*//JointID", body)
        if not origin or not jid:
            raise RuntimeError(f"parse failed for {m.group(1)}")
        xyz = [float(t.strip()) for t in origin.group(1).split(",")]
        groups[m.group(1)] = {"jid": int(jid.group(1), 16), "origin": tuple(xyz)}

    nodes = {}
    for m in re.finditer(r"ModelNode (ModelNode_\w+) = \{([^}]+)\};", text):
        parts = [p.strip() for p in m.group(2).split(",")]
        op = parts[0]
        is_group = "GROUP" in op or op in ("0x0102", "0x102")
        if not is_group and "HEADER" not in op:
            continue
        nodes[m.group(1)] = {
            "op": op,
            "data": parts[1].lstrip("&"),
            "parent": None if parts[2] == "NULL" else parts[2].lstrip("&"),
            "child": None if parts[5] == "NULL" else parts[5].lstrip("&"),
            "is_group": is_group,
        }

    bones = []
    for n, nd in nodes.items():
        if not nd["is_group"]:
            continue
        g = groups[nd["data"]]
        parent_jid = 0  # 0 = header / root motion
        p = nd["parent"]
        while p and p in nodes:
            if nodes[p]["is_group"]:
                parent_jid = groups[nodes[p]["data"]]["jid"]
                break
            p = nodes[p]["parent"]
        bones.append(
            {
                "jid": g["jid"],
                "parent": parent_jid,
                "origin": g["origin"],
                "name": JOINT_NAME.get(g["jid"], f"J{g['jid']}"),
            }
        )
    bones.sort(key=lambda b: b["jid"])
    if len(bones) != 15:
        raise RuntimeError(f"expected 15 joints, got {len(bones)}")
    return bones


# ---------------------------------------------------------------------------
# Forward kinematics
# ---------------------------------------------------------------------------

def frame_root(fr: dict) -> tuple[tuple[float, float, float], float]:
    r = fr["root"]
    pos = (float(s16(r[0])), float(s16(r[1])), float(s16(r[2])))
    yaw = u16_to_rad(r[3])
    return pos, yaw


def frame_eulers(fr: dict) -> dict[int, tuple[float, float, float]]:
    out = {}
    for jid in range(1, 16):
        e = fr["joints"][jid]
        out[jid] = (u16_to_rad(e[0]), u16_to_rad(e[1]), u16_to_rad(e[2]))
    return out


def fk_frame(bones, fr) -> dict[int, tuple[float, float, float]]:
    """World positions for JointIDs 1-15, plus a synthetic head tip (jid 16)."""
    pos, yaw = frame_root(fr)
    eulers = frame_eulers(fr)
    mats = {0: mat_pos_ry(pos, yaw)}
    world = {}
    by_id = {b["jid"]: b for b in bones}
    # parents have lower JointIDs in this tree (root=1, then 2/10/11, ...)
    for b in bones:
        parent = mats[b["parent"]]
        local = mat_pos_rxyz(b["origin"], eulers[b["jid"]])
        w = mat_mul(parent, local)
        mats[b["jid"]] = w
        world[b["jid"]] = mat_pos(w)
    # Head sits above the neck along the neck's local +Y (bind offset was +Y).
    ny = mat_axis_y(mats[3])
    npos = world[3]
    head_len = 140.0
    world[16] = (npos[0] + ny[0] * head_len, npos[1] + ny[1] * head_len, npos[2] + ny[2] * head_len)
    return world


# ---------------------------------------------------------------------------
# Drawing
# ---------------------------------------------------------------------------

def bone_color(jid: int):
    if jid in LEFT:
        return COL_LEFT
    if jid in RIGHT:
        return COL_RIGHT
    return COL_SPINE


def collect_bounds(seqs: list[list[dict[int, tuple]]]):
    xs, ys, zs = [], [], []
    for seq in seqs:
        for fr in seq:
            for x, y, z in fr.values():
                xs.append(x)
                ys.append(y)
                zs.append(z)
    return min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)


def make_cameras(bounds, pane_w, pane_h, margin=28):
    xmin, xmax, ymin, ymax, zmin, zmax = bounds
    # Include the ground line.
    ymin = min(ymin, 0.0)
    ymax = max(ymax, 80.0)
    # Front: X/Y, Side: Z/Y. Same pixels-per-unit, shared Y.
    def span(a, b, pad=0.08):
        d = max(b - a, 1.0)
        return a - d * pad, b + d * pad

    xmin, xmax = span(xmin, xmax)
    zmin, zmax = span(zmin, zmax)
    ymin, ymax = span(ymin, ymax)
    usable_w = pane_w - 2 * margin
    usable_h = pane_h - 2 * margin - 18
    sx = usable_w / max(xmax - xmin, 1.0)
    sz = usable_w / max(zmax - zmin, 1.0)
    sy = usable_h / max(ymax - ymin, 1.0)
    scale = min(sx, sz, sy)

    def front(p):
        x, y, _z = p
        px = margin + (x - xmin) * scale
        py = pane_h - margin - 8 - (y - ymin) * scale
        return px, py

    def side(p):
        _x, y, z = p
        # Looking toward +X: +Z to the right.
        px = margin + (z - zmin) * scale
        py = pane_h - margin - 8 - (y - ymin) * scale
        return px, py

    def ground_front():
        y = pane_h - margin - 8 - (0.0 - ymin) * scale
        return margin, y, pane_w - margin, y

    def ground_side():
        y = pane_h - margin - 8 - (0.0 - ymin) * scale
        return margin, y, pane_w - margin, y

    return front, side, ground_front, ground_side, scale


def draw_capsule(draw, a, b, color, width):
    draw.line([a, b], fill=color, width=width)
    r = max(2, width // 2 + 1)
    for p in (a, b):
        draw.ellipse((p[0] - r, p[1] - r, p[0] + r, p[1] + r), fill=color)



def _v3_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _v3_cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _v3_norm(a):
    l = math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def _stump_basis(world):
    """Local +Y along neck->head; X across the shoulders."""
    neck = world[3]
    head = world[16]
    yaxis = _v3_norm(_v3_sub(head, neck))
    across = _v3_sub(world[4], world[5])  # RT_SHOULDER - LF_SHOULDER
    xaxis = _v3_cross(yaxis, across)
    if (xaxis[0] * xaxis[0] + xaxis[1] * xaxis[1] + xaxis[2] * xaxis[2]) < 1e-4:
        xaxis = _v3_cross(yaxis, (1.0, 0.0, 0.0))
        if (xaxis[0] * xaxis[0] + xaxis[1] * xaxis[1] + xaxis[2] * xaxis[2]) < 1e-4:
            xaxis = _v3_cross(yaxis, (0.0, 0.0, 1.0))
    xaxis = _v3_norm(xaxis)
    zaxis = _v3_norm(_v3_cross(xaxis, yaxis))
    return neck, xaxis, yaxis, zaxis


_STUMP_GEOM = None


def _stump_geom():
    global _STUMP_GEOM
    if _STUMP_GEOM is None:
        from gen_golden_stump import build_geom  # noqa: E402
        _STUMP_GEOM = build_geom()
    return _STUMP_GEOM


def _s3_sim(frame_i, neck, floor_y=70.0):
    """Offline stand-in for the port-side gib / pool physics (2 ticks / preview frame)."""
    import random
    rng = random.Random(7)
    grav, rest, fric = 1.35, 0.38, 0.55
    ticks = max(0, int(frame_i or 0)) * 2
    gibs = []
    # Initial heavy burst of 10, plus light spurts every 5 ticks for 75 ticks.
    events = [(0, 10, 18.0)]
    t = 5
    while t < 75:
        events.append((t, 3, 9.0))
        t += 5
    for ev_t, n, speed in events:
        if ev_t > ticks:
            break
        for i in range(n):
            typ = (i & 1) if (n >= 8 and i < 3) else (2 if i < 8 else 3)
            g = {
                "type": typ,
                "x": neck[0] + (rng.random() * 2 - 1) * 8,
                "y": neck[1] + rng.random() * 10,
                "z": neck[2] + (rng.random() * 2 - 1) * 8,
                "vx": (rng.random() * 2 - 1) * speed,
                "vy": (0.35 + rng.random() * 0.85) * speed,
                "vz": (rng.random() * 2 - 1) * speed,
                "age": 0,
                "settled": False,
                "alpha": 255,
            }
            left = ticks - ev_t
            for _ in range(left):
                g["age"] += 1
                if g["settled"]:
                    g["vx"] *= 0.85
                    g["vz"] *= 0.85
                    g["x"] += g["vx"]
                    g["z"] += g["vz"]
                    g["y"] = floor_y
                    continue
                g["vy"] -= grav
                g["x"] += g["vx"]
                g["y"] += g["vy"]
                g["z"] += g["vz"]
                if g["y"] <= floor_y:
                    g["y"] = floor_y
                    r = rest * (0.6 if typ == 3 else 1.0)
                    g["vy"] = -g["vy"] * r
                    g["vx"] *= fric
                    g["vz"] *= fric
                    if abs(g["vy"]) < 1.8:
                        g["vy"] = 0.0
                        g["settled"] = True
            if g["alpha"] > 0:
                gibs.append(g)
    # Pool grows after the burst, then stays under the start neck xz.
    pool_r = 0.0
    pool_a = 0
    if ticks > 0:
        tgrow = min(1.0, ticks / 90.0)
        pool_r = 28.0 + 122.0 * tgrow
        pool_a = 200
    return gibs, pool_r, pool_a


def draw_golden_stump(draw, world, project, scale, frame_i, draw_s3=False):
    verts, opa, xlu = _stump_geom()
    origin, xx, yy, zz = _stump_basis(world)
    verts = [list(v) for v in verts]
    if draw_s3:
        import math as _m
        from gen_golden_stump import build_geom
        build_geom()
        shreds = build_geom.meta["shreds"]
        t = float(frame_i or 0) * 2.0
        for sidx, grp in enumerate(shreds):
            phase = sidx * 0.9
            swing = _m.sin(t * 0.11 + phase)
            sway = _m.cos(t * 0.08 + phase * 1.3)
            for k, vi in enumerate(grp):
                if k < 2:
                    continue
                w = 0.45 if k < 4 else 1.0
                amp = (10.0 + sidx * 2) * w
                verts[vi][0] = verts[vi][0] + amp * (swing + 0.55) * 0.65
                verts[vi][1] = verts[vi][1] - amp * 0.15 * w * (0.4 + swing * 0.3)
                verts[vi][2] = verts[vi][2] + amp * (sway + 0.20) * 0.5

    def to_world(v):
        return (
            origin[0] + xx[0] * v[0] + yy[0] * v[1] + zz[0] * v[2],
            origin[1] + xx[1] * v[0] + yy[1] * v[1] + zz[1] * v[2],
            origin[2] + xx[2] * v[0] + yy[2] * v[1] + zz[2] * v[2],
        )

    projected = [project(to_world(v)) for v in verts]

    def draw_tris(tris, blood=False):
        for a, b, c in tris:
            pa, pb, pc = projected[a], projected[b], projected[c]
            col = (
                (verts[a][3] + verts[b][3] + verts[c][3]) // 3,
                (verts[a][4] + verts[b][4] + verts[c][4]) // 3,
                (verts[a][5] + verts[b][5] + verts[c][5]) // 3,
            )
            if blood:
                col = (min(255, col[0] + 40), max(0, col[1] // 2), max(0, col[2] // 2))
            draw.polygon([pa, pb, pc], fill=col, outline=(max(0, col[0] - 30), max(0, col[1] - 20), max(0, col[2] - 20)))

    if draw_s3:
        from gen_golden_stump import build_geom
        build_geom()
        meta = build_geom.meta
        wall_n = meta["wall_tri_count"]
        cut_n = meta["cut_tri_count"]
        draw_tris(opa[:wall_n])
        draw_tris(opa[wall_n:wall_n + cut_n], blood=True)
        draw_tris(opa[wall_n + cut_n:])
        draw_tris(xlu)
    else:
        draw_tris(opa)
        draw_tris(xlu)
    # Red neck spurts for the first ~1.5 s of the preview (45 frames at 30 fps).
    if frame_i is not None and frame_i < 45:
        import random
        rng = random.Random(frame_i * 17 + 3)
        n = 5 if frame_i < 8 else 3
        for _ in range(n):
            ly = rng.uniform(10, 70)
            lx = rng.uniform(-22, 22)
            lz = rng.uniform(-22, 22)
            p = project(to_world((lx, ly, lz)))
            r = max(2, int(2.5 + rng.random() * 3.5))
            draw.ellipse((p[0] - r, p[1] - r, p[0] + r, p[1] + r), fill=(180, 8, 8))

    if draw_s3 and frame_i is not None:
        gibs, pool_r, pool_a = _s3_sim(frame_i, origin, floor_y=70.0)
        if pool_r > 4 and pool_a > 0:
            # Disc on the floor under the burst, in world XZ.
            import math as _m
            col = (140, 8, 8)
            pts = []
            for k in range(10):
                a = k * (2 * _m.pi / 10)
                pts.append(project((origin[0] + _m.cos(a) * pool_r, 70.0, origin[2] + _m.sin(a) * pool_r)))
            draw.polygon(pts, fill=col, outline=(90, 4, 4))
        for g in gibs:
            p = project((g["x"], g["y"], g["z"]))
            if g["type"] <= 1:
                col = (214, 200, 176)
                r = 5
            elif g["type"] == 2:
                col = (150, 22, 18)
                r = 6
            else:
                col = (170, 10, 10)
                r = 3
            a = max(40, g["alpha"])
            col = tuple(int(c * a / 255) for c in col)
            draw.ellipse((p[0] - r, p[1] - r, p[0] + r, p[1] + r), fill=col, outline=(max(0, col[0] - 40), max(0, col[1] - 20), max(0, col[2] - 16)))


def draw_figure(draw, world, bones, project, scale, hide_head=False, draw_stump=False, frame_i=None, draw_s3=False):
    # Bones parent -> child, thicker for the torso.
    for b in bones:
        if b["parent"] == 0:
            continue
        if hide_head and b["jid"] == 16:
            continue
        a = project(world[b["parent"]])
        c = project(world[b["jid"]])
        w = 7 if b["jid"] in SPINE else 5
        draw_capsule(draw, a, c, bone_color(b["jid"]), w)
    # Root (BASE) as a slightly bigger joint.
    p = project(world[1])
    draw.ellipse((p[0] - 5, p[1] - 5, p[0] + 5, p[1] + 5), fill=COL_JOINT)
    neck = project(world[3])
    if hide_head:
        if draw_stump:
            draw_golden_stump(draw, world, project, scale, frame_i, draw_s3=draw_s3)
            return
        # Stage-1 preview: hide the head mesh, leave a dark stub at the neck.
        r = 7
        draw.ellipse((neck[0] - r, neck[1] - r, neck[0] + r, neck[1] + r), fill=(90, 20, 16), outline=(140, 30, 24), width=2)
        return
    # Head
    head = project(world[16])
    draw_capsule(draw, neck, head, COL_HEAD, 6)
    hr = max(8, int(70 * scale / 2))  # ~140 unit head
    # radius from neck-head distance
    dx, dy = head[0] - neck[0], head[1] - neck[1]
    hr = max(7, int(0.55 * math.hypot(dx, dy)))
    draw.ellipse((head[0] - hr, head[1] - hr, head[0] + hr, head[1] + hr), outline=COL_HEAD, width=3)
    draw.ellipse(
        (head[0] - hr + 2, head[1] - hr + 2, head[0] + hr - 2, head[1] + hr - 2),
        fill=(60, 50, 40),
        outline=COL_HEAD,
        width=2,
    )


def try_font(size):
    for name in ("DejaVuSans.ttf", "DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def render_frame(world, bones, cams, pane_w, pane_h, title, frame_i, nframes, font, font_sm, hide_head=False, draw_stump=False, draw_s3=False):
    img = Image.new("RGB", (pane_w * 2, pane_h + 28), COL_BG)
    front, side, gfront, gside, scale = cams
    # side pane
    side_img = Image.new("RGB", (pane_w, pane_h), COL_BG)
    d = ImageDraw.Draw(side_img)
    x0, y0, x1, y1 = gside()
    d.line([(x0, y0), (x1, y1)], fill=COL_GROUND, width=2)
    draw_figure(d, world, bones, side, scale, hide_head=hide_head, draw_stump=draw_stump, frame_i=frame_i, draw_s3=draw_s3)
    d.text((10, 8), "SIDE", fill=COL_LABEL, font=font_sm)
    # front pane
    front_img = Image.new("RGB", (pane_w, pane_h), COL_BG)
    d = ImageDraw.Draw(front_img)
    x0, y0, x1, y1 = gfront()
    d.line([(x0, y0), (x1, y1)], fill=COL_GROUND, width=2)
    draw_figure(d, world, bones, front, scale, hide_head=hide_head, draw_stump=draw_stump, frame_i=frame_i, draw_s3=draw_s3)
    d.text((10, 8), "FRONT", fill=COL_LABEL, font=font_sm)

    img.paste(side_img, (0, 28))
    img.paste(front_img, (pane_w, 28))
    d = ImageDraw.Draw(img)
    d.line([(pane_w, 28), (pane_w, pane_h + 28)], fill=(40, 40, 48), width=1)
    d.text((10, 6), f"{title}   frame {frame_i}/{nframes - 1}", fill=COL_TITLE, font=font)
    return img


def key_frames(n: int, thud: int | None) -> list[int]:
    """~8 spread frames, always including start, thud (if any) and end."""
    marks = [0, n // 8, n // 5, n // 3, n // 2, (2 * n) // 3, (5 * n) // 6, n - 1]
    if thud is not None and 0 < thud < n - 1:
        marks.append(thud)
    marks = sorted(set(max(0, min(n - 1, m)) for m in marks))
    # If we have more than 8, drop the least distinctive mid points first.
    while len(marks) > 8:
        # drop a mid mark that is not 0, thud, or end
        protected = {0, n - 1}
        if thud is not None:
            protected.add(thud)
        for i in range(len(marks) - 2, 0, -1):
            if marks[i] not in protected:
                del marks[i]
                break
        else:
            break
    while len(marks) < 8:
        # fill gaps
        best, best_gap = None, -1
        for a, b in zip(marks, marks[1:]):
            if b - a > best_gap:
                best_gap = b - a
                best = (a + b) // 2
        if best is None or best in marks:
            break
        marks.append(best)
        marks.sort()
    return marks


def save_gif(frames, path: Path, fps: int):
    duration = max(1, int(round(1000 / fps)))
    frames[0].save(
        path,
        save_all=True,
        append_images=frames[1:],
        duration=duration,
        loop=0,
        optimize=True,
        disposal=2,
    )


def save_sheet(stills, labels, path: Path, font, font_sm):
    n = len(stills)
    cols = 4
    rows = (n + cols - 1) // cols
    w, h = stills[0].size
    pad = 8
    label_h = 22
    sheet = Image.new(
        "RGB",
        (cols * (w + pad) + pad, rows * (h + pad + label_h) + pad + 8),
        (12, 12, 16),
    )
    d = ImageDraw.Draw(sheet)
    for i, im in enumerate(stills):
        r, c = divmod(i, cols)
        x = pad + c * (w + pad)
        y = pad + r * (h + pad + label_h)
        sheet.paste(im, (x, y))
        d.text((x + 4, y + h + 2), labels[i], fill=COL_LABEL, font=font_sm)
    sheet.save(path)



def render_anim(name, frames_data, bones, cams, pane_w, pane_h, font, font_sm, out_gif, fps, hide_head=False, draw_stump=False, draw_s3=False):
    images = []
    n = len(frames_data)
    for i, fr in enumerate(frames_data):
        world = fk_frame(bones, fr)
        images.append(render_frame(world, bones, cams, pane_w, pane_h, name, i, n, font, font_sm, hide_head=hide_head, draw_stump=draw_stump, draw_s3=draw_s3))
        if (i + 1) % 50 == 0:
            print(f"  {name}: {i + 1}/{n}")
    save_gif(images, out_gif, fps)
    print(f"wrote {out_gif} ({n} frames, {fps} fps, {n / fps:.1f}s)")
    return images


STORED = False


def load_named(name: str, repo: Path, bones):
    """Build one authored (or stock) animation's frames for preview."""
    import gen_death_common as common  # noqa: E402
    import gen_death_knee_collapse as genknee  # noqa: E402
    import gen_death_knee_faceplant as genface  # noqa: E402
    import gen_death_headshot_knees as genhead  # noqa: E402
    import gen_death_slowmo_theatrical as genslow  # noqa: E402
    import gen_death_spin_flop as genspin  # noqa: E402
    import gen_death_timber as gentimber  # noqa: E402

    space = "engine"  # v25: root space of the frames built below (POSE_SPACE: keyed + timber)

    stored = repo / "port/src" / f"port_anim_{'death_knee' if name == 'death_knee_collapse' else name}.c"
    if STORED and stored.exists():
        # v25fix --stored: decode the generated C file exactly as the game
        # reads it (joint channels + engine root deltas), not the generator.
        import re as _re
        from check_stored import parse_c  # noqa: E402
        frames = parse_c(stored)["frames"]
        mm = _re.search(r"_thudframe\s*=\s*(-?\d+)", stored.read_text())
        thud = int(mm.group(1)) if mm else None
    elif name == "death_knee_collapse":
        stocks = common.load_stocks("idle", "death_left_leg")
        frames = genknee.build_frames(stocks["idle"], stocks["death_left_leg"])
        thud = genknee.thud_frame(frames)
    elif name == "death_knee_faceplant":
        stocks = common.load_stocks("idle", "death_forward_face_down")
        frames = genface.build_frames(stocks["idle"], stocks["death_forward_face_down"])
        thud = common.thud_frame(frames)
    elif name == "death_headshot_knees":
        stocks = common.load_stocks("idle", "death_head")
        frames = genhead.build_frames(stocks["idle"], stocks["death_head"], bones)
        thud = common.thud_frame(frames)
    elif name == "death_slowmo_theatrical":
        stocks = common.load_stocks("death_forward_face_down_hard")
        frames = genslow.build_frames(stocks["death_forward_face_down_hard"])
        thud = common.thud_frame(frames)
    elif name == "death_spin_flop":
        stocks = common.load_stocks("death_backward_spin_face_down_left")
        frames = genspin.build_frames(stocks["death_backward_spin_face_down_left"])
        thud = common.thud_frame(frames)
    elif name in (
        "death_leg_kick",
        "death_hand_to_heart",
        "death_sit_down",
        "death_arm_spindown",
        "death_back_stumble",
        "death_gut_fold",
        "death_throat_clutch",
        "death_sit_slide",
        "death_expl_tumble_back",
        "death_expl_side_roll",
        "death_expl_fwd_knock",
        "death_choke_wild",
        "death_bond_clutch_knees",
        "death_bond_wall_slide",
        "death_bond_side_spin",
        "death_golden_headshot",
        "death_golden_headshot_s2",
        "death_golden_headshot_s3",
        "death_neck_spin_face",
        "death_shoulder_throw",
        "death_knee_struggle",
        "death_stagger_steps",
        "death_double_tap",
        "guard_look_around",
        "guard_stretch",
        "guard_check_watch",
        "guard_scratch_bored",
        "guard_flinch_chest",
        "guard_flinch_leg",
    ):
        import keyanim  # noqa: E402
        keyname = "death_golden_headshot" if name in ("death_golden_headshot_s2", "death_golden_headshot_s3") else name
        _doc, frames = keyanim.build_named(keyname, repo)
        thud = common.thud_frame(frames)
        space = "pose"
    elif name == "death_timber":
        stocks = common.load_stocks("idle", "death_head")
        arm_rest = common.copy_frame(stocks["death_head"]["frames_data"][-1])
        frames = gentimber.build_frames(stocks["idle"], bones, arm_rest=arm_rest)
        thud = common.thud_frame(frames)
        space = "pose"
    elif name in ("death_left_leg", "death_forward_face_down", "death_head",
                  "death_forward_face_down_hard", "death_backward_spin_face_down_left",
                  "idle"):
        stocks = common.load_stocks(name)
        frames = stocks[name]["frames_data"]
        thud = common.thud_frame(frames)
    else:
        raise SystemExit(f"unknown anim: {name}")
    # v25: show what the game plays. The root channels are per-frame engine
    # deltas (rootmotion.py); keyed / timber anims are authored as a pose and
    # written through pose_to_engine, so they go pose -> engine -> pose here,
    # everything else (stock, stock-derived) is integrated from its deltas.
    import rootmotion  # noqa: E402
    if space == "pose":
        frames = rootmotion.engine_to_pose(rootmotion.pose_to_engine(frames))
    else:
        frames = rootmotion.engine_to_pose(frames)
    return {
        "name": name,
        "frames": len(frames),
        "frames_data": frames,
        "thud": thud,
    }


def write_sheet(name, images, n, thud, out_dir, font, font_sm):
    marks = key_frames(n, thud if thud is not None and thud >= 0 else None)
    stills = [images[i] for i in marks]
    labels = []
    for i in marks:
        tag = f"f{i}"
        if i == 0:
            tag += " start"
        elif thud is not None and i == thud:
            tag += " thud"
        elif i == n - 1:
            tag += " end"
        labels.append(tag)
    sheet_path = out_dir / f"{name}_sheet.png"
    save_sheet(stills, labels, sheet_path, font, font_sm)
    print(f"wrote {sheet_path} key frames {marks}")
    return sheet_path


def sanity_print(name, worlds, thud):
    def ankle_y(world):
        return min(world[14][1], world[15][1])

    def base_y(world):
        return world[1][1]

    def head_y(world):
        return world[16][1]

    mid = thud if thud is not None and 0 <= thud < len(worlds) else len(worlds) // 2
    print(
        f"sanity {name}: start baseY={base_y(worlds[0]):.1f} ankleY={ankle_y(worlds[0]):.1f} headY={head_y(worlds[0]):.1f}  "
        f"mid/thud[{mid}] baseY={base_y(worlds[mid]):.1f} ankleY={ankle_y(worlds[mid]):.1f} headY={head_y(worlds[mid]):.1f}  "
        f"end baseY={base_y(worlds[-1]):.1f} ankleY={ankle_y(worlds[-1]):.1f} headY={head_y(worlds[-1]):.1f}"
    )


DEFAULT_BATCH = [
    "death_knee_faceplant",
    "death_headshot_knees",
    "death_slowmo_theatrical",
    "death_spin_flop",
    "death_timber",
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--out", type=Path, default=Path("/workspace/anim_preview"))
    ap.add_argument("--fps", type=int, default=PLAYBACK_FPS)
    ap.add_argument("--width", type=int, default=360)
    ap.add_argument("--height", type=int, default=340)
    ap.add_argument(
        "--anim",
        action="append",
        default=None,
        help="Animation name to render (repeatable). Default: the five new deaths.",
    )
    ap.add_argument("--stored", action="store_true",
                    help="v25fix: render the stored port/src/port_anim_<name>.c data (decoded), not the generator")
    args = ap.parse_args()
    global STORED
    STORED = args.stored
    names = args.anim if args.anim else list(DEFAULT_BATCH)

    bones = load_guard_skeleton(args.root / "assets/obseg/chr/oliveguard/Model.c")
    print("skeleton bones:")
    for b in bones:
        print(f"  J{b['jid']:2d} {b['name']:13s} parent={b['parent']} origin={b['origin']}")

    font = try_font(16)
    font_sm = try_font(12)
    args.out.mkdir(parents=True, exist_ok=True)

    for name in names:
        anim = load_named(name, args.root, bones)
        worlds = [fk_frame(bones, fr) for fr in anim["frames_data"]]
        bounds = collect_bounds([worlds])
        print(f"{name}: {anim['frames']} frames, thud={anim['thud']}, bounds={tuple(round(v, 1) for v in bounds)}")
        cams = make_cameras(bounds, args.width, args.height)
        images = render_anim(
            name,
            anim["frames_data"],
            bones,
            cams,
            args.width,
            args.height,
            font,
            font_sm,
            args.out / f"{name}.gif",
            args.fps,
            hide_head=(name in ("death_golden_headshot", "death_golden_headshot_s2", "death_golden_headshot_s3")),
            draw_stump=(name in ("death_golden_headshot_s2", "death_golden_headshot_s3")),
            draw_s3=(name == "death_golden_headshot_s3"),
        )
        write_sheet(name, images, anim["frames"], anim["thud"], args.out, font, font_sm)
        sanity_print(name, worlds, anim["thud"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

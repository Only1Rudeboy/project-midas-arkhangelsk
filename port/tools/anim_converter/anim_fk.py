#!/usr/bin/env python3
"""Guard-skeleton forward kinematics matching model.c / matrixmath.c."""
from __future__ import annotations

import math
import re
from pathlib import Path

TAU = 6.2831855
U16 = 65536.0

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


def s16(v: int) -> int:
    v = int(v) & 0xFFFF
    return v - 65536 if v >= 32768 else v


def u16_wrap(v: int) -> int:
    return int(v) & 0xFFFF


def u16_to_rad(v: int) -> float:
    return (int(v) & 0xFFFF) * TAU / U16


def rad_to_u16(r: float) -> int:
    t = (r / TAU) * U16
    return int(round(t)) & 0xFFFF


def add_angle_u16(base: int, delta_rad: float) -> int:
    return rad_to_u16(u16_to_rad(base) + delta_rad)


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
    return (m[1][0], m[1][1], m[1][2])


def load_guard_skeleton(path: Path) -> list[dict]:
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
            "is_group": is_group,
        }

    bones = []
    for n, nd in nodes.items():
        if not nd["is_group"]:
            continue
        g = groups[nd["data"]]
        parent_jid = 0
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
    """World joint positions of a POSE frame (absolute root X/Y/Z + yaw).
    Engine frames (per-frame root deltas, v25) must go through
    rootmotion.engine_to_pose first."""
    pos, yaw = frame_root(fr)
    eulers = frame_eulers(fr)
    mats = {0: mat_pos_ry(pos, yaw)}
    world = {}
    for b in bones:
        parent = mats[b["parent"]]
        local = mat_pos_rxyz(b["origin"], eulers[b["jid"]])
        w = mat_mul(parent, local)
        mats[b["jid"]] = w
        world[b["jid"]] = mat_pos(w)
    ny = mat_axis_y(mats[3])
    npos = world[3]
    head_len = 140.0
    world[16] = (
        npos[0] + ny[0] * head_len,
        npos[1] + ny[1] * head_len,
        npos[2] + ny[2] * head_len,
    )
    return world


def ankle_mid(world) -> tuple[float, float, float]:
    a, b = world[14], world[15]
    return ((a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5, (a[2] + b[2]) * 0.5)

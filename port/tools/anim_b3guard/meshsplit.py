"""Per-vertex joint assignment for the chr body meshes (v25fix): a part's
display list also carries the seam vertices it shares with its parent,
stored relative to the PARENT joint (the engine draws them with the parent
matrix). Here a vertex goes to the parent when, in the bind pose, that
placement lies closer to the part's own bone than the own-joint
placement does (margin 2 cm); applied to the upper arms (shoulder
seams), where the plain sets put vertices 25-40 cm off. Gives the true silhouette for extents and
clearances (the plain per-part sets overshoot by up to 40 cm at the
shoulders). The head part is replaced by the separate head model (stock
heads are drawn in the head joint frame)."""
from __future__ import annotations

import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_converter"))
import numpy as np  # noqa: E402

from anim_fk import load_guard_skeleton  # noqa: E402
from footplant import load_part_vertices  # noqa: E402

REPO = HERE.parents[2]


def _segdist(P, b):
    b = np.asarray(b, float)
    L = float(b @ b)
    if L < 1e-6:
        return np.linalg.norm(P, axis=1)
    t = np.clip(P @ b / L, 0.0, 1.0)
    return np.linalg.norm(P - t[:, None] * b[None, :], axis=1)


def head_model(name):
    t = (REPO / f"assets/obseg/chr/{name}/Model.c").read_text()
    vs = [tuple(int(a) for a in m) for v in re.finditer(r"Vertex (Vertex_0x\w+)\[\w+\]\s*=\s*\{(.*?)\n\};", t, re.S)
          for m in re.findall(r"\{\s*\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\}", v.group(2))]
    return np.array(vs, float)


SPLIT = (4, 5)  # upper arms: their shoulder-seam vertices belong to BACK


def split(body="oliveguard", head=None, margin=20.0):
    """{jid: (own_vertices, parent_vertices)} in each joint's frame (parent
    vertices are in the parent joint's frame)."""
    bones = load_guard_skeleton(REPO / f"assets/obseg/chr/{body}/Model.c")
    per = load_part_vertices(REPO / f"assets/obseg/chr/{body}/Model.c")
    origin = {b["jid"]: np.array(b["origin"], float) for b in bones}
    parent = {b["jid"]: b["parent"] for b in bones}
    child = {}
    for b in bones:
        child.setdefault(b["parent"], []).append(b["jid"])
    out = {}
    for j, V in per.items():
        V = np.asarray(V, float)
        if j == 3 and head:
            out[j] = (head_model(head), np.zeros((0, 3)))
            continue
        if j not in SPLIT:
            out[j] = (V, np.zeros((0, 3)))
            continue
        kids = [k for k in child.get(j, []) if k in origin]
        bone = origin[kids[0]] if len(kids) == 1 else np.zeros(3)
        d_own = _segdist(V, bone)
        d_par = _segdist(V - origin[j], bone) if parent.get(j, 0) else np.full(len(V), np.inf)
        m = d_par + margin < d_own
        out[j] = (V[~m], V[m])
    return out, bones, parent


def world(split_parts, parent, mats):
    """All silhouette vertices for one frame; mats {jid: 4x4 row matrix}."""
    out = []
    for j, (own, par) in split_parts.items():
        M = np.asarray(mats[j])
        out.append(own @ M[:3, :3] + M[3, :3])
        if len(par):
            P = np.asarray(mats[parent[j]])
            out.append(par @ P[:3, :3] + P[3, :3])
    return np.concatenate(out)

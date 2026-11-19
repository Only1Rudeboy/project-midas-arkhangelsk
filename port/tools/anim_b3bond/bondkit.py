"""posekit on Bond's Bunker 3 body (snowbond + headbrosnansnow): same FK /
solver, the snowbond bone origins and hull parts (upper-arm seam
vertices on the torso, see anim_b3guard/meshsplit.py). Root values here
are TRUE model units; the engine multiplies a Bond anim's root
translation by his pov 1.0438 (chr_b.c modelSetAnimTranslationScale), so
the generator stores root / POV."""
from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_b3guard"))
import numpy as np  # noqa: E402

import meshsplit as MS  # noqa: E402

POV = 1.0438
BODY, HEAD = "snowbond", "headbrosnansnow"

_spec = importlib.util.spec_from_file_location("bondkit_posekit", HERE.parent / "anim_b3guard" / "posekit.py")
K = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(K)

SPLIT, BONES, PARENT = MS.split(BODY, HEAD)
K.ORIGIN = {b["jid"]: np.array(b["origin"], float) for b in BONES}
K.PARENT = {b["jid"]: b["parent"] for b in BONES}
K.ORDER = [b["jid"] for b in BONES]
K.PARTS = {j: K._hull(np.vstack([own])) if len(own) > 4 else own for j, (own, _par) in SPLIT.items()}


def silhouette(p, W=None):
    """All Bond vertices (own + seam on the parent) in world for pose p."""
    W = W or K.fk(p)
    out = []
    for j, (own, par) in SPLIT.items():
        out.append(own @ W[j][0] + W[j][1])
        if len(par):
            out.append(par @ W[PARENT[j]][0] + W[PARENT[j]][1])
    return np.concatenate(out)

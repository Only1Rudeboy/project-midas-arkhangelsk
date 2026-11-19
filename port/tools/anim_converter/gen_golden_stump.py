#!/usr/bin/env python3
"""Author the Golden Gun neck stump + hanging flesh shreds.

Writes a C vertex/triangle table (port/src/port_anim_golden_stump_data.c)
and exposes build_geom() so the preview can draw the same mesh.
Local space: origin at the head-placeholder / neck joint, +Y toward where
the head was, -Y toward the torso. Units match the guard model (~neck
radius 30, cut height 26).

Stage 3 adds s10.5 UVs on the cut face (32x32 blood texture), cut-tri
range constants, and shred vertex groups for gravity swing.
"""
from __future__ import annotations

import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OUT_C = ROOT / "port/src/port_anim_golden_stump_data.c"
OUT_H = ROOT / "port/src/port_anim_golden_stump_data.h"

SIDES = 10
BASE_R = 28.0
CUT_R = 33.0
CUT_Y = 26.0
SHREDS = 8


def _st(u, v):
    """N64 s10.5 texels in 0..31 for the 32x32 blood texture."""
    uu = max(0.0, min(31.0, u))
    vv = max(0.0, min(31.0, v))
    return int(round(uu * 32)), int(round(vv * 32))


def _v(x, y, z, r, g, b, a=255, s=0, t=0):
    return (int(round(x)), int(round(y)), int(round(z)), int(r), int(g), int(b), int(a), int(s), int(t))


def build_geom():
    """Return (verts, opa_tris, xlu_tris).

    Each vert is (x,y,z,r,g,b,a,s,t). A fourth dict with cut/shred
    metadata is attached as build_geom.meta after the call (and also
    returned when unpacking 4 values). Preview still unpacks 3.
    """
    verts = []
    opa = []
    xlu = []
    shreds = []

    def add(*args):
        verts.append(_v(*args))
        return len(verts) - 1

    base = []
    cut = []
    for i in range(SIDES):
        a = (2.0 * math.pi * i) / SIDES
        c, s = math.cos(a), math.sin(a)
        rx_b, rz_b = BASE_R * (1.0 + 0.06 * math.cos(2 * a)), BASE_R * (1.0 - 0.05 * math.cos(2 * a))
        rx_c, rz_c = CUT_R * (1.0 + 0.08 * math.cos(2 * a + 0.4)), CUT_R * (1.0 - 0.06 * math.cos(2 * a + 0.4))
        flesh = (150 + int(18 * s), 72 + int(10 * c), 64 + int(8 * s))
        base.append(add(rx_b * c, 0.0, rz_b * s, *flesh))
        jagged = CUT_Y + 3.5 * math.sin(3 * a + 0.7) + 1.8 * math.cos(5 * a)
        dark = (118 + int(16 * c), 42 + int(8 * s), 36)
        cut.append(add(rx_c * c, jagged, rz_c * s, *dark))

    for i in range(SIDES):
        j = (i + 1) % SIDES
        opa.append((base[i], cut[i], cut[j]))
        opa.append((base[i], cut[j], base[j]))

    def xz_uv(x, z):
        return _st(16.0 + (x / (2.0 * CUT_R)) * 30.0, 16.0 + (z / (2.0 * CUT_R)) * 30.0)

    for i, vi in enumerate(cut):
        a = (2.0 * math.pi * i) / SIDES
        c, s = math.cos(a), math.sin(a)
        rx_c = CUT_R * (1.0 + 0.08 * math.cos(2 * a + 0.4))
        rz_c = CUT_R * (1.0 - 0.06 * math.cos(2 * a + 0.4))
        su, tv = xz_uv(rx_c * c, rz_c * s)
        v = verts[vi]
        verts[vi] = (v[0], v[1], v[2], v[3], v[4], v[5], v[6], su, tv)

    wall_tri_count = len(opa)

    cs, ct = xz_uv(0.0, 0.0)
    centre = add(0.0, CUT_Y - 4.0, 0.0, 110, 8, 8, 255, cs, ct)
    for i in range(SIDES):
        j = (i + 1) % SIDES
        if i & 1:
            ci = add(0.0, CUT_Y - 3.0, 0.0, 160, 12, 10, 255, cs, ct)
            opa.append((ci, cut[i], cut[j]))
        else:
            opa.append((centre, cut[i], cut[j]))

    cut_tri_count = len(opa) - wall_tri_count

    shred_len = (62, 48, 74, 40, 68, 36, 80, 54)
    for sidx in range(SHREDS):
        i = int(round(sidx * SIDES / SHREDS)) % SIDES
        a = (2.0 * math.pi * i) / SIDES + 0.08
        c, s = math.cos(a), math.sin(a)
        x0 = (CUT_R + 2.0) * c
        z0 = (CUT_R + 2.0) * s
        y0 = CUT_Y - 1.0
        length = shred_len[sidx]
        tx, tz = -s, c
        x1 = x0 + c * 10.0 + tx * (6.0 if sidx & 1 else -5.0)
        z1 = z0 + s * 10.0 + tz * (6.0 if sidx & 1 else -5.0)
        y1 = y0 - length * 0.45
        x2 = x0 + c * 16.0 + tx * (4.0 if (sidx % 3) else -7.0)
        z2 = z0 + s * 16.0 + tz * (4.0 if (sidx % 3) else -7.0)
        y2 = y0 - length
        width = 6.5 if sidx % 2 == 0 else 5.0
        wx, wz = tx * width * 0.5, tz * width * 0.5
        flesh_r = (168, 78, 66, 255)
        mid_r = (130, 28, 22, 255)
        tip_r = (150, 8, 8, 230)
        a0 = add(x0 - wx, y0, z0 - wz, *flesh_r)
        b0 = add(x0 + wx, y0, z0 + wz, *flesh_r)
        a1 = add(x1 - wx * 0.8, y1, z1 - wz * 0.8, *mid_r)
        b1 = add(x1 + wx * 0.8, y1, z1 + wz * 0.8, *mid_r)
        a2 = add(x2 - wx * 0.35, y2, z2 - wz * 0.35, *tip_r)
        b2 = add(x2 + wx * 0.35, y2, z2 + wz * 0.35, *tip_r)
        opa.append((a0, b0, b1))
        opa.append((a0, b1, a1))
        xlu.append((a1, b1, b2))
        xlu.append((a1, b2, a2))
        shreds.append((a0, b0, a1, b1, a2, b2))

    meta = {
        "wall_tri_count": wall_tri_count,
        "cut_tri_count": cut_tri_count,
        "shreds": shreds,
    }
    build_geom.meta = meta
    return verts, opa, xlu


def emit_c(verts, opa, xlu, meta=None) -> None:
    n = len(verts)
    meta = meta or getattr(build_geom, "meta", {"wall_tri_count": 0, "cut_tri_count": 0, "shreds": []})
    wall_n = int(meta["wall_tri_count"])
    cut_n = int(meta["cut_tri_count"])
    shreds = meta["shreds"]
    lines = [
        "/* Auto-generated by port/tools/anim_converter/gen_golden_stump.py — do not edit. */",
        "#include \"port_anim_golden_stump_data.h\"",
        "",
        f"const s32 port_golden_stump_vtx_count = {n};",
        f"const s32 port_golden_stump_opa_tri_count = {len(opa)};",
        f"const s32 port_golden_stump_xlu_tri_count = {len(xlu)};",
        f"const s32 port_golden_stump_wall_tri_count = {wall_n};",
        f"const s32 port_golden_stump_cut_tri_first = {wall_n};",
        f"const s32 port_golden_stump_cut_tri_count = {cut_n};",
        f"const s32 port_golden_stump_shred_count = {len(shreds)};",
        "",
        f"Vtx port_golden_stump_vtx[{n}];",
        "",
        f"static const s16 s_pos[{n}][3] = {{",
    ]
    for v in verts:
        lines.append(f"    {{{v[0]}, {v[1]}, {v[2]}}},")
    lines.append("};")
    lines.append("")
    lines.append(f"const s16 port_golden_stump_rest[{n}][3] = {{")
    for v in verts:
        lines.append(f"    {{{v[0]}, {v[1]}, {v[2]}}},")
    lines.append("};")
    lines.append("")
    lines.append(f"static const u8 s_col[{n}][4] = {{")
    for v in verts:
        lines.append(f"    {{{v[3]}, {v[4]}, {v[5]}, {v[6]}}},")
    lines.append("};")
    lines.append("")
    lines.append(f"static const s16 s_st[{n}][2] = {{")
    for v in verts:
        st = (v[7], v[8]) if len(v) > 8 else (0, 0)
        lines.append(f"    {{{st[0]}, {st[1]}}},")
    lines.append("};")
    lines.append("")
    lines.append("void portAnimGoldenStumpEnsure(void)")
    lines.append("{")
    lines.append("    static s32 ready;")
    lines.append("    s32 i;")
    lines.append("    if (ready)")
    lines.append("        return;")
    lines.append(f"    for (i = 0; i < {n}; i++) {{")
    lines.append("        port_golden_stump_vtx[i].v.ob[0] = s_pos[i][0];")
    lines.append("        port_golden_stump_vtx[i].v.ob[1] = s_pos[i][1];")
    lines.append("        port_golden_stump_vtx[i].v.ob[2] = s_pos[i][2];")
    lines.append("        port_golden_stump_vtx[i].v.flag = 0;")
    lines.append("        port_golden_stump_vtx[i].v.tc[0] = s_st[i][0];")
    lines.append("        port_golden_stump_vtx[i].v.tc[1] = s_st[i][1];")
    lines.append("        port_golden_stump_vtx[i].v.cn[0] = s_col[i][0];")
    lines.append("        port_golden_stump_vtx[i].v.cn[1] = s_col[i][1];")
    lines.append("        port_golden_stump_vtx[i].v.cn[2] = s_col[i][2];")
    lines.append("        port_golden_stump_vtx[i].v.cn[3] = s_col[i][3];")
    lines.append("    }")
    lines.append("    ready = 1;")
    lines.append("}")
    lines.append("")
    lines.append(f"const u8 port_golden_stump_opa_tri[{len(opa) * 3}] = {{")
    for tri in opa:
        lines.append(f"    {tri[0]}, {tri[1]}, {tri[2]},")
    lines.append("};")
    lines.append("")
    lines.append(f"const u8 port_golden_stump_xlu_tri[{len(xlu) * 3}] = {{")
    for tri in xlu:
        lines.append(f"    {tri[0]}, {tri[1]}, {tri[2]},")
    lines.append("};")
    lines.append("")
    lines.append(f"const u8 port_golden_stump_shred[{len(shreds)}][6] = {{")
    for g in shreds:
        lines.append(f"    {{{g[0]}, {g[1]}, {g[2]}, {g[3]}, {g[4]}, {g[5]}}},")
    lines.append("};")
    lines.append("")
    OUT_C.write_text("\n".join(lines) + "\n")

    hdr = f"""/* Auto-generated by port/tools/anim_converter/gen_golden_stump.py — do not edit. */
#ifndef PORT_ANIM_GOLDEN_STUMP_DATA_H
#define PORT_ANIM_GOLDEN_STUMP_DATA_H

#include <ultra64.h>
#include <PR/gbi.h>

extern const s32 port_golden_stump_vtx_count;
extern const s32 port_golden_stump_opa_tri_count;
extern const s32 port_golden_stump_xlu_tri_count;
extern const s32 port_golden_stump_wall_tri_count;
extern const s32 port_golden_stump_cut_tri_first;
extern const s32 port_golden_stump_cut_tri_count;
extern const s32 port_golden_stump_shred_count;
extern Vtx port_golden_stump_vtx[];
extern const u8 port_golden_stump_opa_tri[];
extern const u8 port_golden_stump_xlu_tri[];
extern const u8 port_golden_stump_shred[][6];
extern const s16 port_golden_stump_rest[][3];
void portAnimGoldenStumpEnsure(void);

#endif
"""
    OUT_H.write_text(hdr)
    print(f"wrote {OUT_C.relative_to(ROOT)} verts={n} opa={len(opa)} xlu={len(xlu)} cut={cut_n} shreds={len(shreds)}")
    print(f"wrote {OUT_H.relative_to(ROOT)}")


def main() -> int:
    verts, opa, xlu = build_geom()
    emit_c(verts, opa, xlu, build_geom.meta)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

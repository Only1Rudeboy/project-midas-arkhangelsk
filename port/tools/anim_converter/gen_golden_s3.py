#!/usr/bin/env python3
"""Generate the Golden Gun stage-3 blood texture and gib meshes.

Runtime data is emitted as C in port/src. The ROM is never touched.
build_blood_rgba() and build_gibs() are also used by the preview.
"""
from __future__ import annotations

import math
import random
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OUT_C = ROOT / "port/src/port_anim_golden_s3_data.c"
OUT_H = ROOT / "port/src/port_anim_golden_s3_data.h"

TEX = 32
# Types: 0 skull shard, 1 skull plate, 2 flesh lump, 3 flesh drop (spurt)
GIB_TYPE_COUNT = 4
GIB_MAX_VTX = 12
GIB_MAX_TRI = 16


def rgba16(r, g, b, a=255) -> int:
    ri, gi, bi = r >> 3, g >> 3, b >> 3
    ai = 1 if a >= 128 else 0
    return ((ri & 31) << 11) | ((gi & 31) << 6) | ((bi & 31) << 1) | ai


def build_blood_rgba(seed: int = 7) -> list[list[tuple[int, int, int, int]]]:
    """32x32 procedural blood: wet red, darker clots, brighter streaks."""
    rng = random.Random(seed)
    img = [[(0, 0, 0, 255) for _ in range(TEX)] for _ in range(TEX)]

    def put(x, y, col, k=1.0):
        x &= 31
        y &= 31
        r, g, b, a = img[y][x]
        nr, ng, nb, na = col
        img[y][x] = (
            int(r * (1 - k) + nr * k),
            int(g * (1 - k) + ng * k),
            int(b * (1 - k) + nb * k),
            int(a * (1 - k) + na * k),
        )

    # Base: uneven dark red.
    for y in range(TEX):
        for x in range(TEX):
            n = 0.55 + 0.45 * (0.5 + 0.5 * math.sin(x * 0.4 + 1.2) * math.cos(y * 0.33))
            n += (rng.random() - 0.5) * 0.15
            n = max(0.0, min(1.0, n))
            r = int(70 + 90 * n)
            g = int(4 + 14 * n)
            b = int(4 + 8 * n)
            img[y][x] = (r, g, b, 255)

    # Clots (darker, slightly elliptical).
    for _ in range(7):
        cx, cy = rng.uniform(0, 31), rng.uniform(0, 31)
        rx, ry = rng.uniform(3.0, 7.5), rng.uniform(2.5, 6.0)
        col = (28 + rng.randint(0, 18), 2, 2, 255)
        for y in range(TEX):
            for x in range(TEX):
                dx = ((x - cx + 16) % 32) - 16
                dy = ((y - cy + 16) % 32) - 16
                e = (dx / rx) ** 2 + (dy / ry) ** 2
                if e < 1.0:
                    put(x, y, col, 0.75 * (1.0 - e))

    # Wet streaks (brighter, elongated).
    for _ in range(9):
        x0, y0 = rng.uniform(0, 31), rng.uniform(0, 31)
        ang = rng.uniform(0, math.pi * 2)
        length = rng.uniform(6, 16)
        col = (190 + rng.randint(0, 50), 18 + rng.randint(0, 20), 12, 255)
        steps = int(length * 2)
        for i in range(steps):
            t = i / max(1, steps - 1)
            x = x0 + math.cos(ang) * length * t
            y = y0 + math.sin(ang) * length * t
            w = 1.2 + 1.4 * math.sin(t * math.pi)
            for ox in range(-2, 3):
                for oy in range(-2, 3):
                    if ox * ox + oy * oy <= w * w:
                        put(int(round(x + ox)), int(round(y + oy)), col, 0.45 * (1.0 - (ox * ox + oy * oy) / (w * w + 0.01)))

    # A few highlight beads.
    for _ in range(5):
        cx, cy = rng.randint(0, 31), rng.randint(0, 31)
        put(cx, cy, (230, 60, 40, 255), 0.8)
        put(cx + 1, cy, (200, 30, 20, 255), 0.5)
    return img


def _tri_box(pts, col, tris=None):
    """Convex fan from pts[0]."""
    verts = []
    for p in pts:
        verts.append((int(round(p[0])), int(round(p[1])), int(round(p[2])), col[0], col[1], col[2], col[3] if len(col) > 3 else 255))
    if tris is None:
        tris = []
        for i in range(1, len(pts) - 1):
            tris.append((0, i, i + 1))
    return verts, tris


def build_gibs():
    """List of (name, verts, tris) for the four gib types."""
    out = []

    # 0: skull shard — sharp irregular wedge, bone with a bloody edge.
    bone = (214, 200, 176, 255)
    stain = (160, 40, 32, 255)
    pts = [
        (10, 8, 2),
        (-8, 6, 4),
        (-6, -7, 3),
        (7, -5, -3),
        (2, 1, -8),
        (0, 2, 7),
    ]
    verts = []
    cols = [bone, bone, stain, bone, bone, stain]
    for p, c in zip(pts, cols):
        verts.append((p[0], p[1], p[2], c[0], c[1], c[2], c[3]))
    tris = [
        (0, 1, 5), (0, 5, 3), (0, 3, 4), (0, 4, 1),
        (2, 1, 4), (2, 4, 3), (2, 3, 5), (2, 5, 1),
    ]
    out.append(("skull_shard", verts, tris))

    # 1: skull plate — flatter fragment.
    bone2 = (222, 210, 188, 255)
    pts = [
        (12, 2, 8),
        (-10, 3, 7),
        (-11, 1, -8),
        (11, 0, -7),
        (2, 5, 0),
        (1, -4, 1),
    ]
    verts = []
    for i, p in enumerate(pts):
        c = stain if i == 5 else bone2
        verts.append((p[0], p[1], p[2], c[0], c[1], c[2], c[3]))
    tris = [
        (4, 0, 1), (4, 1, 2), (4, 2, 3), (4, 3, 0),
        (5, 1, 0), (5, 2, 1), (5, 3, 2), (5, 0, 3),
    ]
    out.append(("skull_plate", verts, tris))

    # 2: flesh lump — lumpy irregular blob.
    flesh = (150, 22, 18, 255)
    dark = (90, 8, 8, 255)
    pts = [
        (8, 9, 4),
        (-7, 8, 5),
        (-9, -2, 6),
        (-4, -9, 2),
        (6, -7, -3),
        (9, 1, -5),
        (0, 2, -8),
        (1, 3, 8),
    ]
    verts = []
    for i, p in enumerate(pts):
        c = dark if i in (3, 6) else flesh
        verts.append((p[0], p[1], p[2], c[0], c[1], c[2], c[3]))
    tris = [
        (0, 1, 7), (1, 2, 7), (2, 3, 7),
        (0, 7, 5), (0, 5, 6), (0, 6, 1),
        (5, 4, 6), (4, 3, 6), (3, 2, 6), (2, 1, 6),
        (5, 7, 4), (4, 7, 3),
    ]
    out.append(("flesh_lump", verts, tris))

    # 3: flesh drop — small elongated clot used for spurts.
    drop = (170, 10, 10, 255)
    tip = (120, 4, 4, 255)
    pts = [
        (0, 8, 0),
        (4, 2, 0),
        (0, 1, 4),
        (-4, 2, 0),
        (0, 1, -4),
        (0, -7, 0),
    ]
    verts = []
    for i, p in enumerate(pts):
        c = tip if i == 5 else drop
        verts.append((p[0], p[1], p[2], c[0], c[1], c[2], c[3]))
    tris = [
        (0, 1, 2), (0, 2, 3), (0, 3, 4), (0, 4, 1),
        (5, 2, 1), (5, 3, 2), (5, 4, 3), (5, 1, 4),
    ]
    out.append(("flesh_drop", verts, tris))
    return out


def emit_c(img, gibs) -> None:
    lines = [
        "/* Auto-generated by port/tools/anim_converter/gen_golden_s3.py — do not edit. */",
        "#include \"port_anim_golden_s3_data.h\"",
        "",
        f"const s32 port_golden_blood_tex_w = {TEX};",
        f"const s32 port_golden_blood_tex_h = {TEX};",
        f"const s32 port_golden_gib_type_count = {len(gibs)};",
        "",
        f"u16 port_golden_blood_tex[{TEX * TEX}] __attribute__((aligned(8)));",
        "",
        f"static const u16 s_blood[{TEX * TEX}] = {{",
    ]
    row = []
    for y in range(TEX):
        for x in range(TEX):
            r, g, b, a = img[y][x]
            row.append(f"0x{rgba16(r, g, b, a):04x}")
            if len(row) == 8:
                lines.append("    " + ", ".join(row) + ",")
                row = []
    if row:
        lines.append("    " + ", ".join(row) + ",")
    lines.append("};")
    lines.append("")
    lines.append("void portAnimGoldenBloodEnsure(void)")
    lines.append("{")
    lines.append("    static s32 ready;")
    lines.append("    s32 i;")
    lines.append("    if (ready)")
    lines.append("        return;")
    lines.append(f"    for (i = 0; i < {TEX * TEX}; i++)")
    lines.append("        port_golden_blood_tex[i] = s_blood[i];")
    lines.append("    ready = 1;")
    lines.append("}")
    lines.append("")

    # Per-type packed arrays with counts; a table of pointers.
    for ti, (name, verts, tris) in enumerate(gibs):
        assert len(verts) <= GIB_MAX_VTX, name
        assert len(tris) <= GIB_MAX_TRI, name
        lines.append(f"/* {name} */")
        lines.append(f"const s32 port_golden_gib_{ti}_vtx_count = {len(verts)};")
        lines.append(f"const s32 port_golden_gib_{ti}_tri_count = {len(tris)};")
        lines.append(f"static const s16 s_gib{ti}_pos[{len(verts)}][3] = {{")
        for v in verts:
            lines.append(f"    {{{v[0]}, {v[1]}, {v[2]}}},")
        lines.append("};")
        lines.append(f"static const u8 s_gib{ti}_col[{len(verts)}][4] = {{")
        for v in verts:
            lines.append(f"    {{{v[3]}, {v[4]}, {v[5]}, {v[6]}}},")
        lines.append("};")
        lines.append(f"const u8 port_golden_gib_{ti}_tri[{len(tris) * 3}] = {{")
        for tr in tris:
            lines.append(f"    {tr[0]}, {tr[1]}, {tr[2]},")
        lines.append("};")
        lines.append(f"Vtx port_golden_gib_{ti}_vtx[{len(verts)}];")
        lines.append("")

    lines.append("void portAnimGoldenGibEnsure(void)")
    lines.append("{")
    lines.append("    static s32 ready;")
    lines.append("    s32 i;")
    lines.append("    if (ready)")
    lines.append("        return;")
    for ti, (name, verts, tris) in enumerate(gibs):
        lines.append(f"    for (i = 0; i < {len(verts)}; i++) {{")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.ob[0] = s_gib{ti}_pos[i][0];")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.ob[1] = s_gib{ti}_pos[i][1];")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.ob[2] = s_gib{ti}_pos[i][2];")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.flag = 0;")
        # UVs so flesh types can pick up the blood texture; skull mostly white ST=0 is fine too — give all a planar UV.
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.tc[0] = (s16)(((s_gib{ti}_pos[i][0] + 16) * 32) & 0x7ff);")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.tc[1] = (s16)(((s_gib{ti}_pos[i][2] + 16) * 32) & 0x7ff);")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.cn[0] = s_gib{ti}_col[i][0];")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.cn[1] = s_gib{ti}_col[i][1];")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.cn[2] = s_gib{ti}_col[i][2];")
        lines.append(f"        port_golden_gib_{ti}_vtx[i].v.cn[3] = s_gib{ti}_col[i][3];")
        lines.append("    }")
    lines.append("    ready = 1;")
    lines.append("}")
    lines.append("")

    # Lookup tables
    lines.append("const s32 *const port_golden_gib_vtx_count_tab[4] = {")
    for ti in range(4):
        lines.append(f"    &port_golden_gib_{ti}_vtx_count,")
    lines.append("};")
    lines.append("const s32 *const port_golden_gib_tri_count_tab[4] = {")
    for ti in range(4):
        lines.append(f"    &port_golden_gib_{ti}_tri_count,")
    lines.append("};")
    lines.append("Vtx *const port_golden_gib_vtx_tab[4] = {")
    for ti in range(4):
        lines.append(f"    port_golden_gib_{ti}_vtx,")
    lines.append("};")
    lines.append("const u8 *const port_golden_gib_tri_tab[4] = {")
    for ti in range(4):
        lines.append(f"    port_golden_gib_{ti}_tri,")
    lines.append("};")
    lines.append("")

    OUT_C.write_text("\n".join(lines) + "\n")

    hdr = """/* Auto-generated by port/tools/anim_converter/gen_golden_s3.py — do not edit. */
#ifndef PORT_ANIM_GOLDEN_S3_DATA_H
#define PORT_ANIM_GOLDEN_S3_DATA_H

#include <ultra64.h>
#include <PR/gbi.h>

#define PORT_GOLDEN_BLOOD_TEX_W 32
#define PORT_GOLDEN_BLOOD_TEX_H 32
#define PORT_GOLDEN_GIB_TYPE_COUNT 4

extern const s32 port_golden_blood_tex_w;
extern const s32 port_golden_blood_tex_h;
extern const s32 port_golden_gib_type_count;
extern u16 port_golden_blood_tex[];
extern const s32 *const port_golden_gib_vtx_count_tab[4];
extern const s32 *const port_golden_gib_tri_count_tab[4];
extern Vtx *const port_golden_gib_vtx_tab[4];
extern const u8 *const port_golden_gib_tri_tab[4];

void portAnimGoldenBloodEnsure(void);
void portAnimGoldenGibEnsure(void);

#endif
"""
    OUT_H.write_text(hdr)
    print(f"wrote {OUT_C.relative_to(ROOT)} tex={TEX}x{TEX} gibs={len(gibs)}")
    print(f"wrote {OUT_H.relative_to(ROOT)}")


def main() -> int:
    img = build_blood_rgba()
    gibs = build_gibs()
    emit_c(img, gibs)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

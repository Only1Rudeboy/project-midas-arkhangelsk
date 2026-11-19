#!/usr/bin/env python3
"""GoldenEye N64 character-animation codec.

Decodes a stock character animation (ModelAnimation header + 4 root-motion
channels + 68-byte/frame joint bitfields, 16-joint guard / player_gait
skeleton) to JSON, and encodes that JSON back to the exact N64 byte image.

Bit packing matches src/game/model.c:
  modelAnimReadRootMotionValue  (root X/Y/Z/yaw, sign-extended, + valueOffset)
  modelAnimReadBitsAsU16Angle   (joint Euler, left-justified into a u16)
Both streams are packed MSB-first within each byte.
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from pathlib import Path

ANIM_DATA_SEG_SIZE = 0xE7E0
ANIM_ENTRIES_SEG_SIZE = 0x169EC0
ANIM_HEADER_SIZE = 0x14

# player_gait_object / guard: 16 joints, mtxA/mtxB are flip pairs.
# Joint 0 (POSITION) shares mtxA 0 with joint 1 (BASE); root translation
# lives in the 4 data-segment channels, not in these Euler slots.
JOINTS = [
    # name,              mtxA, mtxB
    ("SKEL_POSITION",    0x00, 0x00),
    ("SKEL_BASE",        0x00, 0x00),
    ("SKEL_BACK",        0x03, 0x03),
    ("SKEL_LF_HIP",      0x06, 0x06),
    ("SKEL_RT_HIP",      0x09, 0x0C),
    ("SKEL_LF_KNEE",     0x0C, 0x09),
    ("SKEL_LF_SHOULDER", 0x0F, 0x12),
    ("SKEL_NECK",        0x12, 0x0F),
    ("SKEL_RT_KNEE",     0x15, 0x18),
    ("SKEL_RT_SHOULDER", 0x18, 0x15),
    ("SKEL_LF_ANKLE",    0x1B, 0x1E),
    ("SKEL_LF_ELBOW",    0x1E, 0x1B),
    ("SKEL_RT_ANKLE",    0x21, 0x24),
    ("SKEL_RT_ELBOW",    0x24, 0x21),
    ("SKEL_LF_WRIST",    0x27, 0x2A),
    ("SKEL_RT_WRIST",    0x2A, 0x27),
]

# Joint whose rotation is written to each mtxA channel: the last joint that
# uses it (shared channel 0 -> SKEL_BASE, joint 1).
CHANNEL_WRITER = {}
for _ji, (_jn, _ma, _mb) in enumerate(JOINTS):
    CHANNEL_WRITER[_ma] = _ji

# Unique Euler-channel starts (mtxA). Joint 0 and 1 share 0, so 15 starts.
UNIQUE_MTX_A = []
_seen = set()
for _n, a, _b in JOINTS:
    if a not in _seen:
        UNIQUE_MTX_A.append(a)
        _seen.add(a)


# ---------------------------------------------------------------------------
# Bit I/O (MSB-first, matching model.c)
# ---------------------------------------------------------------------------

def read_bits(buf: bytes, bit_offset: int, bit_count: int) -> int:
    """Read `bit_count` bits starting at `bit_offset`. MSB of the field is first."""
    if bit_count <= 0:
        return 0
    result = 0
    remaining = bit_count
    byte_index = bit_offset >> 3
    bit_in = bit_offset & 7
    this = 8 - bit_in
    if remaining >= this:
        while remaining >= this:
            mask = (1 << this) - 1
            remaining -= this
            if byte_index < len(buf):
                result |= (buf[byte_index] & mask) << remaining
            result &= 0xFFFF
            byte_index += 1
            this = 8
        this = 8
    if remaining > 0:
        if byte_index < len(buf):
            result |= (buf[byte_index] >> (this - remaining)) & ((1 << remaining) - 1)
        result &= 0xFFFF
    return result


def write_bits(buf: bytearray, bit_offset: int, bit_count: int, value: int) -> None:
    """Write the low `bit_count` bits of `value` at `bit_offset` (MSB first)."""
    if bit_count <= 0:
        return
    remaining = bit_count
    v = value & ((1 << bit_count) - 1)
    byte_index = bit_offset >> 3
    bit_in = bit_offset & 7
    while remaining > 0:
        space = 8 - bit_in
        take = remaining if remaining < space else space
        shift = remaining - take
        bits = (v >> shift) & ((1 << take) - 1)
        pos = 8 - bit_in - take
        if byte_index >= len(buf):
            raise IndexError("bit write past end of buffer")
        mask = ((1 << take) - 1) << pos
        buf[byte_index] = (buf[byte_index] & ~mask) | (bits << pos)
        remaining -= take
        byte_index += 1
        bit_in = 0


def sign_extend16(value: int, bit_count: int) -> int:
    if bit_count <= 0 or bit_count >= 16:
        return value & 0xFFFF
    mask = 1 << (bit_count - 1)
    if value & mask:
        value = (value | (((1 << (16 - bit_count)) - 1) << bit_count)) & 0xFFFF
    return value


def read_root_channel(stream: bytes, desc: dict, extra_bit_offset: int) -> int:
    bits = read_bits(stream, extra_bit_offset + desc["bit_offset"], desc["bit_count"])
    bits = sign_extend16(bits, desc["bit_count"])
    return (desc["value_offset"] + bits) & 0xFFFF


def packed_root_bits(decoded: int, desc: dict) -> int:
    if desc["bit_count"] <= 0:
        return 0
    return (decoded - desc["value_offset"]) & ((1 << desc["bit_count"]) - 1)


def read_angle(frame: bytes, width: int, bit_offset: int) -> int:
    raw = read_bits(frame, bit_offset, width)
    return (raw << (16 - width)) & 0xFFFF


def packed_angle_bits(angle: int, width: int) -> int:
    return (angle >> (16 - width)) & ((1 << width) - 1)


# ---------------------------------------------------------------------------
# Asset loaders (compiled-in C blobs -> byte-exact N64 images)
# ---------------------------------------------------------------------------

def _repo_root() -> Path:
    here = Path(__file__).resolve()
    # port/tools/anim_converter/animfmt.py
    return here.parents[3]


def _parse_u32_arrays(src: str, prefix: str) -> list[tuple[str, list[int]]]:
    """Return [(name, words)] for `u32 PREFIX_name[] = { ... };` in file order."""
    out = []
    for m in re.finditer(
        r"u32\s+" + re.escape(prefix) + r"(\w+)\s*\[\s*\]\s*=\s*\{([^}]*)\}",
        src,
        re.S,
    ):
        body = m.group(2)
        words = []
        for tok in re.finditer(r"PTR_ANIM_ENTRY_(\w+)|0x([0-9a-fA-F]+)", body):
            if tok.group(1):
                words.append(("ENTRY", tok.group(1)))
            else:
                words.append(("HEX", int(tok.group(2), 16)))
        out.append((m.group(1), words))
    return out


def load_entry_offsets(root: Path) -> dict[str, int]:
    text = (root / "assets/animationtable_entries.h").read_text()
    offs = {}
    for m in re.finditer(r"#define PTR_ANIM_ENTRY_(\w+)\s+0x([0-9a-fA-F]+)", text):
        offs[m.group(1)] = int(m.group(2), 16)
    return offs


def load_data_offsets(root: Path) -> dict[str, int | None]:
    text = (root / "assets/animationtable_data.h").read_text()
    offs: dict[str, int | None] = {}
    for m in re.finditer(r"#define PTR_ANIM_(\w+)\s+(0x[0-9a-fA-F]+|1)\b", text):
        offs[m.group(1)] = None if m.group(2) == "1" else int(m.group(2), 16)
    return offs


def _words_to_be(words: list[int]) -> bytes:
    return b"".join(struct.pack(">I", w & 0xFFFFFFFF) for w in words)


def load_segments(root: Path | None = None) -> tuple[bytearray, bytearray, dict[str, int | None], dict[str, int]]:
    """Rebuild the N64-endian animation_data and animation_entries images."""
    if root is None:
        root = _repo_root()
    root = Path(root)
    entry_offs = load_entry_offsets(root)
    data_offs = load_data_offsets(root)

    data_src = (root / "assets/animationtable_data.c").read_text()
    data_words: list[int] = []
    for _name, toks in _parse_u32_arrays(data_src, "ANIM_DATA_"):
        for kind, val in toks:
            if kind == "ENTRY":
                data_words.append(entry_offs[val])
            else:
                data_words.append(val)
    data = bytearray(_words_to_be(data_words))
    if len(data) < ANIM_DATA_SEG_SIZE:
        data.extend(b"\x00" * (ANIM_DATA_SEG_SIZE - len(data)))
    elif len(data) > ANIM_DATA_SEG_SIZE:
        data = data[:ANIM_DATA_SEG_SIZE]

    ent_src = (root / "assets/animationtable_entries.c").read_text()
    ent_words: list[int] = []
    for _name, toks in _parse_u32_arrays(ent_src, "ANIM_ENTRY_"):
        for kind, val in toks:
            if kind == "ENTRY":
                raise ValueError("unexpected PTR in entries blob")
            ent_words.append(val)
    entries = bytearray(_words_to_be(ent_words))
    if len(entries) < ANIM_ENTRIES_SEG_SIZE:
        entries.extend(b"\x00" * (ANIM_ENTRIES_SEG_SIZE - len(entries)))
    elif len(entries) > ANIM_ENTRIES_SEG_SIZE:
        # last entry may be shorter than the ROM span; keep what we have
        # and pad to the official size so address arithmetic stays in range
        if len(entries) > ANIM_ENTRIES_SEG_SIZE:
            entries = entries[:ANIM_ENTRIES_SEG_SIZE]

    return data, entries, data_offs, entry_offs


def parse_header(data: bytes, offset: int) -> dict:
    if offset is None or offset + ANIM_HEADER_SIZE > len(data):
        raise ValueError(f"bad header offset {offset}")
    addr = struct.unpack(">I", data[offset : offset + 4])[0]
    frames, unk06, unk07 = struct.unpack(">HBB", data[offset + 4 : offset + 8])
    desc = struct.unpack(">I", data[offset + 8 : offset + 12])[0]
    unk0C, unk0E = struct.unpack(">HH", data[offset + 12 : offset + 16])
    stream = struct.unpack(">I", data[offset + 16 : offset + 20])[0]
    return {
        "address": addr,
        "frames": frames,
        "angle_bits": unk06,
        "flags": unk07,
        "desc_off": desc,
        "root_bits_per_frame": unk0C,
        "frame_bits": unk0E,
        "stream_off": stream,
        "header_off": offset,
    }


def parse_descriptors(data: bytes, start: int, end: int) -> list[dict]:
    if end < start or (end - start) % 6 != 0:
        raise ValueError(f"bad descriptor range {start:#x}..{end:#x}")
    out = []
    for i in range(start, end, 6):
        bit_off, bit_count, pad, value_off = struct.unpack(">HBBH", data[i : i + 6])
        out.append(
            {
                "bit_offset": bit_off,
                "bit_count": bit_count,
                "pad": pad,
                "value_offset": value_off,
            }
        )
    return out


def pack_descriptors(descs: list[dict]) -> bytes:
    out = bytearray()
    for d in descs:
        out.extend(
            struct.pack(
                ">HBBH",
                d["bit_offset"] & 0xFFFF,
                d["bit_count"] & 0xFF,
                d["pad"] & 0xFF,
                d["value_offset"] & 0xFFFF,
            )
        )
    return bytes(out)


def pack_header(h: dict) -> bytes:
    return struct.pack(
        ">IHBBIHH I",
        h["address"] & 0xFFFFFFFF,
        h["frames"] & 0xFFFF,
        h["angle_bits"] & 0xFF,
        h["flags"] & 0xFF,
        h["desc_off"] & 0xFFFFFFFF,
        h["root_bits_per_frame"] & 0xFFFF,
        h["frame_bits"] & 0xFFFF,
        h["stream_off"] & 0xFFFFFFFF,
    )


def root_stream_size_bytes(h: dict, ndesc_bytes: int = 0) -> int:
    """Bytes of root-motion stream: bits_per_frame * frames, rounded up,
    plus enough to cover the last channel's bit_offset+bit_count on frame 0
    when bits_per_frame is 0 (constant channels)."""
    bits = h["root_bits_per_frame"] * h["frames"]
    return (bits + 7) // 8


def owned_root_span(h: dict, descs: list[dict]) -> int:
    """Number of bytes in the root stream that this anim actually occupies."""
    end_bit = 0
    for d in descs:
        last = d["bit_offset"] + d["bit_count"]
        if h["root_bits_per_frame"] > 0:
            last = d["bit_offset"] + d["bit_count"] + h["root_bits_per_frame"] * (h["frames"] - 1 if h["frames"] else 0)
        if last > end_bit:
            end_bit = last
    return (end_bit + 7) // 8


# ---------------------------------------------------------------------------
# Decode / encode
# ---------------------------------------------------------------------------

def decode_anim(name: str, data: bytes, entries: bytes, header_off: int) -> dict:
    h = parse_header(data, header_off)
    descs = parse_descriptors(data, h["desc_off"], h["stream_off"])
    width = h["angle_bits"]
    frame_bytes = h["frame_bits"] >> 3
    nframes = h["frames"]
    if frame_bytes != 68:
        raise ValueError(
            f"{name}: not a character anim (frame size {frame_bytes} B, expected 68; "
            f"aircraft/other skeletons are out of scope for this codec)"
        )
    root_span = owned_root_span(h, descs)
    stream = bytes(data[h["stream_off"] : h["stream_off"] + root_span])

    frames = []
    for fi in range(nframes):
        extra = h["root_bits_per_frame"] * fi
        root = [read_root_channel(stream, d, extra) for d in descs]
        src = entries[h["address"] + fi * frame_bytes : h["address"] + (fi + 1) * frame_bytes]
        if len(src) < frame_bytes:
            raise ValueError(f"{name}: frame {fi} short ({len(src)} < {frame_bytes})")
        joints = []
        for _jn, mtx_a, _mtx_b in JOINTS:
            base = mtx_a * width
            joints.append(
                [
                    read_angle(src, width, base),
                    read_angle(src, width, base + width),
                    read_angle(src, width, base + 2 * width),
                ]
            )
        # Keep the raw frame (including unread padding bits) so encode can
        # restore them after rewriting the defined channels.
        frames.append({"root": root, "joints": joints, "raw_frame_hex": src.hex()})

    return {
        "name": name,
        "header_off": h["header_off"],
        "entry_off": h["address"],
        "frames": nframes,
        "angle_bits": width,
        "flags": h["flags"],
        "loop": bool(h["flags"] & 1),
        "root_bits_per_frame": h["root_bits_per_frame"],
        "frame_bits": h["frame_bits"],
        "desc_off": h["desc_off"],
        "stream_off": h["stream_off"],
        "root_channels": descs,
        "root_stream_hex": stream.hex(),
        "joints": [
            {"name": n, "mtx_a": a, "mtx_b": b} for n, a, b in JOINTS
        ],
        "frames_data": frames,
    }


def encode_anim(doc: dict, preserve_padding: bool = True) -> dict:
    """Encode JSON back to N64-endian header, descriptors, root stream, frames.

    Returns dict with binary pieces and the original offsets (for comparison).
    If preserve_padding is True, unread bits are copied from the stored raw
    streams; defined channels are always rewritten from the decoded values.
    """
    h_fields = {
        "address": doc["entry_off"],
        "frames": doc["frames"],
        "angle_bits": doc["angle_bits"],
        "flags": doc["flags"],
        "desc_off": doc["desc_off"],
        "root_bits_per_frame": doc["root_bits_per_frame"],
        "frame_bits": doc["frame_bits"],
        "stream_off": doc["stream_off"],
    }
    descs = doc["root_channels"]
    width = doc["angle_bits"]
    frame_bytes = doc["frame_bits"] >> 3
    nframes = doc["frames"]

    root_span = owned_root_span(h_fields, descs)
    if preserve_padding and doc.get("root_stream_hex"):
        raw = bytes.fromhex(doc["root_stream_hex"])
        stream = bytearray(raw + b"\x00" * max(0, root_span - len(raw)))
        stream = stream[: max(root_span, len(raw))]
    else:
        stream = bytearray(root_span)

    for fi, fr in enumerate(doc["frames_data"]):
        extra = h_fields["root_bits_per_frame"] * fi
        for ci, d in enumerate(descs):
            packed = packed_root_bits(fr["root"][ci], d)
            write_bits(stream, extra + d["bit_offset"], d["bit_count"], packed)

    frames_out = bytearray()
    for fr in doc["frames_data"]:
        if preserve_padding and fr.get("raw_frame_hex"):
            raw = bytes.fromhex(fr["raw_frame_hex"])
            fb = bytearray(raw + b"\x00" * max(0, frame_bytes - len(raw)))
            fb = fb[:frame_bytes]
        else:
            fb = bytearray(frame_bytes)
        # Write unique mtxA channels only. SKEL_POSITION (joint 0) and
        # SKEL_BASE (joint 1, the pelvis) share channel 0; the engine and
        # decode_anim apply that one channel to both. The rotation the body
        # is rendered with is the BASE one, so BASE (the last joint on a
        # shared channel) wins. Before v25fix joint 0 won: every authored
        # pelvis rotation was dropped and the pelvis stayed in its stock
        # source pose (keyed deaths sank 30-100 cm into the floor). For a
        # decoded stock frame joint 0 == joint 1, so stock stays bit-exact.
        for ji, (_n, mtx_a, _b) in enumerate(JOINTS):
            if CHANNEL_WRITER[mtx_a] != ji:
                continue
            base = mtx_a * width
            rx, ry, rz = fr["joints"][ji]
            write_bits(fb, base, width, packed_angle_bits(rx, width))
            write_bits(fb, base + width, width, packed_angle_bits(ry, width))
            write_bits(fb, base + 2 * width, width, packed_angle_bits(rz, width))
        frames_out.extend(fb)

    return {
        "header": pack_header(h_fields),
        "descriptors": pack_descriptors(descs),
        "stream": bytes(stream),
        "frames": bytes(frames_out),
        "header_off": doc["header_off"],
        "desc_off": doc["desc_off"],
        "stream_off": doc["stream_off"],
        "entry_off": doc["entry_off"],
        "frame_bytes": frame_bytes,
        "nframes": nframes,
    }


def compare_roundtrip(name: str, data: bytes, entries: bytes, encoded: dict) -> list[str]:
    """Return a list of mismatch descriptions (empty = identical)."""
    errs = []
    ho = encoded["header_off"]
    orig_h = data[ho : ho + ANIM_HEADER_SIZE]
    if orig_h != encoded["header"]:
        errs.append(
            f"header mismatch at data+{ho:#x}: orig {orig_h.hex()} got {encoded['header'].hex()}"
        )

    do = encoded["desc_off"]
    orig_d = data[do : do + len(encoded["descriptors"])]
    if orig_d != encoded["descriptors"]:
        pos = next((i for i in range(len(orig_d)) if i >= len(encoded["descriptors"]) or orig_d[i] != encoded["descriptors"][i]), 0)
        errs.append(
            f"descriptors mismatch at data+{do:#x}+{pos}: orig {orig_d.hex()} got {encoded['descriptors'].hex()}"
        )

    so = encoded["stream_off"]
    st = encoded["stream"]
    orig_s = data[so : so + len(st)]
    if orig_s != st:
        pos = next((i for i in range(min(len(orig_s), len(st))) if orig_s[i] != st[i]), 0)
        errs.append(
            f"root stream mismatch at data+{so:#x}+{pos} "
            f"(orig {len(orig_s)}B enc {len(st)}B): "
            f"orig[{pos}:{pos+8}]={orig_s[pos:pos+8].hex()} got={st[pos:pos+8].hex()}"
        )

    eo = encoded["entry_off"]
    fr = encoded["frames"]
    orig_f = entries[eo : eo + len(fr)]
    if orig_f != fr:
        pos = next((i for i in range(min(len(orig_f), len(fr))) if orig_f[i] != fr[i]), 0)
        frame_i = pos // encoded["frame_bytes"] if encoded["frame_bytes"] else 0
        off = pos % encoded["frame_bytes"] if encoded["frame_bytes"] else pos
        errs.append(
            f"joint frames mismatch at entries+{eo:#x} frame {frame_i} byte {off} "
            f"(orig {len(orig_f)}B enc {len(fr)}B): "
            f"orig={orig_f[pos:pos+8].hex()} got={fr[pos:pos+8].hex()}"
        )
    return errs


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def _json_ready(doc: dict) -> dict:
    """Drop bulky raw hex from a human JSON dump? Keep it: needed for padding."""
    return doc


def cmd_decode(args: argparse.Namespace) -> int:
    data, entries, data_offs, _ = load_segments(Path(args.root) if args.root else None)
    off = data_offs.get(args.name)
    if off is None:
        print(f"unknown or null-slot animation: {args.name}", file=sys.stderr)
        return 2
    doc = decode_anim(args.name, data, entries, off)
    text = json.dumps(_json_ready(doc), indent=2)
    if args.output:
        Path(args.output).write_text(text)
    else:
        sys.stdout.write(text + "\n")
    return 0


def cmd_encode(args: argparse.Namespace) -> int:
    doc = json.loads(Path(args.input).read_text())
    enc = encode_anim(doc, preserve_padding=not args.no_preserve_padding)
    out = Path(args.output)
    out.mkdir(parents=True, exist_ok=True)
    (out / "header.bin").write_bytes(enc["header"])
    (out / "descriptors.bin").write_bytes(enc["descriptors"])
    (out / "root_stream.bin").write_bytes(enc["stream"])
    (out / "frames.bin").write_bytes(enc["frames"])
    meta = {k: enc[k] for k in ("header_off", "desc_off", "stream_off", "entry_off", "frame_bytes", "nframes")}
    (out / "meta.json").write_text(json.dumps(meta, indent=2) + "\n")
    return 0


def cmd_roundtrip(args: argparse.Namespace) -> int:
    root = Path(args.root) if args.root else None
    data, entries, data_offs, _ = load_segments(root)
    names = args.names or ["death_neck", "death_forward_face_down", "idle", "walking"]
    failed = 0
    for name in names:
        off = data_offs.get(name)
        if off is None:
            print(f"FAIL {name}: unknown or null-slot")
            failed += 1
            continue
        doc = decode_anim(name, data, entries, off)
        enc = encode_anim(doc, preserve_padding=True)
        errs = compare_roundtrip(name, data, entries, enc)
        # Also prove the values alone (no raw padding) rewrite the defined bits
        # identically; padding is the only thing preserve_padding covers.
        enc2 = encode_anim(doc, preserve_padding=False)
        # Compare defined header + descriptors always; for streams, compare
        # after masking to the written bits only if needed. We still report
        # a clean no-padding encode against the original so we know whether
        # unread padding was non-zero.
        errs_nopad = compare_roundtrip(name, data, entries, enc2)
        h = parse_header(data, off)
        nfr = h["frames"]
        fb = h["frame_bits"] >> 3
        print(
            f"{'PASS' if not errs else 'FAIL'} {name}: "
            f"{nfr} frames, {fb} B/frame, root {h['root_bits_per_frame']} bits/frame, "
            f"flags={h['flags']}, header+{off:#x}, entries+{h['address']:#x}"
        )
        for e in errs:
            print(f"  {e}")
            failed += 1
        if errs_nopad and not errs:
            print(f"  note: no-padding encode differs (unread bits were non-zero):")
            for e in errs_nopad:
                print(f"    {e}")
        elif not errs_nopad:
            print("  no-padding encode also byte-identical (unread bits were zero or rewritten equally)")
    if failed:
        print(f"round-trip FAIL ({failed} mismatch(es))")
        return 1
    print(f"round-trip PASS ({len(names)} animations)")
    return 0


def cmd_dump_segments(args: argparse.Namespace) -> int:
    data, entries, data_offs, _ = load_segments(Path(args.root) if args.root else None)
    out = Path(args.output)
    out.mkdir(parents=True, exist_ok=True)
    (out / "animation_data.bin").write_bytes(data)
    (out / "animation_entries.bin").write_bytes(entries)
    rows = []
    for name, off in data_offs.items():
        if off is None:
            continue
        from_h = parse_header(data, off)
        rows.append({
            "name": name,
            "header_off": off,
            "entry_off": from_h["address"],
            "frames": from_h["frames"],
            "frame_bytes": from_h["frame_bits"] >> 3,
        })
    (out / "anim_offsets.json").write_text(json.dumps(rows, indent=2) + "\n")
    print(f"wrote {out / 'animation_data.bin'} ({len(data)} B), "
          f"{out / 'animation_entries.bin'} ({len(entries)} B), {len(rows)} headers")
    return 0


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", default=None, help="repo root (default: inferred)")
    sub = p.add_subparsers(dest="cmd", required=True)

    d = sub.add_parser("decode", help="decode a stock anim to JSON")
    d.add_argument("name", help="anim name without ANIM_ / PTR_ANIM_ prefix, e.g. death_neck")
    d.add_argument("-o", "--output", help="write JSON here (default stdout)")
    d.set_defaults(func=cmd_decode)

    e = sub.add_parser("encode", help="encode JSON to header/descriptors/stream/frames bins")
    e.add_argument("input", help="JSON from decode")
    e.add_argument("-o", "--output", required=True, help="output directory")
    e.add_argument("--no-preserve-padding", action="store_true")
    e.set_defaults(func=cmd_encode)

    r = sub.add_parser("roundtrip", help="decode+encode stock anims and compare to the original bytes")
    r.add_argument("names", nargs="*", help="anim names (default: death_neck death_forward_face_down idle walking)")
    r.set_defaults(func=cmd_roundtrip)

    g = sub.add_parser("dump-segments", help="write N64-endian animation_data.bin + animation_entries.bin")
    g.add_argument("-o", "--output", required=True, help="output directory")
    g.set_defaults(func=cmd_dump_segments)

    args = p.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())

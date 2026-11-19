#include "animfmt.h"

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static void wr_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* Unique mtxA channel starts for the 16-joint guard / player_gait skeleton
 * (joint 0 POSITION and joint 1 BASE share start 0). */

static void mem_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

static const uint16_t kMtxA[ANIMFMT_JOINTS] = {
    0x00, 0x00, 0x03, 0x06, 0x09, 0x0C, 0x0F, 0x12,
    0x15, 0x18, 0x1B, 0x1E, 0x21, 0x24, 0x27, 0x2A
};

uint32_t animfmtReadBits(const uint8_t *buf, size_t buf_len, uint32_t bit_offset, uint8_t bit_count)
{
    uint32_t result = 0;
    uint8_t remaining, thisb;
    uint32_t byte_index;

    if (bit_count == 0 || buf == NULL)
        return 0;
    remaining = bit_count;
    byte_index = bit_offset >> 3;
    thisb = (uint8_t)(8 - (bit_offset & 7));
    if (remaining >= thisb) {
        while (remaining >= thisb) {
            uint32_t mask = ((uint32_t)1 << thisb) - 1;
            remaining = (uint8_t)(remaining - thisb);
            if (byte_index < buf_len)
                result |= (uint32_t)(buf[byte_index] & mask) << remaining;
            result &= 0xffffu;
            byte_index++;
            thisb = 8;
        }
        thisb = 8;
    }
    if (remaining > 0) {
        if (byte_index < buf_len)
            result |= (uint32_t)(buf[byte_index] >> (thisb - remaining)) & (((uint32_t)1 << remaining) - 1);
        result &= 0xffffu;
    }
    return result;
}

void animfmtWriteBits(uint8_t *buf, size_t buf_len, uint32_t bit_offset, uint8_t bit_count, uint32_t value)
{
    uint8_t remaining = bit_count;
    uint32_t v, byte_index, bit_in;

    if (bit_count == 0 || buf == NULL)
        return;
    v = value & (((uint32_t)1 << bit_count) - 1);
    byte_index = bit_offset >> 3;
    bit_in = bit_offset & 7;
    while (remaining > 0) {
        uint32_t space = 8 - bit_in;
        uint32_t take = remaining < space ? remaining : space;
        uint32_t shift = remaining - take;
        uint32_t bits = (v >> shift) & (((uint32_t)1 << take) - 1);
        uint32_t pos = 8 - bit_in - take;
        uint32_t mask;
        if (byte_index >= buf_len)
            return;
        mask = (((uint32_t)1 << take) - 1) << pos;
        buf[byte_index] = (uint8_t)((buf[byte_index] & ~mask) | (bits << pos));
        remaining = (uint8_t)(remaining - take);
        byte_index++;
        bit_in = 0;
    }
}

static uint16_t sign_extend16(uint32_t value, uint8_t bit_count)
{
    if (bit_count == 0 || bit_count >= 16)
        return (uint16_t)(value & 0xffffu);
    if (value & ((uint32_t)1 << (bit_count - 1)))
        value |= (((uint32_t)1 << (16 - bit_count)) - 1) << bit_count;
    return (uint16_t)(value & 0xffffu);
}

int animfmtParseHeader(const uint8_t *data, uint32_t size, uint32_t offset, AnimFmtHeader *out)
{
    const uint8_t *p;
    if (data == NULL || out == NULL || offset + ANIMFMT_HEADER_SIZE > size)
        return -1;
    p = data + offset;
    out->address = be32(p + 0);
    out->frames = be16(p + 4);
    out->angle_bits = p[6];
    out->flags = p[7];
    out->desc_off = be32(p + 8);
    out->root_bits_per_frame = be16(p + 12);
    out->frame_bits = be16(p + 14);
    out->stream_off = be32(p + 16);
    out->header_off = offset;
    return 0;
}

int animfmtParseDescs(const uint8_t *data, uint32_t size, const AnimFmtHeader *h, AnimFmtDesc *out, int *n_out)
{
    uint32_t start, end, i, n, k;
    if (data == NULL || h == NULL || out == NULL)
        return -1;
    start = h->desc_off;
    end = h->stream_off;
    if (end < start || (end - start) % 6u != 0 || end > size)
        return -1;
    n = (end - start) / 6u;
    if (n > ANIMFMT_ROOT_CHANS)
        n = ANIMFMT_ROOT_CHANS;
    for (k = 0, i = start; k < n; k++, i += 6) {
        out[k].bit_offset = be16(data + i);
        out[k].bit_count = data[i + 2];
        out[k].pad = data[i + 3];
        out[k].value_offset = be16(data + i + 4);
    }
    if (n_out)
        *n_out = (int)n;
    return 0;
}

uint32_t animfmtOwnedRootBytes(const AnimFmtHeader *h, const AnimFmtDesc *descs)
{
    uint32_t end_bit = 0;
    int i;
    if (h == NULL || descs == NULL)
        return 0;
    for (i = 0; i < ANIMFMT_ROOT_CHANS; i++) {
        uint32_t last = (uint32_t)descs[i].bit_offset + descs[i].bit_count;
        if (h->root_bits_per_frame > 0 && h->frames > 0)
            last += (uint32_t)h->root_bits_per_frame * (h->frames - 1);
        if (last > end_bit)
            end_bit = last;
    }
    return (end_bit + 7u) / 8u;
}

static uint16_t read_root(const uint8_t *stream, uint32_t stream_len, const AnimFmtDesc *d, uint32_t extra)
{
    uint32_t bits = animfmtReadBits(stream, stream_len, extra + d->bit_offset, d->bit_count);
    uint16_t sx = sign_extend16(bits, d->bit_count);
    return (uint16_t)((uint16_t)d->value_offset + sx);
}

static uint16_t read_angle(const uint8_t *frame, uint32_t frame_len, uint8_t width, uint32_t bit_off)
{
    uint32_t raw = animfmtReadBits(frame, frame_len, bit_off, width);
    return (uint16_t)((raw << (16 - width)) & 0xffffu);
}

int animfmtDecode(const uint8_t *data, uint32_t data_size,
                  const uint8_t *entries, uint32_t entries_size,
                  uint32_t header_off,
                  AnimFmtHeader *h, AnimFmtDesc *descs,
                  AnimFmtFrame *frames, uint32_t frames_cap, uint32_t *nframes)
{
    uint32_t fb, span, fi, ji;
    int nd = 0;
    uint8_t width;

    if (animfmtParseHeader(data, data_size, header_off, h) != 0)
        return -1;
    if (animfmtParseDescs(data, data_size, h, descs, &nd) != 0 || nd != ANIMFMT_ROOT_CHANS)
        return -2;
    fb = (uint32_t)h->frame_bits >> 3;
    if (fb != ANIMFMT_CHAR_FRAME_BYTES)
        return -3; /* not a character anim */
    if (h->frames > frames_cap)
        return -4;
    width = h->angle_bits;
    span = animfmtOwnedRootBytes(h, descs);
    if (h->stream_off + span > data_size)
        return -5;
    if ((uint64_t)h->address + (uint64_t)h->frames * fb > entries_size)
        return -6;

    for (fi = 0; fi < h->frames; fi++) {
        uint32_t extra = (uint32_t)h->root_bits_per_frame * fi;
        const uint8_t *src = entries + h->address + fi * fb;
        int c;
        for (c = 0; c < ANIMFMT_ROOT_CHANS; c++)
            frames[fi].root[c] = read_root(data + h->stream_off, span, &descs[c], extra);
        for (ji = 0; ji < ANIMFMT_JOINTS; ji++) {
            uint32_t base = (uint32_t)kMtxA[ji] * width;
            frames[fi].joints[ji][0] = read_angle(src, fb, width, base);
            frames[fi].joints[ji][1] = read_angle(src, fb, width, base + width);
            frames[fi].joints[ji][2] = read_angle(src, fb, width, base + 2u * width);
        }
    }
    if (nframes)
        *nframes = h->frames;
    return 0;
}

int animfmtEncode(const AnimFmtHeader *h, const AnimFmtDesc *descs,
                  const AnimFmtFrame *frames, uint32_t nframes,
                  uint8_t *header_out,
                  uint8_t *descs_out,
                  uint8_t *stream_out, uint32_t stream_cap, uint32_t *stream_len,
                  uint8_t *frames_out, uint32_t frames_cap, uint32_t *frames_len)
{
    uint32_t fb, span, fi, ji;
    uint8_t width;
    uint8_t written[64];

    if (h == NULL || descs == NULL || frames == NULL || header_out == NULL || descs_out == NULL)
        return -1;
    if (nframes != h->frames)
        return -2;
    fb = (uint32_t)h->frame_bits >> 3;
    if (fb != ANIMFMT_CHAR_FRAME_BYTES)
        return -3;
    width = h->angle_bits;
    span = animfmtOwnedRootBytes(h, descs);
    if (stream_out == NULL || stream_cap < span)
        return -4;
    if (frames_out == NULL || frames_cap < nframes * fb)
        return -5;

    wr_be32(header_out + 0, h->address);
    wr_be16(header_out + 4, h->frames);
    header_out[6] = h->angle_bits;
    header_out[7] = h->flags;
    wr_be32(header_out + 8, h->desc_off);
    wr_be16(header_out + 12, h->root_bits_per_frame);
    wr_be16(header_out + 14, h->frame_bits);
    wr_be32(header_out + 16, h->stream_off);

    {
        int c;
        for (c = 0; c < ANIMFMT_ROOT_CHANS; c++) {
            wr_be16(descs_out + c * 6, descs[c].bit_offset);
            descs_out[c * 6 + 2] = descs[c].bit_count;
            descs_out[c * 6 + 3] = descs[c].pad;
            wr_be16(descs_out + c * 6 + 4, descs[c].value_offset);
        }
    }

    mem_zero(stream_out, span);
    for (fi = 0; fi < nframes; fi++) {
        uint32_t extra = (uint32_t)h->root_bits_per_frame * fi;
        int c;
        for (c = 0; c < ANIMFMT_ROOT_CHANS; c++) {
            uint32_t packed = 0;
            if (descs[c].bit_count > 0) {
                packed = (uint32_t)(uint16_t)(frames[fi].root[c] - descs[c].value_offset);
                packed &= ((uint32_t)1 << descs[c].bit_count) - 1;
            }
            animfmtWriteBits(stream_out, span, extra + descs[c].bit_offset, descs[c].bit_count, packed);
        }
    }
    if (stream_len)
        *stream_len = span;

    mem_zero(frames_out, nframes * fb);
    mem_zero(written, sizeof written);
    for (fi = 0; fi < nframes; fi++) {
        uint8_t *fb_ptr = frames_out + fi * fb;
        mem_zero(written, sizeof written);
        /* Joints 0 (POSITION) and 1 (BASE, pelvis) share channel 0; the
         * BASE rotation is the one rendered, so walk the joints from the
         * last to the first and let the last user of a channel win (v25fix;
         * before, joint 0 won and an authored pelvis rotation was lost).
         * Decoded stock frames have joint 0 == joint 1: still bit-exact. */
        for (ji = ANIMFMT_JOINTS; ji-- > 0;) {
            uint32_t mtx = kMtxA[ji];
            uint32_t base, k;
            if (mtx < 64 && written[mtx])
                continue;
            if (mtx < 64)
                written[mtx] = 1;
            base = mtx * width;
            for (k = 0; k < 3; k++) {
                uint32_t packed = ((uint32_t)frames[fi].joints[ji][k] >> (16 - width)) & (((uint32_t)1 << width) - 1);
                animfmtWriteBits(fb_ptr, fb, base + k * width, width, packed);
            }
        }
    }
    if (frames_len)
        *frames_len = nframes * fb;
    return 0;
}

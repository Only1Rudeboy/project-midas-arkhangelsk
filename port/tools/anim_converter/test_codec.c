/* Offline round-trip of stock character anims against dumped N64 segments.
 * Usage: test_codec animation_data.bin animation_entries.bin
 * Not the game. */
#include "animfmt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_all(const char *path, uint32_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long n;
    if (!f) {
        perror(path);
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (uint8_t *)malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *len = (uint32_t)n;
    return buf;
}

static int roundtrip_one(const char *name, uint32_t header_off,
                         const uint8_t *data, uint32_t dlen,
                         const uint8_t *entries, uint32_t elen)
{
    AnimFmtHeader h;
    AnimFmtDesc descs[ANIMFMT_ROOT_CHANS];
    AnimFmtFrame *frames;
    uint8_t header_out[ANIMFMT_HEADER_SIZE];
    uint8_t descs_out[ANIMFMT_ROOT_CHANS * 6];
    uint8_t *stream_out = NULL, *frames_out = NULL;
    uint32_t stream_len = 0, frames_len = 0, nframes = 0, span, fb;
    int rc, errs = 0;

    frames = (AnimFmtFrame *)malloc(sizeof(AnimFmtFrame) * 2048);
    if (!frames) {
        printf("FAIL %s: oom\n", name);
        return 1;
    }
    rc = animfmtDecode(data, dlen, entries, elen, header_off, &h, descs, frames, 2048, &nframes);
    if (rc != 0) {
        printf("FAIL %s: decode rc=%d\n", name, rc);
        free(frames);
        return 1;
    }
    span = animfmtOwnedRootBytes(&h, descs);
    fb = (uint32_t)h.frame_bits >> 3;
    stream_out = (uint8_t *)malloc(span ? span : 1);
    frames_out = (uint8_t *)malloc((size_t)nframes * fb);
    if (!stream_out || !frames_out) {
        printf("FAIL %s: oom encode buffers\n", name);
        free(frames);
        free(stream_out);
        free(frames_out);
        return 1;
    }
    rc = animfmtEncode(&h, descs, frames, nframes, header_out, descs_out,
                       stream_out, span, &stream_len, frames_out, nframes * fb, &frames_len);
    if (rc != 0) {
        printf("FAIL %s: encode rc=%d\n", name, rc);
        errs++;
        goto done;
    }
    if (memcmp(data + h.header_off, header_out, ANIMFMT_HEADER_SIZE) != 0) {
        printf("FAIL %s: header bytes differ\n", name);
        errs++;
    }
    if (memcmp(data + h.desc_off, descs_out, ANIMFMT_ROOT_CHANS * 6) != 0) {
        printf("FAIL %s: descriptor bytes differ\n", name);
        errs++;
    }
    if (stream_len != span || memcmp(data + h.stream_off, stream_out, stream_len) != 0) {
        printf("FAIL %s: root stream bytes differ (len %u vs %u)\n", name, stream_len, span);
        errs++;
    }
    if (frames_len != nframes * fb || memcmp(entries + h.address, frames_out, frames_len) != 0) {
        uint32_t i, pos = 0;
        for (i = 0; i < frames_len; i++) {
            if (entries[h.address + i] != frames_out[i]) {
                pos = i;
                break;
            }
        }
        printf("FAIL %s: joint frames differ at byte %u (frame %u)\n", name, pos, fb ? pos / fb : 0);
        errs++;
    }
    if (errs == 0)
        printf("PASS %s: %u frames, %u B/frame, root %u bits/frame, flags=%u\n",
               name, nframes, fb, h.root_bits_per_frame, h.flags);
done:
    free(frames);
    free(stream_out);
    free(frames_out);
    return errs;
}

/* v25fix: joints 0 (POSITION) and 1 (BASE, pelvis) share channel 0. An
 * authored frame where only the BASE rotation differs must keep that BASE
 * rotation after encode -> decode (the pelvis the body is rendered with). */
static int base_channel_one(const uint8_t *data, uint32_t dlen,
                            const uint8_t *entries, uint32_t elen)
{
    AnimFmtHeader h;
    AnimFmtDesc descs[ANIMFMT_ROOT_CHANS];
    AnimFmtFrame *frames, *back;
    uint8_t header_out[ANIMFMT_HEADER_SIZE];
    uint8_t descs_out[ANIMFMT_ROOT_CHANS * 6];
    uint8_t *stream_out = NULL, *frames_out = NULL, *ent2 = NULL;
    uint32_t stream_len = 0, frames_len = 0, nframes = 0, n2 = 0, span, fb, fi, k;
    int rc, errs = 0;
    static const uint16_t kBase[3] = { 0x2000, 0x1234, 0xE000 };

    frames = (AnimFmtFrame *)malloc(sizeof(AnimFmtFrame) * 2048);
    back = (AnimFmtFrame *)malloc(sizeof(AnimFmtFrame) * 2048);
    ent2 = (uint8_t *)malloc(elen);
    if (!frames || !back || !ent2) {
        printf("FAIL base_channel: oom\n");
        errs++;
        goto done;
    }
    rc = animfmtDecode(data, dlen, entries, elen, 0x2E64, &h, descs, frames, 2048, &nframes);
    if (rc != 0 || nframes < 2) {
        printf("FAIL base_channel: decode rc=%d\n", rc);
        errs++;
        goto done;
    }
    for (fi = 0; fi < nframes; fi++)
        for (k = 0; k < 3; k++)
            frames[fi].joints[1][k] = (uint16_t)(kBase[k] + fi * 64u);
    span = animfmtOwnedRootBytes(&h, descs);
    fb = (uint32_t)h.frame_bits >> 3;
    stream_out = (uint8_t *)malloc(span ? span : 1);
    frames_out = (uint8_t *)malloc((size_t)nframes * fb);
    if (!stream_out || !frames_out) {
        printf("FAIL base_channel: oom encode buffers\n");
        errs++;
        goto done;
    }
    rc = animfmtEncode(&h, descs, frames, nframes, header_out, descs_out,
                       stream_out, span, &stream_len, frames_out, nframes * fb, &frames_len);
    if (rc != 0) {
        printf("FAIL base_channel: encode rc=%d\n", rc);
        errs++;
        goto done;
    }
    memcpy(ent2, entries, elen);
    memcpy(ent2 + h.address, frames_out, frames_len);
    rc = animfmtDecode(data, dlen, ent2, elen, 0x2E64, &h, descs, back, 2048, &n2);
    if (rc != 0 || n2 != nframes) {
        printf("FAIL base_channel: re-decode rc=%d\n", rc);
        errs++;
        goto done;
    }
    for (fi = 0; fi < nframes && errs == 0; fi++) {
        uint16_t mask = (uint16_t)(0xFFFFu << (16 - h.angle_bits));
        for (k = 0; k < 3; k++) {
            uint16_t want = (uint16_t)((kBase[k] + fi * 64u) & mask);
            if ((back[fi].joints[1][k] & mask) != want || (back[fi].joints[0][k] & mask) != want) {
                printf("FAIL base_channel: frame %u axis %u BASE %04x POS %04x want %04x\n",
                       fi, k, back[fi].joints[1][k], back[fi].joints[0][k], want);
                errs++;
                break;
            }
        }
    }
    if (errs == 0)
        printf("PASS base_channel: authored BASE rotation survives encode (%u frames)\n", nframes);
done:
    free(frames);
    free(back);
    free(ent2);
    free(stream_out);
    free(frames_out);
    return errs;
}

int main(int argc, char **argv)
{
    uint8_t *data = NULL, *entries = NULL;
    uint32_t dlen = 0, elen = 0;
    int failed = 0;
    /* header offsets from assets/animationtable_data.h (stock US ROM layout) */
    static const struct { const char *name; uint32_t off; } kAnims[] = {
        { "death_neck", 0x2E64 },
        { "death_forward_face_down", 0x30B8 },
        { "idle", 0x1C },
        { "walking", 0x4018 },
    };
    unsigned i;

    if (argc < 3) {
        fprintf(stderr, "usage: test_codec animation_data.bin animation_entries.bin\n");
        return 2;
    }
    data = read_all(argv[1], &dlen);
    entries = read_all(argv[2], &elen);
    if (!data || !entries) {
        free(data);
        free(entries);
        return 2;
    }
    if (dlen < ANIMFMT_DATA_SEG_SIZE || elen < ANIMFMT_ENTRIES_SEG_SIZE)
        printf("note: segment sizes %u / %u (expected %u / %u)\n",
               dlen, elen, ANIMFMT_DATA_SEG_SIZE, ANIMFMT_ENTRIES_SEG_SIZE);
    for (i = 0; i < sizeof kAnims / sizeof kAnims[0]; i++)
        failed += roundtrip_one(kAnims[i].name, kAnims[i].off, data, dlen, entries, elen);
    failed += base_channel_one(data, dlen, entries, elen);
    free(data);
    free(entries);
    if (failed) {
        printf("FAIL test_codec (%d mismatches)\n", failed);
        return 1;
    }
    printf("PASS test_codec (4 animations + BASE channel)\n");
    return 0;
}

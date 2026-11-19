/* N64 character-animation codec (16-joint guard / player_gait skeleton).
 * Bit packing matches src/game/model.c (MSB-first streams).
 * Works on the byte-exact big-endian N64 image of animation_data /
 * animation_entries. Aircraft anims (5 B/frame) are out of scope. */
#ifndef ANIMFMT_H
#define ANIMFMT_H

#include <stdint.h>
#include <stddef.h>

#define ANIMFMT_HEADER_SIZE     0x14u
#define ANIMFMT_DATA_SEG_SIZE   0xE7E0u
#define ANIMFMT_ENTRIES_SEG_SIZE 0x169EC0u
#define ANIMFMT_JOINTS          16
#define ANIMFMT_ROOT_CHANS      4
#define ANIMFMT_CHAR_FRAME_BYTES 68

typedef struct {
    uint32_t address;
    uint16_t frames;
    uint8_t  angle_bits;
    uint8_t  flags;
    uint32_t desc_off;
    uint16_t root_bits_per_frame;
    uint16_t frame_bits;
    uint32_t stream_off;
    uint32_t header_off;
} AnimFmtHeader;

typedef struct {
    uint16_t bit_offset;
    uint8_t  bit_count;
    uint8_t  pad;
    uint16_t value_offset;
} AnimFmtDesc;

typedef struct {
    uint16_t root[ANIMFMT_ROOT_CHANS];
    uint16_t joints[ANIMFMT_JOINTS][3]; /* left-justified u16 Euler */
} AnimFmtFrame;

/* Read/write `bit_count` bits at `bit_offset` (MSB-first, model.c convention). */
uint32_t animfmtReadBits(const uint8_t *buf, size_t buf_len, uint32_t bit_offset, uint8_t bit_count);
void     animfmtWriteBits(uint8_t *buf, size_t buf_len, uint32_t bit_offset, uint8_t bit_count, uint32_t value);

int animfmtParseHeader(const uint8_t *data, uint32_t size, uint32_t offset, AnimFmtHeader *out);
int animfmtParseDescs(const uint8_t *data, uint32_t size, const AnimFmtHeader *h, AnimFmtDesc *out /*[4]*/, int *n_out);

/* Decode one character anim into caller-provided frames[nframes]. */
int animfmtDecode(const uint8_t *data, uint32_t data_size,
                  const uint8_t *entries, uint32_t entries_size,
                  uint32_t header_off,
                  AnimFmtHeader *h, AnimFmtDesc *descs,
                  AnimFmtFrame *frames, uint32_t frames_cap, uint32_t *nframes);

/* Encode from decoded values. Buffers must be large enough:
 * header 0x14, descs 24, stream owned_span, frames nframes*68.
 * Returns 0 on success. Does not copy unread padding (zero-fills the rest);
 * stock character anims have been verified byte-identical this way. */
int animfmtEncode(const AnimFmtHeader *h, const AnimFmtDesc *descs,
                  const AnimFmtFrame *frames, uint32_t nframes,
                  uint8_t *header_out /*[0x14]*/,
                  uint8_t *descs_out  /*[24]*/,
                  uint8_t *stream_out, uint32_t stream_cap, uint32_t *stream_len,
                  uint8_t *frames_out, uint32_t frames_cap, uint32_t *frames_len);

uint32_t animfmtOwnedRootBytes(const AnimFmtHeader *h, const AnimFmtDesc *descs);

#endif

/*
 * lowheap.c - LD_PRELOAD test shim for the Linux -m32 build (box only).
 *
 * Reproduces the Windows CRT heap's address layout: every small heap block
 * (<= 1 MB) is handed out BELOW 0x10000000, in the upper half of the 16 MB
 * slices of segments 1..7 and 0x0B..0x0F, so a malloc'd pointer that ends up
 * in a display list collides with an installed N64 segment exactly as it does
 * on Windows (v10's font noise). The upper halves keep heap words apart from
 * legitimate segment offsets (< 8 MB), so the seg_addr checker
 * (MIDAS_DEV_HARNESS, gfx_pc.cpp) can tell them apart.
 *
 * Build:  gcc -m32 -O2 -shared -fPIC -o lowheap.so lowheap.c -lpthread
 * Use:    LD_PRELOAD=/path/lowheap.so ./ProjectMidas ...
 *         MIDAS_LOWHEAP_LOG=1 prints the region map and the final usage.
 *         MIDAS_LOWHEAP_HIGH=1 puts the regions at 0x80000000+ instead: the
 *         /LARGEADDRESSAWARE test (every small malloc is a "negative" pointer).
 *
 * Size-class allocator (16 B .. 1 MB, power of two, per-class free lists, one
 * global spin lock). Anything larger, or anything once the low regions are
 * full, goes to glibc (__libc_*). Never used in a shipped build.
 */
#define _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>

extern void *__libc_malloc(size_t);
extern void *__libc_calloc(size_t, size_t);
extern void *__libc_realloc(void *, size_t);
extern void __libc_free(void *);
extern void *__libc_memalign(size_t, size_t);

#define HDR 16u
#define MAGIC 0x4C4F5748u /* "LOWH" */
#define NCLASS 17          /* 16 .. 1 MB */
#define MAXSMALL (1u << 20)

struct hdr { uint32_t magic, cls, off, pad; }; /* off: bytes from block start to this header */

static volatile int s_lock;
static int s_init;
static uintptr_t s_lo[16], s_hi[16], s_cur[16];
static int s_nreg, s_reg;
static void *s_free[NCLASS];
static size_t s_used, s_fallback;

static void lk(void) { while (__sync_lock_test_and_set(&s_lock, 1)) { } }
static void ul(void) { __sync_lock_release(&s_lock); }

static void wr(const char *s) { (void) !write(2, s, strlen(s)); }
static void wrhex(uintptr_t v) { char b[11]; int i; b[0]='0'; b[1]='x'; for (i = 0; i < 8; i++) b[2+i] = "0123456789abcdef"[(v >> (28 - 4*i)) & 15]; b[10] = 0; wr(b); }

static void init(void)
{
    static const int segs[] = { 1, 2, 3, 4, 5, 6, 7, 0xB, 0xC, 0xD, 0xE, 0xF };
    unsigned i;
    int log = 0, high = 0;
    {
        extern char **environ;
        char **e;
        for (e = environ; e && *e; e++)
        {
            if (strncmp(*e, "MIDAS_LOWHEAP_LOG=1", 19) == 0) log = 1;
            if (strncmp(*e, "MIDAS_LOWHEAP_HIGH=1", 20) == 0) high = 1; /* LAA test: heap at 0x80000000+ */
        }
    }
    s_init = 1;
    for (i = 0; i < sizeof(segs) / sizeof(segs[0]); i++)
    {
        uintptr_t a = high ? (0x80000000u + ((uintptr_t) i << 24))
                           : (((uintptr_t) segs[i] << 24) | 0x800000u);
        void *p = mmap((void *) a, 0x800000u, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        if (p == MAP_FAILED || (uintptr_t) p != a) { if (p != MAP_FAILED) munmap(p, 0x800000u); continue; }
        s_lo[s_nreg] = a; s_cur[s_nreg] = a; s_hi[s_nreg] = a + 0x800000u; s_nreg++;
        if (log) { wr("lowheap: region "); wrhex(a); wr("\n"); }
    }
}

int midas_lowheap_owns(const void *p)
{
    uintptr_t a = (uintptr_t) p;
    int i;
    for (i = 0; i < s_nreg; i++) if (a >= s_lo[i] && a < s_hi[i]) return 1;
    return 0;
}

static int cls_of(size_t n) { int c = 0; size_t s = 16; while (s < n) { s <<= 1; c++; } return c; }

/* one block of class c (raw, includes room for the header) */
static void *raw_get(int c)
{
    size_t sz = (size_t) 16 << c;
    void *b = s_free[c];
    int tries;
    if (b) { s_free[c] = *(void **) b; return b; }
    /* round-robin over the slices so every segment number gets hit */
    for (tries = 0; tries < s_nreg; tries++)
    {
        int r = (s_reg + tries) % s_nreg;
        uintptr_t p = (s_cur[r] + 15u) & ~(uintptr_t) 15u;
        if (p + sz <= s_hi[r]) { s_cur[r] = p + sz; s_reg = (r + 1) % s_nreg; return (void *) p; }
    }
    return NULL;
}

static void *small_alloc(size_t n, size_t align)
{
    size_t need;
    int c;
    uint8_t *b, *u;
    struct hdr *h;
    if (align < HDR) align = HDR;
    need = n + HDR + (align > HDR ? align : 0);
    if (need > MAXSMALL) return NULL;
    c = cls_of(need);
    lk();
    if (!s_init) init();
    b = raw_get(c);
    if (b) s_used += (size_t) 16 << c;
    ul();
    if (!b) return NULL;
    u = (uint8_t *) (((uintptr_t) b + HDR + align - 1) & ~(uintptr_t) (align - 1));
    h = (struct hdr *) (u - HDR);
    h->magic = MAGIC; h->cls = (uint32_t) c; h->off = (uint32_t) (u - b); h->pad = 0;
    return u;
}

static size_t small_size(void *p) { struct hdr *h = (struct hdr *) ((uint8_t *) p - HDR); return ((size_t) 16 << h->cls) - h->off; }

static void small_free(void *p)
{
    struct hdr *h = (struct hdr *) ((uint8_t *) p - HDR);
    void *b = (uint8_t *) p - h->off;
    int c = (int) h->cls;
    if (h->magic != MAGIC) return; /* not ours / corrupted: leak rather than crash */
    h->magic = 0;
    lk();
    *(void **) b = s_free[c]; s_free[c] = b;
    s_used -= (size_t) 16 << c;
    ul();
}

void *malloc(size_t n)
{
    void *p = small_alloc(n ? n : 1, 16);
    if (p) return p;
    s_fallback++;
    return __libc_malloc(n);
}
void free(void *p)
{
    if (!p) return;
    if (midas_lowheap_owns(p)) { small_free(p); return; }
    __libc_free(p);
}
void *calloc(size_t a, size_t b)
{
    size_t n = a * b;
    void *p;
    if (b && n / b != a) { errno = ENOMEM; return NULL; }
    p = small_alloc(n ? n : 1, 16);
    if (p) { memset(p, 0, n); return p; }  /* recycled blocks are dirty */
    s_fallback++;
    return __libc_calloc(a, b);
}
void *realloc(void *p, size_t n)
{
    void *q;
    size_t old;
    if (!p) return malloc(n);
    if (!midas_lowheap_owns(p)) return __libc_realloc(p, n);
    if (n == 0) { free(p); return NULL; }
    old = small_size(p);
    if (n <= old) return p;
    q = malloc(n);
    if (!q) return NULL;
    memcpy(q, p, old);
    free(p);
    return q;
}
void *memalign(size_t al, size_t n)
{
    void *p = small_alloc(n ? n : 1, al);
    if (p) return p;
    return __libc_memalign(al, n);
}
void *aligned_alloc(size_t al, size_t n) { return memalign(al, n); }
int posix_memalign(void **out, size_t al, size_t n)
{
    void *p = memalign(al, n);
    if (!p) return ENOMEM;
    *out = p;
    return 0;
}
void *valloc(size_t n) { return memalign(4096, n); }
void *pvalloc(size_t n) { return memalign(4096, (n + 4095) & ~(size_t) 4095); }
size_t malloc_usable_size(void *p)
{
    extern size_t __malloc_usable_size(void *) __attribute__((weak));
    if (!p) return 0;
    if (midas_lowheap_owns(p)) return small_size(p);
    return 0; /* glibc blocks: callers here never ask */
}

__attribute__((destructor)) static void fini(void)
{
    extern char **environ;
    char **e;
    for (e = environ; e && *e; e++)
        if (strncmp(*e, "MIDAS_LOWHEAP_LOG=1", 19) == 0)
        { wr("lowheap: in use at exit "); wrhex(s_used); wr(" bytes, fallbacks "); wrhex(s_fallback); wr("\n"); }
}

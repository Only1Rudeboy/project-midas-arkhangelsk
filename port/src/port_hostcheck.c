/**
 * port_hostcheck.c - v12 dev-harness helper for gfx_pc.cpp's seg_addr check:
 * is this word (below 0x10000000) a live C-heap address? Only built with
 * MIDAS_DEV_HARNESS; see port_hostptr.h for the rule it polices.
 *
 *   Linux:   tools/lowheap blocks (midas_lowheap_owns, found with dlsym when
 *            the shim is preloaded) and glibc's brk heap [end, sbrk(0)).
 *   Windows: committed MEM_PRIVATE memory that is not this thread's stack
 *            (the CRT heap; the image and the arenas are never below
 *            0x10000000). Cached per 64 KB.
 * MIDAS_HOSTPTR_CHECK=0 switches it off.
 */
#ifdef MIDAS_DEV_HARNESS
#if !defined(_WIN32)
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdlib.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
extern char end;
#endif

const char *portHostPtrHeapKind(uintptr_t w1)
{
    static int mode = -1;
#if defined(_WIN32)
    static uint32_t okpages[256];
    MEMORY_BASIC_INFORMATION mbi;
    uint32_t pg = (uint32_t) (w1 >> 16);

    if (mode < 0)
    {
        const char *e = getenv("MIDAS_HOSTPTR_CHECK");
        mode = !(e != NULL && e[0] == '0');
    }
    if (!mode || okpages[pg & 255] == pg + 1)
    {
        return NULL;
    }
    if (VirtualQuery((LPCVOID) w1, &mbi, sizeof(mbi)) == sizeof(mbi) && mbi.State == MEM_COMMIT
        && mbi.Type == MEM_PRIVATE && !(mbi.Protect & PAGE_GUARD))
    {
        NT_TIB *tib = (NT_TIB *) NtCurrentTeb();
        if (!(w1 >= (uintptr_t) tib->StackLimit && w1 < (uintptr_t) tib->StackBase))
        {
            return "Win32 heap (malloc)";
        }
    }
    okpages[pg & 255] = pg + 1;
    return NULL;
#else
    static int (*owns)(const void *);
    static uintptr_t brk_lo, brk_hi;
    static unsigned refresh;

    if (mode < 0)
    {
        const char *e = getenv("MIDAS_HOSTPTR_CHECK");
        mode = !(e != NULL && e[0] == '0');
        owns = (int (*)(const void *)) dlsym(RTLD_DEFAULT, "midas_lowheap_owns");
        brk_lo = (uintptr_t) &end;
    }
    if (!mode)
    {
        return NULL;
    }
    if (owns != NULL && owns((const void *) w1))
    {
        return "lowheap (malloc)";
    }
    if ((refresh++ & 1023u) == 0 || w1 >= brk_hi)
    {
        brk_hi = (uintptr_t) sbrk(0);
    }
    if (w1 >= brk_lo && w1 < brk_hi)
    {
        return "brk heap (malloc)";
    }
    return NULL;
#endif
}
#endif

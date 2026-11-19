/**
 * PORT_IS_HOST_ADDR(v): is this 32-bit word a real host pointer, as opposed to
 * an N64 segment word (0x0Sxxxxxx) or a file offset?
 *
 * On PC, every pointer a display list holds must live at or above 0x10000000:
 * the Windows image is rebased there, the Linux image sits at 0x08048000
 * (segments 8/9 are never installed), both arenas are pinned at 0x20000000+
 * and port data goes through portAllocHigh (pcsched.c).
 *
 * THE C HEAP DOES NOT FOLLOW THIS RULE. The Win32 CRT heap and the Linux brk
 * heap both hand out addresses below 0x10000000, so a malloc'd display list,
 * vertex/matrix buffer, texture image or palette can be misread as a segment
 * word (v10's font noise). Rule: anything the RDP interpreter dereferences
 * (G_DL, G_VTX, G_MTX, G_SETTIMG, TLUT) comes from the image, an arena or
 * portAllocHigh - never from malloc/calloc/realloc/new. Debug builds
 * (MIDAS_DEV_HARNESS) check this in seg_addr; tools/lowheap forces every heap
 * block low on Linux to reproduce the Windows layout on the box.
 *
 * The original Xbox can't follow that rule: the XBE base is forced to
 * 0x00010000, so the whole image (assets and static buffers) overlaps the N64
 * segment 0/1 word range. There the test is "above 0x10000000 OR inside the
 * image" (xbox_sys.c reads the image size from the XBE header at boot). The
 * heap rule above applies there too. See docs/port/xbox-port.md.
 */
#ifndef PORT_HOSTPTR_H
#define PORT_HOSTPTR_H

#ifdef GE_XBOX
#ifdef __cplusplus
extern "C" {
#endif
int portXboxIsHostAddr(unsigned int v);
#ifdef __cplusplus
}
#endif
#define PORT_IS_HOST_ADDR(v) (portXboxIsHostAddr((unsigned int) (v)))
#else
#define PORT_IS_HOST_ADDR(v) ((unsigned int) (v) >= 0x10000000u)
#endif

#endif

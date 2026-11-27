cmake_minimum_required(VERSION 3.16)
project(ge007 C)

# GoldenEye PC port build (docs/port/PORT-PLAN.md). Built 32-bit first, which
# defuses the codebase's pointer<->s32 casts and keeps Gfx 8 bytes.
# The N64 ROM build stays on the classic Makefile; this file is PC-only.

set(CMAKE_C_STANDARD 11)

add_compile_options(
    -m32
    # Use SSE scalar floats so every operation rounds to single precision like
    # the N64 FPU; x87's 80-bit excess precision flips borderline comparisons
    # (it broke the stan.c tile-walk edge test and room visibility in Egypt).
    -msse2
    -mfpmath=sse
    -fno-strict-aliasing
    -fwrapv
    -funsigned-char
    # crash-handler EBP-chain walk (port/src/main.c) needs real frame pointers
    -fno-omit-frame-pointer
    # DWARF in every build (incl. Windows PE): zero runtime cost, and it
    # upgrades crash symbolization from symbol+offset to file:line
    # (addr2line/gdb work on the exe directly)
    -g
    # -O2, keeping the flags that defuse decompiled-code UB (-fno-strict-aliasing
    # -fwrapv -funsigned-char -msse2 -mfpmath=sse); verified pixel-identical to
    # the old -Og build (see docs/port/optimisation-inventory.md).
    -O2
    # (-w moved to target_compile_options(ge ...) at the end, so the
    # ge_warncheck gate below can compile the port files with warnings.)
    # C-only: game code is self-contained against repo-local headers;
    # fast3d C++ needs hosted stdlib and no ms-extensions quirks.
    $<$<COMPILE_LANGUAGE:C>:-ffreestanding>
    $<$<COMPILE_LANGUAGE:C>:-fms-extensions>
    $<$<COMPILE_LANGUAGE:C>:-fcommon>
)
# -no-pie: the compiled-in asset objects (below) are built -fno-pic so their
# pointer-laden .data needs no PIC indirection; a PIE final link would reject
# their R_386_32 relocations. MinGW PE has no PIE concept and its gcc driver
# rejects the flag, so it is ELF-only.
option(MIDAS_LARGE_ADDRESS_AWARE "Windows: set IMAGE_FILE_LARGE_ADDRESS_AWARE (4 GB on x64)" ON)
if(WIN32)
    # Statically link libstdc++/libgcc so the exe needs no extra DLLs, set the
    # image base above the N64 segment range so gfx_pc.cpp seg_addr can tell
    # addresses from segment refs, and use a 16MB stack (recursive room/portal
    # walks overflow 1MB).
    add_link_options(-m32 -static-libgcc -static-libstdc++
                     -Wl,--image-base=0x10000000 -Wl,--disable-dynamicbase
                     -Wl,--stack,16777216
                     # v12: 4 GB user space on 64-bit Windows instead of 2 GB
                     # (HD textures + Dam v2 ~640 MB RGBA). Box-tested with
                     # tools/lowheap MIDAS_LOWHEAP_HIGH=1 (all heap >= 0x80000000).
                     $<$<BOOL:${MIDAS_LARGE_ADDRESS_AWARE}>:-Wl,--large-address-aware>)
    link_libraries(dbghelp)
else()
    add_link_options(-m32 -no-pie)
endif()

add_compile_definitions(
    VERSION_US LANG_US REFRESH_NTSC
    LEFTOVERDEBUG LEFTOVERSPECTRUM BUGFIX_R0
    NONMATCHING AVOID_UB _LANGUAGE_C
)
if(WIN32)
    # MinGW's ANSI-stdio layer defines static inline sprintf/printf wrappers
    # that collide with GE's own sprintf (src/sprintf.c, bespoke semantics).
    add_compile_definitions(__USE_MINGW_ANSI_STDIO=0)
endif()

# port/include: shim<->scheduler interface (port_libultra.h). src/libultra:
# lets vitbl.c resolve <io/viint.h>. Both appended LAST, so no include that
# resolved before can be shadowed.
include_directories(. include include/ultra64 include/PR src src/game src/inflate
                    port/include src/libultra)

# Game logic: everything in src/game.
file(GLOB GAME_SRC CONFIGURE_DEPENDS src/game/*.c)

# Engine layer: the src/*.c files the N64 build compiles, minus N64-only
# machinery the port deletes (boot chain, TLB pager, rmon, usb, crash handler).
file(GLOB ENGINE_SRC_ALL CONFIGURE_DEPENDS src/*.c)
set(ENGINE_EXCLUDE boot tlb_manage tlb_hardwire rmon usb debug crash motor)
# motor.c is GE's own osMotor* implementation over raw PIF-ram DMA - not
# backable by the shim; port/src/motor_stub.c provides the API.
set(ENGINE_SRC)
foreach(f ${ENGINE_SRC_ALL})
    get_filename_component(base ${f} NAME_WE)
    if(NOT base IN_LIST ENGINE_EXCLUDE)
        list(APPEND ENGINE_SRC ${f})
    endif()
endforeach()

# gu math: explicit list — only the files resolving actually-undefined gu/sins/
# coss symbols. Do NOT glob the dir: sqrtf.s/libm_vals.s are asm-backed, and
# sinf.c/cosf.c (fsin/fcos) are superseded by libm sinf/cosf (link -lm below).
set(GU_SRC
    src/libultra/gu/align.c        # guAlignF
    src/libultra/gu/coss.c         # coss (s16 sine-table cosine)
    src/libultra/gu/lookat.c       # guLookAt
    src/libultra/gu/lookatref.c    # guLookAtReflect
    src/libultra/gu/mtxutil.c      # guMtxF2L (+ guMtxIdentF used by ortho/perspective)
    src/libultra/gu/normalize.c    # guNormalize
    src/libultra/gu/ortho.c        # guOrtho
    src/libultra/gu/perspective.c  # guPerspective/guPerspectiveF
    src/libultra/gu/rotate.c       # guRotate/guRotateF
    src/libultra/gu/scale.c        # guScale/guScaleF
    src/libultra/gu/sins.c         # sins (s16 sine-table)
    src/libultra/gu/translate.c    # guTranslate
    # ---- AUDIO: the real AL synthesizer, which only builds Acmd lists that
    # port/src/audio_pc.c executes. bnkf.c is deliberately absent because
    # audio_stubs.c has the big-endian-aware alBnkfNew.
    src/libultra/audio/sl.c
    src/libultra/audio/synthesizer.c
    src/libultra/audio/event.c
    src/libultra/audio/heapinit.c
    src/libultra/audio/heapalloc.c
    src/libultra/audio/cents2ratio.c
    src/libultra/audio/copy.c
    src/libultra/audio/synaddplayer.c
    src/libultra/audio/synallocfx.c
    src/libultra/audio/synallocvoice.c
    src/libultra/audio/syndelete.c
    src/libultra/audio/synfreevoice.c
    src/libultra/audio/synsetfxmix.c
    src/libultra/audio/synsetpan.c
    src/libultra/audio/synsetpitch.c
    src/libultra/audio/synsetpriority.c
    src/libultra/audio/synsetvol.c
    src/libultra/audio/synstartvoice.c
    src/libultra/audio/synstartvoiceparam.c
    src/libultra/audio/synstopvoice.c
    src/libultra/audio/load.c
    src/libultra/audio/save.c
    src/libultra/audio/resample.c
    src/libultra/audio/filter.c
    src/libultra/audio/mainbus.c
    src/libultra/audio/auxbus.c
    src/libultrare/audio/drvrNew.c
    src/libultrare/audio/reverb.c
    src/libultrare/audio/env.c
    # MUSIC: the compressed-MIDI sequencer
    src/libultra/audio/cseq.c
    src/libultra/audio/csplayer.c
    src/libultra/audio/cspgetstate.c
    src/libultra/audio/cspplay.c
    src/libultra/audio/cspsetseq.c
    src/libultra/audio/cspsetvol.c
    src/libultra/audio/cspstop.c
    src/libultra/audio/seqpsetbank.c
    src/libultra/audio/seqplayer.c   # __lookupVoice/__vsVol/__initFromBank... shared voice machinery
    src/libultra/audio/seq.c
)

# ---------------------------------------------------------------------------
# Compiled-in assets.
#
# The N64 build compiles each asset .c into its own elf, so every Model.c reuses
# the same internal symbol names (proptextures, ModelNode_0x018, ...) and
# stan/setup/bg files reuse tile_0/padlist/header. Globbing them into one
# executable would cause thousands of duplicate definitions, so each asset TU is
# compiled separately and objcopy'd so only its file symbol (CarmourguardZ,
# Ump_setupameZ, ...) stays global:
#
#   DIRECT assets define their file symbol in the C; objcopy -G keeps just it.
#   SEG    assets (models, bg) don't define it anywhere (on N64 it's the
#          address of the linked blob). The TU is compiled with
#          -fno-toplevel-reorder -malign-data=abi -fno-common
#          -fno-zero-initialized-in-bss, which reproduces the N64 file layout
#          in .data byte-for-byte, and objcopy --add-symbol plants the file
#          symbol at .data offset 0. The layout must match because
#          load_object_fill_header finds Textures/RootNode by offset arithmetic.
#
# The per-file list is generated (port/generated/asset_manifest.cmake) by
# scripts/port/gen_asset_aliases.py. Rerun it if assets or the link surface
# change; it is not a configure-time glob.
#
# Known caveats: bg .c interior point tables, ANIM_DATA_* streams and
# oddtextures texel data are big-endian blobs.
set(ASSET_C_FLAGS
    -std=gnu11
    -m32 -malign-data=abi
    -fms-extensions -ffreestanding -fno-strict-aliasing -fwrapv -funsigned-char
    -fno-common -fno-zero-initialized-in-bss -fno-toplevel-reorder -fno-pic
    -Og -w -Wno-error=incompatible-pointer-types -Wno-error=int-conversion -Wno-error=implicit-function-declaration
    -DVERSION_US -DLANG_US -DREFRESH_NTSC
    -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0
    -DNONMATCHING -DAVOID_UB -D_LANGUAGE_C
    -I${CMAKE_SOURCE_DIR}
    -I${CMAKE_SOURCE_DIR}/include
    -I${CMAKE_SOURCE_DIR}/include/ultra64
    -I${CMAKE_SOURCE_DIR}/include/PR
    -I${CMAKE_SOURCE_DIR}/src
    -I${CMAKE_SOURCE_DIR}/src/game
    -I${CMAKE_SOURCE_DIR}/src/inflate
    -I${CMAKE_SOURCE_DIR}/port/include
    -I${CMAKE_SOURCE_DIR}/src/libultra)

if(NOT CMAKE_OBJCOPY)
    set(CMAKE_OBJCOPY objcopy)
endif()
set(ASSET_OBJ_DIR ${CMAKE_BINARY_DIR}/asset_obj)
file(MAKE_DIRECTORY ${ASSET_OBJ_DIR})

# i386 PE/COFF prefixes C symbols with `_` (ELF doesn't), so add it here to the
# manifest's C-level names before objcopy uses them (like
# port/include/asmsym.h).
if(WIN32)
    set(ASSET_SYM_PREFIX "_")
else()
    set(ASSET_SYM_PREFIX "")
endif()

# NOTE: setup ai-list bytes are built from aicommands2.h's macros, so it must
# stay in these DEPENDS; if an AI macro edit has no effect, check the asset
# object is stale.
# Asset TU whose C defines the file symbol itself (stan/setup/brief/text):
# localize everything else.
# Every asset comes from the user's ROM except three inline-texture menu models
# (PORT_ASSET_OBJS_KEEP); with GE_ROMDATA_FALLBACK=OFF the rest are dropped and
# their weak file symbols resolve to NULL (ob_end.seg always lives in ob_seg.s).
set(PORT_ASSET_KEEP_SYMS PlegalpageZ PnintendologoZ PgoldeneyelogoZ)
function(port_asset_record obj sym)
    if(${sym} IN_LIST PORT_ASSET_KEEP_SYMS)
        set_property(GLOBAL APPEND PROPERTY PORT_ASSET_OBJS_KEEP ${obj})
    else()
        set_property(GLOBAL APPEND PROPERTY PORT_ASSET_OBJS_SERVED ${obj})
    endif()
endfunction()

function(port_add_asset_direct src sym)
    set(obj ${ASSET_OBJ_DIR}/${sym}.o)
    add_custom_command(OUTPUT ${obj}
        COMMAND ${CMAKE_C_COMPILER} ${ASSET_C_FLAGS} -c ${CMAKE_SOURCE_DIR}/${src} -o ${obj}.raw
        COMMAND ${CMAKE_OBJCOPY} -G ${ASSET_SYM_PREFIX}${sym} ${obj}.raw ${obj}
        DEPENDS ${CMAKE_SOURCE_DIR}/${src}
                ${CMAKE_SOURCE_DIR}/src/bondtypes.h
                ${CMAKE_SOURCE_DIR}/src/bondconstants.h
                ${CMAKE_SOURCE_DIR}/src/bondaicommands.h
                ${CMAKE_SOURCE_DIR}/src/aicommands2.h
        COMMENT "asset ${sym}" VERBATIM)
    port_asset_record(${obj} ${sym})
endfunction()

# Asset TU with no file symbol of its own (Model.c, bg .c): localize all
# internals and plant the file symbol at .data offset 0 (the file start).
function(port_add_asset_seg src sym)
    set(obj ${ASSET_OBJ_DIR}/${sym}.o)
    add_custom_command(OUTPUT ${obj}
        COMMAND ${CMAKE_C_COMPILER} ${ASSET_C_FLAGS} -c ${CMAKE_SOURCE_DIR}/${src} -o ${obj}.raw
        COMMAND ${CMAKE_OBJCOPY} -G ${ASSET_SYM_PREFIX}${sym} --add-symbol ${ASSET_SYM_PREFIX}${sym}=.data:0,global,object ${obj}.raw ${obj}
        DEPENDS ${CMAKE_SOURCE_DIR}/${src}
                ${CMAKE_SOURCE_DIR}/src/bondtypes.h
                ${CMAKE_SOURCE_DIR}/src/bondconstants.h
                ${CMAKE_SOURCE_DIR}/src/bondaicommands.h
                ${CMAKE_SOURCE_DIR}/src/aicommands2.h
        COMMENT "asset ${sym}" VERBATIM)
    port_asset_record(${obj} ${sym})
endfunction()

include(${CMAKE_SOURCE_DIR}/port/generated/asset_manifest.cmake)
get_property(ASSET_OBJS_KEEP GLOBAL PROPERTY PORT_ASSET_OBJS_KEEP)
get_property(ASSET_OBJS_SERVED GLOBAL PROPERTY PORT_ASSET_OBJS_SERVED)
# GE_ROMDATA_FALLBACK OFF: drop the served asset objects (models/bg/setups/
# stans/text/briefs) - the exe then carries none of Rare's data and the ROM
# is mandatory. ON keeps them for the GE_ROMDATA=0 / missing-ROM fallback.
if(GE_ROMDATA_FALLBACK)
    set(ASSET_OBJS ${ASSET_OBJS_KEEP} ${ASSET_OBJS_SERVED})
else()
    set(ASSET_OBJS ${ASSET_OBJS_KEEP})
    message(STATUS "GE_ROMDATA_FALLBACK=OFF: dropping the served asset objects from the exe (ROM mandatory)")
endif()
set_source_files_properties(${ASSET_OBJS} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

# Loose single-TU asset data (unique symbol names; compiled like game code):
set(ASSET_LOOSE_SRC
    assets/oddtextures.c         # s_*image + globalDL_* (texel data is BE: renders wrong until swapped; resolves image_bank externs)
    assets/rarewarelogo.c        # logo data; only reachable once _rarewarelogoSegment* aliases land (romdata wave)
    assets/font_dl.c             # dlBasicGeometry / dlZBufferGeometry / dlFastPipelineSetup: front.c/lv.c/title.c
                                 # gSPDisplayList(&dl...) them BY SYMBOL, so they stay in every build (the fontdl
                                 # SEGMENT copy comes off the ROM); 184 bytes
)
# ROM loading (docs/port/romdata.md): animation + fonts come off the
# user's ROM; these compiled copies stay only for GE_ROMDATA_FALLBACK (below).
set(ASSET_LOOSE_FALLBACK_SRC
    assets/animationtable_data.c    # animation_data segment blob (see animdata.c)
    assets/animationtable_entries.c # animation frame streams (see animdata.c)
    assets/font/fontBankGothic.c # TEXT WAVE: kerning + chartable + glyph bytes (composed by portFontBuildSegments)
    assets/font/fontZurichBold.c # TEXT WAVE: chartable + glyph bytes (kerning not extracted; zeros)
)
# animdata.c rebuilds the N64 animation segment images from these blobs by
# offset arithmetic - they must tile contiguously in declaration order.
# Kept at -Og with the tree at -O2: data-only TUs, layout is the contract.
set_source_files_properties(assets/animationtable_data.c assets/animationtable_entries.c
    PROPERTIES COMPILE_OPTIONS "-fno-toplevel-reorder;-malign-data=abi;-Og")
# ---------------------------------------------------------------------------

# Port layer (grows as PD-derived pieces land; see docs/port/).
file(GLOB PORT_SRC CONFIGURE_DEPENDS port/src/*.c)

# GE_HEADLESS: no SDL at all (null renderer, silent audio), for the Linux -m32
# ASan build where no 32-bit SDL exists. GE_SANITIZE adds ASan+UBSan (Linux gcc
# only).
option(GE_HEADLESS "Build without SDL (null renderer, no audio)" OFF)
option(GE_SANITIZE "AddressSanitizer + UBSan build (implies headless)" OFF)
if(GE_SANITIZE)
    # Only default to headless when GE_VIDEO wasn't explicitly requested -
    # a GE_VIDEO=ON + GE_SANITIZE=ON build (real fast3d/SDL2 renderer,
    # e.g. via Docker's from-source 32-bit SDL2) must NOT also pull in
    # headless_stubs.c, or duplicate-definition link errors result
    # (ge_sky_push, gfx_texture_cache_* defined in both gfx_pc.cpp and
    # headless_stubs.c).
    if(NOT GE_VIDEO)
        set(GE_HEADLESS ON)
    endif()
    # -g3 gives file:line in reports and no-sanitize-recover=all makes every UBSan
    # finding fatal; if deliberate decomp UB floods it, exempt specific checks here.
    add_compile_options(-g3 -fsanitize=address -fsanitize=undefined
                        -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address -fsanitize=undefined)
    # ASan redzones put gaps between globals and break animdata's contiguous
    # tiling, so exempt the data-only TUs (manifest assets are already
    # uninstrumented).
    set_source_files_properties(assets/animationtable_data.c assets/animationtable_entries.c
        PROPERTIES COMPILE_OPTIONS "-fno-toplevel-reorder;-malign-data=abi;-Og;-fno-sanitize=all")
    set_source_files_properties(assets/oddtextures.c assets/rarewarelogo.c
        assets/font_dl.c assets/font/fontBankGothic.c assets/font/fontZurichBold.c
        PROPERTIES COMPILE_OPTIONS "-fno-sanitize=all")
endif()
if(GE_HEADLESS)
    list(REMOVE_ITEM PORT_SRC
        ${CMAKE_SOURCE_DIR}/port/src/audio_pc.c
        ${CMAKE_SOURCE_DIR}/port/src/video.c
        ${CMAKE_SOURCE_DIR}/port/src/input_pc.c
        ${CMAKE_SOURCE_DIR}/port/src/raphnet.c)
else()
    list(REMOVE_ITEM PORT_SRC ${CMAKE_SOURCE_DIR}/port/src/headless_stubs.c)
endif()
# segments.c .incbin's the raw image bank (texture wave); ramrom_data.c
# .incbin's the gunbarrel swirl RLE blob and the 14 attract-demo
# recordings. Give the assembler the include paths and re-assemble when
# the blobs change.
set_source_files_properties(port/src/segments.c PROPERTIES
    COMPILE_OPTIONS "-Wa,-I${CMAKE_SOURCE_DIR}/assets/images/combined;-Wa,-I${CMAKE_SOURCE_DIR}/assets/music"
    OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/images/combined/combined.bin;${CMAKE_SOURCE_DIR}/assets/music/sfx.ctl;${CMAKE_SOURCE_DIR}/assets/music/sfx.tbl;${CMAKE_SOURCE_DIR}/assets/music/instruments.ctl;${CMAKE_SOURCE_DIR}/assets/music/instruments.tbl;${CMAKE_SOURCE_DIR}/assets/music/music.sbk")
set(PORT_RAMROM_DEMO_BINS
    ramrom_Dam_1 ramrom_Dam_2 ramrom_Facility_1 ramrom_Facility_2
    ramrom_Facility_3 ramrom_Runway_1 ramrom_Runway_2 ramrom_BunkerI_1
    ramrom_BunkerI_2 ramrom_Silo_1 ramrom_Silo_2 ramrom_Frigate_1
    ramrom_Frigate_2 ramrom_Train)
list(TRANSFORM PORT_RAMROM_DEMO_BINS PREPEND ${CMAKE_SOURCE_DIR}/assets/ramrom/)
list(TRANSFORM PORT_RAMROM_DEMO_BINS APPEND .bin)
set_source_files_properties(port/src/ramrom_data.c PROPERTIES
    COMPILE_OPTIONS "-Wa,-I${CMAKE_SOURCE_DIR}/assets"
    OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/ge007.u.2A4D50.usedby7F008DE4.bin;${PORT_RAMROM_DEMO_BINS}")
# osViModeTable[42]: compile the repo's REAL table (fr.c/sched.c read
# comRegs.hStart/width/xScale + fldRegs[].vStart/yScale/origin from it)
# instead of transcribing data into the shim.
list(APPEND PORT_SRC src/libultrare/io/vitbl.c)

# ---------------------------------------------------------------------------
# Video: fast3d interpreter + SDL2/OpenGL. OFF by default until the
# GE microcode opcode work lands (docs/port/ge-microcode.md); the null
# renderer in pcsched.c stays the headless default.
option(GE_VIDEO "Build the fast3d renderer (SDL2 + OpenGL)" OFF)

# Testing convenience: every solo mission, bonus stage and difficulty
# (incl. 007 mode) selectable regardless of save state. Progression logic
# untouched otherwise - saves still record normally.
# v12: the GE_* test hooks (GE_MENU, GE_STAGE, GE_HUDTEST, GE_JOYPORT_AUTO,
# GE_NOINPUT, GE_FONT10_LOWHEAP, GE_MODELDEBUG, ...) and the seg_addr host-
# pointer assert. ON for the box test builds (the screenshot harness drives the
# game with them), OFF for the release exe so no debug switch is reachable.
option(MIDAS_DEV_HARNESS "Compile in the GE_* test hooks and the seg_addr host-pointer check" OFF)
if(MIDAS_DEV_HARNESS)
    add_compile_definitions(MIDAS_DEV_HARNESS=1)
endif()

option(GE_UNLOCK_ALL "Unlock all missions and difficulties (testing)" OFF)
if(GE_UNLOCK_ALL)
    add_compile_definitions(GE_UNLOCK_ALL=1)
endif()

# By default the exe carries none of Rare's data and exits without the user's ROM.
# -DGE_ROMDATA_FALLBACK=ON keeps compiled-in copies as a no-ROM fallback (see docs/port/romdata.md).
option(GE_ROMDATA_FALLBACK "Keep compiled-in copies of the ROM-served asset classes (GE_ROMDATA=0 / missing-ROM fallback)" OFF)
if(GE_ROMDATA_FALLBACK)
    set_source_files_properties(port/src/segments.c port/src/ramrom_data.c port/src/romdata.c port/src/animdata.c
        PROPERTIES COMPILE_DEFINITIONS GE_ROMDATA_FALLBACK=1)
    list(APPEND ASSET_LOOSE_SRC ${ASSET_LOOSE_FALLBACK_SRC})
endif()

if(GE_VIDEO)
    enable_language(CXX)
    set(CMAKE_CXX_STANDARD 20) # gfx_cc.h uses operator<=> (PD builds C++20)
    set(FAST3D_SRC
        port/fast3d/gfx_pc.cpp
        port/fast3d/gfx_cc.cpp
        port/fast3d/gfx_opengl.cpp
        port/fast3d/gfx_sdl2.cpp
        port/fast3d/glad/glad.c
    )
    add_compile_definitions(GE_VIDEO=1)
else()
    set(FAST3D_SRC)
    # video.c/input_pc.c/raphnet.c are GE_VIDEO-only; exclude them from the port glob.
    list(REMOVE_ITEM PORT_SRC
        ${CMAKE_SOURCE_DIR}/port/src/video.c
        ${CMAKE_SOURCE_DIR}/port/src/input_pc.c
        ${CMAKE_SOURCE_DIR}/port/src/raphnet.c)
endif()

add_executable(ge ${GAME_SRC} ${ENGINE_SRC} ${GU_SRC} ${PORT_SRC}
               ${ASSET_LOOSE_SRC} ${ASSET_OBJS} ${FAST3D_SRC})
# The executable is named ProjectMidas, but the CMake target stays `ge` so build
# scripts keep working, and ge_direct.log/Profiles keep their names.
set_target_properties(ge PROPERTIES OUTPUT_NAME ProjectMidas)
# The exe's own icon (Explorer, a pinned taskbar entry): port/win/ProjectMidas.ico,
# generated with the window icon by scripts/port/make_icon.py.
if(WIN32)
    enable_language(RC)
    target_sources(ge PRIVATE ${CMAKE_SOURCE_DIR}/port/win/ProjectMidas.rc)
    # No console window: the GUI subsystem, keeping main() as the entry (unlike
    # -mwindows, which wants WinMain). The log goes to ge_direct.log instead
    # (main.c portDirectLaunchLog); redirected runs keep their output.
    target_link_options(ge PRIVATE -Wl,--subsystem,windows)
endif()

# Project Midas build stamp: <git commit count>-<YYYYMMDD>, regenerated on
# every build (scripts/port/buildinfo.cmake has the why). sysstubs.c owns the
# string; the legal screen and the `ge: sys: build` log line both read it.
add_custom_target(ge_buildinfo
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}
            -DOUT=${CMAKE_BINARY_DIR}/generated/port_buildinfo.h
            -P ${CMAKE_SOURCE_DIR}/scripts/port/buildinfo.cmake
    BYPRODUCTS ${CMAKE_BINARY_DIR}/generated/port_buildinfo.h
    COMMENT "build stamp"
    VERBATIM)
add_dependencies(ge ge_buildinfo)
target_include_directories(ge PRIVATE ${CMAKE_BINARY_DIR}/generated)

# libm: sinf/cosf/sqrtf (math_sincos.s and gu asm on N64; libm on PC).
target_link_libraries(ge m)

if(GE_VIDEO)
    if(WIN32)
        # the SDL2 MinGW development package: third_party/ by default, or
        # SDL2_MINGW_ROOT (the Docker image unpacks it in the home folder)
        set(SDL2_MINGW_ROOT "" CACHE PATH "SDL2 MinGW package's i686-w64-mingw32 folder (default: third_party/SDL2-2.30.11/i686-w64-mingw32)")
        if(SDL2_MINGW_ROOT)
            set(SDL2_ROOT ${SDL2_MINGW_ROOT})
        else()
            set(SDL2_ROOT ${CMAKE_SOURCE_DIR}/third_party/SDL2-2.30.11/i686-w64-mingw32)
        endif()
        target_include_directories(ge PRIVATE ${SDL2_ROOT}/include ${SDL2_ROOT}/include/SDL2)
        target_link_libraries(ge ${SDL2_ROOT}/lib/libSDL2.dll.a opengl32 gdi32 imm32 winmm setupapi hid version ole32 oleaut32)
        # the game needs SDL2.dll beside the exe
        add_custom_command(TARGET ge POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SDL2_ROOT}/bin/SDL2.dll $<TARGET_FILE_DIR:ge>)
    else()
        # 32-bit SDL2: needs libsdl2-dev:i386 (+ libgl-dev:i386), or set
        # SDL2_LINUX_ROOT to a self-built prefix (e.g. CI's cached, user-writable
        # install, avoiding a system-wide /usr install).
        if(SDL2_LINUX_ROOT)
            target_include_directories(ge PRIVATE ${SDL2_LINUX_ROOT}/include/SDL2)
            target_link_libraries(ge ${SDL2_LINUX_ROOT}/lib/i386-linux-gnu/libSDL2.so GL dl pthread)
            set_target_properties(ge PROPERTIES BUILD_RPATH ${SDL2_LINUX_ROOT}/lib/i386-linux-gnu)
        else()
            target_include_directories(ge PRIVATE /usr/include/SDL2)
            target_link_libraries(ge SDL2 GL dl pthread)
        endif()
    endif()
    # the files a release ships beside the game, so a fresh build runs the
    # same: controller mappings and layouts (without them a new install has
    # no default binds), the ini help and the base shader list
    add_custom_command(TARGET ge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/tools/gamecontrollerdb.txt
            ${CMAKE_SOURCE_DIR}/tools/gamecontrollerdefault.txt
            ${CMAKE_SOURCE_DIR}/tools/midas_ini_help.txt
            $<TARGET_FILE_DIR:ge>
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ge>/Data
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/tools/shaders_base.txt $<TARGET_FILE_DIR:ge>/Data/shaders_base.txt)
endif()

# v12: headless screenshot image-diff tests (CTest, label "imagediff").
# Linux dev builds only: they drive the GE_* harness hooks under xvfb.
if(GE_VIDEO AND MIDAS_DEV_HARNESS AND NOT WIN32 AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_subdirectory(tests/imagediff)
endif()

# Warnings off for the decompiled game (it is not warning-clean). (Audit recipe:
# swap this -w for -Wreturn-type and rebuild, since falling off a non-void
# function is live UB at -O2. Keep the tree clean.)
target_compile_options(ge PRIVATE -w)
# v4l warning gate: the hand-written train/renderer port files are compiled
# once more with the warnings that would have caught the v4k bug (a
# self-initialised vertex position, ob0 = ob0) - as errors, so the build stops.
add_library(ge_warncheck OBJECT
    port/fast3d/gfx_pc.cpp port/src/port_trainpatch.c port/src/port_controlpatch.c port/src/port_control16.c port/src/port_caverns15.c port/src/port_gen19.c port/src/port_egg19.c port/src/port_flood20.c port/src/port_flood26.c port/src/port_bunker3_rules.c port/src/port_bunker3_game.c port/src/port_bunker3_npc.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_hooks_v8.c port/src/port_b3v28.c port/src/port_b3v28_game.c port/src/port_b3v28_hooks.c port/src/port_b3v28_v84.c port/src/port_b3menu.c port/src/port_b3check.c port/src/port_b3check_core.c port/src/port_s1b1.c port/src/port_s1b1check.c port/src/port_surbunk.c port/src/port_surbunk_setup.c port/src/port_ark.c port/src/port_ark_setup.c port/src/port_ark_rt.c port/src/port_ark_music.c port/src/port_ark_scene.c port/src/port_ark_alec.c port/src/port_ark_menu.c port/src/port_ark_facend.c port/src/port_ark_finale_sm.c port/src/port_ark_fin_floor.c port/src/port_ark_fin_p1.c port/src/port_ark_fin_p2.c port/src/port_ark_fin_p3.c port/src/port_ark_fin_gun.c port/src/port_ark_fin_decals.c port/src/port_ark_fin_hatch.c port/src/port_ark_fin_clip.c port/src/port_ark_fin_p4.c port/src/port_ark_fin_p4geo.c port/src/port_ark_fin_bomb.c port/src/port_ark_fin_esc.c port/src/port_ark_ai.c port/src/port_ark_ai_tac.c port/src/port_ark_ai_env.c port/src/port_ark_fin_squad.c port/src/port_arkcheck.c port/src/port_timedmine.c port/src/port_mineprops.c port/src/port_bomb6m.c port/src/port_ark_fin_dec.c port/src/audio_pc.c port/src/port_console.c)
target_include_directories(ge_warncheck PRIVATE $<TARGET_PROPERTY:ge,INCLUDE_DIRECTORIES>)
target_compile_definitions(ge PRIVATE WHQ_FACE_PATH="${CMAKE_SOURCE_DIR}/port/src/port_watch_hq_face.rgb")
# NPC v8: Main implements the guard hooks (port_b3v28_hooks.c); without it port_bunker3_hooks_v8.c builds logging stubs
target_compile_definitions(ge PRIVATE B3V8_MAIN_HOOKS)
# v28.4: Main's side of the NPC v8.4 seams (port_b3v28_v84.c: hit zone, near miss, shaft noise, head turn, cues, torch cone)
target_compile_definitions(ge PRIVATE B3V8_MAIN_HOOKS_V84)
# v28.3 (Main): the W1 locker door + niche are built (geom.py locker_bay, check_locker.py). v28.4: the Animation Bot's refit 222399c
# reaches the grip (check_locker.py HAND OK), but its root path runs into the blocked floor in front of the door (ROOT BLOCKED: the
# engine's stanTestVolume with the chr radius holds him back from f11 on). v28.5: Main's runtime exception (option a, chr.c
# sub_GAME_7F01F614 -> port_b3v28_game.c portB3vLockerMove, only the chr playing 61 / 62 in W1, only inside the corridor round his
# root track) -> check_locker.py HAND OK + ROOT OK (W1 locker exception), clipping unchanged. On:
target_compile_definitions(ge PRIVATE B3GD_LOCKER_DOOR=1)
# v28.5: NPC v8.5 SMOKE_LEAN: the Animation Bot delivered GUARD_SMOKE_LEAN 76 (b6d99c9: loop, 256 frames, in the loop table);
# S3_smoker leans on the af45042 crate, the thermos prop follows portAnimExtThermosAttach (port_b3v28_game.c thermosTick)
target_compile_definitions(ge PRIVATE B3GD_SMOKE_LEAN=1 B3GD_SMOKE_LEAN_FRAMES=256)
# v28.5 SURFACE PREVIEW build for Rudi: intro (camera, rope landing 56) + S3K Kessel surface playable, the way down shut -
# the 4 bolts of S3_grate_tower take no damage (portB3vObjDamageAllowed). Set 0 for the full level.
target_compile_definitions(ge PRIVATE B3GD_PREVIEW_SURFACE_ONLY=1)
# NPC v8.6 shift change (B3GD_SHIFT_CHANGE) stays OFF: anims 77 BUNK_LIE_DOWN / 78 GUARD_WAKE_SLEEPER not delivered yet
# (then: B3GD_SHIFT_CHANGE=1 B3GD_ANIM_LIE_DOWN_FRAMES=<77> B3GD_ANIM_WAKE_SLEEPER_FRAMES=<78>; one-shots, not in the loop table)
set_source_files_properties(port/src/port_watch_hq.c PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/port/src/port_watch_hq_face.rgb)
target_compile_definitions(ge_warncheck PRIVATE $<TARGET_PROPERTY:ge,COMPILE_DEFINITIONS>)
target_compile_options(ge_warncheck PRIVATE -Wuninitialized -Winit-self -Werror=uninitialized -Werror=init-self)
add_dependencies(ge_warncheck ge_buildinfo)
add_dependencies(ge ge_warncheck)

/*
 * shims_mw.c - host side of speed.exe (NFS Most Wanted, Oct 19 2005 build) for the symbols and imports that
 * the lifted code and the runtime need but that no other runtime file provides (Task 5).
 *
 * Two groups:
 *   1. Link-level hooks named by runtime/guest/guest_runtime.cpp and runtime/d3d9_gles (widescreen, effect
 *      capture, the NFSMW racing-resolution hook, override table). MW has no entries for them; each is an
 *      explicit no-op or a documented empty result, with a log line on first use.
 *   2. Win32/D3DX import shims, looked up by nfs_mw_shim_lookup() when resolveFunction() in guest_runtime.cpp
 *      has no implementation.
 *
 * Calling convention (as guest_runtime.cpp): the caller pushed a return slot; stdcall arguments are at
 * g_esp+4.., a shim writes its result to g_eax and pops what `ret N` would (g_esp += 4 + 4*N). cdecl
 * (wsprintfA) pops only the return slot. Unknown or unfinished behaviour never returns silently: every shim
 * that does not implement the Win32 behaviour logs one line on its first call (stderr, prefix [mw-shim]).
 */
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "arm64_guest.h"
#include "common/quick_play.h"
#include "common/world_map.h"
#include "common/movie_row.h"
#include "common/hot_math.h"
#include "common/guest_texts.h"
#include "mat4.h"

/* Provided by guest_runtime.cpp (C linkage): guest heap and runtime error state, and a stop that the
 * runtime reports like its other unsupported-service errors. */
extern uint32_t nfs_mw_alloc(uint32_t bytes);
extern void nfs_mw_free(uint32_t address);
extern void nfs_mw_stop(const char* what) __attribute__((noreturn));

/* ---------------------------------------------------------------------------------------------------------
 * Calling-convention helpers
 * ------------------------------------------------------------------------------------------------------- */
#define ARG(i)     MEM32(g_esp + 4u + 4u * (uint32_t)(i))
#define RETN(v, n) do { g_eax = (uint32_t)(v); g_esp += 4u + 4u * (uint32_t)(n); } while (0)
#define RETV(n)    do { g_esp += 4u + 4u * (uint32_t)(n); } while (0)
#define RETC(v)    do { g_eax = (uint32_t)(v); g_esp += 4u; } while (0)   /* cdecl */

#define ONCE(name, why) do { static int _seen; if (!_seen) { _seen = 1; \
    fprintf(stderr, "[mw-shim] %s: %s\n", (name), (why)); } } while (0)

static void* gp(uint32_t va) { return va ? (void*)ADDR(va) : NULL; }
static void wr32(uint32_t va, uint32_t v) { if (va) MEM32(va) = v; }
static void wr16(uint32_t va, uint16_t v) { if (va) memcpy(gp(va), &v, 2); }
static void wr64(uint32_t va, uint64_t v) { if (va) { uint32_t lo = (uint32_t)v, hi = (uint32_t)(v >> 32);
    MEM32(va) = lo; MEM32(va + 4u) = hi; } }

/* MMSYSERR_* and TAPI/Winsock codes used below (values from the SDK headers). */
#define MMSYSERR_NOERROR   0u
#define MMSYSERR_NODRIVER  6u
#define E_FAIL_HRESULT     0x80004005u
#define DSERR_NODRIVER     0x88780078u
#define LINEERR_NODRIVER   0x80000015u   /* tapi.h value not checked here: the game only tests for non-zero */
#define WSA_WAIT_TIMEOUT   0x102u
#define SOCKET_ERROR_VALUE 0xFFFFFFFFu
#define INFINITE_WAIT     0xFFFFFFFFu

/* ---------------------------------------------------------------------------------------------------------
 * 1. Link-level hooks
 * ------------------------------------------------------------------------------------------------------- */
/* overrides.c (hostrt) is NFSMW's table keyed by its own addresses. MW has none: config/overrides.txt is empty.
 *
 * The one MW entry: the tail of the CRT memmove's backward copy (sub_007C4840, used when dst overlaps src from
 * above). With fewer than 8 dwords left it runs `neg ecx; jmp [ecx*4 + 0x7C4AD8]` (0x7C4A04), a jump table read
 * with a negative index (entries at 0x7C4ABC..0x7C4AD8). The lifter missed that table, so its targets
 * 0x7C4ADC..0x7C4B0C (1 to 7 dwords) are not lifted entries: the jump fell to RECOMP_ITAIL and stopped the guest
 * with "ITAIL unresolved 0x007c4afc from 0x00000000" in a race (RG52 Mini, Task 7). RECOMP_ITAIL resolves its
 * target through recomp_lookup_manual -> here, so each target gets a handler that does exactly what the game's
 * bytes do from there (no other entry point, nothing in gen/ or the game changed):
 *   0x7C4ADC + 8*j: copy dword [esi+ecx*4+off] -> [edi+ecx*4+off] for off = 0x1C-4j down to 4 (ecx = -count),
 *   0x7C4B14: esi += ecx*4, edi += ecx*4,
 *   0x7C4B1F: jmp [edx*4 + 0x7C4B28] -> 0, 1, 2 or 3 trailing bytes at +3, +2, +1,
 *   then mov eax,[ebp+8]; pop esi; pop edi; leave; ret (as the lifted L_007C4B38 epilogue). */
static void mw_memmove_back_tail(uint32_t firstOffset) {
    const uint32_t ecx4 = g_ecx * 4u;
    for (uint32_t off = firstOffset; off >= 4u; off -= 4u) {
        g_eax = MEM32(g_esi + ecx4 + off);
        MEM32(g_edi + ecx4 + off) = g_eax;
    }
    g_eax = ecx4;
    g_esi += ecx4;
    g_edi += ecx4;
    if (g_edx > 3u) nfs_mw_stop("CRT memmove backward tail: trailing byte count above 3");
    for (uint32_t k = 0; k < g_edx; ++k) {  /* 0x7C4B40 / 0x7C4B50 / 0x7C4B64 */
        const uint8_t b = MEM8(g_esi + 3u - k);
        g_eax = (g_eax & 0xFFFFFF00u) | b;
        MEM8(g_edi + 3u - k) = b;
    }
    g_eax = MEM32(g_ebp + 8u);
    g_esi = MEM32(g_esp); g_esp += 4u;
    g_edi = MEM32(g_esp); g_esp += 4u;
    g_esp = g_ebp; g_ebp = MEM32(g_esp); g_esp += 4u;
    g_esp += 4u;  /* ret */
}
#define MW_MEMMOVE_TAIL(n) static void mw_memmove_back_tail_##n(void) { mw_memmove_back_tail(4u * (n)); }
MW_MEMMOVE_TAIL(7) MW_MEMMOVE_TAIL(6) MW_MEMMOVE_TAIL(5) MW_MEMMOVE_TAIL(4)
MW_MEMMOVE_TAIL(3) MW_MEMMOVE_TAIL(2) MW_MEMMOVE_TAIL(1)
#undef MW_MEMMOVE_TAIL

/* Quick play brief screen (reached only through its vtable): see common/quick_play.h. `this` in ecx, 4 arguments,
 * callee pops them. */
extern void sub_007B4580(void);
static uint32_t quick_play_rd(uint32_t va) { return MEM32(va); }
static void quick_play_wr(uint32_t va, uint32_t v) { MEM32(va) = v; }
static void mw_quick_play_message(void) {
    const uint32_t screen = g_ecx;
    if (quick_play_finish_draw(ARG(0), screen, quick_play_rd, quick_play_wr)) {
        const uint32_t ret = MEM32(g_esp);
        printf("[NFSMW] quick play accepted during the draw: draw finished first\n");
        for (int i = 0; i < 3; ++i) { g_esp -= 4u; MEM32(g_esp) = 0; }
        g_esp -= 4u; MEM32(g_esp) = QUICK_PLAY_STEP;
        g_esp -= 4u; MEM32(g_esp) = ret;
        sub_007B4580();
        g_ecx = screen;
    }
    sub_007B4580();
}

/* Messages of the world map screen (reached only through its vtable): see common/world_map.h. */
extern void sub_0055B0C0(void);
static void mw_world_map_message(void) {
    ARG(0) = world_map_message(ARG(0), (MEM32(g_ecx + 0x170u) & 0xFFu) != 0);
    sub_0055B0C0();
}

/* The resolution of menus and races (sub_006C27D0: width and height out, callee pops 2 arguments). The game picks
 * one of its six 4:3 sizes by g_RacingResolution; here it is always the size the host renders at (main.cpp), so
 * the back buffer, the viewport and the game's own render targets agree. Only speed.exe's list changes: its users
 * read the two values (sub_006E6BB5's window and device, sub_006DB0D0's device reset). */
unsigned nfs_mw_render_width = 640, nfs_mw_render_height = 480;
static void mw_race_resolution(void) {
    MEM32(ARG(0)) = nfs_mw_render_width;
    MEM32(ARG(1)) = nfs_mw_render_height;
    RETN(0, 2);
}

/* sub_0057E960(chunk), cdecl: the game's texts, once per language file. Records of a hash and an offset, sorted by hash;
 * the game turns the offsets into addresses. Here one record is then pointed at a text of ours: the title screen's
 * prompt, which names the button to press (main.cpp nfs_title_prompt) instead of asking for a mouse click. */
extern void nfs_title_prompt(const char* original, char* out, size_t size);
static uint32_t title_prompt_text;            /* guest address of our text */
static char title_prompt_original[64];
enum { TITLE_PROMPT_SIZE = 128 };             /* the prompt and the line under it */
void nfs_title_prompt_refresh(void) {         /* the button icons setting changed */
    if (title_prompt_text) nfs_title_prompt(title_prompt_original, (char*)gp(title_prompt_text), TITLE_PROMPT_SIZE);
}
/* NFSMW_TEXTS: Portuguese unless it says "en". */
static int texts_in_portuguese(void) {
    static int on = -1;
    if (on < 0) {
        const char* texts = getenv("NFSMW_TEXTS");
        on = !(texts && !strcmp(texts, "en"));
    }
    return on;
}
/* Guest address of a Portuguese text, 0 without one. All of them are copied to the game's memory on first use. */
static uint32_t portuguese_text(uint32_t hash) {
    static uint32_t address[kPtBrTextCount];
    static int failed;
    const int index = texts_in_portuguese() && !failed ? guest_text_find(kPtBrTexts, kPtBrTextCount, hash) : -1;
    if (index < 0) return 0;
    if (!address[0]) {
        uint32_t at = nfs_mw_alloc(guest_texts_size(kPtBrTexts, kPtBrTextCount));
        if (!at) { failed = 1; return 0; }
        for (int i = 0; i < kPtBrTextCount; ++i) {
            const size_t size = strlen(kPtBrTexts[i].text) + 1u;
            memcpy(gp(at), kPtBrTexts[i].text, size);
            address[i] = at;
            at += (uint32_t)size;
        }
    }
    return address[index];
}
static MovieSubtitles movie_subtitles;
/* sub_00517B30(name), thiscall on the subtitle player: +0x1C says whether the movie is a tutorial. */
static void mw_movie_subtitles(void) {
    MEM8(g_ecx + 0x1Cu) = (uint8_t)movie_is_tutorial((const char*)gp(ARG(0)));
    movie_subtitles_movie(&movie_subtitles, texts_in_portuguese());
    RETN(g_eax, 1);
}
/* sub_0056B7E0(language), cdecl: the language's name as its files have it. sub_00518260 asks for it to finish the path of
 * the save and load messages, which is right above the argument. */
int nfs_memcard_portuguese;       /* main.cpp: this copy of the game has the file */
static void mw_language_name(void) {
    static uint32_t portuguese;
    if (memcard_texts_asked((const char*)gp(g_esp + 8u), nfs_memcard_portuguese && texts_in_portuguese())) {
        if (!portuguese && (portuguese = nfs_mw_alloc(sizeof MEMCARD_PORTUGUESE)))
            strcpy((char*)gp(portuguese), MEMCARD_PORTUGUESE);
        if (portuguese) { printf("[NFSMW] Save messages: %s\n", MEMCARD_PORTUGUESE); RETC(portuguese); return; }
    }
    g_edx = ARG(0);
    for (g_ecx = 0; g_ecx < 10u; ++g_ecx)          /* number, name and three more words each */
        if (MEM32(0x8F40F8u + 20u * g_ecx) == g_edx) { RETC(MEM32(0x8F40FCu + 20u * g_ecx)); return; }
    RETC(0x8A06D4u);
}
/* sub_0056BB20(): the game's language, 0 = English. */
static void mw_language_number(void) { RETC(movie_subtitles_language(&movie_subtitles, MEM32(0x8F41C0u))); }

static void mw_language_loaded(void) {
    const uint32_t chunk = ARG(0), title = 0x9B580B7Eu;   /* LS_TITLE_SCREEN_START_PROMPT_PC */
    if (MEM32(chunk) != 0x39000u) { RETC(0); return; }
    const uint32_t head = chunk + 8u, count = MEM32(head + 4u), table = MEM32(head + 8u) + head, texts = MEM32(head + 12u) + head;
    MEM32(0x91CF78u) = count; MEM32(0x91CF84u) = MEM32(head) + head; MEM32(0x91CF80u) = table; MEM32(0x91CF7Cu) = texts;
    uint32_t replaced = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t record = table + 8u * i, translated = portuguese_text(MEM32(record));
        const uint32_t text = translated ? translated : MEM32(record + 4u) + texts;
        MEM32(record + 4u) = text;
        replaced += translated != 0;
        if (MEM32(record) != title || strlen((const char*)gp(text)) >= sizeof title_prompt_original) continue;
        strcpy(title_prompt_original, (const char*)gp(text));
        if (!title_prompt_text) title_prompt_text = nfs_mw_alloc(TITLE_PROMPT_SIZE);
        if (!title_prompt_text) continue;
        nfs_title_prompt_refresh();
        MEM32(record + 4u) = title_prompt_text;
    }
    printf("[NFSMW] Texts: %u of %u in Portuguese\n", replaced, count);
    g_ecx = count; g_edx = texts;
    RETC(1);
}

/* sub_007F91BD(y, u, v, dst, dst_end), cdecl: one row of a story movie. The tables are filled by the game. */
static void mw_movie_row(void) {
    const MovieRow row = {gp(ARG(0)), gp(ARG(1)), gp(ARG(2)), gp(0x908648u), gp(0x908E48u), gp(0x909648u)};
    const uint32_t dst = ARG(3), pairs = (ARG(4) - dst) / 8u;
    movie_row(gp(dst), &row, pairs);
    g_ecx = ARG(0) + 2u * pairs; g_edx = ARG(1) + pairs;   /* as the original leaves them */
    RETC(0);
}

/* NFS_LW_CHECK builds: a call left the x87 stack at another depth than the lifted caller assumes. */
void nfs_lw_mismatch(int line, int expected, int actual) {
    static int reported;
    if (__atomic_fetch_add(&reported, 1, __ATOMIC_RELAXED) < 200)
        printf("[X87] caller at host %p, line %d: depth change %d, expected %d\n", __builtin_return_address(0), line, actual, expected);
}

/* NFS_LW_CHECK builds: a register left out of a write-back was not in g_cpu. */
void nfs_out_mismatch(int line, int reg) {
    static int reported;
    if (__atomic_fetch_add(&reported, 1, __ATOMIC_RELAXED) < 200)
        printf("[REGS] caller at host %p, line %d: register %d is not in g_cpu\n", __builtin_return_address(0), line, reg);
}

/* Minimum size on screen of a scenery object, in sixteenths of the game's own (config/scaled.txt; main.cpp sets it). */
uint32_t nfs_scenery_scale = 16;

/* Bodies that run_lift.py calls straight from the lifted code (config/overrides.txt, "native:"): no lookup.
 * sub_006BE800(matrix, min, max), cdecl; ecx and edx as the original leaves them. */
void mw_box_transform(void) {
    const uint32_t m = ARG(0), mn = ARG(1), mx = ARG(2);
    hot_box_transform((const float*)ADDR(m), (float*)ADDR(mn), (float*)ADDR(mx));
    g_ecx = mn + 12u; g_edx = m + 0x38u;
    g_esp += 4u;
}
/* sub_006CF2B0(min, max, matrix or 0), thiscall on the camera (its planes at +0x140); callee pops the 3 arguments. */
void mw_box_in_frustum(void) {
    const float* planes = (const float*)ADDR(MEM32(g_ecx) + 0x140u);
    RETN(hot_box_in_frustum(planes, (const float*)ADDR(ARG(0)), (const float*)ADDR(ARG(1)), gp(ARG(2))), 3);
}
#include "common/audio_natives.inc"

void (*nfs_override_lookup(uint32_t va))(void) {
    switch (va) {
    case 0x006C27D0u: return mw_race_resolution;
    case 0x007F91BDu: return mw_movie_row;
    case 0x0057E960u: return mw_language_loaded;
    case 0x00517B30u: return mw_movie_subtitles;
    case 0x0056BB20u: return mw_language_number;
    case 0x0056B7E0u: return mw_language_name;
    case 0x007B4580u: return mw_quick_play_message;
    case 0x0055B0C0u: return mw_world_map_message;
    case 0x007C4ADCu: return mw_memmove_back_tail_7;
    case 0x007C4AE4u: return mw_memmove_back_tail_6;
    case 0x007C4AECu: return mw_memmove_back_tail_5;
    case 0x007C4AF4u: return mw_memmove_back_tail_4;
    case 0x007C4AFCu: return mw_memmove_back_tail_3;
    case 0x007C4B04u: return mw_memmove_back_tail_2;
    case 0x007C4B0Cu: return mw_memmove_back_tail_1;
    default: return NULL;
    }
}

/* NFSMW widescreen fix: MW's widescreen mod is an ASI plugin, excluded by the plan. Disabled, logged once. */
void nfs_widescreen_init(const char* game_root) {
    (void)game_root;
    ONCE("nfs_widescreen_init", "widescreen fix not implemented for MW (ASI plugins excluded): 4:3 geometry");
}
void nfs_widescreen_set_resolution(unsigned width, unsigned height) { (void)width; (void)height; }
int nfs_widescreen_hud_entries(void) { return 0; }
void nfs_widescreen_set_minimap_offset(float dy) { (void)dy; }
void nfs_widescreen_set_frame_rate(unsigned fps) { (void)fps; }
void nfs_widescreen_apply_frame_rate(void) { }


/* ---------------------------------------------------------------------------------------------------------
 * printf-style formatting for wsprintfA (cdecl; varargs read from the guest stack)
 * ------------------------------------------------------------------------------------------------------- */
static uint32_t format_arg_next(uint32_t* cursor) {
    uint32_t v = MEM32(*cursor);
    *cursor += 4u;
    return v;
}

static int mw_format(char* out, size_t cap, const char* fmt, uint32_t cursor) {
    size_t n = 0;
    for (const char* p = fmt; *p; ++p) {
        if (*p != '%') { if (n + 1 < cap) out[n] = *p; n++; continue; }
        ++p;
        int left = 0, zero = 0, width = 0, longm = 0;
        for (;; ++p) {
            if (*p == '-') left = 1; else if (*p == '0') zero = 1; else break;
        }
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); ++p; }
        if (*p == 'l' || *p == 'h') { longm = (*p == 'l'); ++p; }
        char piece[64];
        int len = 0;
        switch (*p) {
            case 'd': case 'i': { int32_t v = (int32_t)format_arg_next(&cursor);
                len = snprintf(piece, sizeof piece, "%d", v); break; }
            case 'u': { uint32_t v = format_arg_next(&cursor); len = snprintf(piece, sizeof piece, "%u", v); break; }
            case 'x': { uint32_t v = format_arg_next(&cursor); len = snprintf(piece, sizeof piece, "%x", v); break; }
            case 'X': { uint32_t v = format_arg_next(&cursor); len = snprintf(piece, sizeof piece, "%X", v); break; }
            case 'c': { uint32_t v = format_arg_next(&cursor); piece[0] = (char)v; len = 1; break; }
            case 's': {
                uint32_t sva = format_arg_next(&cursor);
                const char* s = sva ? (const char*)gp(sva) : "(null)";
                len = (int)strlen(s);
                if (len > (int)sizeof piece - 1) len = (int)sizeof piece - 1;
                memcpy(piece, s, (size_t)len);
                break; }
            case '%': piece[0] = '%'; len = 1; break;
            case '\0': return (int)n;
            default: piece[0] = '%'; piece[1] = *p; len = 2; break;
        }
        (void)longm;
        int pad = width > len ? width - len : 0;
        if (!left) for (int i = 0; i < pad; ++i) { if (n + 1 < cap) out[n] = zero ? '0' : ' '; n++; }
        for (int i = 0; i < len; ++i) { if (n + 1 < cap) out[n] = piece[i]; n++; }
        if (left) for (int i = 0; i < pad; ++i) { if (n + 1 < cap) out[n] = ' '; n++; }
    }
    if (cap) out[n < cap ? n : cap - 1] = '\0';
    return (int)n;
}

/* ---------------------------------------------------------------------------------------------------------
 * D3DX math (row-major matrices, row-vector convention, as the D3DX headers define them)
 * ------------------------------------------------------------------------------------------------------- */
static void load_f(float* dst, uint32_t va, unsigned count) { memcpy(dst, gp(va), count * 4u); }
static void store_f(uint32_t va, const float* src, unsigned count) { memcpy(gp(va), src, count * 4u); }

static void mat_mul(float out[16], const float a[16], const float b[16]) {
    mat4_mul(out, a, b);
}

static void vec_mat(float out[4], const float v[4], const float m[16]) {
    mat4_vec(out, v, m);
}

/* Cofactor inverse (the same expansion as GLU's gluInvertMatrix). Applied to the row-major array this returns
 * the row-major inverse, because inverse and transpose commute. Returns 0 when the matrix is singular. */
static int mat_inverse(float out[16], const float m[16], float* det_out) {
    float inv[16], det;
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det_out) *det_out = det;
    if (det == 0.0f) return 0;
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) out[i] = inv[i] * det;
    return 1;
}

static void mat_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

/* ---------------------------------------------------------------------------------------------------------
 * KERNEL32
 * ------------------------------------------------------------------------------------------------------- */
static int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static void sh_SetCurrentDirectoryA(void) {
    ONCE("SetCurrentDirectoryA", "accepted without effect: paths resolve against the game root");
    RETN(1, 1);
}

static void sh_GetDiskFreeSpaceA(void) {
    struct statvfs sv;
    if (statvfs(".", &sv) != 0) { RETN(0, 5); return; }
    uint32_t bps = 512, spc = 1;
    uint64_t free_clusters = (uint64_t)sv.f_bavail * sv.f_frsize / bps;
    uint64_t total_clusters = (uint64_t)sv.f_blocks * sv.f_frsize / bps;
    wr32(ARG(1), spc);
    wr32(ARG(2), bps);
    wr32(ARG(3), (uint32_t)(free_clusters > 0xFFFFFFFFu ? 0xFFFFFFFFu : free_clusters));
    wr32(ARG(4), (uint32_t)(total_clusters > 0xFFFFFFFFu ? 0xFFFFFFFFu : total_clusters));
    RETN(1, 5);
}

static void sh_GlobalMemoryStatusEx(void) {
    uint32_t buf = ARG(0);
    if (!buf || MEM32(buf) != 64u) { RETN(0, 1); return; }
    wr32(buf + 4, 50);                       /* dwMemoryLoad (%) */
    wr64(buf + 8, 2ull << 30);               /* ullTotalPhys: the RG52 Mini has 2 GB */
    wr64(buf + 16, 1ull << 30);              /* ullAvailPhys (estimate) */
    wr64(buf + 24, 2ull << 30);              /* ullTotalPageFile */
    wr64(buf + 32, 1ull << 30);              /* ullAvailPageFile */
    wr64(buf + 40, 2ull << 30);              /* ullTotalVirtual */
    wr64(buf + 48, 1ull << 30);              /* ullAvailVirtual */
    wr64(buf + 56, 0);                       /* ullAvailExtendedVirtual */
    RETN(1, 1);
}

static void sh_SuspendThread(void) {
    ONCE("SuspendThread", "not implemented: returns (DWORD)-1 (thread not suspended)");
    RETN(SOCKET_ERROR_VALUE, 1);
}

static void sh_FatalAppExitA(void) {
    uint32_t msg = ARG(1);
    fprintf(stderr, "[mw-shim] FatalAppExitA(%u): %s\n", ARG(0), msg ? (const char*)gp(msg) : "");
    fflush(stderr);
    exit(3);
}

static void sh_DebugBreak(void) {
    ONCE("DebugBreak", "no-op (no trap)");
    RETV(0);
}

static void sh_comm_false(const char* name, uint32_t argc) {
    (void)name;
    RETN(0, argc);
}
static void sh_SetupComm(void)           { ONCE("SetupComm", "stub: no serial ports (FALSE)"); sh_comm_false("", 3); }
static void sh_SetCommTimeouts(void)     { ONCE("SetCommTimeouts", "stub: no serial ports (FALSE)"); sh_comm_false("", 2); }
static void sh_GetCommConfig(void)       { ONCE("GetCommConfig", "stub: no serial ports (FALSE)"); sh_comm_false("", 3); }
static void sh_SetCommConfig(void)       { ONCE("SetCommConfig", "stub: no serial ports (FALSE)"); sh_comm_false("", 3); }
static void sh_GetCommState(void)        { ONCE("GetCommState", "stub: no serial ports (FALSE)"); sh_comm_false("", 2); }
static void sh_SetCommState(void)        { ONCE("SetCommState", "stub: no serial ports (FALSE)"); sh_comm_false("", 2); }
static void sh_PurgeComm(void)           { ONCE("PurgeComm", "stub: no serial ports (FALSE)"); sh_comm_false("", 2); }
static void sh_SetCommMask(void)         { ONCE("SetCommMask", "stub: no serial ports (FALSE)"); sh_comm_false("", 2); }
static void sh_WaitCommEvent(void)      { ONCE("WaitCommEvent", "stub: no serial ports (FALSE)"); sh_comm_false("", 3); }

static void sh_GetOverlappedResult(void) {
    ONCE("GetOverlappedResult", "stub: no asynchronous file operations (FALSE)");
    RETN(0, 4);
}

static void sh_QueueUserAPC(void) {
    ONCE("QueueUserAPC", "not implemented: APC not queued (FALSE)");
    RETN(0, 3);
}

static void sh_SetThreadAffinityMask(void) {
    ONCE("SetThreadAffinityMask", "accepted and ignored (returns 1)");
    RETN(1, 2);
}

static void sh_ReleaseSemaphore(void) {
    ONCE("ReleaseSemaphore", "not implemented: no semaphores (FALSE)");
    RETN(0, 3);
}

static void sh_CreateSemaphoreA(void) {
    ONCE("CreateSemaphoreA", "not implemented: returns NULL");
    RETN(0, 4);
}

static void sh_GlobalAlloc(void) {
    uint32_t flags = ARG(0), bytes = ARG(1);
    uint32_t va = nfs_mw_alloc(bytes ? bytes : 1u);
    if (flags & 0x40u) memset(gp(va), 0, bytes);     /* GMEM_ZEROINIT */
    RETN(va, 2);
}

static void sh_GlobalFree(void) {
    nfs_mw_free(ARG(0));
    RETN(0, 1);
}

static void sh_GetDiskFreeSpaceExA(void) {
    struct statvfs sv;
    if (statvfs(".", &sv) != 0) { RETN(0, 4); return; }
    wr64(ARG(1), (uint64_t)sv.f_bavail * sv.f_frsize);
    wr64(ARG(2), (uint64_t)sv.f_blocks * sv.f_frsize);
    wr64(ARG(3), (uint64_t)sv.f_bfree * sv.f_frsize);
    RETN(1, 4);
}

static void sh_CreateProcessA(void) {
    ONCE("CreateProcessA", "stub: no child processes on the device (FALSE)");
    RETN(0, 10);
}

static void sh_GetSystemTime(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm utc;
    gmtime_r(&ts.tv_sec, &utc);
    uint16_t st[8] = { (uint16_t)(utc.tm_year + 1900), (uint16_t)(utc.tm_mon + 1), (uint16_t)utc.tm_wday,
                       (uint16_t)utc.tm_mday, (uint16_t)utc.tm_hour, (uint16_t)utc.tm_min, (uint16_t)utc.tm_sec,
                       (uint16_t)(ts.tv_nsec / 1000000) };
    if (ARG(0)) memcpy(gp(ARG(0)), st, sizeof st);
    RETV(1);
}

static void sh_RtlUnwind(void) {
    nfs_mw_stop("RtlUnwind: SEH unwinding is not implemented (guest stopped)");
}

static void sh_RaiseException(void) {
    nfs_mw_stop("RaiseException: SEH/C++ exception dispatch is not implemented (guest stopped)");
}

static void sh_HeapValidate(void) {
    ONCE("HeapValidate", "no-op (returns TRUE)");
    RETN(1, 3);
}

static void sh_TerminateProcess(void) {
    fprintf(stderr, "[mw-shim] TerminateProcess(%u)\n", ARG(1));
    fflush(stderr);
    exit((int)ARG(1));
}

static void sh_UnhandledExceptionFilter(void) {
    nfs_mw_stop("UnhandledExceptionFilter: guest exception (guest stopped)");
}

static void sh_VirtualFree(void) {
    ONCE("VirtualFree", "no-op: VirtualAlloc memory is not returned to the guest heap (returns TRUE)");
    RETN(1, 3);
}

static void sh_VirtualAlloc(void) {
    if (ARG(0)) {
        ONCE("VirtualAlloc", "non-null lpAddress not supported (returns NULL)");
        RETN(0, 4);
        return;
    }
    uint32_t size = ARG(1);
    uint32_t raw = nfs_mw_alloc(size + 0x1000u);
    uint32_t aligned = (raw + 0xFFFu) & ~0xFFFu;
    RETN(aligned, 4);
}

static void sh_LCMapStringA(void) {
    uint32_t flags = ARG(1), src = ARG(2);
    int32_t cch = (int32_t)ARG(3);
    uint32_t dst = ARG(4), dcch = ARG(5);
    const unsigned char* s = (const unsigned char*)gp(src);
    uint32_t n = (cch == -1) ? (uint32_t)strlen((const char*)s) + 1u : (uint32_t)cch;
    if (dcch == 0) { RETN(n, 6); return; }
    if (n > dcch) { RETN(0, 6); return; }
    unsigned char* d = (unsigned char*)gp(dst);
    for (uint32_t i = 0; i < n; ++i) {
        unsigned char c = s[i];
        if (flags & 0x200u) c = (unsigned char)toupper(c);      /* LCMAP_UPPERCASE */
        else if (flags & 0x100u) c = (unsigned char)tolower(c); /* LCMAP_LOWERCASE */
        d[i] = c;
    }
    RETN(n, 6);
}

static int mw_compare(int wide, uint32_t flags, uint32_t a, int32_t na, uint32_t b, int32_t nb) {
    uint32_t la = na == -1 ? 0u : (uint32_t)na, lb = nb == -1 ? 0u : (uint32_t)nb;
    if (na == -1) { while (wide ? ((const uint16_t*)gp(a))[la] : ((const unsigned char*)gp(a))[la]) la++; }
    if (nb == -1) { while (wide ? ((const uint16_t*)gp(b))[lb] : ((const unsigned char*)gp(b))[lb]) lb++; }
    uint32_t n = la < lb ? la : lb;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t ca = wide ? ((const uint16_t*)gp(a))[i] : ((const unsigned char*)gp(a))[i];
        uint32_t cb = wide ? ((const uint16_t*)gp(b))[i] : ((const unsigned char*)gp(b))[i];
        if (flags & 0x1u) { if (ca < 128) ca = (uint32_t)tolower((int)ca); if (cb < 128) cb = (uint32_t)tolower((int)cb); }
        if (ca != cb) return ca < cb ? 1 : 3;     /* CSTR_LESS_THAN / CSTR_GREATER_THAN */
    }
    if (la == lb) return 2;                        /* CSTR_EQUAL */
    return la < lb ? 1 : 3;
}

static void sh_CompareStringA(void) {
    RETN(mw_compare(0, ARG(1), ARG(2), (int32_t)ARG(3), ARG(4), (int32_t)ARG(5)), 6);
}

static void sh_CompareStringW(void) {
    RETN(mw_compare(1, ARG(1), ARG(2), (int32_t)ARG(3), ARG(4), (int32_t)ARG(5)), 6);
}

static void sh_SetConsoleCtrlHandler(void) {
    ONCE("SetConsoleCtrlHandler", "accepted, handler never called (returns TRUE)");
    RETN(1, 2);
}

static void sh_VirtualQuery(void) {
    uint32_t addr = ARG(0), buf = ARG(1), len = ARG(2);
    if (!buf || len < 28u) { RETN(0, 3); return; }
    uint32_t base = addr & ~0xFFFu;
    wr32(buf + 0, base);              /* BaseAddress */
    wr32(buf + 4, base);              /* AllocationBase */
    wr32(buf + 8, 4u);                /* AllocationProtect: PAGE_READWRITE */
    wr32(buf + 12, 0x1000u);          /* RegionSize: one page (region size not tracked) */
    wr32(buf + 16, 0x1000u);          /* State: MEM_COMMIT */
    wr32(buf + 20, 4u);               /* Protect */
    wr32(buf + 24, 0x20000u);         /* Type: MEM_PRIVATE */
    RETN(28, 3);
}

static void sh_IsBadCodePtr(void) {
    ONCE("IsBadCodePtr", "pointer not range-checked: reports readable (FALSE)");
    RETN(0, 1);
}

static void sh_GetTimeFormatA(void) {
    ONCE("GetTimeFormatA", "not implemented: returns 0 (no formatted time)");
    RETN(0, 6);
}

static void sh_GetDateFormatA(void) {
    ONCE("GetDateFormatA", "not implemented: returns 0 (no formatted date)");
    RETN(0, 6);
}

static void sh_GetStringTypeA(void) {
    uint32_t info = ARG(1), src = ARG(2);
    int32_t cch = (int32_t)ARG(3);
    uint32_t out = ARG(4);
    if (info != 1u) { ONCE("GetStringTypeA", "only CT_CTYPE1 is implemented (returns FALSE)"); RETN(0, 5); return; }
    const unsigned char* s = (const unsigned char*)gp(src);
    uint32_t n = (cch == -1) ? (uint32_t)strlen((const char*)s) + 1u : (uint32_t)cch;
    for (uint32_t i = 0; i < n; ++i) {
        unsigned char c = s[i];
        uint16_t f = 0;
        if (isupper(c)) f |= 0x001;
        if (islower(c)) f |= 0x002;
        if (isdigit(c)) f |= 0x004;
        if (isspace(c)) f |= 0x008;
        if (ispunct(c)) f |= 0x010;
        if (iscntrl(c)) f |= 0x020;
        if (c == ' ' || c == '\t') f |= 0x040;
        if (isxdigit(c)) f |= 0x080;
        if (isalpha(c)) f |= 0x100;
        wr16(out + 2u * i, f);
    }
    RETN(1, 5);
}

static void sh_IsValidLocale(void) {
    RETN(ARG(0) == 0x0409u ? 1u : 0u, 2);   /* only the default en-US locale */
}

static void sh_IsValidCodePage(void) {
    uint32_t cp = ARG(0);
    RETN((cp == 437u || cp == 850u || cp == 1252u || cp == 65001u) ? 1u : 0u, 1);
}

/* GetLocaleInfo for the en-US locale only; other LCTYPE values report 0 (failure) once logged. */
static const char* locale_info_value(uint32_t lctype) {
    switch (lctype & 0xFFFFu) {
        case 0x0001u: return "0409";        /* LOCALE_ILANGUAGE */
        case 0x1001u: return "English";     /* LOCALE_SENGLANGUAGE */
        case 0x0059u: return "en";          /* LOCALE_SISO639LANGNAME */
        case 0x005Au: return "US";          /* LOCALE_SISO3166CTRYNAME */
        default: return NULL;
    }
}

static void sh_GetLocaleInfoA(void) {
    const char* v = locale_info_value(ARG(1));
    uint32_t out = ARG(2), cch = ARG(3);
    if (!v) { ONCE("GetLocaleInfoA", "LCTYPE not in the en-US table (returns 0)"); RETN(0, 4); return; }
    uint32_t n = (uint32_t)strlen(v) + 1u;
    if (cch == 0) { RETN(n, 4); return; }
    if (cch < n) { RETN(0, 4); return; }
    memcpy(gp(out), v, n);
    RETN(n, 4);
}

static void sh_GetLocaleInfoW(void) {
    const char* v = locale_info_value(ARG(1));
    uint32_t out = ARG(2), cch = ARG(3);
    if (!v) { ONCE("GetLocaleInfoW", "LCTYPE not in the en-US table (returns 0)"); RETN(0, 4); return; }
    uint32_t n = (uint32_t)strlen(v) + 1u;
    if (cch == 0) { RETN(n, 4); return; }
    if (cch < n) { RETN(0, 4); return; }
    for (uint32_t i = 0; i < n; ++i) wr16(out + 2u * i, (uint16_t)(unsigned char)v[i]);
    RETN(n, 4);
}

static void sh_EnumSystemLocalesA(void) {
    ONCE("EnumSystemLocalesA", "not implemented: callback never called (FALSE)");
    RETN(0, 2);
}

static void sh_GetUserDefaultLCID(void) {
    RETN(0x0409u, 0);
}

static void sh_SetStdHandle(void) {
    ONCE("SetStdHandle", "accepted and ignored (returns TRUE)");
    RETN(1, 2);
}

static void sh_SetEnvironmentVariableA(void) {
    ONCE("SetEnvironmentVariableA", "accepted, value not stored (returns TRUE)");
    RETN(1, 2);
}

static void sh_TerminateThread(void) {
    ONCE("TerminateThread", "not implemented: thread not terminated (FALSE)");
    RETN(0, 2);
}

static void sh_SystemTimeToFileTime(void) {
    uint32_t in = ARG(0), out = ARG(1);
    if (!in || !out) { RETN(0, 2); return; }
    const uint16_t* st = (const uint16_t*)gp(in);
    int64_t days = days_from_civil(st[0], st[1], st[3]) - days_from_civil(1601, 1, 1);
    uint64_t secs = (uint64_t)days * 86400u + (uint64_t)st[4] * 3600u + (uint64_t)st[5] * 60u + st[6];
    wr64(out, secs * 10000000u + (uint64_t)st[7] * 10000u);
    RETN(1, 2);
}

/* ---------------------------------------------------------------------------------------------------------
 * ADVAPI32, GDI32, SHELL32, TAPI32, USER32, WINMM, WS2_32, DSOUND, D3DX9
 * ------------------------------------------------------------------------------------------------------- */
static void sh_RegCreateKeyA(void) {
    ONCE("RegCreateKeyA", "config store not implemented: ERROR_ACCESS_DENIED (game falls back to defaults)");
    RETN(5, 3);
}

static void sh_ExtTextOutA(void) { ONCE("ExtTextOutA", "stub: returns TRUE, draws nothing (text is D3D-only)"); RETN(1, 8); }
static void sh_BitBlt(void)      { ONCE("BitBlt", "stub: returns TRUE, no copy"); RETN(1, 9); }
static void sh_GetPixel(void)    { ONCE("GetPixel", "stub: returns 0"); RETN(0, 3); }
static void sh_DeleteDC(void)    { ONCE("DeleteDC", "no-op: returns TRUE"); RETN(1, 1); }
static void sh_SetBkMode(void)   { ONCE("SetBkMode", "no-op: returns OPAQUE (previous mode not tracked)"); RETN(2, 2); }
static void sh_SetBkColor(void)  { ONCE("SetBkColor", "no-op: returns 0 (previous colour not tracked)"); RETN(0, 2); }
static void sh_SetTextColor(void){ ONCE("SetTextColor", "no-op: returns 0 (previous colour not tracked)"); RETN(0, 2); }
static void sh_CreateFontA(void) { ONCE("CreateFontA", "stub: returns dummy HFONT 0x0F000001"); RETN(0x0F000001u, 14); }
static void sh_CreateBitmap(void){ ONCE("CreateBitmap", "stub: returns dummy HBITMAP 0x0F000002"); RETN(0x0F000002u, 5); }
static void sh_SelectObject(void){ ONCE("SelectObject", "no-op: returns the object"); RETN(ARG(1), 2); }
static void sh_CreateCompatibleDC(void) { ONCE("CreateCompatibleDC", "stub: returns dummy HDC 0x0F000003"); RETN(0x0F000003u, 1); }

static void sh_ShellExecuteA(void) {
    ONCE("ShellExecuteA", "stub: no external programs on the device (returns 0)");
    RETN(0, 6);
}

static void sh_lineFail(uint32_t argc) { RETN(LINEERR_NODRIVER, argc); }
static void sh_lineGetDevCaps(void)            { ONCE("lineGetDevCaps", "stub: no TAPI device"); sh_lineFail(5); }
static void sh_lineAnswer(void)                { ONCE("lineAnswer", "stub: no TAPI device"); sh_lineFail(3); }
static void sh_lineMakeCall(void)              { ONCE("lineMakeCall", "stub: no TAPI device"); sh_lineFail(5); }
static void sh_lineGetID(void)                 { ONCE("lineGetID", "stub: no TAPI device"); sh_lineFail(6); }
static void sh_lineClose(void)                 { ONCE("lineClose", "stub: returns 0"); RETN(0, 1); }
static void sh_lineNegotiateAPIVersion(void)   { ONCE("lineNegotiateAPIVersion", "stub: no TAPI device"); sh_lineFail(6); }
static void sh_lineOpen(void)                  { ONCE("lineOpen", "stub: no TAPI device"); sh_lineFail(9); }

static void sh_IsIconic(void)  { ONCE("IsIconic", "no-op: returns FALSE"); RETN(0, 1); }
static void sh_GetKeyState(void) {
    ONCE("GetKeyState", "not implemented: reports every key up (keyboard input goes through setGuestKey)");
    RETN(0, 1);
}
/* DirectInput scan code (DIK, the keyboard poll passes it as the scan code) to virtual key, for
   MAPVK_VSC_TO_VK. Same codes as enqueueGuestKey (guest_window.inc), so the poll and the window
   messages agree. 0 for keys without a mapping. */
static uint32_t mw_dik_to_vk(uint32_t dik) {
    static const uint8_t letters[26] = {0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c};
    switch (dik) {
    case 0x01: return 0x1b;
    case 0x0e: return 8;
    case 0x0f: return 9;
    case 0x1c: case 0x9c: return 0x0d;
    case 0x39: return 0x20;
    case 0x2a: case 0x36: return 0x10;
    case 0x1d: case 0x9d: return 0x11;
    case 0x38: case 0xb8: return 0x12;
    case 0x0c: return 0xbd;
    case 0x33: return 0xbc;
    case 0x34: return 0xbe;
    case 0x28: return 0xde;
    case 0xc8: return 0x26;
    case 0xd0: return 0x28;
    case 0xcb: return 0x25;
    case 0xcd: return 0x27;
    default: break;
    }
    if (dik == 0x0b) return (uint32_t)'0';
    if (dik >= 0x02 && dik <= 0x0a) return (uint32_t)('1' + (dik - 0x02));
    for (unsigned i = 0; i < 26; ++i) if (dik == letters[i]) return (uint32_t)('A' + i);
    return 0;
}
static void sh_MapVirtualKeyExA(void) {
    uint32_t type = ARG(1);  /* MAPVK_VSC_TO_VK (1) or MAPVK_VSC_TO_VK_EX (3); other types: no mapping */
    ONCE("MapVirtualKeyExA", "DIK to virtual key (MAPVK_VSC_TO_VK), used by the keyboard poll");
    RETN((type == 1u || type == 3u) ? mw_dik_to_vk(ARG(0) & 0xffu) : 0u, 3);
}
static void sh_GetKeyboardLayout(void){ ONCE("GetKeyboardLayout", "returns the US layout handle 0x04090409"); RETN(0x04090409u, 1); }

static void sh_wsprintfA(void) {
    char buf[1024];
    int n = mw_format(buf, sizeof buf, (const char*)gp(ARG(1)), g_esp + 12u);
    if (ARG(0)) memcpy(gp(ARG(0)), buf, (size_t)(n < (int)sizeof buf ? n + 1 : (int)sizeof buf));
    RETC(n);
}

static void sh_PostThreadMessageA(void) { ONCE("PostThreadMessageA", "not implemented: message dropped (FALSE)"); RETN(0, 4); }
static void sh_SendInput(void)          { ONCE("SendInput", "stub: no input injected (returns 0)"); RETN(0, 3); }
static void sh_MapVirtualKeyA(void) {
    uint32_t type = ARG(1);
    ONCE("MapVirtualKeyA", "DIK to virtual key (MAPVK_VSC_TO_VK)");
    RETN((type == 1u || type == 3u) ? mw_dik_to_vk(ARG(0) & 0xffu) : 0u, 2);
}
static void sh_ToUnicode(void)          { ONCE("ToUnicode", "stub: returns 0 (no character)"); RETN(0, 6); }
static void sh_DestroyWindow(void) {
    ONCE("DestroyWindow", "not implemented: reports success, window is kept (no WM_DESTROY)");
    RETN(1, 1);
}

static void sh_waveOutGetDevCapsA(void) {
    uint32_t caps = ARG(1), cb = ARG(2);
    if (caps && cb >= 52u) {
        memset(gp(caps), 0, cb);
        memcpy(gp(caps + 8u), "NFSMW virtual output", 21);  /* szPname */
        wr32(caps + 40u, 0x8000u);                          /* dwFormats: WAVE_FORMAT_48S16 */
        wr16(caps + 44u, 2);                                /* wChannels: stereo */
    }
    ONCE("waveOutGetDevCapsA", "reports stereo 16-bit 48 kHz (PCM output itself is Task 7)");
    RETN(MMSYSERR_NOERROR, 3);
}
static void sh_waveOutGetNumDevs(void) { ONCE("waveOutGetNumDevs", "returns 1 (virtual device)"); RETN(1, 0); }
static void sh_waveOutWrite(void) {
    uint32_t hdr = ARG(1);
    if (hdr) MEM32(hdr + 16u) |= 0x1u;                       /* WHDR_DONE: completed at once */
    ONCE("waveOutWrite", "buffers complete immediately, no PCM output yet (Task 7)");
    RETN(MMSYSERR_NOERROR, 3);
}
static void sh_waveOutGetPosition(void) {
    uint32_t mmt = ARG(1);
    if (mmt) { wr32(mmt, 1u); wr32(mmt + 4u, 0u); }          /* TIME_SAMPLES, position 0 */
    ONCE("waveOutGetPosition", "always reports sample 0 (PcmMixer clock is Task 7)");
    RETN(MMSYSERR_NOERROR, 3);
}
static void sh_waveOutSetVolume(void) { ONCE("waveOutSetVolume", "accepted, not applied"); RETN(MMSYSERR_NOERROR, 2); }
static void sh_waveOutReset(void)     { ONCE("waveOutReset", "no queued buffers to drop"); RETN(MMSYSERR_NOERROR, 1); }
static void sh_waveOutOpen(void) {
    uint32_t phwo = ARG(0), fdwOpen = ARG(5);
    if (phwo && !(fdwOpen & 0x1u)) wr32(phwo, 0x0F0A0001u);  /* WAVE_FORMAT_QUERY leaves the handle unset */
    ONCE("waveOutOpen", "opens a virtual handle; no host PCM device yet (Task 7)");
    RETN(MMSYSERR_NOERROR, 6);
}
static void sh_waveOutClose(void)     { ONCE("waveOutClose", "no-op"); RETN(MMSYSERR_NOERROR, 1); }
static void sh_waveOutPrepareHeader(void) {
    uint32_t hdr = ARG(1);
    if (hdr) MEM32(hdr + 16u) |= 0x2u;                        /* WHDR_PREPARED */
    RETN(MMSYSERR_NOERROR, 3);
}
static void sh_waveOutUnprepareHeader(void) {
    uint32_t hdr = ARG(1);
    if (hdr) MEM32(hdr + 16u) &= ~0x2u;
    RETN(MMSYSERR_NOERROR, 3);
}
static void sh_waveInStart(void)            { ONCE("waveInStart", "stub: no capture device"); RETN(MMSYSERR_NODRIVER, 1); }
static void sh_waveInAddBuffer(void)        { ONCE("waveInAddBuffer", "stub: no capture device"); RETN(MMSYSERR_NODRIVER, 3); }
static void sh_waveInGetPosition(void)      { ONCE("waveInGetPosition", "stub: no capture device"); RETN(MMSYSERR_NODRIVER, 3); }
static void sh_waveInStop(void)             { ONCE("waveInStop", "no-op"); RETN(MMSYSERR_NOERROR, 1); }
static void sh_waveInGetNumDevs(void)       { ONCE("waveInGetNumDevs", "returns 0 (no capture device)"); RETN(0, 0); }
static void sh_waveInGetDevCapsA(void)      { ONCE("waveInGetDevCapsA", "stub: no capture device"); RETN(MMSYSERR_NODRIVER, 3); }
static void sh_waveInReset(void)            { ONCE("waveInReset", "no-op"); RETN(MMSYSERR_NOERROR, 1); }
static void sh_waveInOpen(void)             { ONCE("waveInOpen", "stub: no capture device"); RETN(MMSYSERR_NODRIVER, 6); }
static void sh_waveInClose(void)            { ONCE("waveInClose", "no-op"); RETN(MMSYSERR_NOERROR, 1); }
static void sh_waveInPrepareHeader(void)    { ONCE("waveInPrepareHeader", "stub: no capture device"); RETN(MMSYSERR_NODRIVER, 3); }
static void sh_waveInUnprepareHeader(void)  { ONCE("waveInUnprepareHeader", "no-op"); RETN(MMSYSERR_NOERROR, 3); }

static void sh_WSASetEvent(void)     { ONCE("WSASetEvent", "not implemented: event not signalled (FALSE)"); RETN(0, 1); }
static void sh_WSACreateEvent(void)  { ONCE("WSACreateEvent", "returns a dummy event handle (no sockets)"); RETN(0x0F0E0001u, 0); }
static void sh_WSACloseEvent(void)   { ONCE("WSACloseEvent", "no-op (returns TRUE)"); RETN(1, 1); }
static void sh_WSARecv(void)         { ONCE("WSARecv", "stub: no network (SOCKET_ERROR)"); RETN(SOCKET_ERROR_VALUE, 7); }
static void sh_WSARecvFrom(void)     { ONCE("WSARecvFrom", "stub: no network (SOCKET_ERROR)"); RETN(SOCKET_ERROR_VALUE, 9); }
static void sh_WSAGetOverlappedResult(void) { ONCE("WSAGetOverlappedResult", "stub: FALSE"); RETN(0, 5); }
static void sh_WSAWaitForMultipleEvents(void) {
    uint32_t timeout = ARG(3);
    if (timeout != INFINITE_WAIT && timeout > 0) {
        uint32_t ms = timeout < 20u ? timeout : 20u;        /* never block the machine lock for long */
        usleep(ms * 1000u);
    }
    ONCE("WSAWaitForMultipleEvents", "no network events: returns WSA_WAIT_TIMEOUT after at most 20 ms");
    RETN(WSA_WAIT_TIMEOUT, 5);
}
static void sh_WSAResetEvent(void)   { ONCE("WSAResetEvent", "no-op (returns TRUE)"); RETN(1, 1); }

static void sh_DirectSoundCaptureCreate(void) {
    if (ARG(1)) wr32(ARG(1), 0);
    ONCE("DirectSoundCaptureCreate", "stub: no capture device (DSERR_NODRIVER)");
    RETN(DSERR_NODRIVER, 3);
}

/* D3DX math: implemented here. */
static void sh_D3DXMatrixMultiply(void) {
    float a[16], b[16], r[16];
    load_f(a, ARG(1), 16); load_f(b, ARG(2), 16);
    mat_mul(r, a, b);
    store_f(ARG(0), r, 16);
    RETN(ARG(0), 3);
}

static void sh_D3DXVec4Transform(void) {
    float v[4], m[16], r[4];
    load_f(v, ARG(1), 4); load_f(m, ARG(2), 16);
    vec_mat(r, v, m);
    store_f(ARG(0), r, 4);
    RETN(ARG(0), 3);
}

static void sh_D3DXVec3Transform(void) {
    float v[4], m[16], r[4];
    load_f(v, ARG(1), 3); v[3] = 1.0f; load_f(m, ARG(2), 16);
    vec_mat(r, v, m);
    store_f(ARG(0), r, 4);
    RETN(ARG(0), 3);
}

static void sh_D3DXMatrixInverse(void) {
    float m[16], r[16], det = 0.0f;
    load_f(m, ARG(2), 16);
    int ok = mat_inverse(r, m, &det);
    if (ARG(1)) store_f(ARG(1), &det, 1);
    if (!ok) { RETN(0, 3); return; }
    store_f(ARG(0), r, 16);
    RETN(ARG(0), 3);
}

/* D3DX9 effects (runtime/guest/d3dx_effect.cpp, MojoShader effect parser): the effect bytes come from the guest
 * PE resource (RT_RCDATA, e.g. IDI_FE_FX), the ID3DXEffect and its pool are guest COM objects of the bridge. */
extern uint32_t nfs_mw_resource_data(uint32_t module, uint32_t name, uint32_t type, uint32_t* size);
extern uint32_t nfsD3dxCreateEffect(uint32_t device, const uint8_t* data, uint32_t size, uint32_t pool, uint32_t* outHandle, const char* name);
extern uint32_t nfsD3dxCreateEffectPool(uint32_t* outHandle);
#define RT_RCDATA_ID 10u

/* HRESULT D3DXCreateEffectFromResourceA(device, hSrcModule, pSrcResource, pDefines, pInclude, Flags, pPool,
 *                                       ppEffect, ppErrors): nine stdcall arguments. */
static void sh_D3DXCreateEffectFromResourceA(void) {
    uint32_t size = 0, handle = 0;
    /* Log which resource the game asks for: a numeric id (MAKEINTRESOURCE) or a name, read from guest memory. */
    if (ARG(2) > 0xffff) fprintf(stderr, "[d3dx] CreateEffectFromResourceA: resource name \"%s\" pool %08x\n", (const char*)gp(ARG(2)), (unsigned)ARG(6));
    else fprintf(stderr, "[d3dx] CreateEffectFromResourceA: resource id %u pool %08x\n", (unsigned)ARG(2), (unsigned)ARG(6));
    uint32_t data = nfs_mw_resource_data(ARG(1), ARG(2), RT_RCDATA_ID, &size);
    uint32_t hr = E_FAIL_HRESULT;
    if (data && size) {
        hr = nfsD3dxCreateEffect(ARG(0), (const uint8_t*)gp(data), size, ARG(6), &handle, ARG(2) > 0xffff ? (const char*)gp(ARG(2)) : "");
    } else {
        ONCE("D3DXCreateEffectFromResourceA", "resource not found in speed.exe: E_FAIL");
    }
    if (hr != 0) {
        /* The guest would dereference the NULL effect: stop here with the reason (the [d3dx] lines above). */
        nfs_mw_stop("D3DXCreateEffectFromResourceA: effect not created (see [d3dx] lines above)");
    }
    if (ARG(7)) wr32(ARG(7), handle);
    if (ARG(8)) wr32(ARG(8), 0);
    RETN(hr, 9);
}

/* HRESULT D3DXCreateEffectPool(LPD3DXEFFECTPOOL* ppPool): one stdcall argument in D3DX9 (no device). */
static void sh_D3DXCreateEffectPool(void) {
    uint32_t handle = 0;
    nfsD3dxCreateEffectPool(&handle);
    if (ARG(0)) wr32(ARG(0), handle);
    RETN(0, 1);
}

static void sh_D3DXMatrixOrthoLH(void) {
    /* The float arguments are passed by value on the guest stack: reinterpret the 32-bit slots. */
    float fw, fh, fzn, fzf, m[16];
    uint32_t u;
    u = ARG(1); memcpy(&fw, &u, 4);
    u = ARG(2); memcpy(&fh, &u, 4);
    u = ARG(3); memcpy(&fzn, &u, 4);
    u = ARG(4); memcpy(&fzf, &u, 4);
    mat_identity(m);
    m[0] = 2.0f / fw;
    m[5] = 2.0f / fh;
    m[10] = 1.0f / (fzf - fzn);
    m[14] = fzn / (fzn - fzf);
    store_f(ARG(0), m, 16);
    RETN(ARG(0), 5);
}

static void sh_D3DXMatrixPerspectiveLH(void) {
    float fw, fh, fzn, fzf, m[16];
    uint32_t u;
    u = ARG(1); memcpy(&fw, &u, 4);
    u = ARG(2); memcpy(&fh, &u, 4);
    u = ARG(3); memcpy(&fzn, &u, 4);
    u = ARG(4); memcpy(&fzf, &u, 4);
    memset(m, 0, sizeof m);
    m[0] = 2.0f * fzn / fw;
    m[5] = 2.0f * fzn / fh;
    m[10] = fzf / (fzf - fzn);
    m[11] = 1.0f;
    m[14] = -fzn * fzf / (fzf - fzn);
    store_f(ARG(0), m, 16);
    RETN(ARG(0), 5);
}

static void sh_D3DXMatrixTranslation(void) {
    float x, y, z, m[16];
    uint32_t u;
    u = ARG(1); memcpy(&x, &u, 4);
    u = ARG(2); memcpy(&y, &u, 4);
    u = ARG(3); memcpy(&z, &u, 4);
    mat_identity(m);
    m[12] = x; m[13] = y; m[14] = z;
    store_f(ARG(0), m, 16);
    RETN(ARG(0), 4);
}

static void sh_D3DXVec3TransformCoordArray(void) {
    uint32_t out = ARG(0), outStride = ARG(1), in = ARG(2), inStride = ARG(3), mva = ARG(4), n = ARG(5);
    float m[16];
    load_f(m, mva, 16);
    for (uint32_t i = 0; i < n; ++i) {
        float v[4], r[4];
        load_f(v, in + i * inStride, 3); v[3] = 1.0f;
        vec_mat(r, v, m);
        float o[3] = { r[0] / r[3], r[1] / r[3], r[2] / r[3] };
        store_f(out + i * outStride, o, 3);
    }
    RETN(out, 6);
}

static void sh_D3DXVec3Normalize(void) {
    float v[3], len2, inv;
    load_f(v, ARG(1), 3);
    len2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (len2 > 0.0f) {
        inv = 1.0f / sqrtf(len2);
        v[0] *= inv; v[1] *= inv; v[2] *= inv;
    } else {
        v[0] = v[1] = v[2] = 0.0f;
    }
    store_f(ARG(0), v, 3);
    RETN(ARG(0), 2);
}

static void sh_D3DXVec3TransformNormal(void) {
    float v[4], m[16], r[4];
    load_f(v, ARG(1), 3); v[3] = 0.0f; load_f(m, ARG(2), 16);
    vec_mat(r, v, m);
    store_f(ARG(0), r, 3);
    RETN(ARG(0), 3);
}

static void sh_D3DXMatrixTranspose(void) {
    float m[16], r[16];
    load_f(m, ARG(1), 16);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) r[i * 4 + j] = m[j * 4 + i];
    store_f(ARG(0), r, 16);
    RETN(ARG(0), 2);
}

/* ---------------------------------------------------------------------------------------------------------
 * Lookup table (dll names lower case, as bindImports builds them; ordinals as "#n")
 * ------------------------------------------------------------------------------------------------------- */
typedef struct { const char* dll; const char* name; void (*fn)(void); } mw_shim_entry;

static const mw_shim_entry kMwShims[] = {
    { "advapi32.dll", "RegCreateKeyA", sh_RegCreateKeyA },
    { "dsound.dll", "#6", sh_DirectSoundCaptureCreate },
    { "gdi32.dll", "ExtTextOutA", sh_ExtTextOutA },
    { "gdi32.dll", "BitBlt", sh_BitBlt },
    { "gdi32.dll", "GetPixel", sh_GetPixel },
    { "gdi32.dll", "DeleteDC", sh_DeleteDC },
    { "gdi32.dll", "SetBkMode", sh_SetBkMode },
    { "gdi32.dll", "SetBkColor", sh_SetBkColor },
    { "gdi32.dll", "SetTextColor", sh_SetTextColor },
    { "gdi32.dll", "CreateFontA", sh_CreateFontA },
    { "gdi32.dll", "CreateBitmap", sh_CreateBitmap },
    { "gdi32.dll", "SelectObject", sh_SelectObject },
    { "gdi32.dll", "CreateCompatibleDC", sh_CreateCompatibleDC },
    { "kernel32.dll", "SetCurrentDirectoryA", sh_SetCurrentDirectoryA },
    { "kernel32.dll", "GetDiskFreeSpaceA", sh_GetDiskFreeSpaceA },
    { "kernel32.dll", "GlobalMemoryStatusEx", sh_GlobalMemoryStatusEx },
    { "kernel32.dll", "SuspendThread", sh_SuspendThread },
    { "kernel32.dll", "FatalAppExitA", sh_FatalAppExitA },
    { "kernel32.dll", "DebugBreak", sh_DebugBreak },
    { "kernel32.dll", "SetupComm", sh_SetupComm },
    { "kernel32.dll", "SetCommTimeouts", sh_SetCommTimeouts },
    { "kernel32.dll", "GetCommConfig", sh_GetCommConfig },
    { "kernel32.dll", "SetCommConfig", sh_SetCommConfig },
    { "kernel32.dll", "GetCommState", sh_GetCommState },
    { "kernel32.dll", "SetCommState", sh_SetCommState },
    { "kernel32.dll", "PurgeComm", sh_PurgeComm },
    { "kernel32.dll", "SetCommMask", sh_SetCommMask },
    { "kernel32.dll", "GetOverlappedResult", sh_GetOverlappedResult },
    { "kernel32.dll", "WaitCommEvent", sh_WaitCommEvent },
    { "kernel32.dll", "QueueUserAPC", sh_QueueUserAPC },
    { "kernel32.dll", "SetThreadAffinityMask", sh_SetThreadAffinityMask },
    { "kernel32.dll", "ReleaseSemaphore", sh_ReleaseSemaphore },
    { "kernel32.dll", "CreateSemaphoreA", sh_CreateSemaphoreA },
    { "kernel32.dll", "GlobalFree", sh_GlobalFree },
    { "kernel32.dll", "GlobalAlloc", sh_GlobalAlloc },
    { "kernel32.dll", "GetDiskFreeSpaceExA", sh_GetDiskFreeSpaceExA },
    { "kernel32.dll", "CreateProcessA", sh_CreateProcessA },
    { "kernel32.dll", "GetSystemTime", sh_GetSystemTime },
    { "kernel32.dll", "RtlUnwind", sh_RtlUnwind },
    { "kernel32.dll", "RaiseException", sh_RaiseException },
    { "kernel32.dll", "HeapValidate", sh_HeapValidate },
    { "kernel32.dll", "TerminateProcess", sh_TerminateProcess },
    { "kernel32.dll", "UnhandledExceptionFilter", sh_UnhandledExceptionFilter },
    { "kernel32.dll", "VirtualFree", sh_VirtualFree },
    { "kernel32.dll", "LCMapStringA", sh_LCMapStringA },
    { "kernel32.dll", "VirtualAlloc", sh_VirtualAlloc },
    { "kernel32.dll", "CompareStringA", sh_CompareStringA },
    { "kernel32.dll", "CompareStringW", sh_CompareStringW },
    { "kernel32.dll", "SetConsoleCtrlHandler", sh_SetConsoleCtrlHandler },
    { "kernel32.dll", "VirtualQuery", sh_VirtualQuery },
    { "kernel32.dll", "IsBadCodePtr", sh_IsBadCodePtr },
    { "kernel32.dll", "GetTimeFormatA", sh_GetTimeFormatA },
    { "kernel32.dll", "GetDateFormatA", sh_GetDateFormatA },
    { "kernel32.dll", "GetStringTypeA", sh_GetStringTypeA },
    { "kernel32.dll", "IsValidLocale", sh_IsValidLocale },
    { "kernel32.dll", "IsValidCodePage", sh_IsValidCodePage },
    { "kernel32.dll", "GetLocaleInfoA", sh_GetLocaleInfoA },
    { "kernel32.dll", "EnumSystemLocalesA", sh_EnumSystemLocalesA },
    { "kernel32.dll", "GetUserDefaultLCID", sh_GetUserDefaultLCID },
    { "kernel32.dll", "SetStdHandle", sh_SetStdHandle },
    { "kernel32.dll", "GetLocaleInfoW", sh_GetLocaleInfoW },
    { "kernel32.dll", "SetEnvironmentVariableA", sh_SetEnvironmentVariableA },
    { "kernel32.dll", "TerminateThread", sh_TerminateThread },
    { "kernel32.dll", "SystemTimeToFileTime", sh_SystemTimeToFileTime },
    { "shell32.dll", "ShellExecuteA", sh_ShellExecuteA },
    { "tapi32.dll", "lineGetDevCaps", sh_lineGetDevCaps },
    { "tapi32.dll", "lineAnswer", sh_lineAnswer },
    { "tapi32.dll", "lineMakeCall", sh_lineMakeCall },
    { "tapi32.dll", "lineGetID", sh_lineGetID },
    { "tapi32.dll", "lineClose", sh_lineClose },
    { "tapi32.dll", "lineNegotiateAPIVersion", sh_lineNegotiateAPIVersion },
    { "tapi32.dll", "lineOpen", sh_lineOpen },
    { "user32.dll", "IsIconic", sh_IsIconic },
    { "user32.dll", "GetKeyState", sh_GetKeyState },
    { "user32.dll", "MapVirtualKeyExA", sh_MapVirtualKeyExA },
    { "user32.dll", "GetKeyboardLayout", sh_GetKeyboardLayout },
    { "user32.dll", "wsprintfA", sh_wsprintfA },
    { "user32.dll", "PostThreadMessageA", sh_PostThreadMessageA },
    { "user32.dll", "SendInput", sh_SendInput },
    { "user32.dll", "MapVirtualKeyA", sh_MapVirtualKeyA },
    { "user32.dll", "ToUnicode", sh_ToUnicode },
    { "user32.dll", "DestroyWindow", sh_DestroyWindow },
    { "winmm.dll", "waveOutGetDevCapsA", sh_waveOutGetDevCapsA },
    { "winmm.dll", "waveOutGetNumDevs", sh_waveOutGetNumDevs },
    { "winmm.dll", "waveOutWrite", sh_waveOutWrite },
    { "winmm.dll", "waveOutGetPosition", sh_waveOutGetPosition },
    { "winmm.dll", "waveOutSetVolume", sh_waveOutSetVolume },
    { "winmm.dll", "waveInStart", sh_waveInStart },
    { "winmm.dll", "waveInAddBuffer", sh_waveInAddBuffer },
    { "winmm.dll", "waveInGetPosition", sh_waveInGetPosition },
    { "winmm.dll", "waveOutReset", sh_waveOutReset },
    { "winmm.dll", "waveOutOpen", sh_waveOutOpen },
    { "winmm.dll", "waveOutClose", sh_waveOutClose },
    { "winmm.dll", "waveInStop", sh_waveInStop },
    { "winmm.dll", "waveInGetNumDevs", sh_waveInGetNumDevs },
    { "winmm.dll", "waveInGetDevCapsA", sh_waveInGetDevCapsA },
    { "winmm.dll", "waveInReset", sh_waveInReset },
    { "winmm.dll", "waveInOpen", sh_waveInOpen },
    { "winmm.dll", "waveInClose", sh_waveInClose },
    { "winmm.dll", "waveInUnprepareHeader", sh_waveInUnprepareHeader },
    { "winmm.dll", "waveOutUnprepareHeader", sh_waveOutUnprepareHeader },
    { "winmm.dll", "waveInPrepareHeader", sh_waveInPrepareHeader },
    { "winmm.dll", "waveOutPrepareHeader", sh_waveOutPrepareHeader },
    { "ws2_32.dll", "WSASetEvent", sh_WSASetEvent },
    { "ws2_32.dll", "WSACreateEvent", sh_WSACreateEvent },
    { "ws2_32.dll", "WSACloseEvent", sh_WSACloseEvent },
    { "ws2_32.dll", "WSARecv", sh_WSARecv },
    { "ws2_32.dll", "WSARecvFrom", sh_WSARecvFrom },
    { "ws2_32.dll", "WSAGetOverlappedResult", sh_WSAGetOverlappedResult },
    { "ws2_32.dll", "WSAWaitForMultipleEvents", sh_WSAWaitForMultipleEvents },
    { "ws2_32.dll", "WSAResetEvent", sh_WSAResetEvent },
    { "d3dx9_26.dll", "D3DXMatrixMultiply", sh_D3DXMatrixMultiply },
    { "d3dx9_26.dll", "D3DXVec4Transform", sh_D3DXVec4Transform },
    { "d3dx9_26.dll", "D3DXVec3Transform", sh_D3DXVec3Transform },
    { "d3dx9_26.dll", "D3DXMatrixInverse", sh_D3DXMatrixInverse },
    { "d3dx9_26.dll", "D3DXCreateEffectFromResourceA", sh_D3DXCreateEffectFromResourceA },
    { "d3dx9_26.dll", "D3DXCreateEffectPool", sh_D3DXCreateEffectPool },
    { "d3dx9_26.dll", "D3DXMatrixOrthoLH", sh_D3DXMatrixOrthoLH },
    { "d3dx9_26.dll", "D3DXMatrixPerspectiveLH", sh_D3DXMatrixPerspectiveLH },
    { "d3dx9_26.dll", "D3DXMatrixTranslation", sh_D3DXMatrixTranslation },
    { "d3dx9_26.dll", "D3DXVec3TransformCoordArray", sh_D3DXVec3TransformCoordArray },
    { "d3dx9_26.dll", "D3DXVec3Normalize", sh_D3DXVec3Normalize },
    { "d3dx9_26.dll", "D3DXVec3TransformNormal", sh_D3DXVec3TransformNormal },
    { "d3dx9_26.dll", "D3DXMatrixTranspose", sh_D3DXMatrixTranspose },
};

/* Called by resolveFunction() (guest_runtime.cpp) after its own tables: NULL means no shim exists. */
void (*nfs_mw_shim_lookup(const char* dll, const char* name))(void) {
    for (size_t i = 0; i < sizeof kMwShims / sizeof kMwShims[0]; ++i)
        if (strcmp(kMwShims[i].dll, dll) == 0 && strcmp(kMwShims[i].name, name) == 0) return kMwShims[i].fn;
    return NULL;
}

/* The D3DX math shims: they read their arguments from the guest stack and change nothing else, so call sites may keep
 * their address (recomp_lookup_cacheable). */
int nfs_mw_shim_is_pure(void (*fn)(void)) {
    return fn == sh_D3DXMatrixMultiply || fn == sh_D3DXVec4Transform || fn == sh_D3DXVec3Transform ||
           fn == sh_D3DXMatrixInverse || fn == sh_D3DXMatrixTranslation || fn == sh_D3DXVec3TransformCoordArray ||
           fn == sh_D3DXVec3Normalize || fn == sh_D3DXVec3TransformNormal || fn == sh_D3DXMatrixTranspose;
}

/* The game reaches these through one-jump import thunks (sub_007E7D5E, sub_007E7D64): called straight from the lift. */
void mw_d3dx_matrix_multiply(void) { sh_D3DXMatrixMultiply(); }
void mw_d3dx_vec4_transform(void) { sh_D3DXVec4Transform(); }

size_t nfs_mw_shim_count(void) { return sizeof kMwShims / sizeof kMwShims[0]; }

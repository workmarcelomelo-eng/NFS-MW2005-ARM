/* Runs every selected function twice from the same random state: as the lifter writes it (ref_sub_*) and as
 * run_lift.py ships it (sub_*). Registers, x87 stack and guest memory must come out the same.
 * Usage: diff_run <image of speed.exe> <shard> <shards> <cases>
 * Built with DIFF_BENCH (bench_versions.sh) it holds only the shipped form and times it: the same functions from the same
 * states in every version, so two versions differ only in their code. Usage: <image> 0 1 <cases> <rounds> <output> */
#define _GNU_SOURCE
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#undef RECOMP_GENERATED_CODE
#include "arm64_guest.h"

#define BASE ((uint8_t*)NFS_FIXED_GUEST_BASE)
#define DATA 0x008EA000u
#define DATA_SIZE 0x000DD000u
#define ARENA 0x20000000u
#define ARENA_SIZE 0x8000u
#define STACK 0x30000000u          /* esp starts here; arguments above it */
#define STACK_SIZE 0x20000u
#define EDGE 0x10000u

__thread RecompCpu g_cpu;
ptrdiff_t g_mem_base = (ptrdiff_t)NFS_FIXED_GUEST_BASE;
static sigjmp_buf stop;
static void give_up(void) { siglongjmp(stop, 1); }
recomp_func_t nfs_icall_miss(uint64_t* s, uint32_t v) { (void)s; (void)v; siglongjmp(stop, 1); }
recomp_func_t recomp_lookup_manual(uint32_t v) { (void)v; siglongjmp(stop, 1); }
recomp_func_t recomp_lookup(uint32_t v) { (void)v; siglongjmp(stop, 1); }
void recomp_unimpl(uint32_t v, const char* w) { (void)v; (void)w; siglongjmp(stop, 1); }
__thread V128 g_xmm[8];
void recomp_unresolved(const char* k, uint32_t v, uint32_t from) { (void)k; (void)v; (void)from; siglongjmp(stop, 1); }
void recomp_hook(uint32_t v) { (void)v; }
static int depth_errors;
void nfs_out_mismatch(int line, int r) { if (depth_errors++ < 5) printf("register %d not in g_cpu: line %d\n", r, line); }
void nfs_lw_mismatch(int line, int e, int a) { if (depth_errors++ < 5) printf("depth: line %d expected %d got %d\n", line, e, a); }

#define T(va, f, i, fl) void f(void); void ref_##f(void);
#include "diff_list.h"
#undef T
static const struct { uint32_t va; void (*now)(void), (*ref)(void); int ftol, flags; } tests[] = {
#ifdef DIFF_BENCH
#define T(va, f, i, fl) {va, f, NULL, i, fl},
#else
#define T(va, f, i, fl) {va, f, ref_##f, i, fl},
#endif
#include "diff_list.h"
};

/* The lifter's _ftol2 saturates out of range where the x87 gives the integer indefinite (and it leaves junk in ecx): the
 * reference uses the shipped conversion, and check_ftol tests that one against the definition. */
void ref_sub_007C4B80(void) {
    const int64_t q = nfs_ftol(g_cpu.st_win[g_cpu.fp_sp]);
    g_cpu.fp_sp++; g_cpu.fp_top--;
    g_cpu.r_eax = (uint32_t)q; g_cpu.r_edx = (uint32_t)((uint64_t)q >> 32); g_cpu.r_esp += 4;
}
static int check_ftol(void) {
    static const struct { double v; int64_t q; } k[] = {{0.0, 0}, {-0.0, 0}, {0.999, 0}, {-0.999, 0}, {1.5, 1}, {-1.5, -1}, {2.5, 2},
        {4294967296.0, 4294967296}, {-4294967297.5, -4294967297}, {9007199254740993.0, 9007199254740992}, {1e19, INT64_MIN},
        {-1e19, INT64_MIN}, {-9223372036854775808.0, INT64_MIN}, {9223372036854774784.0, 9223372036854774784}, {NAN, INT64_MIN},
        {INFINITY, INT64_MIN}, {-INFINITY, INT64_MIN}};
    for (size_t i = 0; i < sizeof k / sizeof *k; ++i)
        if (nfs_ftol(k[i].v) != k[i].q) { printf("ftol %g: got %lld\n", k[i].v, (long long)nfs_ftol(k[i].v)); return 1; }
    return 0;
}

static uint64_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static uint32_t word(int special) {
    const uint32_t k = rnd() % 100;
    float f = ((int32_t)rnd() / 2147483648.0f) * (float)(1 << rnd() % 12);
    if (k < 45) { uint32_t u; if (rnd() % 8 == 0) f = (float)(int)f; memcpy(&u, &f, 4); return u; }
    if (k < 75) return ARENA + ((rnd() % (ARENA_SIZE / 2)) & ~3u);
    if (k < 90) return rnd() % 9;
    if (k < 92 && special) { static const uint32_t s[] = {0x7FC00000u, 0x7F800000u, 0xFF800000u, 0x80000000u, 1u}; return s[rnd() % 5]; }
    return 0;
}
typedef struct { int done, depth; RecompCpu cpu; uint8_t data[DATA_SIZE], arena[ARENA_SIZE], stack[STACK_SIZE + 512]; } Result;
static Result *ref, *now;
static RecompCpu cpu0;

static void put(uint32_t va, uint32_t v) { memcpy(BASE + va, &v, 4); }
static void putf(uint32_t va, float f) { memcpy(BASE + va, &f, 4); }
/* The sound mixer's loops take counts and buffers no random state gives them: real-looking arguments, with the odd
 * ones (no samples, unaligned or overlapping buffers, raw blocks) in some of the cases. */
#define AUDIO_CASES 200
static int is_audio(uint32_t va) { return va == 0x00825270u || va == 0x00827860u || va == 0x00828CE9u; }
static void audio_arguments(uint32_t va, int c, int typical) {
    const uint32_t a = STACK + 4, src = ARENA + 0x1000, dst = ARENA + 0x4000;
    const uint32_t odd = !typical && c % 3 == 1 ? 4u * (1 + rnd() % 3) : 0;
    for (uint32_t i = 0; i < 0x3000; i += 4) { putf(src + i, (int16_t)rnd()); putf(dst + i, (int16_t)rnd() * 0.5f); }
    if (va == 0x00825270u) {                                     /* n, gain, source, destination (added to) */
        put(a, typical ? 256 : c % 10 == 0 ? 0 : c % 2 ? 1 + rnd() % 256 : 16 * (1 + rnd() % 16));
        putf(a + 4, (rnd() % 1000) / 1000.0f); put(a + 8, src + odd);
        put(a + 12, !typical && c % 7 == 3 ? src + 4 * (rnd() % 24) : dst + (c % 5 == 2 ? 4 : 0));
    } else if (va == 0x00827860u) {              /* n, source, destination, &index, &fraction, whole step, fraction step */
        put(a, typical ? 256 : rnd() % 270); put(a + 4, src); put(a + 8, dst + odd);
        put(a + 12, ARENA + 64); put(a + 16, ARENA + 68); put(ARENA + 64, rnd() % 4); put(ARENA + 68, rnd() << 8 ^ rnd());
        put(a + 20, typical ? 1 : rnd() % 4); put(a + 24, c % 6 == 0 ? 0 : rnd() << 8 ^ rnd());
    } else {                                                     /* {samples left, last, one before, source, destination} */
        put(a, ARENA + 64); put(ARENA + 64, typical ? 28 * 9 : (int)(rnd() % 260) - 10);
        putf(ARENA + 68, (int16_t)rnd()); putf(ARENA + 72, (int16_t)rnd()); put(ARENA + 76, src + odd + (typical ? 0 : rnd() % 4)); put(ARENA + 80, dst);
        for (uint32_t i = 0; i < 0x1000; ++i) BASE[src + i] = (uint8_t)(rnd() % (typical ? 0x40 : 0x100));
        if (!typical && c % 4 == 0) for (uint32_t i = 0; i < 0x1000; i += 1 + rnd() % 20) BASE[src + i] = 0xEE;
    }
}

/* Random state can recurse without end: that is a run that gave up, like a loop that never ends. */
static void fault(int n) { (void)n; siglongjmp(stop, 1); }
/* In a child: whatever address a random pointer hits, the next run starts from the same memory. */
static int run(void (*f)(void), Result* out) {
    out->done = 0;
    fflush(stdout);
    const pid_t pid = fork();
    if (pid == 0) {
        g_cpu = cpu0; g_backedges = 0; depth_errors = 0;
        memset(BASE, 0, EDGE); memset(BASE + (1ull << 32) - EDGE, 0, EDGE);    /* shared between the runs */
        if (!sigsetjmp(stop, 1)) {
            f();
            out->cpu = g_cpu; out->depth = depth_errors;
            memcpy(out->data, BASE + DATA, DATA_SIZE); memcpy(out->arena, BASE + ARENA, ARENA_SIZE);
            memcpy(out->stack, BASE + STACK - STACK_SIZE, sizeof out->stack);
            out->done = 1;
        }
        fflush(stdout);
        _exit(0);
    }
    waitpid(pid, NULL, 0);
    return out->done;
}
/* Two NaNs are the same result: which sign and payload comes out depends on the operand order the compiler picks (and
 * the x87's own default NaN has the other sign), in the reference as well. */
static int same_word(uint32_t x, uint32_t y) { return x == y || ((x & 0x7FFFFFFFu) > 0x7F800000u && (y & 0x7FFFFFFFu) > 0x7F800000u); }
static int same(const void* a, const void* b, size_t n) {
    if (!memcmp(a, b, n)) return 1;
    for (size_t i = 0; i + 4 <= n; i += 4) {
        uint32_t x, y; memcpy(&x, (const uint8_t*)a + i, 4); memcpy(&y, (const uint8_t*)b + i, 4);
        if (!same_word(x, y)) return 0;
    }
    return 1;
}
static void show(const uint8_t* a, const uint8_t* b, size_t n, uint32_t va) {
    int k = 0;
    for (size_t i = 0; i + 4 <= n && k < 3; i += 4)
        if (memcmp(a + i, b + i, 4)) { uint32_t x, y; memcpy(&x, a + i, 4); memcpy(&y, b + i, 4); printf("  at %08X: %08X, got %08X\n", va + (uint32_t)i, x, y); ++k; }
}
static const char* different(int ftol, uint32_t va) {
    const RecompCpu *r = &ref->cpu, *n = &now->cpu;
    if (n->fp_sp != r->fp_sp || ((n->fp_top ^ r->fp_top) & 7)) return "x87 depth";
    if (!same(&n->st_win[r->fp_sp], &r->st_win[r->fp_sp], 8 * sizeof(double))) return "x87 values";
    if (n->r_ebx != r->r_ebx || n->r_esp != r->r_esp || n->r_esi != r->r_esi || n->r_edi != r->r_edi || n->r_ebp != r->r_ebp) return "saved registers";
    if (!same(now->arena, ref->arena, ARENA_SIZE)) return "arena";
    if (va == 0x00827860u) memcpy(now->data + (0x90C8E0u - DATA), ref->data + (0x90C8E0u - DATA), 0x50);  /* its scratch */
    if (!same(now->data, ref->data, DATA_SIZE)) return "data";
    if (r->r_esp <= STACK + 512 && r->r_esp > STACK - STACK_SIZE)      /* below esp it is dead */
    {
        const uint32_t at = r->r_esp - (STACK - STACK_SIZE);
        if (va == 0x006BE800u) memcpy(now->stack + at, ref->stack + at, 4);   /* it keeps a temporary in its own argument */
        if (!same(ref->stack + at, now->stack + at, STACK + 512 - r->r_esp)) return "stack";
    }
    if (va == 0x006BE800u) return NULL;                                 /* eax: the junk of its last fnstsw */
    if (!same_word(n->r_eax, r->r_eax)) return "eax";
    if (!ftol && va != 0x006CF2B0u && (!same_word(n->r_ecx, r->r_ecx) || !same_word(n->r_edx, r->r_edx))) return "ecx/edx";
    return NULL;
}

static void state(size_t t, int c) {
    rs = 0x9E3779B97F4A7C15ull * (tests[t].va + 977u * (unsigned)c + 1u);
    const int special = !tests[t].ftol && c % 4 == 3;
    for (uint32_t i = 0; i < ARENA_SIZE; i += 4) { const uint32_t w = word(special); memcpy(BASE + ARENA + i, &w, 4); }
    for (uint32_t i = 0; i < 512; i += 4) { const uint32_t w = word(0); memcpy(BASE + STACK + i, &w, 4); }
    memset(&cpu0, 0, sizeof cpu0);
    cpu0.r_eax = word(0); cpu0.r_ecx = ARENA + (rnd() % 1024 & ~3u); cpu0.r_edx = word(0); cpu0.r_ebx = word(0);
    cpu0.r_esi = ARENA + (rnd() % 4096 & ~3u); cpu0.r_edi = ARENA + (rnd() % 4096 & ~3u); cpu0.r_ebp = STACK + 64; cpu0.r_esp = STACK;
    cpu0.fp_sp = 120; cpu0.fpu_cw = 0x027F;
    for (int i = 100; i < 140; ++i) cpu0.st_win[i] = (int32_t)rnd() / 65536.0;
    if (is_audio(tests[t].va)) audio_arguments(tests[t].va, c, 0);
}

#ifdef DIFF_BENCH
/* One line per run that finishes: VA, case, least and mean ns. The checksum of what the runs return tells whether two
 * versions did the same work. Long loops are left out: they would hide everything else. */
static int bench(int cases, int rounds, const char* path) {
    enum { N = sizeof tests / sizeof *tests };
    static struct { float least, sum; int runs, off; } r[N][16];
    static volatile size_t t; static volatile int c, k; static uint64_t check = 1469598103934665603ull; static long done;
    uint8_t* const data = malloc(DATA_SIZE); memcpy(data, BASE + DATA, DATA_SIZE);
    for (k = 0; k < rounds; ++k) {
        memcpy(BASE + DATA, data, DATA_SIZE);
        for (t = 0; t < N; ++t) for (c = 0; c < cases; ++c) {
            if (r[t][c].off) continue;
            state(t, c);
            g_cpu = cpu0; g_backedges = 0;
            struct timespec x, y;
            if (sigsetjmp(stop, 1)) { r[t][c].off = 1; continue; }
            clock_gettime(CLOCK_MONOTONIC, &x); tests[t].now(); clock_gettime(CLOCK_MONOTONIC, &y);
            if (g_backedges > 300) { r[t][c].off = 1; continue; }
            const float d = (y.tv_sec - x.tv_sec) * 1e9f + (y.tv_nsec - x.tv_nsec);
            if (!r[t][c].runs++ || d < r[t][c].least) r[t][c].least = d;
            r[t][c].sum += d; ++done;
            const uint32_t v[] = {g_cpu.r_ebx, g_cpu.r_esp, g_cpu.r_esi, g_cpu.r_edi, g_cpu.r_ebp, (uint32_t)g_cpu.fp_sp};
            for (size_t i = 0; i < sizeof v / sizeof *v; ++i) check = (check ^ v[i]) * 1099511628211ull;
        }
    }
    FILE* f = fopen(path, "w"); if (!f) return 2;
    double least = 0, mean = 0;
    for (t = 0; t < N; ++t) for (c = 0; c < cases; ++c) if (!r[t][c].off && r[t][c].runs == rounds) {
        fprintf(f, "%08X %d %.0f %.0f\n", tests[t].va, c, r[t][c].least, r[t][c].sum / rounds); least += r[t][c].least; mean += r[t][c].sum / rounds; }
    fclose(f);
    printf("%ld runs, checksum %016llx, least %.0f us, mean %.0f us\n", done, (unsigned long long)check, least / 1e3, mean / 1e3);
    return 0;
}
#endif

int main(int argc, char** argv) {
    const int shard = atoi(argv[2]), shards = atoi(argv[3]), cases = atoi(argv[4]);
    if (mmap(BASE, 1ull << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != BASE) return 2;
    /* A pointer near 0 or 4 GB plus a displacement: 32-bit arithmetic goes round, base + register + displacement goes
     * past the end. The game has no memory there and faults either way, but random states do land there, so here both
     * ways reach the same bytes: the first and last 64 KB are mapped again past the other end. */
    const int ends = memfd_create("ends", 0);
    if (ends < 0 || ftruncate(ends, 2 * EDGE)) return 2;
    uint8_t* const at[4] = {BASE, BASE + (1ull << 32), BASE + (1ull << 32) - EDGE, BASE - EDGE};
    for (int i = 0; i < 4; ++i)
        if (mmap(at[i], EDGE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, ends, i / 2 * EDGE) != at[i]) return 2;
    FILE* fh = fopen(argv[1], "rb");
    if (!fh || fread(BASE + 0x400000u, 1, 0x5C7000u, fh) == 0) return 2;
    fclose(fh);
    ref = mmap(NULL, sizeof *ref, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    now = mmap(NULL, sizeof *now, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    recomp_yield_hook = give_up;
    const stack_t alt = {.ss_sp = malloc(65536), .ss_size = 65536};
    struct sigaction sa = {.sa_handler = fault, .sa_flags = SA_ONSTACK};
    sigaltstack(&alt, NULL); sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL);
#ifdef DIFF_BENCH
    /* Only the image, the arena and the stack exist: a run that writes all over its 4 GB would eat the console's memory. */
    mprotect(BASE, 1ull << 32, PROT_NONE);
    mprotect(BASE + 0x400000u, 0x5C7000u, PROT_READ | PROT_WRITE);
    mprotect(BASE + ARENA - EDGE, ARENA_SIZE + 2 * EDGE, PROT_READ | PROT_WRITE);
    mprotect(BASE + STACK - STACK_SIZE, STACK_SIZE + EDGE, PROT_READ | PROT_WRITE);
    sa.sa_flags |= SA_NODEFER; sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL);
    return cases > 16 || argc < 7 ? 2 : bench(cases, atoi(argv[5]), argv[6]);
#endif
    if (argc > 5) {                                                       /* "bench": the loops against the original, ns per call */
        for (size_t t = 0; t < sizeof tests / sizeof *tests; ++t) {
            if (!is_audio(tests[t].va)) continue;
            double ns[2] = {1e30, 1e30};
            for (int k = 0; k < 2000; ++k) {
                memset(&cpu0, 0, sizeof cpu0); cpu0.r_esp = STACK; cpu0.fp_sp = 120; cpu0.fpu_cw = 0x027F;
                rs = 0x9E3779B97F4A7C15ull * (k / 2 + 1u);
                audio_arguments(tests[t].va, 6, 1);
                struct timespec x, y; g_cpu = cpu0; g_backedges = 0;
                if (sigsetjmp(stop, 1)) { printf("bench stopped\n"); return 1; }
                clock_gettime(CLOCK_MONOTONIC, &x); (k & 1 ? tests[t].now : tests[t].ref)(); clock_gettime(CLOCK_MONOTONIC, &y);
                const double d = (y.tv_sec - x.tv_sec) * 1e9 + (y.tv_nsec - x.tv_nsec); if (d < ns[k & 1]) ns[k & 1] = d;
            }
            printf("%08X: %.0f ns before, %.0f ns now (x%.2f)\n", tests[t].va, ns[0], ns[1], ns[0] / ns[1]);
        }
        return 0;
    }
    long ran = 0, skipped = 0, never = 0; int bad = check_ftol(); (void)argc;
    for (size_t t = shard; t < sizeof tests / sizeof *tests; t += shards) {
        int ok = 0;
        for (int c = 0; c < (is_audio(tests[t].va) ? AUDIO_CASES : cases); ++c) {
            state(t, c);
            if (!run(tests[t].ref, ref)) { ++skipped; continue; }
            const char* what = run(tests[t].now, now) ? different(tests[t].ftol, tests[t].va) : "stopped";
            if (!what && now->depth) what = "depth";
            ++ran; ++ok;
            if (what && ref->done && now->done) {
                show(ref->arena, now->arena, ARENA_SIZE, ARENA); show(ref->data, now->data, DATA_SIZE, DATA);
                if (ref->cpu.r_esp > STACK - STACK_SIZE && ref->cpu.r_esp < STACK + 512)
                    show(ref->stack + (ref->cpu.r_esp - (STACK - STACK_SIZE)), now->stack + (ref->cpu.r_esp - (STACK - STACK_SIZE)), STACK + 512 - ref->cpu.r_esp, ref->cpu.r_esp);
            }
            if (what) { if (++bad <= 20) printf("DIFFERENT %08X case %d: %s (eax %08X/%08X ecx %08X/%08X edx %08X/%08X)\n", tests[t].va, c, what,
                    ref->cpu.r_eax, now->cpu.r_eax, ref->cpu.r_ecx, now->cpu.r_ecx, ref->cpu.r_edx, now->cpu.r_edx); break; }
        }
        if (is_audio(tests[t].va)) { printf("%08X: %d sound cases compared\n", tests[t].va, ok); if (ok < AUDIO_CASES / 2) ++bad; }
        never += !ok;
    }
    printf("shard %d: %ld runs compared, %ld gave up, %ld functions never finished, %d different\n",
           shard, ran, skipped, never, bad);
    return bad ? 1 : 0;
}

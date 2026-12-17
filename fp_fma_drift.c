/*
 * fp_fma_drift.c — Reproducible ISO C17 Artifact for ZND-07
 * "IEEE-754 Non-Associativity and FMA Contraction Drift Across Compilers
 *  and Optimization Flags (MSVC /fp:precise vs. /fp:fast vs. GCC -ffp-contract)"
 *
 * Author:  R. Morbeck (Merun Labs, Brasilia, DF, Brazil)
 * ORCID:   0009-0009-8291-4263
 * License: MIT
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#define _CRT_SECURE_NO_WARNINGS

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <pthread.h>
  #include <sched.h>
  #include <time.h>
#endif

#if defined(_MSC_VER)
  #define NOINLINE __declspec(noinline)
#else
  #define NOINLINE __attribute__((noinline))
#endif

#ifndef BUILD_MODE_STR
  #define BUILD_MODE_STR "default"
#endif

static volatile uint64_t g_sink = 0;

/* --- Portable Timer + Core-2 Pinning --- */
#ifdef _WIN32
static double g_qpc_ns = 0.0;
static void timer_init(void) {
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    g_qpc_ns = 1e9 / (double)f.QuadPart;
}
static inline double now_ns(void) {
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart * g_qpc_ns;
}
static int pin_core2(void) {
    DWORD_PTR pm = 0, sm = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm) && (pm & ((DWORD_PTR)1u << 2)))
        return SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1u << 2) != 0 ? 2 : -1;
    return SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1u) != 0 ? 0 : -1;
}
#else
static void timer_init(void) {}
static inline double now_ns(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
static int pin_core2(void) {
    cpu_set_t s; CPU_ZERO(&s); CPU_SET(2, &s);
    if (pthread_setaffinity_np(pthread_self(), sizeof(s), &s) == 0) return 2;
    CPU_ZERO(&s); CPU_SET(0, &s);
    return pthread_setaffinity_np(pthread_self(), sizeof(s), &s) == 0 ? 0 : -1;
}
#endif

/* --- Non-Parametric Stats (ABBA, B=4000 Bootstrap CI, Exact 2^15 Wilcoxon, Cliff's d) --- */
static int cmp_dbl(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da > db) - (da < db);
}
static double pct_sorted(const double *s, size_t n, double p) {
    double idx = p * (double)(n - 1u);
    size_t lo = (size_t)idx, hi = (lo + 1u < n) ? lo + 1u : lo;
    double frac = idx - (double)lo;
    return s[lo] * (1.0 - frac) + s[hi] * frac;
}
static uint64_t splitmix64(uint64_t *st) {
    uint64_t z = (*st += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static void boot_ci95_median(const double *vals, size_t n, double *lo, double *hi) {
    enum { B = 4000 };
    static double meds[B];
    double tmp[64];
    uint64_t rng = 0x243f6a8885a308d3ULL;
    for (int b = 0; b < B; ++b) {
        for (size_t i = 0; i < n; ++i) tmp[i] = vals[splitmix64(&rng) % n];
        qsort(tmp, n, sizeof(double), cmp_dbl);
        meds[b] = pct_sorted(tmp, n, 0.50);
    }
    qsort(meds, B, sizeof(double), cmp_dbl);
    *lo = pct_sorted(meds, B, 0.025);
    *hi = pct_sorted(meds, B, 0.975);
}
static double exact_wilcoxon_p(const double *ratios, size_t n) {
    double d[32];
    for (size_t i = 0; i < n; ++i) d[i] = log(ratios[i] > 1e-12 ? ratios[i] : 1e-12);
    double ranks[32], absd[32];
    for (size_t i = 0; i < n; ++i) absd[i] = fabs(d[i]);
    for (size_t i = 0; i < n; ++i) {
        int lt = 0, eq = 0;
        for (size_t j = 0; j < n; ++j) {
            if (absd[j] < absd[i]) lt++;
            else if (absd[j] == absd[i]) eq++;
        }
        ranks[i] = (double)lt + 0.5 * (double)(eq + 1);
    }
    double w_obs = 0.0, w_tot = 0.0;
    for (size_t i = 0; i < n; ++i) { w_tot += ranks[i]; if (d[i] > 0.0) w_obs += ranks[i]; }
    double t_obs = fabs(w_obs - 0.5 * w_tot);
    uint32_t total = 1u << (unsigned)n, ge = 0;
    for (uint32_t m = 0; m < total; ++m) {
        double wp = 0.0;
        for (size_t i = 0; i < n; ++i) if ((m >> i) & 1u) wp += ranks[i];
        if (fabs(wp - 0.5 * w_tot) >= t_obs - 1e-12) ge++;
    }
    return (double)ge / (double)total;
}
static double cliffs_delta(const double *a, const double *b, size_t n) {
    int64_t gt = 0, lt = 0;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            if (a[i] > b[j]) gt++;
            else if (a[i] < b[j]) lt++;
        }
    return (double)(gt - lt) / (double)(n * n);
}

/* --- IEEE-754 Bit/ULP Helpers --- */
static uint64_t dbl_bits(double x) {
    uint64_t u; memcpy(&u, &x, sizeof(u)); return u;
}
static uint32_t flt_bits(float x) {
    uint32_t u; memcpy(&u, &x, sizeof(u)); return u;
}
static uint64_t dbl_ulp_dist(double a, double b) {
    uint64_t ua = dbl_bits(a), ub = dbl_bits(b);
    int64_t ia = (ua & (1ULL << 63)) ? -(int64_t)(ua & ~(1ULL << 63)) : (int64_t)ua;
    int64_t ib = (ub & (1ULL << 63)) ? -(int64_t)(ub & ~(1ULL << 63)) : (int64_t)ub;
    int64_t diff = ia - ib;
    return (uint64_t)(diff < 0 ? -diff : diff);
}

/* --- Experiment 1: FMA Contraction Cancellation Probe --- */
NOINLINE double fma_probe_f64(double a, double b, double c) {
    /* Exact algebra: (1 + 2^-27)*(1 - 2^-27) - 1 = -2^-54 (~ -5.551115e-17).
     * Strict 2-rounding IEEE-754 rounds a*b = 1 - 2^-54 to 1.0 (halfway to even)
     * -> returns 0.0 (100% catastrophic cancellation).
     * Hardware FMA computes a*b + c in infinite intermediate precision -> returns -2^-54. */
    return a * b + c;
}
NOINLINE float fma_probe_f32(float a, float b, float c) {
    /* Exact algebra: (1 + 2^-13)*(1 - 2^-13) - 1 = -2^-26 (~ -1.490116e-08).
     * Strict 2-rounding returns 0.0f; hardware FMA returns exact -2^-26. */
    return a * b + c;
}

/* --- Experiment 2: Ill-Conditioned Dot Product & Non-Associative Reduction --- */
#define VEC_N 65536u
static double  g_x[VEC_N], g_y[VEC_N];
static int32_t g_qx[VEC_N], g_qy[VEC_N]; /* Q16.16 bit-exact integer equivalents */

static void init_vectors(void) {
    uint64_t st = 0x123456789abcdef0ULL;
    for (size_t i = 0; i < VEC_N; ++i) {
        /* Large positive prefix (+16384), tiny middle payload, large negative suffix (-16384).
         * Forces accumulator magnitude to ~2.68e8 (2^28) across the middle 32,768 terms,
         * dropping 7 bits of IEEE-754 mantissa per step while staying 8x below INT64_MAX in Q32.32. */
        double big = 0.0;
        if (i < (VEC_N / 4u)) big = 16384.0;
        else if (i >= (3u * VEC_N / 4u)) big = -16384.0;
        double tiny = (double)((int32_t)(splitmix64(&st) & 0xFFu) - 128) / 65536.0;
        g_x[i] = big + tiny;
        g_y[i] = 1.0 + (double)((int32_t)(splitmix64(&st) & 0x3Fu) - 32) / 65536.0;
        /* Exact Q16.16 representation (zero rounding error since terms are exact multiples of 2^-16) */
        g_qx[i] = (int32_t)llround(g_x[i] * 65536.0);
        g_qy[i] = (int32_t)llround(g_y[i] * 65536.0);
    }
}

NOINLINE double dot_fp64_forward(const double *x, const double *y, size_t n) {
    double acc = 0.0;
    for (size_t i = 0; i < n; ++i) acc += x[i] * y[i];
    return acc;
}

NOINLINE double dot_fp64_reverse(const double *x, const double *y, size_t n) {
    double acc = 0.0;
    for (size_t i = n; i > 0; --i) acc += x[i - 1] * y[i - 1];
    return acc;
}

NOINLINE double dot_fp64_unroll4(const double *x, const double *y, size_t n) {
    double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
    for (size_t i = 0; i < n; i += 4) {
        s0 += x[i]     * y[i];
        s1 += x[i + 1] * y[i + 1];
        s2 += x[i + 2] * y[i + 2];
        s3 += x[i + 3] * y[i + 3];
    }
    return (s0 + s1) + (s2 + s3);
}

NOINLINE double dot_fp64_kahan(const double *x, const double *y, size_t n) {
    volatile double c = 0.0; /* demonstrates that even volatile c fails to stop /fp:fast from destroying Kahan */
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double prod = x[i] * y[i];
        double yv = prod - c;
        double t = sum + yv;
        c = (t - sum) - yv;
        sum = t;
    }
    return sum;
}

NOINLINE int64_t dot_q16_exact_int64(const int32_t *qx, const int32_t *qy, size_t n) {
    /* Exact sum in Q32.32 integer domain: associative, 0-FP, bit-identical on ALL CPUs/flags */
    int64_t acc = 0;
    for (size_t i = 0; i < n; ++i) acc += (int64_t)qx[i] * (int64_t)qy[i];
    return acc;
}

/* --- ABBA Benchmark Runner --- */
typedef double (*bench_fn_t)(void);
static double run_fwd(void)   { return dot_fp64_forward(g_x, g_y, VEC_N); }
static double run_u4(void)    { return dot_fp64_unroll4(g_x, g_y, VEC_N); }
static double run_kahan(void) { return dot_fp64_kahan(g_x, g_y, VEC_N); }
static double run_int64(void) { return (double)dot_q16_exact_int64(g_qx, g_qy, VEC_N); }

static void bench_abba(const char *label, bench_fn_t base_fn, bench_fn_t cand_fn, int batch) {
    enum { R = 15 };
    double ta[R], tb[R], rat[R];
    for (int w = 0; w < 3; ++w) {
        g_sink ^= dbl_bits(base_fn());
        g_sink ^= dbl_bits(cand_fn());
    }
    for (int r = 0; r < R; ++r) {
        double t0 = now_ns();
        for (int b = 0; b < batch; ++b) g_sink ^= dbl_bits(base_fn());
        double t1 = now_ns();
        for (int b = 0; b < batch; ++b) g_sink ^= dbl_bits(cand_fn());
        double t2 = now_ns();
        for (int b = 0; b < batch; ++b) g_sink ^= dbl_bits(cand_fn());
        double t3 = now_ns();
        for (int b = 0; b < batch; ++b) g_sink ^= dbl_bits(base_fn());
        double t4 = now_ns();
        double da = ((t1 - t0) + (t4 - t3)) / (2.0 * batch);
        double db = ((t2 - t1) + (t3 - t2)) / (2.0 * batch);
        ta[r] = da; tb[r] = db; rat[r] = da / db;
    }
    double sa[R], sb[R], sr[R];
    memcpy(sa, ta, sizeof(ta)); memcpy(sb, tb, sizeof(tb)); memcpy(sr, rat, sizeof(rat));
    qsort(sa, R, sizeof(double), cmp_dbl);
    qsort(sb, R, sizeof(double), cmp_dbl);
    qsort(sr, R, sizeof(double), cmp_dbl);
    double med_a = pct_sorted(sa, R, 0.50), med_b = pct_sorted(sb, R, 0.50);
    double med_r = pct_sorted(sr, R, 0.50);
    double riqr = 100.0 * (pct_sorted(sr, R, 0.75) - pct_sorted(sr, R, 0.25)) / med_r;
    double ci_lo = 0.0, ci_hi = 0.0;
    boot_ci95_median(rat, R, &ci_lo, &ci_hi);
    double pval = exact_wilcoxon_p(rat, R);
    double cd = cliffs_delta(ta, tb, R);
    printf("BENCH %-26s | base=%8.2f us | cand=%8.2f us | ratio=%6.3fx [%6.3f, %6.3f] | rIQR=%5.2f%% | p=%.2e | d=%+.2f | %s\n",
           label, med_a / 1000.0, med_b / 1000.0, med_r, ci_lo, ci_hi, riqr, pval, cd,
           riqr <= 5.0 ? "PASS" : "NOISY");
}

int main(void) {
    timer_init();
    int core = pin_core2();
    init_vectors();

    volatile double a64 = 1.0 + ldexp(1.0, -27);
    volatile double b64 = 1.0 - ldexp(1.0, -27);
    volatile double c64 = -1.0;
    double r64 = fma_probe_f64(a64, b64, c64);

    volatile float a32 = 1.0f + ldexpf(1.0f, -13);
    volatile float b32 = 1.0f - ldexpf(1.0f, -13);
    volatile float c32 = -1.0f;
    float r32 = fma_probe_f32(a32, b32, c32);

    int64_t exact_q32 = dot_q16_exact_int64(g_qx, g_qy, VEC_N);
    double exact_ref = (double)exact_q32 / 4294967296.0; /* exact ground truth in Q32.32 */

    double d_fwd = dot_fp64_forward(g_x, g_y, VEC_N);
    double d_rev = dot_fp64_reverse(g_x, g_y, VEC_N);
    double d_u4  = dot_fp64_unroll4(g_x, g_y, VEC_N);
    double d_kah = dot_fp64_kahan(g_x, g_y, VEC_N);

    printf("FP_FMA_DRIFT v1.1 | mode=%s | pinned_core=%d | N=%u\n", BUILD_MODE_STR, core, (unsigned)VEC_N);
    printf("FMA_PROBE_F64 val=%+.17e bits=0x%016llx (exact=-5.55111512312578270e-17)\n",
           r64, (unsigned long long)dbl_bits(r64));
    printf("FMA_PROBE_F32 val=%+.9e bits=0x%08x (exact=-1.490116119e-08)\n",
           (double)r32, (unsigned)flt_bits(r32));
    printf("EXACT_Q32_INT64 raw=%lld (0x%016llx) double_equiv=%.17g\n",
           (long long)exact_q32, (unsigned long long)exact_q32, exact_ref);
    printf("DOT_FORWARD   val=%.17g bits=0x%016llx ulp_vs_exact=%llu abs_err=%.3e\n",
           d_fwd, (unsigned long long)dbl_bits(d_fwd), (unsigned long long)dbl_ulp_dist(d_fwd, exact_ref), fabs(d_fwd - exact_ref));
    printf("DOT_REVERSE   val=%.17g bits=0x%016llx ulp_vs_exact=%llu abs_err=%.3e\n",
           d_rev, (unsigned long long)dbl_bits(d_rev), (unsigned long long)dbl_ulp_dist(d_rev, exact_ref), fabs(d_rev - exact_ref));
    printf("DOT_UNROLL4   val=%.17g bits=0x%016llx ulp_vs_exact=%llu abs_err=%.3e\n",
           d_u4, (unsigned long long)dbl_bits(d_u4), (unsigned long long)dbl_ulp_dist(d_u4, exact_ref), fabs(d_u4 - exact_ref));
    printf("DOT_KAHAN     val=%.17g bits=0x%016llx ulp_vs_exact=%llu abs_err=%.3e\n",
           d_kah, (unsigned long long)dbl_bits(d_kah), (unsigned long long)dbl_ulp_dist(d_kah, exact_ref), fabs(d_kah - exact_ref));
    printf("DIFF_FWD_VS_REV ulp=%llu | DIFF_FWD_VS_U4 ulp=%llu\n",
           (unsigned long long)dbl_ulp_dist(d_fwd, d_rev), (unsigned long long)dbl_ulp_dist(d_fwd, d_u4));

    bench_abba("unroll4_vs_forward", run_fwd, run_u4, 8);
    bench_abba("kahan_vs_forward",   run_fwd, run_kahan, 4);
    bench_abba("int64q32_vs_forward", run_fwd, run_int64, 8);
    printf("SINK=0x%016llx\n", (unsigned long long)g_sink);
    return 0;
}

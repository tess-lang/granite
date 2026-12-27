#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern int64_t ssa_sum_to_n(int64_t n);
extern int64_t ssa_fib(int64_t n);
extern int64_t ssa_pressure_20(int64_t a, int64_t b, int64_t c, int64_t d,
                               int64_t e, int64_t f, int64_t g, int64_t h);
extern int64_t ssa_sadd_ovf(int64_t a, int64_t b, uint8_t* out_ovf);
extern int64_t ssa_div_rem_bits(int64_t a, int64_t b, int64_t sh);
extern double ssa_float_math(double x, double y);
extern uint8_t ssa_fcmp_olt(double x, double y);
extern int64_t ssa_switch_tbl(int32_t k);
extern int64_t ssa_atomic_add_cas(int64_t* cell, int64_t delta, int64_t expect_cas, int64_t desired_cas);
extern int64_t ssa_tls_bump(int64_t delta);
extern int64_t ssa_call_indirect(int64_t (*fn)(int64_t, int64_t), int64_t x, int64_t y);
extern int64_t ssa_slot_mem_ops(int64_t seed);

typedef struct { double val; uint8_t unwound; } EhD;
typedef struct { int64_t a, b, c, d; } Big32;
typedef struct { uint32_t v; uint8_t flag; } EhW;

extern EhD ssa_ret_eh_d(double x, uint8_t flag);
extern double ssa_call_c_eh_d(double x);
extern Big32 ssa_big32_roundtrip(Big32 x, int64_t k);
extern EhW ssa_eh_w_roundtrip(EhW x);
extern int32_t ssa_simd_f32x4_ops(const float* a, const float* b, float* out, float scale);
extern int32_t ssa_simd_i32x4_ops(const int32_t* a, const int32_t* b, int32_t* out, int32_t k);

EhD c_make_eh_d(double x) {
    EhD r;
    r.val = x + 3.5;
    r.unwound = 1;
    return r;
}

Big32 c_big32_scale(Big32 x, int64_t k) {
    Big32 r = { x.a * k, x.b * k, x.c * k, x.d * k };
    return r;
}

int64_t c_helper(int64_t x) {
    return x * 3 + 7;
}

static int64_t c_mul_add(int64_t x, int64_t y) {
    return x * y + 11;
}

int main(void) {
    /* Loop with block parameters */
    assert(ssa_sum_to_n(0) == 0);
    assert(ssa_sum_to_n(10) == 45);
    assert(ssa_sum_to_n(100) == 4950);

    /* Recursive calls + stack alignment + callee-saved preservation */
    assert(ssa_fib(0) == 0);
    assert(ssa_fib(1) == 1);
    assert(ssa_fib(10) == 55);
    assert(ssa_fib(15) == 610);

    /* 8 args (2 on stack) + 20 live values spilled across c_helper() call */
    /* Sum of (a+1..a+20) + (a+b+c+d+e+f+g+h) + c_helper(a) */
    int64_t p_res = ssa_pressure_20(1, 2, 3, 4, 5, 6, 7, 8);
    int64_t p_want = (20 * 1 + 210) + (1 + 2 + 3 + 4 + 5 + 6 + 7 + 8) + c_helper(1);
    assert(p_res == p_want);

    /* Hardware overflow-flag sadd_ovf */
    uint8_t ovf = 99;
    int64_t s1 = ssa_sadd_ovf(10, 25, &ovf);
    assert(s1 == 35 && ovf == 0);
    int64_t s2 = ssa_sadd_ovf(INT64_MAX, 1, &ovf);
    assert(s2 == INT64_MIN && ovf == 1);

    /* Signed div/rem, shifts, clz/ctz/popcnt */
    /* (-100 / 7) = -14, (-100 % 7) = -2, (-14 << 2) = -56, popcnt(0xF0F) = 8 */
    int64_t q = -100 / 7;
    int64_t r = -100 % 7;
    int64_t dr = ssa_div_rem_bits(-100, 7, 2);
    assert(dr == (q + r + (int64_t)((uint64_t)q << 2) + 8));

    /* Floating-point math & NaN-aware fcmp */
    double fm = ssa_float_math(9.0, 4.0);
    /* sqrt(9.0) * 4.0 + (9.0 - 4.0) / 2.0 = 3*4 + 2.5 = 14.5 */
    assert(fabs(fm - 14.5) < 1e-9);
    assert(ssa_fcmp_olt(1.5, 2.5) == 1);
    assert(ssa_fcmp_olt(2.5, 1.5) == 0);
    assert(ssa_fcmp_olt(NAN, 1.0) == 0);
    assert(ssa_fcmp_olt(1.0, NAN) == 0);

    /* PIC-safe br_table jump table */
    assert(ssa_switch_tbl(0) == 100);
    assert(ssa_switch_tbl(1) == 200);
    assert(ssa_switch_tbl(2) == 300);
    assert(ssa_switch_tbl(3) == 400);
    assert(ssa_switch_tbl(4) == -1);
    assert(ssa_switch_tbl(-5) == -1);

    /* Atomics: lock xadd + lock cmpxchg */
    int64_t cell = 10;
    int64_t old_cas = ssa_atomic_add_cas(&cell, 5, 15, 42);
    assert(old_cas == 15);
    assert(cell == 42);

    /* Thread-local storage (.tdata) */
    assert(ssa_tls_bump(10) == 110);
    assert(ssa_tls_bump(5) == 115);

    /* Indirect call */
    assert(ssa_call_indirect(c_mul_add, 6, 7) == 53);

    /* Stack slot load/store/memcpy/memfill */
    assert(ssa_slot_mem_ops(0x2A) == (0x2A + 0x2A + 0x2A + 0x2A));

    /* C-ABI aggregate interop: mixed (sse,int) 16B EhD, 32B sret Big32, 8B EhW */
    EhD ehd = ssa_ret_eh_d(4.25, 1);
    assert(fabs(ehd.val - 8.5) < 1e-9 && ehd.unwound == 1);
    assert(fabs(ssa_call_c_eh_d(10.0) - 14.5) < 1e-9);

    Big32 b_in = { 2, 3, 5, 7 };
    Big32 b_out = ssa_big32_roundtrip(b_in, 4);
    assert(b_out.a == 8 && b_out.b == 12 && b_out.c == 20 && b_out.d == 29);

    EhW ehw_in = { 32u, 1u };
    EhW ehw_out = ssa_eh_w_roundtrip(ehw_in);
    assert(ehw_out.v == 42u && ehw_out.flag == 1u);

    /* 128-bit SIMD f32x4 ops: saxpy across call, deterministic vfmin/vfmax (NaN + signed zero), vfcmp/vbitselect/vbitmask */
    float fa[4] = { -0.0f, 5.0f, NAN, -3.0f };
    float fb[4] = { +0.0f, 2.0f, 7.0f, 4.0f };
    float fout[16];
    int32_t fbm = ssa_simd_f32x4_ops(fa, fb, fout, 2.0f);
    assert(fout[0] == 0.0f && fabs(fout[1] - 12.0f) < 1e-6f && isnan(fout[2]) && fabs(fout[3] - (-2.0f)) < 1e-6f);
    /* vfmin: lane 0 = -0.0f, lane 1 = 2.0f, lane 2 = 7.0f (non-NaN wins), lane 3 = -3.0f */
    uint32_t bmin0 = 0, bmax0 = 0;
    memcpy(&bmin0, &fout[4], 4);
    memcpy(&bmax0, &fout[8], 4);
    assert(bmin0 == 0x80000000u && fout[5] == 2.0f && fout[6] == 7.0f && fout[7] == -3.0f);
    /* vfmax: lane 0 = +0.0f, lane 1 = 5.0f, lane 2 = 7.0f, lane 3 = 4.0f */
    assert(bmax0 == 0x00000000u && fout[9] == 5.0f && fout[10] == 7.0f && fout[11] == 4.0f);
    /* vfcmp olt: only lane 3 (-3.0 < 4.0) is true => bitmask 0x8 */
    assert(fbm == 8);
    assert(fout[12] == 0.0f && fout[13] == 2.0f && fout[14] == 7.0f && fout[15] == -3.0f);

    /* 128-bit SIMD i32x4 ops */
    int32_t ia[4] = { 10, -5, 3, 100 };
    int32_t ib[4] = { 4, 2, -7, 100 };
    int32_t iout[16];
    int32_t ibm = ssa_simd_i32x4_ops(ia, ib, iout, 3);
    /* v1 = (a*3 + b) - abs(-b): [30+4-4=30, -15+2-2=-15, 9-7-7=-5, 300+100-100=300] */
    assert(iout[0] == 30 && iout[1] == -15 && iout[2] == -5 && iout[3] == 300);
    assert(iout[4] == 4 && iout[5] == -5 && iout[6] == -7 && iout[7] == 100);
    assert(iout[8] == 10 && iout[9] == 2 && iout[10] == 3 && iout[11] == 100);
    /* sgt: lanes 0 (10>4) and 2 (3>-7) => bitmask 0x5 */
    assert(ibm == 5);
    /* lane 0 replaced by lane 2 of vsel (which is vsmax[2] = 3) */
    assert(iout[12] == 3 && iout[14] == 3);

    printf("X86_64_ELF_EXEC_OK\n");
    return 0;
}

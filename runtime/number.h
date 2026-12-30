// The types of WebAssembly, and its instructions on numbers and on the memory,
// each by its own name: `i64.add` is `i64_add`.
//
// For GCC and clang, in what both have. An argument of a macro here is always
// an expression without effects: see src/translate.tsugi.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;
typedef float f32;
typedef double f64;

#define LIKELY(x) __builtin_expect(!!(x), 1)
#define NEVER __attribute__((noreturn, noinline, cold))
#define APART __attribute__((noinline))

// What WebAssembly calls a trap: the program ends, with the status that
// wasmtime gives one.
NEVER static void trap(const char *what) {
  fflush(stdout);
  fprintf(stderr, "tsugi-native: %s\n", what);
  exit(134);
}

#define INTEGERS(N, U, S, BITS)                                                \
  static inline U N##_div_s(U a, U b) {                                        \
    if (!b) trap("division by zero");                                          \
    if (b == (U)-1) {                                                          \
      if (a == (U)1 << (BITS - 1)) trap("integer overflow");                   \
      return -a;                                                               \
    }                                                                          \
    return (U)((S)a / (S)b);                                                   \
  }                                                                            \
  static inline U N##_div_u(U a, U b) {                                        \
    if (!b) trap("division by zero");                                          \
    return a / b;                                                              \
  }                                                                            \
  static inline U N##_rem_s(U a, U b) {                                        \
    if (!b) trap("division by zero");                                          \
    return b == (U)-1 ? 0 : (U)((S)a % (S)b);                                  \
  }                                                                            \
  static inline U N##_rem_u(U a, U b) {                                        \
    if (!b) trap("division by zero");                                          \
    return a % b;                                                              \
  }                                                                            \
  static inline U N##_rotl(U a, U b) {                                         \
    b &= BITS - 1;                                                             \
    return a << b | a >> (-b & (BITS - 1));                                    \
  }                                                                            \
  static inline U N##_rotr(U a, U b) {                                         \
    b &= BITS - 1;                                                             \
    return a >> b | a << (-b & (BITS - 1));                                    \
  }

INTEGERS(i32, u32, i32, 32)
INTEGERS(i64, u64, i64, 64)

#define i32_eqz(a) ((u32)((a) == 0))
#define i32_eq(a, b) ((u32)((a) == (b)))
#define i32_ne(a, b) ((u32)((a) != (b)))
#define i32_lt_s(a, b) ((u32)((i32)(a) < (i32)(b)))
#define i32_lt_u(a, b) ((u32)((a) < (b)))
#define i32_gt_s(a, b) ((u32)((i32)(a) > (i32)(b)))
#define i32_gt_u(a, b) ((u32)((a) > (b)))
#define i32_le_s(a, b) ((u32)((i32)(a) <= (i32)(b)))
#define i32_le_u(a, b) ((u32)((a) <= (b)))
#define i32_ge_s(a, b) ((u32)((i32)(a) >= (i32)(b)))
#define i32_ge_u(a, b) ((u32)((a) >= (b)))
#define i64_eqz(a) ((u32)((a) == 0))
#define i64_eq(a, b) ((u32)((a) == (b)))
#define i64_ne(a, b) ((u32)((a) != (b)))
#define i64_lt_s(a, b) ((u32)((i64)(a) < (i64)(b)))
#define i64_lt_u(a, b) ((u32)((a) < (b)))
#define i64_gt_s(a, b) ((u32)((i64)(a) > (i64)(b)))
#define i64_gt_u(a, b) ((u32)((a) > (b)))
#define i64_le_s(a, b) ((u32)((i64)(a) <= (i64)(b)))
#define i64_le_u(a, b) ((u32)((a) <= (b)))
#define i64_ge_s(a, b) ((u32)((i64)(a) >= (i64)(b)))
#define i64_ge_u(a, b) ((u32)((a) >= (b)))
#define f32_eq(a, b) ((u32)((a) == (b)))
#define f32_ne(a, b) ((u32)((a) != (b)))
#define f32_lt(a, b) ((u32)((a) < (b)))
#define f32_gt(a, b) ((u32)((a) > (b)))
#define f32_le(a, b) ((u32)((a) <= (b)))
#define f32_ge(a, b) ((u32)((a) >= (b)))
#define f64_eq f32_eq
#define f64_ne f32_ne
#define f64_lt f32_lt
#define f64_gt f32_gt
#define f64_le f32_le
#define f64_ge f32_ge

#define i32_add(a, b) ((u32)((a) + (b)))
#define i32_sub(a, b) ((u32)((a) - (b)))
#define i32_mul(a, b) ((u32)((a) * (b)))
#define i32_and(a, b) ((u32)((a) & (b)))
#define i32_or(a, b) ((u32)((a) | (b)))
#define i32_xor(a, b) ((u32)((a) ^ (b)))
#define i32_shl(a, b) ((u32)((a) << ((b) & 31)))
#define i32_shr_s(a, b) ((u32)((i32)(a) >> ((b) & 31)))
#define i32_shr_u(a, b) ((u32)((a) >> ((b) & 31)))
#define i64_add(a, b) ((u64)((a) + (b)))
#define i64_sub(a, b) ((u64)((a) - (b)))
#define i64_mul(a, b) ((u64)((a) * (b)))
#define i64_and(a, b) ((u64)((a) & (b)))
#define i64_or(a, b) ((u64)((a) | (b)))
#define i64_xor(a, b) ((u64)((a) ^ (b)))
#define i64_shl(a, b) ((u64)((a) << ((b) & 63)))
#define i64_shr_s(a, b) ((u64)((i64)(a) >> ((b) & 63)))
#define i64_shr_u(a, b) ((u64)((a) >> ((b) & 63)))

static inline u32 i32_clz(u32 a) { return a ? (u32)__builtin_clz(a) : 32; }
static inline u32 i32_ctz(u32 a) { return a ? (u32)__builtin_ctz(a) : 32; }
static inline u32 i32_popcnt(u32 a) { return (u32)__builtin_popcount(a); }
static inline u64 i64_clz(u64 a) { return a ? (u64)__builtin_clzll(a) : 64; }
static inline u64 i64_ctz(u64 a) { return a ? (u64)__builtin_ctzll(a) : 64; }
static inline u64 i64_popcnt(u64 a) { return (u64)__builtin_popcountll(a); }

#define f32_abs(a) fabsf(a)
#define f32_neg(a) (-(a))
#define f32_ceil(a) ceilf(a)
#define f32_floor(a) floorf(a)
#define f32_trunc(a) truncf(a)
#define f32_nearest(a) rintf(a)
#define f32_sqrt(a) sqrtf(a)
#define f32_copysign(a, b) copysignf(a, b)
#define f64_abs(a) fabs(a)
#define f64_neg(a) (-(a))
#define f64_ceil(a) ceil(a)
#define f64_floor(a) floor(a)
#define f64_trunc(a) trunc(a)
#define f64_nearest(a) rint(a)
#define f64_sqrt(a) sqrt(a)
#define f64_copysign(a, b) copysign(a, b)
#define f32_add(a, b) ((f32)((a) + (b)))
#define f32_sub(a, b) ((f32)((a) - (b)))
#define f32_mul(a, b) ((f32)((a) * (b)))
#define f32_div(a, b) ((f32)((a) / (b)))
#define f64_add(a, b) ((f64)((a) + (b)))
#define f64_sub(a, b) ((f64)((a) - (b)))
#define f64_mul(a, b) ((f64)((a) * (b)))
#define f64_div(a, b) ((f64)((a) / (b)))

// C's `fmin` gives the number where one of the two is a NaN, and may take
// either zero for the lesser.
#define FLOATS(F)                                                              \
  static inline F F##_min(F a, F b) {                                          \
    if (a != a || b != b) return a + b;                                        \
    if (a == b) return signbit(a) ? a : b;                                     \
    return a < b ? a : b;                                                      \
  }                                                                            \
  static inline F F##_max(F a, F b) {                                          \
    if (a != a || b != b) return a + b;                                        \
    if (a == b) return signbit(a) ? b : a;                                     \
    return a > b ? a : b;                                                      \
  }

FLOATS(f32)
FLOATS(f64)

#define i32_wrap_i64(a) ((u32)(a))
#define i64_extend_i32_s(a) ((u64)(i64)(i32)(a))
#define i64_extend_i32_u(a) ((u64)(a))
#define f32_convert_i32_s(a) ((f32)(i32)(a))
#define f32_convert_i32_u(a) ((f32)(a))
#define f32_convert_i64_s(a) ((f32)(i64)(a))
#define f32_convert_i64_u(a) ((f32)(a))
#define f32_demote_f64(a) ((f32)(a))
#define f64_convert_i32_s(a) ((f64)(i32)(a))
#define f64_convert_i32_u(a) ((f64)(a))
#define f64_convert_i64_s(a) ((f64)(i64)(a))
#define f64_convert_i64_u(a) ((f64)(a))
#define f64_promote_f32(a) ((f64)(a))

static inline u32 i32_reinterpret_f32(f32 a) {
  u32 r;
  memcpy(&r, &a, 4);
  return r;
}
static inline u64 i64_reinterpret_f64(f64 a) {
  u64 r;
  memcpy(&r, &a, 8);
  return r;
}
static inline f32 f32_reinterpret_i32(u32 a) {
  f32 r;
  memcpy(&r, &a, 4);
  return r;
}
static inline f64 f64_reinterpret_i64(u64 a) {
  f64 r;
  memcpy(&r, &a, 8);
  return r;
}

// Every `f32` is an `f64`, so one function does for both. What is a NaN is
// not within anything.
#define TRUNCATES(TO, U, SIGN, S, WITHIN)                                      \
  static inline U TO##_trunc_f64_##SIGN(f64 a) {                               \
    if (!(WITHIN)) trap("a float that no integer is");                         \
    return (U)(S)a;                                                            \
  }                                                                            \
  static inline U TO##_trunc_f32_##SIGN(f32 a) {                               \
    return TO##_trunc_f64_##SIGN(a);                                           \
  }

TRUNCATES(i32, u32, s, i32, a > -2147483649.0 && a < 2147483648.0)
TRUNCATES(i32, u32, u, u32, a > -1.0 && a < 4294967296.0)
TRUNCATES(i64, u64, s, i64, a >= -0x1p63 && a < 0x1p63)
TRUNCATES(i64, u64, u, u64, a > -1.0 && a < 0x1p64)

// The linear memory. All 4 GiB that an address can reach are set aside, and
// the pages past its end may not be touched: see start.h.
static u8 *memory;

#define LOADS(NAME, GIVES, HELD, SIGNED)                                       \
  static inline GIVES NAME(u64 at) {                                           \
    HELD x;                                                                    \
    memcpy(&x, memory + at, sizeof x);                                         \
    return (GIVES)(SIGNED)x;                                                   \
  }
#define STORES(NAME, TAKES, HELD)                                              \
  static inline void NAME(u64 at, TAKES v) {                                   \
    HELD x = (HELD)v;                                                          \
    memcpy(memory + at, &x, sizeof x);                                         \
  }

LOADS(i32_load, u32, u32, u32)
LOADS(i64_load, u64, u64, u64)
LOADS(f32_load, f32, f32, f32)
LOADS(f64_load, f64, f64, f64)
LOADS(i32_load8_s, u32, i8, i32)
LOADS(i32_load8_u, u32, u8, u32)
LOADS(i32_load16_s, u32, i16, i32)
LOADS(i32_load16_u, u32, u16, u32)
LOADS(i64_load8_s, u64, i8, i64)
LOADS(i64_load8_u, u64, u8, u64)
LOADS(i64_load16_s, u64, i16, i64)
LOADS(i64_load16_u, u64, u16, u64)
LOADS(i64_load32_s, u64, i32, i64)
LOADS(i64_load32_u, u64, u32, u64)
STORES(i32_store, u32, u32)
STORES(i64_store, u64, u64)
STORES(f32_store, f32, f32)
STORES(f64_store, f64, f64)
STORES(i32_store8, u32, u8)
STORES(i32_store16, u32, u16)
STORES(i64_store8, u64, u8)
STORES(i64_store16, u64, u16)
STORES(i64_store32, u64, u32)

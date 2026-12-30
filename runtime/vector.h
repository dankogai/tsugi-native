// The vectors of 128 bits, by the vector types that GCC and clang share, and
// those of WebAssembly's instructions on them that tsugi uses.

#define LANES(T, N, TYPE) typedef TYPE T __attribute__((vector_size(16)))
LANES(U8x16, 16, u8);
LANES(U16x8, 8, u16);
LANES(U32x4, 4, u32);
LANES(U64x2, 2, u64);
LANES(I8x16, 16, i8);
LANES(I16x8, 8, i16);
LANES(I32x4, 4, i32);
LANES(I64x2, 2, i64);
LANES(F32x4, 4, f32);
LANES(F64x2, 2, f64);

// One of any shape is held as this.
typedef U64x2 v128;

LOADS(v128_load, v128, v128, v128)
STORES(v128_store, v128, v128)

#define v128_const(a, b) ((v128){a, b})
#define v128_not(a) ((v128)(~(a)))
#define v128_and(a, b) ((v128)((a) & (b)))
#define v128_andnot(a, b) ((v128)((a) & ~(b)))
#define v128_or(a, b) ((v128)((a) | (b)))
#define v128_xor(a, b) ((v128)((a) ^ (b)))

#define SHAPE(NAME, T, N, LANE, TAKES, GIVES, EXTRACT)                         \
  static inline v128 NAME##_splat(TAKES x) {                                   \
    T r;                                                                       \
    for (int i = 0; i < N; i++) r[i] = (LANE)x;                                \
    return (v128)r;                                                            \
  }                                                                            \
  static inline GIVES EXTRACT(v128 a, int i) { return (GIVES)((T)a)[i]; }      \
  static inline v128 NAME##_replace_lane(v128 a, int i, TAKES x) {             \
    T r = (T)a;                                                                \
    r[i] = (LANE)x;                                                            \
    return (v128)r;                                                            \
  }                                                                            \
  static inline v128 NAME##_eq(v128 a, v128 b) { return (v128)((T)a == (T)b); }

SHAPE(i8x16, I8x16, 16, i8, u32, u32, i8x16_extract_lane_s)
SHAPE(i16x8, I16x8, 8, i16, u32, u32, i16x8_extract_lane_s)
SHAPE(i32x4, I32x4, 4, i32, u32, u32, i32x4_extract_lane)
SHAPE(i64x2, I64x2, 2, i64, u64, u64, i64x2_extract_lane)
SHAPE(f32x4, F32x4, 4, f32, f32, f32, f32x4_extract_lane)
SHAPE(f64x2, F64x2, 2, f64, f64, f64, f64x2_extract_lane)

// What does not fit a lane wraps around, which C says of the unsigned alone.
#define WHOLES(NAME, U, S, N, BITS, LANE)                                      \
  static inline v128 NAME##_neg(v128 a) { return (v128)(-(U)a); }              \
  static inline v128 NAME##_add(v128 a, v128 b) {                              \
    return (v128)((U)a + (U)b);                                                \
  }                                                                            \
  static inline v128 NAME##_sub(v128 a, v128 b) {                              \
    return (v128)((U)a - (U)b);                                                \
  }                                                                            \
  static inline v128 NAME##_mul(v128 a, v128 b) {                              \
    return (v128)((U)a * (U)b);                                                \
  }                                                                            \
  static inline v128 NAME##_shl(v128 a, u32 b) {                               \
    return (v128)((U)a << (U)NAME##_splat((LANE)(b & (BITS - 1))));            \
  }                                                                            \
  static inline v128 NAME##_shr_s(v128 a, u32 b) {                             \
    return (v128)((S)a >> (S)NAME##_splat((LANE)(b & (BITS - 1))));            \
  }                                                                            \
  static inline u32 NAME##_all_true(v128 a) {                                  \
    u32 all = 1;                                                               \
    for (int i = 0; i < N; i++) all &= ((U)a)[i] != 0;                         \
    return all;                                                                \
  }

WHOLES(i8x16, U8x16, I8x16, 16, 8, u32)
WHOLES(i16x8, U16x8, I16x8, 8, 16, u32)
WHOLES(i32x4, U32x4, I32x4, 4, 32, u32)
WHOLES(i64x2, U64x2, I64x2, 2, 64, u64)

#define REALS(NAME, T)                                                         \
  static inline v128 NAME##_neg(v128 a) { return (v128)(-(T)a); }              \
  static inline v128 NAME##_ne(v128 a, v128 b) { return (v128)((T)a != (T)b); }\
  static inline v128 NAME##_add(v128 a, v128 b) { return (v128)((T)a + (T)b); }\
  static inline v128 NAME##_sub(v128 a, v128 b) { return (v128)((T)a - (T)b); }\
  static inline v128 NAME##_mul(v128 a, v128 b) { return (v128)((T)a * (T)b); }\
  static inline v128 NAME##_div(v128 a, v128 b) { return (v128)((T)a / (T)b); }

REALS(f32x4, F32x4)
REALS(f64x2, F64x2)

#define i8x16_shuffle(a, b, ...)                                               \
  ((v128)__builtin_shufflevector((U8x16)(a), (U8x16)(b), __VA_ARGS__))

// Two vectors as one of lanes half as wide, each the nearest that fits.
#define NARROWS(NAME, FROM, TO, N, LANE, LEAST, MOST)                          \
  static inline v128 NAME(v128 a, v128 b) {                                    \
    TO r;                                                                      \
    for (int i = 0; i < 2 * N; i++) {                                          \
      i32 x = i < N ? ((FROM)a)[i] : ((FROM)b)[i - N];                         \
      r[i] = (LANE)(x < LEAST ? LEAST : x > MOST ? MOST : x);                  \
    }                                                                          \
    return (v128)r;                                                            \
  }

NARROWS(i8x16_narrow_i16x8_s, I16x8, I8x16, 8, i8, -128, 127)
NARROWS(i16x8_narrow_i32x4_s, I32x4, I16x8, 4, i16, -32768, 32767)

// The products of half of the lanes, each in one twice as wide.
#define PRODUCTS(NAME, FROM, TO, N, LANE, FIRST)                               \
  static inline v128 NAME(v128 a, v128 b) {                                    \
    TO r;                                                                      \
    for (int i = 0; i < N; i++) {                                              \
      r[i] = (LANE)((LANE)((FROM)a)[FIRST + i] * (LANE)((FROM)b)[FIRST + i]);  \
    }                                                                          \
    return (v128)r;                                                            \
  }

PRODUCTS(i16x8_extmul_low_i8x16_s, I8x16, I16x8, 8, i16, 0)
PRODUCTS(i16x8_extmul_high_i8x16_s, I8x16, I16x8, 8, i16, 8)
PRODUCTS(i32x4_extmul_low_i16x8_s, I16x8, I32x4, 4, i32, 0)
PRODUCTS(i32x4_extmul_high_i16x8_s, I16x8, I32x4, 4, i32, 4)
PRODUCTS(i64x2_extmul_low_i32x4_s, I32x4, I64x2, 2, i64, 0)
PRODUCTS(i64x2_extmul_high_i32x4_s, I32x4, I64x2, 2, i64, 2)

static inline v128 i64x2_extend_low_i32x4_s(v128 a) {
  return (v128)(I64x2){((I32x4)a)[0], ((I32x4)a)[1]};
}
static inline v128 i64x2_extend_high_i32x4_s(v128 a) {
  return (v128)(I64x2){((I32x4)a)[2], ((I32x4)a)[3]};
}

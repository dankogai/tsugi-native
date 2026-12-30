// What golden tests would hardly meet: that the collector keeps an array of
// which the C compiler has left only the address where it ends.
//
// A program of its own, with types and globals as a translated one has them.

#include "before.h"

enum { NODE, BYTES, NODES };
static const u16 nodeRefs[] = {8};
static const Layout layouts[] = {
    {OBJECT, -1, 1, nodeRefs},
    {ARRAY, -1, 0, 0},
    {ARRAY_OF_REFS, -1, 0, 0},
};
static R global;
static R *const roots[] = {&global};
#define ROOTS 1
#define MEMORY_FIRST 0u
#define MEMORY_MOST 0u
#include "after.h"

static int failures;

// The address with every bit changed, which the collector knows nothing of, and
// back. The C compiler is not to see that the one is the other.
static inline u64 opaque(u64 n) {
  __asm__("" : "+r"(n));
  return n;
}
#define HIDDEN(p) opaque(~(u64)(p))
#define SHOWN(h) ((R)~opaque(h))

// Overwrites what earlier calls left on the stack and in the registers.
APART static u64 forget(u64 n) {
  volatile u64 room[512];
  for (int i = 0; i < 512; i++) room[i] = n;
  return room[n & 511];
}

APART static u64 makeBytes(u32 n) {
  R r = array(BYTES, n, 1);
  memset(ELEMENTS(u8, r), 7, n);
  return HIDDEN(r);
}

APART static u64 makeNodes(u32 n) {
  R r = arrayOfZeros(NODES, n, 8);
  for (u32 i = 0; i < n; i++) {
    R node = object(NODE, 16);
    *(R *)(node + 8) = 0;
    ELEMENT(R, r, i) = node;
  }
  return HIDDEN(r);
}

// Whether the last collection kept the object, which its marks still say.
APART static int marked(u64 hidden) {
  u64 from = (u64)(SHOWN(hidden) - heap.start);
  u32 k = (u32)(from >> PAGE_BITS);
  if (pages[k].state != CELLS) return pages[k].state == LARGE;
  return pages[k].marks[(from & (PAGE - 1)) / classes[pages[k].class].size];
}

APART static void collectHolding(u64 hidden, u64 at, int hold) {
  R volatile held = hold ? SHOWN(hidden) + at : 0;
  forget(0);
  collect();
  (void)held;
}

// Collects with nothing on the stack but the address `at` past the start, or
// with nothing at all, and says whether the array is there still.
APART static int kept(u64 hidden, u64 at, int hold) {
  collectHolding(hidden, at, hold);
  return marked(hidden);
}

static void expect(const char *what, u64 size, int is, int want) {
  if (is == want) return;
  failures++;
  printf("FAIL %s of %llu bytes: %s\n", what, (unsigned long long)size,
         is ? "it is kept" : "it is taken back");
}

APART static void inside(void) {
  // Those that fill their cells or pages to the end, and some that do not.
  static const u32 sizes[] = {16,   24,   32,    48,    512,   1024,
                              8192, 8200, 65536, 65600, 131072};
  for (u32 i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    u32 size = sizes[i];
    expect("bytes held by the start", size, kept(makeBytes(size - 8), 0, 1), 1);
    expect("bytes held by the end", size, kept(makeBytes(size - 8), size, 1),
           1);
    expect("bytes held by nothing", size, kept(makeBytes(size - 8), 0, 0), 0);
    u64 nodes = makeNodes((size - 8) / 8);
    expect("nodes held by the end", size, kept(nodes, size, 1), 1);
  }
}

int main(int argc, char **argv) {
  start(argc, argv, __builtin_frame_address(0));
  inside();
  if (failures) return 1;
  printf("the collector keeps what it must\n");
  return 0;
}

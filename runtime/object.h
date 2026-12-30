// Objects, the collector that takes back those out of reach, and exceptions.
//
// What is translated says before this which types there are, `layouts`, and
// which of its globals refer to objects, `roots`, ROOTS of them.
//
// The collector marks and sweeps, and moves nothing. It is told nothing of
// the stack and the registers: whatever there could be the address of an
// object, or of a place in one, keeps the object.

#include <setjmp.h>
#include <sys/mman.h>

// A cell of the heap begins with this. A cell that is free has 0 for its
// type.
typedef struct {
  u32 type;   // the number of its type, and 1 more
  u32 count;  // of an array, how many elements
} Head;

#define HEAD(r) ((Head *)(r))
// The elements of an array begin where the widest of them, a vector, may.
#define ELEMENTS(T, r) ((T *)((r) + (sizeof(T) > 8 ? 16 : 8)))
#define ELEMENT(T, r, i) (ELEMENTS(T, r)[i])

enum { PAGE_BITS = 16, PAGE = 1 << PAGE_BITS };
// 32 GiB of addresses, in pages of 64 KiB, that are used from the first on.
enum { PAGES = 1 << 19 };
// Cells are of 16 bytes and each multiple of that to 512, and then of 1, 2, 4
// and 8 KiB. What is larger has pages of its own.
enum { CLASSES = 37, LARGEST = 8192 };

// How many bytes are made from one collection to the next: STEP_TIMES as many
// as the last one kept, so that to mark those is little beside what the
// program does meanwhile. It is no less than STEP_LEAST, for a program that
// keeps little is the faster the more of it stays in the processor's cache,
// and no more than STEP_MOST. If TSUGI_GC_STEP in the environment says a
// number, it is that one. But it is never less than was kept, or a program that
// keeps much would do little but mark it.
#define STEP_LEAST (32ull << 20)
#define STEP_MOST (1ull << 30)
#define STEP_TIMES 6

enum { UNUSED, CELLS, LARGE, LARGE_REST };

static struct {
  u8 *start;       // where the pages are
  u32 end;         // how many have ever been used
  u32 unusedFrom;  // no page before this is unused
  u64 made;        // bytes, since the last collection
  u64 step;        // how many to make before the next
  u64 said;        // the same, if the environment says it, or 0
  u64 check;       // TSUGI_GC_CHECK of the environment, or 0: to collect at
                   // each so-manieth object made, and wipe all that is free
  u64 checked;     // how many were made since
  u64 kept;        // how many the last one kept
  u64 collections;
  u8 *stackStart;
} heap;

static struct {
  u8 state;
  u8 class;
  u8 swept;    // of cells: its free ones have been given out in this round
  u8 marked;   // of a large object
  u32 length;  // of a large object's first page, how many pages; of the rest,
               // which is the first
  u8 *marks;   // of cells: a byte for each
} pages[PAGES];

// The free cells of a class that are next in line, and where to look for more.
static struct {
  u8 *next, *end;
  u32 size;
  u32 part;        // 1 / size, in parts of 2 to the 32nd, and rounded up
  u32 page, cell;  // where the run of free cells ended
  u32 sweep;       // the pages before this one have been looked at
} classes[CLASSES];

static struct {
  u8 **items;
  u64 count, room;
} pending;

static inline u32 classOf(u64 size) {
  if (size <= 512) return (u32)((size + 15) / 16);
  return size <= 1024 ? 33 : size <= 2048 ? 34 : size <= 4096 ? 35 : 36;
}

static u64 nextStep(void) {
  u64 step = heap.said;
  if (!step) {
    step = heap.kept * STEP_TIMES;
    if (step < STEP_LEAST) step = STEP_LEAST;
    if (step > STEP_MOST) step = STEP_MOST;
  }
  return step > heap.kept ? step : heap.kept;
}

static void heapStart(void *stackStart) {
  heap.stackStart = stackStart;
  heap.start = mmap(0, (u64)PAGES << PAGE_BITS, PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
  if (heap.start == MAP_FAILED) trap("there is no room for the heap");
  char *said = getenv("TSUGI_GC_STEP");
  heap.said = said ? strtoull(said, 0, 10) : 0;
  heap.step = nextStep();
  char *check = getenv("TSUGI_GC_CHECK");
  heap.check = check ? strtoull(check, 0, 10) : 0;
  for (u32 i = 1; i <= 32; i++) classes[i].size = i * 16;
  for (u32 i = 33; i < CLASSES; i++) classes[i].size = 1024u << (i - 33);
  for (u32 i = 0; i < CLASSES; i++) {
    classes[i].page = PAGES;
    if (i) classes[i].part = (u32)(((1ull << 32) - 1) / classes[i].size + 1);
  }
  pending.room = 1 << 12;
  pending.items = malloc(pending.room * sizeof(u8 *));
}

// Marks the object that `p` is in, if it is in one. It does not look at the
// object, which is most likely not in the processor's cache, but asks for it to
// be there by the time that its turn comes.
static inline void mark(u8 *p) {
  u64 from = (u64)(p - heap.start);
  if (from >= (u64)heap.end << PAGE_BITS) return;
  u32 k = (u32)(from >> PAGE_BITS);
  if (pages[k].state == LARGE_REST) k = pages[k].length;
  u8 *object = heap.start + ((u64)k << PAGE_BITS);
  if (pages[k].state == LARGE) {
    if (pages[k].marked) return;
    pages[k].marked = 1;
    heap.kept += (u64)pages[k].length << PAGE_BITS;
  } else if (pages[k].state == CELLS) {
    u32 size = classes[pages[k].class].size;
    // The same as to divide by the size, and it is exact below a page.
    u32 i = (u32)((from & (PAGE - 1)) * classes[pages[k].class].part >> 32);
    if (i >= PAGE / size || pages[k].marks[i]) return;
    object += (u64)i * size;
    pages[k].marks[i] = 1;
    heap.kept += size;
  } else {
    return;
  }
  if (pending.count == pending.room) {
    pending.room *= 2;
    pending.items = realloc(pending.items, pending.room * sizeof(u8 *));
    if (!pending.items) trap("out of memory");
  }
  __builtin_prefetch(object);
  pending.items[pending.count++] = object;
}

static void markWithin(u8 *object) {
  // A cell that is free has nothing in it, though something may look like the
  // address of it.
  if (!HEAD(object)->type) return;
  const Layout *layout = &layouts[HEAD(object)->type - 1];
  if (layout->kind == OBJECT) {
    for (u32 i = 0; i < layout->count; i++) {
      mark(*(R *)(object + layout->refs[i]));
    }
  } else if (layout->kind == ARRAY_OF_REFS) {
    R *elements = ELEMENTS(R, object);
    for (u32 i = 0, n = HEAD(object)->count; i < n; i++) mark(elements[i]);
  }
}

// Each that is pending waits for some others to go before it, while the
// processor fetches it.
static void markPending(void) {
  enum { AHEAD = 16 };
  u8 *next[AHEAD] = {0};
  for (u32 i = 0, none = 0; none < AHEAD; i = (i + 1) % AHEAD) {
    u8 *object = next[i];
    next[i] = 0;
    if (object) markWithin(object);
    if (pending.count) {
      next[i] = pending.items[--pending.count];
      __builtin_prefetch(next[i]);
      none = 0;
    } else {
      none++;
    }
  }
}

// Marks the array that ends where `p` is, if one does. A loop over an array may
// be made to count by the address of the next element, which is past the end
// after the last one, and that may be all that is left of where the array is.
// It is so for an array alone: what is in an object is at a place that is
// known.
//
// Further off than that no address is taken for an array's. It would be of no
// use: after a call, which is when something may have been taken back, each use
// of an array begins with its count, and so with where the array itself is.
static inline void markEnding(u8 *p) {
  u64 from = (u64)(p - heap.start);
  if ((from & 15) || !from || from > (u64)heap.end << PAGE_BITS) return;
  u32 k = (u32)((from - 1) >> PAGE_BITS);
  if (pages[k].state == LARGE_REST) k = pages[k].length;
  u8 *object = heap.start + ((u64)k << PAGE_BITS);
  if (pages[k].state == LARGE) {
    if (from & (PAGE - 1)) return;
  } else if (pages[k].state == CELLS) {
    u32 size = classes[pages[k].class].size;
    u32 at = (u32)((from - 1) & (PAGE - 1)) + 1;
    if (at % size) return;
    object += at - size;
  } else {
    return;
  }
  u32 type = HEAD(object)->type;
  if (type && layouts[type - 1].kind >= ARRAY) mark(object);
}

// From here on up are the frames of all that was called, with the registers
// that `collect` put in its own.
APART __attribute__((no_sanitize("address"))) static void markStack(void) {
  u8 *from = (u8 *)((uintptr_t)__builtin_frame_address(0) & ~(uintptr_t)7);
  for (u8 *p = from; p < heap.stackStart; p += 8) {
    mark(*(R *)p);
    markEnding(*(R *)p);
  }
  markPending();
}

static R raised;

// To find what was taken back while it was in use: that is nonsense from now
// on, and not only when something else is made there.
static void wipe(void) {
  for (u32 k = 0; k < heap.end; k++) {
    u8 *page = heap.start + ((u64)k << PAGE_BITS);
    if (pages[k].state == UNUSED) memset(page, 0xDB, PAGE);
    if (pages[k].state != CELLS) continue;
    u32 size = classes[pages[k].class].size;
    for (u32 i = 0; i < PAGE / size; i++) {
      if (pages[k].marks[i]) continue;
      memset(page + (u64)i * size, 0xDB, size);
      HEAD(page + (u64)i * size)->type = 0;
    }
  }
}

APART static void collect(void) {
  __builtin_unwind_init();
  heap.collections++;
  heap.kept = 0;
  for (u32 k = 0; k < heap.end; k++) {
    if (pages[k].state == CELLS) {
      memset(pages[k].marks, 0, PAGE / classes[pages[k].class].size);
    }
    pages[k].marked = pages[k].swept = 0;
  }
  markStack();
  mark(raised);
  for (u32 i = 0; i < ROOTS; i++) mark(*roots[i]);
  markPending();
  for (u32 k = 0; k < heap.end; k++) {
    if (pages[k].state != LARGE || pages[k].marked) continue;
    u32 n = pages[k].length;
    // The system may have the memory back.
    madvise(heap.start + ((u64)k << PAGE_BITS), (u64)n << PAGE_BITS,
            MADV_FREE);
    for (u32 i = 0; i < n; i++) pages[k + i].state = UNUSED;
  }
  if (heap.check) wipe();
  for (u32 i = 0; i < CLASSES; i++) {
    classes[i].next = classes[i].end = 0;
    classes[i].sweep = 0;
    classes[i].page = PAGES;
  }
  heap.made = heap.unusedFrom = 0;
  heap.step = nextStep();
  // Not to return by a jump, or the registers might not have been kept.
  __asm__ volatile("");
}

// `n` unused pages in a row: the number of the first.
static u32 takePages(u32 n) {
  u32 run = 0;
  for (u32 k = heap.unusedFrom; k < heap.end; k++) {
    run = pages[k].state ? 0 : run + 1;
    if (run == n) {
      if (n == 1) heap.unusedFrom = k;
      return k - n + 1;
    }
  }
  // The last ones are unused already, and as many more as it takes are new.
  u32 first = heap.end - run;
  if ((u64)first + n > PAGES) trap("out of memory");
  heap.end = first + n;
  if (n == 1) heap.unusedFrom = first;
  return first;
}

static int mustCheck(void) {
  if (!heap.check || ++heap.checked < heap.check) return 0;
  heap.checked = 0;
  return 1;
}

// The next run of free cells of a class, whose first is given. To check, a run
// is of one, so that all that is made comes by here.
APART static R refill(u32 c) {
  if (heap.made >= heap.step || mustCheck()) collect();
  u32 size = classes[c].size, all = PAGE / size;
  for (;;) {
    u32 k = classes[c].page;
    if (k < PAGES) {
      u8 *marks = pages[k].marks;
      u32 i = classes[c].cell;
      while (i < all && marks[i]) i++;
      if (i < all) {
        u32 j = i;
        while (j < all && !marks[j] && !(heap.check && j > i)) j++;
        classes[c].cell = j;
        u8 *run = heap.start + ((u64)k << PAGE_BITS) + (u64)i * size;
        u64 length = (u64)(j - i) * size;
        memset(run, 0, length);
        heap.made += length;
        classes[c].next = run + size;
        classes[c].end = run + length;
        return run;
      }
    }
    u32 s = classes[c].sweep;
    while (s < heap.end &&
           !(pages[s].state == CELLS && pages[s].class == c && !pages[s].swept))
      s++;
    if (s == heap.end) {
      s = takePages(1);
      pages[s].state = CELLS;
      pages[s].class = (u8)c;
      free(pages[s].marks);
      pages[s].marks = calloc(all, 1);
      if (!pages[s].marks) trap("out of memory");
      // All its cells are the next run, and are cleared with that, but not to
      // check: then whatever the page was used for is not to look like types.
      u8 *page = heap.start + ((u64)s << PAGE_BITS);
      for (u32 i = 0; heap.check && i < all; i++) {
        HEAD(page + (u64)i * size)->type = 0;
      }
      classes[c].sweep = heap.end;
    } else {
      classes[c].sweep = s + 1;
    }
    pages[s].swept = 1;
    classes[c].page = s;
    classes[c].cell = 0;
  }
}

APART static R large(u64 size) {
  if (heap.made + size > heap.step || mustCheck()) collect();
  u64 n = (size + PAGE - 1) >> PAGE_BITS;
  if (n > PAGES) trap("out of memory");
  u32 k = takePages((u32)n);
  pages[k].state = LARGE;
  pages[k].length = (u32)n;
  pages[k].marked = 0;
  for (u32 i = 1; i < n; i++) {
    pages[k + i].state = LARGE_REST;
    pages[k + i].length = k;
  }
  heap.made += n << PAGE_BITS;
  return heap.start + ((u64)k << PAGE_BITS);
}

static inline R cell(u64 size) {
  if (size > LARGEST) return large(size);
  u32 c = classOf(size);
  R r = classes[c].next;
  if (LIKELY(r < classes[c].end)) {
    classes[c].next = r + classes[c].size;
    return r;
  }
  return refill(c);
}

// An object, whose fields are to be set before anything else is made.
static inline R object(u32 type, u32 size) {
  R r = cell(size);
  HEAD(r)->type = type + 1;
  return r;
}

// An array of `n` elements of `size` bytes, to be set likewise.
static inline R array(u32 type, u32 n, u32 size) {
  R r = cell((size > 8 ? 16 : 8) + (u64)n * size);
  HEAD(r)->type = type + 1;
  HEAD(r)->count = n;
  return r;
}

static inline R arrayOfZeros(u32 type, u32 n, u32 size) {
  R r = array(type, n, size);
  memset(r + (size > 8 ? 16 : 8), 0, (u64)n * size);
  return r;
}

static inline R arrayOfData(u32 type, u32 n, u32 size, const char *data,
                            u32 length, u32 from) {
  if ((u64)from + (u64)n * size > length) trap("past the end of data");
  R r = array(type, n, size);
  memcpy(r + (size > 8 ? 16 : 8), data + from, (u64)n * size);
  return r;
}

static inline void notNull(R r) {
  if (!LIKELY(r)) trap("null reference");
}
static inline void within(R r, u32 i) {
  if (!LIKELY(i < HEAD(r)->count)) trap("out of the bounds of an array");
}

static inline void arrayCopy(R to, u32 i, R from, u32 j, u32 n, u32 size) {
  if ((u64)i + n > HEAD(to)->count || (u64)j + n > HEAD(from)->count) {
    trap("out of the bounds of an array");
  }
  u32 skip = size > 8 ? 16 : 8;
  memmove(to + skip + (u64)i * size, from + skip + (u64)j * size,
          (u64)n * size);
}

// Whether `r`, which is not null, is of a type or of one that is a kind of it.
static inline u32 isKindOf(R r, i32 type) {
  for (i32 t = (i32)HEAD(r)->type - 1; t >= 0; t = layouts[t].parent) {
    if (t == type) return 1;
  }
  return 0;
}
// The same of a type that nothing else is a kind of.
#define isOf(r, t) ((u32)(HEAD(r)->type == (t) + 1))

// A `try_table`: where to go on when what is inside raises something.
typedef struct Try {
  jmp_buf at;
  struct Try *outer;
} Try;

static Try *innermost;

NEVER static void raise_(R what) {
  Try *t = innermost;
  if (!t) trap("an exception that nothing catches");
  innermost = t->outer;
  raised = what;
  _longjmp(t->at, 1);
}

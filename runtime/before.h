// What a translated program begins with: what its types are made of.

#include "number.h"
#include "vector.h"

// A reference: to an object, or to a function.
typedef unsigned char *R;

enum { FUNCTION, OBJECT, ARRAY, ARRAY_OF_REFS };

// What the collector knows of a type.
typedef struct {
  u8 kind;
  i32 parent;       // the type that this is a kind of, or -1
  u32 count;        // of an object, how many of its fields refer to another
  const u16 *refs;  // and where in it they are
} Layout;

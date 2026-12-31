// The calls of WASI, preview 1, that tsugi's programs make, by those of POSIX,
// and the memory that they hand over in. The addresses are the program's own
// and are not looked at first: one past the end of the memory is a fault.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

// All that an address of 32 bits and what is read at it can reach.
#define MEMORY_SPACE ((4ull << 30) + 65536)

static u32 memoryPages;

static void memoryStart(void) {
  memory = mmap(0, MEMORY_SPACE, PROT_NONE,
                MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
  if (memory == MAP_FAILED ||
      mprotect(memory, (u64)MEMORY_FIRST << 16, PROT_READ | PROT_WRITE)) {
    trap("there is no room for the memory");
  }
  memoryPages = MEMORY_FIRST;
}

static inline u32 memory_size(void) { return memoryPages; }

// The pages there were before, or -1 if there cannot be so many more.
static inline u32 memory_grow(u32 more) {
  u32 before = memoryPages;
  u64 all = (u64)before + more;
  if (all > MEMORY_MOST ||
      (more && mprotect(memory + ((u64)before << 16), (u64)more << 16,
                        PROT_READ | PROT_WRITE))) {
    return ~0u;
  }
  memoryPages = (u32)all;
  return before;
}

static inline void memory_copy(u32 to, u32 from, u32 n) {
  memmove(memory + to, memory + from, n);
}
static inline void memory_fill(u32 to, u32 with, u32 n) {
  memset(memory + to, (int)with, n);
}

// WASI's numbers for what goes wrong.
static u32 failed(void) {
  switch (errno) {
  case EACCES: return 2;
  case EAGAIN: return 6;
  case EBADF: return 8;
  case EBUSY: return 10;
  case EDQUOT: return 19;
  case EEXIST: return 20;
  case EFAULT: return 21;
  case EFBIG: return 22;
  case EINTR: return 27;
  case EINVAL: return 28;
  case EIO: return 29;
  case EISDIR: return 31;
  case ELOOP: return 32;
  case EMFILE: return 33;
  case ENAMETOOLONG: return 37;
  case ENFILE: return 41;
  case ENODEV: return 43;
  case ENOENT: return 44;
  case ENOMEM: return 48;
  case ENOSPC: return 51;
  case ENOSYS: return 52;
  case ENOTDIR: return 54;
  case ENOTEMPTY: return 55;
  case ENOTSUP: return 58;
  case ENXIO: return 60;
  case EPERM: return 63;
  case EPIPE: return 64;
  case EROFS: return 69;
  case ESPIPE: return 70;
  case ETXTBSY: return 74;
  case EXDEV: return 75;
  default: return 29;
  }
}

// The directories that a program is let into, as `tsugi run` gives them: this
// one, `/`, and each of those above it by the way up. They have the numbers
// from 3 on. A file that is opened has the system's number and FILES more.
enum { FILES = 1000, DIRECTORIES = 256 };

static struct {
  int argc;
  char **argv;
  u32 directories;
  char *names[DIRECTORIES];
} program;

extern char **environ;

static void wasiStart(int argc, char **argv) {
  program.argc = argc;
  program.argv = argv;
  program.names[0] = ".";
  program.names[1] = "/";
  program.directories = 2;
  static char here[4096], up[3 * DIRECTORIES];
  if (!getcwd(here, sizeof here)) return;
  u32 length = 0;
  for (char *p = here; *p && p[1] && program.directories < DIRECTORIES; p++) {
    if (*p != '/') continue;
    memcpy(up + length, length ? "/.." : "..", length ? 3 : 2);
    length += length ? 3 : 2;
    char *name = malloc(length + 1);
    if (!name) return;
    memcpy(name, up, length);
    name[length] = 0;
    program.names[program.directories++] = name;
  }
}

static inline int fileOf(u32 fd) {
  return fd < 3 ? (int)fd : fd >= FILES ? (int)(fd - FILES) : -1;
}

static inline const char *directoryOf(u32 fd) {
  return fd >= 3 && fd - 3 < program.directories ? program.names[fd - 3] : 0;
}

// The `n` bytes at `path`, from the directory `fd`, as a path of the system's.
static u32 pathOf(u32 fd, u32 path, u32 n, char *out, u64 room) {
  const char *directory = directoryOf(fd);
  if (!directory) return 8;
  u64 m = strlen(directory);
  if (m + n + 2 > room) return 37;
  if (memchr(memory + path, 0, n)) return 28;
  memcpy(out, directory, m);
  if (out[m - 1] != '/') out[m++] = '/';
  memcpy(out + m, memory + path, n);
  out[m + n] = 0;
  return 0;
}

typedef ssize_t Moves(int, const struct iovec *, int);

// The pieces at `list`, `n` of them, each an address and a length.
static u32 pieces(struct iovec *out, u32 list, u32 n) {
  for (u32 i = 0; i < n; i++) {
    out[i].iov_base = memory + i32_load((u64)list + 8 * i);
    out[i].iov_len = i32_load((u64)list + 8 * i + 4);
  }
  return n;
}

enum { PIECES = 16 };

#define MOVES(NAME, PARAMS, CALL)                                              \
  static inline u32 NAME PARAMS {                                              \
    struct iovec list[PIECES];                                                 \
    int file = fileOf(fd);                                                     \
    if (file < 0) return 8;                                                    \
    int count = (int)pieces(list, from, n < PIECES ? n : PIECES);              \
    ssize_t k;                                                                 \
    do k = CALL;                                                               \
    while (k < 0 && errno == EINTR);                                           \
    if (k < 0) return failed();                                                \
    i32_store(moved, (u32)k);                                                  \
    return 0;                                                                  \
  }

MOVES(wasi_fd_write, (u32 fd, u32 from, u32 n, u32 moved),
      writev(file, list, count))
MOVES(wasi_fd_read, (u32 fd, u32 from, u32 n, u32 moved),
      readv(file, list, count))
MOVES(wasi_fd_pwrite, (u32 fd, u32 from, u32 n, u64 at, u32 moved),
      pwrite(file, list[0].iov_base, count ? list[0].iov_len : 0, (off_t)at))
MOVES(wasi_fd_pread, (u32 fd, u32 from, u32 n, u64 at, u32 moved),
      pread(file, list[0].iov_base, count ? list[0].iov_len : 0, (off_t)at))

// The directory that is being listed, and the entry of it that was read last,
// or 0 at its end, which is its `at`th. A program lists one at a time; if it
// goes back and forth between two, each is read from its start again.
static struct {
  int file;
  DIR *open;
  struct dirent *entry;
  u64 at;
} listed;

static void listNone(void) {
  if (listed.open) closedir(listed.open);
  listed.open = 0;
}

static u32 listFailed(void) {
  u32 why = failed();
  listNone();
  return why;
}

static inline u32 wasi_fd_close(u32 fd) {
  int file = fileOf(fd);
  if (file < 0) return 8;
  if (listed.open && listed.file == file) listNone();
  return close(file) ? failed() : 0;
}

static u32 typeOf(mode_t mode) {
  if (S_ISBLK(mode)) return 1;
  if (S_ISCHR(mode)) return 2;
  if (S_ISDIR(mode)) return 3;
  if (S_ISREG(mode)) return 4;
  if (S_ISSOCK(mode)) return 6;
  if (S_ISLNK(mode)) return 7;
  return 0;
}

static inline u32 wasi_fd_fdstat_get(u32 fd, u32 into) {
  struct stat s;
  int file = fileOf(fd);
  if (file < 0) return 8;
  if (fstat(file, &s)) return failed();
  memset(memory + into, 0, 24);
  memory[into] = (u8)typeOf(s.st_mode);
  return 0;
}

// Apple has names of its own for the times to the nanosecond.
#ifdef __APPLE__
#define TIME_OF(S, WHICH) timeOf((S).st_##WHICH##timespec)
#else
#define TIME_OF(S, WHICH) timeOf((S).st_##WHICH##tim)
#endif

static inline u64 timeOf(struct timespec t) {
  return (u64)t.tv_sec * 1000000000 + (u64)t.tv_nsec;
}

static u32 tell(const struct stat *s, u32 into) {
  memset(memory + into, 0, 64);
  i64_store(into, (u64)s->st_dev);
  i64_store((u64)into + 8, (u64)s->st_ino);
  memory[into + 16] = (u8)typeOf(s->st_mode);
  i64_store((u64)into + 24, (u64)s->st_nlink);
  i64_store((u64)into + 32, (u64)s->st_size);
  i64_store((u64)into + 40, TIME_OF(*s, a));
  i64_store((u64)into + 48, TIME_OF(*s, m));
  i64_store((u64)into + 56, TIME_OF(*s, c));
  return 0;
}

static inline u32 wasi_fd_filestat_get(u32 fd, u32 into) {
  struct stat s;
  int file = fileOf(fd);
  if (file < 0) return 8;
  return fstat(file, &s) ? failed() : tell(&s, into);
}

static inline u32 wasi_fd_prestat_get(u32 fd, u32 into) {
  const char *name = directoryOf(fd);
  if (!name) return 8;
  i32_store(into, 0);
  i32_store((u64)into + 4, (u32)strlen(name));
  return 0;
}

static inline u32 wasi_fd_prestat_dir_name(u32 fd, u32 into, u32 n) {
  const char *name = directoryOf(fd);
  if (!name) return 8;
  if (strlen(name) > n) return 37;
  memcpy(memory + into, name, strlen(name));
  return 0;
}

static inline u32 wasi_path_open(u32 fd, u32 follow, u32 path, u32 n, u32 how,
                                 u64 rights, u64 inherited, u32 flags,
                                 u32 into) {
  char name[4096];
  u32 wrong = pathOf(fd, path, n, name, sizeof name);
  if (wrong) return wrong;
  (void)inherited;
  (void)flags;
  int reads = (rights >> 1) & 1, writes = (rights >> 6) & 1;
  int way = writes ? reads ? O_RDWR : O_WRONLY : O_RDONLY;
  if (how & 1) way |= O_CREAT;
  if (how & 2) way |= O_DIRECTORY;
  if (how & 4) way |= O_EXCL;
  if (how & 8) way |= O_TRUNC;
  if (!(follow & 1)) way |= O_NOFOLLOW;
  int file = open(name, way | O_CLOEXEC, 0666);
  if (file < 0) return failed();
  i32_store(into, (u32)file + FILES);
  return 0;
}

static inline u32 wasi_path_create_directory(u32 fd, u32 path, u32 n) {
  char name[4096];
  u32 wrong = pathOf(fd, path, n, name, sizeof name);
  if (wrong) return wrong;
  return mkdir(name, 0777) ? failed() : 0;
}

static inline u32 wasi_path_filestat_get(u32 fd, u32 follow, u32 path, u32 n,
                                         u32 into) {
  char name[4096];
  struct stat s;
  u32 wrong = pathOf(fd, path, n, name, sizeof name);
  if (wrong) return wrong;
  return (follow & 1 ? stat(name, &s) : lstat(name, &s)) ? failed()
                                                         : tell(&s, into);
}

// Of a directory, macOS would say no more than that it is not permitted.
static inline u32 wasi_path_unlink_file(u32 fd, u32 path, u32 n) {
  char name[4096];
  struct stat s;
  u32 wrong = pathOf(fd, path, n, name, sizeof name);
  if (wrong) return wrong;
  if (!lstat(name, &s) && S_ISDIR(s.st_mode)) return 31;
  return unlink(name) ? failed() : 0;
}

static inline u32 wasi_path_remove_directory(u32 fd, u32 path, u32 n) {
  char name[4096];
  u32 wrong = pathOf(fd, path, n, name, sizeof name);
  if (wrong) return wrong;
  return rmdir(name) ? failed() : 0;
}

static u32 typeOfEntry(u8 type) {
  switch (type) {
  case DT_BLK: return 1;
  case DT_CHR: return 2;
  case DT_DIR: return 3;
  case DT_REG: return 4;
  case DT_SOCK: return 6;
  case DT_LNK: return 7;
  default: return 0;
  }
}

// Writes the entries from the `from`th on: 24 bytes of each, the number of the
// next among them, and its name. What there is no room for is cut off, and is
// to be asked for again. Where there was room left, that was all.
static inline u32 wasi_fd_readdir(u32 fd, u32 into, u32 room, u64 from,
                                  u32 used) {
  int file = fileOf(fd);
  if (file < 0) return 8;
  if (!listed.open || listed.file != file || from < listed.at) {
    listNone();
    int mine = fcntl(file, F_DUPFD_CLOEXEC, 0);
    if (mine < 0) return failed();
    listed.open = fdopendir(mine);
    if (!listed.open) {
      u32 wrong = failed();
      close(mine);
      return wrong;
    }
    rewinddir(listed.open);
    listed.file = file;
    listed.at = 0;
    errno = 0;
    listed.entry = readdir(listed.open);
    if (!listed.entry && errno) return listFailed();
  }
  u32 at = 0;
  while (listed.entry && at < room) {
    if (listed.at >= from) {
      u8 head[24] = {0};
      u64 next = listed.at + 1, inode = listed.entry->d_ino;
      u32 length = (u32)strlen(listed.entry->d_name), left = room - at;
      memcpy(head, &next, 8);
      memcpy(head + 8, &inode, 8);
      memcpy(head + 16, &length, 4);
      head[20] = (u8)typeOfEntry(listed.entry->d_type);
      memcpy(memory + into + at, head, left < 24 ? left : 24);
      if (left < 24 + length) {
        if (left > 24) {
          memcpy(memory + into + at + 24, listed.entry->d_name, left - 24);
        }
        at = room;
        break;
      }
      memcpy(memory + into + at + 24, listed.entry->d_name, length);
      at += 24 + length;
    }
    errno = 0;
    listed.entry = readdir(listed.open);
    if (!listed.entry && errno) return listFailed();
    listed.at++;
  }
  i32_store(used, at);
  return 0;
}

NEVER static void wasi_proc_exit(u32 status) { exit((int)status); }

// How many texts there are in `list`, and what they take with a 0 after each.
static u32 textsSize(char **list, u32 count, u32 size) {
  u32 n = 0, all = 0;
  for (; list[n]; n++) all += (u32)strlen(list[n]) + 1;
  i32_store(count, n);
  i32_store(size, all);
  return 0;
}

static u32 textsGet(char **list, u32 places, u32 into) {
  for (u32 n = 0; list[n]; n++) {
    u32 size = (u32)strlen(list[n]) + 1;
    i32_store((u64)places + 4 * n, into);
    memcpy(memory + into, list[n], size);
    into += size;
  }
  return 0;
}

static inline u32 wasi_args_sizes_get(u32 count, u32 size) {
  return textsSize(program.argv, count, size);
}
static inline u32 wasi_args_get(u32 places, u32 into) {
  return textsGet(program.argv, places, into);
}
static inline u32 wasi_environ_sizes_get(u32 count, u32 size) {
  return textsSize(environ, count, size);
}
static inline u32 wasi_environ_get(u32 places, u32 into) {
  return textsGet(environ, places, into);
}

static inline u32 wasi_random_get(u32 into, u32 n) {
  // The system gives no more than 256 at once.
  for (u32 i = 0; i < n; i += 256) {
    if (getentropy(memory + into + i, n - i < 256 ? n - i : 256)) {
      return failed();
    }
  }
  return 0;
}

static u64 nanoseconds(u32 clock) {
  struct timespec t;
  clock_gettime(clock ? CLOCK_MONOTONIC : CLOCK_REALTIME, &t);
  return (u64)t.tv_sec * 1000000000 + (u64)t.tv_nsec;
}

static inline u32 wasi_clock_time_get(u32 clock, u64 precision, u32 into) {
  (void)precision;
  i64_store(into, nanoseconds(clock));
  return 0;
}

// Waits for one clock, which is all that tsugi asks.
static inline u32 wasi_poll_oneoff(u32 from, u32 into, u32 n, u32 count) {
  if (n != 1 || memory[from + 8] != 0) return 58;
  u32 clock = i32_load((u64)from + 16);
  u64 time = i64_load((u64)from + 24);
  if (i32_load16_u((u64)from + 40) & 1) {
    u64 now = nanoseconds(clock);
    time = time > now ? time - now : 0;
  }
  struct timespec t = {.tv_sec = (time_t)(time / 1000000000),
                       .tv_nsec = (long)(time % 1000000000)};
  while (nanosleep(&t, &t) && errno == EINTR) {
  }
  u64 mine = i64_load(from);
  memset(memory + into, 0, 32);
  i64_store(into, mine);
  i32_store(count, 1);
  return 0;
}

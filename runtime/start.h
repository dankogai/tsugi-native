// How a program starts, and what becomes of one that goes too deep or too far.

#include <signal.h>
#include <sys/resource.h>

static struct {
  u8 *low, *high;  // where the stack may reach to, and where it began
} stack;

static void say(const char *what) {
  if (write(2, what, strlen(what)) < 0) return;
}

// Below the stack is a page that may not be touched, and so are those of the
// memory past its end.
static void fault(int signal, siginfo_t *info, void *context) {
  (void)signal;
  (void)context;
  u8 *at = info->si_addr;
  if (at >= stack.low - (1 << 20) && at < stack.high) {
    say("tsugi-native: calls nest too deeply: "
        "does a function call itself without end?\n");
  } else if (at >= memory && at < memory + MEMORY_SPACE) {
    say("tsugi-native: out of the bounds of the memory\n");
  } else {
    say("tsugi-native: a fault, which is a mistake of tsugi-native's\n");
  }
  _exit(134);
}

static void start(int argc, char **argv, void *frame) {
  struct rlimit limit;
  u64 size = 8 << 20;
  if (!getrlimit(RLIMIT_STACK, &limit) && limit.rlim_cur != RLIM_INFINITY) {
    size = limit.rlim_cur;
  }
  stack.high = (u8 *)frame + 4096;
  stack.low = (u8 *)frame - size;
  // The stack is full when it is needed, so the handler has one of its own.
  static u8 own[1 << 16];
  stack_t other = {.ss_sp = own, .ss_size = sizeof own};
  sigaltstack(&other, 0);
  struct sigaction action;
  memset(&action, 0, sizeof action);
  action.sa_sigaction = fault;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigaction(SIGSEGV, &action, 0);
  sigaction(SIGBUS, &action, 0);
  // Writing to what nobody reads any more is an error like another.
  signal(SIGPIPE, SIG_IGN);

  memoryStart();
  heapStart((u8 *)frame + sizeof(void *));
  wasiStart(argc, argv);
}

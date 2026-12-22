
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#if !defined (__wasi__)
#include <signal.h>
#endif
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/ioctl.h>

#include "../rt/memory/types.h"
#include <rt/utils/gc.h>

void _yrt_init_runtime (int isDebug);
_yrt_slice_t _yrt_create_args_slice (int len, char ** argv);
int _yrt_run_unittests_impl (_yrt_slice_t);
void _yrt_register_unittest_impl (_yrt_slice_t name, void (*ptr) (_yrt_slice_t));

typedef struct { void * closure; uint8_t (*func) (void *, void **); } _yrt_param_gen_t;

void _yrt_register_parameterized_unittest_impl (_yrt_slice_t name,
                                                _yrt_param_gen_t (*provider) (),
                                                void (*ptr) (void *));

void _yrt_unittest_coverage_hit_call (void * caller, void * callee);
void _yrt_unittest_coverage_hit_enter (void * func);

// Build the collected, '\0'-terminated name slice a registration entry point is given.
static _yrt_slice_t test_name_slice (char * func) {
  _yrt_slice_t arr;
  arr.len = strlen (func) + 1;
  arr.data = _yrt_i_gc_alloc_atomic (arr.len);
  arr.blk_info = NULL;
  memcpy (arr.data, func, arr.len - 1);

  return arr;
}

void _yrt_register_unittest (char * func, void (*ptr) (_yrt_slice_t)) {
  _yrt_register_unittest_impl (test_name_slice (func), ptr);
}

// Register a parameterized __test: `provider` returns a generator yielding a pointer to each of
// its parameter sets, and `ptr` is called once per yielded pointer. `provider` runs from the
// launcher, not here: the runtime is not initialized yet (cf. _yrt_run_unittests).
void _yrt_register_parameterized_unittest (char * func,
                                           _yrt_param_gen_t (*provider) (),
                                           void (*ptr) (void *)) {
  _yrt_register_parameterized_unittest_impl (test_name_slice (func), provider, ptr);
}

// Resume the generator (closure, func) a provider returned once, storing the parameter set
// pointer it yields in `out`. Returns 0 once the generator is exhausted.
uint8_t _yrt_next_parameter_set (void * closure, uint8_t (*func) (void *, void **), void ** out) {
  return func (closure, out);
}

// The goals the interval test `test` reached on this thread, a hash table of their names and the
// order they were reached in, the first `taken` ones already read by the launcher.
typedef struct {
  const char ** slots;
  const char ** order;
  size_t cap;
  size_t len;
  size_t taken;
  uint64_t test;
  int active;
} goal_record_t;

static __thread goal_record_t goals = { 0 };

static void insert_goal_slot (const char * goal) {
  size_t i = (((uintptr_t) goal) * 0x9E3779B97F4A7C15ull >> 20) & (goals.cap - 1);
  while (goals.slots[i] != NULL) {
    if (goals.slots[i] == goal) return;
    i = (i + 1) & (goals.cap - 1);
  }

  goals.slots[i] = goal;
  if (goals.order[goals.len] != goal) goals.order[goals.len] = goal;
  goals.len += 1;
}

static void grow_goal_slots () {
  size_t len = goals.len;
  goals.cap = goals.cap == 0 ? 256 : goals.cap * 2;
  free (goals.slots);
  goals.slots = calloc (goals.cap, sizeof (char *));
  goals.order = realloc (goals.order, goals.cap * sizeof (char *));
  if (goals.slots == NULL || goals.order == NULL) abort ();

  goals.len = 0;
  for (size_t i = 0; i < len; i++) insert_goal_slot (goals.order[i]);
}

// Called before every goal a unittest build leaves to a run-time check, `goal` its name in static memory.
void _yrt_unittest_reach_goal (const char * goal) {
  if (!goals.active) return;
  if (goals.len * 2 >= goals.cap) grow_goal_slots ();
  insert_goal_slot (goal);
}

// Record the goals this thread reaches from now on for the test number `test`, never 0.
void _yrt_unittest_begin_goals (uint64_t test) {
  if (goals.test != test) {
    if (goals.cap != 0) memset (goals.slots, 0, goals.cap * sizeof (char *));
    goals.len = 0;
    goals.taken = 0;
    goals.test = test;
  }

  goals.active = 1;
}

void _yrt_unittest_end_goals () {
  goals.active = 0;
}

// The next goal of the current test not read yet, of length 0 when there is none.
_yrt_slice_t _yrt_unittest_next_goal () {
  _yrt_slice_t res = { 0 };
  if (goals.taken < goals.len) {
    res.data = (void *) goals.order[goals.taken++];
    res.len = strlen (res.data);
  }

  return res;
}

#if !defined (__wasi__)
static void terminate_on_signal (int sig) {
  signal (sig, SIG_DFL);
  raise (sig);
}

// Libraries a test initializes may take SIGINT and SIGTERM over while they are left at SIG_DFL
// (SDL turns them into a quit event nobody polls), leaving the run deaf to Ctrl+C. A handler doing
// what SIG_DFL does holds the slot; a signal the parent made ignored stays ignored.
static void keep_terminating_signals () {
  int sigs[] = { SIGINT, SIGTERM };
  for (size_t i = 0; i < sizeof (sigs) / sizeof (sigs[0]); i++) {
    struct sigaction old;
    if (sigaction (sigs[i], NULL, &old) != 0 || old.sa_handler != SIG_DFL) continue;

    struct sigaction sa;
    memset (&sa, 0, sizeof (sa));
    sa.sa_handler = &terminate_on_signal;
    sigemptyset (&sa.sa_mask);
    sigaction (sigs[i], &sa, NULL);
  }
}

#endif

int _yrt_run_unittests (int argc, char ** argv) {
  // The generated main of a unittest binary calls this entry point directly,
  // instead of _yrt_run_main[_debug], so the runtime is still uninitialized
  // here. Test binaries are always compiled with debug enabled, hence the
  // isDebug argument, which is what makes stack traces available in tests.
  _yrt_init_runtime (1);
#if !defined (__wasi__)
  keep_terminating_signals ();
#endif

  int ret = _yrt_run_unittests_impl (_yrt_create_args_slice (argc, argv));
  _yrt_nh_exit ();
  return ret;
}

// The number of columns of the terminal stdout is, 0 if it is not a terminal or WASI cannot tell
uint32_t _yrt_test_terminal_width () {
#if defined (__wasi__)
  return 0;
#else
  struct winsize w;
  if (ioctl (STDOUT_FILENO, TIOCGWINSZ, &w) != 0) return 0;

  return w.ws_col;
#endif
}

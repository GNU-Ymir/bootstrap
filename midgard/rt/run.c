#include <rt/run.h>

#include <rt/utils/_.h>
#include <rt/except/_.h>
#include <rt/except/panic.h>

#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <stdint.h>

#if !defined (__wasm__)
#  include <signal.h>
#endif


int __YRT_DEBUG__ = 0;
int __YRT_FORCE_DEBUG__ = 0;
int __YRT_TEST_CODE__ = 0;
_yrt_slice_t __MAIN_ARGS__;


void _yrt_exit (int i) {
    _yrt_nh_exit ();
    exit (i);
}

#if !defined (__wasm__)

// the seconds the trace of a segfault has to be printed in before the process aborts without it
#define _YRT_CRASH_TIMEOUT 5

static void _yrt_i_crash_timeout (int sig) {
    (void) sig;
    static const char msg [] = "\nthe stack trace could not be resolved in time\n";
    ssize_t r = write (2, msg, sizeof (msg) - 1);
    (void) r;
    signal (SIGABRT, SIG_DFL);
    abort ();
}

/**
 * Aborts on the first segfault with a stack trace; a segfault of another thread meanwhile waits
 * for that abort, one of the owner's while resolving the trace aborts without trace. The trace may
 * need a lock the faulty code held: the process aborts anyway once _YRT_CRASH_TIMEOUT has passed
 */
void _yrt_i_bt_sighandler(int sig
#ifdef __linux__
                   , struct sigcontext ctx
#endif
                   )
{
    static uintptr_t owner = 0;
    uintptr_t self = (uintptr_t) pthread_self ();
    uintptr_t expected = 0;
    if (__atomic_compare_exchange_n (&owner, &expected, self, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        signal (SIGALRM, &_yrt_i_crash_timeout);
        alarm (_YRT_CRASH_TIMEOUT);
        _yrt_nh_crash ();
        _yrt_i_exc_panic_seg_fault ();
    } else if (expected == self) {
        _yrt_exc_panic_no_trace ();
    } else {
        for (;;) pause ();
    }
}

void _yrt_i_install_handler () {
#ifdef _WIN32
    signal (SIGSEGV, &_yrt_i_bt_sighandler);
#else
    struct sigaction sa;

    sa.sa_handler = (void (*)(int))_yrt_i_bt_sighandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;

    sigaction(SIGSEGV, &sa, NULL); // On seg fault we throw an exception
#ifdef __APPLE__
    sigaction(SIGBUS, &sa, NULL); // macOS raises it on a write to a protected page
#endif
#endif

    // Writing on a pipe/socket whose reading end is closed must not kill the
    // process. Ignoring SIGPIPE makes write() fail with EPIPE instead, which is
    // what OPipe/socket writers already report as an IOError.
    signal (SIGPIPE, SIG_IGN);
}

#else

// WebAssembly has no signals: a fault traps, and the runtime running the module reports it
void _yrt_i_install_handler () {}

#endif

void _yrt_init_runtime (int isDebug) {
    __YRT_DEBUG__ = isDebug;

    _yrt_nh_register_thread (); // spawned threads register in _yrt_i_thread_create

    _yrt_i_atomic_init ();
    _yrt_i_install_handler ();
    _yrt_exc_init ();
}

void _yrt_force_debug (int act) {
    if (act == 0) __YRT_DEBUG__ = __YRT_FORCE_DEBUG__;
    else {
        __YRT_FORCE_DEBUG__ = __YRT_DEBUG__;
        __YRT_DEBUG__ = 1;
    }
}

_yrt_slice_t _yrt_create_args_slice (int len, char ** argv) {
    _yrt_slice_t arr;
    arr.data = _yrt_i_gc_alloc (sizeof (_yrt_slice_t) * len);
    arr.len = (size_t) len;
    arr.blk_info = NULL;

    for (int i = 0 ; i < len ; i++) {
        _yrt_slice_t inner;
        inner.data = argv[i];
        inner.len = strlen (argv [i]);
        inner.blk_info = NULL;
        ((_yrt_slice_t*) arr.data)[i] = inner;
    }

    __MAIN_ARGS__ = arr;    
    return arr;
}

_yrt_slice_t _yrt_get_main_args () {
    return __MAIN_ARGS__;
}

int _yrt_i_get_test_code () {
    return __YRT_TEST_CODE__;
}

void _yrt_i_set_test_code (int i) {
    __YRT_TEST_CODE__ = i;
}

int _yrt_run_main_debug (int argc, char ** argv, int(* y_main)(_yrt_slice_t)) {
    _yrt_init_runtime (1);

    int ret = y_main (_yrt_create_args_slice (argc, argv));
    _yrt_nh_exit ();
    return ret;
}

int _yrt_run_main (int argc, char ** argv, int(* y_main)(_yrt_slice_t)) {
    _yrt_init_runtime (0);

    int ret = y_main (_yrt_create_args_slice (argc, argv));
    _yrt_nh_exit ();
    return ret;
}

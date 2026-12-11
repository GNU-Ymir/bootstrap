#ifndef _GNU_SOURCE
#  define _GNU_SOURCE // pthread_getattr_np, dl_iterate_phdr
#endif

#include <rt/nidhogg/shim.h>

#include <errno.h>
#include <link.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <ucontext.h>

#if defined (__x86_64__)
#  include <cpuid.h>
#endif

// SIGPWR is the one Boehm used, so nothing linked with the runtime expects to own it
#define _YRT_NH_SIGNAL SIGPWR

uint8_t _yrt_nh_marking = 0;
uint64_t _yrt_i_nh_globals = 0;

// the state of the calling thread in the collector, 0 until it is registered
static __thread uint64_t __NH_SELF__ = 0;

// 1 while the calling thread runs a store through the barrier or an assist, and when a handshake
// waits for it to be done to park it. Only the thread and its signal handler read them
static __thread uint8_t __NH_BUSY__ = 0;
static __thread uint8_t __NH_DEFERRED__ = 0;

// the TLS modules of the shared objects, (module id, size of its block) pairs, rebuilt with the
// data segments at every cycle, before the stacks are scanned
#define _YRT_NH_TLS_MODS 256
static uint64_t __NH_TLS_MODS__ [2 * _YRT_NH_TLS_MODS];
static uint64_t __NH_TLS_NMODS__ = 0;

static pthread_key_t __NH_THREAD_KEY__;
static pthread_once_t __NH_THREAD_KEY_ONCE__ = PTHREAD_ONCE_INIT;

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ==================================          ATOMICS          =======================================
 * ====================================================================================================
 * ====================================================================================================
 */

uint8_t _yrt_i_nh_load8 (uint8_t * p) {
    return __atomic_load_n (p, __ATOMIC_ACQUIRE);
}

void _yrt_i_nh_store8 (uint8_t * p, uint8_t v) {
    __atomic_store_n (p, v, __ATOMIC_RELEASE);
}

uint8_t _yrt_i_nh_xchg8 (uint8_t * p, uint8_t v) {
    return __atomic_exchange_n (p, v, __ATOMIC_ACQ_REL);
}

uint32_t _yrt_i_nh_load32 (uint32_t * p) {
    return __atomic_load_n (p, __ATOMIC_ACQUIRE);
}

void _yrt_i_nh_store32 (uint32_t * p, uint32_t v) {
    __atomic_store_n (p, v, __ATOMIC_RELEASE);
}

uint32_t _yrt_i_nh_add32 (uint32_t * p, uint32_t v) {
    return __atomic_add_fetch (p, v, __ATOMIC_ACQ_REL);
}

uint64_t _yrt_i_nh_load64 (uint64_t * p) {
    return __atomic_load_n (p, __ATOMIC_ACQUIRE);
}

void _yrt_i_nh_store64 (uint64_t * p, uint64_t v) {
    __atomic_store_n (p, v, __ATOMIC_RELEASE);
}

uint64_t _yrt_i_nh_add64 (uint64_t * p, uint64_t v) {
    return __atomic_add_fetch (p, v, __ATOMIC_ACQ_REL);
}

uint64_t _yrt_i_nh_sub64 (uint64_t * p, uint64_t v) {
    return __atomic_sub_fetch (p, v, __ATOMIC_ACQ_REL);
}

uint8_t _yrt_i_nh_cas64 (uint64_t * p, uint64_t expected, uint64_t desired) {
    return __atomic_compare_exchange_n (p, &expected, desired, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void _yrt_i_nh_fence (void) {
    __atomic_thread_fence (__ATOMIC_SEQ_CST);
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ===================================          LOCKS          ========================================
 * ====================================================================================================
 * ====================================================================================================
 */

void * _yrt_i_nh_mutex_new (void) {
    pthread_mutex_t * m = malloc (sizeof (pthread_mutex_t));
    pthread_mutex_init (m, NULL);
    return m;
}

void _yrt_i_nh_mutex_lock (void * m) {
    pthread_mutex_lock ((pthread_mutex_t*) m);
}

void _yrt_i_nh_mutex_unlock (void * m) {
    pthread_mutex_unlock ((pthread_mutex_t*) m);
}

void * _yrt_i_nh_cond_new (void) {
    pthread_condattr_t attr;
    pthread_condattr_init (&attr);
    pthread_condattr_setclock (&attr, CLOCK_MONOTONIC);

    pthread_cond_t * c = malloc (sizeof (pthread_cond_t));
    pthread_cond_init (c, &attr);
    pthread_condattr_destroy (&attr);
    return c;
}

void _yrt_i_nh_cond_wait (void * c, void * m) {
    pthread_cond_wait ((pthread_cond_t*) c, (pthread_mutex_t*) m);
}

void _yrt_i_nh_cond_timedwait (void * c, void * m, uint64_t ns) {
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);

    uint64_t at = (uint64_t) ts.tv_nsec + ns;
    ts.tv_sec += (time_t) (at / 1000000000ULL);
    ts.tv_nsec = (long) (at % 1000000000ULL);
    pthread_cond_timedwait ((pthread_cond_t*) c, (pthread_mutex_t*) m, &ts);
}

void _yrt_i_nh_cond_broadcast (void * c) {
    pthread_cond_broadcast ((pthread_cond_t*) c);
}

void _yrt_i_nh_futex_wait (uint32_t * p, uint32_t v) {
    syscall (SYS_futex, p, FUTEX_WAIT_PRIVATE, v, NULL, NULL, 0);
}

void _yrt_i_nh_futex_wake (uint32_t * p) {
    syscall (SYS_futex, p, FUTEX_WAKE_PRIVATE, INT_MAX, NULL, NULL, 0);
}

void _yrt_i_nh_sleep_ns (uint64_t ns) {
    struct timespec ts = { .tv_sec = (time_t) (ns / 1000000000ULL), .tv_nsec = (long) (ns % 1000000000ULL) };
    while (nanosleep (&ts, &ts) != 0 && errno == EINTR) {}
}

uint64_t _yrt_i_nh_now_ns (void) {
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000000ULL + (uint64_t) ts.tv_nsec;
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ==================================          THREADS          =======================================
 * ====================================================================================================
 * ====================================================================================================
 */

uint64_t _yrt_i_nh_get_self (void) {
    return __NH_SELF__;
}

void _yrt_i_nh_set_self (uint64_t state) {
    __NH_SELF__ = state;
}

void _yrt_i_nh_yield (void) {
    sched_yield ();
}

uint64_t _yrt_i_nh_thread_self (void) {
    return (uint64_t) pthread_self ();
}

// the highest address of the stack of the main thread, recorded by glibc at startup
extern void * __libc_stack_end;

void _yrt_i_nh_stack_bounds (uint64_t * lo, uint64_t * hi) {
    pthread_attr_t attr;
    void * addr = NULL;
    size_t size = 0;

    if (pthread_getattr_np (pthread_self (), &attr) == 0) {
        pthread_attr_getstack (&attr, &addr, &size);
        pthread_attr_destroy (&attr);
    }

    // the stack of the main thread is read from /proc/self/maps, which a sandbox may not mount
    if (size == 0 && getpid () == gettid ()) {
        addr = __builtin_frame_address (0);
        size = (char*) __libc_stack_end - (char*) addr;
    }

    if (size == 0) {
        static const char msg [] = "nidhogg: the bounds of the stack of a thread are unknown\n";
        _yrt_i_nh_fatal (msg, sizeof (msg) - 1);
    }

    *lo = (uint64_t) addr;
    *hi = (uint64_t) addr + (uint64_t) size;
}

// The block of the calling thread is the one the loader allocated for it, wherever the TLS variant
// of the target puts it relative to the thread pointer
static int _read_tls_phdr (struct dl_phdr_info * info, size_t size, void * data) {
    (void) size;
    uint64_t * bounds = (uint64_t*) data;

    // the main executable is the only object with an empty name, the TLS of a shared object is
    // allocated on demand by __tls_get_addr and is not part of the static block
    if (info-> dlpi_name != NULL && info-> dlpi_name [0] != '\0') return 0;
    if (info-> dlpi_tls_data == NULL) return 1;
    for (int i = 0 ; i < info-> dlpi_phnum ; i++) {
        const ElfW (Phdr) * ph = &info-> dlpi_phdr [i];
        if (ph-> p_type == PT_TLS) {
            bounds [0] = (uint64_t) info-> dlpi_tls_data;
            bounds [1] = bounds [0] + (uint64_t) ph-> p_memsz;
        }
    }

    return 1;
}

void _yrt_i_nh_tls_bounds (uint64_t * lo, uint64_t * hi) {
    uint64_t bounds [2] = { 0, 0 };
    dl_iterate_phdr (&_read_tls_phdr, bounds);
    *lo = bounds [0];
    *hi = bounds [1];
}

uint64_t _yrt_i_nh_thread_pointer (void) {
    return (uint64_t) __builtin_thread_pointer ();
}

// an entry of the dynamic thread vector glibc keeps for each thread, indexed by TLS module id
typedef union {
    size_t counter;
    struct { void * val; void * to_free; } pointer;
} _yrt_i_nh_dtv_t;

uint64_t _yrt_i_nh_dynamic_tls (uint64_t tp, uint64_t * ranges, uint64_t cap) {
#if defined (__GLIBC__) && defined (__x86_64__)
    if (tp == 0) return 0;

    // the vector is the second word of the thread control block, its length is in front of it
    _yrt_i_nh_dtv_t * dtv = *(_yrt_i_nh_dtv_t **) (tp + 8);
    if (dtv == NULL) return 0;

    uint64_t len = dtv [-1].counter, n = __atomic_load_n (&__NH_TLS_NMODS__, __ATOMIC_ACQUIRE), res = 0;
    for (uint64_t i = 0 ; i < n && res < cap ; i++) {
        uint64_t id = __NH_TLS_MODS__ [2 * i];
        if (id == 0 || id > len) continue;

        void * block = dtv [id].pointer.val;
        if (block == NULL || block == (void *) -1) continue; // not allocated in that thread yet

        ranges [2 * res] = (uint64_t) block;
        ranges [2 * res + 1] = (uint64_t) block + __NH_TLS_MODS__ [2 * i + 1];
        res += 1;
    }

    return res;
#else
    (void) tp;
    (void) ranges;
    (void) cap;
    return 0;
#endif
}

static void _thread_key_dtor (void * state) {
    _yrt_i_nh_thread_exit (state);
}

static void _create_thread_key (void) {
    pthread_key_create (&__NH_THREAD_KEY__, &_thread_key_dtor);
}

void _yrt_i_nh_set_thread_key (void * state) {
    pthread_once (&__NH_THREAD_KEY_ONCE__, &_create_thread_key);
    pthread_setspecific (__NH_THREAD_KEY__, state);
}

static void * _collector_main (void * data) {
    (void) data;
    pthread_setname_np (pthread_self (), "nidhogg");
    _yrt_i_nh_collector_main ();
    return NULL;
}

static void * _finalizer_main (void * data) {
    (void) data;
    pthread_setname_np (pthread_self (), "nidhogg-fin");
    _yrt_i_nh_finalizer_main ();
    return NULL;
}

void _yrt_i_nh_spawn (uint8_t which) {
    sigset_t blocked, old;
    sigemptyset (&blocked);
    sigaddset (&blocked, _YRT_NH_SIGNAL);

    // the new thread inherits the mask: the collector is never a target of the handshakes, and
    // the finalizer unblocks the signal once it registered itself
    pthread_sigmask (SIG_BLOCK, &blocked, &old);

    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init (&attr);
    pthread_attr_setdetachstate (&attr, PTHREAD_CREATE_DETACHED);
    pthread_create (&th, &attr, which == 0 ? &_collector_main : &_finalizer_main, NULL);
    pthread_attr_destroy (&attr);

    pthread_sigmask (SIG_SETMASK, &old, NULL);
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * =================================          HANDSHAKES          =====================================
 * ====================================================================================================
 * ====================================================================================================
 */

#if defined (__x86_64__) && defined (__linux__)

// the bytes of the red zone, below its stack pointer, that the interrupted code may use
#define _YRT_NH_RED_ZONE 128

// the XSAVE components a register of the interrupted code can be in, past the legacy region: the
// upper halves of the AVX registers, the opmask and AVX-512 registers, the APX general registers
static const uint32_t __NH_XCOMPS__ [] = { 2, 5, 6, 7, 19 };
#define _YRT_NH_NXCOMPS (sizeof (__NH_XCOMPS__) / sizeof (__NH_XCOMPS__ [0]))
static uint32_t __NH_XOFFSET__ [_YRT_NH_NXCOMPS];
static uint32_t __NH_XSIZE__ [_YRT_NH_NXCOMPS];

// where the kernel marks a signal frame holding an XSAVE area, in the reserved bytes of the legacy one
#define _YRT_NH_FP_SW_BYTES 464
#define _YRT_NH_FP_XSTATE_MAGIC1 0x46505853U

static void _read_xsave_layout (void) {
    for (uint64_t i = 0 ; i < _YRT_NH_NXCOMPS ; i++) {
        unsigned int a = 0, b = 0, c = 0, d = 0;
        if (__get_cpuid_count (0xD, __NH_XCOMPS__ [i], &a, &b, &c, &d)) {
            __NH_XSIZE__ [i] = a;
            __NH_XOFFSET__ [i] = b;
        }
    }
}

static uint64_t _append_words (uint64_t * regs, uint64_t n, uint64_t cap, const uint8_t * src, uint64_t size) {
    uint64_t words = size / sizeof (uint64_t);
    if (words > cap - n) words = cap - n;
    memcpy (regs + n, src, words * sizeof (uint64_t));
    return n + words;
}

uint64_t _yrt_i_nh_save_regs (uint64_t ctx, uint64_t * regs, uint64_t cap) {
    const ucontext_t * uc = (const ucontext_t *) ctx;
    uint64_t n = _append_words (regs, 0, cap, (const uint8_t *) uc-> uc_mcontext.gregs, sizeof (uc-> uc_mcontext.gregs));

    const uint8_t * fp = (const uint8_t *) uc-> uc_mcontext.fpregs;
    if (fp == NULL) return n;

    // a component whose bit is clear in the XSAVE header is in its initial state, zeros, and the
    // kernel may not have written its bytes in the frame
    uint64_t used = 3, size = 512;
    uint32_t magic;
    memcpy (&magic, fp + _YRT_NH_FP_SW_BYTES, sizeof (magic));
    if (magic == _YRT_NH_FP_XSTATE_MAGIC1) {
        uint64_t saved, header;
        uint32_t xsize;
        memcpy (&saved, fp + _YRT_NH_FP_SW_BYTES + 8, sizeof (saved));
        memcpy (&xsize, fp + _YRT_NH_FP_SW_BYTES + 16, sizeof (xsize));
        memcpy (&header, fp + 512, sizeof (header));
        used = saved & header;
        size = xsize;
    }

    // the x87/MMX registers, then the XMM ones, in the legacy region
    if (used & 1) n = _append_words (regs, n, cap, fp + 32, 128);
    if (used & 2) n = _append_words (regs, n, cap, fp + 160, 256);
    for (uint64_t i = 0 ; i < _YRT_NH_NXCOMPS ; i++) {
        uint64_t off = __NH_XOFFSET__ [i], len = __NH_XSIZE__ [i];
        if (((used >> __NH_XCOMPS__ [i]) & 1) && len != 0 && off + len <= size) {
            n = _append_words (regs, n, cap, fp + off, len);
        }
    }

    return n;
}

static void _handshake_handler (int sig, siginfo_t * info, void * uctx) {
    (void) sig;
    (void) info;

    int saved = errno;

    // the frame of the signal lies below the red zone of the interrupted code, and words the kernel
    // did not write in it are left from older frames: the registers are read from it instead
    uint64_t sp = (uint64_t) ((ucontext_t *) uctx)-> uc_mcontext.gregs [REG_RSP] - _YRT_NH_RED_ZONE;
    _yrt_i_nh_handshake (sp, (uint64_t) uctx);

    errno = saved;
}

#else

static void _read_xsave_layout (void) {}

uint64_t _yrt_i_nh_save_regs (uint64_t ctx, uint64_t * regs, uint64_t cap) {
    (void) ctx;
    (void) regs;
    (void) cap;
    return 0;
}

static void _handshake_handler (int sig, siginfo_t * info, void * uctx) {
    (void) sig;
    (void) info;
    (void) uctx;

    int saved = errno;

    // the registers of the interrupted code are in the signal frame, above this one on the stack
    volatile uint64_t marker = 0;
    _yrt_i_nh_handshake ((uint64_t) &marker, 0);

    errno = saved;
}

#endif

__attribute__ ((noinline)) void _yrt_i_nh_park (void) {
    // the callee saved registers, which may hold the pointers of the frames above, are pushed
    // in this frame
    __builtin_unwind_init ();
    volatile uint64_t marker = 0;
    _yrt_i_nh_handshake ((uint64_t) &marker, 0);
}

static inline __attribute__ ((always_inline)) void _nh_enter_busy (void) {
    __atomic_store_n (&__NH_BUSY__, 1, __ATOMIC_RELAXED);
    __atomic_signal_fence (__ATOMIC_SEQ_CST);
}

static __attribute__ ((noinline, cold)) void _nh_park_deferred (void) {
    __atomic_store_n (&__NH_DEFERRED__, 0, __ATOMIC_RELAXED);
    _yrt_i_nh_park ();
}

static inline __attribute__ ((always_inline)) uint8_t _nh_leave_busy (void) {
    __atomic_signal_fence (__ATOMIC_SEQ_CST);
    __atomic_store_n (&__NH_BUSY__, 0, __ATOMIC_RELAXED);
    __atomic_signal_fence (__ATOMIC_SEQ_CST);
    if (__builtin_expect (__atomic_load_n (&__NH_DEFERRED__, __ATOMIC_RELAXED), 0)) {
        _nh_park_deferred ();
        return 1;
    }

    return 0;
}

static inline __attribute__ ((always_inline)) uint8_t _nh_marking (void) {
    return __atomic_load_n (&_yrt_nh_marking, __ATOMIC_RELAXED);
}

void _yrt_i_nh_enter_busy (void) {
    _nh_enter_busy ();
}

uint8_t _yrt_i_nh_leave_busy (void) {
    return _nh_leave_busy ();
}

uint8_t _yrt_i_nh_defer (void) {
    if (!__atomic_load_n (&__NH_BUSY__, __ATOMIC_RELAXED)) return 0;
    __atomic_store_n (&__NH_DEFERRED__, 1, __ATOMIC_RELAXED);
    return 1;
}

// The stores through the barrier: the test of the flag, the shading and the store are made while
// the thread is busy, so that no handshake parks it between the test and the store
__attribute__ ((optimize ("O2"))) void _yrt_nh_store_ptr (void ** slot, void * val) {
    if (__builtin_expect (__NH_SELF__ == 0, 0)) {
        _yrt_i_nh_store_foreign ((uint64_t) slot, (uint64_t) &val, sizeof (void*));
        return;
    }

    _nh_enter_busy ();
    if (__builtin_expect (_nh_marking (), 0)) _yrt_i_nh_shade_pair ((uint64_t) *slot, (uint64_t) val);
    *slot = val;
    _nh_leave_busy ();
}

__attribute__ ((optimize ("O2"))) void _yrt_nh_store (void * dst, void * src, uint64_t size) {
    if (__builtin_expect (__NH_SELF__ == 0, 0)) {
        _yrt_i_nh_store_foreign ((uint64_t) dst, (uint64_t) src, size);
        return;
    }

    _nh_enter_busy ();
    if (__builtin_expect (_nh_marking (), 0)) _yrt_i_nh_shade_ranges ((uint64_t) dst, (uint64_t) src, size);
    memmove (dst, src, size);
    _nh_leave_busy ();
}

__attribute__ ((optimize ("O2"))) void _yrt_nh_clear (void * dst, uint64_t size) {
    if (__builtin_expect (__NH_SELF__ == 0, 0)) {
        _yrt_i_nh_store_foreign ((uint64_t) dst, 0, size);
        return;
    }

    _nh_enter_busy ();
    if (__builtin_expect (_nh_marking (), 0)) _yrt_i_nh_shade_ranges ((uint64_t) dst, 0, size);
    memset (dst, 0, size);
    _nh_leave_busy ();
}

void _yrt_i_nh_install_handshake (void) {
    _read_xsave_layout ();

    struct sigaction sa;
    memset (&sa, 0, sizeof (sa));
    sa.sa_sigaction = &_handshake_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset (&sa.sa_mask);
    sigaction (_YRT_NH_SIGNAL, &sa, NULL);
}

void _yrt_i_nh_unblock_handshake (void) {
    sigset_t set;
    sigemptyset (&set);
    sigaddset (&set, _YRT_NH_SIGNAL);
    pthread_sigmask (SIG_UNBLOCK, &set, NULL);
}

int _yrt_i_nh_signal (uint64_t thread) {
    return pthread_kill ((pthread_t) thread, _YRT_NH_SIGNAL);
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ===================================          ROOTS          ========================================
 * ====================================================================================================
 * ====================================================================================================
 */

static int _read_data_phdr (struct dl_phdr_info * info, size_t size, void * data) {
    (void) size;
    uint64_t * nmods = (uint64_t *) data;

    for (int i = 0 ; i < info-> dlpi_phnum ; i++) {
        const ElfW (Phdr) * ph = &info-> dlpi_phdr [i];
        if (ph-> p_type == PT_LOAD && (ph-> p_flags & PF_W)) {
            uint64_t lo = (uint64_t) (info-> dlpi_addr + ph-> p_vaddr);
            _yrt_i_nh_add_data_segment (lo, lo + (uint64_t) ph-> p_memsz);
        }

        // the block of the main executable is the static one, scanned with the stack of each thread
        int shared = info-> dlpi_name != NULL && info-> dlpi_name [0] != '\0';
        if (ph-> p_type == PT_TLS && shared && info-> dlpi_tls_modid != 0 && *nmods < _YRT_NH_TLS_MODS) {
            __NH_TLS_MODS__ [2 * *nmods] = (uint64_t) info-> dlpi_tls_modid;
            __NH_TLS_MODS__ [2 * *nmods + 1] = (uint64_t) ph-> p_memsz;
            *nmods += 1;
        }
    }

    return 0;
}

void _yrt_i_nh_data_segments (void) {
    uint64_t nmods = 0;
    dl_iterate_phdr (&_read_data_phdr, &nmods);
    __atomic_store_n (&__NH_TLS_NMODS__, nmods, __ATOMIC_RELEASE);
}

void _yrt_i_nh_call_finalizer (void * fn, void * obj) {
    ((void (*) (void*, void*)) fn) (obj, NULL);
}

void _yrt_i_nh_fatal (const char * msg, uint64_t len) {
    ssize_t r = write (2, msg, len);
    (void) r;
    abort ();
}

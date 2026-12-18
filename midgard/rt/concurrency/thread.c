#include <rt/concurrency/thread.h>

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <string.h>
#include <errno.h>

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef __linux__
#include <sys/syscall.h>
#endif

#ifdef __APPLE__
#include <sys/event.h>
#endif
#include <rt/utils/gc.h>
#include <rt/memory/capture.h>
#include <rt/except/panic.h>


_yrt_mutex_t __monitor_mutex__ = PTHREAD_MUTEX_INITIALIZER;
_yrt_mutex_t __global_atom__ = PTHREAD_MUTEX_INITIALIZER;

#ifdef _WIN32
void * _yrt_i_read_pipe (void * stream, unsigned long long size) {
    void * z;
    void ** x = &z;
    ReadFile (stream, x, size, NULL, NULL);
    return *x;
}

void _yrt_i_write_pipe (void* stream, void * data, unsigned long long size) {
    WriteFile (stream, &data, size, NULL, NULL);
}
#else
void * _yrt_i_read_pipe (int stream, unsigned long long size) {
    void * z;
    void ** x = &z;
    int r = read (stream, x, size);
    return *x;
}

void _yrt_i_write_pipe (int stream, void * data, unsigned long long size) {
    int r = write (stream, &data, size);
}
#endif


/**
 * What a spawned thread needs to know to get going. It is left in the frame of the thread that
 * spawns it rather than allocated: 'data' is usually a GC pointer, and the collector scans the
 * spawning thread's stack -- it would not scan a malloc'ed struct, and a collected one would
 * itself be unreachable during the hand-over. The spawning thread waits on 'copied' so that its
 * frame outlives the read.
 * */
typedef struct {
    void * (*call) (void*);
    void * data;
    void * capture;
    _yrt_sem_t copied;
} _yrt_thread_start_t;

static void _thread_cleanup (void * unused) {
    (void) unused;

    _yrt_i_capture_drop ();
}

static void * _thread_main (void * raw) {
    _yrt_thread_start_t * start = (_yrt_thread_start_t*) raw;
    void * (*call) (void*) = start-> call;
    void * data = start-> data;
    _yrt_i_capture_adopt (start-> capture);

    // the stack and the '@thread' globals of this thread are unreachable for the collector until
    // this call, so it has to come before any Ymir code runs; the collector forgets the thread
    // when it ends
    _yrt_nh_register_thread ();

    // 'start' belongs to the spawning thread's frame and must not be touched from here on
    _yrt_thread_sem_post (&start-> copied);

    void * result = NULL;

    // a cleanup handler rather than a plain call after 'call', so that the capture also goes away
    // when the thread is cancelled(see _yrt_i_thread_cancel) or exits early
    pthread_cleanup_push (&_thread_cleanup, NULL);
    result = call (data);
    pthread_cleanup_pop (1);

    return result;
}

void _yrt_i_thread_create (_yrt_thread_t * id, _yrt_attr_t* attr, void*(*call)(void*), void* data) {
#if defined (__wasm__)
    (void) id; (void) attr; (void) call; (void) data;
    _yrt_i_exc_terminate ("a WebAssembly program has a single thread", __FILE__, __FUNCTION__, __LINE__);
#endif

    _yrt_thread_start_t start;
    start.call = call;
    start.data = data;
    start.capture = _yrt_i_capture_retain ();
    _yrt_thread_sem_init (&start.copied, 0, 0);

    if (pthread_create (id, attr, &_thread_main, &start) == 0) {
        _yrt_thread_sem_wait (&start.copied);
    } else {
        _yrt_i_capture_release (start.capture);
    }

    _yrt_thread_sem_destroy (&start.copied);
}

void _yrt_i_thread_join (_yrt_thread_t p, void** retval) {
    (void) pthread_join (p, retval);
}

void _yrt_i_thread_detach (_yrt_thread_t p) {
    pthread_detach (p);
}

#if !defined (__wasm__)

void _yrt_i_thread_cancel (_yrt_thread_t p) {
    pthread_cancel (p);
}

void _yrt_i_thread_exit (_yrt_thread_t p) {
    pthread_exit ((void*) p);
}

#endif

void _yrt_thread_mutex_init (_yrt_mutex_t* lock, _yrt_mutexattr_t * data) {
    pthread_mutexattr_t attr, *ptr;
    if (data != NULL) {
        ptr = data;
    } else {
        pthread_mutexattr_init (&attr);
        ptr = &attr;
    }

    pthread_mutexattr_settype(ptr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init (lock, ptr);

    if (data == NULL) {
        pthread_mutexattr_destroy (&attr);
    }
}

void _yrt_thread_mutex_lock (_yrt_mutex_t* lock) {
    pthread_mutex_lock (lock);
}

void _yrt_thread_mutex_unlock (_yrt_mutex_t* lock) {
    pthread_mutex_unlock (lock);
}

#if defined (__APPLE__)

void _yrt_thread_barrier_init (_yrt_barrier_t * lock, uint32_t nb) {
    pthread_mutex_init (&lock-> mutex, NULL);
    pthread_cond_init (&lock-> cond, NULL);
    lock-> count = nb;
    lock-> waiting = 0;
    lock-> generation = 0;
}

void _yrt_thread_barrier_wait (_yrt_barrier_t * lock) {
    pthread_mutex_lock (&lock-> mutex);
    uint32_t generation = lock-> generation;
    lock-> waiting += 1;
    if (lock-> waiting >= lock-> count) {
        lock-> waiting = 0;
        lock-> generation += 1;
        pthread_cond_broadcast (&lock-> cond);
    } else {
        while (generation == lock-> generation) {
            pthread_cond_wait (&lock-> cond, &lock-> mutex);
        }
    }

    pthread_mutex_unlock (&lock-> mutex);
}

void _yrt_thread_barrier_destroy (_yrt_barrier_t * lock) {
    pthread_cond_destroy (&lock-> cond);
    pthread_mutex_destroy (&lock-> mutex);
}

#else

void _yrt_thread_barrier_init (_yrt_barrier_t * lock, uint32_t nb) {
    pthread_barrier_init (lock, NULL, nb);
}

void _yrt_thread_barrier_wait (_yrt_barrier_t * lock) {
    pthread_barrier_wait (lock);
}

void _yrt_thread_barrier_destroy (_yrt_barrier_t * lock) {
    pthread_barrier_destroy (lock);
}

#endif

void _yrt_thread_cond_init (_yrt_cond_t * cond, _yrt_condattr_t* data) {
    pthread_cond_init (cond, data);
}

void _yrt_thread_cond_wait (_yrt_cond_t * cond, _yrt_mutex_t* lock) {
    pthread_cond_wait (cond, lock);
}

void _yrt_thread_cond_signal (_yrt_cond_t* cond) {
    pthread_cond_signal (cond);
}

void _yrt_thread_cond_broadcast (_yrt_cond_t* cond) {
    pthread_cond_broadcast (cond);
}

#if defined (__APPLE__)

void _yrt_thread_sem_init (_yrt_sem_t * sem, int pshared, int value) {
    (void) pshared;
    pthread_mutex_init (&sem-> mutex, NULL);
    pthread_cond_init (&sem-> cond, NULL);
    sem-> value = value;
}

void _yrt_thread_sem_destroy (_yrt_sem_t * sem) {
    pthread_cond_destroy (&sem-> cond);
    pthread_mutex_destroy (&sem-> mutex);
}

void _yrt_thread_sem_wait (_yrt_sem_t * sem) {
    pthread_mutex_lock (&sem-> mutex);
    while (sem-> value <= 0) {
        pthread_cond_wait (&sem-> cond, &sem-> mutex);
    }

    sem-> value -= 1;
    pthread_mutex_unlock (&sem-> mutex);
}

/**
 * Wait for the semaphore until the time 'at' of the realtime clock
 * @returns: 0 iif it timed out
 * */
static uint8_t _yrt_i_sem_wait_until (_yrt_sem_t * sem, const struct timespec * at) {
    uint8_t res = 1;
    pthread_mutex_lock (&sem-> mutex);
    while (sem-> value <= 0) {
        if (pthread_cond_timedwait (&sem-> cond, &sem-> mutex, at) == ETIMEDOUT && sem-> value <= 0) {
            res = 0;
            break;
        }
    }

    if (res) sem-> value -= 1;
    pthread_mutex_unlock (&sem-> mutex);
    return res;
}

void _yrt_thread_sem_post (_yrt_sem_t * sem) {
    pthread_mutex_lock (&sem-> mutex);
    sem-> value += 1;
    pthread_cond_signal (&sem-> cond);
    pthread_mutex_unlock (&sem-> mutex);
}

int32_t _yrt_thread_sem_get (_yrt_sem_t * sem) {
    pthread_mutex_lock (&sem-> mutex);
    int32_t i = sem-> value;
    pthread_mutex_unlock (&sem-> mutex);
    return i;
}

#else

void _yrt_thread_sem_init (_yrt_sem_t * sem, int pshared, int value) {
    sem_init (sem, pshared, value);
}

void _yrt_thread_sem_destroy (_yrt_sem_t * sem) {
    sem_destroy (sem);
}

void _yrt_thread_sem_wait (_yrt_sem_t * sem) {
    sem_wait (sem);
}

/**
 * Wait for the semaphore until the time 'at' of the realtime clock
 * @returns: 0 iif it timed out
 * */
static uint8_t _yrt_i_sem_wait_until (_yrt_sem_t * sem, const struct timespec * at) {
    while (sem_timedwait (sem, at) != 0) {
        if (errno != EINTR) return 0; // GC might trigger interruption signal
    }

    return 1;
}

void _yrt_thread_sem_post (_yrt_sem_t * sem) {
    sem_post (sem);
}

int32_t _yrt_thread_sem_get (_yrt_sem_t * sem) {
    int32_t i;
    sem_getvalue (sem, &i);

    return i;
}

#endif

uint8_t _yrt_thread_sem_wait_timeout (_yrt_sem_t * sem, uint64_t sec, uint64_t nsec) {
    struct timespec ts;
    if (clock_gettime (CLOCK_REALTIME, &ts) == -1) {
        return 0;
    }

    ts.tv_sec += sec;
    ts.tv_nsec += nsec;

    if (ts.tv_nsec > 1000000000) {
        ts.tv_nsec -= 1000000000;
        ts.tv_sec += 1;
    }

    return _yrt_i_sem_wait_until (sem, &ts);
}

uint8_t _yrt_thread_sem_wait_instant (_yrt_sem_t * sem, uint64_t sec, uint64_t nsec) {
    struct timespec ts;
    ts.tv_sec = sec;
    ts.tv_nsec = nsec;

    return _yrt_i_sem_wait_until (sem, &ts);
}

// the size a monitor is allocated with: a size class of the collector whose objects are aligned on cache lines,
// so that two monitors locked by different threads never share one
#define MONITOR_SIZE (sizeof (_yrt_mutex_t) <= 64 ? 64 : sizeof (_yrt_mutex_t))

_yrt_mutex_t * _yrt_i_ensure_monitor (void* object) {
    _yrt_mutex_t* mut = *((_yrt_mutex_t**) object + 1); // skip the vtable
    if (mut != NULL) {
        return mut;
    }

    pthread_mutex_lock (&__monitor_mutex__);
    mut = *((_yrt_mutex_t**) object + 1); // skip the vtable
    if (mut == NULL) {
        mut = _yrt_i_gc_alloc_atomic (MONITOR_SIZE);
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init (mut, &attr);

        _yrt_i_gc_store_ptr ((void**) object + 1, mut);
    }
    pthread_mutex_unlock (&__monitor_mutex__);

    return mut;
}

void _yrt_lock_global () {
    pthread_mutex_lock (&__global_atom__);
}

void _yrt_unlock_global () {
    pthread_mutex_unlock (&__global_atom__);
}

void _yrt_atomic_monitor_enter (void* object) {
    _yrt_mutex_t * lock = _yrt_i_ensure_monitor (object);
    pthread_mutex_lock (lock);
}

void _yrt_atomic_monitor_exit (void* object) {
    _yrt_mutex_t * lock = _yrt_i_ensure_monitor (object);
    pthread_mutex_unlock (lock);
}

uint32_t _yrt_get_nprocs () {
#ifdef _WIN32
    SYSTEM_INFO sysinfo;
    GetSystemInfo(&sysinfo);
    return sysinfo.dwNumberOfProcessors;
#else
    long n = sysconf (_SC_NPROCESSORS_ONLN);
    return n > 0 ? (uint32_t) n : 1;
#endif
}

size_t _yrt_thread_self_id () {
    return (size_t) pthread_self ();
}

// The global locks and the ones of the collector are taken before the fork, so that the child,
// which only has the thread that forked, never finds one held by a thread it does not have
// (YMI-104, YMI-372). The child collects no more: it is about to exec.
uint32_t _yrt_fork () {
#if defined (__wasm__)
    errno = ENOSYS;
    return (uint32_t) -1;
#else
    pthread_mutex_lock (&__global_atom__);
    pthread_mutex_lock (&__monitor_mutex__);
    _yrt_nh_atfork_prepare ();
    pid_t pid = fork ();
    if (pid == 0) {
        _yrt_nh_atfork_child ();
        _yrt_i_atomic_init ();
    } else {
        _yrt_nh_atfork_parent ();
        pthread_mutex_unlock (&__monitor_mutex__);
        pthread_mutex_unlock (&__global_atom__);
    }

    return (uint32_t) pid;
#endif
}

int32_t _yrt_pidfd_open (uint32_t pid) {
#if defined(__linux__) && defined(SYS_pidfd_open)
    return (int32_t) syscall (SYS_pidfd_open, (pid_t) pid, 0);
#elif defined(__APPLE__)
    int kq = kqueue ();
    if (kq < 0) return -1;

    struct kevent ev;
    EV_SET (&ev, (uintptr_t) pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
    if (kevent (kq, &ev, 1, NULL, 0, NULL) != 0) {
        int err = errno;
        close (kq);
        errno = err;
        return -1;
    }

    return kq;
#else
    errno = ENOSYS;
    return -1;
#endif
}


void _yrt_i_atomic_init () {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);

    pthread_mutex_init (&__monitor_mutex__, &attr);
    pthread_mutex_init (&__global_atom__, &attr);
}

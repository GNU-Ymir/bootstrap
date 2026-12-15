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
#include <rt/utils/gc.h>
#include <rt/memory/capture.h>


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
    sem_t copied;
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
    sem_post (&start-> copied);

    void * result = NULL;

    // a cleanup handler rather than a plain call after 'call', so that the capture also goes away
    // when the thread is cancelled(see _yrt_i_thread_cancel) or exits early
    pthread_cleanup_push (&_thread_cleanup, NULL);
    result = call (data);
    pthread_cleanup_pop (1);

    return result;
}

void _yrt_i_thread_create (_yrt_thread_t * id, _yrt_attr_t* attr, void*(*call)(void*), void* data) {
    _yrt_thread_start_t start;
    start.call = call;
    start.data = data;
    start.capture = _yrt_i_capture_retain ();
    sem_init (&start.copied, 0, 0);

    if (pthread_create (id, attr, &_thread_main, &start) == 0) {
        sem_wait (&start.copied);
    } else {
        _yrt_i_capture_release (start.capture);
    }

    sem_destroy (&start.copied);
}

void _yrt_i_thread_join (_yrt_thread_t p, void** retval) {
    (void) pthread_join (p, retval);
}

void _yrt_i_thread_detach (_yrt_thread_t p) {
    pthread_detach (p);
}

#ifdef __linux__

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

void _yrt_thread_barrier_init (_yrt_barrier_t * lock, uint32_t nb) {
    pthread_barrier_init (lock, NULL, nb);
}

void _yrt_thread_barrier_wait (_yrt_barrier_t * lock) {
    pthread_barrier_wait (lock);
}

void _yrt_thread_barrier_destroy (_yrt_barrier_t * lock) {
    pthread_barrier_destroy (lock);
}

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

void _yrt_thread_sem_init (sem_t * sem, int pshared, int value) {
    sem_init (sem, pshared, value);
}

void _yrt_thread_sem_destroy (sem_t * sem) {
    sem_destroy (sem);
}

void _yrt_thread_sem_wait (sem_t * sem) {
    sem_wait (sem);
}

uint8_t _yrt_thread_sem_wait_timeout (sem_t * sem, uint64_t sec, uint64_t nsec) {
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

    do {
        int ret = sem_timedwait (sem, &ts);
        if (ret != 0) {
            if (errno != EINTR) { return 0; } // GC might trigger interruption signal
        } else {
            return 1;
        }
    } while (1);
}


uint8_t _yrt_thread_sem_wait_instant (sem_t * sem, uint64_t sec, uint64_t nsec) {
    struct timespec ts;
    ts.tv_sec = sec;
    ts.tv_nsec = nsec;

    do {
        int ret = sem_timedwait (sem, &ts);
        if (ret != 0) {
            if (errno != EINTR) { return 0; } // GC might trigger interruption signal
        } else {
            return 1;
        }
    } while (1);
}

void _yrt_thread_sem_post (sem_t * sem) {
    sem_post (sem);
}

int32_t _yrt_thread_sem_get (sem_t * sem) {
    int32_t i;
    sem_getvalue (sem, &i);

    return i;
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

uint64_t _yrt_thread_self_id () {
    return pthread_self ();
}

// The global locks and the ones of the collector are taken before the fork, so that the child,
// which only has the thread that forked, never finds one held by a thread it does not have
// (YMI-104, YMI-372). The child collects no more: it is about to exec.
uint32_t _yrt_fork () {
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
}

int32_t _yrt_pidfd_open (uint32_t pid) {
#if defined(__linux__) && defined(SYS_pidfd_open)
    return (int32_t) syscall (SYS_pidfd_open, (pid_t) pid, 0);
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

#include "async.h"
#include <rt/utils/gc.h>
#include <rt/concurrency/thread.h>
#include <rt/except/panic.h>

typedef uint8_t (*_yrt_async_resume_t) (void * frame, void * out, _yrt_delegate_t waker);

static uint8_t (*__async_idle__) (void) = NULL;

void _yrt_async_set_idle (uint8_t (*idle) (void)) {
    __async_idle__ = idle;
}

/**
 * Run the idle function until the waker posted `sem`
 * @info: on WebAssembly nothing else can post it, a pending async with nothing to wait for is a deadlock
 */
static void _async_idle (_yrt_sem_t * sem) {
#if !defined (__wasm__)
    if (__async_idle__ == NULL) return;
#endif
    while (_yrt_thread_sem_get (sem) == 0) {
        if (__async_idle__ == NULL || !__async_idle__ ()) {
#if defined (__wasm__)
            _yrt_i_exc_terminate ("an async is pending, and nothing is left to wake it", __FILE__, __FUNCTION__, __LINE__);
#else
            return;
#endif
        }
    }
}

void _yrt_async_run (_yrt_delegate_t handle, void * out) {
    // in GC memory, a waker kept after the run returned can still be called
    _yrt_sem_t * sem = _yrt_i_gc_alloc_atomic (sizeof (_yrt_sem_t));
    _yrt_thread_sem_init (sem, 0, 0);

    _yrt_delegate_t waker;
    waker.closure = sem;
    waker.func = (void*) &_yrt_i_async_wake;

    _yrt_async_resume_t resume = (_yrt_async_resume_t) handle.func;
    while (resume (handle.closure, out, waker)) {
        _async_idle (sem);
        _yrt_thread_sem_wait (sem);
    }
}

void _yrt_i_async_wake (void * sem) {
    _yrt_thread_sem_post ((_yrt_sem_t*) sem);
}

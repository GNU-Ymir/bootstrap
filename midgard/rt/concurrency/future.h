#ifndef FUTURE_H_
#define FUTURE_H_

#include <rt/memory/types.h>
#include <rt/concurrency/thread.h>
#include <stdint.h>

typedef struct _yrt_future_content_t {
    struct _yrt_lazy_closure_t closure;
    _yrt_sem_t wait;
    _yrt_mutex_t mutex;
    uint8_t finished;
    uint32_t valueSize;
    void * value;
    _yrt_delegate_t * wakers;
    uint32_t nbWakers;
    uint32_t capWakers;
} _yrt_future_content_t;


typedef struct _yrt_future_t {
    _yrt_thread_t id;
    _yrt_future_content_t * content;
} _yrt_future_t;

/**
 * Spawn a future value from a closure
 * @params:
 *    - closure: the closure to call in the future spawned value
 *    - valueSize: the size of the value returned by the closure
 */
_yrt_future_t _yrt_spawn_future (_yrt_lazy_closure_t closure, uint32_t valueSize);

/**
 * Wait for the future to be finised
 * @params:
 *   - f: the future to wait
 * @returns: the value of the future
 */
void* _yrt_wait_future (_yrt_future_t f);

/**
 * @returns: true if the future is finished
 */
uint8_t _yrt_check_finished_future (_yrt_future_t f);

/**
 * Register the waker of an await on a future, added to the set of wakers called once the future is finished
 * @params:
 *   - f: the awaited future
 *   - waker: the waker to call, registered once however many times it is passed (same closure and func)
 * @returns: 1 if the future is already finished (the waker is not registered), 0 otherwise
 */
uint8_t _yrt_future_await (_yrt_future_t f, _yrt_delegate_t waker);

/*!
 * ====================================================================================================
 * ====================================================================================================
 * =====================================          WORKER          =====================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * The main fonction spawned in a thread computing the value of the future
 */
void* _yrt_i_future_main (void * f);

/**
 * Add 'waker' to the wakers of 'content', unless an equal one is already there; its mutex is held
 */
void _yrt_i_future_add_waker (_yrt_future_content_t * content, _yrt_delegate_t waker);

#endif // FUTURE_H_

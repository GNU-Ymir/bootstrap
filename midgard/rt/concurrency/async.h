#ifndef ASYNC_H_
#define ASYNC_H_

#include <rt/memory/types.h>
#include <stdint.h>

/**
 * Drive an async value to completion, sleeping until its waker is called whenever it is pending
 * @params:
 *    - handle: the async value, its func is `uint8_t resume (void * frame, void * out, _yrt_delegate_t waker)`
 *              returning 1 while pending, and 0 once the result is written in `out`
 *    - out: where the result of the async value is written
 */
void _yrt_async_run (_yrt_delegate_t handle, void * out);

/**
 * Set the function _yrt_async_run calls, in a program without threads, while the async value is pending and its waker
 * was not called: it blocks until something is due, wakes it, and returns 0 when nothing is left to wait for
 * @params:
 *    - idle: the function, NULL to block on the waker alone
 */
void _yrt_async_set_idle (uint8_t (*idle) (void));

/*!
 * ====================================================================================================
 * ====================================================================================================
 * =====================================          WAKER          ======================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * The function of the waker _yrt_async_run gives to the resume function, posts the semaphore `sem`
 */
void _yrt_i_async_wake (void * sem);

#endif // ASYNC_H_

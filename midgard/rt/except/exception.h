#ifndef EXCEPTION_H_
#define EXCEPTION_H_


#include <stdio.h>
#include <stdlib.h>
#include <unwind.h>
#include <stdint.h>

#if defined (__APPLE__)
// the unwind.h of the libunwind of macOS, unlike GCC's, has no integer of the size of a pointer
typedef uintptr_t _Unwind_Internal_Ptr;
#endif
#include <stddef.h>
#include <string.h>

#include <rt/memory/types.h>
#include <rt/concurrency/thread.h>

/**
 * Content of an unwindable exception
 */
typedef struct  _yrt_exception_header_t {
    struct _Unwind_Exception unwindHeader;

    // the Ymir class Exception thrown
    void* object;

    // The id of the thread that created the exception
    pthread_t thread_id;

    // The file containing the exception
    const char* file;

    // The name of the function that threw
    const char* function;

    // The line of the exception
    unsigned long line;

    // Language specific datas
    const char* lsda;

    // The handler found in phase 1
    int handler;

    // The landing pad found in phase 1
    _Unwind_Ptr landingPad;

    // Set in phase 1
    _Unwind_Word cfa;

    // True iff it is a panic, that only a boundary catches
    uint8_t isPanic;

    // The contract clause a panic reports violated, NULL for any other one
    const char* clause;

    // True iff the next catch it enters is the one of a boundary
    uint8_t atBoundary;

    // The exceptions in flight when that boundary was entered
    struct _yrt_exception_header_t * boundaryStack;

    // stack other thrown exception in the current thread
    struct _yrt_exception_header_t * next;

} _yrt_exception_header_t;

/**
 * stack of the exceptions (one stack per thread)
 */
typedef struct _yrt_exc_thread_stack_t {
    _yrt_exception_header_t * stack;
    struct _yrt_exc_thread_stack_t * next;

    _yrt_exception_header_t ehstorage;

    pthread_t id;
} _yrt_exc_thread_stack_t;


/**
 * ======================================================================================
 * ======================================================================================
 * ======================================  ALLOC  ======================================
 * ======================================================================================
 * ======================================================================================
 */


/**
 * Initialize exception system
 * @info: public C ABI. Called by _yrt_init_runtime, but also from outside the runtime - gymir's
 *  binding/binding/parser.yr calls it to set up exceptions in ymir1 - so its name is stable and any
 *  rename of it has to ship with the matching gymir change (see MID-62).
 */
void _yrt_exc_init ();

/**
 * @returns: the stack for the current thread NULL if none
 */
_yrt_exc_thread_stack_t* _yrt_i_exc_get_thread_stack_current (pthread_t id, _yrt_exc_thread_stack_t * current);

/**
 * Insert a new exception stack into the thread stack
 */
_yrt_exc_thread_stack_t* _yrt_i_exc_insert_thread (pthread_t id);

/**
 * Remove the exception stack for the thread 'id'
 */
void _yrt_i_exc_remove_thread (_yrt_exc_thread_stack_t* stack);


/**
 * Get the exception stack of the current thread
 * Insert a new one if not found
 */
_yrt_exc_thread_stack_t* _yrt_i_exc_get_thread_stack (pthread_t id);

/**
 * Allocate and init an _yrt_exception_header_
 */
_yrt_exception_header_t* _yrt_i_exc_create_header (void* object, _yrt_exc_thread_stack_t* stack);

/**
 * Free exception created by create ()
 */
void _yrt_i_exc_free_header (_yrt_exception_header_t* head, _yrt_exc_thread_stack_t* stack);

/**
 * Push the exception header onto the stack
 */
void _yrt_i_exc_push (_yrt_exception_header_t* e, _yrt_exc_thread_stack_t * stack);

/**
 * Pop the last pushed exception of the stack
 */
_yrt_exception_header_t* _yrt_i_exc_pop (_yrt_exc_thread_stack_t* stack);


/**
 * ======================================================================================
 * ======================================================================================
 * ======================================  PERSONALITY  =================================
 * ======================================================================================
 * ======================================================================================
 */

/**
 * Terminate the program due to a uncaught exception error
 */
void _yrt_i_exc_panic_exception (_yrt_exception_header_t* eh);

/**
 * Cast an _Unwind_Exception into a _yrt_exception header
 */
_yrt_exception_header_t* _yrt_i_to_exception_header (struct _Unwind_Exception* exc);


/**
 * Called by unwinder when exception object needs destruction outside of ymir runtime
 */
void _yrt_i_exc_exception_cleanup (_Unwind_Reason_Code code, struct _Unwind_Exception* exc);


/**
 * Runtime function called by the throw statement
 */
void _yrt_exc_throw (char *file, char *function, unsigned line, void* data);

/**
 * Raise a panic up to the innermost boundary of the thread
 * @params:
 *    - clause: the violated contract clause, NULL for any other panic
 *    - trace: the stack trace of the panic
 * @info: prints the panic and aborts when the thread has no boundary, or already unwinds a panic
 */
__attribute__ ((noreturn)) void _yrt_i_exc_raise_panic (const char * file, const char * function, unsigned int line, const char * clause, _yrt_slice_t trace);

/**
 * Enter a boundary, the panics of the thread unwinding up to it until it is left
 * @returns: the exceptions in flight, to give to `_yrt_exc_leave_boundary`
 */
void* _yrt_exc_enter_boundary ();

/**
 * Leave the innermost boundary of the thread
 * @params:
 *    - inFlight: what `_yrt_exc_enter_boundary` returned
 *    - returned: false iff an exception or a panic leaves it, the next catch being the one of the boundary
 */
void _yrt_exc_leave_boundary (void* inFlight, uint8_t returned);

/**
 * Create the `&PanicError` a boundary returns, defined in core::exception::panicking
 */
void* _yrt_exc_create_panic (const char * file, const char * function, uint32_t line, const char * clause, _yrt_slice_t trace);

/**
 * Runtime function called by the catch statement
 * @returns: the exception that was thrown (in the current thread)
 * @info: raises a panic again, unless the catch is the one of a boundary, which raises anything else again
 */
void* _yrt_exc_begin_catch (struct _Unwind_Exception* unwindHeader);

/**
 * Panic with an exception no catch stopped, that the main of a WebAssembly program catches: the unwinder of
 * WebAssembly throws the exception even when no frame catches it, so `_yrt_exc_throw` never sees the end of the stack
 */
void _yrt_exc_uncaught (struct _Unwind_Exception* unwindHeader);



#endif // EXCEPTION_H_

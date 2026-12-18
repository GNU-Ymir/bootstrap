#ifndef _GNU_SOURCE
#  define _GNU_SOURCE // pthread_getattr_np
#endif

#include <rt/concurrency/stack.h>
#include <pthread.h>

#if defined (__wasm__)
extern char __stack_low;
#endif

static __thread uintptr_t __YRT_STACK_LOW__ = 0;

/**
 * @returns: the lowest address of the stack of the calling thread, the one wasm-ld gives the stack of a WebAssembly
 * program, 0 if it is unknown
 * */
static uintptr_t _yrt_i_stack_low () {
#if defined (__APPLE__)
    pthread_t self = pthread_self ();
    return (uintptr_t) pthread_get_stackaddr_np (self) - (uintptr_t) pthread_get_stacksize_np (self);
#elif defined (__linux__)
    pthread_attr_t attr;
    void * addr;
    size_t size;
    if (pthread_getattr_np (pthread_self (), &attr) != 0) return 0;

    int res = pthread_attr_getstack (&attr, &addr, &size);
    pthread_attr_destroy (&attr);
    return res != 0 ? 0 : (uintptr_t) addr;
#elif defined (__wasm__)
    return (uintptr_t) &__stack_low;
#else
    return 0;
#endif
}

uint64_t _yrt_stack_left () {
    uintptr_t here = (uintptr_t) __builtin_frame_address (0);

    if (__YRT_STACK_LOW__ == 0) {
        __YRT_STACK_LOW__ = _yrt_i_stack_low ();
        if (__YRT_STACK_LOW__ == 0) return UINT64_MAX;
    }

    return here > __YRT_STACK_LOW__ ? here - __YRT_STACK_LOW__ : 0;
}

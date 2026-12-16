#include <rt/nidhogg/shim.h>

#if defined (__wasm__)

#include <string.h>

/**
 * The shim of a WebAssembly program, which has a single thread: no lock, no handshake, no thread of
 * the collector, which collects in the thread allocating with the program stopped. The stack of
 * WebAssembly is out of reach: its roots are the shadow stack of the frames compiled code links
 * (llvm_gc_root_chain), the stack of the frames in the linear memory, and the data segment.
 * */

// the bounds of the data and of the stack in the linear memory, set by the linker
extern char __global_base;
extern char __data_end;
extern char __stack_low;
extern char __stack_high;

// the entry of the innermost frame on the shadow stack, defined by every module of brokkr using it
__attribute__ ((weak)) void * llvm_gc_root_chain = NULL;

static uintptr_t __NH_SELF__ = 0;

// a lock or a condition, which nothing ever waits for
static uint8_t __NH_SYNC__ = 0;

uintptr_t _yrt_i_nh_get_self (void) {
    return __NH_SELF__;
}

void _yrt_i_nh_set_self (uintptr_t state) {
    __NH_SELF__ = state;
}

void * _yrt_i_nh_mutex_new (void) {
    return &__NH_SYNC__;
}

void _yrt_i_nh_mutex_lock (void * m) { (void) m; }
void _yrt_i_nh_mutex_unlock (void * m) { (void) m; }

void * _yrt_i_nh_cond_new (void) {
    return &__NH_SYNC__;
}

void _yrt_i_nh_cond_wait (void * c, void * m) { (void) c; (void) m; }
void _yrt_i_nh_cond_timedwait (void * c, void * m, uint64_t ns) { (void) c; (void) m; (void) ns; }
void _yrt_i_nh_cond_broadcast (void * c) { (void) c; }
void _yrt_i_nh_futex_wait (uint32_t * p, uint32_t v) { (void) p; (void) v; }
void _yrt_i_nh_futex_wake (uint32_t * p) { (void) p; }
void _yrt_i_nh_yield (void) {}

uint64_t _yrt_i_nh_thread_self (void) {
    return 1;
}

void _yrt_i_nh_stack_bounds (uintptr_t * lo, uintptr_t * hi) {
    *lo = (uintptr_t) &__stack_low;
    *hi = (uintptr_t) &__stack_high;
}

void _yrt_i_nh_tls_bounds (uintptr_t * lo, uintptr_t * hi) {
    *lo = 0;
    *hi = 0;
}

uint64_t _yrt_i_nh_thread_pointer (void) {
    return 0;
}

uint64_t _yrt_i_nh_dynamic_tls (uint64_t tp, uintptr_t * ranges, uint64_t cap) {
    (void) tp; (void) ranges; (void) cap;
    return 0;
}

void _yrt_i_nh_set_thread_key (void * state) { (void) state; }

// the cycles run in the thread allocating, and the finalizers once they are over
void _yrt_i_nh_spawn (uint8_t which) { (void) which; }

void _yrt_i_nh_install_handshake (void) {}
void _yrt_i_nh_unblock_handshake (void) {}

int _yrt_i_nh_signal (uint64_t thread) {
    (void) thread;
    return -1;
}

uint64_t _yrt_i_nh_save_regs (uintptr_t ctx, uint64_t * regs, uint64_t cap) {
    (void) ctx; (void) regs; (void) cap;
    return 0;
}

void _yrt_i_nh_park (void) {}
void _yrt_i_nh_enter_busy (void) {}

uint8_t _yrt_i_nh_leave_busy (void) {
    return 0;
}

uint8_t _yrt_i_nh_defer (void) {
    return 0;
}

void _yrt_i_nh_data_segments (void) {
    _yrt_i_nh_add_data_segment ((uintptr_t) &__global_base, (uintptr_t) &__data_end);
}

uintptr_t _yrt_i_nh_root_chain (void) {
    return (uintptr_t) llvm_gc_root_chain;
}

__attribute__ ((noinline)) uintptr_t _yrt_i_nh_stack_pointer (void) {
    volatile uintptr_t marker = 0;
    uintptr_t sp = (uintptr_t) &marker;
    return sp;
}

// no collection runs while the program does: a store needs no barrier
void _yrt_nh_store_ptr (void ** slot, void * val) {
    *slot = val;
}

void _yrt_nh_store (void * dst, void * src, size_t size) {
    memmove (dst, src, size);
}

void _yrt_nh_clear (void * dst, size_t size) {
    memset (dst, 0, size);
}

#endif

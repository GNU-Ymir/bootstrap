#ifndef NIDHOGG_SHIM_H_
#define NIDHOGG_SHIM_H_

#include <stddef.h>
#include <stdint.h>

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ==================================          NIDHOGG SHIM          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * The few pieces of the collector (core::nidhogg) that Ymir cannot express: the flag compiled
 * code tests before a write barrier, atomics, the locks of glibc, the threads of the collector,
 * the signal handler of the handshakes, and the walk of the loaded objects.
 * */

/**
 * Non zero while the collector marks: compiled code only calls the write barriers then
 * */
extern uint8_t _yrt_nh_marking;

/**
 * The address of the state of the collector, 0 until its first allocation
 * */
extern uintptr_t _yrt_i_nh_globals;

/**
 * @returns: the address of the state of the calling thread in the collector, 0 if unregistered
 * */
uintptr_t _yrt_i_nh_get_self (void);
void     _yrt_i_nh_set_self (uintptr_t state);

uint8_t  _yrt_i_nh_load8 (uint8_t * p);
void     _yrt_i_nh_store8 (uint8_t * p, uint8_t v);

/**
 * @returns: the value '*p' had, '*p' being 'v' afterwards
 * */
uint8_t  _yrt_i_nh_xchg8 (uint8_t * p, uint8_t v);

uint32_t _yrt_i_nh_load32 (uint32_t * p);
void     _yrt_i_nh_store32 (uint32_t * p, uint32_t v);

/**
 * @returns: the value of '*p' after 'v' was added to it
 * */
uint32_t _yrt_i_nh_add32 (uint32_t * p, uint32_t v);

uint64_t _yrt_i_nh_load64 (uint64_t * p);
void     _yrt_i_nh_store64 (uint64_t * p, uint64_t v);

/**
 * @returns: the value of '*p' after 'v' was added to it
 * */
uint64_t _yrt_i_nh_add64 (uint64_t * p, uint64_t v);

/**
 * @returns: the value of '*p' after 'v' was subtracted from it
 * */
uint64_t _yrt_i_nh_sub64 (uint64_t * p, uint64_t v);

/**
 * @returns: 1 iif '*p' was 'expected', and is 'desired' afterwards
 * */
uint8_t  _yrt_i_nh_cas64 (uint64_t * p, uint64_t expected, uint64_t desired);

void     _yrt_i_nh_fence (void);

/**
 * @returns: a new mutex, never freed
 * */
void *   _yrt_i_nh_mutex_new (void);
void     _yrt_i_nh_mutex_lock (void * m);
void     _yrt_i_nh_mutex_unlock (void * m);

/**
 * @returns: a new condition, never freed
 * */
void *   _yrt_i_nh_cond_new (void);
void     _yrt_i_nh_cond_wait (void * c, void * m);

/**
 * Wait on the condition, at most 'ns' nanoseconds
 * */
void     _yrt_i_nh_cond_timedwait (void * c, void * m, uint64_t ns);
void     _yrt_i_nh_cond_broadcast (void * c);

/**
 * Sleep until '*p' is woken up, if it is still 'v'
 * */
void     _yrt_i_nh_futex_wait (uint32_t * p, uint32_t v);

/**
 * Wake up every thread sleeping on '*p'
 * */
void     _yrt_i_nh_futex_wake (uint32_t * p);

void     _yrt_i_nh_sleep_ns (uint64_t ns);
void     _yrt_i_nh_yield (void);

/**
 * @returns: a monotonic time in nanoseconds
 * */
uint64_t _yrt_i_nh_now_ns (void);

/**
 * @returns: the identifier of the calling thread, to pass to _yrt_i_nh_signal
 * */
uint64_t _yrt_i_nh_thread_self (void);

/**
 * Write the bounds of the stack of the calling thread
 * */
void     _yrt_i_nh_stack_bounds (uintptr_t * lo, uintptr_t * hi);

/**
 * Write the bounds of the static TLS block of the main executable in the calling thread, empty if
 * the executable has none, or on macOS, where every block is allocated on demand
 * */
void     _yrt_i_nh_tls_bounds (uintptr_t * lo, uintptr_t * hi);

/**
 * Attach 'state' to the calling thread, _yrt_i_nh_thread_exit (state) being called when it ends
 * */
void     _yrt_i_nh_set_thread_key (void * state);

/**
 * Start a detached thread running _yrt_i_nh_collector_main (which == 0) or
 * _yrt_i_nh_finalizer_main (which == 1), the handshake signal blocked in it
 * */
void     _yrt_i_nh_spawn (uint8_t which);

/**
 * Install the handler of the handshake signal, SIGPWR or SIGURG on macOS, which calls
 * _yrt_i_nh_handshake
 * */
void     _yrt_i_nh_install_handshake (void);

/**
 * Copy the registers a thread was interrupted with, from the context 'ctx' its handshake signal
 * handler was given, into 'regs': the general ones, and on x86_64 Linux the x87, vector and mask
 * registers that are not in their initial state, on aarch64 macOS the SIMD ones
 * @returns: the number of words written, at most 'cap', 0 off x86_64 Linux and aarch64 macOS
 * */
uint64_t _yrt_i_nh_save_regs (uintptr_t ctx, uint64_t * regs, uint64_t cap);

/**
 * Park the calling thread as the handler of the handshake signal does, a handshake having
 * interrupted it in a write barrier or an assist
 * */
void     _yrt_i_nh_park (void);

/**
 * Mark the calling thread as running a store through the barrier or an assist, a handshake then
 * deferring its park to _yrt_i_nh_leave_busy
 * */
void     _yrt_i_nh_enter_busy (void);

/**
 * Mark the calling thread as done, parking it if a handshake interrupted it meanwhile
 * @returns: 1 iif it parked
 * */
uint8_t  _yrt_i_nh_leave_busy (void);

/**
 * Record that a handshake interrupted the calling thread while it was busy
 * @returns: 1 iif it was busy, the handshake leaving it to park once it is done
 * */
uint8_t  _yrt_i_nh_defer (void);

/**
 * Unblock the handshake signal in the calling thread
 * */
void     _yrt_i_nh_unblock_handshake (void);

/**
 * Send the handshake signal to a thread
 * @returns: 0 on success
 * */
int      _yrt_i_nh_signal (uint64_t thread);

/**
 * Call _yrt_i_nh_add_data_segment for every writable segment of every loaded object, and list the
 * TLS modules among them whose block is not the static one: those of the shared objects, or of
 * every image on macOS
 * */
void     _yrt_i_nh_data_segments (void);

/**
 * @returns: the thread pointer of the calling thread, the base of its thread specific data on macOS
 * */
uint64_t _yrt_i_nh_thread_pointer (void);

/**
 * Write in 'ranges' the bounds of the TLS blocks of the modules _yrt_i_nh_data_segments listed that
 * the thread of thread pointer 'tp' has allocated, read from its dynamic thread vector, or on macOS
 * from the slots of their pthread keys, without taking any lock
 * @returns: the number of (lo, hi) pairs written, at most 'cap', 0 off glibc on x86_64 and macOS
 * */
uint64_t _yrt_i_nh_dynamic_tls (uint64_t tp, uintptr_t * ranges, uint64_t cap);

/**
 * @returns: the entry of the innermost frame on the shadow stack of WebAssembly, `{ next, map, roots }`
 * as LLVM's shadow-stack GC lays it out, 0 if no frame holding a pointer is running
 * */
uintptr_t _yrt_i_nh_root_chain (void);

/**
 * @returns: an address of the stack in the linear memory of WebAssembly, below every frame of the callers
 * */
uintptr_t _yrt_i_nh_stack_pointer (void);

/**
 * Call the finalizer 'fn' of 'obj'
 * */
void     _yrt_i_nh_call_finalizer (void * fn, void * obj);

/**
 * Write a message on the standard error, and abort the process
 * */
void     _yrt_i_nh_fatal (const char * msg, size_t len);

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ==================================          COLLECTOR          =====================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * Implemented in Ymir by core::nidhogg, called by the shim
 * */
void _yrt_i_nh_handshake (uintptr_t sp, uintptr_t ctx);
void _yrt_i_nh_collector_main (void);
void _yrt_i_nh_finalizer_main (void);
void _yrt_i_nh_thread_exit (void * state);
void _yrt_i_nh_add_data_segment (uintptr_t lo, uintptr_t hi);
void _yrt_i_nh_shade_pair (uintptr_t old, uintptr_t val);
void _yrt_i_nh_shade_ranges (uintptr_t dst, uintptr_t src, size_t size);
void _yrt_i_nh_store_foreign (uintptr_t dst, uintptr_t src, size_t size);

/**
 * The entry points of core::nidhogg the runtime calls
 * */
void *   _yrt_nh_alloc (size_t size, uint8_t flags);
void     _yrt_nh_register_finalizer (void * obj, void * fn);
void     _yrt_nh_wb (void ** slot, void * val);
void     _yrt_nh_wb_range (void * dst, void * src, size_t size);
void     _yrt_nh_store (void * dst, void * src, size_t size);
void     _yrt_nh_store_ptr (void ** slot, void * val);
void     _yrt_nh_clear (void * dst, size_t size);
void     _yrt_nh_shade_range (void * src, size_t size);
uint8_t  _yrt_nh_noscan (void * p);
void     _yrt_nh_add_roots (void * lo, void * hi);
void     _yrt_nh_remove_roots (void * lo, void * hi);
void     _yrt_nh_register_thread (void);
void     _yrt_nh_collect (void);
void     _yrt_nh_wait_finalizers (void);
uint64_t _yrt_nh_allocated (void);
uint64_t _yrt_nh_live_bytes (void);
void     _yrt_nh_exit (void);
void     _yrt_nh_crash (void);
void     _yrt_nh_disable (void);
void     _yrt_nh_enable (void);
uint8_t  _yrt_nh_is_enabled (void);
void     _yrt_nh_atfork_prepare (void);
void     _yrt_nh_atfork_parent (void);
void     _yrt_nh_atfork_child (void);

/**
 * The flag of an allocation holding no pointer, which the collector never scans
 * */
#define NH_NOSCAN 1

#endif // NIDHOGG_SHIM_H_

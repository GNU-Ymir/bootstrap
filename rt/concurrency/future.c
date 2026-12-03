#include "future.h"
#include <rt/utils/gc.h>
#include <threads.h>
#include <rt/except/panic.h>

thread_local _yrt_thread_t _yrt_i_self_id;

_yrt_future_t _yrt_spawn_future (_yrt_lazy_closure_t closure, uint32_t valueSize) {
    _yrt_future_t result;

    result.content = _yrt_i_gc_alloc (sizeof (_yrt_future_content_t));
    _yrt_thread_sem_init (&result.content-> wait, 0, 0);
    _yrt_thread_mutex_init (&result.content-> mutex, NULL);

    _yrt_i_gc_copy_new (&result.content-> closure, &closure, sizeof (_yrt_lazy_closure_t));
    result.content-> valueSize = valueSize;

    _yrt_i_thread_create (&result.id, NULL, &_yrt_i_future_main, result.content);
    _yrt_thread_sem_wait (&result.content-> wait);

    return result;
}

void* _yrt_wait_future (_yrt_future_t f) {
    if (f.content == NULL) return NULL;
    if (_yrt_i_self_id == f.id) {
        _yrt_i_exc_terminate ("Waiting self thread %lx\n", __FILE__, __FUNCTION__, __LINE__);
    }

    _yrt_thread_mutex_lock (&f.content-> mutex);
    uint8_t finished = f.content-> finished;
    _yrt_thread_mutex_unlock (&f.content-> mutex);

    if (!finished) {
        // posted back, so every other waiter of the future is released as well
        _yrt_thread_sem_wait (&f.content-> wait);
        _yrt_thread_sem_post (&f.content-> wait);
    }

    return f.content-> value;
}


void* _yrt_i_future_main (void * data) {
    _yrt_future_content_t * content = (_yrt_future_content_t*) data;
    _yrt_thread_sem_post (&content-> wait);

    if (content-> valueSize != 0) {
        // printf ("Here ?%d\n", content-> valueSize);
        void* data = _yrt_i_gc_alloc (content-> valueSize);
        // printf ("Call ?%d\n", content-> closure.func);

        content-> closure.func (content-> closure.closure, data);
        _yrt_i_gc_store_ptr (&(content-> value), data);
    } else {
        void (*fptr) (void*) = (void(*)(void*)) content-> closure.func;
        fptr (content-> closure.closure);
    }

    _yrt_thread_mutex_lock (&content-> mutex);
    content-> finished = 1;
    _yrt_delegate_t * wakers = content-> wakers;
    uint32_t nbWakers = content-> nbWakers;
    _yrt_i_gc_store_ptr ((void**) &(content-> wakers), NULL);
    content-> nbWakers = 0;
    content-> capWakers = 0;
    _yrt_thread_mutex_unlock (&content-> mutex);

    _yrt_thread_sem_post (&content-> wait);
    for (uint32_t i = 0 ; i < nbWakers ; i++) {
        ((void (*) (void*)) wakers [i].func) (wakers [i].closure);
    }

    return NULL;
}


uint8_t _yrt_check_finished_future (_yrt_future_t f) {
    if (f.content == NULL) return 1;

    return f.content-> finished;
}

uint8_t _yrt_future_await (_yrt_future_t f, _yrt_delegate_t waker) {
    if (f.content == NULL) return 1;

    _yrt_thread_mutex_lock (&f.content-> mutex);
    uint8_t finished = f.content-> finished;
    if (!finished) {
        _yrt_i_future_add_waker (f.content, waker);
    }
    _yrt_thread_mutex_unlock (&f.content-> mutex);

    return finished;
}

void _yrt_i_future_add_waker (_yrt_future_content_t * content, _yrt_delegate_t waker) {
    for (uint32_t i = 0 ; i < content-> nbWakers ; i++) {
        if (content-> wakers [i].closure == waker.closure && content-> wakers [i].func == waker.func) return;
    }

    if (content-> nbWakers == content-> capWakers) {
        uint32_t cap = content-> capWakers == 0 ? 2 : content-> capWakers * 2;
        _yrt_delegate_t * wakers = _yrt_i_gc_alloc (cap * sizeof (_yrt_delegate_t));
        if (content-> nbWakers != 0) {
            _yrt_i_gc_copy_new (wakers, content-> wakers, content-> nbWakers * sizeof (_yrt_delegate_t));
        }
        _yrt_i_gc_store_ptr ((void**) &(content-> wakers), wakers);
        content-> capWakers = cap;
    }

    _yrt_i_gc_store (&(content-> wakers [content-> nbWakers]), &waker, sizeof (_yrt_delegate_t));
    content-> nbWakers += 1;
}

#define _GNU_SOURCE
#include <rt/except/stacktrace.h>

#include <rt/utils/demangle.h>
#include <rt/memory/alloc.h>

#include <getopt.h>
#include <pthread.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <rt/utils/gc.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include <sys/types.h> /* For open() */
#include <sys/stat.h>  /* For open() */
#include <fcntl.h>     /* For open() */
#include <unistd.h>     /* For close() */
#include <dlfcn.h>

int __YRT_MAXIMUM_TRACE_LEN__ = 128;

#if defined (__wasm__)

// the stack of WebAssembly cannot be walked from the module: a trace is always empty
_yrt_slice_t _yrt_exc_resolve_stack_trace (_yrt_slice_t syms) {
    (void) syms;
	_yrt_slice_t result;
	memset (&result, 0, sizeof (result));
	return result;
}

_yrt_slice_t _yrt_exc_get_stack_trace () {
	_yrt_slice_t result;
	memset (&result, 0, sizeof (result));
	return result;
}

#else

// the frames under the program at the bottom of a trace: the runtime and the C entry, then libc's or dyld's
#if defined (__APPLE__)
#define _YRT_TRACE_BOTTOM 3
#else
#define _YRT_TRACE_BOTTOM 5
#endif

#if defined (__APPLE__)
static pthread_mutex_t __YRT_STACK_TRACE_MUTEX__ = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
#else
static pthread_mutex_t __YRT_STACK_TRACE_MUTEX__ = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
#endif

#include <execinfo.h>
#include <unistd.h>

#define _YRT_PATH_MAX 255

char* _yrt_i_resolve_path (const char * filename, char * resolved, int size) {
    int len_f = strlen (filename);
    if (access (filename, F_OK) == 0) {
        memcpy (resolved, filename, len_f);
        resolved [len_f] = 0;
        return resolved;
    }

    char * PATH_AUX = getenv ("PATH");
    if (PATH_AUX == NULL) return NULL;
    char * PATH = strdup (PATH_AUX);

    char * savePtr = NULL;
    char * strToken = strtok_r (PATH, ":", &savePtr);
    int found = 0;
    while (strToken != NULL) {
        if (found == 0) {
            int len = strlen (strToken);
            if (len + len_f + 2 < _YRT_PATH_MAX) {
                int n = snprintf (resolved, _YRT_PATH_MAX, "%s/%s", strToken, filename);
                resolved [n] = '\0';

                if (access (resolved, F_OK) == 0) {
                    found = 1;
                    break;
                }
            }
        }
        strToken = strtok_r (NULL, ":", &savePtr);
    }

    free (PATH);
    if (found) return resolved;
    else return NULL;
}

_yrt_slice_t _yrt_exc_resolve_stack_trace (_yrt_slice_t syms) {
	_yrt_slice_t result;
	memset (&result, 0, sizeof (result));
    if (__YRT_DEBUG__ != 1 && __YRT_FORCE_DEBUG__ != 1) return result;

    pthread_mutex_lock (&__YRT_STACK_TRACE_MUTEX__);
    char** messages = NULL;
#if !defined (__APPLE__)
    messages = backtrace_symbols (syms.data, (uint32_t) syms.len);
#endif
    result = _yrt_i_str_create ("╭  Stack trace :");

    uint64_t end = syms.len > _YRT_TRACE_BOTTOM ? syms.len - _YRT_TRACE_BOTTOM : 0;
    for (uint32_t i = 2 ; i < end ; i++) {
        void * sym = ((void**) syms.data)[i];
        char filename [245];
#if defined (__APPLE__)
        // backtrace_symbols of macOS names the object without its path, dyld knows it
        Dl_info info;
        int found = dladdr (sym, &info) != 0;
        snprintf (filename, sizeof (filename), "%s", found && info.dli_fname != NULL ? info.dli_fname : "");
#else
        size_t p = 0;
        while(messages[i][p] != '(' && messages[i][p] != 0) {
            filename [p] = messages [i][p];
            p += 1;
        }
        filename [p] = '\0';
#endif

        char resolved [_YRT_PATH_MAX];
        char* succ = _yrt_i_resolve_path (filename, resolved, _YRT_PATH_MAX);

        struct _yrt_reflect_symbol_t ref_sym;
        struct _yrt_reflect_debug_symbol_info_t debugInfo;
        memset (&ref_sym, 0, sizeof (ref_sym));
        memset (&debugInfo.file, 0, sizeof (debugInfo.file));

        if (succ != NULL) {
            _yrt_slice_t resolvedC8 = _yrt_i_str_copy_len (resolved, strlen (resolved));
            // a return address, the call being the instruction before it
            void * call = (char*) sym - 1;
            ref_sym = _yrt_reflect_find_function_from_addr_with_elf_name (call, resolvedC8);
            debugInfo = _yrt_reflect_get_debug_info (resolvedC8, call, ref_sym);
        }

#if defined (__APPLE__)
        // a function of no Ymir symbol, or of an image no longer on the disk (the shared cache), takes the name dyld gives
        if (ref_sym.type != FUNCTION && found && info.dli_sname != NULL) {
            ref_sym.type = FUNCTION;
            ref_sym.name.data = (void*) info.dli_sname;
            ref_sym.name.len = strlen (info.dli_sname);
        }
#endif

        if (ref_sym.type == FUNCTION) {
            _yrt_slice_t tmp;
            if (debugInfo.file.len != 0) {
                tmp = _yrt_i_str_create ("\n╞═ bt ╕ #");
            } else {
                tmp = _yrt_i_str_create ("\n╞═ bt ═ #");
            }

            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
            tmp = _yrt_i_str_from_int (i - 1);
            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));

            int need_break = 0;
            if (ref_sym.name.data != NULL) {
                _yrt_slice_t name = _yrt_i_demangle_symbol (ref_sym.name.data, ref_sym.name.len);

                tmp = _yrt_i_str_create (" in function \e[33m");
                _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
                _yrt_append_slice_noscan (&result, &name, sizeof (uint8_t));
                tmp = _yrt_i_str_create ("\e[0m");
                _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
                need_break = (strcmp (name.data, "main (...)") == 0);
            }

            if (debugInfo.file.len != 0) {
                tmp = _yrt_i_str_create ("\n│     ╘═> \e[32m");
                _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
                _yrt_append_slice_noscan (&result, &debugInfo.file, sizeof (uint8_t));
                tmp = _yrt_i_str_create ("\e[0m:");
                _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
                tmp = _yrt_i_str_from_int (debugInfo.line);
                _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
            }

            if (need_break) break;
        } else {
            _yrt_slice_t tmp = _yrt_i_str_create ("\n╞═ bt ╕ #");
            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
            tmp = _yrt_i_str_from_int (i - 1);
            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
            tmp = _yrt_i_str_create (" in ??\n│     ╘═> \e[32m");
            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
            tmp = _yrt_i_str_create (filename);
            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
            tmp = _yrt_i_str_create ("\e[0m");
            _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
        }
    }

    _yrt_slice_t tmp = _yrt_i_str_create ("\n╰\0");
    _yrt_append_slice_noscan (&result, &tmp, sizeof (uint8_t));
    free (messages);
    pthread_mutex_unlock (&__YRT_STACK_TRACE_MUTEX__);

	return result;
}

_yrt_slice_t _yrt_exc_get_stack_trace () {
	_yrt_slice_t result;
	memset (&result, 0, sizeof (_yrt_slice_t));
    if (__YRT_DEBUG__ != 1 && __YRT_FORCE_DEBUG__ != 1) return result;

    void **trace = (void**) malloc (__YRT_MAXIMUM_TRACE_LEN__ * sizeof (void*));

    int trace_size = backtrace (trace, __YRT_MAXIMUM_TRACE_LEN__);

    void** res = _yrt_i_gc_alloc_atomic (trace_size * sizeof (void*));
    memcpy (res, trace, sizeof (void*) * trace_size);
    free (trace);

    result.len = trace_size;
    result.data = res;

	return result;
}

#endif

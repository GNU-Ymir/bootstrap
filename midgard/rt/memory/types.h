#ifndef TYPES_H_
#define TYPES_H_

#include <stddef.h>
#include <stdint.h>

/*!
 * ====================================================================================================
 * ====================================================================================================
 * =================================          ARRAYS/SLICES          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

typedef struct _yrt_slice_blk_info_t {
	size_t len;
	size_t cap;
} _yrt_slice_blk_info_t;

typedef struct _yrt_slice_t {
    size_t len;
    void * data;
    _yrt_slice_blk_info_t * blk_info;
} _yrt_slice_t;

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ====================================          COPY MAP          ====================================
 * ====================================================================================================
 * ====================================================================================================
 */

typedef struct _yrt_dcopy_map_node_t {
    size_t len;
    size_t used;
    void** from;
    void** to;
}  _yrt_dcopy_map_node_t ;

#define _YRT_MAP_KEY_BYTES 1 // a key equal to another when their rawSize bytes are
#define _YRT_MAP_KEY_SLICE 2 // a slice equal to another when their elements of rawSize bytes are

/**
 * The map info is a constant placed in the text by the compiler (lint/expander/global.yr)
 * @info: cmp and hash are null for a key compared inline, as kind says; kind and rawSize, absent from the map infos
 * of the compilers before them, are read only then
 */
typedef struct _yrt_map_info_t {
    uint8_t (*cmp) (uint8_t*, uint8_t*);
    uint64_t (*hash) (uint8_t*);
    size_t keySize;
    size_t valueSize;
    size_t kind;
    size_t rawSize;
} _yrt_map_info_t;

/**
 * An open addressing hash table, as the SwissTable of hashbrown: a slot holds a key followed by its value, and a
 * control byte per slot tells whether it is empty, deleted, or full with the 7 high bits of the hash of its key
 * @warning: the compiler reads len, and lays out the five first fields (lint/expander/type.yr)
 */
typedef struct _yrt_map_content_t {
    _yrt_map_info_t * minfo;
    uint8_t * entries; // cap slots
    size_t len;        // the full slots
    size_t cap;        // the slots, 0 or a power of two
    size_t loaded;     // the full or deleted slots
    uint8_t * ctrl;    // cap + MAP_GROUP_WIDTH control bytes, the last ones mirroring the first ones
    size_t stride;     // the bytes of a slot, from minfo
    size_t keyKind;    // how the operations hash and compare a key, from minfo (see map.c)
} _yrt_map_content_t;

typedef struct _yrt_map_t {
    _yrt_map_content_t * data;
} _yrt_map_t;

typedef struct _yrt_map_iterator_t {
    _yrt_map_t * mp;
    uint8_t * current; // the slot of the current entry
    size_t rootIndex;  // the index of that slot
    uint8_t notEnd;
} _yrt_map_iterator_t;

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ======================================          LAZY          ======================================
 * ====================================================================================================
 * ====================================================================================================
 */

typedef struct _yrt_lazy_closure_t {
    void * closure;
    void (*func) (void* closure, void*ret);
}  _yrt_lazy_closure_t ;

typedef struct _yrt_lazy_value_t {
    unsigned char set;
    struct _yrt_lazy_closure_t closure;
    char data;
} _yrt_lazy_value_t;

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ====================================          DELEGATE          ====================================
 * ====================================================================================================
 * ====================================================================================================
 */

// A delegate value, `func` is called with `closure` as its first argument
typedef struct _yrt_delegate_t {
    void * closure;
    void * func;
} _yrt_delegate_t;


/*!
 * ====================================================================================================
 * ====================================================================================================
 * ====================================          TYPEINFO          ====================================
 * ====================================================================================================
 * ====================================================================================================
 */

typedef struct _yrt_type_info {
    unsigned int id;
    size_t size;
    _yrt_slice_t inner;
    _yrt_slice_t name;
}  _yrt_type_info;

enum _yrt_type_ids {
    ARRAY        = 1,
    BOOL_        = 2,
    CHAR_        = 3,
    CLOSURE      = 4,
    FLOAT_       = 5,
    FUNC_PTR     = 6,
    SIGNED_INT   = 7,
    UNSIGNED_INT = 8,
    POINTER      = 9,
    SLICE        = 10,
    STRUCT       = 11,
    TUPLE        = 12,
    OBJECT       = 13,
    VOID_        = 14,
    MAP          = 15,
    UNION_RECORD = 16,
    UNION_CLASS  = 17,
    OPTION       = 18,
    RANGE        = 19,
};

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ====================================          REFLECT          =====================================
 * ====================================================================================================
 * ====================================================================================================
 */

enum _yrt_reflect_type {
    FUNCTION = 1,
    VTABLE   = 2,
    NONE     = 3,
};

typedef struct _yrt_reflect_symbol_t {
    enum _yrt_reflect_type type;
    void* ptr;
    size_t size;
    struct _yrt_slice_t name;
} _yrt_reflect_symbol_t;


typedef struct _yrt_reflect_debug_symbol_info_t {
    struct _yrt_slice_t file;
    size_t line;
} _yrt_reflect_debug_symbol_info_t;

#endif // TYPES_H_

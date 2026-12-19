#include <rt/memory/map.h>
#include <rt/memory/alloc.h>

#include <rt/utils/gc.h>

#include <stddef.h>
#include <string.h>

#if defined (__SSE2__)
#include <emmintrin.h>
#endif

#define MAP_INLINE static inline __attribute__ ((always_inline))

#define MAP_EMPTY   0xFF
#define MAP_DELETED 0x80

// A map shrinks once fewer than this percent of its capacity is full
#define MAP_MIN_LOADED_FACTOR 20

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ===================================          CTRL GROUPS          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

#if defined (__SSE2__)

#define MAP_GROUP_WIDTH 16

typedef __m128i _map_group_t;
typedef uint32_t _map_bitmask_t; // a bit per control byte

static inline _map_group_t _map_group_load (const uint8_t * ctrl) {
    return _mm_loadu_si128 ((const __m128i*) ctrl);
}

static inline _map_bitmask_t _map_match_byte (_map_group_t g, uint8_t b) {
    return (_map_bitmask_t) _mm_movemask_epi8 (_mm_cmpeq_epi8 (g, _mm_set1_epi8 ((char) b)));
}

static inline _map_bitmask_t _map_match_empty (_map_group_t g) {
    return _map_match_byte (g, MAP_EMPTY);
}

static inline _map_bitmask_t _map_match_empty_or_deleted (_map_group_t g) {
    return (_map_bitmask_t) _mm_movemask_epi8 (g);
}

static inline size_t _map_lowest (_map_bitmask_t m) {
    return (size_t) __builtin_ctz (m);
}

static inline size_t _map_leading_zeros (_map_bitmask_t m) {
    return m == 0 ? MAP_GROUP_WIDTH : (size_t) __builtin_clz (m) - (32 - MAP_GROUP_WIDTH);
}

#else

#if defined (__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "the control bytes of a map are read as a little endian word"
#endif

#define MAP_GROUP_WIDTH 8
#define MAP_LSB 0x0101010101010101ull
#define MAP_MSB 0x8080808080808080ull

typedef uint64_t _map_group_t;
typedef uint64_t _map_bitmask_t; // the high bit of each byte

static inline _map_group_t _map_group_load (const uint8_t * ctrl) {
    _map_group_t g;
    memcpy (&g, ctrl, sizeof (g));
    return g;
}

/**
 * @returns: the bytes of `g` equal to `b`, and maybe some others, as a key is compared anyway
 */
static inline _map_bitmask_t _map_match_byte (_map_group_t g, uint8_t b) {
    _map_group_t x = g ^ (MAP_LSB * b);
    return (x - MAP_LSB) & ~x & MAP_MSB;
}

static inline _map_bitmask_t _map_match_empty (_map_group_t g) {
    return g & (g << 1) & MAP_MSB;
}

static inline _map_bitmask_t _map_match_empty_or_deleted (_map_group_t g) {
    return g & MAP_MSB;
}

static inline size_t _map_lowest (_map_bitmask_t m) {
    return (size_t) __builtin_ctzll (m) / 8;
}

static inline size_t _map_leading_zeros (_map_bitmask_t m) {
    return m == 0 ? MAP_GROUP_WIDTH : (size_t) __builtin_clzll (m) / 8;
}

#endif

static inline size_t _map_trailing_zeros (_map_bitmask_t m) {
    return m == 0 ? MAP_GROUP_WIDTH : _map_lowest (m);
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ===================================          TABLE LAYOUT          =================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * The bits of a hash spread over all the others, as the hash of an integer is the integer itself: the low ones pick
 * the slot to probe from, the 7 high ones fill its control byte (murmur3's finalizer)
 */
static inline uint64_t _map_mix (uint64_t h) {
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ull;
    h ^= h >> 33;
    return h;
}

static inline uint8_t _map_h2 (uint64_t h) {
    return (uint8_t) (h >> 57);
}

/**
 * @returns: the `n` bytes at `p` as an integer, n being at most 8
 */
MAP_INLINE uint64_t _map_load (const uint8_t * p, size_t n) {
    uint64_t x = 0;
    switch (n) {
    case 8: memcpy (&x, p, 8); break;
    case 4: { uint32_t v; memcpy (&v, p, 4); x = v; break; }
    case 2: { uint16_t v; memcpy (&v, p, 2); x = v; break; }
    case 1: x = *p; break;
    default: memcpy (&x, p, n); break;
    }

    return x;
}

/**
 * @returns: the hash of `n` bytes, read 8 at a time
 */
static uint64_t _map_hash_bytes (const uint8_t * p, size_t n) {
    uint64_t h = 0x243f6a8885a308d3ull ^ ((uint64_t) n * 0x9E3779B97F4A7C15ull);
    for (; n >= 8 ; p += 8, n -= 8) {
        h = (h ^ _map_load (p, 8)) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 32;
    }

    if (n != 0) {
        h = (h ^ _map_load (p, n)) * 0x9E3779B97F4A7C15ull;
    }

    return h;
}

/**
 * How the operations hash and compare a key: each public operation reads it once and runs a copy of its body
 * specialized for it, so that a probe never reads the map info again
 */
enum {
    MAP_K_CALL,  // through the functions of the map info
    MAP_K_B1, MAP_K_B2, MAP_K_B4, MAP_K_B8, // inline, over the 1, 2, 4 or 8 bytes of the key
    MAP_K_BYTES, // inline, over the rawSize bytes of the key
    MAP_K_SLICE  // inline, over the bytes of the elements of a slice
};

static int _map_key_kind (const _yrt_map_info_t * minfo) {
    if (minfo-> cmp != NULL) return MAP_K_CALL;
    if (minfo-> kind == _YRT_MAP_KEY_SLICE) return MAP_K_SLICE;
    switch (minfo-> rawSize) {
    case 1: return MAP_K_B1;
    case 2: return MAP_K_B2;
    case 4: return MAP_K_B4;
    case 8: return MAP_K_B8;
    default: return MAP_K_BYTES;
    }
}

// Each operation is a table of its copies, indexed by the kind of the map: one indirect jump, cheaper than a switch
#define MAP_KINDS(X) X (MAP_K_CALL) X (MAP_K_B1) X (MAP_K_B2) X (MAP_K_B4) X (MAP_K_B8) X (MAP_K_BYTES) X (MAP_K_SLICE)

/**
 * Read the length and the data of the slice at `key` a field at a time: the caller may have just stored them by
 * two stores a single 16 bytes load would straddle, which the CPU cannot forward to it
 */
MAP_INLINE void _map_slice_read (const uint8_t * key, size_t * len, const uint8_t ** data) {
    memcpy (len, key + offsetof (_yrt_slice_t, len), sizeof (size_t));
    memcpy (data, key + offsetof (_yrt_slice_t, data), sizeof (void*));
}

/**
 * @returns: the mixed hash of `key`, of kind `k`
 */
MAP_INLINE uint64_t _map_key_hash (int k, const _yrt_map_info_t * minfo, uint8_t * key) {
    switch (k) {
    case MAP_K_B1: return _map_mix (_map_load (key, 1));
    case MAP_K_B2: return _map_mix (_map_load (key, 2));
    case MAP_K_B4: return _map_mix (_map_load (key, 4));
    case MAP_K_B8: return _map_mix (_map_load (key, 8));
    case MAP_K_BYTES:
        return _map_mix (minfo-> rawSize <= sizeof (uint64_t) ? _map_load (key, minfo-> rawSize) : _map_hash_bytes (key, minfo-> rawSize));
    case MAP_K_SLICE: {
        size_t len;
        const uint8_t * data;
        _map_slice_read (key, &len, &data);
        return _map_mix (_map_hash_bytes (data, len * minfo-> rawSize));
    }
    default: return _map_mix (minfo-> hash (key));
    }
}

/**
 * @returns: true if the keys `a` and `b`, of kind `k`, are equal
 */
MAP_INLINE uint8_t _map_key_eq (int k, const _yrt_map_info_t * minfo, uint8_t * a, uint8_t * b) {
    switch (k) {
    case MAP_K_B1: return _map_load (a, 1) == _map_load (b, 1);
    case MAP_K_B2: return _map_load (a, 2) == _map_load (b, 2);
    case MAP_K_B4: return _map_load (a, 4) == _map_load (b, 4);
    case MAP_K_B8: return _map_load (a, 8) == _map_load (b, 8);
    case MAP_K_BYTES: return memcmp (a, b, minfo-> rawSize) == 0;
    case MAP_K_SLICE: {
        size_t xl, yl;
        const uint8_t * xd, * yd;
        _map_slice_read (a, &xl, &xd);
        _map_slice_read (b, &yl, &yd);
        return xl == yl && (xd == yd || memcmp (xd, yd, xl * minfo-> rawSize) == 0);
    }
    default: return minfo-> cmp (a, b) == 1;
    }
}

static inline uint8_t _map_is_full (uint8_t c) {
    return (c & 0x80) == 0;
}

/**
 * @returns: the bytes of a slot, a key followed by its value, aligned as a pointer
 */
static inline size_t _map_stride (const _yrt_map_info_t * minfo) {
    size_t size = minfo-> keySize + minfo-> valueSize;
    if (size == 0) {
        size = 1;
    }

    return (size + sizeof (void*) - 1) & ~(sizeof (void*) - 1);
}

/**
 * @returns: the entries a table of `cap` slots holds before it grows: 7 / 8 of them, all but one in a small table
 */
static inline size_t _map_capacity (size_t cap) {
    if (cap < 8) {
        return cap == 0 ? 0 : cap - 1;
    }

    return cap / 8 * 7;
}

/**
 * @returns: the slots of the smallest table holding `items` entries
 */
static size_t _map_buckets_for (size_t items) {
    if (items < 4) return 4;
    if (items < 8) return 8;
    return _yrt_i_next_pow2 (items * 8 / 7);
}

/**
 * Set the control byte of the slot `i`, and its mirror past the end of the table, read by a group starting
 * at one of the last slots
 */
static inline void _map_set_ctrl (uint8_t * ctrl, size_t cap, size_t i, uint8_t c) {
    ctrl [i] = c;
    ctrl [((i - MAP_GROUP_WIDTH) & (cap - 1)) + MAP_GROUP_WIDTH] = c;
}

/**
 * @returns: the index of the slot holding `key`, of mixed hash `h`, SIZE_MAX if none does
 * @info: a group holding an empty slot ends the probe, as an insertion would have filled it
 */
MAP_INLINE size_t _map_find_index (int k, const _yrt_map_content_t * data, uint64_t h, uint8_t * key) {
    _yrt_map_info_t * minfo = data-> minfo;
    size_t stride = data-> stride;
    size_t mask = data-> cap - 1;
    size_t pos = (size_t) h & mask;
    uint8_t h2 = _map_h2 (h);

    for (size_t step = MAP_GROUP_WIDTH ;; step += MAP_GROUP_WIDTH) {
        _map_group_t g = _map_group_load (data-> ctrl + pos);
        for (_map_bitmask_t m = _map_match_byte (g, h2) ; m != 0 ; m &= m - 1) {
            size_t i = (pos + _map_lowest (m)) & mask;
            if (_map_key_eq (k, minfo, key, data-> entries + i * stride)) {
                return i;
            }
        }

        if (_map_match_empty (g) != 0) {
            return SIZE_MAX;
        }

        pos = (pos + step) & mask;
    }
}

/**
 * @returns: the first empty or deleted slot on the probe of the mixed hash `h`
 */
static size_t _map_find_insert_slot (const uint8_t * ctrl, size_t cap, uint64_t h) {
    size_t mask = cap - 1;
    size_t pos = (size_t) h & mask;

    for (size_t step = MAP_GROUP_WIDTH ;; step += MAP_GROUP_WIDTH) {
        _map_bitmask_t m = _map_match_empty_or_deleted (_map_group_load (ctrl + pos));
        if (m != 0) {
            size_t i = (pos + _map_lowest (m)) & mask;
            if (_map_is_full (ctrl [i])) { // the empty padding of a table narrower than a group
                i = _map_lowest (_map_match_empty_or_deleted (_map_group_load (ctrl)));
            }

            return i;
        }

        pos = (pos + step) & mask;
    }
}

/**
 * Probe for `key` of mixed hash `h` once, as _map_find_index and _map_find_insert_slot do
 * @returns: the index of the slot holding `key`, SIZE_MAX if none does, `insert` then set to the slot it goes to
 */
MAP_INLINE size_t _map_find_or_insert_slot (int k, const _yrt_map_content_t * data, uint64_t h, uint8_t * key, size_t * insert) {
    _yrt_map_info_t * minfo = data-> minfo;
    size_t stride = data-> stride;
    size_t mask = data-> cap - 1;
    size_t pos = (size_t) h & mask;
    uint8_t h2 = _map_h2 (h);
    size_t slot = SIZE_MAX;

    for (size_t step = MAP_GROUP_WIDTH ;; step += MAP_GROUP_WIDTH) {
        _map_group_t g = _map_group_load (data-> ctrl + pos);
        for (_map_bitmask_t m = _map_match_byte (g, h2) ; m != 0 ; m &= m - 1) {
            size_t i = (pos + _map_lowest (m)) & mask;
            if (_map_key_eq (k, minfo, key, data-> entries + i * stride)) {
                return i;
            }
        }

        if (slot == SIZE_MAX) {
            _map_bitmask_t room = _map_match_empty_or_deleted (g);
            if (room != 0) {
                slot = (pos + _map_lowest (room)) & mask;
            }
        }

        if (_map_match_empty (g) != 0) {
            break;
        }

        pos = (pos + step) & mask;
    }

    if (_map_is_full (data-> ctrl [slot])) { // the empty padding of a table narrower than a group
        slot = _map_lowest (_map_match_empty_or_deleted (_map_group_load (data-> ctrl)));
    }

    *insert = slot;
    return SIZE_MAX;
}

/**
 * Move the entries of `data` into a new table of `cap` slots, which drops its deleted ones
 */
MAP_INLINE void _map_rebuild_kind (int k, _yrt_map_content_t * data, size_t cap) {
    _yrt_map_info_t * minfo = data-> minfo;
    size_t stride = data-> stride;

    uint8_t * ctrl = (uint8_t*) _yrt_i_gc_alloc_atomic (cap + MAP_GROUP_WIDTH);
    memset (ctrl, MAP_EMPTY, cap + MAP_GROUP_WIDTH);
    uint8_t * entries = (uint8_t*) _yrt_i_gc_alloc (cap * stride);

    for (size_t i = 0 ; i < data-> cap ; i++) {
        if (_map_is_full (data-> ctrl [i])) {
            uint8_t * slot = data-> entries + i * stride;
            uint64_t h = _map_key_hash (k, minfo, slot);
            size_t j = _map_find_insert_slot (ctrl, cap, h);

            _map_set_ctrl (ctrl, cap, j, _map_h2 (h));
            _yrt_i_gc_copy_new (entries + j * stride, slot, stride);
        }
    }

    _yrt_i_gc_store_ptr ((void**) &(data-> entries), entries);
    _yrt_i_gc_store_ptr ((void**) &(data-> ctrl), ctrl);
    data-> cap = cap;
    data-> loaded = data-> len;
}

#define MAP_REBUILD_FN(k) static void _map_rebuild_##k (_yrt_map_content_t * data, size_t cap) { _map_rebuild_kind (k, data, cap); }
#define MAP_REBUILD_ENTRY(k) [k] = _map_rebuild_##k,
MAP_KINDS (MAP_REBUILD_FN)
static void (* const _map_rebuilds []) (_yrt_map_content_t *, size_t) = { MAP_KINDS (MAP_REBUILD_ENTRY) };

static void _map_rebuild (_yrt_map_content_t * data, size_t cap) {
    _map_rebuilds [data-> keyKind] (data, cap);
}

/**
 * Make room for `items` entries: a table half full at most is rebuilt at its size, clearing its deleted slots,
 * another one grows
 */
static void _map_reserve (_yrt_map_content_t * data, size_t items) {
    size_t full = _map_capacity (data-> cap);
    if (items <= full / 2) {
        _map_rebuild (data, data-> cap);
    } else {
        _map_rebuild (data, _map_buckets_for (items > full + 1 ? items : full + 1));
    }
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ================================          DEFAULT MAP IMPL          ================================
 * ====================================================================================================
 * ====================================================================================================
 */

void _yrt_map_empty (_yrt_map_t * mp, _yrt_map_info_t * info) {
    _yrt_map_content_t * data = (_yrt_map_content_t*) _yrt_i_gc_alloc (sizeof (_yrt_map_content_t));
    data-> minfo = info;
    data-> stride = _map_stride (info);
    data-> keyKind = (size_t) _map_key_kind (info);
    _yrt_i_gc_store_ptr ((void**) &(mp-> data), data);
}

void _yrt_dup_map (_yrt_map_t * result, _yrt_map_info_t * info, _yrt_map_t * old) {
    _yrt_map_empty (result, info);
    if (old == NULL || old-> data == NULL || old-> data-> len == 0) {
        return;
    }

    _yrt_map_content_t * src = old-> data;
    _yrt_map_content_t * dst = result-> data;
    size_t size = src-> cap * dst-> stride;

    uint8_t * ctrl = (uint8_t*) _yrt_i_gc_alloc_atomic (src-> cap + MAP_GROUP_WIDTH);
    memcpy (ctrl, src-> ctrl, src-> cap + MAP_GROUP_WIDTH);
    uint8_t * entries = (uint8_t*) _yrt_i_gc_alloc (size);
    _yrt_i_gc_copy_new (entries, src-> entries, size);

    _yrt_i_gc_store_ptr ((void**) &(dst-> entries), entries);
    _yrt_i_gc_store_ptr ((void**) &(dst-> ctrl), ctrl);
    dst-> cap = src-> cap;
    dst-> len = src-> len;
    dst-> loaded = src-> loaded;
}

MAP_INLINE void _map_insert_kind (int k, _yrt_map_content_t * data, uint8_t * key, uint8_t * value) {
    _yrt_map_info_t * minfo = data-> minfo;
    size_t stride = data-> stride;
    uint64_t h = _map_key_hash (k, minfo, key);

    size_t i = SIZE_MAX;
    if (data-> cap != 0) {
        size_t found = _map_find_or_insert_slot (k, data, h, key, &i);
        if (found != SIZE_MAX) {
            _yrt_i_gc_store (data-> entries + found * stride + minfo-> keySize, value, minfo-> valueSize);
            return;
        }
    }

    if (data-> cap == 0 || (data-> ctrl [i] == MAP_EMPTY && data-> loaded >= _map_capacity (data-> cap))) {
        _map_reserve (data, data-> len + 1);
        i = _map_find_insert_slot (data-> ctrl, data-> cap, h);
    }

    if (data-> ctrl [i] == MAP_EMPTY) {
        data-> loaded += 1;
    }

    _map_set_ctrl (data-> ctrl, data-> cap, i, _map_h2 (h));
    data-> len += 1;

    uint8_t * slot = data-> entries + i * stride;
    _yrt_i_gc_store (slot, key, minfo-> keySize);
    _yrt_i_gc_store (slot + minfo-> keySize, value, minfo-> valueSize);
}

#define MAP_INSERT_FN(k) static void _map_insert_##k (_yrt_map_content_t * data, uint8_t * key, uint8_t * value) { _map_insert_kind (k, data, key, value); }
#define MAP_INSERT_ENTRY(k) [k] = _map_insert_##k,
MAP_KINDS (MAP_INSERT_FN)
static void (* const _map_inserts []) (_yrt_map_content_t *, uint8_t *, uint8_t *) = { MAP_KINDS (MAP_INSERT_ENTRY) };

void _yrt_map_insert (_yrt_map_t * mp, uint8_t * key, uint8_t * value) {
    _map_inserts [mp-> data-> keyKind] (mp-> data, key, value);
}

MAP_INLINE void _map_erase_kind (int k, _yrt_map_content_t * data, uint8_t * key) {
    uint64_t h = _map_key_hash (k, data-> minfo, key);
    size_t i = _map_find_index (k, data, h, key);
    if (i == SIZE_MAX) {
        return;
    }

    // a slot stays deleted if a probe may have passed it: a whole group around it is full
    size_t mask = data-> cap - 1;
    _map_bitmask_t before = _map_match_empty (_map_group_load (data-> ctrl + ((i - MAP_GROUP_WIDTH) & mask)));
    _map_bitmask_t after = _map_match_empty (_map_group_load (data-> ctrl + i));
    uint8_t c = MAP_DELETED;
    if (_map_leading_zeros (before) + _map_trailing_zeros (after) < MAP_GROUP_WIDTH) {
        c = MAP_EMPTY;
        data-> loaded -= 1;
    }

    _map_set_ctrl (data-> ctrl, data-> cap, i, c);
    data-> len -= 1;

    _yrt_i_gc_clear (data-> entries + i * data-> stride, data-> stride);

    if (data-> cap > 4 && data-> len * 100 < MAP_MIN_LOADED_FACTOR * _map_capacity (data-> cap)) {
        size_t cap = _map_buckets_for (data-> len * 2);
        if (cap < data-> cap) {
            _map_rebuild (data, cap);
        }
    }
}

#define MAP_ERASE_FN(k) static void _map_erase_##k (_yrt_map_content_t * data, uint8_t * key) { _map_erase_kind (k, data, key); }
#define MAP_ERASE_ENTRY(k) [k] = _map_erase_##k,
MAP_KINDS (MAP_ERASE_FN)
static void (* const _map_erases []) (_yrt_map_content_t *, uint8_t *) = { MAP_KINDS (MAP_ERASE_ENTRY) };

void _yrt_map_erase (_yrt_map_t * mp, uint8_t * key) {
    _yrt_map_content_t * data = mp-> data;
    if (data-> len == 0) {
        return;
    }

    _map_erases [data-> keyKind] (data, key);
}

MAP_INLINE uint8_t * _map_find_kind (int k, _yrt_map_content_t * data, uint8_t * key) {
    size_t i = _map_find_index (k, data, _map_key_hash (k, data-> minfo, key), key);
    if (i == SIZE_MAX) {
        return NULL;
    }

    return data-> entries + i * data-> stride + data-> minfo-> keySize;
}

#define MAP_FIND_FN(k) static uint8_t * _map_find_##k (_yrt_map_content_t * data, uint8_t * key) { return _map_find_kind (k, data, key); }
#define MAP_FIND_ENTRY(k) [k] = _map_find_##k,
MAP_KINDS (MAP_FIND_FN)
static uint8_t * (* const _map_finds []) (_yrt_map_content_t *, uint8_t *) = { MAP_KINDS (MAP_FIND_ENTRY) };

uint8_t * _yrt_map_find (_yrt_map_t * mp, uint8_t * key) {
    _yrt_map_content_t * data = mp-> data;
    if (data-> len == 0) {
        return NULL;
    }

    return _map_finds [data-> keyKind] (data, key);
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * =================================          MAP ITERATION          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * @returns: the index of the first full slot of `data` from `i`, its capacity if there is none
 */
static size_t _map_next_full (const _yrt_map_content_t * data, size_t i) {
    while (i < data-> cap && !_map_is_full (data-> ctrl [i])) {
        i += 1;
    }

    return i;
}

_yrt_map_iterator_t * _yrt_map_iter_begin (_yrt_map_t * mp) {
    if (mp == NULL || mp-> data == NULL || mp-> data-> len == 0) {
        return NULL;
    }

    _yrt_map_content_t * data = mp-> data;
    size_t i = _map_next_full (data, 0);
    _yrt_map_iterator_t * result = (_yrt_map_iterator_t*) _yrt_i_gc_alloc (sizeof (_yrt_map_iterator_t));

    _yrt_i_gc_store_ptr ((void**) &(result-> mp), mp);
    _yrt_i_gc_store_ptr ((void**) &(result-> current), data-> entries + i * data-> stride);
    result-> rootIndex = i;
    result-> notEnd = 1;

    return result;
}

uint8_t* _yrt_map_iter_key (_yrt_map_iterator_t * iter) {
    return iter-> current;
}

uint8_t* _yrt_map_iter_val (_yrt_map_iterator_t * iter) {
    return iter-> current + iter-> mp-> data-> minfo-> keySize;
}

uint8_t _yrt_map_iter_end (_yrt_map_iterator_t * iter) {
    if (iter == NULL) return 0;

    return iter-> notEnd;
}

void _yrt_map_iter_next (_yrt_map_iterator_t * iter) {
    if (iter == NULL || !iter-> notEnd) return;

    // the map may have been rebuilt by the body of the loop: the index is checked against its current capacity
    _yrt_map_content_t * data = iter-> mp-> data;
    size_t i = _map_next_full (data, iter-> rootIndex + 1);
    if (i < data-> cap) {
        _yrt_i_gc_store_ptr ((void**) &(iter-> current), data-> entries + i * data-> stride);
        iter-> rootIndex = i;
        return;
    }

    _yrt_i_gc_store_ptr ((void**) &(iter-> current), NULL);
    iter-> rootIndex = data-> cap;
    iter-> notEnd = 0;
}

void _yrt_map_iter_del (_yrt_map_iterator_t * iter) {
    (void) iter; // the collector frees it once unreachable
}

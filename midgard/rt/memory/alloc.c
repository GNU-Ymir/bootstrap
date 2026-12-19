#include <rt/memory/alloc.h>

#include <rt/utils/gc.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>


size_t _yrt_i_next_pow2 (size_t x) {
	if (x == 1) return 1;
	else {
		return (size_t) 1 << (64 - __builtin_clzll ((unsigned long long) (x - 1)));
	}
}

uint8_t* _yrt_alloc_block(size_t size) {
    return (uint8_t*) _yrt_i_gc_alloc (size);
}

// the largest small object of the collector, and its pages (core::nidhogg::state)
#define YRT_GC_MAX_SMALL 32768
#define YRT_GC_PAGE 8192

/**
 * @returns: the capacity of a slice of at least 'len' elements of 'size' bytes, grown from 'old':
 * a power of two while the block is a small object, else at least twice 'old', filling the pages
 * of the block once its header and the byte the collector adds past an object are counted
 * */
static size_t _yrt_i_slice_cap (size_t len, size_t old, size_t size) {
	size_t over = sizeof (_yrt_slice_blk_info_t) + 1;
	size_t cap = _yrt_i_next_pow2 (len);
	if (cap * size + over <= YRT_GC_MAX_SMALL) return cap;

	if (len < 2 * old) len = 2 * old;
	size_t pages = (len * size + over + YRT_GC_PAGE - 1) / YRT_GC_PAGE;
	return (pages * YRT_GC_PAGE - over) / size;
}

/**
 * Allocate in 'result' a slice of 'len' elements of 'size' bytes, grown from one of 'old' elements,
 * in a block never scanned if 'noscan'
 * */
static void _yrt_i_alloc_slice (_yrt_slice_t * result, size_t len, size_t old, size_t size, uint8_t noscan) {
	_yrt_slice_t res;
	if (len == 0) {
		memset (&res, 0, sizeof (_yrt_slice_t));
		_yrt_i_gc_store (result, &res, sizeof (_yrt_slice_t));
		return;
	}

	size_t allocLen = _yrt_i_slice_cap (len, old, size);
	size_t allocSize = allocLen * size;
	size_t blockSize = allocSize + sizeof (_yrt_slice_blk_info_t);
	uint8_t* x = (uint8_t*) (noscan ? _yrt_i_gc_alloc_atomic (blockSize) : _yrt_i_gc_alloc (blockSize));
	_yrt_slice_blk_info_t * blk = (_yrt_slice_blk_info_t*) (x);

	blk-> cap = allocLen;
	blk-> len = len;

	res.len = len;
	res.data = x + sizeof (_yrt_slice_blk_info_t);
	res.blk_info = blk;
	_yrt_i_gc_store (result, &res, sizeof (_yrt_slice_t));
}

/**
 * Copy the 'size' bytes at 'src' into the new memory at 'dst', shading what they point to unless
 * they hold no pointer ('noscan')
 * */
static inline void _yrt_i_copy_new (void * dst, const void * src, size_t size, uint8_t noscan) {
	if (noscan) memcpy (dst, src, size);
	else _yrt_i_gc_copy_new (dst, src, size);
}

/**
 * Store the 'size' bytes at 'src' into the memory at 'dst', through the write barrier unless they
 * hold no pointer ('noscan')
 * */
static inline void _yrt_i_store_elems (void * dst, const void * src, size_t size, uint8_t noscan) {
	if (noscan) memmove (dst, src, size);
	else _yrt_i_gc_store (dst, src, size);
}

/**
 * @returns: 1 iif the block of the slice 's' is one of the collector never scanned
 * */
static uint8_t _yrt_i_slice_noscan (_yrt_slice_t * s) {
	return s-> blk_info != NULL && _yrt_nh_noscan (s-> blk_info);
}

void _yrt_alloc_slice_no_set (_yrt_slice_t * result, size_t len, size_t size) {
	_yrt_i_alloc_slice (result, len, 0, size, 0);
}

void _yrt_alloc_slice_no_set_noscan (_yrt_slice_t * result, size_t len, size_t size) {
	_yrt_i_alloc_slice (result, len, 0, size, 1);
}

/**
 * Allocate in 'result' a slice of 'len' copies of the element of 'size' bytes at 'addr', in a
 * block never scanned if 'noscan'
 * */
static void _yrt_i_alloc_slice_set (_yrt_slice_t * result, uint8_t * addr, size_t len, size_t size, uint8_t noscan) {
	_yrt_i_alloc_slice (result, len, 0, size, noscan);
	uint8_t * x = result-> data;

	// every element is a copy of the one at 'addr', and a block allocated while the collector
	// marks is never scanned
	if (!noscan && _yrt_i_gc_marking ()) _yrt_nh_shade_range (addr, size);

    if (len <= 1024 || size > 1024) {
        for (size_t i = 0 ; i < len ; i++) {
            memcpy (x + (i * size), addr, size);
        }
    } else {
        uint8_t * copyBuf = malloc (1024 * size);
        for (size_t i = 0 ; i < 1024 ; i++) {
            memcpy (copyBuf + (i * size), addr, size);
        }

        size_t rest = len % 1024;
        size_t aligned = len - rest;

        for (size_t i = 0 ; i < aligned ; i += 1024) {
            memcpy (x + (i * size), copyBuf, size * 1024);
        }

        if (rest != 0) {
            memcpy (x + (aligned * size), copyBuf, rest * size);
        }

        free (copyBuf);
    }
}

void _yrt_alloc_slice (_yrt_slice_t * result, uint8_t * addr, size_t len, size_t size) {
	_yrt_i_alloc_slice_set (result, addr, len, size, 0);
}

void _yrt_alloc_slice_noscan (_yrt_slice_t * result, uint8_t * addr, size_t len, size_t size) {
	_yrt_i_alloc_slice_set (result, addr, len, size, 1);
}

/**
 * Concatenate 'left' and 'right' into 'result', in a block never scanned if 'noscan'
 * */
static void _yrt_i_concat_slices (_yrt_slice_t * result, _yrt_slice_t * left, _yrt_slice_t * right, size_t size, uint8_t noscan) {
	// filled aside: 'result' may be one of the parts
	_yrt_slice_t res;
	_yrt_i_alloc_slice (&res, left-> len + right-> len, 0, size, noscan);
	_yrt_i_copy_new (res.data, left-> data, left-> len * size, noscan);
	_yrt_i_copy_new ((uint8_t*) res.data + (left-> len * size), right-> data, right-> len * size, noscan);
	_yrt_i_gc_store (result, &res, sizeof (_yrt_slice_t));
}

void _yrt_concat_slices (_yrt_slice_t * result, _yrt_slice_t * left, _yrt_slice_t * right, size_t size) {
	_yrt_i_concat_slices (result, left, right, size, 0);
}

void _yrt_concat_slices_noscan (_yrt_slice_t * result, _yrt_slice_t * left, _yrt_slice_t * right, size_t size) {
	_yrt_i_concat_slices (result, left, right, size, 1);
}

/**
 * Concatenate the 'nb' slices of 'parts' into 'result', in a block never scanned if 'noscan'
 * */
static void _yrt_i_concat_slices_n (_yrt_slice_t * result, _yrt_slice_t * parts, size_t nb, size_t size, uint8_t noscan) {
	size_t len = 0;
	for (size_t i = 0 ; i < nb ; i++) {
		len += parts [i].len;
	}

	// filled aside: 'result' may be one of the parts
	_yrt_slice_t res;
	_yrt_i_alloc_slice (&res, len, 0, size, noscan);

	uint8_t * out = (uint8_t*) res.data;
	for (size_t i = 0 ; i < nb ; i++) {
		if (parts [i].len == 0) continue;
		_yrt_i_copy_new (out, parts [i].data, parts [i].len * size, noscan);
		out += parts [i].len * size;
	}

	_yrt_i_gc_store (result, &res, sizeof (_yrt_slice_t));
}

void _yrt_concat_slices_n (_yrt_slice_t * result, _yrt_slice_t * parts, size_t nb, size_t size) {
	_yrt_i_concat_slices_n (result, parts, nb, size, 0);
}

void _yrt_concat_slices_n_noscan (_yrt_slice_t * result, _yrt_slice_t * parts, size_t nb, size_t size) {
	_yrt_i_concat_slices_n (result, parts, nb, size, 1);
}

/**
 * Append the elements of 'right' to 'result', reallocated in a block never scanned if 'noscan'
 * */
static void _yrt_i_append_slice (_yrt_slice_t * result, _yrt_slice_t * right, size_t size, uint8_t noscan) {
	// read before growing: 'right' may be 'result' itself
	size_t rlen = right-> len;
	void * rdata = right-> data;

	uint8_t * out = _yrt_i_grow_slice (result, rlen, size, noscan);
	_yrt_i_store_elems (out, rdata, rlen * size, noscan);
}

void _yrt_append_slice (_yrt_slice_t * result, _yrt_slice_t * right, size_t size) {
	_yrt_i_append_slice (result, right, size, 0);
}

void _yrt_append_slice_noscan (_yrt_slice_t * result, _yrt_slice_t * right, size_t size) {
	_yrt_i_append_slice (result, right, size, 1);
}

uint8_t* _yrt_i_grow_slice (_yrt_slice_t * result, size_t len, size_t size, uint8_t noscan) {
	size_t oldLen = result-> len;
	uint8_t * tail = (uint8_t*) result-> data + (oldLen * size);

	if (len == 0) return tail;

	uint8_t inPlace = (result-> blk_info != NULL);
	if (inPlace) { // the slice must end where the block does, and the block must have room left
		uint8_t * end = ((uint8_t*) result-> blk_info) + sizeof (_yrt_slice_blk_info_t) + (result-> blk_info-> len * size);
		inPlace = (end == tail) && (result-> blk_info-> len + len <= result-> blk_info-> cap);
	}

	if (!inPlace) {
		void * oldData = result-> data;
		_yrt_i_alloc_slice (result, oldLen + len, oldLen, size, noscan);
		_yrt_i_copy_new (result-> data, oldData, oldLen * size, noscan);

		return (uint8_t*) result-> data + (oldLen * size);
	}

	result-> blk_info-> len += len;
	result-> len += len;

	return tail;
}

void _yrt_grow_slice (_yrt_slice_t * result, _yrt_slice_t * appended, size_t len, size_t size) {
	uint8_t * out = _yrt_i_grow_slice (result, len, size, _yrt_i_slice_noscan (result));

	_yrt_slice_t res;
	res.len = len;
	res.data = out;
	res.blk_info = result-> blk_info;
	_yrt_i_gc_store (appended, &res, sizeof (_yrt_slice_t));
}

static uint8_t _yrt_i_slice_ends_block (_yrt_slice_t * s, size_t size) {
	if (s-> blk_info == NULL) return 0;
	uint8_t * end = ((uint8_t*) s-> blk_info) + sizeof (_yrt_slice_blk_info_t) + (s-> blk_info-> len * size);
	return end == ((uint8_t*) s-> data) + (s-> len * size);
}

static void _yrt_i_realloc_slice (_yrt_slice_t * s, size_t cap, size_t size) {
	_yrt_slice_t res;
	size_t blockSize = cap * size + sizeof (_yrt_slice_blk_info_t);
	uint8_t noscan = _yrt_i_slice_noscan (s);
	uint8_t* x = (uint8_t*) (noscan ? _yrt_i_gc_alloc_atomic (blockSize) : _yrt_i_gc_alloc (blockSize));
	_yrt_slice_blk_info_t * blk = (_yrt_slice_blk_info_t*) (x);

	blk-> cap = cap;
	blk-> len = s-> len;

	res.len = s-> len;
	res.data = x + sizeof (_yrt_slice_blk_info_t);
	res.blk_info = blk;
	_yrt_i_copy_new (res.data, s-> data, s-> len * size, noscan);
	_yrt_i_gc_store (s, &res, sizeof (_yrt_slice_t));
}

size_t _yrt_slice_capacity (_yrt_slice_t * s, size_t size) {
	if (!_yrt_i_slice_ends_block (s, size)) return s-> len;
	return s-> len + (s-> blk_info-> cap - s-> blk_info-> len);
}

void _yrt_reserve_slice (_yrt_slice_t * s, size_t cap, size_t size) {
	if (_yrt_slice_capacity (s, size) >= cap) return;
	_yrt_i_realloc_slice (s, cap, size);
}

void _yrt_shrink_slice (_yrt_slice_t * s, size_t size) {
	if (s-> blk_info == NULL || s-> blk_info-> cap == s-> len) return;
	if (s-> len == 0) {
		_yrt_slice_t res;
		memset (&res, 0, sizeof (_yrt_slice_t));
		_yrt_i_gc_store (s, &res, sizeof (_yrt_slice_t));
		return;
	}

	_yrt_i_realloc_slice (s, s-> len, size);
}

void _yrt_truncate_slice (_yrt_slice_t * s, size_t len, size_t size) {
	if (len >= s-> len) return;
	if (_yrt_i_slice_ends_block (s, size)) {
		s-> blk_info-> len -= (s-> len - len);
	}

	s-> len = len;
}

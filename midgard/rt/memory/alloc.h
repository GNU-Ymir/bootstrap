#ifndef ALLOCS_H_
#define ALLOCS_H_

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ==================================          BASIC ALLOCS          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

#include <rt/memory/types.h>

/**
 * Compute the new power of 2
 * @params:
 *   - x: an arbitrary number
 * @returns: the closest power of two to 'x'
 *  */
size_t _yrt_i_next_pow2 (size_t x);

/**
 * Allocate a new array and set the values of each element
 * @info: allocation made with the gc
 */
void _yrt_alloc_slice (_yrt_slice_t * result, uint8_t * addr, size_t len, size_t size);

/**
 * Allocate a new array and keep the memory as it is
 * @info: allocation made wit the gc
 *  */
void _yrt_alloc_slice_no_set (_yrt_slice_t * result, size_t len, size_t size);

/**
 * The functions of a slice suffixed _noscan do what the one of their name does, their elements
 * holding no pointer: the block they allocate is never scanned by the collector
 * */
void _yrt_alloc_slice_noscan (_yrt_slice_t * result, uint8_t * addr, size_t len, size_t size);
void _yrt_alloc_slice_no_set_noscan (_yrt_slice_t * result, size_t len, size_t size);
void _yrt_concat_slices_noscan (_yrt_slice_t * result, _yrt_slice_t * left, _yrt_slice_t * right, size_t size);
void _yrt_concat_slices_n_noscan (_yrt_slice_t * result, _yrt_slice_t * parts, size_t nb, size_t size);
void _yrt_append_slice_noscan (_yrt_slice_t * result, _yrt_slice_t * right, size_t size);

/**
 * Allocate a new block without setting the data
 * @info: allocation made with the gc
 */
uint8_t* _yrt_alloc_block (size_t size);

/**
 * Concatenate two slices
 *  */
void _yrt_concat_slices (_yrt_slice_t * result, _yrt_slice_t * left, _yrt_slice_t * right, size_t size);

/**
 * Concatenate the 'nb' slices of 'parts', in order, into a single allocation
 *  */
void _yrt_concat_slices_n (_yrt_slice_t * result, _yrt_slice_t * parts, size_t nb, size_t size);

/**
 * Append elements at the end of a slice
 *  */
void _yrt_append_slice (_yrt_slice_t * result, _yrt_slice_t * right, size_t size);

/**
 * Extend a slice by 'len' uninitialized elements, holding no pointer if 'noscan'
 * @returns: the address of the first appended element
 * @info: reallocates with the gc when the block has no room left
 *  */
uint8_t* _yrt_i_grow_slice (_yrt_slice_t * result, size_t len, size_t size, uint8_t noscan);

/**
 * Extend a slice by 'len' uninitialized elements, and view them
 * @params:
 *   - result: the slice to extend
 *   - appended: set to a view of the appended elements, for the caller to fill
 *  */
void _yrt_grow_slice (_yrt_slice_t * result, _yrt_slice_t * appended, size_t len, size_t size);

/**
 * @returns: the number of elements the slice holds before an append reallocates it
 * @info: a slice ending before the end of its block reallocates on any append, its capacity is its length
 *  */
size_t _yrt_slice_capacity (_yrt_slice_t * s, size_t size);

/**
 * Reallocate the slice into a block of 'cap' elements, unless its capacity is already 'cap' or more
 *  */
void _yrt_reserve_slice (_yrt_slice_t * s, size_t cap, size_t size);

/**
 * Reallocate the slice into a block of exactly its length, unless its block has no room to spare
 *  */
void _yrt_shrink_slice (_yrt_slice_t * s, size_t size);

/**
 * Shorten the slice to 'len' elements, the block keeping the room of the others for the next appends
 * @info: a slice longer than 'len' viewing the same block sees these appends replace its last elements
 *  */
void _yrt_truncate_slice (_yrt_slice_t * s, size_t len, size_t size);


#endif // ALLOCS_H_

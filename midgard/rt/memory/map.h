#ifndef MAP_H_
#define MAP_H_

#include <rt/memory/types.h>

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ================================          DEFAULT MAP IMPL          ================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * Create an empty map
 * @params:
 *    - mp: the map to init
 *    - info: the information about the types in the map
 */
void _yrt_map_empty (_yrt_map_t * mp, _yrt_map_info_t * info);

/**
 * Create a new map from a copy of an old map
 * @params:
 *    - result: the result map
 *    - info: the information about the types in the map
 *    - old: the old map to copy
 */
void _yrt_dup_map (_yrt_map_t * result, _yrt_map_info_t * info, _yrt_map_t *old);

/**
 * Insert an element into the map
 * @params:
 *    - mp: the map in which the insertion is made
 *    - key: the data of the key
 *    - value: the data of the value
 */
void _yrt_map_insert (_yrt_map_t * mp, uint8_t * key, uint8_t * value);

/**
 * Erase a key from the map, if it holds it
 */
void _yrt_map_erase (_yrt_map_t * mp, uint8_t * key);

/**
 * Lookup a key in the map
 * @params:
 *    - mp: the map
 *    - key: the key to find
 * @returns: the value of the key, valid until the next insertion or erasure, NULL if the map does not hold it
 */
uint8_t * _yrt_map_find (_yrt_map_t * mp, uint8_t * key);



/*!
 * ====================================================================================================
 * ====================================================================================================
 * =================================          MAP ITERATION          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

/**
 * Create a new iterator over a map, GC allocated: a loop suspended by a yield may never release it
 */
_yrt_map_iterator_t * _yrt_map_iter_begin (_yrt_map_t * mp);

/**
 * Extract the key pointed by the current iteration
 */
uint8_t* _yrt_map_iter_key (_yrt_map_iterator_t * iter);

/**
 * Extract the value pointed by the current iteration
 */
uint8_t* _yrt_map_iter_val (_yrt_map_iterator_t * iter);

/**
 * Increment the iterator and go to the next element
 */
void _yrt_map_iter_next (_yrt_map_iterator_t * iter);

/**
 * Free the allocated iterator eagerly, before the GC would
 */
void _yrt_map_iter_del (_yrt_map_iterator_t * iter);

#endif // MAP_H_

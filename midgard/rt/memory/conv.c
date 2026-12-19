#include <rt/memory/conv.h>


#include <rt/utils/gc.h>
#include <rt/memory/alloc.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ======================================          HASH          ======================================
 * ====================================================================================================
 * ====================================================================================================
 */

uint64_t _yrt_ptr_to_u64 (void * x) {
	return (uint64_t) (uintptr_t) x;
}

uint64_t _yrt_dg_to_u64 (_yrt_delegate_t dg) {
    uint64_t p = 31;
    uint64_t m = 1000000009;
    uint64_t res = 0;
    uint64_t p_pow = 1;

    res = (res + ((uint64_t) (uintptr_t) (dg.closure) + 1) * p_pow) % m;
    p_pow = (p_pow * p) % m;
    res = (res + ((uint64_t) (uintptr_t) (dg.func) + 1) * p_pow) % m;

    return res;
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ================================          FLOAT TO STRING          =================================
 * ====================================================================================================
 * ====================================================================================================
 */


/**
 * Drop the null char written by snprintf from the length of a slice, so that it is not part of
 * the string as it is seen from Ymir. The byte itself is left in the block, only the lengths
 * shrink, so the slice still grows in place on an append.
 */
static void _yrt_drop_null_char (_yrt_slice_t * slice) {
	if (slice-> len == 0) return;

	slice-> len -= 1;
	slice-> blk_info-> len = slice-> len;
}
_yrt_slice_t  _yrt_f32_to_string (float f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*f", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*f", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

_yrt_slice_t  _yrt_f64_to_string (double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*lf", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*lf", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

_yrt_slice_t  _yrt_f80_to_string (long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Lf", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*Lf", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

_yrt_slice_t  _yrt_fsize_to_string (long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Lf", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*Lf", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ==============================          FLOAT EXP TO STRING          ===============================
 * ====================================================================================================
 * ====================================================================================================
 */

_yrt_slice_t  _yrt_f32_to_string_exp (float f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*e", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*e", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

_yrt_slice_t  _yrt_f64_to_string_exp (double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*le", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*le", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

_yrt_slice_t  _yrt_f80_to_string_exp (long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Le", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*Le", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

_yrt_slice_t  _yrt_fsize_to_string_exp (long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Le", prec, f);

	_yrt_slice_t result;
	_yrt_alloc_slice_no_set_noscan (&result, nb + 1, 1);	 // + 1 for the null char
    snprintf (result.data, nb+1, "%.*Le", prec, f);
    _yrt_drop_null_char (&result);

    return result;
}

void _yrt_append_f32_to_string (_yrt_slice_t * res, float f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*f", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*f", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_f64_to_string (_yrt_slice_t * res, double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*lf", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*lf", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_f80_to_string (_yrt_slice_t * res, long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Lf", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*Lf", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_fsize_to_string (_yrt_slice_t * res, long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Lf", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*Lf", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_f32_to_string_exp (_yrt_slice_t * res, float f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*e", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*e", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_f64_to_string_exp (_yrt_slice_t * res, double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*le", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*le", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_f80_to_string_exp (_yrt_slice_t * res, long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Le", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*Le", prec, f);
    _yrt_drop_null_char (res);
}

void _yrt_append_fsize_to_string_exp (_yrt_slice_t * res, long double f, uint32_t prec) {
    int nb = snprintf (NULL, 0, "%.*Le", prec, f);

    uint8_t * out = _yrt_i_grow_slice (res, nb + 1, 1, 1);	 // + 1 for the null char
    snprintf ((char*) out, nb + 1, "%.*Le", prec, f);
    _yrt_drop_null_char (res);
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ================================          STRING TO FLOAT          =================================
 * ====================================================================================================
 * ====================================================================================================
 */


/**
 * Copy the literal of a slice into a null terminated string, that is `local` if it fits in it.
 * Returns NULL for a literal strto* would accept but a Ymir float literal cannot be: an empty one,
 * or one starting with a whitespace.
 */
static char * _yrt_float_literal (_yrt_slice_t arr, char * local, size_t size) {
    if (arr.len == 0 || isspace ((unsigned char) ((char*) arr.data) [0])) return NULL;

    char * str = arr.len < size ? local : malloc (arr.len + 1);
    if (str == NULL) return NULL;

    memcpy (str, arr.data, arr.len);
    str [arr.len] = '\0';
    return str;
}

#define _YRT_STRING_TO_FLOAT(T, strtoT)                             \
    char local [64];                                                \
    char * str = _yrt_float_literal (arr, local, sizeof (local));   \
    if (str == NULL) {                                              \
        *succ = 0;                                                  \
        return 0;                                                   \
    }                                                               \
                                                                    \
    char * end;                                                     \
    errno = 0;                                                      \
    T res = strtoT (str, &end);                                     \
    *succ = (errno != ERANGE) && end == (str + arr.len);            \
                                                                    \
    if (str != local) free (str);                                   \
    return res;

float _yrt_string_to_f32 (_yrt_slice_t arr, uint8_t * succ) {
    _YRT_STRING_TO_FLOAT (float, strtof)
}

double _yrt_string_to_f64 (_yrt_slice_t arr, uint8_t * succ) {
    _YRT_STRING_TO_FLOAT (double, strtod)
}

long double _yrt_string_to_f80 (_yrt_slice_t arr, uint8_t * succ) {
    _YRT_STRING_TO_FLOAT (long double, strtold)
}

long double _yrt_string_to_fsize (_yrt_slice_t arr, uint8_t * succ) {
    _YRT_STRING_TO_FLOAT (long double, strtold)
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * ================================          UTF CONVERSIONS          =================================
 * ====================================================================================================
 * ====================================================================================================
 */

char* _yrt_i_to_utf8 (unsigned int code, char chars[5], int * nb) {
    if (code <= 0x7F) {
		chars[0] = (code & 0x7F); chars[1] = '\0';
		*nb = 1;
    } else if (code <= 0x7FF) {
		// one continuation byte
		chars[1] = 0x80 | (code & 0x3F); code = (code >> 6);
		chars[0] = 0xC0 | (code & 0x1F);
		chars[2] = '\0';
		*nb = 2;
    } else if (code <= 0xFFFF) {
		// two continuation bytes
		chars[2] = 0x80 | (code & 0x3F); code = (code >> 6);
		chars[1] = 0x80 | (code & 0x3F); code = (code >> 6);
		chars[0] = 0xE0 | (code & 0xF); chars[3] = '\0';
		*nb = 3;
    } else if (code <= 0x10FFFF) {
		// three continuation bytes
		chars[3] = 0x80 | (code & 0x3F); code = (code >> 6);
		chars[2] = 0x80 | (code & 0x3F); code = (code >> 6);
		chars[1] = 0x80 | (code & 0x3F); code = (code >> 6);
		chars[0] = 0xF0 | (code & 0x7); chars[4] = '\0';
		*nb = 4;
    } else {
		// unicode replacement character
		chars[2] = 0xEF; chars[1] = 0xBF; chars[0] = 0xBD;
		chars[3] = '\0';
		*nb = 3;
    }
    return chars;
}

size_t _yrt_i_utf8_codepoint_size (char c) {
    if((c & 0b10000000) == 0) {
		return 1;
    }

    if((c & 0b11100000) == 0b11000000) {
		return 2;
    }

    if((c & 0b11110000) == 0b11100000) {
		return 3;
    }

    return 4;
}

/*!
 * ====================================================================================================
 * ====================================================================================================
 * =================================          UTF8 TO UTF32          ==================================
 * ====================================================================================================
 * ====================================================================================================
 */

uint32_t _yrt_i_to_utf32 (char* text, size_t * byte_count) {
    *byte_count = _yrt_i_utf8_codepoint_size(text[0]);

    uint a = 0, b = 0, c = 0, d = 0;
    uint a_mask, b_mask, c_mask, d_mask;
    a_mask = b_mask = c_mask = d_mask = 0b00111111;

    switch(*byte_count) {
    case 4 : {
		a = text [0]; b = text [1]; c = text [2]; d = text [3];
		a_mask = 0b00000111;
    } break;
    case 3 : {
		b = text [0]; c = text [1]; d = text [2];
		b_mask = 0b00001111;
    } break;
    case 2 : {
		c = text [0]; d = text [1];
		c_mask = 0b00011111;
    } break;

    case 1 : {
		d = text [0];
		d_mask = 0b01111111;
    } break;
    }

    uint b0 = a & a_mask;
    uint b1 = b & b_mask;
    uint b2 = c & c_mask;
    uint b3 = d & d_mask;
    return ((b0 << 18) | (b1 << 12) | (b2 << 6) | b3);
}



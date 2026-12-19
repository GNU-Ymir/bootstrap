#include <rt/utils/demangle.h>
#include <rt/memory/alloc.h>
#include <stdio.h>


// _Y4core5array10OutOfArray4selfFxP24x4core5array10OutOfArrayZxP24x4core5array10OutOfArray0

int _yrt_i_demangle_number (char * data, int * current) {
    int nb = 0;
    while (*data >= '0' && *data <= '9') {
		*current += 1;
		nb = nb * 10 + (*data - '0');
		data ++;
    }

    return nb;
}
					  
_yrt_slice_t _yrt_i_demangle_symbol (char * data, size_t len) {

    if (len <= 2 || data [0] != '_' || data [1] != 'Y') {
		return _yrt_i_str_create_len (data, len);
	}

	_yrt_slice_t ret = _yrt_i_str_empty ();
    int current = 2;
    int i = 0;
    while (current < len) {

		int nb = _yrt_i_demangle_number (data + current, &current);
		if (nb != 0 && nb + current < len) {
			if (i != 0) {
				_yrt_slice_t tmp = _yrt_i_str_create ("::");
				_yrt_append_slice_noscan (&ret, &tmp, sizeof (uint8_t));
			}

            _yrt_slice_t tmp = _yrt_i_str_copy_len (data + current, nb);
            _yrt_append_slice_noscan (&ret, &tmp, sizeof (uint8_t));

            current += nb;
            i += 1;
		} else break;
    }

    if (current < len && (data [current] == 'F' || data [current] == 'M' || data [current] == 'C' || data [current] == 'T')) {
		_yrt_slice_t tmp = _yrt_i_str_create (" (...)");
		_yrt_append_slice_noscan (&ret, &tmp, sizeof (uint8_t));
    } 
    
    return ret;    
}

_yrt_slice_t _yrt_i_demangle_symbol_to_slice (char * data, size_t len) {
    return _yrt_i_demangle_symbol (data, len);
}

_yrt_slice_t _yrt_i_mangle_path (_yrt_slice_t data) {
    _yrt_slice_t str = _yrt_i_str_empty ();
    int current = 0;
    int start = 0;
    int i = 0;
    while (i < data.len) {
		if (((uint8_t*) data.data) [i] == ':') {
			_yrt_slice_t tmp = _yrt_i_str_from_int (current);
			_yrt_append_slice_noscan (&str, &tmp, sizeof (uint8_t));

			tmp = _yrt_i_str_create_len (data.data + start, current);
			_yrt_append_slice_noscan (&str, &tmp, sizeof (uint8_t));
			start += current + 2; // skip ::
			current = 0;
			i += 1;
		} else if (((uint8_t*) data.data) [i] != '\0') {
			current += 1;
		}

		i += 1;
    }

    if (current != 0) {
		_yrt_slice_t tmp = _yrt_i_str_from_int (current);
		_yrt_append_slice_noscan (&str, &tmp, sizeof (uint8_t));

		tmp = _yrt_i_str_create_len (data.data + start, current);
		_yrt_append_slice_noscan (&str, &tmp, sizeof (uint8_t));
    }

	return str;
}

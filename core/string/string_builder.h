/**************************************************************************/
/*  string_builder.h                                                      */

#pragma once

#include "core/containers/local_vector.h"
#include "core/string/ustring.h"

class StringBuilder {
	uint32_t string_length = 0;

	LocalVector<String> strings;
	LocalVector<const char *> c_strings;

	// -1 means it's a Orblit String
	// a natural number means C string.
	LocalVector<int32_t> appended_strings;

public:
	StringBuilder &append(const String &in_string_arg);
	StringBuilder &append(const char *in_cstring);

	_FORCE_INLINE_ StringBuilder &operator+(const String &in_string_arg) {
		return append(in_string_arg);
	}

	_FORCE_INLINE_ StringBuilder &operator+(const char *in_cstring) {
		return append(in_cstring);
	}

	_FORCE_INLINE_ void operator+=(const String &in_string_arg) {
		append(in_string_arg);
	}

	_FORCE_INLINE_ void operator+=(const char *in_cstring) {
		append(in_cstring);
	}

	_FORCE_INLINE_ int num_strings_appended() const {
		return appended_strings.size();
	}

	_FORCE_INLINE_ uint32_t get_string_length() const {
		return string_length;
	}

	String as_string() const;

	_FORCE_INLINE_ operator String() const {
		return as_string();
	}
};

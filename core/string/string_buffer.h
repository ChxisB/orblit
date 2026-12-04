/**************************************************************************/
/*  string_buffer.h                                                       */

#pragma once

#include "core/math/math_funcs_binary.h"
#include "core/string/print_string.h"
#include "core/string/ustring.h"

template <int SHORT_BUFFER_SIZE = 64>
class StringBuffer {
	char32_t short_buffer[SHORT_BUFFER_SIZE];
	String buffer;
	int string_length = 0;

	_FORCE_INLINE_ char32_t *current_buffer_ptr() {
		return static_cast<String &>(buffer).is_empty() ? short_buffer : buffer.ptrw();
	}

public:
	StringBuffer &append(char32_t in_char);
	StringBuffer &append(const String &in_string_arg);
	StringBuffer &append(const char *in_str);
	StringBuffer &append(const char32_t *in_str, int in_clip_to_len = -1);

	_FORCE_INLINE_ void operator+=(char32_t in_char) {
		append(in_char);
	}

	_FORCE_INLINE_ void operator+=(const String &in_string_arg) {
		append(in_string_arg);
	}

	_FORCE_INLINE_ void operator+=(const char *in_str) {
		append(in_str);
	}

	_FORCE_INLINE_ void operator+=(const char32_t *in_str) {
		append(in_str);
	}

	StringBuffer &reserve(int in_size_arg);

	int length() const;

	String as_string();

	double as_double();
	int64_t as_int();

	_FORCE_INLINE_ operator String() {
		return as_string();
	}
};

template <int SHORT_BUFFER_SIZE>
StringBuffer<SHORT_BUFFER_SIZE> &StringBuffer<SHORT_BUFFER_SIZE>::append(char32_t in_char) {
	reserve(string_length + 2);
	current_buffer_ptr()[string_length++] = in_char;
	return *this;
}

template <int SHORT_BUFFER_SIZE>
StringBuffer<SHORT_BUFFER_SIZE> &StringBuffer<SHORT_BUFFER_SIZE>::append(const String &in_string_arg) {
	return append(in_string_arg.get_data());
}

template <int SHORT_BUFFER_SIZE>
StringBuffer<SHORT_BUFFER_SIZE> &StringBuffer<SHORT_BUFFER_SIZE>::append(const char *in_str) {
	int len = strlen(in_str);
	reserve(string_length + len + 1);

	char32_t *buf = current_buffer_ptr();
	for (const char *c_ptr = in_str; *c_ptr; ++c_ptr) {
		buf[string_length++] = *c_ptr;
	}
	return *this;
}

template <int SHORT_BUFFER_SIZE>
StringBuffer<SHORT_BUFFER_SIZE> &StringBuffer<SHORT_BUFFER_SIZE>::append(const char32_t *in_str, int in_clip_to_len) {
	int len = 0;
	while ((in_clip_to_len < 0 || len < in_clip_to_len) && in_str[len]) {
		++len;
	}
	reserve(string_length + len + 1);
	memcpy(&(current_buffer_ptr()[string_length]), in_str, len * sizeof(char32_t));
	string_length += len;

	return *this;
}

template <int SHORT_BUFFER_SIZE>
StringBuffer<SHORT_BUFFER_SIZE> &StringBuffer<SHORT_BUFFER_SIZE>::reserve(int in_size_arg) {
	if (in_size_arg <= SHORT_BUFFER_SIZE || in_size_arg <= buffer.size()) {
		if (in_size_arg < length()) {
			PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
		}
		return *this;
	}

	bool need_copy = string_length > 0 && buffer.is_empty();
	buffer.resize_uninitialized(Math::next_power_of_2((uint32_t)in_size_arg));
	if (need_copy) {
		memcpy(buffer.ptrw(), short_buffer, string_length * sizeof(char32_t));
	}

	return *this;
}

template <int SHORT_BUFFER_SIZE>
int StringBuffer<SHORT_BUFFER_SIZE>::length() const {
	return string_length;
}

template <int SHORT_BUFFER_SIZE>
String StringBuffer<SHORT_BUFFER_SIZE>::as_string() {
	current_buffer_ptr()[string_length] = '\0';
	if (buffer.is_empty()) {
		return String(short_buffer);
	} else {
		buffer.resize_uninitialized(string_length + 1);
		return buffer;
	}
}

template <int SHORT_BUFFER_SIZE>
double StringBuffer<SHORT_BUFFER_SIZE>::as_double() {
	current_buffer_ptr()[string_length] = '\0';
	return String::to_float(current_buffer_ptr());
}

template <int SHORT_BUFFER_SIZE>
int64_t StringBuffer<SHORT_BUFFER_SIZE>::as_int() {
	current_buffer_ptr()[string_length] = '\0';
	return String::to_int(current_buffer_ptr());
}

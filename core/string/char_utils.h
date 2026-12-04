/**************************************************************************/
/*  char_utils.h                                                          */

#pragma once

#include "core/typedefs.h"

static constexpr char hex_char_table_upper[16] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F' };
static constexpr char hex_char_table_lower[16] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f' };

struct CharRange {
	char32_t start;
	char32_t end;
};

extern const CharRange xid_start[];
extern const int xid_start_size;
extern const CharRange xid_continue[];
extern const int xid_continue_size;
extern const CharRange uppercase_letter[];
extern const int uppercase_letter_size;
extern const CharRange lowercase_letter[];
extern const int lowercase_letter_size;
extern const CharRange unicode_letter[];
extern const int unicode_letter_size;

#define BSEARCH_CHAR_RANGE(m_array, m_size) \
	int low = 0; \
	int high = m_size - 1; \
	int middle = (low + high) / 2; \
\
	while (low <= high) { \
		if (in_char < m_array[middle].start) { \
			high = middle - 1; \
		} else if (in_char > m_array[middle].end) { \
			low = middle + 1; \
		} else { \
			return true; \
		} \
\
		middle = (low + high) / 2; \
	} \
\
	return false

inline bool is_unicode_identifier_start(char32_t in_char) {
	BSEARCH_CHAR_RANGE(xid_start, xid_start_size);
}

inline bool is_unicode_identifier_continue(char32_t in_char) {
	BSEARCH_CHAR_RANGE(xid_continue, xid_continue_size);
}

inline bool is_unicode_upper_case(char32_t in_char) {
	BSEARCH_CHAR_RANGE(uppercase_letter, uppercase_letter_size);
}

inline bool is_unicode_lower_case(char32_t in_char) {
	BSEARCH_CHAR_RANGE(lowercase_letter, lowercase_letter_size);
}

inline bool is_unicode_letter(char32_t in_char) {
	BSEARCH_CHAR_RANGE(unicode_letter, unicode_letter_size);
}

#undef BSEARCH_CHAR_RANGE

constexpr bool is_ascii_upper_case(char32_t in_char) {
	return (in_char >= 'A' && in_char <= 'Z');
}

constexpr bool is_ascii_lower_case(char32_t in_char) {
	return (in_char >= 'a' && in_char <= 'z');
}

constexpr bool is_digit(char32_t in_char) {
	return (in_char >= '0' && in_char <= '9');
}

constexpr bool is_hex_digit(char32_t in_char) {
	return (is_digit(in_char) || (in_char >= 'a' && in_char <= 'f') || (in_char >= 'A' && in_char <= 'F'));
}

constexpr bool is_binary_digit(char32_t in_char) {
	return (in_char == '0' || in_char == '1');
}

constexpr bool is_ascii_alphabet_char(char32_t in_char) {
	return (in_char >= 'a' && in_char <= 'z') || (in_char >= 'A' && in_char <= 'Z');
}

constexpr bool is_ascii_alphanumeric_char(char32_t in_char) {
	return (in_char >= 'a' && in_char <= 'z') || (in_char >= 'A' && in_char <= 'Z') || (in_char >= '0' && in_char <= '9');
}

constexpr bool is_ascii_identifier_char(char32_t in_char) {
	return (in_char >= 'a' && in_char <= 'z') || (in_char >= 'A' && in_char <= 'Z') || (in_char >= '0' && in_char <= '9') || in_char == '_';
}

constexpr bool is_symbol(char32_t in_char) {
	return in_char != '_' && ((in_char >= '!' && in_char <= '/') || (in_char >= ':' && in_char <= '@') || (in_char >= '[' && in_char <= '`') || (in_char >= '{' && in_char <= '~') || in_char == '\t' || in_char == ' ');
}

constexpr bool is_control(char32_t in_char) {
	return (in_char <= 0x001f) || (in_char >= 0x007f && in_char <= 0x009f);
}

constexpr bool is_whitespace(char32_t in_char) {
	return (in_char == ' ') || (in_char == 0x00a0) || (in_char == 0x1680) || (in_char >= 0x2000 && in_char <= 0x200b) || (in_char == 0x202f) || (in_char == 0x205f) || (in_char == 0x3000) || (in_char == 0x2028) || (in_char == 0x2029) || (in_char >= 0x0009 && in_char <= 0x000d) || (in_char == 0x0085);
}

constexpr bool is_linebreak(char32_t in_char) {
	return (in_char >= 0x000a && in_char <= 0x000d) || (in_char == 0x0085) || (in_char == 0x2028) || (in_char == 0x2029);
}

constexpr bool is_punct(char32_t in_char) {
	return (in_char >= ' ' && in_char <= '/') || (in_char >= ':' && in_char <= '@') || (in_char >= '[' && in_char <= '^') || (in_char == '`') || (in_char >= '{' && in_char <= '~') || (in_char >= 0x2000 && in_char <= 0x206f) || (in_char >= 0x3000 && in_char <= 0x303f);
}

constexpr bool is_underscore(char32_t in_char) {
	return (in_char == '_');
}

constexpr bool is_hyphen(char32_t in_char) {
	return (in_char == '-') || (in_char == 0x2010) || (in_char == 0x2011);
}

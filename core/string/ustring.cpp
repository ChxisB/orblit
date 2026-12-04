/**************************************************************************/
/*  ustring.cpp                                                           */

#include "ustring.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, Array);
STATIC_ASSERT_INCOMPLETE_TYPE(class, Dictionary);
STATIC_ASSERT_INCOMPLETE_TYPE(class, Object);

#include "core/crypto/crypto_core.h"
#include "core/io/ip_address.h"
#include "core/math/color.h"
#include "core/math/math_funcs.h"
#include "core/object/object.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/string/string_name.h"
#include "core/string/translation_system.h"
#include "core/string/ucaps.h"
#include "core/variant/variant.h"
#include "core/version_generated.gen.h"

#include <plugins/grisu2/grisu2.h>

#include <cstdio>

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS // to disable build-time warning which suggested to use strcpy_s instead strcpy
#endif

#if defined(MINGW_ENABLED) || defined(_MSC_VER)
#define snprintf _snprintf_s
#endif

static const int MAX_DECIMALS = 32;
const String String::EMPTY;

static _FORCE_INLINE_ char32_t lower_case(char32_t in_char) {
	return (is_ascii_upper_case(in_char) ? (in_char + ('a' - 'A')) : in_char);
}

// Case-insensitive version of are_spans_equal
template <typename T1, typename T2>
static bool strings_equal_lower(const T1 *in_lhs_begin, const T2 *in_rhs_begin, size_t in_len_arg) {
	for (size_t i = 0; i < in_len_arg; ++i) {
		if (unicode_to_lower_case(in_lhs_begin[i]) != unicode_to_lower_case(in_rhs_begin[i])) {
			return false;
		}
	}
	return true;
}

// The authority is what is left of a URL once the scheme, fragment and path are gone. This splits it
// into the host and the text that follows it, which holds the port as ":1234" when there is one.
static bool split_host_and_port(const String &in_authority, String &out_host, String &out_after_host) {
	if (in_authority.begins_with("[")) {
		// Literal IPv6 address, such as [::1]:80.
		const int close = in_authority.rfind_char(']');
		if (close == -1) {
			return false;
		}
		out_host = in_authority.substr(1, close - 1);
		out_after_host = in_authority.substr(close + 1);
		return true;
	}

	// More than one colon would be an IPv6 address that is missing its brackets.
	if (in_authority.get_slice_count(":") > 2) {
		return false;
	}
	const int colon = in_authority.rfind_char(':');
	if (colon == -1) {
		out_host = in_authority;
		out_after_host = "";
	} else {
		out_host = in_authority.substr(0, colon);
		out_after_host = in_authority.substr(colon);
	}
	return true;
}

static bool is_url_scheme(const String &in_text, int in_length) {
	for (int i = 0; i < in_length; i++) {
		const char32_t c = in_text[i];
		if (!is_ascii_alphanumeric_char(c) && c != '+' && c != '-' && c != '.') {
			return false;
		}
	}
	return true;
}

// Cuts everything from the first `in_marker` off the text and returns it. The marker itself
// goes with the returned part only when `in_keep_marker` is set.
static String cut_tail_at(String &io_text, char32_t in_marker, bool in_keep_marker) {
	const int at = io_text.find_char(in_marker);
	if (at == -1) {
		return "";
	}
	const String tail = io_text.substr(in_keep_marker ? at : at + 1);
	io_text = io_text.substr(0, at);
	return tail;
}

Error String::parse_url(String &out_scheme, String &out_host, int &out_port, String &out_path_arg, String &out_fragment) const {
	out_scheme = "";
	out_host = "";
	out_port = 0;
	out_path_arg = "";
	out_fragment = "";

	String rest = *this;

	// The scheme is kept with its "://" and in lower case. Text before a "://" that holds other
	// characters is not a scheme, so it stays part of the host.
	const int scheme_end = rest.find("://");
	if (scheme_end != -1 && is_url_scheme(rest, scheme_end)) {
		out_scheme = rest.substr(0, scheme_end + 3).to_lower();
		rest = rest.substr(scheme_end + 3);
	}

	out_fragment = cut_tail_at(rest, '#', false);
	out_path_arg = cut_tail_at(rest, '/', true);

	// Credentials in front of an "@" are not kept.
	const int credentials_end = rest.find_char('@');
	if (credentials_end != -1) {
		rest = rest.substr(credentials_end + 1);
	}

	String after_host;
	if (!split_host_and_port(rest, out_host, after_host) || out_host.is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	out_host = out_host.to_lower();

	if (!after_host.begins_with(":")) {
		return OK;
	}
	const String port_text = after_host.substr(1);
	if (!port_text.is_valid_int()) {
		return ERR_INVALID_PARAMETER;
	}
	out_port = port_text.to_int();
	return (out_port < 1 || out_port > 65535) ? ERR_INVALID_PARAMETER : OK;
}

namespace {

// Appends text one unit at a time. `in_store` turns a source unit into the character that is kept
// and reports a bad unit itself. The text always ends with a terminator.
template <typename Unit, typename Store>
void append_units(String &io_target, const Span<Unit> &in_units, Store in_store) {
	if (in_units.is_empty()) {
		return;
	}
	const int old_length = io_target.length();
	io_target.resize_uninitialized(old_length + in_units.size() + 1);
	char32_t *out = io_target.ptrw() + old_length;
	for (const Unit unit : in_units) {
		*out++ = in_store(unit);
	}
	*out = 0;
}

} // namespace

void String::append_latin1(const Span<char> &in_cstr) {
	append_units(*this, in_cstr, [this](char in_unit) -> char32_t {
		// NUL is legal Unicode, but a String cannot hold it yet.
		if (unlikely(in_unit == '\0')) {
			print_unicode_error("Unexpected NUL character", true);
			return _replacement_char;
		}
		// Going through uint8_t keeps a set sign bit from turning into a negative code point.
		return static_cast<uint8_t>(in_unit);
	});
}

Error String::append_utf32(const Span<char32_t> &in_cstr) {
	Error error = OK;
	append_units(*this, in_cstr, [this, &error](char32_t in_unit) -> char32_t {
		if (unlikely(in_unit == U'\0')) {
			print_unicode_error("Unexpected NUL character", true);
		} else if (unlikely((in_unit & 0xfffff800) == 0xd800)) {
			// Surrogates are the code points U+D800 to U+DFFF. They only exist in UTF-16.
			print_unicode_error(vformat("Unpaired surrogate (%x)", (uint32_t)in_unit), true);
		} else if (unlikely(in_unit > 0x10ffff)) {
			print_unicode_error(vformat("Invalid unicode codepoint (%x)", (uint32_t)in_unit), true);
		} else {
			return in_unit;
		}
		error = ERR_PARSE_ERROR;
		return _replacement_char;
	});
	return error;
}

void String::append_utf32_unchecked(const Span<char32_t> &in_span) {
	if (unlikely(in_span.size() == 0)) {
		// Nothing to do when empty. Otherwise, calling `memcpy` with a nullptr would be UB.
		return;
	}
	const int prev_length = length();
	resize_uninitialized(prev_length + in_span.size() + 1); // + 1 for \0
	char32_t *dst = ptrw() + prev_length;
	memcpy(dst, in_span.ptr(), in_span.size() * sizeof(char32_t));
	*(dst + in_span.size()) = _null;
}

String String::operator+(const String &in_str) const {
	String res = *this;
	res += in_str;
	return res;
}

String String::operator+(const char *in_str) const {
	String res = *this;
	res += in_str;
	return res;
}

String String::operator+(const wchar_t *in_str) const {
	String res = *this;
	res += in_str;
	return res;
}

String String::operator+(const char32_t *in_str) const {
	String res = *this;
	res += in_str;
	return res;
}

String String::operator+(char32_t in_char) const {
	String res = *this;
	res += in_char;
	return res;
}

String operator+(const char *in_chr, const String &in_str) {
	String tmp = in_chr;
	tmp += in_str;
	return tmp;
}

String operator+(const wchar_t *in_chr, const String &in_str) {
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	String tmp = String::utf16((const char16_t *)in_chr);
#else
	// wchar_t is 32-bit
	String tmp = (const char32_t *)in_chr;
#endif
	tmp += in_str;
	return tmp;
}

String operator+(char32_t in_chr, const String &in_str) {
	return (String::chr(in_chr) + in_str);
}

String &String::operator+=(const String &in_str) {
	if (is_empty()) {
		*this = in_str;
		return *this;
	}
	append_utf32_unchecked(in_str);
	return *this;
}

String &String::operator+=(const char *in_str) {
	append_latin1(in_str);
	return *this;
}

String &String::operator+=(const wchar_t *in_str) {
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	*this += String::utf16((const char16_t *)in_str);
#else
	// wchar_t is 32-bit
	*this += String((const char32_t *)in_str);
#endif
	return *this;
}

String &String::operator+=(const char32_t *in_str) {
	append_utf32(Span(in_str, strlen(in_str)));
	return *this;
}

String &String::operator+=(char32_t in_char) {
	append_utf32(Span(&in_char, 1));
	return *this;
}

bool String::operator==(const char *in_str) const {
	// Compare Latin-1 encoded c-string.
	return span() == Span(in_str, strlen(in_str)).reinterpret<uint8_t>();
}

bool String::operator==(const wchar_t *in_str) const {
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit, parse as UTF-16
	return *this == String::utf16((const char16_t *)in_str);
#else
	// wchar_t is 32-bit, compare char by char
	return *this == (const char32_t *)in_str;
#endif
}

bool String::operator==(const char32_t *in_str) const {
	// Compare UTF-32 encoded c-string.
	return span() == Span(in_str, strlen(in_str));
}

bool String::operator==(const String &in_str) const {
	return span() == in_str.span();
}

bool String::operator==(const Span<char32_t> &in_str_range) const {
	return span() == in_str_range;
}

bool operator==(const char *in_chr, const String &in_str) {
	return in_str == in_chr;
}

bool operator==(const wchar_t *in_chr, const String &in_str) {
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	return in_str == String::utf16((const char16_t *)in_chr);
#else
	// wchar_t is 32-bit
	return in_str == (const char32_t *)in_chr;
#endif
}

bool operator!=(const char *in_chr, const String &in_str) {
	return !(in_str == in_chr);
}

bool operator!=(const wchar_t *in_chr, const String &in_str) {
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	return !(in_str == String::utf16((const char16_t *)in_chr));
#else
	// wchar_t is 32-bit
	return !(in_str == String((const char32_t *)in_chr));
#endif
}

bool String::operator!=(const char *in_str) const {
	return (!(*this == in_str));
}

bool String::operator!=(const wchar_t *in_str) const {
	return (!(*this == in_str));
}

bool String::operator!=(const char32_t *in_str) const {
	return (!(*this == in_str));
}

bool String::operator!=(const String &in_str) const {
	return !((*this == in_str));
}

bool String::operator<=(const String &in_str) const {
	return !(in_str < *this);
}

bool String::operator>(const String &in_str) const {
	return in_str < *this;
}

bool String::operator>=(const String &in_str) const {
	return !(*this < in_str);
}

namespace {

// The folds below turn a character into the value that two texts are compared by. They return a signed
// 64-bit value so that unfolded characters keep their unsigned order and folded ones keep the signed order
// of the Unicode case tables.
int64_t as_is(char32_t in_char) {
	return in_char;
}

int64_t upper_cased(char32_t in_char) {
	return unicode_to_upper_case(in_char);
}

// Orders two texts code point by code point. A text that ends first is the smaller one.
template <int64_t (*FOLD)(char32_t)>
signed char compare_folded(const char32_t *in_left, const char32_t *in_right) {
	for (; *in_left && *in_right; ++in_left, ++in_right) {
		const int64_t left = FOLD(*in_left);
		const int64_t right = FOLD(*in_right);
		if (left != right) {
			return left < right ? -1 : 1;
		}
	}
	if (*in_left == 0 && *in_right == 0) {
		return 0;
	}
	return *in_left == 0 ? -1 : 1;
}

const char32_t *skip_digits(const char32_t *in_at) {
	while (is_digit(*in_at)) {
		in_at++;
	}
	return in_at;
}

const char32_t *skip_leading_zeros(const char32_t *in_at) {
	while (*in_at == '0') {
		in_at++;
	}
	return in_at;
}

// Compares the numbers written by two digit runs without converting them, so runs of any length work.
// Both cursors end behind their run.
signed char compare_digit_runs(const char32_t *&io_left, const char32_t *&io_right) {
	const char32_t *left_end = skip_digits(io_left);
	const char32_t *right_end = skip_digits(io_right);
	const char32_t *left_value = skip_leading_zeros(io_left);
	const char32_t *right_value = skip_leading_zeros(io_right);
	io_left = left_end;
	io_right = right_end;

	// Once leading zeros are gone, the longer run is the larger number.
	const ptrdiff_t left_length = left_end - left_value;
	const ptrdiff_t right_length = right_end - right_value;
	if (left_length != right_length) {
		return left_length < right_length ? -1 : 1;
	}
	for (; left_value != left_end; ++left_value, ++right_value) {
		if (*left_value != *right_value) {
			return *left_value < *right_value ? -1 : 1;
		}
	}
	return 0;
}

// Names that start with dots sort first. Returns the order the dots decide, or 0 when the names must be
// compared further. Two names that run out together right after their dots count as greater, because
// that is the order sorted lists already rely on.
signed char order_by_leading_dots(const char32_t *&io_left, const char32_t *&io_right) {
	while (*io_left == '.' || *io_right == '.') {
		if (*io_left++ != '.') {
			return 1;
		}
		if (*io_right++ != '.') {
			return -1;
		}
		if (*io_right == 0) {
			return 1;
		}
		if (*io_left == 0) {
			return -1;
		}
	}
	return 0;
}

// Compares names so that "item2" comes before "item10". Digit runs are compared by value and all other
// characters one by one. A name that ends first is the smaller one.
template <int64_t (*FOLD)(char32_t)>
signed char compare_natural_runs(const char32_t *in_left, const char32_t *in_right) {
	while (*in_left) {
		if (*in_right == 0) {
			return 1;
		}
		const bool left_is_digit = is_digit(*in_left);
		if (left_is_digit != is_digit(*in_right)) {
			return left_is_digit ? -1 : 1;
		}
		if (left_is_digit) {
			const signed char order = compare_digit_runs(in_left, in_right);
			if (order != 0) {
				return order;
			}
			continue;
		}
		const int64_t left = FOLD(*in_left);
		const int64_t right = FOLD(*in_right);
		if (left != right) {
			return left < right ? -1 : 1;
		}
		in_left++;
		in_right++;
	}
	return *in_right ? -1 : 0;
}

template <int64_t (*FOLD)(char32_t)>
signed char compare_natural(const char32_t *in_left, const char32_t *in_right) {
	const signed char dot_order = order_by_leading_dots(in_left, in_right);
	return dot_order != 0 ? dot_order : compare_natural_runs<FOLD>(in_left, in_right);
}

// An underscore sorts before every character except a dot. Returns the order that leading underscores
// decide, or 0 when the names must be compared further.
signed char order_by_leading_underscores(const char32_t *&io_left, const char32_t *&io_right) {
	while (*io_left && *io_right && (*io_left == '_' || *io_right == '_')) {
		if (*io_left == *io_right) {
			io_left++;
			io_right++;
			continue;
		}
		const bool left_is_underscore = *io_left == '_';
		const char32_t other = left_is_underscore ? *io_right : *io_left;
		const signed char underscore_order = other == '.' ? 1 : -1;
		return left_is_underscore ? underscore_order : static_cast<signed char>(-underscore_order);
	}
	return 0;
}

template <int64_t (*FOLD)(char32_t)>
signed char compare_file_names(const char32_t *in_left, const char32_t *in_right) {
	const signed char underscore_order = order_by_leading_underscores(in_left, in_right);
	return underscore_order != 0 ? underscore_order : compare_natural<FOLD>(in_left, in_right);
}

} // namespace

bool String::operator<(const char *in_str) const {
	return str_compare(get_data(), in_str) < 0;
}

bool String::operator<(const wchar_t *in_str) const {
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	return str_compare(get_data(), String::utf16((const char16_t *)in_str).get_data()) < 0;
#else
	// wchar_t is 32-bit
	return str_compare(get_data(), (const char32_t *)in_str) < 0;
#endif
}

bool String::operator<(const char32_t *in_str) const {
	return str_compare(get_data(), in_str) < 0;
}

bool String::operator<(const String &in_str) const {
	return str_compare(get_data(), in_str.get_data()) < 0;
}

signed char String::nocasecmp_to(const String &in_str) const {
	return compare_folded<upper_cased>(get_data(), in_str.get_data());
}

signed char String::casecmp_to(const String &in_str) const {
	return compare_folded<as_is>(get_data(), in_str.get_data());
}

signed char String::naturalcasecmp_to(const String &in_str) const {
	return compare_natural<as_is>(get_data(), in_str.get_data());
}

signed char String::naturalnocasecmp_to(const String &in_str) const {
	return compare_natural<upper_cased>(get_data(), in_str.get_data());
}

signed char String::filecasecmp_to(const String &in_str) const {
	return compare_file_names<as_is>(get_data(), in_str.get_data());
}

signed char String::filenocasecmp_to(const String &in_str) const {
	return compare_file_names<upper_cased>(get_data(), in_str.get_data());
}

namespace {

enum class LetterKind {
	UPPER,
	LOWER,
	DIGIT,
	OTHER,
};

LetterKind letter_kind_of(char32_t in_char) {
	if (is_unicode_upper_case(in_char)) {
		return LetterKind::UPPER;
	}
	if (is_unicode_lower_case(in_char)) {
		return LetterKind::LOWER;
	}
	return is_digit(in_char) ? LetterKind::DIGIT : LetterKind::OTHER;
}

// Decides if a new word begins at a character. The rules split "camelCase" before the C, "HTMLParser"
// before the P (the last capital belongs to the next word) and "Vector3" or "3dView" at the digit border.
bool starts_new_word(LetterKind in_previous, LetterKind in_current, bool in_next_is_lower) {
	switch (in_current) {
		case LetterKind::UPPER:
			return in_previous == LetterKind::LOWER || ((in_previous == LetterKind::UPPER || in_previous == LetterKind::DIGIT) && in_next_is_lower);
		case LetterKind::LOWER:
			return in_previous == LetterKind::DIGIT && in_next_is_lower;
		case LetterKind::DIGIT:
			return in_previous == LetterKind::UPPER || in_previous == LetterKind::LOWER;
		case LetterKind::OTHER:
			return false;
	}
	return false;
}

bool is_word_separator(char32_t in_char) {
	return is_whitespace(in_char) || is_underscore(in_char) || is_hyphen(in_char);
}

} // namespace

String String::_separate_compound_words() const {
	const int total = length();
	if (total == 0) {
		return *this;
	}

	const char32_t *chars = ptr();
	String words;
	// A space is added before a character at most once, so twice the length always fits.
	words.resize_uninitialized(2 * total + 1);
	char32_t *out = words.ptrw();
	int written = 0;

	LetterKind previous = letter_kind_of(chars[0]);
	for (int i = 0; i < total; i++) {
		const LetterKind current = i == 0 ? previous : letter_kind_of(chars[i]);
		const bool next_is_lower = i + 1 < total && is_unicode_lower_case(chars[i + 1]);
		if (i > 0 && starts_new_word(previous, current, next_is_lower)) {
			out[written++] = ' ';
		}
		out[written++] = is_word_separator(chars[i]) ? U' ' : chars[i];
		previous = current;
	}

	out[written] = 0;
	words.resize_uninitialized(written + 1);
	return words.to_lower();
}

namespace {

// Changes only the first letter of a word. Words are never empty.
String with_changed_initial(const String &in_word, int (*in_convert)(int)) {
	String word = in_word;
	word[0] = in_convert(word[0]);
	return word;
}

} // namespace

String String::capitalize() const {
	String capitalized;
	for (const String &word : _separate_compound_words().strip_edges().split(" ", false)) {
		if (!capitalized.is_empty()) {
			capitalized += " ";
		}
		capitalized += with_changed_initial(word, unicode_to_upper_case);
	}
	return capitalized;
}

String String::to_camel_case() const {
	String camel;
	for (const String &word : _separate_compound_words().strip_edges().split(" ", false)) {
		// The text starts in lower case and every later word begins a new hump.
		camel += with_changed_initial(word, camel.is_empty() ? unicode_to_lower_case : unicode_to_upper_case);
	}
	return camel;
}

String String::to_pascal_case() const {
	String pascal_case;
	for (const String &word : _separate_compound_words().strip_edges().split(" ", false)) {
		pascal_case += with_changed_initial(word, unicode_to_upper_case);
	}
	return pascal_case;
}

String String::to_snake_case() const {
	return _separate_compound_words().replace_char(' ', '_');
}

String String::to_kebab_case() const {
	return _separate_compound_words().replace_char(' ', '-');
}

String String::get_with_code_lines() const {
	String numbered;
	int line_number = 0;
	for (const String &line : split("\n")) {
		if (line_number > 0) {
			numbered += "\n";
		}
		numbered += vformat("%4d | %s", ++line_number, line);
	}
	return numbered;
}

namespace {

// Splitters and search keys are given as a String or as a C string. A null C string counts as empty.
int pattern_length_of(const String &in_pattern) {
	return in_pattern.length();
}

int pattern_length_of(const char *in_pattern) {
	return in_pattern == nullptr ? 0 : int(strlen(in_pattern));
}

// Copies `in_count` characters to `io_out` and returns the position behind them. The buffer of an empty
// text is null, which memcpy must not receive.
char32_t *copy_characters(char32_t *io_out, const char32_t *in_from, int in_count) {
	if (in_count > 0) {
		memcpy(io_out, in_from, in_count * sizeof(char32_t));
	}
	return io_out + in_count;
}

template <typename SPLITTER>
int count_slices(const String &in_text, const SPLITTER &in_splitter) {
	const int splitter_length = pattern_length_of(in_splitter);
	if (in_text.is_empty() || splitter_length == 0) {
		return 0;
	}
	int count = 1;
	for (int at = in_text.find(in_splitter); at >= 0; at = in_text.find(in_splitter, at + splitter_length)) {
		count++;
	}
	return count;
}

template <typename SPLITTER>
String slice_at(const String &in_text, const SPLITTER &in_splitter, int in_index) {
	const int splitter_length = pattern_length_of(in_splitter);
	if (in_text.is_empty() || splitter_length == 0 || in_index < 0) {
		return String();
	}
	// A text without any splitter is one slice, and it is returned whichever index was asked for.
	if (in_text.find(in_splitter) < 0) {
		return in_text;
	}

	int slice_start = 0;
	for (int slice = 0;; slice++) {
		int slice_end = in_text.find(in_splitter, slice_start);
		if (slice_end < 0) {
			slice_end = in_text.length();
		}
		if (slice == in_index) {
			return in_text.substr(slice_start, slice_end - slice_start);
		}
		if (slice_end == in_text.length()) {
			return String();
		}
		slice_start = slice_end + splitter_length;
	}
}

// Cuts a text at every splitter. An empty splitter cuts between all characters. With a positive
// `in_max_splits` the last part keeps the rest of the text.
template <typename SPLITTER>
Vector<String> split_from_start(const String &in_text, const SPLITTER &in_splitter, bool in_allow_empty, int in_max_splits) {
	Vector<String> parts;
	if (in_text.is_empty()) {
		if (in_allow_empty) {
			parts.push_back(String());
		}
		return parts;
	}

	const int text_length = in_text.length();
	const int splitter_length = pattern_length_of(in_splitter);
	int part_start = 0;
	while (true) {
		int part_end = part_start + 1;
		if (splitter_length > 0) {
			part_end = in_text.find(in_splitter, part_start);
			if (part_end < 0) {
				part_end = text_length;
			}
		}
		if (in_allow_empty || part_end > part_start) {
			if (in_max_splits > 0 && in_max_splits == parts.size()) {
				parts.push_back(in_text.substr(part_start));
				break;
			}
			parts.push_back(in_text.substr(part_start, part_end - part_start));
		}
		if (part_end == text_length) {
			break;
		}
		part_start = part_end + splitter_length;
	}
	return parts;
}

// Start of the last splitter that ends at or before `in_head_length`, or -1. An empty splitter matches in
// front of every character except the first.
template <typename SPLITTER>
int last_splitter_start(const String &in_text, const SPLITTER &in_splitter, int in_splitter_length, int in_head_length) {
	if (in_splitter_length == 0) {
		return in_head_length > 1 ? in_head_length - 1 : -1;
	}
	return in_text.rfind(in_splitter, in_head_length - in_splitter_length);
}

// Cuts a text at every splitter, searching from the back. With a positive `in_max_splits` the first part
// keeps the rest of the text.
template <typename SPLITTER>
Vector<String> split_from_end(const String &in_text, const SPLITTER &in_splitter, bool in_allow_empty, int in_max_splits) {
	const int splitter_length = pattern_length_of(in_splitter);
	// Parts are found last to first, so the list is turned around at the end.
	Vector<String> parts;
	int head_length = in_text.length();
	while (true) {
		const bool no_room_left = head_length < splitter_length;
		const bool split_limit_reached = in_max_splits > 0 && in_max_splits == parts.size();
		if (no_room_left || split_limit_reached) {
			if (in_allow_empty || head_length > 0) {
				parts.push_back(in_text.substr(0, head_length));
			}
			break;
		}

		const int splitter_start = last_splitter_start(in_text, in_splitter, splitter_length, head_length);
		if (splitter_start < 0) {
			parts.push_back(in_text.substr(0, head_length));
			break;
		}
		const int tail_start = splitter_start + splitter_length;
		if (in_allow_empty || tail_start < head_length) {
			parts.push_back(in_text.substr(tail_start, head_length - tail_start));
		}
		head_length = splitter_start;
	}
	parts.reverse();
	return parts;
}

// Calls `in_visit(start, end)` for the pieces of a text of `in_length` characters. A piece lies between
// two splitters. `in_find_splitter(from, out_length)` returns the start of the next splitter at or after
// `from` and its length, or a negative number when there is none.
template <typename FIND, typename VISIT>
void for_each_piece(int in_length, bool in_allow_empty, FIND in_find_splitter, VISIT in_visit) {
	if (in_length == 0) {
		return;
	}
	int piece_start = 0;
	while (true) {
		int splitter_length = 0;
		int piece_end = in_find_splitter(piece_start, splitter_length);
		if (piece_end < 0) {
			piece_end = in_length;
		}
		if (in_allow_empty || piece_end > piece_start) {
			in_visit(piece_start, piece_end);
		}
		if (piece_end == in_length) {
			return;
		}
		piece_start = piece_end + splitter_length;
	}
}

auto finder_of_splitter(const String &in_text, const String &in_splitter) {
	return [&in_text, &in_splitter](int in_from, int &out_length) {
		out_length = in_splitter.length();
		return in_text.find(in_splitter, in_from);
	};
}

// Finds whichever of several splitters comes first.
auto finder_of_any_splitter(const String &in_text, const Vector<String> &in_splitters) {
	return [&in_text, &in_splitters](int in_from, int &out_length) {
		int key = 0;
		const int at = in_text.findmk(in_splitters, in_from, &key);
		out_length = at < 0 ? 0 : in_splitters[key].length();
		return at;
	};
}

template <typename NUMBER, typename FIND>
Vector<NUMBER> floats_between_splitters(const String &in_text, bool in_allow_empty, FIND in_find_splitter) {
	Vector<NUMBER> numbers;
	if (in_text.is_empty()) {
		return numbers;
	}
	// `to_float` reads up to a terminator. A scratch copy lets one stand in for each splitter in turn,
	// which saves allocating a String for every piece.
	String scratch = in_text;
	char32_t *chars = scratch.ptrw();
	for_each_piece(in_text.length(), in_allow_empty, in_find_splitter, [&](int in_start, int in_end) {
		const char32_t displaced = chars[in_end];
		chars[in_end] = 0;
		numbers.push_back(NUMBER(String::to_float(chars + in_start)));
		chars[in_end] = displaced;
	});
	return numbers;
}

template <typename FIND>
Vector<int> ints_between_splitters(const String &in_text, bool in_allow_empty, FIND in_find_splitter) {
	Vector<int> numbers;
	const char32_t *chars = in_text.get_data();
	for_each_piece(in_text.length(), in_allow_empty, in_find_splitter, [&](int in_start, int in_end) {
		numbers.push_back(int(String::to_int(chars + in_start, in_end - in_start)));
	});
	return numbers;
}

} // namespace

int String::get_slice_count(const String &in_splitter) const {
	return count_slices(*this, in_splitter);
}

int String::get_slice_count(const char *in_splitter) const {
	return count_slices(*this, in_splitter);
}

String String::get_slice(const String &in_splitter, int in_slice) const {
	return slice_at(*this, in_splitter, in_slice);
}

String String::get_slice(const char *in_splitter, int in_slice) const {
	return slice_at(*this, in_splitter, in_slice);
}

String String::get_slicec(char32_t in_splitter, int in_slice) const {
	if (is_empty() || in_slice < 0) {
		return String();
	}

	const char32_t *chars = ptr();
	int slice_start = 0;
	int slice = 0;
	for (int i = 0;; i++) {
		const bool at_end = chars[i] == 0;
		if (!at_end && chars[i] != in_splitter) {
			continue;
		}
		if (slice == in_slice) {
			return substr(slice_start, i - slice_start);
		}
		if (at_end) {
			return String();
		}
		slice++;
		slice_start = i + 1;
	}
}

Vector<String> String::split_spaces(int in_maxsplit) const {
	Vector<String> words;
	const char32_t *chars = get_data();
	const int text_length = length();
	// Control characters and the space count as blanks. The terminator at the end closes the last word.
	int word_start = -1;
	for (int i = 0; i <= text_length; i++) {
		if (chars[i] >= 33) {
			if (word_start < 0) {
				word_start = i;
			}
			continue;
		}
		if (word_start < 0) {
			continue;
		}
		if (in_maxsplit > 0 && in_maxsplit == words.size()) {
			words.push_back(substr(word_start));
			break;
		}
		words.push_back(substr(word_start, i - word_start));
		word_start = -1;
	}
	return words;
}

Vector<String> String::split(const String &in_splitter, bool in_allow_empty, int in_maxsplit) const {
	return split_from_start(*this, in_splitter, in_allow_empty, in_maxsplit);
}

Vector<String> String::split(const char *in_splitter, bool in_allow_empty, int in_maxsplit) const {
	return split_from_start(*this, in_splitter, in_allow_empty, in_maxsplit);
}

Vector<String> String::rsplit(const String &in_splitter, bool in_allow_empty, int in_maxsplit) const {
	return split_from_end(*this, in_splitter, in_allow_empty, in_maxsplit);
}

Vector<String> String::rsplit(const char *in_splitter, bool in_allow_empty, int in_maxsplit) const {
	return split_from_end(*this, in_splitter, in_allow_empty, in_maxsplit);
}

Vector<double> String::split_floats(const String &in_splitter, bool in_allow_empty) const {
	return floats_between_splitters<double>(*this, in_allow_empty, finder_of_splitter(*this, in_splitter));
}

Vector<float> String::split_floats_mk(const Vector<String> &in_splitters, bool in_allow_empty) const {
	return floats_between_splitters<float>(*this, in_allow_empty, finder_of_any_splitter(*this, in_splitters));
}

Vector<int> String::split_ints(const String &in_splitter, bool in_allow_empty) const {
	return ints_between_splitters(*this, in_allow_empty, finder_of_splitter(*this, in_splitter));
}

Vector<int> String::split_ints_mk(const Vector<String> &in_splitters, bool in_allow_empty) const {
	return ints_between_splitters(*this, in_allow_empty, finder_of_any_splitter(*this, in_splitters));
}

namespace {

char32_t *copy_characters(char32_t *io_out, const String &in_text) {
	return copy_characters(io_out, in_text.ptr(), in_text.length());
}

} // namespace

String String::join(const Vector<String> &in_parts) const {
	if (in_parts.size() < 2) {
		return in_parts.is_empty() ? String() : in_parts[0];
	}

	int joined_length = length() * (in_parts.size() - 1);
	for (const String &part : in_parts) {
		joined_length += part.length();
	}

	String joined;
	joined.resize_uninitialized(joined_length + 1);
	char32_t *out = joined.ptrw();
	for (int i = 0; i < in_parts.size(); i++) {
		if (i > 0) {
			out = copy_characters(out, *this);
		}
		out = copy_characters(out, in_parts[i]);
	}
	*out = 0;
	return joined;
}

char32_t String::char_uppercase(char32_t in_char) {
	return unicode_to_upper_case(in_char);
}

char32_t String::char_lowercase(char32_t in_char) {
	return unicode_to_lower_case(in_char);
}

namespace {

// Builds a copy of a text with every character passed through CONVERT. The function is a template
// argument so that the loop can inline it.
template <int (*CONVERT)(int)>
String convert_each_character(const String &in_text) {
	if (in_text.is_empty()) {
		return in_text;
	}
	String converted;
	converted.resize_uninitialized(in_text.size());
	char32_t *target = converted.ptrw();
	for (const char32_t *source = in_text.ptr(); *source; ++source, ++target) {
		*target = CONVERT(*source);
	}
	*target = 0;
	return converted;
}

} // namespace

String String::to_upper() const {
	return convert_each_character<unicode_to_upper_case>(*this);
}

String String::to_lower() const {
	return convert_each_character<unicode_to_lower_case>(*this);
}

namespace {

// Room for the longest fixed-point text of a double, with 32 decimals, plus two spare bytes.
// Trimming can add one zero after a trailing point, and the text needs its terminator.
constexpr size_t NUMBER_TEXT_LIMIT = 325;
constexpr size_t NUMBER_BUFFER_SIZE = NUMBER_TEXT_LIMIT + 2;

// A double keeps about 15 significant digits. Counting the digits before the point leaves the rest
// for the fraction.
int default_decimals_for(double in_value) {
	const double magnitude = Math::abs(in_value);
	int decimals = 14;
	if (magnitude > 10) {
		decimals -= static_cast<int>(std::floor(std::log10(magnitude)));
	}
	return decimals;
}

// Cuts the zeros off the end of a fixed-point number, but keeps one digit after the point.
void trim_trailing_zeros(char *io_text) {
	if (strchr(io_text, '.') == nullptr) {
		return;
	}
	int end = strlen(io_text);
	while (end > 0 && io_text[end - 1] == '0') {
		end--;
	}
	if (io_text[end - 1] == '.') {
		io_text[end++] = '0';
	}
	io_text[end] = '\0';
}

} // namespace

String String::num(double in_num, int in_decimals_arg) {
	if (Math::is_nan(in_num)) {
		return "nan";
	}
	if (Math::is_inf(in_num)) {
		return std::signbit(in_num) ? "-inf" : "inf";
	}

	const int requested = in_decimals_arg < 0 ? default_decimals_for(in_num) : in_decimals_arg;
	// A precision below zero makes printf use its own default of six decimals.
	const int decimals = std::min(requested, MAX_DECIMALS);

	char buffer[NUMBER_BUFFER_SIZE];
	snprintf(buffer, NUMBER_TEXT_LIMIT, "%.*f", decimals, in_num);
	buffer[NUMBER_TEXT_LIMIT - 1] = '\0';
	trim_trailing_zeros(buffer);
	return buffer;
}

String String::num_int64(int64_t in_num, int in_base, bool in_capitalize_hex) {
	RETURN_VALUE_IF_MSG(in_base < 2 || in_base > 36, "", "Cannot convert to base " + itos(in_base) + ", since the value is " + (in_base < 2 ? "less than 2." : "greater than 36."));

	bool sign = in_num < 0;

	int64_t n = in_num;

	int chars = 0;
	do {
		n /= in_base;
		chars++;
	} while (n);

	if (sign) {
		chars++;
	}
	String s;
	s.resize_uninitialized(chars + 1);
	char32_t *c = s.ptrw();
	c[chars] = 0;
	n = in_num;
	do {
		int mod = Math::abs(n % in_base);
		if (mod >= 10) {
			char a = (in_capitalize_hex ? 'A' : 'a');
			c[--chars] = a + (mod - 10);
		} else {
			c[--chars] = '0' + mod;
		}

		n /= in_base;
	} while (n);

	if (sign) {
		c[0] = '-';
	}

	return s;
}

String String::num_uint64(uint64_t in_num, int in_base, bool in_capitalize_hex) {
	RETURN_VALUE_IF_MSG(in_base < 2 || in_base > 36, "", "Cannot convert to base " + itos(in_base) + ", since the value is " + (in_base < 2 ? "less than 2." : "greater than 36."));

	uint64_t n = in_num;

	int chars = 0;
	do {
		n /= in_base;
		chars++;
	} while (n);

	String s;
	s.resize_uninitialized(chars + 1);
	char32_t *c = s.ptrw();
	c[chars] = 0;
	n = in_num;
	do {
		int mod = n % in_base;
		if (mod >= 10) {
			char a = (in_capitalize_hex ? 'A' : 'a');
			c[--chars] = a + (mod - 10);
		} else {
			c[--chars] = '0' + mod;
		}

		n /= in_base;
	} while (n);

	return s;
}

String String::num_real(double in_num, bool in_trailing) {
	if (Math::is_nan(in_num) || Math::is_inf(in_num)) {
		return num(in_num, 0);
	}

	if (in_num == (double)(int64_t)in_num) {
		if (in_trailing) {
			return num_int64((int64_t)in_num) + ".0";
		} else {
			return num_int64((int64_t)in_num);
		}
	}

	int decimals = 14;
	// We want to align the digits to the above sane default, so we only need
	// to subtract log10 for numbers with a positive power of ten magnitude.
	const double abs_num = Math::abs(in_num);
	if (abs_num > 10) {
		decimals -= (int)std::floor(std::log10(abs_num));
	}

	return num(in_num, decimals);
}

String String::num_real(float in_num, bool in_trailing) {
	if (Math::is_nan(in_num) || Math::is_inf(in_num)) {
		return num(in_num, 0);
	}

	if (in_num == (float)(int64_t)in_num) {
		if (in_trailing) {
			return num_int64((int64_t)in_num) + ".0";
		} else {
			return num_int64((int64_t)in_num);
		}
	}
	int decimals = 6;
	// We want to align the digits to the above sane default, so we only need
	// to subtract log10 for numbers with a positive power of ten magnitude.
	const float abs_num = Math::abs(in_num);
	if (abs_num > 10) {
		decimals -= (int)std::floor(std::log10(abs_num));
	}
	return num(in_num, decimals);
}

String String::num_scientific(double in_num) {
	if (Math::is_nan(in_num) || Math::is_inf(in_num)) {
		return num(in_num, 0);
	}
	char buffer[256];
	char *last = grisu2::to_chars(buffer, in_num);
	return String::ascii(Span(buffer, last - buffer));
}

String String::num_scientific(float in_num) {
	if (Math::is_nan(in_num) || Math::is_inf(in_num)) {
		return num(in_num, 0);
	}
	char buffer[256];
	char *last = grisu2::to_chars(buffer, in_num);
	return String::ascii(Span(buffer, last - buffer));
}

String String::md5(const uint8_t *in_md5) {
	return String::hex_encode_buffer(in_md5, 16);
}

String String::hex_encode_buffer(const uint8_t *in_buffer_arg, int in_len_arg) {
	static const char hex[16] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f' };

	String ret;
	ret.resize_uninitialized(in_len_arg * 2 + 1);
	char32_t *ret_ptrw = ret.ptrw();

	for (int i = 0; i < in_len_arg; i++) {
		*ret_ptrw++ = hex[in_buffer_arg[i] >> 4];
		*ret_ptrw++ = hex[in_buffer_arg[i] & 0xF];
	}

	*ret_ptrw = 0;

	return ret;
}

namespace {

// Value of a digit written in base 16 or below, or -1 when the character is no digit at all.
int digit_value(char32_t in_char) {
	if (is_digit(in_char)) {
		return in_char - '0';
	}
	if (in_char >= 'a' && in_char <= 'f') {
		return in_char - 'a' + 10;
	}
	if (in_char >= 'A' && in_char <= 'F') {
		return in_char - 'A' + 10;
	}
	return -1;
}

// The magnitude of INT64_MIN is one more than INT64_MAX, so integers are built from an unsigned
// magnitude and the sign is applied at the very end.
int64_t signed_from_magnitude(uint64_t in_magnitude, bool in_negative) {
	return in_negative ? int64_t(0 - in_magnitude) : int64_t(in_magnitude);
}

// True when appending `in_digit` to `in_magnitude` would leave the int64_t range for the given sign.
template <int RADIX>
bool overflows_int64(uint64_t in_magnitude, int in_digit, bool in_negative) {
	constexpr uint64_t POSITIVE_LIMIT = INT64_MAX;
	// Values far from the limit are the common case and skip the exact test.
	if (in_magnitude < POSITIVE_LIMIT / RADIX) {
		return false;
	}
	const uint64_t limit = in_negative ? POSITIVE_LIMIT + 1 : POSITIVE_LIMIT;
	return in_magnitude > (limit - in_digit) / RADIX;
}

String int64_range_message(const String &in_text, bool in_too_small) {
	return "Cannot represent " + in_text + " as a 64-bit signed integer, since the value is " + (in_too_small ? "too small." : "too large.");
}

} // namespace

Vector<uint8_t> String::hex_decode() const {
	RETURN_VALUE_IF_MSG(length() % 2 != 0, Vector<uint8_t>(), "Hexadecimal string of uneven length.");

	const char32_t *chars = ptr();
	const int digit_count = length();
	Vector<uint8_t> bytes;
	bytes.resize_uninitialized(digit_count / 2);
	uint8_t *out = bytes.ptrw();

	for (int i = 0; i < digit_count; i++) {
		const int nibble = digit_value(chars[i]);
		if (nibble < 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(Vector<uint8_t>(), "Invalid hexadecimal character \"" + chr(chars[i]) + "\" at index " + itos(i) + ".");
		}
		// The first digit of each pair is the high nibble.
		out[i / 2] = i % 2 == 0 ? uint8_t(nibble << 4) : uint8_t(out[i / 2] | nibble);
	}
	return bytes;
}

void String::print_unicode_error(const String &in_message, bool in_critical) const {
	if (in_critical) {
		print_error(vformat(U"Unicode parsing error, some characters were replaced with � (U+FFFD): %s", in_message));
	} else {
		print_error(vformat("Unicode parsing error: %s", in_message));
	}
}

CharString String::ascii(bool in_allow_extended) const {
	if (is_empty()) {
		return CharString();
	}

	const char32_t highest_kept = in_allow_extended ? 0xff : 0x7f;
	CharString narrow;
	narrow.resize_uninitialized(size());
	char *out = narrow.ptrw();
	const char32_t *in = ptr();

	for (int i = 0; i < size(); i++) {
		if (in[i] <= highest_kept) {
			out[i] = char(in[i]);
		} else {
			print_unicode_error(vformat("Invalid unicode codepoint (%x), cannot represent as ASCII/Latin-1", (uint32_t)in[i]));
			// ASCII has no replacement character, so a space stands in.
			out[i] = ' ';
		}
	}
	return narrow;
}

Error String::append_ascii(const Span<char> &in_range_arg) {
	bool decode_failed = false;
	append_units(*this, in_range_arg, [this, &decode_failed](char in_unit) -> char32_t {
		const uint8_t byte = in_unit;
		if (unlikely(byte == '\0')) {
			print_unicode_error("Unexpected NUL character", true);
			return _replacement_char;
		}
		if (unlikely(byte > 127)) {
			print_unicode_error(vformat("Invalid ASCII codepoint (%x)", (uint32_t)byte), true);
			decode_failed = true;
			return _replacement_char;
		}
		return byte;
	});
	return decode_failed ? ERR_INVALID_DATA : OK;
}

namespace {

constexpr uint32_t REPLACEMENT_CODE_POINT = 0xfffd;

enum class Utf8Fault : uint8_t {
	NONE,
	INVALID_LEAD_BYTE, // The byte cannot start a sequence.
	MISSING_BYTE, // The input ended, or a NUL came, inside a sequence.
	BAD_CONTINUATION, // A byte inside the sequence is not allowed at that place.
	OVERLONG, // The sequence spends more bytes than its code point needs.
	OUT_OF_RANGE, // The sequence decodes past U+10FFFF.
};

// What one decoding step found: the code point, how many input bytes it used and, if the
// input was bad, what was wrong. `value` is only a character when there is no fault.
struct Utf8Step {
	uint32_t value = REPLACEMENT_CODE_POINT;
	uint32_t length = 1;
	Utf8Fault fault = Utf8Fault::NONE;
	uint8_t bytes[4] = {}; // The sequence as far as it was read, for the error message.
	uint32_t bytes_read = 0;
	uint8_t culprit = 0; // The byte that broke the sequence.
};

// Bytes in a sequence that starts with this lead byte, or 0 when it cannot start one. Leads
// 0xf5 to 0xf7 count as four byte leads and fail the range check once decoded.
uint32_t utf8_sequence_length(uint8_t in_lead) {
	if ((in_lead & 0xe0) == 0xc0) {
		return 2;
	}
	if ((in_lead & 0xf0) == 0xe0) {
		return 3;
	}
	if ((in_lead & 0xf8) == 0xf0) {
		return 4;
	}
	return 0;
}

// The byte after the lead is held to a narrower range for four leads. That rules out overlong
// three and four byte forms and the surrogate block.
bool is_allowed_second_byte(uint8_t in_lead, uint8_t in_byte) {
	uint8_t lowest = 0x80;
	uint8_t highest = 0xbf;
	switch (in_lead) {
		case 0xe0:
			lowest = 0xa0;
			break;
		case 0xed:
			highest = 0x9f;
			break;
		case 0xf0:
			lowest = 0x90;
			break;
		case 0xf4:
			highest = 0x8f;
			break;
		default:
			break;
	}
	return in_byte >= lowest && in_byte <= highest;
}

// Decodes the multi-byte sequence at `in_at`. The lead byte must be 0x80 or above.
Utf8Step decode_utf8_sequence(const uint8_t *in_at, const uint8_t *in_end) {
	Utf8Step step;
	const uint8_t lead = in_at[0];
	step.bytes[0] = lead;
	step.bytes_read = 1;
	const uint32_t count = utf8_sequence_length(lead);
	if (count == 0) {
		step.fault = Utf8Fault::INVALID_LEAD_BYTE;
		return step;
	}

	uint32_t value = lead & (0xff >> (count + 1));
	for (uint32_t i = 1; i < count; i++) {
		const bool available = in_at + i < in_end;
		const uint8_t byte = available ? in_at[i] : 0;
		const bool allowed = byte != 0 && (i == 1 ? is_allowed_second_byte(lead, byte) : (byte & 0xc0) == 0x80);
		if (!allowed) {
			// After a two byte lead a NUL is just a bad byte. Later it counts as the input ending.
			const bool missing = byte == 0 && (count > 2 || !available);
			step.fault = missing ? Utf8Fault::MISSING_BYTE : Utf8Fault::BAD_CONTINUATION;
			step.culprit = byte;
			// A cut short sequence of three or four bytes is replaced as one unit up to the bad byte.
			step.length = (!missing && i >= 2) ? i : 1;
			return step;
		}
		step.bytes[i] = byte;
		step.bytes_read = i + 1;
		value = (value << 6) | (byte & 0x3f);
	}

	step.value = value;
	if (count == 2 && value < 0x80) {
		step.fault = Utf8Fault::OVERLONG;
	} else if (value > 0x10ffff) {
		step.fault = Utf8Fault::OUT_OF_RANGE;
	} else {
		step.length = count;
	}
	return step;
}

String hex_byte_list(const uint8_t *in_bytes, uint32_t in_count) {
	String text;
	for (uint32_t i = 0; i < in_count; i++) {
		if (i > 0) {
			text += " ";
		}
		text += String::num_int64(in_bytes[i], 16);
	}
	return text;
}

String describe_utf8_fault(const Utf8Step &in_step) {
	const String sequence = hex_byte_list(in_step.bytes, in_step.bytes_read);
	switch (in_step.fault) {
		case Utf8Fault::INVALID_LEAD_BYTE:
			return "Invalid UTF-8 leading byte (" + sequence + ")";
		case Utf8Fault::MISSING_BYTE:
			return "Missing " + sequence + " UTF-8 continuation byte";
		case Utf8Fault::BAD_CONTINUATION:
			return "Byte " + String::num_int64(in_step.culprit, 16) + " is not a correct continuation byte after " + sequence;
		case Utf8Fault::OVERLONG:
			return "Overlong encoding (" + sequence + ")";
		default:
			return vformat("Invalid unicode codepoint (%d)", in_step.value);
	}
}

// Faults that lose data are reported as critical, the ones that only mean the input is
// malformed are not.
bool is_critical_utf8_fault(Utf8Fault in_fault) {
	return in_fault == Utf8Fault::INVALID_LEAD_BYTE || in_fault == Utf8Fault::MISSING_BYTE || in_fault == Utf8Fault::OUT_OF_RANGE;
}

bool starts_with_utf8_bom(const char *in_text) {
	return uint8_t(in_text[0]) == 0xef && uint8_t(in_text[1]) == 0xbb && uint8_t(in_text[2]) == 0xbf;
}

// Bytes one code point takes in UTF-8. Values past U+10FFFF keep the long five and six byte forms
// up to 31 bits. Larger values are written as U+FFFD, which takes three.
uint32_t utf8_width_of(uint32_t in_code_point) {
	if (in_code_point <= 0x7f) {
		return 1;
	}
	if (in_code_point <= 0x7ff) {
		return 2;
	}
	if (in_code_point <= 0xffff) {
		return 3;
	}
	if (in_code_point <= 0x1fffff) {
		return 4;
	}
	if (in_code_point <= 0x3ffffff) {
		return 5;
	}
	return in_code_point <= 0x7fffffff ? 6 : 3;
}

// Writes the code point as `in_width` bytes: a lead byte that carries the width in its top
// bits, then continuation bytes of six bits each. Returns the end of what it wrote.
uint8_t *write_utf8(uint8_t *in_out, uint32_t in_code_point, uint32_t in_width) {
	static const uint8_t LEAD_MARKS[] = { 0x00, 0x00, 0xc0, 0xe0, 0xf0, 0xf8, 0xfc };
	if (in_width == 1) {
		*in_out++ = in_code_point;
		return in_out;
	}
	uint32_t shift = 6 * (in_width - 1);
	*in_out++ = LEAD_MARKS[in_width] | (in_code_point >> shift);
	while (shift > 0) {
		shift -= 6;
		*in_out++ = 0x80 | ((in_code_point >> shift) & 0x3f);
	}
	return in_out;
}

bool is_surrogate(uint32_t in_unit) {
	return (in_unit & 0xfffff800) == 0xd800;
}

bool is_lead_surrogate(uint32_t in_unit) {
	return (in_unit & 0xfffffc00) == 0xd800;
}

bool is_trail_surrogate(uint32_t in_unit) {
	return (in_unit & 0xfffffc00) == 0xdc00;
}

uint32_t join_surrogates(uint32_t in_lead, uint32_t in_trail) {
	return (in_lead << 10) + in_trail - ((0xd800 << 10) + 0xdc00 - 0x10000);
}

// UTF-16 units to read, which end at the length given or at the first NUL.
int count_utf16_units(const char16_t *in_utf16, int in_len_arg) {
	int count = 0;
	while ((in_len_arg < 0 || count < in_len_arg) && in_utf16[count]) {
		count++;
	}
	return count;
}

} // namespace

Error String::append_utf8(const char *in_utf8, int in_len_arg) {
	if (!in_utf8) {
		return ERR_INVALID_DATA;
	}

	// The byte order mark means nothing in UTF-8, so it is skipped.
	if ((in_len_arg < 0 || in_len_arg >= 3) && starts_with_utf8_bom(in_utf8)) {
		if (in_len_arg >= 0) {
			in_len_arg -= 3;
		}
		in_utf8 += 3;
	}
	if (in_len_arg < 0) {
		in_len_arg = strlen(in_utf8);
	}

	// A character never takes less than one byte, so the byte count plus the NUL is enough room.
	const int prev_length = length();
	resize_uninitialized(prev_length + in_len_arg + 1);
	char32_t *dst = ptrw() + prev_length;

	Error result = OK;
	const uint8_t *at = reinterpret_cast<const uint8_t *>(in_utf8);
	const uint8_t *end = at + in_len_arg;
	while (at < end && *at) {
		if (*at < 0x80) {
			*dst++ = *at++;
			continue;
		}
		const Utf8Step step = decode_utf8_sequence(at, end);
		if (step.fault == Utf8Fault::NONE) {
			*dst++ = step.value;
		} else {
			print_unicode_error(describe_utf8_fault(step), is_critical_utf8_fault(step.fault));
			result = ERR_INVALID_DATA;
			*dst++ = REPLACEMENT_CODE_POINT;
		}
		at += step.length;
	}

	*dst++ = 0;
	resize_uninitialized(dst - ptr());
	return result;
}

CharString String::utf8(Vector<uint8_t> *out_ch_length_map) const {
	const int char_count = length();
	if (!char_count) {
		return CharString();
	}

	const char32_t *chars = ptr();
	uint8_t *length_map = nullptr;
	if (out_ch_length_map) {
		out_ch_length_map->resize_uninitialized(char_count);
		length_map = out_ch_length_map->ptrw();
	}

	// The first pass sizes the buffer and reports characters that UTF-8 cannot hold.
	int byte_count = 0;
	for (int i = 0; i < char_count; i++) {
		const uint32_t c = chars[i];
		if (c > 0x7fffffff) {
			print_unicode_error(vformat("Invalid unicode codepoint (%x), cannot represent as UTF-8", c), true);
		} else if (c > 0x1fffff) {
			print_unicode_error(vformat("Invalid unicode codepoint (%x)", c));
		}
		const uint32_t width = utf8_width_of(c);
		byte_count += width;
		if (length_map) {
			length_map[i] = width;
		}
	}

	CharString encoded;
	encoded.resize_uninitialized(byte_count + 1);
	uint8_t *out = reinterpret_cast<uint8_t *>(encoded.ptrw());
	for (int i = 0; i < char_count; i++) {
		const uint32_t c = chars[i] > 0x7fffffff ? REPLACEMENT_CODE_POINT : uint32_t(chars[i]);
		out = write_utf8(out, c, utf8_width_of(c));
	}
	*out = 0;
	return encoded;
}

Error String::append_utf16(const char16_t *in_utf16, int in_len_arg, bool in_default_little_endian) {
	if (!in_utf16) {
		return ERR_INVALID_DATA;
	}

	// A byte order mark in the data overrides the byte order that the caller assumed.
	bool byteswap = !in_default_little_endian;
	if ((in_len_arg < 0 || in_len_arg >= 1) && (uint16_t(in_utf16[0]) == 0xfeff || uint16_t(in_utf16[0]) == 0xfffe)) {
		byteswap = uint16_t(in_utf16[0]) == 0xfffe;
		if (in_len_arg >= 0) {
			in_len_arg -= 1;
		}
		in_utf16 += 1;
	}

	const int unit_count = count_utf16_units(in_utf16, in_len_arg);
	if (unit_count == 0) {
		return OK;
	}

	// Pairs shrink to one character, so the unit count plus the NUL is enough room.
	const int prev_length = length();
	resize_uninitialized(prev_length + unit_count + 1);
	char32_t *dst = ptrw() + prev_length;

	bool decode_error = false;
	uint32_t held_lead = 0; // A lead surrogate that waits for its trail. Zero when there is none.
	uint32_t previous = 0;
	for (int i = 0; i < unit_count; i++) {
		const uint32_t unit = byteswap ? BSWAP16(in_utf16[i]) : in_utf16[i];
		if (held_lead && is_trail_surrogate(unit)) {
			*dst++ = join_surrogates(held_lead, unit);
			held_lead = 0;
			previous = unit;
			continue;
		}
		if (held_lead) {
			print_unicode_error(vformat("Unpaired lead surrogate (%x [trail?] %x)", held_lead, unit));
			decode_error = true;
			*dst++ = held_lead;
			held_lead = 0;
		}
		if (is_lead_surrogate(unit)) {
			held_lead = unit;
		} else {
			if (is_trail_surrogate(unit)) {
				print_unicode_error(vformat("Unpaired trail surrogate (%x [lead?] %x)", previous, unit));
				decode_error = true;
			}
			*dst++ = unit;
		}
		previous = unit;
	}
	if (held_lead) {
		print_unicode_error(vformat("Unpaired lead surrogate (%x [eol])", held_lead));
		decode_error = true;
		*dst++ = held_lead;
	}

	*dst++ = 0;
	resize_uninitialized(dst - ptr());
	return decode_error ? ERR_PARSE_ERROR : OK;
}

Char16String String::utf16() const {
	const int char_count = length();
	if (!char_count) {
		return Char16String();
	}

	const char32_t *chars = ptr();
	int unit_count = 0;
	for (int i = 0; i < char_count; i++) {
		const uint32_t c = chars[i];
		if (c > 0x10ffff) {
			print_unicode_error(vformat("Invalid unicode codepoint (%x), cannot represent as UTF-16", c), true);
		} else if (is_surrogate(c)) {
			print_unicode_error(vformat("Unpaired surrogate (%x)", c));
		}
		unit_count += (c > 0xffff && c <= 0x10ffff) ? 2 : 1;
	}

	Char16String encoded;
	encoded.resize_uninitialized(unit_count + 1);
	uint16_t *out = reinterpret_cast<uint16_t *>(encoded.ptrw());
	for (int i = 0; i < char_count; i++) {
		const uint32_t c = chars[i];
		if (c > 0xffff && c <= 0x10ffff) {
			*out++ = (c >> 10) + 0xd7c0; // Lead surrogate.
			*out++ = (c & 0x3ff) | 0xdc00; // Trail surrogate.
		} else {
			*out++ = c <= 0xffff ? c : REPLACEMENT_CODE_POINT;
		}
	}
	*out = 0;
	return encoded;
}

namespace {

struct RadixParse {
	enum class Status {
		OK,
		BAD_DIGIT,
		OUT_OF_RANGE,
	};

	Status status = Status::OK;
	// The parsed number, or the nearest limit when it does not fit.
	int64_t value = 0;
	char32_t bad_digit = 0;
};

// Reads an optional '-', an optional prefix such as "0x" and then digits in the given radix.
// The prefix is only recognized when more than two characters are present, so "0x" alone fails as a number.
template <int RADIX>
RadixParse parse_prefixed_integer(const String &in_text, char32_t in_prefix_letter) {
	RadixParse parsed;
	if (in_text.is_empty()) {
		return parsed;
	}

	const char32_t *chars = in_text.ptr();
	const bool negative = chars[0] == '-';
	if (negative) {
		chars++;
	}
	if (in_text.length() > 2 && chars[0] == '0' && lower_case(chars[1]) == in_prefix_letter) {
		chars += 2;
	}

	uint64_t magnitude = 0;
	for (; *chars; chars++) {
		const int digit = digit_value(*chars);
		if (digit < 0 || digit >= RADIX) {
			parsed.status = RadixParse::Status::BAD_DIGIT;
			parsed.bad_digit = *chars;
			return parsed;
		}
		if (overflows_int64<RADIX>(magnitude, digit, negative)) {
			parsed.status = RadixParse::Status::OUT_OF_RANGE;
			parsed.value = negative ? INT64_MIN : INT64_MAX;
			return parsed;
		}
		magnitude = magnitude * RADIX + digit;
	}
	parsed.value = signed_from_magnitude(magnitude, negative);
	return parsed;
}

} // namespace

int64_t String::hex_to_int() const {
	const RadixParse parsed = parse_prefixed_integer<16>(*this, 'x');
	switch (parsed.status) {
		case RadixParse::Status::OK:
			return parsed.value;
		case RadixParse::Status::BAD_DIGIT:
			RETURN_VALUE_AFTER_ERROR_MSG(0, vformat(R"(Invalid hexadecimal notation character "%c" (U+%04X) in string "%s".)", parsed.bad_digit, static_cast<int32_t>(parsed.bad_digit), *this));
		case RadixParse::Status::OUT_OF_RANGE:
			RETURN_VALUE_AFTER_ERROR_MSG(parsed.value, int64_range_message(*this, parsed.value < 0));
	}
	return 0;
}

int64_t String::bin_to_int() const {
	const RadixParse parsed = parse_prefixed_integer<2>(*this, 'b');
	switch (parsed.status) {
		case RadixParse::Status::OK:
			return parsed.value;
		case RadixParse::Status::BAD_DIGIT:
			return 0;
		case RadixParse::Status::OUT_OF_RANGE:
			RETURN_VALUE_AFTER_ERROR_MSG(parsed.value, int64_range_message(*this, parsed.value < 0));
	}
	return 0;
}

// Adds up the decimal digits found in the first `in_count` characters. Characters that are not digits
// are skipped, and a '-' met before the first non-zero digit flips the sign.
template <typename CHAR, typename TEXT>
static int64_t sum_decimal_digits(const TEXT &in_text, int in_count) {
	uint64_t magnitude = 0;
	bool negative = false;

	for (int i = 0; i < in_count; i++) {
		const CHAR c = in_text[i];
		if (is_digit(c)) {
			const int digit = c - '0';
			if (overflows_int64<10>(magnitude, digit, negative)) {
				RETURN_VALUE_AFTER_ERROR_MSG(negative ? INT64_MIN : INT64_MAX, int64_range_message(String(in_text), negative));
			}
			magnitude = magnitude * 10 + digit;
		} else if (magnitude == 0 && c == '-') {
			negative = !negative;
		}
	}
	return signed_from_magnitude(magnitude, negative);
}

// With no length given, the number ends at the first period or at the terminator.
template <typename CHAR>
static int64_t decimal_value_of(const CHAR *in_text, int in_length) {
	int count = in_length;
	if (count < 0) {
		count = 0;
		while (in_text[count] != 0 && in_text[count] != '.') {
			count++;
		}
	}
	return sum_decimal_digits<CHAR>(in_text, count);
}

int64_t String::to_int() const {
	if (length() == 0) {
		return 0;
	}

	const int period = find_char('.');
	return sum_decimal_digits<char32_t>(*this, period >= 0 ? period : length());
}

int64_t String::to_int(const char *in_str, int in_len_arg) {
	return decimal_value_of(in_str, in_len_arg);
}

int64_t String::to_int(const wchar_t *in_str, int in_len_arg) {
	return decimal_value_of(in_str, in_len_arg);
}

bool String::is_numeric() const {
	const int total = length();
	if (total == 0) {
		return false;
	}

	// Only the shape is checked, so a lone "-" or "." passes.
	const char32_t *chars = ptr();
	bool period_seen = false;
	for (int i = chars[0] == '-' ? 1 : 0; i < total; i++) {
		if (chars[i] == '.') {
			if (period_seen) {
				return false;
			}
			period_seen = true;
		} else if (!is_digit(chars[i])) {
			return false;
		}
	}
	return true;
}

namespace {

// A power of ten above this overflows or underflows a double, so bigger ones are not computed.
constexpr int MAX_DECIMAL_EXPONENT = 511;
// Digits past this count cannot change the value of a double.
constexpr int MAX_MANTISSA_DIGITS = 18;
// Exponent digits stop adding up here, so a very long exponent cannot overflow an int.
constexpr int EXPONENT_LIMIT = 100000000;
// 10 raised to 2^i. Every exponent up to 511 is a product of these, one per set bit.
constexpr double POWERS_OF_TEN_BY_BIT[] = { 10., 100., 1.0e4, 1.0e8, 1.0e16, 1.0e32, 1.0e64, 1.0e128, 1.0e256 };

template <typename C>
const C *skip_leading_blanks(const C *in_text) {
	while (*in_text == ' ' || *in_text == '\t' || *in_text == '\n') {
		in_text++;
	}
	return in_text;
}

// The digits of a number read as one integer, and the power of ten that puts its point back.
template <typename C>
struct Mantissa {
	uint64_t digits = 0;
	int power_of_ten = 0;
	bool has_digits = false;
	const C *end = nullptr;
};

template <typename C>
Mantissa<C> read_mantissa(const C *in_text) {
	Mantissa<C> mantissa;
	int digit_count = 0;
	int kept_digits = 0;
	// Kept digits and leading zeros that sit after the point. Each one moves the point left.
	int fraction_digits = 0;
	// Digits before the point that did not fit. Each one moves the point right.
	int dropped_whole_digits = 0;
	bool seen_point = false;
	const C *p = in_text;
	for (;; ++p) {
		if (is_digit(char32_t(*p))) {
			const int digit = *p - '0';
			digit_count++;
			// Leading zeros carry no value, so they must not use up the digit budget.
			const bool leading_zero = kept_digits == 0 && digit == 0;
			if (leading_zero || kept_digits < MAX_MANTISSA_DIGITS) {
				if (!leading_zero) {
					mantissa.digits = mantissa.digits * 10 + digit;
					kept_digits++;
				}
				fraction_digits += seen_point ? 1 : 0;
			} else if (!seen_point) {
				dropped_whole_digits++;
			}
		} else if (*p == '.' && !seen_point) {
			seen_point = true;
		} else {
			break;
		}
	}
	mantissa.end = p;
	mantissa.has_digits = digit_count > 0;
	mantissa.power_of_ten = dropped_whole_digits - fraction_digits;
	return mantissa;
}

// The part after the mantissa. A lone "e" without digits is DANGLING: the number ends before it.
template <typename C>
struct ExponentPart {
	enum class State : uint8_t {
		ABSENT,
		VALID,
		DANGLING,
	};
	State state = State::ABSENT;
	int value = 0;
	const C *end = nullptr;
};

template <typename C>
ExponentPart<C> read_exponent(const C *in_text) {
	ExponentPart<C> part;
	part.end = in_text;
	if (*in_text != 'e' && *in_text != 'E') {
		return part;
	}

	const C *p = in_text + 1;
	const bool negative = *p == '-';
	if (negative || *p == '+') {
		p++;
	}
	if (!is_digit(char32_t(*p))) {
		part.state = ExponentPart<C>::State::DANGLING;
		return part;
	}

	int magnitude = 0;
	for (; is_digit(char32_t(*p)); p++) {
		if (magnitude < EXPONENT_LIMIT) {
			magnitude = magnitude * 10 + (*p - '0');
		}
	}
	part.state = ExponentPart<C>::State::VALID;
	part.value = negative ? -magnitude : magnitude;
	part.end = p;
	return part;
}

// Multiplying one power of ten per set bit keeps the rounding the same for every caller.
double scale_by_power_of_ten(double in_value, int in_power) {
	const bool divide = in_power < 0;
	int power = divide ? -in_power : in_power;
	if (power > MAX_DECIMAL_EXPONENT) {
		power = MAX_DECIMAL_EXPONENT;
		PRINT_WARNING("Exponent too high");
	}

	double scale = 1.0;
	for (const double *entry = POWERS_OF_TEN_BY_BIT; power != 0; power >>= 1, ++entry) {
		if (power & 1) {
			scale *= *entry;
		}
	}
	return divide ? in_value / scale : in_value * scale;
}

// Reads a decimal number such as " -12.5e3" and stores where it stopped in `out_end` if given.
// Text without any digit gives zero and stops where it began.
template <typename C>
double read_decimal_number(const C *in_text, const C **out_end) {
	const C *p = skip_leading_blanks(in_text);
	const bool negative = *p == '-';
	if (negative || *p == '+') {
		p++;
	}

	const Mantissa<C> mantissa = read_mantissa(p);
	if (!mantissa.has_digits) {
		if (out_end != nullptr) {
			*out_end = in_text;
		}
		return negative ? -0.0 : 0.0;
	}

	double value = static_cast<double>(mantissa.digits);
	const ExponentPart<C> exponent = read_exponent(mantissa.end);
	// A dangling "e" skips the scaling as well, so "1.5e" reads as 15.
	if (exponent.state != ExponentPart<C>::State::DANGLING) {
		value = scale_by_power_of_ten(value, mantissa.power_of_ten + exponent.value);
	}
	if (out_end != nullptr) {
		*out_end = exponent.end;
	}
	return negative ? -value : value;
}

} // namespace

double String::to_float(const char *in_str) {
	return read_decimal_number<char>(in_str, nullptr);
}

double String::to_float(const char32_t *in_str, const char32_t **out_end_arg) {
	return read_decimal_number<char32_t>(in_str, out_end_arg);
}

double String::to_float(const wchar_t *in_str, const wchar_t **out_end_arg) {
	return read_decimal_number<wchar_t>(in_str, out_end_arg);
}

uint32_t String::num_characters(int64_t in_int) {
	int r = 1;
	if (in_int < 0) {
		r += 1;
		if (in_int == INT64_MIN) {
			in_int = INT64_MAX;
		} else {
			in_int = -in_int;
		}
	}
	while (in_int >= 10) {
		in_int /= 10;
		r++;
	}
	return r;
}

int64_t String::to_int(const char32_t *in_str, int in_len_arg, bool in_clamp) {
	if (in_len_arg == 0 || !in_str[0]) {
		return 0;
	}

	// A negative length means the text runs to its terminator.
	const auto has_char_at = [&](int in_index) { return in_str[in_index] != 0 && (in_len_arg < 0 || in_index < in_len_arg); };
	const auto is_sign = [&](int in_index) { return in_str[in_index] == '-' || in_str[in_index] == '+'; };

	int i = 0;
	while (has_char_at(i) && !is_digit(in_str[i]) && !is_sign(i)) {
		i++;
	}

	bool negative = false;
	if (has_char_at(i) && is_sign(i)) {
		negative = in_str[i] == '-';
		i++;
	}

	uint64_t magnitude = 0;
	for (; has_char_at(i) && is_digit(in_str[i]); i++) {
		const int digit = in_str[i] - '0';
		if (overflows_int64<10>(magnitude, digit, negative)) {
			const int64_t limit = negative ? INT64_MIN : INT64_MAX;
			if (in_clamp) {
				return limit;
			}
			int text_length = 0;
			while (has_char_at(text_length)) {
				text_length++;
			}
			RETURN_VALUE_AFTER_ERROR_MSG(limit, int64_range_message(utf32_unchecked(Span(in_str, text_length)), negative));
		}
		magnitude = magnitude * 10 + digit;
	}
	return signed_from_magnitude(magnitude, negative);
}

double String::to_float() const {
	if (is_empty()) {
		return 0;
	}
	return read_decimal_number<char32_t>(get_data(), nullptr);
}

namespace {

// djb2 starts from 5381 and folds in each character as hash * 33 + character. Hash tables and
// saved files depend on these values, so the formula cannot change.
constexpr uint32_t DJB2_SEED = 5381;

// Characters are widened as unsigned values, so a signed char type cannot add a negative number.
template <typename Hash, typename Char>
Hash djb2_until_terminator(const Char *in_text) {
	Hash hash = DJB2_SEED;
	for (; *in_text != 0; ++in_text) {
		hash = hash * 33 + static_cast<std::make_unsigned_t<Char>>(*in_text);
	}
	return hash;
}

template <typename Hash, typename Char>
Hash djb2_of_count(const Char *in_text, int in_count) {
	Hash hash = DJB2_SEED;
	for (int i = 0; i < in_count; i++) {
		hash = hash * 33 + static_cast<std::make_unsigned_t<Char>>(in_text[i]);
	}
	return hash;
}

using DigestFunction = Error (*)(const uint8_t *, size_t, unsigned char *);

// The digest of the UTF-8 bytes of a string.
template <size_t DIGEST_SIZE>
Vector<uint8_t> digest_of_utf8(const String &in_text, DigestFunction in_digest) {
	const CharString utf8 = in_text.utf8();
	Vector<uint8_t> digest;
	digest.resize_uninitialized(DIGEST_SIZE);
	in_digest(reinterpret_cast<const uint8_t *>(utf8.ptr()), utf8.length(), digest.ptrw());
	return digest;
}

} // namespace

uint32_t String::hash(const char *in_cstr) {
	return djb2_until_terminator<uint32_t>(in_cstr);
}

uint32_t String::hash(const char *in_cstr, int in_len_arg) {
	return djb2_of_count<uint32_t>(in_cstr, in_len_arg);
}

uint32_t String::hash(const wchar_t *in_cstr) {
	return djb2_until_terminator<uint32_t>(in_cstr);
}

uint32_t String::hash(const wchar_t *in_cstr, int in_len_arg) {
	return djb2_of_count<uint32_t>(in_cstr, in_len_arg);
}

uint32_t String::hash(const char32_t *in_cstr) {
	return djb2_until_terminator<uint32_t>(in_cstr);
}

uint32_t String::hash(const char32_t *in_cstr, int in_len_arg) {
	return djb2_of_count<uint32_t>(in_cstr, in_len_arg);
}

uint32_t String::hash() const {
	return djb2_until_terminator<uint32_t>(get_data());
}

uint64_t String::hash64() const {
	return djb2_until_terminator<uint64_t>(get_data());
}

Vector<uint8_t> String::md5_buffer() const {
	return digest_of_utf8<16>(*this, CryptoCore::md5);
}

Vector<uint8_t> String::sha1_buffer() const {
	return digest_of_utf8<20>(*this, CryptoCore::sha1);
}

Vector<uint8_t> String::sha256_buffer() const {
	return digest_of_utf8<32>(*this, CryptoCore::sha256);
}

String String::md5_text() const {
	const Vector<uint8_t> digest = md5_buffer();
	return hex_encode_buffer(digest.ptr(), digest.size());
}

String String::sha1_text() const {
	const Vector<uint8_t> digest = sha1_buffer();
	return hex_encode_buffer(digest.ptr(), digest.size());
}

String String::sha256_text() const {
	const Vector<uint8_t> digest = sha256_buffer();
	return hex_encode_buffer(digest.ptr(), digest.size());
}

String String::insert(int in_at_pos, const String &in_string_arg) const {
	if (in_string_arg.is_empty() || in_at_pos < 0) {
		return *this;
	}

	if (in_at_pos > length()) {
		in_at_pos = length();
	}

	String ret;
	ret.resize_uninitialized(length() + in_string_arg.length() + 1);
	char32_t *ret_ptrw = ret.ptrw();
	const char32_t *this_ptr = ptr();

	if (in_at_pos > 0) {
		memcpy(ret_ptrw, this_ptr, in_at_pos * sizeof(char32_t));
		ret_ptrw += in_at_pos;
	}

	memcpy(ret_ptrw, in_string_arg.ptr(), in_string_arg.length() * sizeof(char32_t));
	ret_ptrw += in_string_arg.length();

	if (in_at_pos < length()) {
		memcpy(ret_ptrw, this_ptr + in_at_pos, (length() - in_at_pos) * sizeof(char32_t));
		ret_ptrw += length() - in_at_pos;
	}

	*ret_ptrw = 0;

	return ret;
}

String String::erase(int in_pos_arg, int in_chars) const {
	RETURN_VALUE_IF_MSG(in_pos_arg < 0, "", vformat("Invalid starting position for `String.erase()`: %d. Starting position must be positive or zero.", in_pos_arg));
	RETURN_VALUE_IF_MSG(in_chars < 0, "", vformat("Invalid character count for `String.erase()`: %d. Character count must be positive or zero.", in_chars));
	return left(in_pos_arg) + substr(in_pos_arg + in_chars);
}

template <class T>
static bool _contains_char(char32_t in_c, const T *in_chars, int in_chars_len) {
	for (int i = 0; i < in_chars_len; ++i) {
		if (in_c == (char32_t)in_chars[i]) {
			return true;
		}
	}

	return false;
}

template <typename MATCHER>
static int find_first_match(const char32_t *in_chars, int in_length, MATCHER in_is_match) {
	int index = 0;
	while (index < in_length && !in_is_match(in_chars[index])) {
		index++;
	}
	return index;
}

// Copy of the text without the characters the matcher accepts. The text itself is returned when
// nothing matches, which keeps the shared storage.
template <typename MATCHER>
static String without_matches(const String &in_text, MATCHER in_is_removed) {
	const int length = in_text.length();
	const char32_t *chars = in_text.ptr();
	const int first = find_first_match(chars, length, in_is_removed);
	if (first == length) {
		return in_text;
	}

	// At least one character is dropped, so a buffer of the old length holds the rest and the terminator.
	String result;
	result.resize_uninitialized(length);
	char32_t *out = result.ptrw();
	memcpy(out, chars, first * sizeof(char32_t));

	int kept = first;
	for (int i = first + 1; i < length; i++) {
		if (!in_is_removed(chars[i])) {
			out[kept++] = chars[i];
		}
	}
	out[kept] = 0;
	result.resize_uninitialized(kept + 1);
	return result;
}

// Copy of the text where every character the matcher accepts is swapped for `in_replacement`.
template <typename MATCHER>
static String with_matches_replaced(const String &in_text, MATCHER in_is_replaced, char32_t in_replacement) {
	const int length = in_text.length();
	const char32_t *chars = in_text.ptr();
	const int first = find_first_match(chars, length, in_is_replaced);
	if (first == length) {
		return in_text;
	}

	String result;
	result.resize_uninitialized(length + 1);
	char32_t *out = result.ptrw();
	memcpy(out, chars, first * sizeof(char32_t));
	for (int i = first; i < length; i++) {
		out[i] = in_is_replaced(chars[i]) ? in_replacement : chars[i];
	}
	out[length] = 0;
	return result;
}

String String::remove_char(char32_t in_char) const {
	if (in_char == 0) {
		return *this;
	}
	return without_matches(*this, [in_char](char32_t in_candidate) { return in_candidate == in_char; });
}

template <class T>
static String remove_any_of(const String &in_text, const T *in_chars, int in_count) {
	if (in_count == 0) {
		return in_text;
	}
	// A single character goes through remove_char, which ignores the NUL character.
	if (in_count == 1) {
		return in_text.remove_char(*in_chars);
	}
	return without_matches(in_text, [&](char32_t in_char) { return _contains_char(in_char, in_chars, in_count); });
}

String String::remove_chars(const String &in_chars) const {
	return remove_any_of(*this, in_chars.ptr(), in_chars.length());
}

String String::remove_chars(const char *in_chars) const {
	return remove_any_of(*this, in_chars, strlen(in_chars));
}

String String::substr(int in_from, int in_chars) const {
	if (in_chars == -1) {
		in_chars = length() - in_from;
	}

	if (is_empty() || in_from < 0 || in_from >= length() || in_chars <= 0) {
		return "";
	}

	if ((in_from + in_chars) > length()) {
		in_chars = length() - in_from;
	}

	if (in_from == 0 && in_chars >= length()) {
		return String(*this);
	}

	String s;
	s.append_utf32_unchecked(Span(ptr() + in_from, in_chars));
	return s;
}

int String::find(const String &in_str, int in_from) const {
	const int str_len = in_str.length();
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || in_str.is_empty()) {
		return -1; // Still out of bounds
	}

	if (in_str.length() == 1) {
		// Optimize with single-char implementation.
		return span().find(in_str[0], in_from);
	}

	return span().find_sequence(in_str.span(), in_from);
}

int String::find(const char *in_str, int in_from) const {
	const int str_len = strlen(in_str);
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || str_len == 0) {
		return -1; // Still out of bounds
	}

	if (str_len == 1) {
		return find_char(*in_str, in_from); // Optimize with single-char find.
	}

	return span().find_sequence(Span((const unsigned char *)in_str, str_len), in_from);
}

int String::find_char(char32_t in_char, int in_from) const {
	if (in_from < 0) {
		in_from = length() + in_from;
	}
	if (in_from < 0 || in_from >= length()) {
		return -1;
	}
	return span().find(in_char, in_from);
}

int String::findmk(const Vector<String> &in_keys, int in_from, int *out_key) const {
	if (in_from < 0 || in_keys.is_empty() || is_empty()) {
		return -1;
	}

	const char32_t *chars = get_data();
	const int text_length = length();
	const String *keys = in_keys.ptr();
	const int key_count = in_keys.size();
	// Keys are tried in the order given, so an earlier key wins when several start at the same position.
	for (int at = in_from; at < text_length; at++) {
		for (int key = 0; key < key_count; key++) {
			const int key_length = keys[key].length();
			if (at + key_length <= text_length && are_spans_equal(chars + at, keys[key].get_data(), key_length)) {
				if (out_key) {
					*out_key = key;
				}
				return at;
			}
		}
	}
	return -1;
}

int String::findn(const String &in_str, int in_from) const {
	const int str_len = in_str.length();
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || in_str.is_empty()) {
		return -1; // Still out of bounds
	}

	const char32_t *src = get_data();
	const char32_t *str = in_str.get_data();

	for (int i = in_from; i <= (len - str_len); i++) {
		if (strings_equal_lower(src + i, str, str_len)) {
			return i;
		}
	}

	return -1;
}

int String::findn(const char *in_str, int in_from) const {
	const int str_len = strlen(in_str);
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || str_len == 0) {
		return -1; // Still out of bounds
	}

	const char32_t *src = get_data();

	for (int i = in_from; i <= (len - str_len); i++) {
		if (strings_equal_lower(src + i, in_str, str_len)) {
			return i;
		}
	}

	return -1;
}

int String::rfind(const String &in_str, int in_from) const {
	const int str_len = in_str.length();
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || in_str.is_empty()) {
		return -1; // Still out of bounds
	}

	if (in_str.length() == 1) {
		// Optimize with single-char implementation.
		return span().rfind(in_str[0], in_from);
	}

	return span().rfind_sequence(in_str.span(), in_from);
}

int String::rfind(const char *in_str, int in_from) const {
	const int str_len = strlen(in_str);
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || str_len == 0) {
		return -1; // Still out of bounds
	}

	if (str_len == 1) {
		// Optimize with single-char implementation.
		return span().rfind(in_str[0], in_from);
	}

	return span().rfind_sequence(Span((const unsigned char *)in_str, str_len), in_from);
}

int String::rfind_char(char32_t in_char, int in_from) const {
	if (in_from < 0) {
		in_from = length() + in_from;
	}
	if (in_from < 0 || in_from >= length()) {
		return -1;
	}
	return span().rfind(in_char, in_from);
}

int String::rfindn(const String &in_str, int in_from) const {
	const int str_len = in_str.length();
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || in_str.is_empty()) {
		return -1; // Still out of bounds
	}

	const char32_t *src = get_data();
	const char32_t *str = in_str.get_data();

	for (int i = in_from; i >= 0; i--) {
		if (strings_equal_lower(src + i, str, str_len)) {
			return i;
		}
	}

	return -1;
}

int String::rfindn(const char *in_str, int in_from) const {
	const int str_len = strlen(in_str);
	const int len = length();

	if (in_from < 0) {
		in_from = len - str_len + in_from + 1;
	}
	if (in_from < 0 || in_from > len - str_len || str_len == 0) {
		return -1; // Still out of bounds
	}

	const char32_t *src = get_data();

	for (int i = in_from; i >= 0; i--) {
		if (strings_equal_lower(src + i, in_str, str_len)) {
			return i;
		}
	}

	return -1;
}

bool String::ends_with(const String &in_string_arg) const {
	const int l = in_string_arg.length();
	if (l > length()) {
		return false;
	}
	if (l == 0) {
		return true;
	}

	return memcmp(ptr() + (length() - l), in_string_arg.ptr(), l * sizeof(char32_t)) == 0;
}

bool String::ends_with(const char *in_suffix) const {
	if (!in_suffix) {
		return false;
	}

	const int suffix_length = strlen(in_suffix);
	if (suffix_length > length()) {
		return false;
	}

	const char32_t *tail = ptr() + (length() - suffix_length);
	for (int i = 0; i < suffix_length; i++) {
		// Bytes above 127 widen to code points that no text contains, so such a suffix never matches.
		if (static_cast<char32_t>(in_suffix[i]) != tail[i]) {
			return false;
		}
	}
	return true;
}

bool String::begins_with(const String &in_string_arg) const {
	const int l = in_string_arg.length();
	if (l > length()) {
		return false;
	}
	if (l == 0) {
		return true;
	}

	return memcmp(ptr(), in_string_arg.ptr(), l * sizeof(char32_t)) == 0;
}

bool String::begins_with(const char *in_string_arg) const {
	if (!in_string_arg) {
		return false;
	}

	int l = length();
	if (l == 0) {
		return *in_string_arg == 0;
	}

	const char32_t *str = &operator[](0);
	int i = 0;

	while (*in_string_arg && i < l) {
		if ((char32_t)*in_string_arg != str[i]) {
			return false;
		}
		i++;
		in_string_arg++;
	}

	return *in_string_arg == 0;
}

bool String::is_enclosed_in(const String &in_string_arg) const {
	return begins_with(in_string_arg) && ends_with(in_string_arg);
}

bool String::is_subsequence_of(const String &in_string_arg) const {
	return _base_is_subsequence_of(in_string_arg, false);
}

bool String::is_subsequence_ofn(const String &in_string_arg) const {
	return _base_is_subsequence_of(in_string_arg, true);
}

bool String::is_quoted() const {
	return is_enclosed_in("\"") || is_enclosed_in("'");
}

bool String::is_lowercase() const {
	for (const char32_t *at = get_data(); *at; at++) {
		if (is_unicode_upper_case(*at)) {
			return false;
		}
	}
	return true;
}

int String::_count(const String &in_string_arg, int in_from, int in_to, bool in_case_insensitive) const {
	if (in_string_arg.is_empty()) {
		return 0;
	}
	int len = length();
	int slen = in_string_arg.length();
	if (len < slen) {
		return 0;
	}
	String str;
	if (in_from >= 0 && in_to >= 0) {
		if (in_to == 0) {
			in_to = len;
		} else if (in_from >= in_to) {
			return 0;
		}
		if (in_from == 0 && in_to == len) {
			str = *this;
		} else {
			str = substr(in_from, in_to - in_from);
		}
	} else {
		return 0;
	}
	int c = 0;
	int idx = 0;
	while ((idx = in_case_insensitive ? str.findn(in_string_arg, idx) : str.find(in_string_arg, idx)) != -1) {
		// Skip the occurrence itself.
		idx += slen;
		++c;
	}
	return c;
}

int String::_count(const char *in_string_arg, int in_from, int in_to, bool in_case_insensitive) const {
	int substring_length = strlen(in_string_arg);
	if (substring_length == 0) {
		return 0;
	}
	const int source_length = length();

	if (source_length < substring_length) {
		return 0;
	}
	String str;
	int search_limit = in_to;
	if (in_from >= 0 && in_to >= 0) {
		if (in_to == 0) {
			search_limit = source_length;
		} else if (in_from >= in_to) {
			return 0;
		}
		if (in_from == 0 && search_limit == source_length) {
			str = *this;
		} else {
			str = substr(in_from, search_limit - in_from);
		}
	} else {
		return 0;
	}
	int c = 0;
	int idx = 0;
	while ((idx = in_case_insensitive ? str.findn(in_string_arg, idx) : str.find(in_string_arg, idx)) != -1) {
		// Skip the occurrence itself.
		idx += substring_length;
		++c;
	}
	return c;
}

int String::count(const String &in_string_arg, int in_from, int in_to) const {
	return _count(in_string_arg, in_from, in_to, false);
}

int String::count(const char *in_string_arg, int in_from, int in_to) const {
	return _count(in_string_arg, in_from, in_to, false);
}

int String::countn(const String &in_string_arg, int in_from, int in_to) const {
	return _count(in_string_arg, in_from, in_to, true);
}

int String::countn(const char *in_string_arg, int in_from, int in_to) const {
	return _count(in_string_arg, in_from, in_to, true);
}

bool String::_base_is_subsequence_of(const String &in_string_arg, bool in_case_insensitive) const {
	int len = length();
	if (len == 0) {
		// Technically an empty string is subsequence of any string
		return true;
	}

	if (len > in_string_arg.length()) {
		return false;
	}

	const char32_t *src = &operator[](0);
	const char32_t *tgt = &in_string_arg[0];

	for (; *src && *tgt; tgt++) {
		bool match = false;
		if (in_case_insensitive) {
			char32_t srcc = unicode_to_lower_case(*src);
			char32_t tgtc = unicode_to_lower_case(*tgt);
			match = srcc == tgtc;
		} else {
			match = *src == *tgt;
		}
		if (match) {
			src++;
			if (!*src) {
				return true;
			}
		}
	}

	return false;
}

Vector<String> String::bigrams() const {
	const int pair_count = length() - 1;
	Vector<String> pairs;
	if (pair_count <= 0) {
		return pairs;
	}
	pairs.resize_initialized(pair_count);
	String *out = pairs.ptrw();
	for (int i = 0; i < pair_count; i++) {
		out[i] = substr(i, 2);
	}
	return pairs;
}

// Similarity according to Sorensen-Dice coefficient
// Sorensen-Dice coefficient: twice the number of character pairs both strings share, divided by the number
// of pairs in both. A pair of this string counts once, however often the other string has it.
float String::similarity(const String &in_other) const {
	if (*this == in_other) {
		return 1.0f;
	}
	if (length() < 2 || in_other.length() < 2) {
		// Without a pair there is nothing to compare.
		return 0.0f;
	}

	const int own_pair_count = length() - 1;
	const int other_pair_count = in_other.length() - 1;
	const char32_t *own = ptr();
	const char32_t *other = in_other.ptr();
	int shared_pair_count = 0;
	for (int i = 0; i < own_pair_count; i++) {
		for (int j = 0; j < other_pair_count; j++) {
			if (own[i] == other[j] && own[i + 1] == other[j + 1]) {
				shared_pair_count++;
				break;
			}
		}
	}
	return (2.0f * shared_pair_count) / (own_pair_count + other_pair_count);
}

static bool _wildcard_match(const char32_t *in_pattern, const char32_t *in_string_arg, bool in_case_sensitive) {
	switch (*in_pattern) {
		case '\0':
			return !*in_string_arg;
		case '*':
			return _wildcard_match(in_pattern + 1, in_string_arg, in_case_sensitive) || (*in_string_arg && _wildcard_match(in_pattern, in_string_arg + 1, in_case_sensitive));
		case '?':
			return *in_string_arg && (*in_string_arg != '.') && _wildcard_match(in_pattern + 1, in_string_arg + 1, in_case_sensitive);
		default:

			return (in_case_sensitive ? (*in_string_arg == *in_pattern) : (unicode_to_upper_case(*in_string_arg) == unicode_to_upper_case(*in_pattern))) && _wildcard_match(in_pattern + 1, in_string_arg + 1, in_case_sensitive);
	}
}

bool String::match(const String &in_wildcard) const {
	if (!in_wildcard.length() || !length()) {
		return false;
	}

	return _wildcard_match(in_wildcard.get_data(), get_data(), true);
}

bool String::matchn(const String &in_wildcard) const {
	if (!in_wildcard.length() || !length()) {
		return false;
	}
	return _wildcard_match(in_wildcard.get_data(), get_data(), false);
}

namespace {

// Appends the start of every non-overlapping occurrence of `in_key` to `out_positions`. Returns false when
// the key is too long to step over.
template <typename KEY>
bool find_occurrences(const String &in_text, const KEY &in_key, bool in_ignore_case, int in_from, LocalVector<int> &out_positions) {
	const int key_length = pattern_length_of(in_key);
	int search_from = in_from;
	while (true) {
		const int at = in_ignore_case ? in_text.findn(in_key, search_from) : in_text.find(in_key, search_from);
		if (at < 0) {
			return true;
		}
		out_positions.push_back(at);
		RETURN_VALUE_IF_MSG(int64_t(at) + key_length > INT32_MAX, false, "Key length too long");
		search_from = at + key_length;
	}
}

// Builds a copy of a text in which the keys that start at the given sorted positions are replaced.
String replace_at_positions(const String &in_text, const int *in_positions, int in_position_count, int in_key_length, const String &in_with) {
	const int text_length = in_text.length();
	const int with_length = in_with.length();

	String replaced;
	replaced.resize_uninitialized(text_length + in_position_count * (with_length - in_key_length) + 1);
	char32_t *out = replaced.ptrw();
	const char32_t *text = in_text.ptr();

	int copied_up_to = 0;
	for (int i = 0; i < in_position_count; i++) {
		out = copy_characters(out, text + copied_up_to, in_positions[i] - copied_up_to);
		out = copy_characters(out, in_with.ptr(), with_length);
		copied_up_to = in_positions[i] + in_key_length;
	}
	out = copy_characters(out, text + copied_up_to, text_length - copied_up_to);
	*out = 0;
	return replaced;
}

// A replacement given as a C string is read as Latin-1.
const String &as_string(const String &in_text) {
	return in_text;
}

String as_string(const char *in_chars) {
	return String(in_chars);
}

template <typename KEY, typename WITH>
String replace_occurrences(const String &in_text, const KEY &in_key, const WITH &in_with, bool in_ignore_case, int in_from = 0) {
	const int key_length = pattern_length_of(in_key);
	if (key_length == 0 || in_text.is_empty()) {
		return in_text;
	}

	LocalVector<int> positions;
	if (!find_occurrences(in_text, in_key, in_ignore_case, in_from, positions) || positions.is_empty()) {
		return in_text;
	}
	return replace_at_positions(in_text, positions.ptr(), int(positions.size()), key_length, as_string(in_with));
}

template <typename KEY, typename WITH>
String replace_first_occurrence(const String &in_text, const KEY &in_key, const WITH &in_with) {
	const int at = in_text.find(in_key);
	if (at < 0) {
		return in_text;
	}
	return replace_at_positions(in_text, &at, 1, pattern_length_of(in_key), as_string(in_with));
}

// With an underscore in the placeholder the underscore stands for the position of the value. Without one the
// values replace the first remaining placeholder in turn.
String format_with_array(const String &in_text, const Array &in_values, const String &in_placeholder) {
	String formatted = in_text;
	for (int i = 0; i < in_values.size(); i++) {
		const String value = in_values[i];
		if (in_placeholder.contains_char('_')) {
			formatted = formatted.replace(in_placeholder.replace("_", String::num_int64(i)), value);
		} else {
			formatted = formatted.replace_first(in_placeholder, value);
		}
	}
	return formatted;
}

// The underscore in the placeholder stands for the key.
String format_with_dictionary(const String &in_text, const Dictionary &in_values, const String &in_placeholder) {
	String formatted = in_text;
	for (const KeyValue<Variant, Variant> &entry : in_values) {
		formatted = formatted.replace(in_placeholder.replace("_", entry.key), entry.value);
	}
	return formatted;
}

// The underscore in the placeholder stands for the property name.
String format_with_properties(const String &in_text, Object *in_object, const String &in_placeholder) {
	RETURN_VALUE_IF_NULL(in_object, in_text);

	List<PropertyInfo> properties;
	in_object->get_property_list(&properties);

	String formatted = in_text;
	for (const PropertyInfo &property : properties) {
		const String placeholder = in_placeholder.replace("_", property.name);
		const int at = formatted.find(placeholder);
		if (at != -1) {
			formatted = replace_occurrences(formatted, placeholder, String(in_object->get(property.name)), false, at);
		}
	}
	return formatted;
}

} // namespace

String String::format(const Variant &in_values, const String &in_placeholder) const {
	switch (in_values.get_type()) {
		case Variant::ARRAY:
			return format_with_array(*this, in_values, in_placeholder);
		case Variant::DICTIONARY:
			return format_with_dictionary(*this, in_values, in_placeholder);
		case Variant::OBJECT:
			return format_with_properties(*this, in_values.get_validated_object(), in_placeholder);
		default:
			PRINT_ERROR(String("Invalid type: use Array, Dictionary or Object.").ascii().get_data());
			return *this;
	}
}

String String::replace(const String &in_key, const String &in_with) const {
	return replace_occurrences(*this, in_key, in_with, false);
}

String String::replace(const char *in_key, const char *in_with) const {
	return replace_occurrences(*this, in_key, in_with, false);
}

String String::replace_first(const String &in_key, const String &in_with) const {
	return replace_first_occurrence(*this, in_key, in_with);
}

String String::replace_first(const char *in_key, const char *in_with) const {
	return replace_first_occurrence(*this, in_key, in_with);
}

String String::replace_char(char32_t in_key, char32_t in_with) const {
	RETURN_VALUE_IF_MSG(in_with == 0, *this, "`with` must not be the NUL character.");

	if (in_key == 0) {
		return *this;
	}
	return with_matches_replaced(*this, [in_key](char32_t in_candidate) { return in_candidate == in_key; }, in_with);
}

template <class T>
static String replace_any_of(const String &in_text, const T *in_keys, int in_count, char32_t in_with) {
	RETURN_VALUE_IF_MSG(in_with == 0, in_text, "`with` must not be the NUL character.");

	if (in_count == 0) {
		return in_text;
	}
	// A single key goes through replace_char, which ignores the NUL character.
	if (in_count == 1) {
		return in_text.replace_char(*in_keys, in_with);
	}
	return with_matches_replaced(in_text, [&](char32_t in_char) { return _contains_char(in_char, in_keys, in_count); }, in_with);
}

String String::replace_chars(const String &in_keys, char32_t in_with) const {
	return replace_any_of(*this, in_keys.ptr(), in_keys.length(), in_with);
}

String String::replace_chars(const char *in_keys, char32_t in_with) const {
	return replace_any_of(*this, in_keys, strlen(in_keys), in_with);
}

String String::replacen(const String &in_key, const String &in_with) const {
	return replace_occurrences(*this, in_key, in_with, true);
}

String String::replacen(const char *in_key, const char *in_with) const {
	return replace_occurrences(*this, in_key, in_with, true);
}

String String::repeat(int in_count) const {
	RETURN_VALUE_IF_MSG(in_count < 0, "", "Parameter count should be a positive number.");

	if (in_count == 0) {
		return "";
	}
	if (in_count == 1) {
		return *this;
	}

	const int unit_length = length();
	String repeated = *this;
	repeated.resize_uninitialized(in_count * unit_length + 1);
	char32_t *chars = repeated.ptrw();

	// Every copy doubles the filled prefix, so n repeats take about log2(n) copies.
	int filled_units = 1;
	while (filled_units < in_count) {
		const int units_to_copy = MIN(filled_units, in_count - filled_units);
		memcpy(chars + filled_units * unit_length, chars, units_to_copy * unit_length * sizeof(char32_t));
		filled_units += units_to_copy;
	}
	chars[in_count * unit_length] = 0;
	return repeated;
}

String String::reverse() const {
	const int text_length = length();
	if (text_length <= 1) {
		return *this;
	}

	String reversed;
	reversed.resize_uninitialized(text_length + 1);
	char32_t *out = reversed.ptrw();
	for (const char32_t *from = ptr() + text_length; from != ptr();) {
		*out++ = *--from;
	}
	*out = 0;
	return reversed;
}

String String::left(int in_len_arg) const {
	if (in_len_arg < 0) {
		in_len_arg = length() + in_len_arg;
	}

	if (in_len_arg <= 0) {
		return "";
	}

	if (in_len_arg >= length()) {
		return *this;
	}

	String s;
	s.append_utf32_unchecked(Span(ptr(), in_len_arg));
	return s;
}

String String::right(int in_len_arg) const {
	if (in_len_arg < 0) {
		in_len_arg = length() + in_len_arg;
	}

	if (in_len_arg <= 0) {
		return "";
	}

	if (in_len_arg >= length()) {
		return *this;
	}

	String s;
	s.append_utf32_unchecked(Span(ptr() + length() - in_len_arg, in_len_arg));
	return s;
}

char32_t String::unicode_at(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, length(), 0);
	return operator[](in_idx_arg);
}

namespace {

// One line of a text. The characters are [start, end), without the line feed that may follow them.
struct LineSpan {
	int start;
	int end;
	bool has_line_feed;
};

LineSpan line_starting_at(const char32_t *in_chars, int in_total, int in_start) {
	int end = in_start;
	while (end < in_total && in_chars[end] != '\n') {
		end++;
	}
	return { in_start, end, end < in_total };
}

// Everything up to the space character counts as blank, anything above it as text.
int blank_prefix_length(const char32_t *in_chars, int in_length) {
	int blank = 0;
	while (blank < in_length && in_chars[blank] <= ' ') {
		blank++;
	}
	return blank;
}

int shared_prefix_length(const char32_t *in_a, int in_a_length, const char32_t *in_b, int in_b_length) {
	const int limit = MIN(in_a_length, in_b_length);
	int shared = 0;
	while (shared < limit && in_a[shared] == in_b[shared]) {
		shared++;
	}
	return shared;
}

} // namespace

String String::indent(const String &in_prefix) const {
	const char32_t *chars = ptr();
	const int total = length();
	String indented;

	for (int next_start = 0; next_start < total;) {
		const LineSpan line = line_starting_at(chars, total, next_start);
		next_start = line.end + 1;
		// Empty lines stay empty.
		if (line.end > line.start) {
			indented += in_prefix;
			indented.append_utf32_unchecked(Span(chars + line.start, line.end - line.start));
		}
		if (line.has_line_feed) {
			indented += '\n';
		}
	}
	return indented;
}

String String::dedent() const {
	const int total = length();
	if (total == 0) {
		return String();
	}

	const char32_t *chars = ptr();
	String result;
	result.resize_uninitialized(total + 1);
	char32_t *out = result.ptrw();
	int written = 0;

	// The blank start of the first line that has text is the indentation to remove everywhere.
	bool indent_known = false;
	const char32_t *indent_chars = nullptr;
	int indent_length = 0;

	for (int next_start = 0; next_start < total;) {
		const LineSpan line = line_starting_at(chars, total, next_start);
		next_start = line.end + 1;
		const char32_t *line_chars = chars + line.start;
		const int line_length = line.end - line.start;
		const int blank_length = blank_prefix_length(line_chars, line_length);

		// Lines without text lose all their blanks.
		if (blank_length < line_length) {
			if (!indent_known) {
				indent_known = true;
				indent_chars = line_chars;
				indent_length = blank_length;
			}
			const int removed = shared_prefix_length(line_chars, blank_length, indent_chars, indent_length);
			memcpy(out + written, line_chars + removed, (line_length - removed) * sizeof(char32_t));
			written += line_length - removed;
		}
		if (line.has_line_feed) {
			out[written++] = '\n';
		}
	}

	if (written == 0) {
		return String();
	}
	out[written] = 0;
	result.resize_uninitialized(written + 1);
	return result;
}

String String::strip_edges(bool in_left_arg, bool in_right_arg) const {
	const char32_t *chars = ptr();
	const int total = length();

	// Everything up to and including the space counts as blank: spaces, tabs and other control characters.
	int first_kept = 0;
	if (in_left_arg) {
		while (first_kept < total && chars[first_kept] <= 32) {
			first_kept++;
		}
	}
	int end_kept = total;
	if (in_right_arg) {
		while (end_kept > 0 && chars[end_kept - 1] <= 32) {
			end_kept--;
		}
	}

	if (first_kept == 0 && end_kept == total) {
		return *this;
	}
	if (first_kept >= end_kept) {
		return String();
	}
	return substr(first_kept, end_kept - first_kept);
}

String String::strip_escapes() const {
	const char32_t *chars = ptr();
	const int total = length();

	// The escape characters are the control characters before the space in the ASCII table.
	int kept_count = 0;
	for (int i = 0; i < total; i++) {
		if (chars[i] >= 32) {
			kept_count++;
		}
	}
	if (kept_count == total) {
		return *this;
	}

	String kept;
	if (kept_count == 0) {
		return kept;
	}
	kept.resize_uninitialized(kept_count + 1);
	char32_t *out = kept.ptrw();
	for (int i = 0; i < total; i++) {
		if (chars[i] >= 32) {
			*out++ = chars[i];
		}
	}
	*out = 0;
	return kept;
}

String String::lstrip(const String &in_chars) const {
	int len = length();
	int beg;

	for (beg = 0; beg < len; beg++) {
		if (in_chars.find_char(get(beg)) == -1) {
			break;
		}
	}

	if (beg == 0) {
		return *this;
	}

	return substr(beg, len - beg);
}

String String::rstrip(const String &in_chars) const {
	int len = length();
	int end;

	for (end = len - 1; end >= 0; end--) {
		if (in_chars.find_char(get(end)) == -1) {
			break;
		}
	}

	if (end == len - 1) {
		return *this;
	}

	return substr(0, end + 1);
}

bool String::is_network_share_path() const {
	return begins_with("//") || begins_with("\\\\");
}

// How many leading characters of the path are a root that cleaning must leave as written: a
// scheme such as "res://", the "//" or "\\" of a network share, a single slash, or a Windows
// drive such as "C:/". Zero for a relative path.
static int path_root_length(const String &in_path) {
	const int scheme_end = in_path.find("://");
	if (scheme_end > 0) {
		bool is_scheme = true;
		for (int i = 0; i < scheme_end && is_scheme; i++) {
			is_scheme = is_ascii_alphanumeric_char(in_path[i]);
		}
		if (is_scheme) {
			return scheme_end + 3;
		}
	}
	if (in_path.is_network_share_path()) {
		return 2;
	}
	if (in_path.begins_with("/") || in_path.begins_with("\\")) {
		return 1;
	}

	int drive_end = in_path.find(":/");
	if (drive_end == -1) {
		drive_end = in_path.find(":\\");
	}
	// The colon only marks a drive when it comes before the first slash.
	if (drive_end != -1 && drive_end < in_path.find_char('/')) {
		return drive_end + 2;
	}
	return 0;
}

String String::simplify_path() const {
	const int root_length = path_root_length(*this);
	const String root = substr(0, root_length);

	// Empty folder names are dropped by the split, so doubled slashes need no extra pass.
	const Vector<String> folders = substr(root_length).replace_char('\\', '/').split("/", false);

	// Some code (the glTF importer) reaches files above `res://`, so only other absolute paths
	// stop ".." at the root.
	const bool stops_at_root = is_absolute_path() && !begins_with("res://");

	Vector<String> kept;
	for (const String &folder : folders) {
		if (folder == ".") {
			continue;
		}
		if (folder == "..") {
			if (!kept.is_empty() && kept[kept.size() - 1] != "..") {
				kept.remove_at(kept.size() - 1);
				continue;
			}
			if (kept.is_empty() && stops_at_root) {
				continue;
			}
		}
		kept.push_back(folder);
	}

	return root + String("/").join(kept);
}

namespace {

// Larger sizes need fewer decimals to stay readable: 1.25 KiB, 12.5 KiB, 125 KiB.
int decimals_for_unit_count(uint64_t in_unit_count) {
	if (in_unit_count < 100) {
		return 2;
	}
	if (in_unit_count < 1024) {
		return 1;
	}
	return 0;
}

// The translated name of the binary unit 1024^in_power, from bytes (0) up to exbibytes (6).
String binary_unit_name(int in_power) {
	switch (in_power) {
		case 0:
			return RTR("B");
		case 1:
			return RTR("KiB");
		case 2:
			return RTR("MiB");
		case 3:
			return RTR("GiB");
		case 4:
			return RTR("TiB");
		case 5:
			return RTR("PiB");
		default:
			return RTR("EiB");
	}
}

} // namespace

String String::humanize_size(uint64_t in_size_arg) {
	// The unit is the largest power of 1024 that is still smaller than the size.
	int power = 0;
	uint64_t unit_bytes = 1;
	while (power < 6 && in_size_arg > unit_bytes * 1024) {
		unit_bytes *= 1024;
		power++;
	}

	if (power == 0) {
		return String::num_uint64(in_size_arg) + " " + binary_unit_name(0);
	}
	const int decimals = decimals_for_unit_count(in_size_arg / unit_bytes);
	return String::num(in_size_arg / double(unit_bytes)).pad_decimals(decimals) + " " + binary_unit_name(power);
}

bool String::is_absolute_path() const {
	if (is_empty()) {
		return false;
	}
	const char32_t first = ptr()[0];
	if (first == '/' || first == '\\') {
		return true;
	}
	// A drive or scheme such as "C:/" or "res:/" also makes the path absolute.
	return length() > 1 && (find(":/") != -1 || find(":\\") != -1);
}

namespace {

// True when the predicate accepts every one of the in_count characters.
template <typename PREDICATE>
bool all_characters_match(const char32_t *in_chars, int in_count, PREDICATE in_predicate) {
	for (int i = 0; i < in_count; i++) {
		if (!in_predicate(in_chars[i])) {
			return false;
		}
	}
	return true;
}

// The text with each character the predicate rejects turned into an underscore. Text that is already valid is returned without a copy.
template <typename PREDICATE>
String with_rejected_as_underscore(const String &in_text, PREDICATE in_is_accepted) {
	const char32_t *chars = in_text.ptr();
	const int total = in_text.length();

	int first_rejected = 0;
	while (first_rejected < total && in_is_accepted(chars[first_rejected])) {
		first_rejected++;
	}
	if (first_rejected == total) {
		return in_text;
	}

	String fixed = in_text;
	char32_t *out = fixed.ptrw();
	for (int i = first_rejected; i < total; i++) {
		if (!in_is_accepted(out[i])) {
			out[i] = '_';
		}
	}
	return fixed;
}

} // namespace

String String::validate_ascii_identifier() const {
	if (is_empty()) {
		return "_"; // An empty string is not a valid identifier.
	}
	// An identifier cannot start with a digit, but it can start with the underscore that replaces nothing else.
	const String starts_validly = is_digit(ptr()[0]) ? "_" + *this : *this;
	return with_rejected_as_underscore(starts_validly, is_ascii_identifier_char);
}

String String::validate_unicode_identifier() const {
	if (is_empty()) {
		return "_"; // An empty string is not a valid identifier.
	}
	const String starts_validly = is_unicode_identifier_start(ptr()[0]) ? *this : "_" + *this;
	return with_rejected_as_underscore(starts_validly, is_unicode_identifier_continue);
}

bool String::is_valid_ascii_identifier() const {
	const char32_t *chars = ptr();
	const int total = length();
	return total > 0 && !is_digit(chars[0]) && all_characters_match(chars, total, is_ascii_identifier_char);
}

bool String::is_valid_unicode_identifier() const {
	const char32_t *chars = ptr();
	const int total = length();
	return total > 0 && is_unicode_identifier_start(chars[0]) && all_characters_match(chars + 1, total - 1, is_unicode_identifier_continue);
}

bool String::is_valid_string() const {
	// Surrogate halves and values above U+10FFFF are not Unicode scalar values.
	return all_characters_match(ptr(), length(), [](char32_t in_char) {
		return in_char < 0xd800 || (in_char > 0xdfff && in_char <= 0x10ffff);
	});
}

namespace {

// Bytes that a URI may carry as they are: letters, digits and the marks . - _ ~
bool is_uri_unreserved(uint8_t in_byte) {
	return in_byte == '.' || in_byte == '-' || in_byte == '~' || is_ascii_identifier_char(in_byte);
}

} // namespace

String String::uri_encode() const {
	const CharString bytes = utf8();
	const int byte_count = bytes.length();
	const char *in = bytes.get_data();

	int encoded_length = 0;
	for (int i = 0; i < byte_count; i++) {
		encoded_length += is_uri_unreserved(uint8_t(in[i])) ? 1 : 3;
	}
	String encoded;
	if (encoded_length == 0) {
		return encoded;
	}

	encoded.resize_uninitialized(encoded_length + 1);
	char32_t *out = encoded.ptrw();
	for (int i = 0; i < byte_count; i++) {
		const uint8_t byte = uint8_t(in[i]);
		if (is_uri_unreserved(byte)) {
			*out++ = byte;
			continue;
		}
		*out++ = '%';
		*out++ = hex_char_table_upper[byte >> 4];
		*out++ = hex_char_table_upper[byte & 0xF];
	}
	*out = 0;
	return encoded;
}

String String::uri_decode() const {
	// A plus sign is turned into a space before decoding, so that an encoded %2B still decodes to a plus sign.
	return replace_char('+', ' ').uri_file_decode();
}

String String::uri_file_decode() const {
	const CharString encoded = utf8();
	const char *in = encoded.get_data();
	const int byte_count = encoded.length();

	// Decoding only ever shortens the text, so the input length is enough room.
	CharString decoded;
	decoded.resize_uninitialized(byte_count + 1);
	char *out = decoded.ptrw();
	int written = 0;

	for (int i = 0; i < byte_count; i++) {
		const bool has_two_more_bytes = i + 2 < byte_count;
		if (in[i] != '%' || !has_two_more_bytes) {
			out[written++] = in[i];
			continue;
		}
		const int high = digit_value(in[i + 1]);
		const int low = digit_value(in[i + 2]);
		if (high < 0) {
			out[written++] = '%';
		} else if (low >= 0) {
			out[written++] = char(high * 16 + low);
			i += 2;
		}
		// A percent sign followed by one hex digit and then another character is dropped, which keeps the
		// behavior of text already stored in this form.
	}
	out[written] = 0;
	return String::utf8(out, written);
}

namespace {

// One character and the text that stands in for it once it is escaped.
struct CharacterReplacement {
	char32_t character;
	const char *text;
};

template <typename T, size_t N>
constexpr int count_of(const T (&)[N]) {
	return int(N);
}

// The backslash comes last so that c_unescape reads it after the sequences that contain one.
constexpr CharacterReplacement C_ESCAPES[] = {
	{ '\a', "\\a" },
	{ '\b', "\\b" },
	{ '\f', "\\f" },
	{ '\n', "\\n" },
	{ '\r', "\\r" },
	{ '\t', "\\t" },
	{ '\v', "\\v" },
	{ '\'', "\\'" },
	{ '"', "\\\"" },
	{ '\\', "\\\\" },
};

// JSON has no escape for the bell character or the single quote.
constexpr CharacterReplacement JSON_ESCAPES[] = {
	{ '\b', "\\b" },
	{ '\f', "\\f" },
	{ '\n', "\\n" },
	{ '\r', "\\r" },
	{ '\t', "\\t" },
	{ '\v', "\\v" },
	{ '"', "\\\"" },
	{ '\\', "\\\\" },
};

// Quoted multi-line text keeps its line breaks and only needs the quote and the backslash.
constexpr CharacterReplacement MULTILINE_ESCAPES[] = {
	{ '"', "\\\"" },
	{ '\\', "\\\\" },
};

// The first three are always escaped, the quotes only for attribute values.
constexpr CharacterReplacement XML_ESCAPES[] = {
	{ '&', "&amp;" },
	{ '<', "&lt;" },
	{ '>', "&gt;" },
	{ '\'', "&apos;" },
	{ '"', "&quot;" },
};
constexpr int XML_ESCAPES_WITHOUT_QUOTES = 3;

const CharacterReplacement *find_replacement(char32_t in_char, const CharacterReplacement *in_table, int in_table_size) {
	for (int i = 0; i < in_table_size; i++) {
		if (in_table[i].character == in_char) {
			return &in_table[i];
		}
	}
	return nullptr;
}

// Replaces each character found in the table by its text, in one pass over the input. Text without any such character is returned as it is.
String with_characters_replaced(const String &in_text, const CharacterReplacement *in_table, int in_table_size) {
	const char32_t *chars = in_text.ptr();
	const int total = in_text.length();

	int replaced_count = 0;
	int result_length = total;
	for (int i = 0; i < total; i++) {
		const CharacterReplacement *found = find_replacement(chars[i], in_table, in_table_size);
		if (found) {
			replaced_count++;
			result_length += int(strlen(found->text)) - 1;
		}
	}
	if (replaced_count == 0) {
		return in_text;
	}

	String result;
	result.resize_uninitialized(result_length + 1);
	char32_t *out = result.ptrw();
	for (int i = 0; i < total; i++) {
		const CharacterReplacement *found = find_replacement(chars[i], in_table, in_table_size);
		if (!found) {
			*out++ = chars[i];
			continue;
		}
		for (const char *text = found->text; *text; text++) {
			*out++ = *text;
		}
	}
	*out = 0;
	return result;
}

} // namespace

String String::c_unescape() const {
	if (!contains_char('\\')) {
		return *this;
	}
	// Each escape is read in turn, with the double backslash last. A backslash that is itself escaped and
	// followed by a letter, as in \\n, is therefore read as the escape \n.
	String unescaped = *this;
	for (const CharacterReplacement &escape : C_ESCAPES) {
		unescaped = unescaped.replace(String(escape.text), String::chr(escape.character));
	}
	return unescaped;
}

String String::c_escape() const {
	return with_characters_replaced(*this, C_ESCAPES, count_of(C_ESCAPES));
}

String String::c_escape_multiline() const {
	return with_characters_replaced(*this, MULTILINE_ESCAPES, count_of(MULTILINE_ESCAPES));
}

String String::json_escape() const {
	return with_characters_replaced(*this, JSON_ESCAPES, count_of(JSON_ESCAPES));
}

String String::xml_escape(bool in_escape_quotes) const {
	const int table_size = in_escape_quotes ? count_of(XML_ESCAPES) : XML_ESCAPES_WITHOUT_QUOTES;
	return with_characters_replaced(*this, XML_ESCAPES, table_size);
}

namespace {

struct XmlEntity {
	const char *text;
	char32_t character;
};

constexpr XmlEntity XML_ENTITIES[] = {
	{ "&gt;", '>' },
	{ "&lt;", '<' },
	{ "&amp;", '&' },
	{ "&quot;", '"' },
	{ "&apos;", '\'' },
};

// Reads a numeric reference such as "&#65;" or "&#x41;" at the start of the text. Returns how many characters
// it spans, or 0 when it is not a reference to a non-zero code point that fits in 32 bits.
int read_numeric_reference(const char32_t *in_text, int in_remaining, char32_t *out_character) {
	const bool is_hex = in_text[2] == 'x';
	const int base = is_hex ? 16 : 10;

	uint64_t code_point = 0;
	for (int i = is_hex ? 3 : 2; i < in_remaining; i++) {
		if (in_text[i] == ';') {
			*out_character = char32_t(code_point);
			return code_point != 0 ? i + 1 : 0;
		}
		const int digit = digit_value(in_text[i]);
		if (digit < 0 || digit >= base) {
			return 0;
		}
		code_point = code_point * base + digit;
		if (code_point > UINT32_MAX) {
			return 0;
		}
	}
	return 0;
}

// Decodes the reference at the start of the text, which begins with '&'. Writes the character and returns how many
// characters were read. A reference that is not valid or not known stays as a plain '&'.
int read_xml_reference(const char32_t *in_text, int in_remaining, char32_t *out_character) {
	if (in_remaining >= 4 && in_text[1] == '#') {
		const int length = read_numeric_reference(in_text, in_remaining, out_character);
		if (length > 0) {
			return length;
		}
	}
	for (const XmlEntity &entity : XML_ENTITIES) {
		int length = 0;
		while (entity.text[length] && length < in_remaining && in_text[length] == char32_t(entity.text[length])) {
			length++;
		}
		if (entity.text[length] == 0) {
			*out_character = entity.character;
			return length;
		}
	}
	*out_character = '&';
	return 1;
}

} // namespace

String String::xml_unescape() const {
	if (find_char('&') == -1) {
		return *this;
	}

	const char32_t *chars = ptr();
	const int total = length();

	// Every reference is longer than the character it stands for, so the result is never longer than the input.
	String decoded;
	decoded.resize_uninitialized(total + 1);
	char32_t *out = decoded.ptrw();
	int written = 0;
	for (int i = 0; i < total;) {
		if (chars[i] == '&') {
			i += read_xml_reference(chars + i, total - i, &out[written]);
		} else {
			out[written] = chars[i];
			i++;
		}
		written++;
	}
	out[written] = 0;
	if (written < total) {
		decoded.resize_uninitialized(written + 1);
	}
	return decoded;
}

String String::pad_decimals(int in_digits) const {
	String s = *this;
	int c = s.find_char('.');

	if (c == -1) {
		if (in_digits <= 0) {
			return s;
		}
		s += ".";
		c = s.length() - 1;
	} else {
		if (in_digits <= 0) {
			return s.substr(0, c);
		}
	}

	if (s.length() - (c + 1) > in_digits) {
		return s.substr(0, c + in_digits + 1);
	} else {
		int zeros_to_add = in_digits - s.length() + (c + 1);
		return s + String("0").repeat(zeros_to_add);
	}
}

String String::pad_zeros(int in_digits) const {
	// Only the whole-number part is padded: the text before the decimal point, after any sign or other prefix.
	int integer_end = find_char('.');
	if (integer_end == -1) {
		integer_end = length();
	}
	if (integer_end == 0) {
		return *this;
	}

	const char32_t *chars = ptr();
	int digits_start = 0;
	while (digits_start < integer_end && !is_digit(chars[digits_start])) {
		digits_start++;
	}

	const int missing_zeros = in_digits - (integer_end - digits_start);
	if (missing_zeros <= 0) {
		return *this;
	}
	return insert(digits_start, String("0").repeat(missing_zeros));
}

String String::trim_prefix(const String &in_prefix) const {
	String s = *this;
	if (s.begins_with(in_prefix)) {
		return s.substr(in_prefix.length());
	}
	return s;
}

String String::trim_prefix(const char *in_prefix) const {
	String s = *this;
	if (s.begins_with(in_prefix)) {
		int prefix_length = strlen(in_prefix);
		return s.substr(prefix_length);
	}
	return s;
}

String String::trim_suffix(const String &in_suffix) const {
	String s = *this;
	if (s.ends_with(in_suffix)) {
		return s.substr(0, s.length() - in_suffix.length());
	}
	return s;
}

String String::trim_suffix(const char *in_suffix) const {
	String s = *this;
	if (s.ends_with(in_suffix)) {
		return s.substr(0, s.length() - strlen(in_suffix));
	}
	return s;
}

namespace {

// Length of an optional sign. A lone "+" or "-" is not treated as a sign, so that it is rejected as a number.
int sign_length(const char32_t *in_chars, int in_total) {
	return in_total != 1 && (in_chars[0] == '+' || in_chars[0] == '-') ? 1 : 0;
}

} // namespace

bool String::is_valid_int() const {
	const char32_t *chars = ptr();
	const int total = length();
	if (total == 0) {
		return false;
	}
	const int digits_start = sign_length(chars, total);
	return all_characters_match(chars + digits_start, total - digits_start, is_digit);
}

bool String::is_valid_hex_number(bool in_with_prefix) const {
	const char32_t *chars = ptr();
	const int total = length();
	if (total == 0) {
		return false;
	}

	int digits_start = sign_length(chars, total);
	if (in_with_prefix) {
		const bool has_prefix = total >= 3 && chars[digits_start] == '0' && chars[digits_start + 1] == 'x';
		if (!has_prefix) {
			return false;
		}
		digits_start += 2;
	}
	return digits_start < total && all_characters_match(chars + digits_start, total - digits_start, is_hex_digit);
}

bool String::is_valid_float() const {
	const int total = length();
	if (total == 0) {
		return false;
	}

	// Shapes such as "12", "-3.5", ".5", "7." and "1e-3" pass. The exponent may stop right after its marker.
	const char32_t *chars = ptr();
	int i = (chars[0] == '+' || chars[0] == '-') ? 1 : 0;

	bool digit_seen = false;
	bool period_seen = false;
	for (; i < total; i++) {
		if (is_digit(chars[i])) {
			digit_seen = true;
		} else if (chars[i] == '.' && !period_seen) {
			period_seen = true;
		} else {
			break;
		}
	}
	if (!digit_seen) {
		return false;
	}
	if (i == total) {
		return true;
	}

	if (chars[i] != 'e' && chars[i] != 'E') {
		return false;
	}
	i++;
	if (i < total && (chars[i] == '+' || chars[i] == '-')) {
		i++;
	}
	for (; i < total; i++) {
		if (!is_digit(chars[i])) {
			return false;
		}
	}
	return true;
}

String String::path_to_file(const String &in_path) const {
	// Don't get base dir for src, this is expected to be a dir already.
	String src = replace_char('\\', '/');
	String dst = in_path.replace_char('\\', '/').get_base_dir();
	String rel = src.path_to(dst);
	if (rel == dst) { // failed
		return in_path;
	} else {
		return rel + in_path.get_file();
	}
}

// Brings both folder paths, which end in a slash, to a common root so that their folder names can
// be compared. Returns false when they are on different drives or have different schemes.
static bool unify_path_roots(String &io_from, String &io_to) {
	for (const char *scheme : { "res://", "user://" }) {
		if (io_from.begins_with(scheme) && io_to.begins_with(scheme)) {
			io_from = io_from.replace(scheme, "/");
			io_to = io_to.replace(scheme, "/");
			return true;
		}
	}
	if (io_from.begins_with("/") && io_to.begins_with("/")) {
		return true;
	}

	// Windows style paths need the same drive, such as "C:", on both sides.
	const String from_drive = io_from.get_slicec('/', 0);
	const String to_drive = io_to.get_slicec('/', 0);
	if (from_drive != to_drive) {
		return false;
	}
	io_from = io_from.substr(from_drive.length());
	io_to = io_to.substr(to_drive.length());
	return true;
}

static String as_folder_path(const String &in_path) {
	const String slashed = in_path.replace_char('\\', '/');
	return slashed.ends_with("/") ? slashed : slashed + "/";
}

String String::path_to(const String &in_path) const {
	String from = as_folder_path(*this);
	String to = as_folder_path(in_path);
	if (!unify_path_roots(from, to)) {
		return in_path;
	}

	// Both paths now start and end with a slash. Cutting those leaves the folder names.
	const Vector<String> from_folders = from.substr(1, from.length() - 2).split("/");
	const Vector<String> to_folders = to.substr(1, to.length() - 2).split("/");

	int shared = 0;
	while (shared < from_folders.size() && shared < to_folders.size() && from_folders[shared] == to_folders[shared]) {
		shared++;
	}

	String relative = String("../").repeat(from_folders.size() - shared);
	for (int i = shared; i < to_folders.size(); i++) {
		relative += to_folders[i] + "/";
	}
	return relative.is_empty() ? String("./") : relative;
}

bool String::is_valid_html_color() const {
	return Color::html_is_valid(*this);
}

namespace {

// Changes made to the set of invalid filename characters must also be reflected in the String documentation for is_valid_filename.
bool is_invalid_filename_character(char32_t in_char) {
	switch (in_char) {
		case ':':
		case '/':
		case '\\':
		case '?':
		case '*':
		case '"':
		case '|':
		case '%':
		case '<':
		case '>':
			return true;
		default:
			return false;
	}
}

} // namespace

bool String::is_valid_filename() const {
	const char32_t *chars = ptr();
	const int total = length();
	// A name with blank edges would be changed by strip_edges, so it is not valid as it stands.
	if (total == 0 || chars[0] <= 32 || chars[total - 1] <= 32) {
		return false;
	}
	return all_characters_match(chars, total, [](char32_t in_char) { return !is_invalid_filename_character(in_char); });
}

String String::validate_filename() const {
	return with_rejected_as_underscore(strip_edges(), [](char32_t in_char) { return !is_invalid_filename_character(in_char); });
}

bool String::is_valid_ip_address() const {
	return IPAddress::is_valid_ip_address(*this);
}

bool String::is_resource_file() const {
	return begins_with("res://") && find("::") == -1;
}

bool String::is_relative_path() const {
	return !is_absolute_path();
}

// Finds the first '/' or, failing that, the first '\' at or after `in_from`.
static int find_path_separator(const String &in_path, int in_from) {
	const int slash = in_path.find_char('/', in_from);
	return slash != -1 ? slash : in_path.find_char('\\', in_from);
}

// How many leading characters of the path are its root, which get_base_dir keeps whole: a URL
// scheme, a Windows drive, the server and share of a network path, or a Unix slash.
static int base_dir_root_length(const String &in_path) {
	const int scheme_end = in_path.find("://");
	if (scheme_end != -1) {
		return scheme_end + 3;
	}

	int drive_end = in_path.find(":/");
	if (drive_end == -1) {
		drive_end = in_path.find(":\\");
	}
	if (drive_end != -1) {
		return drive_end + 2;
	}

	if (in_path.is_network_share_path()) {
		const int server_end = find_path_separator(in_path, 2);
		const int share_end = find_path_separator(in_path, server_end + 1);
		if (share_end != -1) {
			return share_end + 1;
		}
	}
	return in_path.begins_with("/") ? 1 : 0;
}

namespace {

// Position of the last '/' or '\' in the path, or -1 when it has no separator.
int last_path_separator(const String &in_path) {
	return MAX(in_path.rfind_char('/'), in_path.rfind_char('\\'));
}

// Position of the dot that starts the extension of the last path component, or -1 when it has none.
int extension_dot_of(const String &in_path) {
	const int dot = in_path.rfind_char('.');
	return dot < 0 || dot < last_path_separator(in_path) ? -1 : dot;
}

} // namespace

String String::get_base_dir() const {
	const int root_length = base_dir_root_length(*this);
	const String root = substr(0, root_length);
	const String rest = substr(root_length);

	const int last_separator = last_path_separator(rest);
	return last_separator == -1 ? root : root + rest.substr(0, last_separator);
}

String String::get_file() const {
	return substr(last_path_separator(*this) + 1);
}

String String::get_extension() const {
	const int dot = extension_dot_of(*this);
	return dot == -1 ? String() : substr(dot + 1);
}

String String::path_join(const String &in_file) const {
	if (is_empty()) {
		return in_file;
	}
	if (operator[](length() - 1) == '/' || (in_file.size() > 0 && in_file.operator[](0) == '/')) {
		return *this + in_file;
	}
	return *this + "/" + in_file;
}

String String::property_name_encode() const {
	// A name must be quoted when it holds a space, a control character, a non-ASCII character, or one of the characters the file format uses itself.
	const bool is_plain = all_characters_match(ptr(), length(), [](char32_t in_char) {
		const bool is_syntax_character = in_char == '=' || in_char == '"' || in_char == ';' || in_char == '[' || in_char == ']';
		return !is_syntax_character && in_char > 32 && in_char < 127;
	});
	return is_plain ? *this : "\"" + c_escape_multiline() + "\"";
}

// Changes made to the set of invalid characters must also be reflected in the String documentation.

static const char32_t invalid_node_name_characters[] = { '.', ':', '@', '/', '\"', UNIQUE_NODE_PREFIX[0], 0 };

String String::get_invalid_node_name_characters(bool in_allow_internal) {
	// Do not use this function for critical validation.
	String r;
	const char32_t *c = invalid_node_name_characters;
	while (*c) {
		if (in_allow_internal && *c == '@') {
			c++;
			continue;
		}

		if (c != invalid_node_name_characters) {
			r += " ";
		}
		r += String::chr(*c);
		c++;
	}
	return r;
}

static bool is_invalid_node_name_character(char32_t in_char) {
	for (const char32_t *invalid = invalid_node_name_characters; *invalid; invalid++) {
		if (in_char == *invalid) {
			return true;
		}
	}
	return false;
}

String String::validate_node_name() const {
	// Every node added to a scene goes through this, so the common case of a valid name does no allocation.
	const char32_t *chars = ptr();
	if (chars == nullptr) {
		return String();
	}

	int first_invalid = 0;
	while (chars[first_invalid] && !is_invalid_node_name_character(chars[first_invalid])) {
		first_invalid++;
	}
	if (chars[first_invalid] == 0) {
		return *this;
	}

	String validated = *this;
	char32_t *out = validated.ptrw();
	for (int i = first_invalid; out[i]; i++) {
		if (is_invalid_node_name_character(out[i])) {
			out[i] = '_';
		}
	}
	return validated;
}

String String::get_basename() const {
	const int dot = extension_dot_of(*this);
	return dot == -1 ? *this : substr(0, dot);
}

String itos(int64_t in_val) {
	return String::num_int64(in_val);
}

String uitos(uint64_t in_val) {
	return String::num_uint64(in_val);
}

String rtos(double in_val) {
	return String::num(in_val);
}

String rtoss(double in_val) {
	return String::num_scientific(in_val);
}

// Right-pad with a character.
String String::rpad(int in_min_length, const String &in_character) const {
	String s = *this;
	int padding = in_min_length - s.length();
	if (padding > 0) {
		s += in_character.repeat(padding);
	}
	return s;
}

// Left-pad with a character.
String String::lpad(int in_min_length, const String &in_character) const {
	String s = *this;
	int padding = in_min_length - s.length();
	if (padding > 0) {
		s = in_character.repeat(padding) + s;
	}
	return s;
}

// sprintf formats the values into the placeholders of this string, for example "fish %s pie" with "frog".
// In case of an error, the string returned is the error description and "error" is true.
namespace {

constexpr const char *ERROR_TOO_FEW_ARGUMENTS = "not enough arguments for format string";
constexpr const char *ERROR_NUMBER_REQUIRED = "a number is required";
constexpr const char *ERROR_SINGLE_CHARACTER_REQUIRED = "%c requires number or single-character string";
constexpr char32_t NO_SIGN = 0;

struct VectorDimension {
	Variant::Type type;
	int dimension;
};

constexpr VectorDimension VECTOR_DIMENSIONS[] = {
	{ Variant::VECTOR2, 2 },
	{ Variant::VECTOR2I, 2 },
	{ Variant::VECTOR3, 3 },
	{ Variant::VECTOR3I, 3 },
	{ Variant::VECTOR4, 4 },
	{ Variant::VECTOR4I, 4 },
};

// How many components a vector variant has, or 0 for any other type.
int vector_dimension_of(Variant::Type in_type) {
	for (const VectorDimension &entry : VECTOR_DIMENSIONS) {
		if (entry.type == in_type) {
			return entry.dimension;
		}
	}
	return 0;
}

// The digits of a number without its sign. Signed output prints the magnitude, because the
// sign is added after padding.
String integer_digits(int64_t in_value, int in_base, bool in_uppercase, bool in_as_unsigned) {
	if (!in_as_unsigned) {
		// INT64_MIN has no positive twin, so its sign is cut off the text instead.
		if (in_value == INT64_MIN) {
			return String::num_int64(in_value, in_base, in_uppercase).trim_prefix("-");
		}
		return String::num_int64(Math::abs(in_value), in_base, in_uppercase);
	}
	uint64_t bits = static_cast<uint64_t>(in_value);
	// A negative hex value that fits in 32 bits prints as 32 bits, like the C format would.
	if (in_base == 16 && in_value < 0 && in_value >= INT32_MIN) {
		bits &= 0xffffffff;
	}
	return String::num_uint64(bits, in_base, in_uppercase);
}

// Returns why a number cannot be a character, or null when it can.
const char *code_point_error(int in_value) {
	if (in_value < 0) {
		return "unsigned integer is lower than minimum";
	}
	if (in_value >= 0xd800 && in_value <= 0xdfff) {
		return "unsigned integer is invalid Unicode character";
	}
	if (in_value > 0x10ffff) {
		return "unsigned integer is greater than maximum";
	}
	return nullptr;
}

// The flags and widths one "%" directive collects before its conversion letter.
struct FormatSpec {
	int selected_index = -1; // Zero-based argument picked with "%2$s", or -1 to take the next one.
	int min_chars = 0;
	int min_decimals = 6;
	bool in_decimals = false;
	bool pad_with_zeros = false;
	bool left_justified = false;
	bool show_sign = false;
};

// Walks a format string and fills it from the arguments. One formatter serves one call.
class SprintfFormatter {
public:
	explicit SprintfFormatter(const Span<Variant> &in_values) :
			values(in_values) {
		used.resize_initialized(in_values.size());
	}

	// Writes the formatted text to `out_text`. Returns null on success or the error message.
	[[nodiscard]] const char *format(const String &in_format, String &out_text);

private:
	const Span<Variant> &values;
	LocalVector<bool> used;
	FormatSpec spec;
	// Unlike the other flags it is not cleared by the next "%", so it holds for the rest of the string.
	bool as_unsigned = false;
	bool inside_directive = false;
	uint64_t next_index = 0;

	uint64_t argument_index() const;
	const Variant *peek_argument() const;
	void consume_argument();
	bool all_arguments_used() const;

	[[nodiscard]] const char *read_directive_char(char32_t in_char, String &out_text);
	void add_digit(char32_t in_digit);
	void select_argument_by_position();
	[[nodiscard]] const char *start_decimals();
	[[nodiscard]] const char *read_dynamic_width();

	[[nodiscard]] const char *convert_argument(char32_t in_conversion, String &out_text);
	[[nodiscard]] const char *append_integer(char32_t in_conversion, const Variant &in_arg, String &out_text) const;
	[[nodiscard]] const char *append_float(const Variant &in_arg, String &out_text) const;
	[[nodiscard]] const char *append_vector(const Variant &in_arg, String &out_text) const;
	[[nodiscard]] const char *append_character(const Variant &in_arg, String &out_text) const;
	String justified_text(const String &in_text) const;
	String signed_field(const String &in_digits, char32_t in_sign, bool in_zero_fill) const;
	String real_field(double in_value, char32_t in_sign) const;
};

const char *SprintfFormatter::format(const String &in_format, String &out_text) {
	for (const char32_t *at = in_format.get_data(); *at; at++) {
		if (!inside_directive) {
			if (*at == '%') {
				spec = FormatSpec();
				inside_directive = true;
			} else {
				out_text += *at;
			}
			continue;
		}
		const char *error = read_directive_char(*at, out_text);
		if (error) {
			return error;
		}
	}
	if (inside_directive) {
		return "incomplete format";
	}
	return all_arguments_used() ? nullptr : "not all arguments converted during string formatting";
}

uint64_t SprintfFormatter::argument_index() const {
	return spec.selected_index >= 0 ? uint64_t(spec.selected_index) : next_index;
}

// The argument the directive reads, or null when the format asks for more than was passed.
const Variant *SprintfFormatter::peek_argument() const {
	const uint64_t index = argument_index();
	return index < values.size() ? &values[index] : nullptr;
}

// Marks the argument as read. Only arguments taken in order move the cursor on.
void SprintfFormatter::consume_argument() {
	used[argument_index()] = true;
	if (spec.selected_index == -1) {
		next_index++;
	}
}

bool SprintfFormatter::all_arguments_used() const {
	for (const bool &was_used : used) {
		if (!was_used) {
			return false;
		}
	}
	return true;
}

const char *SprintfFormatter::read_directive_char(char32_t in_char, String &out_text) {
	if (in_char >= '0' && in_char <= '9') {
		add_digit(in_char);
		return nullptr;
	}
	switch (in_char) {
		case '%':
			out_text += in_char;
			inside_directive = false;
			return nullptr;
		case 'd':
		case 'o':
		case 'x':
		case 'X':
		case 'f':
		case 'v':
		case 's':
		case 'c':
			return convert_argument(in_char, out_text);
		case '*':
			return read_dynamic_width();
		case '.':
			return start_decimals();
		case '$':
			select_argument_by_position();
			return nullptr;
		case '-':
			spec.left_justified = true;
			return nullptr;
		case '+':
			spec.show_sign = true;
			return nullptr;
		case 'u':
			as_unsigned = true;
			return nullptr;
		default:
			return "unsupported format character";
	}
}

// Digits build the decimal count after a ".", otherwise the field width. A leading zero is the
// zero padding flag and not part of the width.
void SprintfFormatter::add_digit(char32_t in_digit) {
	const int digit = in_digit - '0';
	if (spec.in_decimals) {
		spec.min_decimals = spec.min_decimals * 10 + digit;
		return;
	}
	if (in_digit == '0' && spec.min_chars == 0) {
		if (spec.left_justified) {
			PRINT_WARNING("'0' flag ignored with '-' flag in string format");
		} else {
			spec.pad_with_zeros = true;
		}
		return;
	}
	spec.min_chars = spec.min_chars * 10 + digit;
}

// In "%2$s" the number before the "$" was read as a width. It names the argument instead.
void SprintfFormatter::select_argument_by_position() {
	if (spec.min_chars > 0) {
		spec.selected_index = spec.min_chars - 1;
	}
	spec.min_chars = 0;
	spec.pad_with_zeros = false;
}

const char *SprintfFormatter::start_decimals() {
	if (spec.in_decimals) {
		return "too many decimal points in format";
	}
	spec.in_decimals = true;
	spec.min_decimals = 0;
	return nullptr;
}

// "*" takes the width, or the decimal count after a ".", from an argument instead of the format.
const char *SprintfFormatter::read_dynamic_width() {
	const Variant *arg = peek_argument();
	if (!arg) {
		return ERROR_TOO_FEW_ARGUMENTS;
	}
	if (!arg->is_num() && vector_dimension_of(arg->get_type()) == 0) {
		return "* wants number or vector";
	}
	const int size = *arg;
	if (spec.in_decimals) {
		spec.min_decimals = size;
	} else {
		spec.min_chars = size;
	}
	consume_argument();
	return nullptr;
}

// Formats the argument the directive points at and ends the directive.
const char *SprintfFormatter::convert_argument(char32_t in_conversion, String &out_text) {
	const Variant *arg = peek_argument();
	if (!arg) {
		return ERROR_TOO_FEW_ARGUMENTS;
	}
	const char *error = nullptr;
	switch (in_conversion) {
		case 'f':
			error = append_float(*arg, out_text);
			break;
		case 'v':
			error = append_vector(*arg, out_text);
			break;
		case 's':
			out_text += justified_text(*arg);
			break;
		case 'c':
			error = append_character(*arg, out_text);
			break;
		default: // d, o, x and X.
			error = append_integer(in_conversion, *arg, out_text);
			break;
	}
	if (error) {
		return error;
	}
	consume_argument();
	inside_directive = false;
	return nullptr;
}

const char *SprintfFormatter::append_integer(char32_t in_conversion, const Variant &in_arg, String &out_text) const {
	if (!in_arg.is_num()) {
		return ERROR_NUMBER_REQUIRED;
	}
	const int64_t value = in_arg;
	const int base = in_conversion == 'd' ? 10 : (in_conversion == 'o' ? 8 : 16);
	const bool negative = value < 0 && !as_unsigned;
	char32_t sign = NO_SIGN;
	if (negative) {
		sign = '-';
	} else if (spec.show_sign) {
		sign = '+';
	}
	const String digits = integer_digits(value, base, in_conversion == 'X', as_unsigned);
	out_text += signed_field(digits, sign, spec.pad_with_zeros);
	return nullptr;
}

const char *SprintfFormatter::append_float(const Variant &in_arg, String &out_text) const {
	if (!in_arg.is_num()) {
		return ERROR_NUMBER_REQUIRED;
	}
	const double value = in_arg;
	char32_t sign = NO_SIGN;
	if (std::signbit(value)) {
		sign = '-';
	} else if (spec.show_sign) {
		sign = '+';
	}
	out_text += real_field(value, sign);
	return nullptr;
}

// Prints "(x, y, z)" with every component padded like a float. Only negative components get a sign.
const char *SprintfFormatter::append_vector(const Variant &in_arg, String &out_text) const {
	const int count = vector_dimension_of(in_arg.get_type());
	if (count == 0) {
		return "%v requires a vector type (Vector2/3/4/2i/3i/4i)";
	}
	const Vector4 vec = in_arg;
	out_text += "(";
	for (int i = 0; i < count; i++) {
		if (i > 0) {
			out_text += ", ";
		}
		const double component = vec[i];
		out_text += real_field(component, component < 0 ? U'-' : NO_SIGN);
	}
	out_text += ")";
	return nullptr;
}

const char *SprintfFormatter::append_character(const Variant &in_arg, String &out_text) const {
	if (in_arg.is_num()) {
		const int code = in_arg;
		const char *error = code_point_error(code);
		if (error) {
			return error;
		}
		out_text += justified_text(String::chr(code));
		return nullptr;
	}
	if (in_arg.get_type() != Variant::STRING) {
		return ERROR_SINGLE_CHARACTER_REQUIRED;
	}
	const String text = in_arg;
	if (text.length() != 1) {
		return ERROR_SINGLE_CHARACTER_REQUIRED;
	}
	out_text += justified_text(text);
	return nullptr;
}

String SprintfFormatter::justified_text(const String &in_text) const {
	return spec.left_justified ? in_text.rpad(spec.min_chars) : in_text.lpad(spec.min_chars);
}

// Pads the digits out to the field width and puts the sign in front of them. The sign takes up
// one column of the width. With zero padding it goes before the zeros, with space padding right
// before the digits.
String SprintfFormatter::signed_field(const String &in_digits, char32_t in_sign, bool in_zero_fill) const {
	static const String ZERO("0");
	static const String SPACE(" ");
	const int width = in_sign != NO_SIGN ? spec.min_chars - 1 : spec.min_chars;
	const String &fill = in_zero_fill ? ZERO : SPACE;
	const String padded = spec.left_justified ? in_digits.rpad(width, fill) : in_digits.lpad(width, fill);
	if (in_sign == NO_SIGN) {
		return padded;
	}
	const bool sign_first = spec.left_justified || spec.pad_with_zeros;
	return padded.insert(sign_first ? 0 : padded.length() - in_digits.length(), String::chr(in_sign));
}

// The magnitude of a real number with the requested decimals, padded to the field. Infinity and
// NaN get no extra decimals and are never padded with zeros.
String SprintfFormatter::real_field(double in_value, char32_t in_sign) const {
	const bool finite = Math::is_finite(in_value);
	String digits = String::num(Math::abs(in_value), spec.min_decimals);
	if (finite) {
		digits = digits.pad_decimals(spec.min_decimals);
	}
	return signed_field(digits, in_sign, spec.pad_with_zeros && finite);
}

} // namespace

String String::sprintf(const Span<Variant> &in_values_arg, bool *out_error_arg) const {
	SprintfFormatter formatter(in_values_arg);
	String formatted;
	const char *error = formatter.format(*this, formatted);
	if (out_error_arg) {
		*out_error_arg = error != nullptr;
	}
	return error ? String(error) : formatted;
}

String String::quote(const String &in_quotechar) const {
	return in_quotechar + *this + in_quotechar;
}

String String::unquote() const {
	return is_quoted() ? substr(1, length() - 2) : *this;
}

namespace {

// The bytes of a text in some encoding, as an array.
Vector<uint8_t> bytes_from(const void *in_data, size_t in_byte_count) {
	Vector<uint8_t> bytes;
	if (in_byte_count == 0) {
		return bytes;
	}
	bytes.resize_uninitialized(in_byte_count);
	memcpy(bytes.ptrw(), in_data, in_byte_count);
	return bytes;
}

} // namespace

Vector<uint8_t> String::to_ascii_buffer() const {
	const CharString text = ascii();
	return bytes_from(text.ptr(), text.length());
}

Vector<uint8_t> String::to_utf8_buffer() const {
	const CharString text = utf8();
	return bytes_from(text.ptr(), text.length());
}

Vector<uint8_t> String::to_utf16_buffer() const {
	const Char16String text = utf16();
	return bytes_from(text.ptr(), text.length() * sizeof(char16_t));
}

Vector<uint8_t> String::to_utf32_buffer() const {
	return bytes_from(ptr(), length() * sizeof(char32_t));
}

Vector<uint8_t> String::to_wchar_buffer() const {
	// wchar_t holds UTF-16 units where it is 16 bits wide, and UTF-32 characters elsewhere.
	if constexpr (sizeof(wchar_t) == 2) {
		return to_utf16_buffer();
	} else {
		return to_utf32_buffer();
	}
}

Vector<uint8_t> String::to_multibyte_char_buffer(const String &in_encoding) const {
	return OS::get_singleton()->string_to_multibyte(in_encoding, *this);
}

#ifdef TOOLS_ENABLED
/**
 * "Tools TRanslate". Performs string replacement for internationalization
 * within the editor. A translation context can optionally be specified to
 * disambiguate between identical source strings in translations. When
 * placeholders are desired, use `vformat(TTR("Example: %s"), some_string)`.
 * If a string mentions a quantity (and may therefore need a dynamic plural form),
 * use `TTRN()` instead of `TTR()`.
 *
 * NOTE: Only use `TTR()` in editor-only code (typically within the `editor/` folder).
 * For translations that can be supplied by exported projects, use `RTR()` instead.
 */
String TTR(const String &in_text, const String &in_context_arg) {
	if (TranslationSystem::get_singleton()) {
		return TranslationSystem::get_singleton()->get_editor_domain()->translate(in_text, in_context_arg);
	}

	return in_text;
}

/**
 * "Tools TRanslate for N items". Performs string replacement for
 * internationalization within the editor. A translation context can optionally
 * be specified to disambiguate between identical source strings in
 * translations. Use `TTR()` if the string doesn't need dynamic plural form.
 * When placeholders are desired, use
 * `vformat(TTRN("%d item", "%d items", some_integer), some_integer)`.
 * The placeholder must be present in both strings to avoid run-time warnings in `vformat()`.
 *
 * NOTE: Only use `TTRN()` in editor-only code (typically within the `editor/` folder).
 * For translations that can be supplied by exported projects, use `RTRN()` instead.
 */
String TTRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg) {
	if (TranslationSystem::get_singleton()) {
		return TranslationSystem::get_singleton()->get_editor_domain()->translate_plural(in_text, in_text_plural, in_n, in_context_arg);
	}

	// Return message based on English plural rule if translation is not possible.
	if (in_n == 1) {
		return in_text;
	}
	return in_text_plural;
}

/**
 * "Docs TRanslate". Used for the editor class reference documentation,
 * handling descriptions extracted from the XML.
 * It also replaces `$DOCS_URL` with the actual URL to the documentation's branch,
 * to allow dehardcoding it in the XML and doing proper substitutions everywhere.
 */
String DTR(const String &in_text, const String &in_context_arg) {
	// Comes straight from the XML, so remove indentation and any trailing whitespace.
	const String text = in_text.dedent().strip_edges();

	if (TranslationSystem::get_singleton()) {
		return String(TranslationSystem::get_singleton()->get_doc_domain()->translate(text, in_context_arg)).replace("$DOCS_URL", ORBLIT_VERSION_DOCS_URL);
	}

	return text.replace("$DOCS_URL", ORBLIT_VERSION_DOCS_URL);
}

/**
 * "Docs TRanslate for N items". Used for the editor class reference documentation
 * (with support for plurals), handling descriptions extracted from the XML.
 * It also replaces `$DOCS_URL` with the actual URL to the documentation's branch,
 * to allow dehardcoding it in the XML and doing proper substitutions everywhere.
 */
String DTRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg) {
	const String text = in_text.dedent().strip_edges();
	const String text_plural = in_text_plural.dedent().strip_edges();

	if (TranslationSystem::get_singleton()) {
		return String(TranslationSystem::get_singleton()->get_doc_domain()->translate_plural(text, text_plural, in_n, in_context_arg)).replace("$DOCS_URL", ORBLIT_VERSION_DOCS_URL);
	}

	// Return message based on English plural rule if translation is not possible.
	if (in_n == 1) {
		return text.replace("$DOCS_URL", ORBLIT_VERSION_DOCS_URL);
	}
	return text_plural.replace("$DOCS_URL", ORBLIT_VERSION_DOCS_URL);
}
#endif

/**
 * "Run-time TRanslate". Performs string replacement for internationalization
 * without the editor. A translation context can optionally be specified to
 * disambiguate between identical source strings in translations. When
 * placeholders are desired, use `vformat(RTR("Example: %s"), some_string)`.
 * If a string mentions a quantity (and may therefore need a dynamic plural form),
 * use `RTRN()` instead of `RTR()`.
 *
 * NOTE: Do not use `RTR()` in editor-only code (typically within the `editor/`
 * folder). For editor translations, use `TTR()` instead.
 */
String RTR(const String &in_text, const String &in_context_arg) {
	if (TranslationSystem::get_singleton()) {
#ifdef TOOLS_ENABLED
		String rtr = TranslationSystem::get_singleton()->get_editor_domain()->translate(in_text, in_context_arg);
		if (!rtr.is_empty() && rtr != in_text) {
			return rtr;
		}
#endif // TOOLS_ENABLED
		return TranslationSystem::get_singleton()->translate(in_text, in_context_arg);
	}

	return in_text;
}

/**
 * "Run-time TRanslate for N items". Performs string replacement for
 * internationalization without the editor. A translation context can optionally
 * be specified to disambiguate between identical source strings in translations.
 * Use `RTR()` if the string doesn't need dynamic plural form. When placeholders
 * are desired, use `vformat(RTRN("%d item", "%d items", some_integer), some_integer)`.
 * The placeholder must be present in both strings to avoid run-time warnings in `vformat()`.
 *
 * NOTE: Do not use `RTRN()` in editor-only code (typically within the `editor/`
 * folder). For editor translations, use `TTRN()` instead.
 */
String RTRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg) {
	if (TranslationSystem::get_singleton()) {
#ifdef TOOLS_ENABLED
		String rtr = TranslationSystem::get_singleton()->get_editor_domain()->translate_plural(in_text, in_text_plural, in_n, in_context_arg);
		if (!rtr.is_empty() && rtr != in_text && rtr != in_text_plural) {
			return rtr;
		}
#endif // TOOLS_ENABLED
		return TranslationSystem::get_singleton()->translate_plural(in_text, in_text_plural, in_n, in_context_arg);
	}

	// Return message based on English plural rule if translation is not possible.
	if (in_n == 1) {
		return in_text;
	}
	return in_text_plural;
}

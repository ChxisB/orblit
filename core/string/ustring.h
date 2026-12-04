/**************************************************************************/
/*  ustring.h                                                             */

#pragma once

#include "core/containers/cowdata.h"
#include "core/containers/hashfuncs.h"
#include "core/containers/vector.h"
#include "core/string/char_utils.h" // IWYU pragma: export
#include "core/typedefs.h"

class String;
template <typename T>
class CharStringT;

/*************************************************************************/
/*  Utility Functions                                                    */
/*************************************************************************/

// Not defined by std.
// strlen equivalent function for char16_t * arguments.
constexpr size_t strlen(const char16_t *in_str) {
	const char16_t *ptr = in_str;
	while (*ptr != 0) {
		++ptr;
	}
	return ptr - in_str;
}

// strlen equivalent function for char32_t * arguments.
constexpr size_t strlen(const char32_t *in_str) {
	const char32_t *ptr = in_str;
	while (*ptr != 0) {
		++ptr;
	}
	return ptr - in_str;
}

// strlen equivalent function for wchar_t * arguments; depends on the platform.
constexpr size_t strlen(const wchar_t *in_str) {
	// Use static_cast twice because reinterpret_cast is not allowed in constexpr
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	return strlen(static_cast<const char16_t *>(static_cast<const void *>(in_str)));
#else
	// wchar_t is 32-bit
	return strlen(static_cast<const char32_t *>(static_cast<const void *>(in_str)));
#endif
}

// strnlen equivalent function for char16_t * arguments.
constexpr size_t strnlen(const char16_t *in_str, size_t in_clip_to_len) {
	size_t len = 0;
	while (len < in_clip_to_len && *(in_str++) != 0) {
		len++;
	}
	return len;
}

// strnlen equivalent function for char32_t * arguments.
constexpr size_t strnlen(const char32_t *in_str, size_t in_clip_to_len) {
	size_t len = 0;
	while (len < in_clip_to_len && *(in_str++) != 0) {
		len++;
	}
	return len;
}

// strnlen equivalent function for wchar_t * arguments; depends on the platform.
constexpr size_t strnlen(const wchar_t *in_str, size_t in_clip_to_len) {
	// Use static_cast twice because reinterpret_cast is not allowed in constexpr
#ifdef WINDOWS_ENABLED
	// wchar_t is 16-bit
	return strnlen(static_cast<const char16_t *>(static_cast<const void *>(in_str)), in_clip_to_len);
#else
	// wchar_t is 32-bit
	return strnlen(static_cast<const char32_t *>(static_cast<const void *>(in_str)), in_clip_to_len);
#endif
}

template <typename L, typename R>
constexpr int64_t str_compare(const L *in_left_arg, const R *in_right_arg) {
	while (true) {
		const char32_t l = *in_left_arg;
		const char32_t r = *in_right_arg;

		if (l == 0 || l != r) {
			return static_cast<int64_t>(l) - static_cast<int64_t>(r);
		}

		in_left_arg++;
		in_right_arg++;
	}
}

/*************************************************************************/
/*  CharProxy                                                            */
/*************************************************************************/

template <typename T>
class [[nodiscard]] CharProxy {
	friend String;
	friend CharStringT<T>;

	const int _index;
	CowData<T> &_cowdata;
	static constexpr T _null = 0;

	_FORCE_INLINE_ CharProxy(const int &in_index, CowData<T> &in_cowdata) :
			_index(in_index),
			_cowdata(in_cowdata) {}

public:
	_FORCE_INLINE_ CharProxy(const CharProxy<T> &in_other) :
			_index(in_other._index),
			_cowdata(in_other._cowdata) {}

	_FORCE_INLINE_ operator T() const {
		if (unlikely(_index == _cowdata.size())) {
			return _null;
		}

		return _cowdata.get(_index);
	}

	_FORCE_INLINE_ const T *operator&() const {
		return _cowdata.ptr() + _index;
	}

	_FORCE_INLINE_ void operator=(const T &in_other) const {
		_cowdata.set(_index, in_other);
	}

	_FORCE_INLINE_ void operator=(const CharProxy<T> &in_other) const {
		_cowdata.set(_index, in_other.operator T());
	}
};

/*************************************************************************/
/*  CharStringT                                                          */
/*************************************************************************/

/**
 * Generalized string with copy-on-write semantics.
 *
 * Most users should use one of the aliases below (e.g. CharString).
 *
 * @tparam T Specifies the contained character type, which usually also denotes the encoding.
 */
template <typename T>
class [[nodiscard]] CharStringT {
	CowData<T> _cowdata;
	static constexpr T _null = 0;

public:
	_FORCE_INLINE_ T *ptrw() _LIFETIME_BOUND_ { return _cowdata.ptrw(); }
	_FORCE_INLINE_ const T *ptr() const _LIFETIME_BOUND_ { return _cowdata.ptr(); }
	_FORCE_INLINE_ const T *get_data() const _LIFETIME_BOUND_ { return size() ? ptr() : &_null; }

	// Returns the number of characters in the buffer, including the terminating NUL character.
	// In most cases, length() should be used instead.
	_FORCE_INLINE_ int size() const { return _cowdata.size(); }
	// Returns the number of characters in the string (excluding terminating NUL character).
	_FORCE_INLINE_ int length() const { return size() ? size() - 1 : 0; }
	_FORCE_INLINE_ bool is_empty() const { return length() == 0; }

	_FORCE_INLINE_ operator Span<T>() const _LIFETIME_BOUND_ { return Span(ptr(), length()); }
	_FORCE_INLINE_ Span<T> span() const _LIFETIME_BOUND_ { return Span(ptr(), length()); }

	/// Resizes the string. The given size must include the null terminator.
	/// New characters are not initialized, and should be set by the caller.
	_FORCE_INLINE_ Error resize_uninitialized(int64_t in_size_arg) { return _cowdata.template resize<false>(in_size_arg); }

	_FORCE_INLINE_ T get(int in_index) const { return _cowdata.get(in_index); }
	_FORCE_INLINE_ void set(int in_index, const T &in_elem) { _cowdata.set(in_index, in_elem); }
	_FORCE_INLINE_ const T &operator[](int in_index) const {
		if (unlikely(in_index == _cowdata.size())) {
			return _null;
		}
		return _cowdata.get(in_index);
	}
	_FORCE_INLINE_ CharProxy<T> operator[](int in_index) { return CharProxy<T>(in_index, _cowdata); }

	_FORCE_INLINE_ CharStringT() = default;
	_FORCE_INLINE_ CharStringT(const CharStringT &in_str) = default;
	_FORCE_INLINE_ CharStringT(CharStringT &&in_str) = default;
	_FORCE_INLINE_ void operator=(const CharStringT &in_str) { _cowdata = in_str._cowdata; }
	_FORCE_INLINE_ void operator=(CharStringT &&in_str) { _cowdata = std::move(in_str._cowdata); }
	_FORCE_INLINE_ CharStringT(const T *in_cstr) { copy_from(in_cstr); }
	_FORCE_INLINE_ void operator=(const T *in_cstr) { copy_from(in_cstr); }

	_FORCE_INLINE_ bool operator==(const CharStringT<T> &in_other) const { return span() == in_other.span(); }
	_FORCE_INLINE_ bool operator!=(const CharStringT<T> &in_other) const { return !(*this == in_other); }
	_FORCE_INLINE_ bool operator<(const CharStringT<T> &in_other) const {
		if (length() == 0) {
			return in_other.length() != 0;
		}
		return str_compare(get_data(), in_other.get_data()) < 0;
	}
	_FORCE_INLINE_ CharStringT<T> &operator+=(T in_char) {
		const int lhs_len = length();
		resize_uninitialized(lhs_len + 2);

		T *dst = ptrw();
		dst[lhs_len] = in_char;
		dst[lhs_len + 1] = _null;

		return *this;
	}

	uint32_t hash() const { return hash_djb2(get_data()); }

protected:
	void copy_from(const T *in_cstr) {
		if (!in_cstr) {
			resize_uninitialized(0);
			return;
		}

		size_t len = strlen(in_cstr);
		if (len == 0) {
			resize_uninitialized(0);
			return;
		}

		Error err = resize_uninitialized(++len); // include terminating null char.

		RETURN_IF_MSG(err != OK, "Failed to copy C-string.");

		memcpy(ptrw(), in_cstr, len * sizeof(T));
	}
};

template <typename T>
struct is_zero_constructible<CharStringT<T>> : std::true_type {};

using CharString = CharStringT<char>;
using Char16String = CharStringT<char16_t>;

/*************************************************************************/
/*  String                                                               */
/*************************************************************************/

/**
 * String (UTF-32 Unicode array) with copy-on-write semantics.
 */
class [[nodiscard]] _WARN_UNUSED_ String {
	CowData<char32_t> _cowdata;
	static constexpr char32_t _null = 0;
	static constexpr char32_t _replacement_char = 0xfffd;

	// NULL-terminated c string copy - automatically parse the string to find the length.
	void append_latin1(const char *in_cstr) {
		append_latin1(Span(in_cstr, in_cstr ? strlen(in_cstr) : 0));
	}
	void append_utf32(const char32_t *in_cstr) {
		append_utf32(Span(in_cstr, in_cstr ? strlen(in_cstr) : 0));
	}
	void append_wstring(const wchar_t *in_cstr) {
#ifdef WINDOWS_ENABLED
		// wchar_t is 16-bit, parse as UTF-16
		append_utf16((const char16_t *)in_cstr);
#else
		// wchar_t is 32-bit, copy directly
		append_utf32((const char32_t *)in_cstr);
#endif
	}

	bool _base_is_subsequence_of(const String &in_string_arg, bool in_case_insensitive) const;
	int _count(const String &in_string_arg, int in_from, int in_to, bool in_case_insensitive) const;
	int _count(const char *in_string_arg, int in_from, int in_to, bool in_case_insensitive) const;
	String _separate_compound_words() const;

public:
	static const String EMPTY;

	enum {
		npos = -1 ///<for "some" compatibility with std::string (npos is a huge value in std::string)
	};

	_FORCE_INLINE_ char32_t *ptrw() _LIFETIME_BOUND_ { return _cowdata.ptrw(); }
	_FORCE_INLINE_ const char32_t *ptr() const _LIFETIME_BOUND_ { return _cowdata.ptr(); }
	_FORCE_INLINE_ const char32_t *get_data() const _LIFETIME_BOUND_ { return size() ? ptr() : &_null; }

	// Returns the number of characters in the buffer, including the terminating NUL character.
	// In most cases, length() should be used instead.
	_FORCE_INLINE_ int size() const { return _cowdata.size(); }
	// Returns the number of characters in the string (excluding terminating NUL character).
	_FORCE_INLINE_ int length() const { return size() ? size() - 1 : 0; }
	_FORCE_INLINE_ bool is_empty() const { return length() == 0; }

	_FORCE_INLINE_ operator Span<char32_t>() const _LIFETIME_BOUND_ { return Span(ptr(), length()); }
	_FORCE_INLINE_ Span<char32_t> span() const _LIFETIME_BOUND_ { return Span(ptr(), length()); }

	void remove_at(int in_index) { _cowdata.remove_at(in_index); }

	_FORCE_INLINE_ void clear() { resize_uninitialized(0); }

	_FORCE_INLINE_ char32_t get(int in_index) const { return _cowdata.get(in_index); }
	_FORCE_INLINE_ void set(int in_index, const char32_t &in_elem) { _cowdata.set(in_index, in_elem); }

	/// Resizes the string. The given size must include the null terminator.
	/// New characters are not initialized, and should be set by the caller.
	Error resize_uninitialized(int64_t in_size_arg) { return _cowdata.resize<false>(in_size_arg); }

	Error reserve(int64_t in_size_arg) {
		RETURN_VALUE_IF(in_size_arg < 0, ERR_INVALID_PARAMETER);
		return _cowdata.reserve(in_size_arg);
	}

	_FORCE_INLINE_ const char32_t &operator[](int in_index) const {
		if (unlikely(in_index == _cowdata.size())) {
			return _null;
		}

		return _cowdata.get(in_index);
	}
	_FORCE_INLINE_ CharProxy<char32_t> operator[](int in_index) { return CharProxy<char32_t>(in_index, _cowdata); }

	/* Compatibility Operators */

	bool operator==(const String &in_str) const;
	bool operator!=(const String &in_str) const;
	String operator+(const String &in_str) const;
	String operator+(const char *in_char) const;
	String operator+(const wchar_t *in_char) const;
	String operator+(const char32_t *in_char) const;
	String operator+(char32_t in_char) const;

	String &operator+=(const String &);
	String &operator+=(char32_t in_char);
	String &operator+=(const char *in_str);
	String &operator+=(const wchar_t *in_str);
	String &operator+=(const char32_t *in_str);

	bool operator==(const char *in_str) const;
	bool operator==(const wchar_t *in_str) const;
	bool operator==(const char32_t *in_str) const;
	bool operator==(const Span<char32_t> &in_str_range) const;

	bool operator!=(const char *in_str) const;
	bool operator!=(const wchar_t *in_str) const;
	bool operator!=(const char32_t *in_str) const;

	bool operator<(const char32_t *in_str) const;
	bool operator<(const char *in_str) const;
	bool operator<(const wchar_t *in_str) const;

	bool operator<(const String &in_str) const;
	bool operator<=(const String &in_str) const;
	bool operator>(const String &in_str) const;
	bool operator>=(const String &in_str) const;

	signed char casecmp_to(const String &in_str) const;
	signed char nocasecmp_to(const String &in_str) const;
	signed char naturalcasecmp_to(const String &in_str) const;
	signed char naturalnocasecmp_to(const String &in_str) const;
	// Special sorting for file names. Names starting with `_` are put before all others except those starting with `.`, otherwise natural comparison is used.
	signed char filecasecmp_to(const String &in_str) const;
	signed char filenocasecmp_to(const String &in_str) const;

	bool is_valid_string() const;

	/* debug, error messages */
	void print_unicode_error(const String &in_message, bool in_critical = false) const;

	/* complex helpers */
	String substr(int in_from, int in_chars = -1) const;
	int find(const String &in_str, int in_from = 0) const; ///< return <0 if failed
	int find(const char *in_str, int in_from = 0) const; ///< return <0 if failed
	int find_char(char32_t in_char, int in_from = 0) const; ///< return <0 if failed
	int findn(const String &in_str, int in_from = 0) const; ///< return <0 if failed, case insensitive
	int findn(const char *in_str, int in_from = 0) const; ///< return <0 if failed
	int rfind(const String &in_str, int in_from = -1) const; ///< return <0 if failed
	int rfind(const char *in_str, int in_from = -1) const; ///< return <0 if failed
	int rfind_char(char32_t in_char, int in_from = -1) const; ///< return <0 if failed
	int rfindn(const String &in_str, int in_from = -1) const; ///< return <0 if failed, case insensitive
	int rfindn(const char *in_str, int in_from = -1) const; ///< return <0 if failed
	int findmk(const Vector<String> &in_keys, int in_from = 0, int *out_key = nullptr) const; ///< return <0 if failed
	bool match(const String &in_wildcard) const;
	bool matchn(const String &in_wildcard) const;
	bool begins_with(const String &in_string_arg) const;
	bool begins_with(const char *in_string_arg) const;
	bool ends_with(const String &in_string_arg) const;
	bool ends_with(const char *in_string_arg) const;
	bool is_enclosed_in(const String &in_string_arg) const;
	bool is_subsequence_of(const String &in_string_arg) const;
	bool is_subsequence_ofn(const String &in_string_arg) const;
	bool is_quoted() const;
	bool is_lowercase() const;
	Vector<String> bigrams() const;
	float similarity(const String &in_string_arg) const;
	String format(const Variant &in_values_arg, const String &in_placeholder = "{_}") const;
	String replace_first(const String &in_key, const String &in_with) const;
	String replace_first(const char *in_key, const char *in_with) const;
	String replace(const String &in_key, const String &in_with) const;
	String replace(const char *in_key, const char *in_with) const;
	String replace_char(char32_t in_key, char32_t in_with) const;
	String replace_chars(const String &in_keys, char32_t in_with) const;
	String replace_chars(const char *in_keys, char32_t in_with) const;
	String replacen(const String &in_key, const String &in_with) const;
	String replacen(const char *in_key, const char *in_with) const;
	String repeat(int in_count) const;
	String reverse() const;
	String insert(int in_at_pos, const String &in_string_arg) const;
	String erase(int in_pos_arg, int in_chars = 1) const;
	String remove_char(char32_t in_what) const;
	String remove_chars(const String &in_chars) const;
	String remove_chars(const char *in_chars) const;
	String pad_decimals(int in_digits) const;
	String pad_zeros(int in_digits) const;
	String trim_prefix(const String &in_prefix) const;
	String trim_prefix(const char *in_prefix) const;
	String trim_suffix(const String &in_suffix) const;
	String trim_suffix(const char *in_suffix) const;
	String lpad(int in_min_length, const String &in_character = " ") const;
	String rpad(int in_min_length, const String &in_character = " ") const;
	String sprintf(const Span<Variant> &in_values_arg, bool *out_error_arg) const;
	String quote(const String &in_quotechar = "\"") const;
	String unquote() const;
	static String num(double in_num, int in_decimals_arg = -1);
	static String num_scientific(double in_num);
	static String num_scientific(float in_num);
	static String num_real(double in_num, bool in_trailing = true);
	static String num_real(float in_num, bool in_trailing = true);
	static String num_int64(int64_t in_num, int in_base = 10, bool in_capitalize_hex = false);
	static String num_uint64(uint64_t in_num, int in_base = 10, bool in_capitalize_hex = false);
	static String chr(char32_t in_char) {
		String string;
		string.append_utf32(Span(&in_char, 1));
		return string;
	}
	static String md5(const uint8_t *in_md5);
	static String hex_encode_buffer(const uint8_t *in_buffer_arg, int in_len_arg);
	Vector<uint8_t> hex_decode() const;

	bool is_numeric() const;

	double to_float() const;
	int64_t hex_to_int() const;
	int64_t bin_to_int() const;
	int64_t to_int() const;

	static int64_t to_int(const char *in_str, int in_len_arg = -1);
	static int64_t to_int(const wchar_t *in_str, int in_len_arg = -1);
	static int64_t to_int(const char32_t *in_str, int in_len_arg = -1, bool in_clamp = false);

	static double to_float(const char *in_str);
	static double to_float(const wchar_t *in_str, const wchar_t **out_end_arg = nullptr);
	static double to_float(const char32_t *in_str, const char32_t **out_end_arg = nullptr);
	static uint32_t num_characters(int64_t in_int);

	String capitalize() const;
	String to_camel_case() const;
	String to_pascal_case() const;
	String to_snake_case() const;
	String to_kebab_case() const;

	String get_with_code_lines() const;
	int get_slice_count(const String &in_splitter) const;
	int get_slice_count(const char *in_splitter) const;
	String get_slice(const String &in_splitter, int in_slice) const;
	String get_slice(const char *in_splitter, int in_slice) const;
	String get_slicec(char32_t in_splitter, int in_slice) const;

	Vector<String> split(const String &in_splitter = "", bool in_allow_empty = true, int in_maxsplit = 0) const;
	Vector<String> split(const char *in_splitter = "", bool in_allow_empty = true, int in_maxsplit = 0) const;
	Vector<String> rsplit(const String &in_splitter = "", bool in_allow_empty = true, int in_maxsplit = 0) const;
	Vector<String> rsplit(const char *in_splitter = "", bool in_allow_empty = true, int in_maxsplit = 0) const;
	Vector<String> split_spaces(int in_maxsplit = 0) const;
	Vector<double> split_floats(const String &in_splitter, bool in_allow_empty = true) const;
	Vector<float> split_floats_mk(const Vector<String> &in_splitters, bool in_allow_empty = true) const;
	Vector<int> split_ints(const String &in_splitter, bool in_allow_empty = true) const;
	Vector<int> split_ints_mk(const Vector<String> &in_splitters, bool in_allow_empty = true) const;

	String join(const Vector<String> &in_parts) const;

	static char32_t char_uppercase(char32_t in_char);
	static char32_t char_lowercase(char32_t in_char);
	String to_upper() const;
	String to_lower() const;

	int count(const String &in_string_arg, int in_from = 0, int in_to = 0) const;
	int count(const char *in_string_arg, int in_from = 0, int in_to = 0) const;
	int countn(const String &in_string_arg, int in_from = 0, int in_to = 0) const;
	int countn(const char *in_string_arg, int in_from = 0, int in_to = 0) const;

	String left(int in_len_arg) const;
	String right(int in_len_arg) const;
	String indent(const String &in_prefix) const;
	String dedent() const;
	String strip_edges(bool in_left_arg = true, bool in_right_arg = true) const;
	String strip_escapes() const;
	String lstrip(const String &in_chars) const;
	String rstrip(const String &in_chars) const;
	String get_extension() const;
	String get_basename() const;
	String path_join(const String &in_path) const;
	char32_t unicode_at(int in_idx_arg) const;
	bool has_extension(const char *in_ext) const { return get_extension().to_lower() == in_ext; }
	bool has_extension(const String &in_ext) const { return get_extension().to_lower() == in_ext; }

	CharString ascii(bool in_allow_extended = false) const;
	// Parse an ascii string.
	// If any character is > 127, an error will be logged, and 0xfffd will be inserted.
	Error append_ascii(const Span<char> &in_range_arg);
	static String ascii(const Span<char> &in_range_arg) {
		String s;
		s.append_ascii(in_range_arg);
		return s;
	}
	CharString latin1() const { return ascii(true); }
	void append_latin1(const Span<char> &in_cstr);
	static String latin1(const Span<char> &in_string_arg) {
		String string;
		string.append_latin1(in_string_arg);
		return string;
	}

	CharString utf8(Vector<uint8_t> *out_ch_length_map = nullptr) const;
	Error append_utf8(const char *in_utf8, int in_len_arg = -1);
	Error append_utf8(const Span<char> &in_range_arg) {
		return append_utf8(in_range_arg.ptr(), in_range_arg.size());
	}
	static String utf8(const char *in_utf8, int in_len_arg = -1) {
		String ret;
		ret.append_utf8(in_utf8, in_len_arg);
		return ret;
	}
	static String utf8(const Span<char> &in_range_arg) { return utf8(in_range_arg.ptr(), in_range_arg.size()); }

	Char16String utf16() const;
	Error append_utf16(const char16_t *in_utf16, int in_len_arg = -1, bool in_default_little_endian = true);
	Error append_utf16(const Span<char16_t> in_range_arg, bool in_default_little_endian = true) {
		return append_utf16(in_range_arg.ptr(), in_range_arg.size(), in_default_little_endian);
	}
	static String utf16(const char16_t *in_utf16, int in_len_arg = -1) {
		String ret;
		ret.append_utf16(in_utf16, in_len_arg);
		return ret;
	}
	static String utf16(const Span<char16_t> &in_range_arg) { return utf16(in_range_arg.ptr(), in_range_arg.size()); }

	// wchar_t copy_from depends on the platform.
	Error append_wstring(const Span<wchar_t> &in_cstr) {
#ifdef WINDOWS_ENABLED
		// wchar_t is 16-bit, parse as UTF-16
		return append_utf16((const char16_t *)in_cstr.ptr(), in_cstr.size());
#else
		// wchar_t is 32-bit, copy directly
		return append_utf32((Span<char32_t> &)in_cstr);
#endif
	}
	static String wstring(const Span<wchar_t> &in_string_arg) {
		String string;
		string.append_wstring(in_string_arg);
		return string;
	}

	Error append_utf32(const Span<char32_t> &in_cstr);
	static String utf32(const Span<char32_t> &in_span) {
		String string;
		string.append_utf32(in_span);
		return string;
	}

	// Like append_utf32, but does not check the string for string integrity (and is thus faster).
	// Prefer this function for conversion from trusted utf32 strings.
	void append_utf32_unchecked(const Span<char32_t> &in_span);
	static String utf32_unchecked(const Span<char32_t> &in_string_arg) {
		String string;
		string.append_utf32_unchecked(in_string_arg);
		return string;
	}

	static uint32_t hash(const char32_t *in_cstr, int in_len_arg); /* hash the string */
	static uint32_t hash(const char32_t *in_cstr); /* hash the string */
	static uint32_t hash(const wchar_t *in_cstr, int in_len_arg); /* hash the string */
	static uint32_t hash(const wchar_t *in_cstr); /* hash the string */
	static uint32_t hash(const char *in_cstr, int in_len_arg); /* hash the string */
	static uint32_t hash(const char *in_cstr); /* hash the string */
	uint32_t hash() const; /* hash the string */
	uint64_t hash64() const; /* hash the string */
	String md5_text() const;
	String sha1_text() const;
	String sha256_text() const;
	Vector<uint8_t> md5_buffer() const;
	Vector<uint8_t> sha1_buffer() const;
	Vector<uint8_t> sha256_buffer() const;

	_FORCE_INLINE_ bool contains(const char *in_str) const { return find(in_str) != -1; }
	_FORCE_INLINE_ bool contains(const String &in_str) const { return find(in_str) != -1; }
	_FORCE_INLINE_ bool contains_char(char32_t in_chr) const { return find_char(in_chr) != -1; }
	_FORCE_INLINE_ bool containsn(const char *in_str) const { return findn(in_str) != -1; }
	_FORCE_INLINE_ bool containsn(const String &in_str) const { return findn(in_str) != -1; }

	// path functions
	bool is_absolute_path() const;
	bool is_relative_path() const;
	bool is_resource_file() const;
	String path_to(const String &in_path) const;
	String path_to_file(const String &in_path) const;
	String get_base_dir() const;
	String get_file() const;
	static String humanize_size(uint64_t in_size_arg);
	String simplify_path() const;
	bool is_network_share_path() const;

	String xml_escape(bool in_escape_quotes = false) const;
	String xml_unescape() const;
	String uri_encode() const;
	String uri_decode() const;
	String uri_file_decode() const;
	String c_escape() const;
	String c_escape_multiline() const;
	String c_unescape() const;
	String json_escape() const;
	Error parse_url(String &out_scheme, String &out_host, int &out_port, String &out_path_arg, String &out_fragment) const;

	String property_name_encode() const;

	// node functions
	static String get_invalid_node_name_characters(bool in_allow_internal = false);
	String validate_node_name() const;
	String validate_ascii_identifier() const;
	String validate_unicode_identifier() const;
	String validate_filename() const;

	bool is_valid_ascii_identifier() const;
	bool is_valid_unicode_identifier() const;
	bool is_valid_int() const;
	bool is_valid_float() const;
	bool is_valid_hex_number(bool in_with_prefix) const;
	bool is_valid_html_color() const;
	bool is_valid_ip_address() const;
	bool is_valid_filename() const;

	/**
	 * The constructors must not depend on other overloads
	 */

	_FORCE_INLINE_ constexpr String() {}
	_FORCE_INLINE_ String(const String &in_str) = default;
	_FORCE_INLINE_ String(String &&in_str) = default;
#ifdef SIZE_EXTRA
	_NO_INLINE_ ~String() {}
#endif
	_FORCE_INLINE_ void operator=(const String &in_str) { _cowdata = in_str._cowdata; }
	_FORCE_INLINE_ void operator=(String &&in_str) { _cowdata = std::move(in_str._cowdata); }

	Vector<uint8_t> to_ascii_buffer() const;
	Vector<uint8_t> to_utf8_buffer() const;
	Vector<uint8_t> to_utf16_buffer() const;
	Vector<uint8_t> to_utf32_buffer() const;
	Vector<uint8_t> to_wchar_buffer() const;
	Vector<uint8_t> to_multibyte_char_buffer(const String &in_encoding = String()) const;

	// Constructors for NULL terminated C strings.
	String(const char *in_cstr) {
		append_latin1(in_cstr);
	}
	String(const wchar_t *in_cstr) {
		append_wstring(in_cstr);
	}
	String(const char32_t *in_cstr) {
		append_utf32(in_cstr);
	}

	// Copy assignment for NULL terminated C strings.
	void operator=(const char *in_cstr) {
		clear();
		append_latin1(in_cstr);
	}
	void operator=(const wchar_t *in_cstr) {
		clear();
		append_wstring(in_cstr);
	}
	void operator=(const char32_t *in_cstr) {
		clear();
		append_utf32(in_cstr);
	}
};

// Zero-constructing String initializes _cowdata.ptr() to nullptr and thus empty.
template <>
struct is_zero_constructible<String> : std::true_type {};

bool operator==(const char *in_chr, const String &in_str);
bool operator==(const wchar_t *in_chr, const String &in_str);
bool operator!=(const char *in_chr, const String &in_str);
bool operator!=(const wchar_t *in_chr, const String &in_str);

String operator+(const char *in_chr, const String &in_str);
String operator+(const wchar_t *in_chr, const String &in_str);
String operator+(char32_t in_chr, const String &in_str);

String itos(int64_t in_val);
String uitos(uint64_t in_val);
String rtos(double in_val);
String rtoss(double in_val); //scientific version

struct NoCaseComparator {
	bool operator()(const String &in_a_arg, const String &in_b_arg) const {
		return in_a_arg.nocasecmp_to(in_b_arg) < 0;
	}
};

struct NaturalNoCaseComparator {
	bool operator()(const String &in_a_arg, const String &in_b_arg) const {
		return in_a_arg.naturalnocasecmp_to(in_b_arg) < 0;
	}
};

struct FileNoCaseComparator {
	bool operator()(const String &in_a_arg, const String &in_b_arg) const {
		return in_a_arg.filenocasecmp_to(in_b_arg) < 0;
	}
};

/* end of namespace */

// Tool translate (TTR and variants) for the editor UI,
// and doc translate for the class reference (DTR).
#ifdef TOOLS_ENABLED
// Gets parsed.
String TTR(const String &in_text, const String &in_context_arg = "");
String TTRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg = "");
String DTR(const String &in_text, const String &in_context_arg = "");
String DTRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg = "");
#endif
// Use for C strings.
#define TTRC(m_value) (m_value)

// Use for simple plural messages, i.e. with no counter in the message.
#define TPL(m_count, m_singular, m_plural) ((m_count == 1) ? (m_singular) : (m_plural))

// Use this to mark property names for editor translation.
// Often for dynamic properties defined in _get_property_list().
// Property names defined directly inside DEFINE_EDITOR_SETTING, DEFINE_PROJECT_SETTING, and ADD_PROPERTY macros don't need this.
#define PNAME(m_value) (m_value)

// Similar to PNAME, but to mark groups, i.e. properties with PROPERTY_USAGE_GROUP.
// Groups defined directly inside ADD_GROUP macros don't need this.
// The arguments are the same as ADD_GROUP. m_prefix is only used for extraction.
#define GNAME(m_value, m_prefix) (m_value)

// Runtime translate for the public node API.
String RTR(const String &in_text, const String &in_context_arg = "");
String RTRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg = "");

/**
 * "Extractable TRanslate". Used for strings that can appear inside an exported
 * project (such as the ones in nodes like `FileDialog`), which are made possible
 * to add in the POT generator. A translation context can optionally be specified
 * to disambiguate between identical source strings in translations.
 * When placeholders are desired, use vformat(ETR("Example: %s"), some_string)`.
 * If a string mentions a quantity (and may therefore need a dynamic plural form),
 * use `ETRN()` instead of `ETR()`.
 *
 * NOTE: This function is for string extraction only, and will just return the
 * string it was given. The translation itself should be done internally by nodes
 * with `atr()` instead.
 */
_FORCE_INLINE_ String ETR(const String &in_text, const String &in_context_arg = "") {
	return in_text;
}

/**
 * "Extractable TRanslate for N items". Used for strings that can appear inside an
 * exported project (such as the ones in nodes like `FileDialog`), which are made
 * possible to add in the POT generator. A translation context can optionally be
 * specified to disambiguate between identical source strings in translations.
 * Use `ETR()` if the string doesn't need dynamic plural form. When placeholders
 * are desired, use `vformat(ETRN("%d item", "%d items", some_integer), some_integer)`.
 * The placeholder must be present in both strings to avoid run-time warnings in `vformat()`.
 *
 * NOTE: This function is for string extraction only, and will just return the
 * string it was given. The translation itself should be done internally by nodes
 * with `atr()` instead.
 */
_FORCE_INLINE_ String ETRN(const String &in_text, const String &in_text_plural, int in_n, const String &in_context_arg = "") {
	if (in_n == 1) {
		return in_text;
	}
	return in_text_plural;
}

template <typename... P>
_FORCE_INLINE_ Vector<String> sarray(P... in_args) {
	return Vector<String>({ String(in_args)... });
}

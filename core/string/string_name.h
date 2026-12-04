/**************************************************************************/
/*  string_name.h                                                         */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/string/ustring.h"

#define UNIQUE_NODE_PREFIX "%"

class Main;

/**
 * String (UTF-32 Unicode array) with interning semantics.
 *
 * Two different StringNames with the same String contents use the same buffer (by interning).
 * By this, lookup of (existing) StringName, as well as equality checks, are fast.
 */
class [[nodiscard]] _WARN_UNUSED_ StringName {
	struct Table;

	struct _Data {
		SafeRefCount refcount;
		SafeNumeric<uint32_t> static_count;
		String name;
#ifdef DEBUG_ENABLED
		uint32_t debug_references = 0;
#endif

		uint32_t hash = 0;
		_Data *prev = nullptr;
		_Data *next = nullptr;
	};

	_Data *_data = nullptr;

	void unref();
	friend void register_core_types();
	friend void unregister_core_types();
	friend class Main;
	static void setup();
	static void cleanup();
	static uint32_t get_empty_hash();
#ifdef DEBUG_ENABLED
	struct DebugSortReferences {
		bool operator()(const _Data *in_left_arg, const _Data *in_right_arg) const {
			return in_left_arg->debug_references > in_right_arg->debug_references;
		}
	};

	static inline bool debug_stringname = false;
#endif

	StringName(_Data *in_data_arg) { _data = in_data_arg; }

public:
	static const StringName EMPTY;

	_FORCE_INLINE_ explicit operator bool() const { return _data; }

	bool operator==(const String &in_name_arg) const;
	bool operator==(const char *in_name_arg) const;
	bool operator!=(const String &in_name_arg) const;
	bool operator!=(const char *in_name_arg) const;

	const char32_t *get_data() const { return _data ? _data->name.ptr() : U""; }
	char32_t operator[](int in_index) const;
	int length() const;
	_FORCE_INLINE_ bool is_empty() const { return !_data; }

	_FORCE_INLINE_ bool is_node_unique_name() const {
		if (!_data) {
			return false;
		}
		return (char32_t)_data->name[0] == (char32_t)UNIQUE_NODE_PREFIX[0];
	}
	_FORCE_INLINE_ bool operator<(const StringName &in_name_arg) const {
		return _data < in_name_arg._data;
	}
	_FORCE_INLINE_ bool operator<=(const StringName &in_name_arg) const {
		return _data <= in_name_arg._data;
	}
	_FORCE_INLINE_ bool operator>(const StringName &in_name_arg) const {
		return _data > in_name_arg._data;
	}
	_FORCE_INLINE_ bool operator>=(const StringName &in_name_arg) const {
		return _data >= in_name_arg._data;
	}
	_FORCE_INLINE_ bool operator==(const StringName &in_name_arg) const {
		// The real magic of all this mess happens here.
		// This is why path comparisons are very fast.
		return _data == in_name_arg._data;
	}
	_FORCE_INLINE_ bool operator!=(const StringName &in_name_arg) const {
		return _data != in_name_arg._data;
	}
	_FORCE_INLINE_ uint32_t hash() const {
		if (_data) {
			return _data->hash;
		} else {
			return get_empty_hash();
		}
	}
	_FORCE_INLINE_ const void *data_unique_pointer() const {
		return (void *)_data;
	}

	_FORCE_INLINE_ const String &string() const _LIFETIME_BOUND_ {
		return _data ? _data->name : String::EMPTY;
	}

	_FORCE_INLINE_ operator const String &() const _LIFETIME_BOUND_ {
		return string();
	}

	struct AlphCompare {
		template <typename LT, typename RT>
		_FORCE_INLINE_ bool operator()(const LT &in_left_arg, const RT &in_right_arg) const {
			return compare(in_left_arg, in_right_arg);
		}
		_FORCE_INLINE_ static bool compare(const StringName &in_left_arg, const StringName &in_right_arg) {
			return str_compare(in_left_arg.get_data(), in_right_arg.get_data()) < 0;
		}
		_FORCE_INLINE_ static bool compare(const String &in_left_arg, const StringName &in_right_arg) {
			return str_compare(in_left_arg.get_data(), in_right_arg.get_data()) < 0;
		}
		_FORCE_INLINE_ static bool compare(const StringName &in_left_arg, const String &in_right_arg) {
			return str_compare(in_left_arg.get_data(), in_right_arg.get_data()) < 0;
		}
		_FORCE_INLINE_ static bool compare(const String &in_left_arg, const String &in_right_arg) {
			return str_compare(in_left_arg.get_data(), in_right_arg.get_data()) < 0;
		}
	};

	StringName &operator=(const StringName &in_name_arg);
	StringName &operator=(StringName &&in_name_arg) {
		if (_data == in_name_arg._data) {
			return *this;
		}

		unref();
		_data = in_name_arg._data;
		in_name_arg._data = nullptr;
		return *this;
	}
	StringName(const char *in_name_arg, bool in_static = false);
	StringName(const StringName &in_name_arg);
	StringName(StringName &&in_name_arg) {
		_data = in_name_arg._data;
		in_name_arg._data = nullptr;
	}
	StringName(const String &in_name_arg, bool in_static = false);
	constexpr StringName() {}

#ifdef SIZE_EXTRA
	_NO_INLINE_
#else
	_FORCE_INLINE_
#endif
	~StringName() {
		// Using `likely` here leads to huge binary size benefits.
		if (likely(_data)) {
			unref();
		}
	}

#ifdef DEBUG_ENABLED
	static void set_debug_stringnames(bool in_enable) { debug_stringname = in_enable; }
#endif
};

// Zero-constructing StringName initializes _data to nullptr (and thus empty).
template <>
struct is_zero_constructible<StringName> : std::true_type {};

bool operator==(const String &in_name_arg, const StringName &in_string_name);
bool operator!=(const String &in_name_arg, const StringName &in_string_name);
bool operator==(const char *in_name_arg, const StringName &in_string_name);
bool operator!=(const char *in_name_arg, const StringName &in_string_name);

/*
 * The CACHED_NAME macro is used to speed up StringName creation, as it allows caching it after the first usage in a very efficient way.
 * It should NOT be used everywhere, but instead in places where high performance is required and the creation of a StringName
 * can be costly. Places where it should be used are:
 * - Control::get_theme_*(<name> and Window::get_theme_*(<name> functions.
 * - emit_signal(<name>,..) function
 * - call_deferred(<name>,..) function
 * - Comparisons to a StringName in overridden _set and _get methods.
 *
 * Use in places that can be called hundreds of times per frame (or more) is recommended, but this situation is very rare. If in doubt, do not use.
 */

#define CACHED_NAME(m_arg) ([]() -> const StringName & { static StringName sname = StringName(m_arg, true); return sname; })()

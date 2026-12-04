/**************************************************************************/
/*  regex.h                                                               */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

class RegExMatch : public RefCounted {
	ORBLIT_CLASS(RegExMatch, RefCounted);

	struct Range {
		int start = 0;
		int end = 0;
	};

	String subject;
	Vector<Range> data;
	HashMap<String, int> names;

	friend class RegEx;

protected:
	static void register_members();

	int _find(const Variant &in_name_arg) const;

public:
	String get_subject() const;
	int get_group_count() const;
	Dictionary get_names() const;

	PackedStringArray get_strings() const;
	String get_string(const Variant &in_name_arg) const;
	int get_start(const Variant &in_name_arg) const;
	int get_end(const Variant &in_name_arg) const;
};

class RegEx : public RefCounted {
	ORBLIT_CLASS(RegEx, RefCounted);

	void *general_ctx = nullptr;
	void *code = nullptr;
	String pattern;

	void _pattern_info(uint32_t in_what, void *out_where) const;

	int _sub(const String &in_subject, const String &in_replacement, int in_offset_arg, int in_end_arg, uint32_t in_flags_arg, String &out_output) const;

protected:
	static void register_members();

public:
	static Ref<RegEx> create_from_string(const String &in_pattern, bool in_show_error = true);

	void clear();
	Error compile(const String &in_pattern, bool in_show_error = true);

	Ref<RegExMatch> search(const String &in_subject, int in_offset_arg = 0, int in_end_arg = -1) const;
	TypedArray<RegExMatch> search_all(const String &in_subject, int in_offset_arg = 0, int in_end_arg = -1) const;
	String sub(const String &in_subject, const String &in_replacement, bool in_all = false, int in_offset_arg = 0, int in_end_arg = -1) const;

	bool is_valid() const;
	String get_pattern() const;
	int get_group_count() const;
	PackedStringArray get_names() const;

	RegEx();
	RegEx(const String &in_pattern);
	~RegEx();
};

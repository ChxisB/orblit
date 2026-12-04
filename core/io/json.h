/**************************************************************************/
/*  json.h                                                                */

#pragma once

#include "core/io/resource.h"
#include "core/variant/variant.h"

class JSON : public Resource {
	ORBLIT_CLASS(JSON, Resource);

	enum TokenType {
		TK_CURLY_BRACKET_OPEN,
		TK_CURLY_BRACKET_CLOSE,
		TK_BRACKET_OPEN,
		TK_BRACKET_CLOSE,
		TK_IDENTIFIER,
		TK_STRING,
		TK_NUMBER,
		TK_COLON,
		TK_COMMA,
		TK_EOF,
		TK_MAX
	};

	enum Expecting {
		EXPECT_OBJECT,
		EXPECT_OBJECT_KEY,
		EXPECT_COLON,
		EXPECT_OBJECT_VALUE,
	};

	struct Token {
		TokenType type;
		Variant value;
	};

	String text;
	Variant data;
	String err_str;
	int err_line = 0;

	static const char *tk_name[];

	static void _add_indent(String &out_result, const String &in_indent_arg, int in_size_arg);
	static void _stringify(String &out_result, const Variant &in_var_arg, const String &in_indent_arg, int in_cur_indent, bool in_sort_keys, HashSet<const void *> &in_markers, bool in_full_precision);
	static Error _get_token(const char32_t *in_str, int &out_index_arg, int in_len_arg, Token &out_token_arg, int &out_line_arg, String &out_err_str);
	static Error _parse_value(Variant &out_value_arg, Token &out_token_arg, const char32_t *in_str, int &out_index_arg, int in_len_arg, int &out_line_arg, int in_depth, String &out_err_str);
	static Error _parse_array(Array &out_array, const char32_t *in_str, int &out_index_arg, int in_len_arg, int &out_line_arg, int in_depth, String &out_err_str);
	static Error _parse_object(Dictionary &out_object, const char32_t *in_str, int &out_index_arg, int in_len_arg, int &out_line_arg, int in_depth, String &out_err_str);
	static Error _parse_string(const String &in_json, Variant &out_ret, String &out_err_str, int &out_err_line);

	static Variant _from_native(const Variant &in_variant, bool in_full_objects, int in_depth);
	static Variant _to_native(const Variant &in_json, bool in_allow_objects, int in_depth);

protected:
	static void register_members();

public:
	Error parse(const String &in_json_string, bool in_keep_text = false);
	String get_parsed_text() const;

	static String stringify(const Variant &in_var_arg, const String &in_indent_arg = "", bool in_sort_keys = true, bool in_full_precision = false);
	static Variant parse_string(const String &in_json_string);

	_FORCE_INLINE_ static Variant from_native(const Variant &in_variant, bool in_full_objects = false) {
		return _from_native(in_variant, in_full_objects, 0);
	}
	_FORCE_INLINE_ static Variant to_native(const Variant &in_json, bool in_allow_objects = false) {
		return _to_native(in_json, in_allow_objects, 0);
	}

	void set_data(const Variant &in_data_arg);
	_FORCE_INLINE_ Variant get_data() const { return data; }

	_FORCE_INLINE_ int get_error_line() const { return err_line; }
	_FORCE_INLINE_ String get_error_message() const { return err_str; }
};

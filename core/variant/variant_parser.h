/**************************************************************************/
/*  variant_parser.h                                                      */

#pragma once

#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "core/variant/variant.h"

class VariantParser {
public:
	struct Stream {
	private:
		enum { READAHEAD_SIZE = 2048 };
		char32_t readahead_buffer[READAHEAD_SIZE];
		uint32_t readahead_pointer = 0;
		uint32_t readahead_filled = 0;
		bool eof = false;

	protected:
		bool readahead_enabled = true;
		virtual uint32_t _read_buffer(char32_t *in_buffer_arg, uint32_t in_num_chars) = 0;
		virtual bool _is_eof() const = 0;

	public:
		char32_t saved = 0;

		char32_t get_char();
		virtual bool is_utf8() const = 0;
		bool is_eof() const;

		virtual ~Stream() {}
	};

	struct StreamFile : public Stream {
	protected:
		virtual uint32_t _read_buffer(char32_t *in_buffer_arg, uint32_t in_num_chars) override;
		virtual bool _is_eof() const override;

	public:
		Ref<FileAccess> f;

		virtual bool is_utf8() const override;

		StreamFile(bool in_readahead_enabled = true) { readahead_enabled = in_readahead_enabled; }
	};

	struct StreamString : public Stream {
		String s;

	private:
		int pos = 0;

	protected:
		virtual uint32_t _read_buffer(char32_t *in_buffer_arg, uint32_t in_num_chars) override;
		virtual bool _is_eof() const override;

	public:
		virtual bool is_utf8() const override;
		StreamString(bool in_readahead_enabled = true) { readahead_enabled = in_readahead_enabled; }
	};

	typedef Error (*ParseResourceFunc)(void *in_self, Stream *in_stream, Ref<Resource> &out_res, int &out_line_arg, String &out_err_str);

	struct ResourceParser {
		void *userdata = nullptr;
		ParseResourceFunc func = nullptr;
		ParseResourceFunc ext_func = nullptr;
		ParseResourceFunc sub_func = nullptr;
	};

	enum TokenType {
		TK_CURLY_BRACKET_OPEN,
		TK_CURLY_BRACKET_CLOSE,
		TK_BRACKET_OPEN,
		TK_BRACKET_CLOSE,
		TK_PARENTHESIS_OPEN,
		TK_PARENTHESIS_CLOSE,
		TK_IDENTIFIER,
		TK_STRING,
		TK_STRING_NAME,
		TK_NUMBER,
		TK_COLOR,
		TK_COLON,
		TK_COMMA,
		TK_PERIOD,
		TK_EQUAL,
		TK_EOF,
		TK_ERROR,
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

	struct Tag {
		String name;
		HashMap<String, Variant> fields;
	};

private:
	static const char *tk_name[TK_MAX];

	template <typename T>
	static Error _parse_construct(Stream *in_stream, Vector<T> &out_construct, int &out_line_arg, String &out_err_str);
	static Error _parse_byte_array(Stream *in_stream, Vector<uint8_t> &out_construct, int &out_line_arg, String &out_err_str);
	static Error _parse_enginecfg(Stream *in_stream, Vector<String> &out_strings, int &out_line_arg, String &out_err_str);
	static Error _parse_dictionary(Dictionary &out_object, Stream *in_stream, int &out_line_arg, String &out_err_str, ResourceParser *in_res_parser = nullptr);
	static Error _parse_array(Array &out_array, Stream *in_stream, int &out_line_arg, String &out_err_str, ResourceParser *in_res_parser = nullptr);
	static Error _parse_tag(Token &out_token_arg, Stream *in_stream, int &out_line_arg, String &out_err_str, Tag &out_tag, ResourceParser *in_res_parser = nullptr, bool in_simple_tag = false);

public:
	static Error parse_tag(Stream *in_stream, int &out_line_arg, String &out_err_str, Tag &out_tag, ResourceParser *in_res_parser = nullptr, bool in_simple_tag = false);
	static Error parse_tag_assign_eof(Stream *in_stream, int &out_line_arg, String &out_err_str, Tag &out_tag, String &out_assign, Variant &out_value_arg, ResourceParser *in_res_parser = nullptr, bool in_simple_tag = false);

	static Error parse_value(Token &out_token_arg, Variant &out_value_arg, Stream *in_stream, int &out_line_arg, String &out_err_str, ResourceParser *in_res_parser = nullptr);
	static Error get_token(Stream *in_stream, Token &out_token_arg, int &out_line_arg, String &out_err_str);
	static Error parse(Stream *in_stream, Variant &out_ret, String &out_err_str, int &out_err_line, ResourceParser *in_res_parser = nullptr);
};

class VariantWriter {
public:
	typedef Error (*StoreStringFunc)(void *in_ud, const String &in_string_arg);
	typedef String (*EncodeResourceFunc)(void *in_ud, const Ref<Resource> &in_resource);

	static Error write(const Variant &in_variant, StoreStringFunc in_store_string_func, void *in_store_string_ud, EncodeResourceFunc in_encode_res_func, void *in_encode_res_ud, bool in_pretty_print = true, int in_recursion_count = 0, bool in_compat = true);
	static void write_container_type(const ContainerType &in_type_arg, StoreStringFunc in_store_string_func, void *in_store_string_ud, EncodeResourceFunc in_encode_res_func, void *in_encode_res_ud);
	static Error write_to_string(const Variant &in_variant, String &out_string, bool in_pretty_print = true, EncodeResourceFunc in_encode_res_func = nullptr, void *in_encode_res_ud = nullptr, bool in_compat = true);
};

/**************************************************************************/
/*  string_utils.cpp                                                      */

#include "string_utils.h"

#include "core/io/file_access.h"

#include <cstdio>

namespace {

int sfind(const String &in_text, int in_from) {
	if (in_from < 0) {
		return -1;
	}

	int src_len = 2;
	int len = in_text.length();

	if (len == 0) {
		return -1;
	}

	const char32_t *src = in_text.get_data();

	for (int i = in_from; i <= (len - src_len); i++) {
		bool found = true;

		for (int j = 0; j < src_len; j++) {
			int read_pos = i + j;

			RETURN_VALUE_IF(read_pos >= len, -1);

			switch (j) {
				case 0:
					found = src[read_pos] == '%';
					break;
				case 1: {
					char32_t c = src[read_pos];
					found = src[read_pos] == 's' || (c >= '0' && c <= '5');
					break;
				}
				default:
					found = false;
			}

			if (!found) {
				break;
			}
		}

		if (found) {
			return i;
		}
	}

	return -1;
}
} // namespace

String sformat(const String &in_text, const String &p1, const String &p2,
		const String &p3, const String &p4, const String &p5, const String &p6) {
	if (in_text.length() < 2) {
		return in_text;
	}

	String args[6] = { p1, p2, p3, p4, p5, p6 };

	String new_string;

	int findex = 0;
	int search_from = 0;
	int result = 0;

	while ((result = sfind(in_text, search_from)) >= 0) {
		char32_t c = in_text[result + 1];

		int req_index = (c == 's' ? findex++ : c - '0');

		new_string += in_text.substr(search_from, result - search_from);
		new_string += args[req_index];
		search_from = result + 2;
	}

	new_string += in_text.substr(search_from);

	return new_string;
}

#ifdef TOOLS_ENABLED
bool is_csharp_keyword(const String &in_name_arg) {
	// Reserved keywords

	return in_name_arg == "abstract" || in_name_arg == "as" || in_name_arg == "base" || in_name_arg == "bool" ||
			in_name_arg == "break" || in_name_arg == "byte" || in_name_arg == "case" || in_name_arg == "catch" ||
			in_name_arg == "char" || in_name_arg == "checked" || in_name_arg == "class" || in_name_arg == "const" ||
			in_name_arg == "continue" || in_name_arg == "decimal" || in_name_arg == "default" || in_name_arg == "delegate" ||
			in_name_arg == "do" || in_name_arg == "double" || in_name_arg == "else" || in_name_arg == "enum" ||
			in_name_arg == "event" || in_name_arg == "explicit" || in_name_arg == "extern" || in_name_arg == "false" ||
			in_name_arg == "finally" || in_name_arg == "fixed" || in_name_arg == "float" || in_name_arg == "for" ||
			in_name_arg == "foreach" || in_name_arg == "goto" || in_name_arg == "if" || in_name_arg == "implicit" ||
			in_name_arg == "in" || in_name_arg == "int" || in_name_arg == "interface" || in_name_arg == "internal" ||
			in_name_arg == "is" || in_name_arg == "lock" || in_name_arg == "long" || in_name_arg == "namespace" ||
			in_name_arg == "new" || in_name_arg == "null" || in_name_arg == "object" || in_name_arg == "operator" ||
			in_name_arg == "out" || in_name_arg == "override" || in_name_arg == "params" || in_name_arg == "private" ||
			in_name_arg == "protected" || in_name_arg == "public" || in_name_arg == "readonly" || in_name_arg == "ref" ||
			in_name_arg == "return" || in_name_arg == "sbyte" || in_name_arg == "sealed" || in_name_arg == "short" ||
			in_name_arg == "sizeof" || in_name_arg == "stackalloc" || in_name_arg == "static" || in_name_arg == "string" ||
			in_name_arg == "struct" || in_name_arg == "switch" || in_name_arg == "this" || in_name_arg == "throw" ||
			in_name_arg == "true" || in_name_arg == "try" || in_name_arg == "typeof" || in_name_arg == "uint" || in_name_arg == "ulong" ||
			in_name_arg == "unchecked" || in_name_arg == "unsafe" || in_name_arg == "ushort" || in_name_arg == "using" ||
			in_name_arg == "virtual" || in_name_arg == "volatile" || in_name_arg == "void" || in_name_arg == "while";
}

String escape_csharp_keyword(const String &in_name_arg) {
	return is_csharp_keyword(in_name_arg) ? "@" + in_name_arg : in_name_arg;
}
#endif

Error read_all_file_utf8(const String &in_path, String &out_content) {
	Vector<uint8_t> sourcef;
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);
	RETURN_VALUE_IF_MSG(err != OK, err, "Cannot open file '" + in_path + "'.");

	uint64_t len = f->get_length();
	sourcef.resize(len + 1);
	uint8_t *w = sourcef.ptrw();
	uint64_t r = f->get_buffer(w, len);
	RETURN_VALUE_IF(r != len, ERR_CANT_OPEN);
	w[len] = 0;

	String source;
	if (source.append_utf8((const char *)w, len) != OK) {
		RETURN_VALUE_AFTER_ERROR(ERR_INVALID_DATA);
	}

	out_content = source;
	return OK;
}

// TODO: Move to variadic templates once we upgrade to C++11

String str_format(const char *in_format_arg, ...) {
	va_list list;

	va_start(list, in_format_arg);
	String res = str_format(in_format_arg, list);
	va_end(list);

	return res;
}

#if defined(MINGW_ENABLED)
#define RSnprintf(m_buffer, m_count, m_format, m_args_copy) vsnprintf_s(m_buffer, m_count, _TRUNCATE, m_format, m_args_copy)
#define RScprintf(m_format, m_args_copy) _vscprintf(m_format, m_args_copy)
#else
#define RSnprintf(m_buffer, m_count, m_format, m_args_copy) vsnprintf(m_buffer, m_count, m_format, m_args_copy)
#define RScprintf(m_format, m_args_copy) vsnprintf(nullptr, 0, in_format_arg, m_args_copy)
#endif

String str_format(const char *in_format_arg, va_list in_list_arg) {
	char *buffer = str_format_new(in_format_arg, in_list_arg);

	String res(buffer);
	heap_delete_array(buffer);

	return res;
}

char *str_format_new(const char *in_format_arg, ...) {
	va_list list;

	va_start(list, in_format_arg);
	char *res = str_format_new(in_format_arg, list);
	va_end(list);

	return res;
}

char *str_format_new(const char *in_format_arg, va_list in_list_arg) {
	va_list list;

	va_copy(list, in_list_arg);
	int len = RScprintf(in_format_arg, list);
	va_end(list);

	len += 1; // for the trailing '/0'

	char *buffer(heap_new_array(char, len));

	va_copy(list, in_list_arg);
	RSnprintf(buffer, len, in_format_arg, list);
	va_end(list);

	return buffer;
}

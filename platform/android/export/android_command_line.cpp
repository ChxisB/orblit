/**************************************************************************/
/*  android_command_line.cpp                                              */

#include "android_command_line.h"

#include "core/io/marshalls.h"
#include "core/string/print_string.h"

Vector<String> android_split_extra_args(const String &in_text) {
	Vector<String> arguments;
	for (const String &part : in_text.strip_edges().split(" ")) {
		if (!part.strip_edges().is_empty()) {
			arguments.push_back(part);
		}
	}
	return arguments;
}

Vector<uint8_t> android_encode_command_line(const Vector<String> &in_arguments) {
	Vector<uint8_t> encoded;
	if (in_arguments.is_empty()) {
		return encoded;
	}
	encoded.resize(4);
	encode_uint32(in_arguments.size(), encoded.ptrw());
	for (int i = 0; i < in_arguments.size(); i++) {
		print_line(itos(i) + " param: " + in_arguments[i]);
		const CharString bytes = in_arguments[i].utf8();
		const int length = bytes.length();
		if (length == 0) {
			continue;
		}
		const int at = encoded.size();
		encoded.resize(at + 4 + length);
		encode_uint32(length, encoded.ptrw() + at);
		memcpy(encoded.ptrw() + at + 4, bytes.ptr(), length);
	}
	return encoded;
}

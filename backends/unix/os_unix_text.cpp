/**************************************************************************/
/*  os_unix_text.cpp                                                      */

#include "os_unix_text.h"

#ifdef UNIX_ENABLED

#include <unistd.h>

String unix_text_from_bytes(const char *in_bytes) {
	String text;
	if (text.append_utf8(in_bytes) == OK) {
		return text;
	}
	return String(in_bytes);
}

bool unix_read_working_directory(String &out_path) {
	constexpr size_t buffer_size = 2048;
	char buffer[buffer_size];
	if (getcwd(buffer, buffer_size) == nullptr) {
		return false;
	}
	out_path = unix_text_from_bytes(buffer);
	return true;
}

#endif // UNIX_ENABLED

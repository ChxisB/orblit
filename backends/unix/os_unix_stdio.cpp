/**************************************************************************/
/*  os_unix_stdio.cpp                                                     */

#include "os_unix_stdio.h"

#ifdef UNIX_ENABLED

#include <sys/stat.h>
#include <unistd.h>

OS::StdHandleType unix_std_handle_type(FILE *in_stream) {
	const int descriptor = fileno(in_stream);
	if (descriptor == -1) {
		return OS::STD_HANDLE_INVALID;
	}
	if (isatty(descriptor)) {
		return OS::STD_HANDLE_CONSOLE;
	}

	struct stat info;
	if (fstat(descriptor, &info) < 0) {
		return OS::STD_HANDLE_UNKNOWN;
	}
	if (S_ISFIFO(info.st_mode)) {
		return OS::STD_HANDLE_PIPE;
	}
	if (S_ISREG(info.st_mode) || S_ISLNK(info.st_mode)) {
		return OS::STD_HANDLE_FILE;
	}
	return OS::STD_HANDLE_UNKNOWN;
}

#endif // UNIX_ENABLED

/**************************************************************************/
/*  os_unix_iconv.h                                                       */

#pragma once

#ifdef UNIX_ENABLED

#include "core/containers/local_vector.h"
#include "core/variant/variant.h"

#if defined(__GLIBC__) || defined(WEB_ENABLED)
#include <iconv.h>
#endif

// Converts text between encodings with the iconv of the C library. Where the
// library does not ship one, it is looked up in the loaded libraries at start.
class UnixIconv final {
#if defined(__GLIBC__) || defined(WEB_ENABLED)
	typedef iconv_t Context;
#else
	typedef void *Context;
#endif
	typedef Context (*OpenFunction)(const char *, const char *);
	typedef size_t (*ConvertFunction)(Context, char **, size_t *, char **, size_t *);
	typedef int (*CloseFunction)(Context);
	typedef const char *(*CharsetFunction)();

	OpenFunction open_context = nullptr;
	ConvertFunction convert_text = nullptr;
	CloseFunction close_context = nullptr;
	CharsetFunction locale_charset = nullptr;

#if !defined(__GLIBC__) && !defined(WEB_ENABLED)
	bool find_converter(void *in_library);
	bool find_charset(void *in_library);
#endif

	static Context invalid_context();
	CharString encoding_name(const String &in_encoding) const;
	bool run_conversion(Context in_context, const char *in_data, size_t in_size, LocalVector<char> &out_text) const;

public:
	UnixIconv();

	bool is_usable() const;

	// An empty encoding stands for the one of the current locale. Both
	// functions log the reason and return false when the conversion fails.
	[[nodiscard]] bool to_utf8(const String &in_encoding, const PackedByteArray &in_bytes, LocalVector<char> &out_text) const;
	[[nodiscard]] bool from_utf8(const String &in_encoding, const String &in_text, PackedByteArray &out_bytes) const;
};

#endif // UNIX_ENABLED

/**************************************************************************/
/*  os_unix_iconv.cpp                                                     */

#include "os_unix_iconv.h"

#ifdef UNIX_ENABLED

#include <cerrno>
#include <cstring>

#if defined(__GLIBC__) || defined(WEB_ENABLED)
#include <iconv.h>
#include <langinfo.h>
#else
#include <dlfcn.h>
#endif

UnixIconv::Context UnixIconv::invalid_context() {
	return reinterpret_cast<Context>(static_cast<intptr_t>(-1));
}

#if defined(__GLIBC__) || defined(WEB_ENABLED)
static const char *current_locale_charset() {
	return nl_langinfo(CODESET);
}

UnixIconv::UnixIconv() {
	open_context = iconv_open;
	convert_text = iconv;
	close_context = iconv_close;
	locale_charset = current_locale_charset;
}
#else
#if defined(MACOS_ENABLED) || defined(IOS_ENABLED)
static const char *const converter_libraries[] = { "/usr/lib/libiconv.2.dylib" };
static const char *const converter_names[] = { "iconv" };
static const char *const charset_libraries[] = { "/usr/lib/libcharset.1.dylib" };
#else
// A null library name searches the libraries loaded after the engine.
static const char *const converter_libraries[] = { nullptr, "libiconv.2.so", "libiconv.so" };
static const char *const converter_names[] = { "libiconv", "iconv", "bsd_iconv", "rpl_iconv" };
static const char *const charset_libraries[] = { nullptr, "libcharset.1.so", "libcharset.so" };
#endif

static void *open_library(const char *in_name) {
	return in_name == nullptr ? RTLD_NEXT : dlopen(in_name, RTLD_NOW);
}

static void release_library(void *in_library, const char *in_name) {
	if (in_name != nullptr) {
		dlclose(in_library);
	}
}

bool UnixIconv::find_converter(void *in_library) {
	for (const char *name : converter_names) {
		const String base = name;
		open_context = reinterpret_cast<OpenFunction>(dlsym(in_library, (base + "_open").utf8().get_data()));
		convert_text = reinterpret_cast<ConvertFunction>(dlsym(in_library, base.utf8().get_data()));
		close_context = reinterpret_cast<CloseFunction>(dlsym(in_library, (base + "_close").utf8().get_data()));
		if (open_context && convert_text && close_context) {
			return true;
		}
	}
	return false;
}

bool UnixIconv::find_charset(void *in_library) {
	locale_charset = reinterpret_cast<CharsetFunction>(dlsym(in_library, "locale_charset"));
	return locale_charset != nullptr;
}

UnixIconv::UnixIconv() {
	for (const char *name : converter_libraries) {
		void *library = open_library(name);
		if (library == nullptr) {
			continue;
		}
		if (find_converter(library)) {
			break;
		}
		release_library(library, name);
	}

	for (const char *name : charset_libraries) {
		void *library = open_library(name);
		if (library == nullptr) {
			continue;
		}
		if (find_charset(library)) {
			break;
		}
		release_library(library, name);
	}
}
#endif

bool UnixIconv::is_usable() const {
	return open_context && convert_text && close_context && locale_charset;
}

CharString UnixIconv::encoding_name(const String &in_encoding) const {
	return in_encoding.is_empty() ? CharString(locale_charset()) : in_encoding.utf8();
}

bool UnixIconv::run_conversion(Context in_context, const char *in_data, size_t in_size, LocalVector<char> &out_text) const {
	char *input = const_cast<char *>(in_data);
	size_t input_left = in_size;

	out_text.resize(in_size);
	char *output = out_text.ptr();
	size_t output_left = out_text.size();

	while (convert_text(in_context, &input, &input_left, &output, &output_left) == static_cast<size_t>(-1)) {
		if (errno != E2BIG) {
			close_context(in_context);
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Conversion failed: %d - %s", errno, strerror(errno)));
		}
		// The room ran out. Guess the size of the rest from the share converted so far,
		// and double it when nothing was converted yet.
		const size_t converted = in_size - input_left;
		const size_t growth_factor = converted > 0 ? out_text.size() / converted : 2;
		const size_t written = out_text.size() - output_left;
		out_text.resize(out_text.size() + input_left * growth_factor);
		output = out_text.ptr() + written;
		output_left = out_text.size() - written;
	}
	out_text.resize(out_text.size() - output_left);
	close_context(in_context);
	return true;
}

bool UnixIconv::to_utf8(const String &in_encoding, const PackedByteArray &in_bytes, LocalVector<char> &out_text) const {
	const CharString name = encoding_name(in_encoding);
	const Context context = open_context("UTF-8", name.get_data());
	RETURN_VALUE_IF_MSG(context == invalid_context(), false, "Conversion failed: Unknown encoding");
	return run_conversion(context, reinterpret_cast<const char *>(in_bytes.ptr()), in_bytes.size(), out_text);
}

bool UnixIconv::from_utf8(const String &in_encoding, const String &in_text, PackedByteArray &out_bytes) const {
	const CharString name = encoding_name(in_encoding);
	const Context context = open_context(name.get_data(), "UTF-8");
	RETURN_VALUE_IF_MSG(context == invalid_context(), false, "Conversion failed: Unknown encoding");

	// The size counts the terminating zero, so it is converted as well.
	const CharString utf8 = in_text.utf8();
	LocalVector<char> converted;
	if (!run_conversion(context, utf8.get_data(), utf8.size(), converted)) {
		return false;
	}
	out_bytes.resize(converted.size());
	memcpy(out_bytes.ptrw(), converted.ptr(), converted.size());
	return true;
}

#endif // UNIX_ENABLED

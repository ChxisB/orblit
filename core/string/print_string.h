/**************************************************************************/
/*  print_string.h                                                        */

#pragma once

#include "core/containers/span.h"

class Variant;
class String;

extern void (*_print_func)(String);

typedef void (*PrintHandlerFunc)(void *, const String &in_string_arg, bool in_error_arg, bool in_rich);

struct PrintHandlerList {
	PrintHandlerFunc printfunc = nullptr;
	void *userdata = nullptr;

	PrintHandlerList *next = nullptr;
};

String stringify_variants(const Span<Variant> &in_vars);

void add_print_handler(PrintHandlerList *in_handler);
void remove_print_handler(const PrintHandlerList *in_handler);

extern void __print_line(const String &in_string_arg);
extern void __print_line_rich(const String &in_string_arg);
extern void print_raw(const String &in_string_arg);
extern void print_error(const String &in_string_arg);
extern bool is_print_verbose_enabled();

// This version avoids processing the text to be printed until it actually has to be printed, saving some CPU usage.
#define print_verbose(m_text) \
	{ \
		if (is_print_verbose_enabled()) { \
			print_line(m_text); \
		} \
	}

template <typename... Args>
void print_line(Args... in_args) {
	Variant variants[sizeof...(in_args)] = { in_args... };
	__print_line(stringify_variants(Span(variants)));
}

template <typename... Args>
void print_line_rich(Args... in_args) {
	Variant variants[sizeof...(in_args)] = { in_args... };
	__print_line_rich(stringify_variants(Span(variants)));
}

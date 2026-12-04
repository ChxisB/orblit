/**************************************************************************/
/*  print_string.cpp                                                      */

#include "print_string.h"

#include "core/core_globals.h"
#include "core/os/os.h"

#include <cstdio>

static PrintHandlerList *print_handler_list = nullptr;
static thread_local bool is_printing = false;

namespace {

// What a tag that needs no argument turns into.
struct TerminalTag {
	const char *tag;
	const char *output;
};

constexpr TerminalTag TERMINAL_TAGS[] = {
	{ "b", "\u001b[1m" },
	{ "/b", "\u001b[22m" },
	{ "i", "\u001b[3m" },
	{ "/i", "\u001b[23m" },
	{ "u", "\u001b[4m" },
	{ "/u", "\u001b[24m" },
	{ "s", "\u001b[9m" },
	{ "/s", "\u001b[29m" },
	{ "indent", "    " },
	{ "/indent", "" },
	{ "code", "\u001b[2m" },
	{ "/code", "\u001b[22m" },
	{ "url", "" },
	{ "center", "\n\t\t\t" },
	{ "/center", "" },
	{ "right", "\n\t\t\t\t\t\t" },
	{ "/right", "" },
	{ "/color", "\u001b[39m" },
	{ "/bgcolor", "\u001b[49m" },
	{ "/fgcolor", "\u001b[39;49m" },
};

// The codes a terminal takes for a color, as text and as background.
struct TerminalColor {
	const char *name;
	const char *text;
	const char *background;
};

constexpr TerminalColor TERMINAL_COLORS[] = {
	{ "black", "30", "40" },
	{ "red", "91", "101" },
	{ "green", "92", "102" },
	{ "lime", "92", "102" },
	{ "yellow", "93", "103" },
	{ "blue", "94", "104" },
	{ "magenta", "95", "105" },
	{ "pink", "38;5;218", "48;5;218" },
	{ "purple", "38;5;98", "48;5;98" },
	{ "cyan", "96", "106" },
	{ "white", "97", "107" },
	{ "orange", "38;5;208", "48;5;208" },
	{ "gray", "90", "100" },
};

struct ColorCodes {
	String text;
	String background;
};

// Any other color name or code is written out as its red, green and blue.
ColorCodes color_codes(const String &in_name) {
	for (const TerminalColor &color : TERMINAL_COLORS) {
		if (in_name == color.name) {
			return { color.text, color.background };
		}
	}
	const Color color = Color::from_string(in_name, Color());
	const String rgb = vformat(";2;%d;%d;%d", color.r * 255, color.g * 255, color.b * 255);
	return { "38" + rgb, "48" + rgb };
}

String select_graphics(const String &in_codes) {
	return "\u001b[" + in_codes + "m";
}

// Translates a subset of BBCode into ANSI escape codes. Terminals differ in
// which of them they show, italic and strikethrough most of all.
class TerminalText {
public:
	String output;

	// Appends what the tag stands for. Returns false, appending nothing, for
	// text that is not a known tag.
	[[nodiscard]] bool try_add_tag(const String &in_tag) {
		return try_add_plain(in_tag) || try_add_color(in_tag) || try_add_link(in_tag);
	}

private:
	bool in_named_url = false;

	bool try_add_plain(const String &in_tag) {
		for (const TerminalTag &entry : TERMINAL_TAGS) {
			if (in_tag == entry.tag) {
				output += entry.output;
				return true;
			}
		}
		return false;
	}

	bool try_add_color(const String &in_tag) {
		if (in_tag.begins_with("color=")) {
			output += select_graphics(color_codes(in_tag.trim_prefix("color=")).text);
		} else if (in_tag.begins_with("bgcolor=")) {
			output += select_graphics(color_codes(in_tag.trim_prefix("bgcolor=")).background);
		} else if (in_tag.begins_with("fgcolor=")) {
			// Text in the color of its background shows as a filled block.
			const ColorCodes codes = color_codes(in_tag.trim_prefix("fgcolor="));
			output += select_graphics(codes.text + ";" + codes.background);
		} else {
			return false;
		}
		return true;
	}

	// Named links use the OSC 8 escape codes:
	// <https://gist.github.com/egmontkob/eb114294efbcd5adb1944c9f3cb5feda>
	bool try_add_link(const String &in_tag) {
		if (in_tag.begins_with("url=")) {
			in_named_url = true;
			output += vformat("\u001b]8;;%s\u001b\\", in_tag.trim_prefix("url="));
			return true;
		}
		if (in_tag != "/url") {
			return false;
		}
		// A terminal without link support prints a close that nothing opened,
		// so a bare link gets none.
		if (in_named_url) {
			output += "\u001b]8;;\u001b\\";
			in_named_url = false;
		}
		return true;
	}
};

String to_terminal(const String &in_text) {
	TerminalText result;
	int pos = 0;
	while (true) {
		const int open = in_text.find_char('[', pos);
		const int close = open < 0 ? -1 : in_text.find_char(']', open + 1);
		if (close < 0) {
			break;
		}
		result.output += in_text.substr(pos, open - pos);
		if (result.try_add_tag(in_text.substr(open + 1, close - open - 1))) {
			pos = close + 1;
		} else {
			result.output += "[";
			pos = open + 1;
		}
	}
	result.output += in_text.substr(pos);
	result.output += "\u001b[0m"; // Reset.
	return result.output;
}

void print_to_stream(const String &in_text, bool in_err, bool in_reentrance) {
	if (in_reentrance) {
		fprintf(in_err ? stderr : stdout, "While attempting to print an error, another error was printed:\n");
	}

	fprintf(in_err ? stderr : stdout, "%s\n", in_text.utf8().get_data());
}

// Runs in_write, unless the engine cannot print yet or this thread is already
// printing. The text then goes straight to the C stream.
template <typename Write>
void write_once(const String &in_text, bool in_nested_to_stderr, Write in_write) {
	if (!CoreGlobals::print_ready) {
		print_to_stream(in_text, false, false);
		return;
	}
	if (is_printing) {
		print_to_stream(in_text, in_nested_to_stderr, true);
		return;
	}
	is_printing = true;
	in_write();
	is_printing = false;
}

void call_handlers(const String &in_text, bool in_error, bool in_rich) {
	_global_lock();
	for (PrintHandlerList *handler = print_handler_list; handler; handler = handler->next) {
		handler->printfunc(handler->userdata, in_text, in_error, in_rich);
	}
	_global_unlock();
}

} // namespace

void add_print_handler(PrintHandlerList *in_handler) {
	_global_lock();
	in_handler->next = print_handler_list;
	print_handler_list = in_handler;
	_global_unlock();
}

void remove_print_handler(const PrintHandlerList *in_handler) {
	_global_lock();
	PrintHandlerList **link = &print_handler_list;
	while (*link && *link != in_handler) {
		link = &(*link)->next;
	}
	const PrintHandlerList *found = *link;
	if (found) {
		*link = found->next;
	}
	_global_unlock();
	RETURN_IF_NULL(found);
}

void __print_line(const String &in_string_arg) {
	if (!CoreGlobals::print_line_enabled) {
		return;
	}
	write_once(in_string_arg, false, [&]() {
		OS::get_singleton()->print("%s\n", in_string_arg.utf8().get_data());
		call_handlers(in_string_arg, false, false);
	});
}

void __print_line_rich(const String &in_string_arg) {
	if (!CoreGlobals::print_line_enabled) {
		return;
	}
	const String output = to_terminal(in_string_arg);
	write_once(output, false, [&]() {
		OS::get_singleton()->print_rich("%s\n", output.utf8().get_data());
		// Handlers read the tags themselves.
		call_handlers(in_string_arg, false, true);
	});
}

void print_raw(const String &in_string_arg) {
	write_once(in_string_arg, true, [&]() {
		OS::get_singleton()->print("%s", in_string_arg.utf8().get_data());
	});
}

void print_error(const String &in_string_arg) {
	if (!CoreGlobals::print_error_enabled) {
		return;
	}
	write_once(in_string_arg, true, [&]() {
		OS::get_singleton()->printerr("%s\n", in_string_arg.utf8().get_data());
		call_handlers(in_string_arg, true, false);
	});
}

bool is_print_verbose_enabled() {
	return OS::get_singleton()->is_stdout_verbose();
}

String stringify_variants(const Span<Variant> &in_vars) {
	String result;
	for (uint64_t i = 0; i < in_vars.size(); i++) {
		if (i > 0) {
			result += ' ';
		}
		result += in_vars[i].operator String();
	}
	return result;
}

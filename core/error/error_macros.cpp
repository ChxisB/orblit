/**************************************************************************/
/*  error_macros.cpp                                                      */

#include "error_macros.h"

#include "core/core_globals.h"
#include "core/io/logger.h"
#include "core/object/object_id.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/string/ustring.h"

#include <cstdio>

// Optional physics interpolation warnings try to include the path to the relevant node.
#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
#include "core/config/project_settings.h"
#include "scene/stage/entity.h"
#endif

static ErrorHandlerList *error_handler_list = nullptr;
static thread_local bool is_printing_error = false;

static void _err_print_fallback(const char *in_function, const char *in_file, int in_line, const char *in_error_details, ErrorHandlerType in_type_arg, bool in_reentrance) {
	if (in_reentrance) {
		fprintf(stderr, "While attempting to print an error, another error was printed:\n");
	}

	fprintf(stderr, "%s: %s\n", _error_handler_type_string(in_type_arg), in_error_details);

	if (in_function && in_file) {
		fprintf(stderr, "   at: %s (%s:%i)\n", in_function, in_file, in_line);
	}
}

void add_error_handler(ErrorHandlerList *in_handler) {
	// If in_handler is already in error_handler_list
	// we'd better remove it first then we can add it.
	// This prevent cyclic redundancy.
	remove_error_handler(in_handler);

	_global_lock();

	in_handler->next = error_handler_list;
	error_handler_list = in_handler;

	_global_unlock();
}

void remove_error_handler(const ErrorHandlerList *in_handler) {
	_global_lock();

	ErrorHandlerList *prev = nullptr;
	ErrorHandlerList *l = error_handler_list;

	while (l) {
		if (l == in_handler) {
			if (prev) {
				prev->next = l->next;
			} else {
				error_handler_list = l->next;
			}
			break;
		}
		prev = l;
		l = l->next;
	}

	_global_unlock();
}

// Errors without messages.
void _err_print_error(const char *in_function, const char *in_file, int in_line, const char *in_error_arg, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	_err_print_error(in_function, in_file, in_line, in_error_arg, "", in_editor_notify, in_type_arg);
}

void _err_print_error(const char *in_function, const char *in_file, int in_line, const String &in_error_arg, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	_err_print_error(in_function, in_file, in_line, in_error_arg.utf8().get_data(), "", in_editor_notify, in_type_arg);
}

// Main error printing function.
void _err_print_error(const char *in_function, const char *in_file, int in_line, const char *in_error_arg, const char *in_message, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	if (!CoreGlobals::print_ready) {
		const char *err_details = (in_message && *in_message) ? in_message : in_error_arg;
		_err_print_fallback(in_function, in_file, in_line, err_details, in_type_arg, false);
		return;
	}

	if (is_printing_error) {
		// Fallback if we're already printing an error, to prevent infinite recursion.
		const char *err_details = (in_message && *in_message) ? in_message : in_error_arg;
		_err_print_fallback(in_function, in_file, in_line, err_details, in_type_arg, true);
		return;
	}

	is_printing_error = true;

	if (OS::get_singleton()) {
		OS::get_singleton()->print_error(in_function, in_file, in_line, in_error_arg, in_message, in_editor_notify, (Logger::ErrorType)in_type_arg, ScriptSystem::capture_script_backtraces(false));
	} else {
		// Fallback if errors happen before OS init or after it's destroyed.
		const char *err_details = (in_message && *in_message) ? in_message : in_error_arg;
		_err_print_fallback(in_function, in_file, in_line, err_details, in_type_arg, false);
	}

	_global_lock();

	ErrorHandlerList *l = error_handler_list;
	while (l) {
		l->errfunc(l->userdata, in_function, in_file, in_line, in_error_arg, in_message, in_editor_notify, in_type_arg);
		l = l->next;
	}

	_global_unlock();

	is_printing_error = false;
}

// For printing errors when we may crash at any point, so we must flush ASAP a lot of lines
// but we don't want to make it noisy by printing lots of file & line info (because it's already
// been printing by a preceding _err_print_error).
void _err_print_error_asap(const String &in_error_arg, ErrorHandlerType in_type_arg) {
	const CharString err_details_str = in_error_arg.utf8();
	const char *err_details = err_details_str.get_data();

	if (!CoreGlobals::print_ready) {
		_err_print_fallback(nullptr, nullptr, 0, err_details, in_type_arg, false);
		return;
	}

	if (is_printing_error) {
		// Fallback if we're already printing an error, to prevent infinite recursion.
		_err_print_fallback(nullptr, nullptr, 0, err_details, in_type_arg, true);
		return;
	}

	is_printing_error = true;

	if (OS::get_singleton()) {
		OS::get_singleton()->printerr("%s: %s\n", _error_handler_type_string(in_type_arg), err_details);
	} else {
		// Fallback if errors happen before OS init or after it's destroyed.
		_err_print_fallback(nullptr, nullptr, 0, err_details, in_type_arg, false);
	}

	_global_lock();

	ErrorHandlerList *l = error_handler_list;
	while (l) {
		l->errfunc(l->userdata, "", "", 0, err_details, "", false, in_type_arg);
		l = l->next;
	}

	_global_unlock();

	is_printing_error = false;
}

// Errors with message. (All combinations of in_error_arg and in_message as String or char*.)
void _err_print_error(const char *in_function, const char *in_file, int in_line, const String &in_error_arg, const char *in_message, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	_err_print_error(in_function, in_file, in_line, in_error_arg.utf8().get_data(), in_message, in_editor_notify, in_type_arg);
}

void _err_print_error(const char *in_function, const char *in_file, int in_line, const char *in_error_arg, const String &in_message, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	_err_print_error(in_function, in_file, in_line, in_error_arg, in_message.utf8().get_data(), in_editor_notify, in_type_arg);
}

void _err_print_error(const char *in_function, const char *in_file, int in_line, const String &in_error_arg, const String &in_message, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	_err_print_error(in_function, in_file, in_line, in_error_arg.utf8().get_data(), in_message.utf8().get_data(), in_editor_notify, in_type_arg);
}

// Index errors. (All combinations of in_message as String or char*.)
void _err_print_index_error(const char *in_function, const char *in_file, int in_line, int64_t in_index, int64_t in_size_arg, const char *in_index_str, const char *in_size_str, const char *in_message, bool in_editor_notify, bool in_fatal) {
	String fstr(in_fatal ? "FATAL: " : "");
	String err(fstr + "Index " + in_index_str + " = " + itos(in_index) + " is out of bounds (" + in_size_str + " = " + itos(in_size_arg) + ").");
	_err_print_error(in_function, in_file, in_line, err.utf8().get_data(), in_message, in_editor_notify, ERR_HANDLER_ERROR);
}

void _err_print_index_error(const char *in_function, const char *in_file, int in_line, int64_t in_index, int64_t in_size_arg, const char *in_index_str, const char *in_size_str, const String &in_message, bool in_editor_notify, bool in_fatal) {
	_err_print_index_error(in_function, in_file, in_line, in_index, in_size_arg, in_index_str, in_size_str, in_message.utf8().get_data(), in_editor_notify, in_fatal);
}

void _err_flush_stdout() {
	fflush(stdout);
}

// Prevent error spam by limiting the warnings to a certain frequency.
void _physics_interpolation_warning(const char *in_function, const char *in_file, int in_line, ObjectID in_id_arg, const char *in_warn_string) {
#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
	const uint32_t warn_max = 2048;
	const uint32_t warn_timeout_seconds = 15;

	static uint32_t warn_count = warn_max;
	static uint32_t warn_timeout = warn_timeout_seconds;

	uint32_t time_now = UINT32_MAX;

	if (warn_count) {
		warn_count--;
	}

	if (!warn_count) {
		time_now = OS::get_singleton()->get_ticks_msec() / 1000;
	}

	if ((warn_count == 0) && (time_now >= warn_timeout)) {
		warn_count = warn_max;
		warn_timeout = time_now + warn_timeout_seconds;

		if (GET_PROJECT_SETTING("debug/settings/physics_interpolation/enable_warnings")) {
			// UINT64_MAX means unused.
			if (in_id_arg.operator uint64_t() == UINT64_MAX) {
				_err_print_error(in_function, in_file, in_line, "[Physics interpolation] " + String(in_warn_string) + " (possibly benign).", false, ERR_HANDLER_WARNING);
			} else {
				String node_name;
				if (in_id_arg.is_valid()) {
					Entity *node = ObjectRegistry::get_instance<Entity>(in_id_arg);
					if (node && node->is_inside_stage()) {
						node_name = "\"" + String(node->get_path()) + "\"";
					} else {
						node_name = "\"unknown\"";
					}
				}

				_err_print_error(in_function, in_file, in_line, "[Physics interpolation] " + String(in_warn_string) + ": " + node_name + " (possibly benign).", false, ERR_HANDLER_WARNING);
			}
		}
	}
#endif
}

/**************************************************************************/
/*  error_macros.h                                                        */

#pragma once

/*
 * This file contains macros for error handling.
 */

#include "core/typedefs.h"

class String;
class ObjectID;

enum ErrorHandlerType {
	ERR_HANDLER_ERROR,
	ERR_HANDLER_WARNING,
	ERR_HANDLER_SCRIPT,
	ERR_HANDLER_SHADER,
};

constexpr const char *_error_handler_type_string(ErrorHandlerType in_type_arg) {
	switch (in_type_arg) {
		case ERR_HANDLER_ERROR:
			return "ERROR";
		case ERR_HANDLER_WARNING:
			return "WARNING";
		case ERR_HANDLER_SCRIPT:
			return "SCRIPT ERROR";
		case ERR_HANDLER_SHADER:
			return "SHADER ERROR";
	}
	return "UNKNOWN ERROR";
}

// Pointer to the error handler printing function. Reassign to any function to have errors printed.
// Parameters: userdata, function, file, line, error, explanation, type.
typedef void (*ErrorHandlerFunc)(void *, const char *, const char *, int in_line, const char *, const char *, bool in_editor_notify, ErrorHandlerType in_type_arg);

struct ErrorHandlerList {
	ErrorHandlerFunc errfunc = nullptr;
	void *userdata = nullptr;

	ErrorHandlerList *next = nullptr;
};

void add_error_handler(ErrorHandlerList *in_handler);
void remove_error_handler(const ErrorHandlerList *in_handler);

// Functions used by the error macros.
_NO_INLINE_ void _err_print_error(const char *in_function, const char *in_file, int in_line, const char *in_error_arg, bool in_editor_notify = false, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
_NO_INLINE_ void _err_print_error(const char *in_function, const char *in_file, int in_line, const String &in_error_arg, bool in_editor_notify = false, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
_NO_INLINE_ void _err_print_error(const char *in_function, const char *in_file, int in_line, const char *in_error_arg, const char *in_message, bool in_editor_notify = false, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
_NO_INLINE_ void _err_print_error(const char *in_function, const char *in_file, int in_line, const String &in_error_arg, const char *in_message, bool in_editor_notify = false, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
_NO_INLINE_ void _err_print_error(const char *in_function, const char *in_file, int in_line, const char *in_error_arg, const String &in_message, bool in_editor_notify = false, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
_NO_INLINE_ void _err_print_error(const char *in_function, const char *in_file, int in_line, const String &in_error_arg, const String &in_message, bool in_editor_notify = false, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
void _err_print_error_asap(const String &in_error_arg, ErrorHandlerType in_type_arg = ERR_HANDLER_ERROR);
_NO_INLINE_ void _err_print_index_error(const char *in_function, const char *in_file, int in_line, int64_t in_index, int64_t in_size_arg, const char *in_index_str, const char *in_size_str, const char *in_message = "", bool in_editor_notify = false, bool in_fatal = false);
_NO_INLINE_ void _err_print_index_error(const char *in_function, const char *in_file, int in_line, int64_t in_index, int64_t in_size_arg, const char *in_index_str, const char *in_size_str, const String &in_message, bool in_editor_notify = false, bool in_fatal = false);
_NO_INLINE_ void _err_flush_stdout();

void _physics_interpolation_warning(const char *in_function, const char *in_file, int in_line, ObjectID in_id_arg, const char *in_warn_string);

#ifdef __GNUC__
//#define FUNCTION_STR __PRETTY_FUNCTION__ - too annoying
#define FUNCTION_STR __FUNCTION__
#else
#define FUNCTION_STR __FUNCTION__
#endif

#if defined(_MSC_VER) && !defined(__clang__)
/**
 * Don't use GENERATE_TRAP() directly, should only be used be the macros below.
 */
#define GENERATE_TRAP() __debugbreak()
#else
/**
 * Don't use GENERATE_TRAP() directly, should only be used be the macros below.
 */
#define GENERATE_TRAP() __builtin_trap()
#endif

/**
 * Error macros.
 * WARNING: These macros work in the opposite way to assert().
 *
 * Unlike exceptions and asserts, these macros try to maintain consistency and stability.
 * In most cases, bugs and/or invalid data are not fatal. They should never allow a perfectly
 * running application to fail or crash.
 * Always try to return processable data, so the engine can keep running well.
 * Use the _MSG versions to print a meaningful message to help with debugging.
 *
 * The `((void)0)` no-op statement is used as a trick to force us to put a semicolon after
 * those macros, making them look like proper statements.
 * The if wrappers are used to ensure that the macro replacement does not trigger unexpected
 * issues when expanded e.g. after an `if (cond) RETURN_AFTER_ERROR();` without braces.
 */

/**
 * Evaluate the expression. If it results in an Error != OK, silently return the error.
 */
#define RETURN_IF_ERROR(m_exp) \
	if (Error _err_propagate_error = (m_exp); unlikely(_err_propagate_error != OK)) { \
		static_assert(std::is_same_v<std::decay_t<decltype(m_exp)>, Error>, "RETURN_IF_ERROR expects an Error-returning expression"); \
		return _err_propagate_error; \
	} else \
		((void)0)

// Index out of bounds error macros.
// These macros should be used instead of `RETURN_IF` for bounds checking.

// Integer index out of bounds error macros.

/**
 * Try using `RETURN_IF_BAD_INDEX_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures an integer index `m_index` is less than `m_size` and greater than or equal to 0.
 * If not, the current function returns.
 */
#define RETURN_IF_BAD_INDEX(m_index, m_size) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size)); \
		return; \
	} else \
		((void)0)

/**
 * Ensures an integer index `m_index` is less than `m_size` and greater than or equal to 0.
 * If not, prints `m_msg` and the current function returns.
 */
#define RETURN_IF_BAD_INDEX_MSG(m_index, m_size, m_msg) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg); \
		return; \
	} else \
		((void)0)

/**
 * Same as `RETURN_IF_BAD_INDEX_MSG` but also notifies the editor.
 */
#define RETURN_IF_BAD_INDEX_EDITOR_MSG(m_index, m_size, m_msg) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg, true); \
		return; \
	} else \
		((void)0)

/**
 * Try using `RETURN_VALUE_IF_BAD_INDEX_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures an integer index `m_index` is less than `m_size` and greater than or equal to 0.
 * If not, the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF_BAD_INDEX(m_index, m_size, m_retval) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size)); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Ensures an integer index `m_index` is less than `m_size` and greater than or equal to 0.
 * If not, prints `m_msg` and the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF_BAD_INDEX_MSG(m_index, m_size, m_retval, m_msg) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Same as `RETURN_VALUE_IF_BAD_INDEX_MSG` but also notifies the editor.
 */
#define RETURN_VALUE_IF_BAD_INDEX_EDITOR_MSG(m_index, m_size, m_retval, m_msg) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg, true); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_BAD_INDEX_MSG` or `RETURN_VALUE_IF_BAD_INDEX_MSG`.
 * Only use this macro if there is no sensible fallback i.e. the error is unrecoverable, and
 * there is no sensible error message.
 *
 * Ensures an integer index `m_index` is less than `m_size` and greater than or equal to 0.
 * If not, the application crashes.
 */
#define CRASH_IF_BAD_INDEX(m_index, m_size) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), "", false, true); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_BAD_INDEX_MSG` or `RETURN_VALUE_IF_BAD_INDEX_MSG`.
 * Only use this macro if there is no sensible fallback i.e. the error is unrecoverable.
 *
 * Ensures an integer index `m_index` is less than `m_size` and greater than or equal to 0.
 * If not, prints `m_msg` and the application crashes.
 */
#define CRASH_IF_BAD_INDEX_MSG(m_index, m_size, m_msg) \
	if (unlikely((m_index) < 0 || (m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg, false, true); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

// Unsigned integer index out of bounds error macros.

/**
 * Try using `RETURN_IF_BAD_UNSIGNED_INDEX_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures an unsigned integer index `m_index` is less than `m_size`.
 * If not, the current function returns.
 */
#define RETURN_IF_BAD_UNSIGNED_INDEX(m_index, m_size) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size)); \
		return; \
	} else \
		((void)0)

/**
 * Ensures an unsigned integer index `m_index` is less than `m_size`.
 * If not, prints `m_msg` and the current function returns.
 */
#define RETURN_IF_BAD_UNSIGNED_INDEX_MSG(m_index, m_size, m_msg) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg); \
		return; \
	} else \
		((void)0)

/**
 * Same as `RETURN_IF_BAD_UNSIGNED_INDEX_MSG` but also notifies the editor.
 */
#define RETURN_IF_BAD_UNSIGNED_INDEX_EDITOR_MSG(m_index, m_size, m_msg) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg, true); \
		return; \
	} else \
		((void)0)

/**
 * Try using `RETURN_VALUE_IF_BAD_UNSIGNED_INDEX_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures an unsigned integer index `m_index` is less than `m_size`.
 * If not, the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(m_index, m_size, m_retval) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size)); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Ensures an unsigned integer index `m_index` is less than `m_size`.
 * If not, prints `m_msg` and the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF_BAD_UNSIGNED_INDEX_MSG(m_index, m_size, m_retval, m_msg) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Same as `RETURN_VALUE_IF_BAD_UNSIGNED_INDEX_MSG` but also notifies the editor.
 */
#define RETURN_VALUE_IF_BAD_UNSIGNED_INDEX_EDITOR_MSG(m_index, m_size, m_retval, m_msg) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg, true); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_BAD_UNSIGNED_INDEX_MSG` or `RETURN_VALUE_IF_BAD_UNSIGNED_INDEX_MSG`.
 * Only use this macro if there is no sensible fallback i.e. the error is unrecoverable, and
 * there is no sensible error message.
 *
 * Ensures an unsigned integer index `m_index` is less than `m_size`.
 * If not, the application crashes.
 */
#define CRASH_IF_BAD_UNSIGNED_INDEX(m_index, m_size) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), "", false, true); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_BAD_UNSIGNED_INDEX_MSG` or `RETURN_VALUE_IF_BAD_UNSIGNED_INDEX_MSG`.
 * Only use this macro if there is no sensible fallback i.e. the error is unrecoverable.
 *
 * Ensures an unsigned integer index `m_index` is less than `m_size`.
 * If not, prints `m_msg` and the application crashes.
 */
#define CRASH_IF_BAD_UNSIGNED_INDEX_MSG(m_index, m_size, m_msg) \
	if (unlikely((m_index) >= (m_size))) { \
		_err_print_index_error(FUNCTION_STR, __FILE__, __LINE__, m_index, m_size, _STR(m_index), _STR(m_size), m_msg, false, true); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

// Null reference error macros.

/**
 * Try using `RETURN_IF_NULL_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures a pointer `m_param` is not null.
 * If it is null, the current function returns.
 */
#define RETURN_IF_NULL(m_param) \
	if (unlikely(m_param == nullptr)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"" _STR(m_param) "\" is null."); \
		return; \
	} else \
		((void)0)

/**
 * Ensures a pointer `m_param` is not null.
 * If it is null, prints `m_msg` and the current function returns.
 */
#define RETURN_IF_NULL_MSG(m_param, m_msg) \
	if (unlikely(m_param == nullptr)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"" _STR(m_param) "\" is null.", m_msg); \
		return; \
	} else \
		((void)0)

/**
 * Same as `RETURN_IF_NULL_MSG` but also notifies the editor.
 */
#define RETURN_IF_NULL_EDITOR_MSG(m_param, m_msg) \
	if (unlikely(m_param == nullptr)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"" _STR(m_param) "\" is null.", m_msg, true); \
		return; \
	} else \
		((void)0)

/**
 * Try using `RETURN_VALUE_IF_NULL_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures a pointer `m_param` is not null.
 * If it is null, the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF_NULL(m_param, m_retval) \
	if (unlikely(m_param == nullptr)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"" _STR(m_param) "\" is null."); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Ensures a pointer `m_param` is not null.
 * If it is null, prints `m_msg` and the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF_NULL_MSG(m_param, m_retval, m_msg) \
	if (unlikely(m_param == nullptr)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"" _STR(m_param) "\" is null.", m_msg); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Same as `RETURN_VALUE_IF_NULL_MSG` but also notifies the editor.
 */
#define RETURN_VALUE_IF_NULL_EDITOR_MSG(m_param, m_retval, m_msg) \
	if (unlikely(m_param == nullptr)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Parameter \"" _STR(m_param) "\" is null.", m_msg, true); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_MSG`.
 * Only use this macro if there is no sensible error message.
 * If checking for null use RETURN_IF_NULL_MSG instead.
 * If checking index bounds use RETURN_IF_BAD_INDEX_MSG instead.
 *
 * Ensures `m_cond` is false.
 * If `m_cond` is true, the current function returns.
 */
#define RETURN_IF(m_cond) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true."); \
		return; \
	} else \
		((void)0)

/**
 * Ensures `m_cond` is false.
 * If `m_cond` is true, prints `m_msg` and the current function returns.
 *
 * If checking for null use RETURN_IF_NULL_MSG instead.
 * If checking index bounds use RETURN_IF_BAD_INDEX_MSG instead.
 */
#define RETURN_IF_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true.", m_msg); \
		return; \
	} else \
		((void)0)

/**
 * Same as `RETURN_IF_MSG` but also notifies the editor.
 */
#define RETURN_IF_EDITOR_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true.", m_msg, true); \
		return; \
	} else \
		((void)0)

/**
 * Try using `RETURN_VALUE_IF_MSG`.
 * Only use this macro if there is no sensible error message.
 * If checking for null use RETURN_VALUE_IF_NULL_MSG instead.
 * If checking index bounds use RETURN_VALUE_IF_BAD_INDEX_MSG instead.
 *
 * Ensures `m_cond` is false.
 * If `m_cond` is true, the current function returns `m_retval`.
 */
#define RETURN_VALUE_IF(m_cond, m_retval) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Returning: " _STR(m_retval)); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Ensures `m_cond` is false.
 * If `m_cond` is true, prints `m_msg` and the current function returns `m_retval`.
 *
 * If checking for null use RETURN_VALUE_IF_NULL_MSG instead.
 * If checking index bounds use RETURN_VALUE_IF_BAD_INDEX_MSG instead.
 */
#define RETURN_VALUE_IF_MSG(m_cond, m_retval, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Returning: " _STR(m_retval), m_msg); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Same as `RETURN_VALUE_IF_MSG` but also notifies the editor.
 */
#define RETURN_VALUE_IF_EDITOR_MSG(m_cond, m_retval, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Returning: " _STR(m_retval), m_msg, true); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Try using `CONTINUE_IF_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures `m_cond` is false.
 * If `m_cond` is true, the current loop continues.
 */
#define CONTINUE_IF(m_cond) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Continuing."); \
		continue; \
	} else \
		((void)0)

/**
 * Ensures `m_cond` is false.
 * If `m_cond` is true, prints `m_msg` and the current loop continues.
 */
#define CONTINUE_IF_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Continuing.", m_msg); \
		continue; \
	} else \
		((void)0)

/**
 * Same as `CONTINUE_IF_MSG` but also notifies the editor.
 */
#define CONTINUE_IF_EDITOR_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Continuing.", m_msg, true); \
		continue; \
	} else \
		((void)0)

/**
 * Try using `BREAK_IF_MSG`.
 * Only use this macro if there is no sensible error message.
 *
 * Ensures `m_cond` is false.
 * If `m_cond` is true, the current loop breaks.
 */
#define BREAK_IF(m_cond) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Breaking."); \
		break; \
	} else \
		((void)0)

/**
 * Ensures `m_cond` is false.
 * If `m_cond` is true, prints `m_msg` and the current loop breaks.
 */
#define BREAK_IF_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Breaking.", m_msg); \
		break; \
	} else \
		((void)0)

/**
 * Same as `BREAK_IF_MSG` but also notifies the editor.
 */
#define BREAK_IF_EDITOR_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Condition \"" _STR(m_cond) "\" is true. Breaking.", m_msg, true); \
		break; \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_MSG` or `RETURN_VALUE_IF_MSG`.
 * Only use this macro if there is no sensible fallback i.e. the error is unrecoverable, and
 * there is no sensible error message.
 *
 * Ensures `m_cond` is false.
 * If `m_cond` is true, the application crashes.
 */
#define CRASH_IF(m_cond) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "FATAL: Condition \"" _STR(m_cond) "\" is true."); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_MSG` or `RETURN_VALUE_IF_MSG`.
 * Only use this macro if there is no sensible fallback i.e. the error is unrecoverable.
 *
 * Ensures `m_cond` is false.
 * If `m_cond` is true, prints `m_msg` and the application crashes.
 */
#define CRASH_IF_MSG(m_cond, m_msg) \
	if (unlikely(m_cond)) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "FATAL: Condition \"" _STR(m_cond) "\" is true.", m_msg); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

// Generic error macros.

/**
 * Try using `RETURN_IF_MSG` or `RETURN_AFTER_ERROR_MSG`.
 * Only use this macro if more complex error detection or recovery is required, and
 * there is no sensible error message.
 *
 * The current function returns.
 */
#define RETURN_AFTER_ERROR() \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed."); \
		return; \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_MSG`.
 * Only use this macro if more complex error detection or recovery is required.
 *
 * Prints `m_msg`, and the current function returns.
 */
#define RETURN_AFTER_ERROR_MSG(m_msg) \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed.", m_msg); \
		return; \
	} else \
		((void)0)

/**
 * Same as `RETURN_AFTER_ERROR_MSG` but also notifies the editor.
 */
#define RETURN_AFTER_ERROR_EDITOR_MSG(m_msg) \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed.", m_msg, true); \
		return; \
	} else \
		((void)0)

/**
 * Try using `RETURN_VALUE_IF_MSG` or `RETURN_VALUE_AFTER_ERROR_MSG`.
 * Only use this macro if more complex error detection or recovery is required, and
 * there is no sensible error message.
 *
 * The current function returns `m_retval`.
 */
#define RETURN_VALUE_AFTER_ERROR(m_retval) \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: " _STR(m_retval)); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Try using `RETURN_VALUE_IF_MSG`.
 * Only use this macro if more complex error detection or recovery is required.
 *
 * Prints `m_msg`, and the current function returns `m_retval`.
 */
#define RETURN_VALUE_AFTER_ERROR_MSG(m_retval, m_msg) \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: " _STR(m_retval), m_msg); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Same as `RETURN_VALUE_AFTER_ERROR_MSG` but also notifies the editor.
 */
#define RETURN_VALUE_AFTER_ERROR_EDITOR_MSG(m_retval, m_msg) \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Method/function failed. Returning: " _STR(m_retval), m_msg, true); \
		return m_retval; \
	} else \
		((void)0)

/**
 * Try using `RETURN_IF_MSG`, `RETURN_VALUE_IF_MSG`, `CONTINUE_IF_MSG` or `BREAK_IF_MSG`.
 * Only use this macro at the start of a function that has not been implemented yet, or
 * if more complex error detection or recovery is required.
 *
 * Prints `m_msg`.
 */
#define PRINT_ERROR(m_msg) \
	_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg)

/**
 * Same as `PRINT_ERROR` but also notifies the editor.
 */
#define PRINT_EDITOR_ERROR(m_msg) \
	_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg, true)

/**
 * Prints `m_msg` once during the application lifetime.
 */
#define PRINT_ERROR_ONCE(m_msg) \
	if (true) { \
		static bool warning_shown = false; \
		if (unlikely(!warning_shown)) { \
			warning_shown = true; \
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg); \
		} \
	} else \
		((void)0)

/**
 * Same as `PRINT_ERROR_ONCE` but also notifies the editor.
 */
#define PRINT_EDITOR_ERROR_ONCE(m_msg) \
	if (true) { \
		static bool warning_shown = false; \
		if (unlikely(!warning_shown)) { \
			warning_shown = true; \
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg, true); \
		} \
	} else \
		((void)0)

// Print warning message macros.

/**
 * Prints `m_msg`.
 */
#define PRINT_WARNING(m_msg) \
	_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg, false, ERR_HANDLER_WARNING)

/**
 * Same as `PRINT_WARNING` but also notifies the editor.
 */
#define PRINT_EDITOR_WARNING(m_msg) \
	_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg, true, ERR_HANDLER_WARNING)

/**
 * Prints `m_msg` once during the application lifetime.
 */
#define PRINT_WARNING_ONCE(m_msg) \
	if (true) { \
		static bool warning_shown = false; \
		if (unlikely(!warning_shown)) { \
			warning_shown = true; \
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg, false, ERR_HANDLER_WARNING); \
		} \
	} else \
		((void)0)

/**
 * Same as `PRINT_WARNING_ONCE` but also notifies the editor.
 */
#define PRINT_EDITOR_WARNING_ONCE(m_msg) \
	if (true) { \
		static bool warning_shown = false; \
		if (unlikely(!warning_shown)) { \
			warning_shown = true; \
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, m_msg, true, ERR_HANDLER_WARNING); \
		} \
	} else \
		((void)0)

/**
 * Warns about `m_msg` only when verbose mode is enabled.
 */
#define PRINT_WARNING_VERBOSE(m_msg) \
	{ \
		if (is_print_verbose_enabled()) { \
			PRINT_WARNING(m_msg); \
		} \
	}

/**
 * Do not use.
 * If the application should never reach this point use CRASH_ALWAYS_MSG(m_msg) to explain why.
 *
 * The application crashes.
 */
#define CRASH_ALWAYS() \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "FATAL: Method/function failed."); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

/**
 * Only use if the application should never reach this point.
 *
 * Prints `m_msg`, and then the application crashes.
 */
#define CRASH_ALWAYS_MSG(m_msg) \
	if (true) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "FATAL: Method/function failed.", m_msg); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)

/**
 * Note: IN MOST CASES YOU SHOULD NOT USE THIS MACRO.
 * Do not use unless you understand the trade-offs.
 *
 * DEV macros will be compiled out in releases, they are wrapped in DEV_ENABLED.
 *
 * Prefer WARNINGS / RETURN_AFTER_ERROR macros (which fail without crashing) - RETURN_AFTER_ERROR should be used in most cases.
 * Then CRASH_ALWAYS_MSG macros (on rare occasions where error cannot be recovered).
 *
 * ASSERT_IN_DEV_BUILD should generally only be used when both of the following conditions are met:
 * 1) Bottleneck code where a check in release would be too expensive.
 * 2) Situations where the check would fail obviously and straight away during the maintenance of the code
 *    (i.e. strict conditions that should be true no matter what)
 *    and that can't fail for other contributors once the code is finished and merged.
 */
#ifdef DEV_ENABLED
#define ASSERT_IN_DEV_BUILD(m_cond) \
	if (unlikely(!(m_cond))) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "FATAL: DEV_ASSERT failed  \"" _STR(m_cond) "\" is false."); \
		_err_flush_stdout(); \
		GENERATE_TRAP(); \
	} else \
		((void)0)
#else
#define ASSERT_IN_DEV_BUILD(m_cond)
#endif

#ifdef DEV_ENABLED
#define CHECK_ONCE_IN_DEV_BUILD(m_cond) \
	if (true) { \
		static bool first_print = true; \
		if (first_print && unlikely(!(m_cond))) { \
			_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "DEV_CHECK_ONCE failed  \"" _STR(m_cond) "\" is false."); \
			first_print = false; \
		} \
	} else \
		((void)0)
#else
#define CHECK_ONCE_IN_DEV_BUILD(m_cond)
#endif

/**
 * Physics Interpolation warnings.
 * These are spam protection warnings.
 */
#define PHYSICS_INTERPOLATION_NODE_WARNING(m_object_id, m_string) \
	_physics_interpolation_warning(FUNCTION_STR, __FILE__, __LINE__, m_object_id, m_string)

#define PHYSICS_INTERPOLATION_WARNING(m_string) \
	_physics_interpolation_warning(FUNCTION_STR, __FILE__, __LINE__, ObjectID((uint64_t)UINT64_MAX), m_string)

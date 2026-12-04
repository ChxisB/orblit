/**************************************************************************/
/*  script_debugger.h                                                     */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/object/script_language.h"
#include "core/string/string_name.h"

class ScriptDebugger {
	typedef ScriptLanguage::StackInfo StackInfo;

	bool skip_breakpoints = false;
	bool ignore_error_breaks = false;

	HashMap<int, HashSet<StringName>> breakpoints;

	static inline thread_local int lines_left = -1;
	static inline thread_local int depth = -1;
	static inline thread_local ScriptLanguage *break_lang = nullptr;
	static thread_local Vector<StackInfo> error_stack_info;

public:
	void set_lines_left(int in_left_arg);
	_ALWAYS_INLINE_ int get_lines_left() const {
		return lines_left;
	}

	void set_depth(int in_depth);
	_ALWAYS_INLINE_ int get_depth() const {
		return depth;
	}

	String breakpoint_find_source(const String &in_source) const;
	void set_break_language(ScriptLanguage *in_lang) { break_lang = in_lang; }
	ScriptLanguage *get_break_language() { return break_lang; }
	void set_skip_breakpoints(bool in_skip_breakpoints);
	bool is_skipping_breakpoints();
	void set_ignore_error_breaks(bool in_ignore);
	bool is_ignoring_error_breaks();
	void insert_breakpoint(int in_line, const StringName &in_source);
	void remove_breakpoint(int in_line, const StringName &in_source);
	_ALWAYS_INLINE_ bool is_breakpoint(int in_line, const StringName &in_source) const {
		if (likely(!breakpoints.has(in_line))) {
			return false;
		}
		return breakpoints[in_line].has(in_source);
	}
	void clear_breakpoints();
	const HashMap<int, HashSet<StringName>> &get_breakpoints() const { return breakpoints; }

	void debug(ScriptLanguage *in_lang, bool in_can_continue = true, bool in_is_error_breakpoint = false);
	ScriptLanguage *get_break_language() const;

	void send_error(const String &in_func_arg, const String &in_file, int in_line, const String &in_err, const String &in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg, const Vector<StackInfo> &in_stack_info);
	Vector<StackInfo> get_error_stack_info() const;
};

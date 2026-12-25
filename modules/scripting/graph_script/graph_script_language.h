/**************************************************************************/
/*  graph_script_language.h                                               */

#pragma once

#include "core/object/script_language.h"
#ifdef TOOLS_ENABLED
#include "core/object/editor_language.h"
#endif

// The language of graph scripts. It reads no source text, so most of the editor and debugger
// hooks answer with nothing.
class GraphScriptLanguage final : public ScriptLanguage {
	static GraphScriptLanguage *singleton;

	String last_error;
#ifdef TOOLS_ENABLED
	EditorLanguage editor_language;

	void _on_settings_changed();
#endif

public:
	static GraphScriptLanguage *get_singleton() { return singleton; }

	GraphScriptLanguage();
	~GraphScriptLanguage();

	// Keeps the text for debug_get_error and prints it.
	void report_error(const String &in_text);
	// Keeps the text for debug_get_error without printing it. A stop at a breakpoint is no error.
	void set_break_reason(const String &in_reason) { last_error = in_reason; }

	virtual String get_name() const override { return "GraphScript"; }
	virtual void init() override {}
	virtual String get_type() const override { return "GraphScript"; }
	virtual String get_extension() const override { return "ograph"; }
	virtual void finish() override {}

#ifdef TOOLS_ENABLED
	virtual EditorLanguage *get_editor_language() override { return &editor_language; }
#endif

	virtual Vector<String> get_reserved_words() const override { return Vector<String>(); }
	virtual bool is_control_flow_keyword(const String &in_string_arg) const override { return false; }
	virtual Vector<String> get_comment_delimiters() const override { return Vector<String>(); }
	virtual Vector<String> get_doc_comment_delimiters() const override { return Vector<String>(); }
	virtual Vector<String> get_string_delimiters() const override { return Vector<String>(); }
	virtual bool supports_builtin_mode() const override { return true; }
	virtual bool supports_documentation() const override { return true; }
	virtual bool is_using_templates() override { return true; }
	virtual Vector<ScriptTemplate> get_built_in_templates(const StringName &in_object) override;
	virtual Ref<Script> make_template(const String &in_template, const String &in_class_name, const String &in_base_class_name) const override;
	virtual bool can_make_function() const override { return false; }
	virtual String make_function(const String &in_class, const String &in_name_arg, const PackedStringArray &in_args) const override { return String(); }
	virtual void add_global_constant(const StringName &in_variable, const Variant &in_value) override {}

	virtual String debug_get_error() const override { return last_error; }
	virtual int debug_get_stack_level_count() const override;
	virtual int debug_get_stack_level_line(int in_level) const override;
	virtual String debug_get_stack_level_function(int in_level) const override;
	virtual String debug_get_stack_level_source(int in_level) const override;
	virtual Vector<StackInfo> debug_get_current_stack_info() override;
	virtual void debug_get_stack_level_locals(int in_level, List<String> *out_locals, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) override;
	virtual void debug_get_stack_level_members(int in_level, List<String> *out_members, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) override;
	virtual ScriptInstance *debug_get_stack_level_instance(int in_level) override;
	virtual void debug_get_globals(List<String> *out_globals, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) override {}
	virtual String debug_parse_stack_level_expression(int in_level, const String &in_expression, int in_max_subitems = -1, int in_max_depth = -1) override { return String(); }

	virtual void reload_all_scripts() override {}
	virtual void reload_scripts(const Array &in_scripts) override;
	virtual void reload_tool_script(const Ref<Script> &in_script) override;

	virtual void get_public_functions(List<MethodInfo> *out_functions) const override {}
	virtual void get_public_constants(List<Pair<String, Variant>> *out_constants) const override {}
	virtual void get_public_annotations(List<MethodInfo> *out_annotations) const override {}

	virtual void profiling_start() override {}
	virtual void profiling_stop() override {}
	virtual void profiling_set_save_native_calls(bool in_enable) override {}
	virtual int profiling_get_accumulated_data(ProfilingInfo *out_info_arr, int in_info_max) override { return 0; }
	virtual int profiling_get_frame_data(ProfilingInfo *out_info_arr, int in_info_max) override { return 0; }
};

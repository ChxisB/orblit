/**************************************************************************/
/*  graph_script.h                                                        */

#pragma once

#include "graph_compiled.h"
#include "graph_function.h"

#include "core/containers/hash_set.h"
#include "core/object/script_language.h"

struct GraphVariable {
	StringName name;
	Variant::Type type = Variant::NIL;
	Variant default_value;
	bool exported = false;
	PropertyHint hint = PROPERTY_HINT_NONE;
	String hint_string;
	// The inspector groups exported variables of one category under a heading.
	String category;
	String description;
};

class GraphScriptInstance;

// A script made of functions, each a graph of steps. Every change goes through a method
// here and returns an Error. A failed change leaves the script as it was.
class GraphScript : public Script {
	ORBLIT_CLASS(GraphScript, Script);
	OBJ_SAVE_TYPE(GraphScript);

	Vector<GraphFunction> functions;
	Vector<GraphVariable> variables;
	Vector<GraphSignal> signals;
	// One per function, rebuilt by every change.
	Vector<GraphCompiledFunction> compiled;
	// The first compile error, or empty.
	String error;
	// Empty means the script goes on any object.
	StringName base_type;
	// Every live instance, so a change to the variables reaches them.
	HashSet<GraphScriptInstance *> instances;
#ifdef TOOLS_ENABLED
	HashSet<PlaceHolderScriptInstance *> placeholders;
#endif

	int _find_function_index(const String &in_name_arg) const;
	int _find_variable_index(const StringName &in_name_arg) const;
	int _find_signal_index(const StringName &in_name_arg) const;
	// shortcut: every change recompiles every function. Compile only the changed one when a
	// script grows large enough for editing to lag.
	void _compile();
	Error _commit(Error in_error_arg);
	void _update_instances();
#ifdef TOOLS_ENABLED
	void _update_placeholder(PlaceHolderScriptInstance *in_placeholder) const;
#endif

	template <typename Edit>
	Error _edit_function(const String &in_function, Edit in_edit) {
		const int index = _find_function_index(in_function);
		if (index < 0) {
			return ERR_DOES_NOT_EXIST;
		}
		return _commit(in_edit(functions.write[index]));
	}

protected:
	static void register_members();

public:
	const GraphFunction *get_function(const String &in_name_arg) const;
	const GraphVariable *get_variable(const StringName &in_name_arg) const;
	int get_valid_step_id(const String &in_function) const;
	// Null when the script has no function of that name.
	const GraphCompiledFunction *get_compiled(const StringName &in_function) const;
	const Vector<GraphCompiledFunction> &get_compiled_functions() const { return compiled; }
	const Vector<GraphVariable> &get_declared_variables() const { return variables; }
	const Vector<GraphSignal> &get_declared_signals() const { return signals; }
	const Vector<GraphFunction> &get_declared_functions() const { return functions; }
	// The instance list is kept by the instances themselves.
	void add_instance(GraphScriptInstance *in_instance) { instances.insert(in_instance); }
	void remove_instance(GraphScriptInstance *in_instance) { instances.erase(in_instance); }
	String get_error() const { return error; }

	Error add_function(const String &in_name_arg);
	Error remove_function(const String &in_name_arg);
	Error add_step(const String &in_function, int in_id_arg, const String &in_kind);
	Error remove_step(const String &in_function, int in_id_arg);
	Error move_step(const String &in_function, int in_id_arg, float in_x_arg, float in_y_arg);
	// The value is Variant text, because the editor bridge marshals strings and not variants.
	Error set_step_parameter(const String &in_function, int in_id_arg, const String &in_parameter, const String &in_value_text);
	Error set_step_pins(const String &in_function, int in_id_arg, int in_count);
	// Five parameters, because the editor bridge cannot marshal a struct.
	Error connect_steps(const String &in_function, int in_from_step, int in_from_port, int in_to_step, int in_to_port);
	// Five parameters, because the editor bridge cannot marshal a struct.
	Error disconnect_steps(const String &in_function, int in_from_step, int in_from_port, int in_to_step, int in_to_port);

	// The frame is the text of a dictionary, which JSON also is, because the editor bridge marshals strings.
	// A frame with the same id is replaced.
	Error set_frame(const String &in_function, const String &in_frame_text);
	Error remove_frame(const String &in_function, int in_id_arg);

	// A rename writes the new name into every step that names the old one, in one change. A
	// function, variable or signal that has the new name already is an error.
	Error rename_function(const String &in_name_arg, const String &in_new_name);
	Error rename_variable(const String &in_name_arg, const String &in_new_name);
	Error rename_signal(const String &in_name_arg, const String &in_new_name);

	Error add_variable(const String &in_name_arg, int in_type_arg);
	Error remove_variable(const String &in_name_arg);
	// A default that is not of the new type goes back to the default of that type.
	Error set_variable_type(const String &in_name_arg, int in_type_arg);
	Error set_variable_default(const String &in_name_arg, const String &in_value_text);
	Error set_variable_exported(const String &in_name_arg, bool in_exported);
	// The hint is a PropertyHint number, because the editor bridge marshals numbers and strings.
	Error set_variable_hint(const String &in_name_arg, int in_hint, const String &in_hint_string);
	Error set_variable_info(const String &in_name_arg, const String &in_category, const String &in_description);
	Error add_signal(const String &in_name_arg);
	Error remove_signal(const String &in_name_arg);
	// The text is a list of {name, type} entries, as Variant text.
	Error set_signal_arguments(const String &in_name_arg, const String &in_arguments_text);

	// The three lists below are what a file stores.
	void set_functions(const Array &in_functions);
	Array get_functions() const;
	void set_variables(const Array &in_variables);
	Array get_variables() const;
	void set_signals(const Array &in_signals);
	Array get_signals() const;
	// An empty name lets the script go on any object. A name that is not a class is refused.
	void set_base_type(const StringName &in_base_type);
	StringName get_base_type() const { return base_type; }

	// The whole script as Variant text, which restore_snapshot takes back. An editor keeps one per
	// edit to undo with. A restore replaces everything and raises changed once. Text that is not a
	// snapshot is refused and changes nothing.
	String get_snapshot() const;
	Error restore_snapshot(const String &in_snapshot_text);

	// The steps with these ids, the wires between them and the variables, signals and functions they
	// name, as Variant text. The ids are the text of a list of numbers. The text is empty when no
	// step copies. The entry step does not, because a function has one.
	String get_payload(const String &in_function, const String &in_ids_text) const;
	// Adds the steps of a payload to the function with the upper left one at (in_x_arg, in_y_arg), and declares
	// what they name that the script lacks, all in one change. The result is JSON text with the keys
	// "error", "conflicts" (a kind and a name each) and "steps" (the new ids). A variable or signal
	// of the same name with another type is a conflict, and the call changes nothing until the
	// choice is "reuse" (use the one there) or "keep_both" (declare it again under a new name).
	String paste_payload(const String &in_function, const String &in_payload_text, float in_x_arg, float in_y_arg, const String &in_conflict);

	// One entry per warning: kind, function, step, name and text. Answers only, changes nothing.
	Array get_warnings() const;

	// The whole script as JSON text for an editor to draw. See graph_document.h.
	String get_document() const;
	// The steps a palette offers, as JSON text. The side is "", "input" or "output", the side of
	// the port a wire is dragged from, and the sort is "flow" or "data". The type is the type a
	// dragged data wire carries. This asks about the engine and not about this script, and it sits
	// here because the editor bridge calls methods on an object.
	String find_steps(const String &in_text, const String &in_dragged_side, int in_type_arg, const String &in_sort) const;
	String find_overrides() const;
	// The names a step parameter may hold, such as the input actions of the project, sorted.
	PackedStringArray get_parameter_names(const String &in_function, int in_step_arg, const String &in_parameter) const;

	virtual void reload_from_file() override;
	virtual bool can_instantiate() const override;
	virtual Ref<Script> get_base_script() const override;
	virtual StringName get_global_name() const override;
	virtual bool inherits_script(const Ref<Script> &in_script) const override;
	virtual StringName get_instance_base_type() const override;
	virtual ScriptInstance *instance_create(Object *in_this) override;
#ifdef TOOLS_ENABLED
	virtual PlaceHolderScriptInstance *placeholder_instance_create(Object *in_this) override;
	virtual void update_exports() override;
#endif
	virtual bool has_source_code() const override;
	virtual String get_source_code() const override;
	virtual void set_source_code(const String &in_code_arg) override;
	virtual Error reload(bool in_keep_state = false) override;

#ifdef TOOLS_ENABLED
	virtual void _placeholder_erased(PlaceHolderScriptInstance *in_placeholder) override;
	virtual StringName get_doc_class_name() const override;
	virtual Vector<DocData::ClassDoc> get_documentation() const override;
	virtual String get_class_icon_path() const override;
#endif // TOOLS_ENABLED

	virtual bool has_method(const StringName &in_method) const override;
	virtual MethodInfo get_method_info(const StringName &in_method) const override;
	virtual bool is_tool() const override;
	virtual bool is_script_valid() const override;
	virtual bool is_abstract() const override;
	virtual ScriptLanguage *get_language() const override;
	virtual bool has_script_signal(const StringName &in_signal) const override;
	virtual void get_script_signal_list(List<MethodInfo> *out_signals) const override;
	virtual bool get_property_default_value(const StringName &in_property, Variant &out_value_arg) const override;
	virtual void get_script_method_list(List<MethodInfo> *out_list) const override;
	virtual void get_script_property_list(List<PropertyInfo> *out_list) const override;
	virtual const Variant get_rpc_config() const override;
};

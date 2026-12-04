/**************************************************************************/
/*  script_language_extension.h                                           */

#pragma once

#include "core/native_extension/ext_wrappers.gen.h"
#include "core/object/orblit_virtual.gen.h"
#include "core/object/script_language.h"
#include "core/variant/native_ptr.h"
#include "core/variant/typed_array.h"

#ifdef TOOLS_ENABLED
#include "core/object/editor_language.h"
#endif // TOOLS_ENABLED

class ScriptExtension : public Script {
	ORBLIT_CLASS(ScriptExtension, Script)

protected:
	EXBIND0R(bool, editor_can_reload_from_file)

	ORBLIT_VIRTUAL1(_placeholder_erased, NativeExtensionPtr<void>)
	virtual void _placeholder_erased(PlaceHolderScriptInstance *in_placeholder) override {
		ORBLIT_VIRTUAL_CALL(_placeholder_erased, in_placeholder);
	}

	static void register_members();

public:
	EXBIND0RC(bool, can_instantiate)
	EXBIND0RC(Ref<Script>, get_base_script)
	EXBIND0RC(StringName, get_global_name)
	EXBIND1RC(bool, inherits_script, const Ref<Script> &)
	EXBIND0RC(StringName, get_instance_base_type)

	ORBLIT_VIRTUAL1RC_REQUIRED(NativeExtensionPtr<void>, _instance_create, Object *)
	virtual ScriptInstance *instance_create(Object *in_this) override {
		NativeExtensionPtr<void> ret = nullptr;
		ORBLIT_VIRTUAL_CALL(_instance_create, in_this, ret);
		return reinterpret_cast<ScriptInstance *>(ret.operator void *());
	}
	ORBLIT_VIRTUAL1RC_REQUIRED(NativeExtensionPtr<void>, _placeholder_instance_create, Object *)
	PlaceHolderScriptInstance *placeholder_instance_create(Object *in_this) override {
		NativeExtensionPtr<void> ret = nullptr;
		ORBLIT_VIRTUAL_CALL(_placeholder_instance_create, in_this, ret);
		return reinterpret_cast<PlaceHolderScriptInstance *>(ret.operator void *());
	}

	EXBIND0RC(bool, has_source_code)
	EXBIND0RC(String, get_source_code)
	EXBIND1(set_source_code, const String &)
	EXBIND1R(Error, reload, bool)

	ORBLIT_VIRTUAL0RC_REQUIRED(StringName, _get_doc_class_name)
	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<Dictionary>, _get_documentation)
	ORBLIT_VIRTUAL0RC(String, _get_class_icon_path)
#ifdef TOOLS_ENABLED
	virtual StringName get_doc_class_name() const override {
		StringName ret;
		ORBLIT_VIRTUAL_CALL(_get_doc_class_name, ret);
		return ret;
	}

	virtual Vector<DocData::ClassDoc> get_documentation() const override {
		TypedArray<Dictionary> doc;
		ORBLIT_VIRTUAL_CALL(_get_documentation, doc);

		Vector<DocData::ClassDoc> class_doc;
		for (int i = 0; i < doc.size(); i++) {
			class_doc.append(DocData::ClassDoc::from_dict(doc[i]));
		}

		return class_doc;
	}

	virtual String get_class_icon_path() const override {
		String ret;
		ORBLIT_VIRTUAL_CALL(_get_class_icon_path, ret);
		return ret;
	}
#endif // TOOLS_ENABLED

	EXBIND1RC(bool, has_method, const StringName &)
	EXBIND1RC(bool, has_static_method, const StringName &)

	ORBLIT_VIRTUAL1RC(Variant, _get_script_method_argument_count, const StringName &)
	virtual int get_script_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const override {
		Variant ret;
		if (ORBLIT_VIRTUAL_CALL(_get_script_method_argument_count, in_method, ret) && ret.get_type() == Variant::INT) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return ret.operator int();
		}
		// Fallback to default.
		return Script::get_script_method_argument_count(in_method, out_is_valid);
	}

	ORBLIT_VIRTUAL1RC_REQUIRED(Dictionary, _get_method_info, const StringName &)
	virtual MethodInfo get_method_info(const StringName &in_method) const override {
		Dictionary mi;
		ORBLIT_VIRTUAL_CALL(_get_method_info, in_method, mi);
		return MethodInfo::from_dict(mi);
	}

	EXBIND0RC(bool, is_tool)

	// TODO: Rename to _is_script_valid in Orblit 5.
	ORBLIT_VIRTUAL0RC_REQUIRED(bool, _is_valid);
	virtual bool is_script_valid() const override {
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_is_valid, ret);
		return ret;
	}

	virtual bool is_abstract() const override {
		bool abst;
		return ORBLIT_VIRTUAL_CALL(_is_abstract, abst) && abst;
	}
	ORBLIT_VIRTUAL0RC(bool, _is_abstract)

	EXBIND0RC(ScriptLanguage *, get_language)
	EXBIND1RC(bool, has_script_signal, const StringName &)

	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<Dictionary>, _get_script_signal_list)

	virtual void get_script_signal_list(List<MethodInfo> *out_signals) const override {
		TypedArray<Dictionary> sl;
		ORBLIT_VIRTUAL_CALL(_get_script_signal_list, sl);
		for (int i = 0; i < sl.size(); i++) {
			out_signals->push_back(MethodInfo::from_dict(sl[i]));
		}
	}

	ORBLIT_VIRTUAL1RC_REQUIRED(bool, _has_property_default_value, const StringName &)
	ORBLIT_VIRTUAL1RC_REQUIRED(Variant, _get_property_default_value, const StringName &)

	virtual bool get_property_default_value(const StringName &in_property, Variant &out_value_arg) const override {
		bool has_dv = false;
		if (!ORBLIT_VIRTUAL_CALL(_has_property_default_value, in_property, has_dv) || !has_dv) {
			return false;
		}
		Variant ret;
		ORBLIT_VIRTUAL_CALL(_get_property_default_value, in_property, ret);
		out_value_arg = ret;
		return true;
	}

	EXBIND0(update_exports)

	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<Dictionary>, _get_script_method_list)

	virtual void get_script_method_list(List<MethodInfo> *out_methods) const override {
		TypedArray<Dictionary> sl;
		ORBLIT_VIRTUAL_CALL(_get_script_method_list, sl);
		for (int i = 0; i < sl.size(); i++) {
			out_methods->push_back(MethodInfo::from_dict(sl[i]));
		}
	}

	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<Dictionary>, _get_script_property_list)

	virtual void get_script_property_list(List<PropertyInfo> *out_propertys) const override {
		TypedArray<Dictionary> sl;
		ORBLIT_VIRTUAL_CALL(_get_script_property_list, sl);
		for (int i = 0; i < sl.size(); i++) {
			out_propertys->push_back(PropertyInfo::from_dict(sl[i]));
		}
	}

	EXBIND1RC(int, get_member_line, const StringName &)

	ORBLIT_VIRTUAL0RC_REQUIRED(Dictionary, _get_constants)

	virtual void get_constants(HashMap<StringName, Variant> *out_constants) override {
		Dictionary constants;
		ORBLIT_VIRTUAL_CALL(_get_constants, constants);
		for (const KeyValue<Variant, Variant> &kv : constants) {
			out_constants->insert(kv.key, kv.value);
		}
	}
	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<StringName>, _get_members)
	virtual void get_members(HashSet<StringName> *out_members) override {
		TypedArray<StringName> members;
		ORBLIT_VIRTUAL_CALL(_get_members, members);
		for (int i = 0; i < members.size(); i++) {
			out_members->insert(members[i]);
		}
	}

	EXBIND0RC(bool, is_placeholder_fallback_enabled)

	ORBLIT_VIRTUAL0RC_REQUIRED(Variant, _get_rpc_config)

	virtual const Variant get_rpc_config() const override {
		Variant ret;
		ORBLIT_VIRTUAL_CALL(_get_rpc_config, ret);
		return ret;
	}
};

typedef ScriptLanguage::ProfilingInfo ScriptLanguageExtensionProfilingInfo;

ORBLIT_VIRTUAL_NATIVE_PTR(ScriptLanguageExtensionProfilingInfo)

class ScriptLanguageExtension : public ScriptLanguage {
	ORBLIT_CLASS(ScriptLanguageExtension, ScriptLanguage)
protected:
	// See CodeEdit::CodeCompletionKind and EditorLanguage::CompletionKind.
	enum CodeCompletionKind {
		CODE_COMPLETION_KIND_CLASS,
		CODE_COMPLETION_KIND_FUNCTION,
		CODE_COMPLETION_KIND_SIGNAL,
		CODE_COMPLETION_KIND_VARIABLE,
		CODE_COMPLETION_KIND_MEMBER,
		CODE_COMPLETION_KIND_ENUM,
		CODE_COMPLETION_KIND_CONSTANT,
		CODE_COMPLETION_KIND_ENTITY_PATH,
		CODE_COMPLETION_KIND_FILE_PATH,
		CODE_COMPLETION_KIND_PLAIN_TEXT,
		CODE_COMPLETION_KIND_KEYWORD,
		CODE_COMPLETION_KIND_MAX
	};

	// See CodeEdit::CodeCompletionLocation and EditorLanguage::CompletionLocation.
	enum CodeCompletionLocation {
		LOCATION_LOCAL = 0,
		LOCATION_PARENT_MASK = 1 << 8,
		LOCATION_OTHER_USER_CODE = 1 << 9,
		LOCATION_OTHER = 1 << 10,
	};

	// See `EditorLanguage::LookupResult::Type`.
	enum LookupResultType {
		LOOKUP_RESULT_SCRIPT_LOCATION, // Use if none of the options below apply.
		LOOKUP_RESULT_CLASS,
		LOOKUP_RESULT_CLASS_CONSTANT,
		LOOKUP_RESULT_CLASS_PROPERTY,
		LOOKUP_RESULT_CLASS_METHOD,
		LOOKUP_RESULT_CLASS_SIGNAL,
		LOOKUP_RESULT_CLASS_ENUM,
		LOOKUP_RESULT_CLASS_ANNOTATION,
		LOOKUP_RESULT_LOCAL_CONSTANT,
		LOOKUP_RESULT_LOCAL_VARIABLE,
		LOOKUP_RESULT_MAX,
	};

	static void register_members();

public:
	EXBIND0RC(String, get_name)

	EXBIND0(init)
	EXBIND0RC(String, get_type)
	EXBIND0RC(String, get_extension)
	EXBIND0(finish)

	/* EDITOR FUNCTIONS */

#ifdef TOOLS_ENABLED
private:
	class EditorAdapter final : public EditorLanguage {
		ScriptLanguageExtension *script_language = nullptr;

	public:
		virtual Error complete_code(const String &in_code_arg, const String &in_path, Object *in_owner, List<EditorLanguage::CompletionOption> *out_options, bool &out_force, String &out_call_hint) override {
			return script_language->complete_code(in_code_arg, in_path, in_owner, out_options, out_force, out_call_hint);
		}

		virtual Error lookup_code(const String &in_code_arg, const String &in_symbol, const String &in_path, Object *in_owner, LookupResult &out_result) override {
			return script_language->lookup_code(in_code_arg, in_symbol, in_path, in_owner, out_result);
		}

		virtual int32_t find_function(const String &in_function, const String &in_code_arg) const override {
			return script_language->find_function(in_function, in_code_arg);
		}

		virtual void format_code(String &out_code_arg, uint32_t in_from_line, uint32_t in_to_line) const override {
			return script_language->auto_indent_code(out_code_arg, in_from_line, in_to_line);
		}

		virtual bool validate(const String &in_code_arg, const String &in_path, List<ScriptError> *out_errors, List<Warning> *out_warnings, List<String> *out_functions, HashSet<int> *out_safe_lines) const override {
			return script_language->validate(in_code_arg, in_path, out_functions, out_errors, out_warnings, out_safe_lines);
		}

		EditorAdapter(ScriptLanguageExtension *in_script_language) {
			script_language = in_script_language;
		}
	};
	EditorAdapter *editor_adapter;

public:
	virtual EditorLanguage *get_editor_language() override {
		return editor_adapter;
	}
#endif // TOOLS_ENABLED

	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_reserved_words)

	virtual Vector<String> get_reserved_words() const override {
		Vector<String> ret;
		ORBLIT_VIRTUAL_CALL(_get_reserved_words, ret);
		return ret;
	}
	EXBIND1RC(bool, is_control_flow_keyword, const String &)

	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_comment_delimiters)

	virtual Vector<String> get_comment_delimiters() const override {
		Vector<String> ret;
		ORBLIT_VIRTUAL_CALL(_get_comment_delimiters, ret);
		return ret;
	}

	ORBLIT_VIRTUAL0RC(Vector<String>, _get_doc_comment_delimiters)

	virtual Vector<String> get_doc_comment_delimiters() const override {
		Vector<String> ret;
		ORBLIT_VIRTUAL_CALL(_get_doc_comment_delimiters, ret);
		return ret;
	}

	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_string_delimiters)

	virtual Vector<String> get_string_delimiters() const override {
		Vector<String> ret;
		ORBLIT_VIRTUAL_CALL(_get_string_delimiters, ret);
		return ret;
	}

	EXBIND3RC(Ref<Script>, make_template, const String &, const String &, const String &)

	ORBLIT_VIRTUAL1RC_REQUIRED(TypedArray<Dictionary>, _get_built_in_templates, StringName)

	virtual Vector<ScriptTemplate> get_built_in_templates(const StringName &in_object) override {
		TypedArray<Dictionary> ret;
		ORBLIT_VIRTUAL_CALL(_get_built_in_templates, in_object, ret);
		Vector<ScriptTemplate> stret;
		for (int i = 0; i < ret.size(); i++) {
			Dictionary d = ret[i];
			ScriptTemplate st;
			CONTINUE_IF(!d.has("inherit"));
			st.inherit = d["inherit"];
			CONTINUE_IF(!d.has("name"));
			st.name = d["name"];
			CONTINUE_IF(!d.has("description"));
			st.description = d["description"];
			CONTINUE_IF(!d.has("content"));
			st.content = d["content"];
			CONTINUE_IF(!d.has("id"));
			st.id = d["id"];
			CONTINUE_IF(!d.has("origin"));
			st.origin = TemplateLocation(int(d["origin"]));
			stret.push_back(st);
		}
		return stret;
	}

	EXBIND0R(bool, is_using_templates)

	ORBLIT_VIRTUAL6RC_REQUIRED(Dictionary, _validate, const String &, const String &, bool, bool, bool, bool)

#ifdef TOOLS_ENABLED
	bool validate(const String &in_script, const String &in_path = "", List<String> *out_functions = nullptr, List<EditorLanguage::ScriptError> *out_errors = nullptr, List<EditorLanguage::Warning> *out_warnings = nullptr, HashSet<int> *out_safe_lines = nullptr) const {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_validate, in_script, in_path, out_functions != nullptr, out_errors != nullptr, out_warnings != nullptr, out_safe_lines != nullptr, ret);
		if (!ret.has("valid")) {
			return false;
		}
		if (out_functions != nullptr && ret.has("functions")) {
			Vector<String> functions = ret["functions"];
			for (int i = 0; i < functions.size(); i++) {
				out_functions->push_back(functions[i]);
			}
		}
		if (out_errors != nullptr && ret.has("errors")) {
			Array errors = ret["errors"];
			for (const Variant &error : errors) {
				Dictionary err = error;
				CONTINUE_IF(!err.has("line"));
				CONTINUE_IF(!err.has("column"));
				CONTINUE_IF(!err.has("message"));

				EditorLanguage::ScriptError serr;
				if (err.has("path")) {
					serr.path = err["path"];
				}
				serr.start_line = err["line"];
				serr.start_column = err["column"];
				serr.end_line = err["line"];
				serr.end_column = err["column"];
				serr.message = err["message"];

				out_errors->push_back(serr);
			}
		}
		if (out_warnings != nullptr && ret.has("warnings")) {
			RETURN_VALUE_IF(!ret.has("warnings"), false);
			Array warnings = ret["warnings"];
			for (const Variant &warning : warnings) {
				Dictionary warn = warning;
				CONTINUE_IF(!warn.has("start_line"));
				CONTINUE_IF(!warn.has("end_line"));
				CONTINUE_IF(!warn.has("string_code"));
				CONTINUE_IF(!warn.has("message"));

				EditorLanguage::Warning swarn;
				swarn.start_line = warn["start_line"];
				swarn.end_line = warn["end_line"];
				swarn.string_code = warn["string_code"];
				swarn.message = warn["message"];

				out_warnings->push_back(swarn);
			}
		}
		if (out_safe_lines != nullptr && ret.has("safe_lines")) {
			PackedInt32Array safe_lines = ret["safe_lines"];
			for (int i = 0; i < safe_lines.size(); i++) {
				out_safe_lines->insert(safe_lines[i]);
			}
		}
		return ret["valid"];
	}
#endif

	EXBIND1RC(String, validate_path, const String &)
	EXBIND0RC(bool, supports_builtin_mode)
	EXBIND0RC(bool, supports_documentation)
	EXBIND0RC(bool, can_inherit_from_file)

	ORBLIT_VIRTUAL2RC_REQUIRED(int, _find_function, const String &, const String &)
#ifdef TOOLS_ENABLED
	int32_t find_function(const String &in_function, const String &in_code_arg) {
		int32_t ret = -1;
		if (ORBLIT_VIRTUAL_CALL(_find_function, in_function, in_code_arg, ret)) {
			return ret;
		}
		return -1;
	}
#endif // TOOLS_ENABLED

	EXBIND3RC(String, make_function, const String &, const String &, const PackedStringArray &)
	EXBIND0RC(bool, can_make_function)
	EXBIND3R(Error, open_in_external_editor, const Ref<Script> &, int, int)
	EXBIND0R(bool, overrides_external_editor)

	ORBLIT_VIRTUAL0RC(ScriptNameCasing, _preferred_file_name_casing);

	virtual ScriptNameCasing preferred_file_name_casing() const override {
		ScriptNameCasing ret;
		if (ORBLIT_VIRTUAL_CALL(_preferred_file_name_casing, ret)) {
			return ret;
		}
		return ScriptNameCasing::SCRIPT_NAME_CASING_SNAKE_CASE;
	}

	ORBLIT_VIRTUAL3RC_REQUIRED(Dictionary, _complete_code, const String &, const String &, Object *)

#ifdef TOOLS_ENABLED
	Error complete_code(const String &in_code_arg, const String &in_path, Object *in_owner, List<EditorLanguage::CompletionOption> *out_options, bool &out_force, String &out_call_hint) {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_complete_code, in_code_arg, in_path, in_owner, ret);
		if (!ret.has("result")) {
			return ERR_UNAVAILABLE;
		}

		if (out_options != nullptr && ret.has("options")) {
			Array options = ret["options"];
			for (const Variant &var : options) {
				Dictionary op = var;
				EditorLanguage::CompletionOption option;
				CONTINUE_IF(!op.has("kind"));
				option.kind = EditorLanguage::CompletionKind(int(op["kind"]));
				CONTINUE_IF(!op.has("display"));
				option.display = op["display"];
				CONTINUE_IF(!op.has("insert_text"));
				option.insert_text = op["insert_text"];
				CONTINUE_IF(!op.has("default_value"));
				option.default_value = op["default_value"];
				CONTINUE_IF(!op.has("location"));
				option.location = op["location"];
				out_options->push_back(option);
			}
		}

		RETURN_VALUE_IF(!ret.has("force"), ERR_UNAVAILABLE);
		out_force = ret["force"];
		RETURN_VALUE_IF(!ret.has("call_hint"), ERR_UNAVAILABLE);
		out_call_hint = ret["call_hint"];
		RETURN_VALUE_IF(!ret.has("result"), ERR_UNAVAILABLE);
		Error result = Error(int(ret["result"]));

		return result;
	}
#endif // TOOLS_ENABLED

	ORBLIT_VIRTUAL4RC_REQUIRED(Dictionary, _lookup_code, const String &, const String &, const String &, Object *)

#ifdef TOOLS_ENABLED
	Error lookup_code(const String &in_code_arg, const String &in_symbol, const String &in_path, Object *in_owner, EditorLanguage::LookupResult &out_result) {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_lookup_code, in_code_arg, in_symbol, in_path, in_owner, ret);

		RETURN_VALUE_IF(!ret.has("result"), ERR_UNAVAILABLE);
		const Error result = Error(int(ret["result"]));

		RETURN_VALUE_IF(!ret.has("type"), ERR_UNAVAILABLE);
		int type = int(ret["type"]);
		RETURN_VALUE_IF_BAD_INDEX(type, LOOKUP_RESULT_MAX, ERR_UNAVAILABLE);
		out_result.type = EditorLanguage::LookupResult::Type(type);

		out_result.class_name = ret.get("class_name", "");
		out_result.class_member = ret.get("class_member", "");

		out_result.description = ret.get("description", "");
		out_result.is_experimental = ret.get("is_experimental", false);
		out_result.experimental_message = ret.get("experimental_message", "");

		out_result.doc_type = ret.get("doc_type", "");
		out_result.enumeration = ret.get("enumeration", "");
		out_result.is_bitfield = ret.get("is_bitfield", false);

		out_result.value = ret.get("value", "");

		out_result.script_path = ret.get("script_path", "");
		out_result.location = ret.get("location", -1);

		return result;
	}
#endif // TOOLS_ENABLED

	ORBLIT_VIRTUAL3RC_REQUIRED(String, _auto_indent_code, const String &, int, int)

#ifdef TOOLS_ENABLED
	void auto_indent_code(String &in_code_arg, int in_from_line, int in_to_line) const {
		String ret;
		ORBLIT_VIRTUAL_CALL(_auto_indent_code, in_code_arg, in_from_line, in_to_line, ret);
		in_code_arg = ret;
	}
#endif

	EXBIND2(add_global_constant, const StringName &, const Variant &)
	EXBIND2(add_named_global_constant, const StringName &, const Variant &)
	EXBIND1(remove_named_global_constant, const StringName &)

	/* MULTITHREAD FUNCTIONS */

	//some VMs need to be notified of thread creation/exiting to allocate a stack
	EXBIND0(thread_enter)
	EXBIND0(thread_exit)

	EXBIND0RC(String, debug_get_error)
	EXBIND0RC(int, debug_get_stack_level_count)
	EXBIND1RC(int, debug_get_stack_level_line, int)
	EXBIND1RC(String, debug_get_stack_level_function, int)
	EXBIND1RC(String, debug_get_stack_level_source, int)

	ORBLIT_VIRTUAL3R_REQUIRED(Dictionary, _debug_get_stack_level_locals, int, int, int)
	virtual void debug_get_stack_level_locals(int in_level, List<String> *in_locals, List<Variant> *in_values_arg, int in_max_subitems = -1, int in_max_depth = -1) override {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_debug_get_stack_level_locals, in_level, in_max_subitems, in_max_depth, ret);
		if (ret.is_empty()) {
			return;
		}
		if (in_locals != nullptr && ret.has("locals")) {
			PackedStringArray strings = ret["locals"];
			for (int i = 0; i < strings.size(); i++) {
				in_locals->push_back(strings[i]);
			}
		}
		if (in_values_arg != nullptr && ret.has("values")) {
			Array values = ret["values"];
			for (const Variant &value : values) {
				in_values_arg->push_back(value);
			}
		}
	}
	ORBLIT_VIRTUAL3R_REQUIRED(Dictionary, _debug_get_stack_level_members, int, int, int)
	virtual void debug_get_stack_level_members(int in_level, List<String> *out_members, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) override {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_debug_get_stack_level_members, in_level, in_max_subitems, in_max_depth, ret);
		if (ret.is_empty()) {
			return;
		}
		if (out_members != nullptr && ret.has("members")) {
			PackedStringArray strings = ret["members"];
			for (int i = 0; i < strings.size(); i++) {
				out_members->push_back(strings[i]);
			}
		}
		if (out_values != nullptr && ret.has("values")) {
			Array values = ret["values"];
			for (const Variant &value : values) {
				out_values->push_back(value);
			}
		}
	}
	ORBLIT_VIRTUAL1R_REQUIRED(NativeExtensionPtr<void>, _debug_get_stack_level_instance, int)

	virtual ScriptInstance *debug_get_stack_level_instance(int in_level) override {
		NativeExtensionPtr<void> ret = nullptr;
		ORBLIT_VIRTUAL_CALL(_debug_get_stack_level_instance, in_level, ret);
		return reinterpret_cast<ScriptInstance *>(ret.operator void *());
	}
	ORBLIT_VIRTUAL2R_REQUIRED(Dictionary, _debug_get_globals, int, int)
	virtual void debug_get_globals(List<String> *out_globals, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) override {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_debug_get_globals, in_max_subitems, in_max_depth, ret);
		if (ret.is_empty()) {
			return;
		}
		if (out_globals != nullptr && ret.has("globals")) {
			PackedStringArray strings = ret["globals"];
			for (int i = 0; i < strings.size(); i++) {
				out_globals->push_back(strings[i]);
			}
		}
		if (out_values != nullptr && ret.has("values")) {
			Array values = ret["values"];
			for (const Variant &value : values) {
				out_values->push_back(value);
			}
		}
	}

	EXBIND4R(String, debug_parse_stack_level_expression, int, const String &, int, int)

	ORBLIT_VIRTUAL0R_REQUIRED(TypedArray<Dictionary>, _debug_get_current_stack_info)
	virtual Vector<StackInfo> debug_get_current_stack_info() override {
		TypedArray<Dictionary> ret;
		ORBLIT_VIRTUAL_CALL(_debug_get_current_stack_info, ret);
		Vector<StackInfo> sret;
		for (const Variant &var : ret) {
			StackInfo si;
			Dictionary d = var;
			CONTINUE_IF(!d.has("file"));
			CONTINUE_IF(!d.has("func"));
			CONTINUE_IF(!d.has("line"));
			si.file = d["file"];
			si.func = d["func"];
			si.line = d["line"];
			sret.push_back(si);
		}
		return sret;
	}

	EXBIND0(reload_all_scripts)
	ORBLIT_VIRTUAL2_REQUIRED(_reload_scripts, const Array &, bool);
	virtual void reload_scripts(const Array &in_scripts) override {
		ORBLIT_VIRTUAL_CALL(_reload_scripts, in_scripts, true);
	}
	ORBLIT_VIRTUAL2_REQUIRED(_reload_tool_script, const Ref<Script> &, bool);
	virtual void reload_tool_script(const Ref<Script> &in_script) override {
		ORBLIT_VIRTUAL_CALL(_reload_tool_script, in_script, true);
	}
	/* LOADER FUNCTIONS */

	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<Dictionary>, _get_public_functions)
	virtual void get_public_functions(List<MethodInfo> *out_functions) const override {
		TypedArray<Dictionary> ret;
		ORBLIT_VIRTUAL_CALL(_get_public_functions, ret);
		for (const Variant &var : ret) {
			MethodInfo mi = MethodInfo::from_dict(var);
			out_functions->push_back(mi);
		}
	}
	ORBLIT_VIRTUAL0RC_REQUIRED(Dictionary, _get_public_constants)
	virtual void get_public_constants(List<Pair<String, Variant>> *out_constants) const override {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_get_public_constants, ret);
		for (int i = 0; i < ret.size(); i++) {
			Dictionary d = ret[i];
			CONTINUE_IF(!d.has("name"));
			CONTINUE_IF(!d.has("value"));
			out_constants->push_back(Pair<String, Variant>(d["name"], d["value"]));
		}
	}
	ORBLIT_VIRTUAL0RC_REQUIRED(TypedArray<Dictionary>, _get_public_annotations)
	virtual void get_public_annotations(List<MethodInfo> *out_annotations) const override {
		TypedArray<Dictionary> ret;
		ORBLIT_VIRTUAL_CALL(_get_public_annotations, ret);
		for (const Variant &var : ret) {
			MethodInfo mi = MethodInfo::from_dict(var);
			out_annotations->push_back(mi);
		}
	}

	EXBIND0(profiling_start)
	EXBIND0(profiling_stop)
	EXBIND1(profiling_set_save_native_calls, bool)

	ORBLIT_VIRTUAL2R_REQUIRED(int, _profiling_get_accumulated_data, NativeExtensionPtr<ScriptLanguageExtensionProfilingInfo>, int)

	virtual int profiling_get_accumulated_data(ProfilingInfo *out_info_arr, int in_info_max) override {
		int ret = 0;
		ORBLIT_VIRTUAL_CALL(_profiling_get_accumulated_data, out_info_arr, in_info_max, ret);
		return ret;
	}

	ORBLIT_VIRTUAL2R_REQUIRED(int, _profiling_get_frame_data, NativeExtensionPtr<ScriptLanguageExtensionProfilingInfo>, int)

	virtual int profiling_get_frame_data(ProfilingInfo *out_info_arr, int in_info_max) override {
		int ret = 0;
		ORBLIT_VIRTUAL_CALL(_profiling_get_frame_data, out_info_arr, in_info_max, ret);
		return ret;
	}

	EXBIND0(frame)

	EXBIND1RC(bool, handles_global_class_type, const String &)

	ORBLIT_VIRTUAL1RC_REQUIRED(Dictionary, _get_global_class_name, const String &)

	virtual String get_global_class_name(const String &in_path, String *out_base_type = nullptr, String *out_icon_path = nullptr, bool *out_is_abstract = nullptr, bool *out_is_tool = nullptr) const override {
		Dictionary ret;
		ORBLIT_VIRTUAL_CALL(_get_global_class_name, in_path, ret);
		if (!ret.has("name")) {
			return String();
		}
		if (out_base_type != nullptr && ret.has("base_type")) {
			*out_base_type = ret["base_type"];
		}
		if (out_icon_path != nullptr && ret.has("icon_path")) {
			*out_icon_path = ret["icon_path"];
		}
		if (out_is_abstract != nullptr && ret.has("is_abstract")) {
			*out_is_abstract = ret["is_abstract"];
		}
		if (out_is_tool != nullptr && ret.has("is_tool")) {
			*out_is_tool = ret["is_tool"];
		}
		return ret["name"];
	}

	ScriptLanguageExtension();
	virtual ~ScriptLanguageExtension();
};

DECLARE_VARIANT_ENUM(ScriptLanguageExtension::LookupResultType)
DECLARE_VARIANT_ENUM(ScriptLanguageExtension::CodeCompletionKind)
DECLARE_VARIANT_ENUM(ScriptLanguageExtension::CodeCompletionLocation)

class ScriptInstanceExtension : public ScriptInstance {
public:
	const NativeExtensionScriptInstanceInfo3 *native_info;

	NativeExtensionScriptInstanceDataPtr instance = nullptr;

	ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wignored-qualifiers") // There should not be warnings on explicit casts.

	virtual bool set(const StringName &in_name_arg, const Variant &in_value) override {
		if (native_info->set_func) {
			return native_info->set_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionConstVariantPtr)&in_value);
		}
		return false;
	}
	virtual bool get(const StringName &in_name_arg, Variant &out_ret) const override {
		if (native_info->get_func) {
			return native_info->get_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionVariantPtr)&out_ret);
		}
		return false;
	}
	virtual void get_property_list(List<PropertyInfo> *out_list) const override {
		if (native_info->get_property_list_func) {
			uint32_t pcount;
			const NativeExtensionPropertyInfo *pinfo = native_info->get_property_list_func(instance, &pcount);

#ifdef TOOLS_ENABLED
			if (pcount > 0) {
				if (native_info->get_class_category_func) {
					NativeExtensionPropertyInfo gdext_class_category;
					if (native_info->get_class_category_func(instance, &gdext_class_category)) {
						out_list->push_back(PropertyInfo(gdext_class_category));
					}
				} else {
					Script *script = get_script();
					if (script != nullptr) {
						out_list->push_back(script->get_class_category());
					}
				}
			}
#endif // TOOLS_ENABLED

			for (uint32_t i = 0; i < pcount; i++) {
				out_list->push_back(PropertyInfo(pinfo[i]));
			}
			if (native_info->free_property_list_func) {
				native_info->free_property_list_func(instance, pinfo, pcount);
			}
		}
	}
	virtual Variant::Type get_property_type(const StringName &in_name_arg, bool *out_is_valid = nullptr) const override {
		if (native_info->get_property_type_func) {
			NativeExtensionBool is_valid = 0;
			NativeExtensionVariantType type = native_info->get_property_type_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg, &is_valid);
			if (out_is_valid) {
				*out_is_valid = is_valid != 0;
			}
			return Variant::Type(type);
		}
		return Variant::NIL;
	}
	virtual void validate_property(PropertyInfo &in_property) const override {
		if (native_info->validate_property_func) {
			// NativeExtension uses a StringName rather than a String for property name.
			StringName prop_name = in_property.name;
			NativeExtensionPropertyInfo gdext_prop = {
				(NativeExtensionVariantType)in_property.type,
				&prop_name,
				&in_property.class_name,
				(uint32_t)in_property.hint,
				&in_property.hint_string,
				in_property.usage,
			};
			if (native_info->validate_property_func(instance, &gdext_prop)) {
				in_property.type = (Variant::Type)gdext_prop.type;
				in_property.name = *reinterpret_cast<StringName *>(gdext_prop.name);
				in_property.class_name = *reinterpret_cast<StringName *>(gdext_prop.class_name);
				in_property.hint = (PropertyHint)gdext_prop.hint;
				in_property.hint_string = *reinterpret_cast<String *>(gdext_prop.hint_string);
				in_property.usage = gdext_prop.usage;
			}
		}
	}

	virtual bool property_can_revert(const StringName &in_name_arg) const override {
		if (native_info->property_can_revert_func) {
			return native_info->property_can_revert_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg);
		}
		return false;
	}
	virtual bool property_get_revert(const StringName &in_name_arg, Variant &out_ret) const override {
		if (native_info->property_get_revert_func) {
			return native_info->property_get_revert_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionVariantPtr)&out_ret);
		}
		return false;
	}

	virtual Object *get_owner() override {
		if (native_info->get_owner_func) {
			return (Object *)native_info->get_owner_func(instance);
		}
		return nullptr;
	}
	static void _add_property_with_state(NativeExtensionConstStringNamePtr in_name_arg, NativeExtensionConstVariantPtr in_value, void *in_userdata) {
		List<Pair<StringName, Variant>> *state = (List<Pair<StringName, Variant>> *)in_userdata;
		state->push_back(Pair<StringName, Variant>(*(const StringName *)in_name_arg, *(const Variant *)in_value));
	}
	virtual void get_property_state(List<Pair<StringName, Variant>> &out_state_arg) override {
		if (native_info->get_property_state_func) {
			native_info->get_property_state_func(instance, _add_property_with_state, &out_state_arg);
			return;
		}
		ScriptInstance::get_property_state(out_state_arg);
	}

	virtual void get_method_list(List<MethodInfo> *out_list) const override {
		if (native_info->get_method_list_func) {
			uint32_t mcount;
			const NativeExtensionMethodInfo *minfo = native_info->get_method_list_func(instance, &mcount);
			for (uint32_t i = 0; i < mcount; i++) {
				out_list->push_back(MethodInfo(minfo[i]));
			}
			if (native_info->free_method_list_func) {
				native_info->free_method_list_func(instance, minfo, mcount);
			}
		}
	}
	virtual bool has_method(const StringName &in_method) const override {
		if (native_info->has_method_func) {
			return native_info->has_method_func(instance, (NativeExtensionStringNamePtr)&in_method);
		}
		return false;
	}

	virtual int get_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const override {
		if (native_info->get_method_argument_count_func) {
			NativeExtensionBool is_valid = 0;
			NativeExtensionInt ret = native_info->get_method_argument_count_func(instance, (NativeExtensionStringNamePtr)&in_method, &is_valid);
			if (out_is_valid) {
				*out_is_valid = is_valid != 0;
			}
			return ret;
		}
		// Fallback to default.
		return ScriptInstance::get_method_argument_count(in_method, out_is_valid);
	}

	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override {
		Variant ret;
		if (native_info->call_func) {
			NativeExtensionCallError ce;
			native_info->call_func(instance, (NativeExtensionConstStringNamePtr)&in_method, (NativeExtensionConstVariantPtr *)in_args, in_argcount, (NativeExtensionVariantPtr)&ret, &ce);
			out_error_arg.error = Callable::CallError::Error(ce.error);
			out_error_arg.argument = ce.argument;
			out_error_arg.expected = ce.expected;
		}
		return ret;
	}

	virtual void notification(int in_notification, bool in_reversed = false) override {
		if (native_info->notification_func) {
			native_info->notification_func(instance, in_notification, in_reversed);
		}
	}

	virtual String to_string(bool *out_valid) override {
		if (native_info->to_string_func) {
			NativeExtensionBool valid;
			String ret;
			native_info->to_string_func(instance, &valid, reinterpret_cast<NativeExtensionStringPtr>(&ret));
			if (out_valid) {
				*out_valid = valid != 0;
			}
			return ret;
		}
		return String();
	}

	virtual void refcount_incremented() override {
		if (native_info->refcount_incremented_func) {
			native_info->refcount_incremented_func(instance);
		}
	}
	virtual bool refcount_decremented() override {
		if (native_info->refcount_decremented_func) {
			return native_info->refcount_decremented_func(instance);
		}
		return false;
	}

	virtual Script *get_script() const override {
		if (native_info->get_script_func) {
			NativeExtensionObjectPtr script = native_info->get_script_func(instance);
			return reinterpret_cast<Script *>(script);
		}
		return nullptr;
	}

	virtual bool is_placeholder() const override {
		if (native_info->is_placeholder_func) {
			return native_info->is_placeholder_func(instance);
		}
		return false;
	}

	virtual void property_set_fallback(const StringName &in_name_arg, const Variant &in_value, bool *out_valid) override {
		if (native_info->set_fallback_func) {
			bool ret = native_info->set_fallback_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionConstVariantPtr)&in_value);
			if (out_valid) {
				*out_valid = ret;
			}
		}
	}
	virtual Variant property_get_fallback(const StringName &in_name_arg, bool *out_valid) override {
		Variant ret;
		if (native_info->get_fallback_func) {
			bool valid = native_info->get_fallback_func(instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionVariantPtr)&ret);
			if (out_valid) {
				*out_valid = valid;
			}
		}
		return ret;
	}

	virtual ScriptLanguage *get_language() override {
		if (native_info->get_language_func) {
			NativeExtensionScriptLanguagePtr lang = native_info->get_language_func(instance);
			return reinterpret_cast<ScriptLanguage *>(lang);
		}
		return nullptr;
	}
	virtual ~ScriptInstanceExtension() {
		if (native_info->free_func) {
			native_info->free_func(instance);
		}
	}

	ORBLIT_GCC_WARNING_POP
};

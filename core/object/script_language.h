/**************************************************************************/
/*  script_language.h                                                     */

#pragma once

#include "core/containers/pair.h"
#include "core/doc_data.h"
#include "core/io/resource.h"
#include "core/object/script_backtrace.h"
#include "core/object/script_instance.h"
#include "core/variant/typed_array.h"

class ScriptLanguage;
template <typename T>
class TypedArray;

#ifdef TOOLS_ENABLED
class EditorLanguage;
#endif // TOOLS_ENABLED

typedef void (*ScriptEditRequestFunction)(const String &in_path);

class ScriptSystem {
	enum {
		MAX_LANGUAGES = 16
	};

	static ScriptLanguage *_languages[MAX_LANGUAGES];
	static int _language_count;
	static bool languages_ready;
	static Mutex languages_mutex;
	static thread_local bool thread_entered;

	static bool scripting_enabled;
	static bool reload_scripts_on_save;

	struct GlobalScriptClass {
		StringName language;
		String path;
		StringName base;
		bool is_abstract = false;
		bool is_tool = false;
	};

	static HashMap<StringName, GlobalScriptClass> global_classes;
	static HashMap<StringName, Vector<StringName>> inheriters_cache;
	static bool inheriters_cache_dirty;

public:
	static void set_scripting_enabled(bool in_enabled);
	static bool is_scripting_enabled();
	_FORCE_INLINE_ static int get_language_count() { return _language_count; }
	static ScriptLanguage *get_language(int in_idx_arg);
	static ScriptLanguage *get_language_for_extension(const String &in_extension);
	static Error register_language(ScriptLanguage *in_language);
	static Error unregister_language(const ScriptLanguage *in_language);

	static void set_reload_scripts_on_save(bool in_enable);
	static bool is_reload_scripts_on_save_enabled();

	static void thread_enter();
	static void thread_exit();

	static void global_classes_clear();
	static void add_global_class(const StringName &in_class, const StringName &in_base, const StringName &in_language, const String &in_path, bool in_is_abstract, bool in_is_tool);
	static void remove_global_class(const StringName &in_class);
	static void remove_global_class_by_path(const String &in_path);
	static bool is_global_class(const StringName &in_class);
	static StringName get_global_class_language(const StringName &in_class);
	static String get_global_class_path(const String &in_class);
	static StringName get_global_class_base(const String &in_class);
	static StringName get_global_class_native_base(const String &in_class);
	static bool is_global_class_abstract(const String &in_class);
	static bool is_global_class_tool(const String &in_class);
	static void get_global_class_list(LocalVector<StringName> &out_global_classes);
	static void get_inheriters_list(const StringName &in_base_type, List<StringName> *out_classes);
	static void get_indirect_inheriters_list(const StringName &in_base_type, List<StringName> *out_classes);
	static void save_global_classes();

	static Vector<Ref<ScriptBacktrace>> capture_script_backtraces(bool in_include_variables = false);

	static void init_languages();
	static void finish_languages();
	static bool are_languages_initialized();
	static bool thread_is_entered();
};

class PlaceHolderScriptInstance;

class Script : public Resource {
	ORBLIT_CLASS(Script, Resource);
	OBJ_SAVE_TYPE(Script);

protected:
	// Scripts are reloaded via the Script Editor when edited in Orblit,
	// the LSP server when edited in a connected external editor, or
	// through EditorFileSystem::_update_script_documentation when updated directly on disk.
	virtual bool editor_can_reload_from_file() override { return false; }
	void _notification(int in_what);
	static void register_members();

	friend class PlaceHolderScriptInstance;
	virtual void _placeholder_erased(PlaceHolderScriptInstance *in_placeholder) {}

	Variant _get_property_default_value(const StringName &in_property);
	TypedArray<Dictionary> _get_script_property_list();
	TypedArray<Dictionary> _get_script_method_list();
	TypedArray<Dictionary> _get_script_signal_list();
	Dictionary _get_script_constant_map();

	void _set_debugger_break_language();

	Variant _get_rpc_config_bind() const {
		return get_rpc_config().duplicate(true);
	}

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::SCRIPT;

	virtual void reload_from_file() override;

	virtual bool can_instantiate() const = 0;

	virtual Ref<Script> get_base_script() const = 0; //for script inheritance
	virtual StringName get_global_name() const = 0;
	virtual bool inherits_script(const Ref<Script> &in_script) const = 0;

	virtual StringName get_instance_base_type() const = 0; // this may not work in all scripts, will return empty if so
	virtual ScriptInstance *instance_create(Object *in_this) = 0;
	virtual PlaceHolderScriptInstance *placeholder_instance_create(Object *in_this) { return nullptr; }

	virtual bool has_source_code() const = 0;
	virtual String get_source_code() const = 0;
	virtual void set_source_code(const String &in_code_arg) = 0;
	virtual Error reload(bool in_keep_state = false) = 0;

#ifdef TOOLS_ENABLED
	virtual StringName get_doc_class_name() const = 0;
	virtual Vector<DocData::ClassDoc> get_documentation() const = 0;
	virtual String get_class_icon_path() const = 0;
	virtual PropertyInfo get_class_category() const;
#endif // TOOLS_ENABLED

	// TODO: In the next compat breakage rename to `*_script_*` to disambiguate from `Object::has_method()`.
	virtual bool has_method(const StringName &in_method) const = 0;
	virtual bool has_static_method(const StringName &in_method) const { return false; }

	virtual int get_script_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const;

	virtual MethodInfo get_method_info(const StringName &in_method) const = 0;

	virtual bool is_tool() const = 0;
	virtual bool is_script_valid() const = 0;
	virtual bool is_abstract() const = 0;

	virtual ScriptLanguage *get_language() const = 0;

	virtual bool has_script_signal(const StringName &in_signal) const = 0;
	virtual void get_script_signal_list(List<MethodInfo> *out_signals) const = 0;

	virtual bool get_property_default_value(const StringName &in_property, Variant &out_value_arg) const = 0;

	virtual void update_exports() {} //editor tool
	virtual void get_script_method_list(List<MethodInfo> *out_list) const = 0;
	virtual void get_script_property_list(List<PropertyInfo> *out_list) const = 0;

	virtual int get_member_line(const StringName &in_member) const { return -1; }

	virtual void get_constants(HashMap<StringName, Variant> *out_constants) {}
	virtual void get_members(HashSet<StringName> *out_members) {}

	virtual bool is_placeholder_fallback_enabled() const { return false; }

	virtual const Variant get_rpc_config() const = 0;

	Script() {
		_define_ancestry(AncestralClass::SCRIPT);
	}
};

class ScriptLanguage : public Object {
	ORBLIT_CLASS(ScriptLanguage, Object)

protected:
	static void register_members();

public:
	virtual String get_name() const = 0;

	/* LANGUAGE FUNCTIONS */
	virtual void init() = 0;
	virtual String get_type() const = 0;
	virtual String get_extension() const = 0;
	virtual void finish() = 0;

	/* EDITOR FUNCTIONS */
#ifdef TOOLS_ENABLED
	// Must not return `nullptr`. `EditorLanguage` can be used as default implementation for languages without editor support.
	virtual EditorLanguage *get_editor_language() = 0;
#endif // TOOLS_ENABLED

	enum TemplateLocation {
		TEMPLATE_BUILT_IN,
		TEMPLATE_EDITOR,
		TEMPLATE_PROJECT
	};

	enum ScriptNameCasing {
		SCRIPT_NAME_CASING_AUTO,
		SCRIPT_NAME_CASING_PASCAL_CASE,
		SCRIPT_NAME_CASING_SNAKE_CASE,
		SCRIPT_NAME_CASING_KEBAB_CASE,
		SCRIPT_NAME_CASING_CAMEL_CASE,
	};

	struct ScriptTemplate {
		String inherit = "Object";
		String name;
		String description;
		String content;
		int id = 0;
		TemplateLocation origin = TemplateLocation::TEMPLATE_BUILT_IN;

		String get_hash() const {
			return itos(origin) + inherit + name;
		}
	};

	virtual Vector<String> get_reserved_words() const = 0;
	virtual bool is_control_flow_keyword(const String &in_string_arg) const = 0;
	virtual Vector<String> get_comment_delimiters() const = 0;
	virtual Vector<String> get_doc_comment_delimiters() const = 0;
	virtual Vector<String> get_string_delimiters() const = 0;
	virtual Ref<Script> make_template(const String &in_template, const String &in_class_name, const String &in_base_class_name) const { return Ref<Script>(); }
	virtual Vector<ScriptTemplate> get_built_in_templates(const StringName &in_object) { return Vector<ScriptTemplate>(); }
	virtual bool is_using_templates() { return false; }
	virtual String validate_path(const String &in_path) const { return ""; }
	virtual bool supports_builtin_mode() const = 0;
	virtual bool supports_documentation() const { return false; }
	virtual bool can_inherit_from_file() const { return false; }
	virtual String make_function(const String &in_class, const String &in_name_arg, const PackedStringArray &in_args) const = 0;
	virtual bool can_make_function() const { return true; }
	virtual Error open_in_external_editor(const Ref<Script> &in_script, int in_line, int in_col) { return ERR_UNAVAILABLE; }
	virtual bool overrides_external_editor() { return false; }
	virtual ScriptNameCasing preferred_file_name_casing() const { return SCRIPT_NAME_CASING_SNAKE_CASE; }

	virtual void add_global_constant(const StringName &in_variable, const Variant &in_value) = 0;
	virtual void add_named_global_constant(const StringName &in_name_arg, const Variant &in_value) {}
	virtual void remove_named_global_constant(const StringName &in_name_arg) {}

	/* MULTITHREAD FUNCTIONS */

	//some VMs need to be notified of thread creation/exiting to allocate a stack
	virtual void thread_enter() {}
	virtual void thread_exit() {}

	/* DEBUGGER FUNCTIONS */
	struct StackInfo {
		String file;
		String func;
		int line;
	};

	virtual String debug_get_error() const = 0;
	virtual int debug_get_stack_level_count() const = 0;
	virtual int debug_get_stack_level_line(int in_level) const = 0;
	virtual String debug_get_stack_level_function(int in_level) const = 0;
	virtual String debug_get_stack_level_source(int in_level) const = 0;
	virtual void debug_get_stack_level_locals(int in_level, List<String> *out_locals, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) = 0;
	virtual void debug_get_stack_level_members(int in_level, List<String> *out_members, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) = 0;
	virtual ScriptInstance *debug_get_stack_level_instance(int in_level) { return nullptr; }
	virtual void debug_get_globals(List<String> *out_globals, List<Variant> *out_values, int in_max_subitems = -1, int in_max_depth = -1) = 0;
	virtual String debug_parse_stack_level_expression(int in_level, const String &in_expression, int in_max_subitems = -1, int in_max_depth = -1) = 0;

	virtual Vector<StackInfo> debug_get_current_stack_info() { return Vector<StackInfo>(); }

	virtual void reload_all_scripts() = 0;
	virtual void reload_scripts(const Array &in_scripts) = 0;
	virtual void reload_tool_script(const Ref<Script> &in_script) = 0;
	/* LOADER FUNCTIONS */

	virtual void get_public_functions(List<MethodInfo> *out_functions) const = 0;
	virtual void get_public_constants(List<Pair<String, Variant>> *out_constants) const = 0;
	virtual void get_public_annotations(List<MethodInfo> *out_annotations) const = 0;

	struct ProfilingInfo {
		StringName signature;
		uint64_t call_count;
		uint64_t total_time;
		uint64_t self_time;
		uint64_t internal_time;
	};

	virtual void profiling_start() = 0;
	virtual void profiling_stop() = 0;
	virtual void profiling_set_save_native_calls(bool in_enable) = 0;

	virtual int profiling_get_accumulated_data(ProfilingInfo *out_info_arr, int in_info_max) = 0;
	virtual int profiling_get_frame_data(ProfilingInfo *out_info_arr, int in_info_max) = 0;

	virtual void frame();

	virtual bool handles_global_class_type(const String &in_type_arg) const { return false; }
	virtual String get_global_class_name(const String &in_path, String *out_base_type = nullptr, String *out_icon_path = nullptr, bool *out_is_abstract = nullptr, bool *out_is_tool = nullptr) const { return String(); }

	virtual ~ScriptLanguage() {}
};

DECLARE_VARIANT_ENUM(ScriptLanguage::ScriptNameCasing);

extern uint8_t script_encryption_key[32];

class PlaceHolderScriptInstance : public ScriptInstance {
	Object *owner = nullptr;
	List<PropertyInfo> properties;
	HashMap<StringName, Variant> values;
	HashMap<StringName, Variant> constants;
	ScriptLanguage *language = nullptr;
	Ref<Script> script;

public:
	virtual bool set(const StringName &in_name_arg, const Variant &in_value) override;
	virtual bool get(const StringName &in_name_arg, Variant &out_ret) const override;
	virtual void get_property_list(List<PropertyInfo> *out_properties) const override;
	virtual Variant::Type get_property_type(const StringName &in_name_arg, bool *out_is_valid = nullptr) const override;
	virtual void validate_property(PropertyInfo &in_property) const override {} // TODO: Should this be `out_property`?

	virtual bool property_can_revert(const StringName &in_name_arg) const override { return false; }
	virtual bool property_get_revert(const StringName &in_name_arg, Variant &out_ret) const override { return false; }

	virtual void get_method_list(List<MethodInfo> *out_list) const override;
	virtual bool has_method(const StringName &in_method) const override;

	virtual int get_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const override {
		if (out_is_valid) {
			*out_is_valid = false;
		}
		return 0;
	}

	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override;
	virtual void notification(int in_notification, bool in_reversed = false) override {}

	virtual Script *get_script() const override { return *script; }

	virtual ScriptLanguage *get_language() override { return language; }

	Object *get_owner() override { return owner; }

	// TODO: Should these be `out_properties` and `out_values`?
	void update(const List<PropertyInfo> &in_properties, const HashMap<StringName, Variant> &in_values_arg); //likely changed in editor

	virtual bool is_placeholder() const override { return true; }

	virtual void property_set_fallback(const StringName &in_name_arg, const Variant &in_value, bool *out_valid = nullptr) override;
	virtual Variant property_get_fallback(const StringName &in_name_arg, bool *out_valid = nullptr) override;

	virtual const Variant get_rpc_config() const override { return Variant(); }

	PlaceHolderScriptInstance(ScriptLanguage *in_language, Ref<Script> in_script, Object *in_owner);
	~PlaceHolderScriptInstance();
};

/**************************************************************************/
/*  csharp_script.h                                                       */

#pragma once

#include "dotnet_gc_handle.h"
#include "host/dotnet_host.h"

#include "core/containers/rb_map.h"
#include "core/containers/self_list.h"
#include "core/doc_data.h"
#include "core/object/script_language.h"

#ifdef TOOLS_ENABLED
#include "core/object/editor_language.h"
#include "editor/plugins/editor_plugin.h"
#endif

namespace orblitsharp {
struct MethodTrampoline {
	void *function_pointer;
};
struct PropertyGetterTrampoline {
	void *function_pointer;
};
struct PropertySetterTrampoline {
	void *function_pointer;
};
struct RaiseSignalTrampoline {
	void *function_pointer;
};
} //namespace orblitsharp

class CSharpScript;
class CSharpInstance;
class CSharpLanguage;

template <typename TScriptInstance, typename TScriptLanguage>
TScriptInstance *cast_script_instance(ScriptInstance *in_inst) {
	return dynamic_cast<TScriptInstance *>(in_inst);
}

#define CAST_CSHARP_INSTANCE(m_inst) (cast_script_instance<CSharpInstance, CSharpLanguage>(m_inst))

class CSharpScript : public Script {
	ORBLIT_CLASS(CSharpScript, Script);

	friend class CSharpInstance;
	friend class CSharpLanguage;

public:
	struct TypeInfo {
		/**
		 * Name of the C# class.
		 */
		String class_name;

		/**
		 * Name of the native class this script derives from.
		 */
		StringName native_base_name;

		/**
		 * Path to the icon that will be used for this class by the editor.
		 */
		String icon_path;

		/**
		 * Script is marked as tool and runs in the editor.
		 */
		bool is_tool = false;

		/**
		 * Script is marked as global class and will be registered in the editor.
		 * Registered classes can be created using certain editor dialogs and
		 * can be referenced by name from other languages that support the feature.
		 */
		bool is_global_class = false;

		/**
		 * Script is declared abstract.
		 */
		bool is_abstract = false;

		/**
		 * The C# type that corresponds to this script is a constructed generic type.
		 * E.g.: `Dictionary<int, string>`
		 */
		bool is_constructed_generic_type = false;

		/**
		 * The C# type that corresponds to this script is a generic type definition.
		 * E.g.: `Dictionary<,>`
		 */
		bool is_generic_type_definition = false;

		/**
		 * The C# type that corresponds to this script contains generic type parameters,
		 * regardless of whether the type parameters are bound or not.
		 */
		bool is_generic() const {
			return is_constructed_generic_type || is_generic_type_definition;
		}

		/**
		 * Check if the script can be instantiated.
		 * C# types can't be instantiated if they are abstract or contain generic
		 * type parameters, but a CSharpScript is still created for them.
		 */
		bool can_instantiate() const {
			return !is_abstract && !is_generic_type_definition;
		}
	};

private:
	/**
	 * Contains the C# type information for this script.
	 */
	TypeInfo type_info;

	/**
	 * Scripts are valid when the corresponding C# class is found and used
	 * to extract the script info using the [update_script_class_info] method.
	 */
	bool valid = false;
	/**
	 * Scripts extract info from the C# class in the reload methods but,
	 * if the reload is not invalidated, then the current extracted info
	 * is still valid and there's no need to reload again.
	 */
	bool reload_invalidated = false;

	/**
	 * Base script that this script derives from, or null if it derives from a
	 * native Orblit class.
	 */
	Ref<CSharpScript> base_script;

	HashSet<Object *> instances;

#ifdef ORBLIT_CSHARP_HOT_RELOAD
	struct StateBackup {
		// TODO
		// Replace with buffer containing the serialized state of managed scripts.
		// Keep variant state backup to use only with script instance placeholders.
		List<Pair<StringName, Variant>> properties;
		Dictionary event_signals;
	};

	HashSet<ObjectID> pending_reload_instances;
	RBMap<ObjectID, StateBackup> pending_reload_state;

	bool was_tool_before_reload = false;
	HashSet<ObjectID> pending_replace_placeholders;
#endif

	/**
	 * Script source code.
	 */
	String source;

	SelfList<CSharpScript> script_list = this;

	Dictionary rpc_config;

	struct EventSignalInfo {
		StringName name; // MethodInfo stores a string...
		MethodInfo method_info;
	};

	struct CSharpMethodInfo {
		StringName name; // MethodInfo stores a string...
		MethodInfo method_info;
	};

	/// Only includes event signals declared in this exact script, not inherited ones.
	Vector<EventSignalInfo> event_signals;
	/// Only includes methods declared in this exact script, not inherited ones.
	Vector<CSharpMethodInfo> methods;

	struct PropertyTrampolines {
		orblitsharp::PropertyGetterTrampoline getter;
		orblitsharp::PropertySetterTrampoline setter;
	};

	struct MethodKey {
		StringName name;
		int32_t arg_count;

		bool operator==(const MethodKey &in_other) const {
			return name == in_other.name && arg_count == in_other.arg_count;
		}

		uint32_t hash() const {
			const uint32_t hash = name.hash();
			return hash_murmur3_one_32(arg_count, hash);
		}
	};

	using SignalKey = MethodKey;

	/// Only includes methods declared in this exact script, not inherited ones.
	AHashMap<MethodKey, orblitsharp::MethodTrampoline> static_method_trampolines;

	/// Also includes methods declared in inherited scripts.
	AHashMap<MethodKey, orblitsharp::MethodTrampoline> method_trampolines;
	/// Also includes properties declared in inherited scripts.
	AHashMap<StringName, PropertyTrampolines> property_trampolines;
	/// Also includes event signals declared in inherited scripts.
	AHashMap<SignalKey, orblitsharp::RaiseSignalTrampoline> raise_signal_trampolines;
	bool should_fallback_to_legacy_trampolines = true;

	bool _has_method_mapping_to_proxy_include_base(const StringName &in_name_arg) const;

#ifdef TOOLS_ENABLED
	List<PropertyInfo> exported_members_cache; // members_cache
	HashMap<StringName, Variant> exported_members_defval_cache; // member_default_values_cache
	HashSet<PlaceHolderScriptInstance *> placeholders;
	bool source_changed_cache = false;
	bool placeholder_fallback_enabled = false;
	bool exports_invalidated = true;
	void _update_exports_values(HashMap<StringName, Variant> &values, List<PropertyInfo> &propnames);
	void _placeholder_erased(PlaceHolderScriptInstance *in_placeholder) override;
#endif

#if defined(TOOLS_ENABLED) || defined(DEBUG_ENABLED)
	HashSet<StringName> exported_members_names;
#endif

	HashMap<StringName, PropertyInfo> member_info;

	void _clear();

	static void ORBLIT_CLR_STDCALL _add_property_info_list_callback(CSharpScript *in_script, const String *in_current_class_name, void *in_props, int32_t in_count);
#ifdef TOOLS_ENABLED
	static void ORBLIT_CLR_STDCALL _add_property_default_values_callback(CSharpScript *in_script, void *in_def_vals, int32_t in_count);
#endif
	bool _update_exports(PlaceHolderScriptInstance *in_instance_to_update = nullptr);

	CSharpInstance *_create_instance(const Variant **in_args, int in_argcount, Object *in_owner, bool in_is_ref_counted, Callable::CallError &out_error_arg);
	Variant _new(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	static void ORBLIT_CLR_STDCALL _try_add_method_tramp(CSharpScript *in_scr, const StringName *in_name_arg, int32_t in_argc, orblitsharp::MethodTrampoline in_trampoline, bool in_is_static);
	static void ORBLIT_CLR_STDCALL _try_add_property_tramp(CSharpScript *in_scr, const StringName *in_name_arg, orblitsharp::PropertyGetterTrampoline in_getter_trampoline, orblitsharp::PropertySetterTrampoline in_setter_trampoline);
	static void ORBLIT_CLR_STDCALL _try_add_raise_signal_tramp(CSharpScript *in_scr, const StringName *in_name_arg, int32_t in_argc, orblitsharp::RaiseSignalTrampoline in_trampoline);

	// Do not use unless you know what you are doing
	static void update_script_class_info(Ref<CSharpScript> in_script);

	void _get_script_signal_list(List<MethodInfo> *out_signals, bool in_include_base) const;

	static bool _callp_static(const CSharpScript *in_script, const StringName &in_method,
			const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, Variant &out_ret);

protected:
	static void register_members();

	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_properties) const;

public:
	static void reload_registered_script(Ref<CSharpScript> in_script);

	bool can_instantiate() const override;
	StringName get_instance_base_type() const override;
	ScriptInstance *instance_create(Object *in_this) override;
	PlaceHolderScriptInstance *placeholder_instance_create(Object *in_this) override;

	bool has_source_code() const override;
	String get_source_code() const override;
	void set_source_code(const String &in_code_arg) override;

#ifdef TOOLS_ENABLED
	virtual StringName get_doc_class_name() const override { return StringName(); } // TODO
	virtual Vector<DocData::ClassDoc> get_documentation() const override {
		// TODO
		Vector<DocData::ClassDoc> docs;
		return docs;
	}
	virtual String get_class_icon_path() const override {
		return type_info.icon_path;
	}
#endif // TOOLS_ENABLED

	Error reload(bool in_keep_state = false) override;

	bool has_script_signal(const StringName &in_signal) const override;
	void get_script_signal_list(List<MethodInfo> *out_signals) const override;

	bool get_property_default_value(const StringName &in_property, Variant &out_value_arg) const override;
	void get_script_property_list(List<PropertyInfo> *out_list) const override;
	void update_exports() override;

	void get_members(HashSet<StringName> *out_members) override;

	bool is_tool() const override {
		return type_info.is_tool;
	}
	bool is_script_valid() const override {
		return valid;
	}
	bool is_abstract() const override {
		return type_info.is_abstract;
	}

	bool inherits_script(const Ref<Script> &in_script) const override;

	Ref<Script> get_base_script() const override;
	StringName get_global_name() const override;

	ScriptLanguage *get_language() const override;

	void get_script_method_list(List<MethodInfo> *in_list_arg) const override;
	bool has_method(const StringName &in_method) const override;
	virtual int get_script_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const override;
	MethodInfo get_method_info(const StringName &in_method) const override;
	Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override;

	int get_member_line(const StringName &in_member) const override;

	const Variant get_rpc_config() const override;

#ifdef TOOLS_ENABLED
	bool is_placeholder_fallback_enabled() const override {
		return placeholder_fallback_enabled;
	}
#endif

	Error load_source_code(const String &in_path);

	CSharpScript();
	~CSharpScript();
};

class CSharpInstance : public ScriptInstance {
	friend class CSharpScript;
	friend class CSharpLanguage;

	Object *owner = nullptr;
	bool base_ref_counted = false;
	bool ref_dying = false;
	bool unsafe_referenced = false;
	bool predelete_notified = false;
	bool destructing_script_instance = false;

	Ref<CSharpScript> script;
	DotNetGCHandleData gchandle;

	List<Callable> connected_event_signals;

	bool _reference_owner_unsafe();

	/*
	 * If true is returned, the caller must heap_delete the script instance's owner.
	 */
	bool _unreference_owner_unsafe();

	/*
	 * If false is returned, the caller must destroy the script instance by removing it from its owner.
	 */
	bool _internal_new_managed();

	// Do not use unless you know what you are doing
	static CSharpInstance *create_for_managed_type(Object *in_owner, CSharpScript *in_script, const DotNetGCHandleData &in_gchandle);

	Variant _callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) const;

	void _call_notification(int in_notification, bool in_reversed = false) const;

public:
	_FORCE_INLINE_ bool is_destructing_script_instance() { return destructing_script_instance; }

	_FORCE_INLINE_ GCHandleIntPtr get_gchandle_intptr() { return gchandle.get_intptr(); }

	Object *get_owner() override;

	bool set(const StringName &in_name_arg, const Variant &in_value) override;
	bool get(const StringName &in_name_arg, Variant &out_ret) const override;
	void get_property_list(List<PropertyInfo> *out_properties) const override;
	Variant::Type get_property_type(const StringName &in_name_arg, bool *out_is_valid) const override;
	virtual void validate_property(PropertyInfo &in_property) const override;

	bool property_can_revert(const StringName &in_name_arg) const override;
	bool property_get_revert(const StringName &in_name_arg, Variant &out_ret) const override;

	void get_method_list(List<MethodInfo> *out_list) const override;
	bool has_method(const StringName &in_method) const override;
	virtual int get_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const override;
	Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override;

	void raise_event_signal(const StringName &in_event_signal_name, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) const;

	void mono_object_disposed(GCHandleIntPtr in_gchandle_to_free);

	/*
	 * If 'out_delete_owner' is set to true, the caller must heap_delete the script instance's owner. Otherwise, if
	 * 'out_remove_script_instance' is set to true, the caller must destroy the script instance by removing it from its owner.
	 */
	void mono_object_disposed_baseref(GCHandleIntPtr in_gchandle_to_free, bool in_is_finalizer, bool &out_delete_owner, bool &out_remove_script_instance);

	void connect_event_signals();
	void disconnect_event_signals();

	void refcount_incremented() override;
	bool refcount_decremented() override;

	const Variant get_rpc_config() const override;

	void notification(int in_notification, bool in_reversed = false) override;

	String to_string(bool *out_valid) override;

	Script *get_script() const override;

	ScriptLanguage *get_language() override;

	CSharpInstance(const Ref<CSharpScript> &in_script);
	~CSharpInstance();
};

struct CSharpScriptBinding {
	bool inited = false;
	StringName type_name;
	DotNetGCHandleData gchandle;
	Object *owner = nullptr;

	CSharpScriptBinding() {}
};

class ManagedCallableMiddleman : public Object {
	ORBLIT_CLASS(ManagedCallableMiddleman, Object);
};

class CSharpLanguage : public ScriptLanguage {
	friend class CSharpScript;
	friend class CSharpInstance;

	static CSharpLanguage *singleton;

	bool finalizing = false;
	bool finalized = false;

	DotNetHost *dotnet_host = nullptr;
	SelfList<CSharpScript>::List script_list;

	Mutex script_instances_mutex;
	Mutex script_gchandle_release_mutex;
	Mutex language_bind_mutex;

	RBMap<Object *, CSharpScriptBinding> script_bindings;

#ifdef DEBUG_ENABLED
	// List of unsafe object references
	HashMap<ObjectID, int> unsafe_object_references;
	Mutex unsafe_object_references_lock;
#endif

	ManagedCallableMiddleman *managed_callable_middleman = heap_new(ManagedCallableMiddleman);

	int lang_idx = -1;

	// For debug_break and debug_break_parse
	int _debug_parse_err_line = -1;
	String _debug_parse_err_file;
	String _debug_error;

	friend class DotNetHost;

#ifdef TOOLS_ENABLED
	EditorPlugin *orblitsharp_editor = nullptr;
	EditorLanguage editor_language;

	static void _editor_init_callback();
#endif

	static void *_instance_binding_create_callback(void *in_token, void *in_instance);
	static void _instance_binding_free_callback(void *in_token, void *in_instance, void *in_binding);
	static NativeExtensionBool _instance_binding_reference_callback(void *in_token, void *in_binding, NativeExtensionBool in_reference);

	static NativeExtensionInstanceBindingCallbacks _instance_binding_callbacks;

public:
	static void *get_instance_binding(Object *in_object);
	static void *get_existing_instance_binding(Object *in_object);
	static void *get_instance_binding_with_setup(Object *in_object);
	static bool has_instance_binding(Object *in_object);

	const Mutex &get_language_bind_mutex() {
		return language_bind_mutex;
	}
	const Mutex &get_script_instances_mutex() {
		return script_instances_mutex;
	}

	_FORCE_INLINE_ int get_language_index() {
		return lang_idx;
	}
	void set_language_index(int in_idx_arg);

	_FORCE_INLINE_ static CSharpLanguage *get_singleton() {
		return singleton;
	}

#ifdef TOOLS_ENABLED
	_FORCE_INLINE_ EditorPlugin *get_orblitsharp_editor() const {
		return orblitsharp_editor;
	}
#endif

	static void release_script_gchandle(DotNetGCHandleData &in_gchandle);
	static void release_script_gchandle_thread_safe(GCHandleIntPtr in_gchandle_to_free, DotNetGCHandleData &out_gchandle);
	static void release_binding_gchandle_thread_safe(GCHandleIntPtr in_gchandle_to_free, CSharpScriptBinding &out_script_binding);

	bool debug_break(const String &in_error_arg, bool in_allow_continue = true);
	bool debug_break_parse(const String &in_file, int in_line, const String &in_error_arg);

#ifdef ORBLIT_CSHARP_HOT_RELOAD
	bool is_assembly_reloading_needed();
	void reload_assemblies();
#endif

	_FORCE_INLINE_ ManagedCallableMiddleman *get_managed_callable_middleman() const {
		return managed_callable_middleman;
	}

	String get_name() const override;

	/* LANGUAGE FUNCTIONS */
	String get_type() const override;
	String get_extension() const override;
	void init() override;
	void finish() override;

	void finalize();

	/* EDITOR FUNCTIONS */
#ifdef TOOLS_ENABLED
	virtual EditorLanguage *get_editor_language() override { return &editor_language; }
#endif

	Vector<String> get_reserved_words() const override;
	bool is_control_flow_keyword(const String &in_keyword_arg) const override;
	Vector<String> get_comment_delimiters() const override;
	Vector<String> get_doc_comment_delimiters() const override;
	Vector<String> get_string_delimiters() const override;
	bool is_using_templates() override;
	virtual Ref<Script> make_template(const String &in_template, const String &in_class_name, const String &in_base_class_name) const override;
	virtual Vector<ScriptTemplate> get_built_in_templates(const StringName &in_object) override;
	String validate_path(const String &in_path) const override;
	bool supports_builtin_mode() const override;
	String make_function(const String &in_class, const String &in_name_arg, const PackedStringArray &in_args) const override;
	virtual bool can_make_function() const override { return false; }
	String _get_indentation() const;
	/* TODO */ void add_global_constant(const StringName &in_variable, const Variant &in_value) override {}
	virtual ScriptNameCasing preferred_file_name_casing() const override;

	/* SCRIPT GLOBAL CLASS FUNCTIONS */
	virtual bool handles_global_class_type(const String &in_type_arg) const override;
	virtual String get_global_class_name(const String &in_path, String *out_base_type = nullptr, String *out_icon_path = nullptr, bool *out_is_abstract = nullptr, bool *out_is_tool = nullptr) const override;

	/* DEBUGGER FUNCTIONS */
	String debug_get_error() const override;
	int debug_get_stack_level_count() const override;
	int debug_get_stack_level_line(int in_level) const override;
	String debug_get_stack_level_function(int in_level) const override;
	String debug_get_stack_level_source(int in_level) const override;
	/* TODO */ void debug_get_stack_level_locals(int in_level, List<String> *out_locals, List<Variant> *out_values, int in_max_subitems, int in_max_depth) override {}
	/* TODO */ void debug_get_stack_level_members(int in_level, List<String> *out_members, List<Variant> *out_values, int in_max_subitems, int in_max_depth) override {}
	/* TODO */ void debug_get_globals(List<String> *out_locals, List<Variant> *out_values, int in_max_subitems, int in_max_depth) override {}
	/* TODO */ String debug_parse_stack_level_expression(int in_level, const String &in_expression, int in_max_subitems, int in_max_depth) override {
		return "";
	}
	Vector<StackInfo> debug_get_current_stack_info() override;

	/* PROFILING FUNCTIONS */
	/* TODO */ void profiling_start() override {}
	/* TODO */ void profiling_stop() override {}
	/* TODO */ void profiling_set_save_native_calls(bool in_enable) override {}
	/* TODO */ int profiling_get_accumulated_data(ProfilingInfo *out_info_arr, int in_info_max) override {
		return 0;
	}
	/* TODO */ int profiling_get_frame_data(ProfilingInfo *out_info_arr, int in_info_max) override {
		return 0;
	}

	void frame() override;

	/* TODO? */ void get_public_functions(List<MethodInfo> *out_functions) const override {}
	/* TODO? */ void get_public_constants(List<Pair<String, Variant>> *out_constants) const override {}
	/* TODO? */ void get_public_annotations(List<MethodInfo> *out_annotations) const override {}

	void reload_all_scripts() override;
	void reload_scripts(const Array &in_scripts) override;
	void reload_tool_script(const Ref<Script> &in_script) override;

#ifdef TOOLS_ENABLED
	Error open_in_external_editor(const Ref<Script> &in_script, int in_line, int in_col) override;
	bool overrides_external_editor() override;
#endif

	RBMap<Object *, CSharpScriptBinding>::Element *insert_script_binding(Object *in_object, const CSharpScriptBinding &in_script_binding);
	bool setup_csharp_script_binding(CSharpScriptBinding &out_script_binding, Object *in_object);

	static void tie_native_managed_to_unmanaged(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged, const StringName *in_native_name, bool in_ref_counted);
	static void tie_user_managed_to_unmanaged(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged, Ref<CSharpScript> *in_script, bool in_ref_counted);
	static void tie_managed_to_unmanaged_with_pre_setup(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged);

	void post_unsafe_reference(Object *in_obj);
	void pre_unsafe_unreference(Object *in_obj);

	CSharpLanguage();
	~CSharpLanguage();
};

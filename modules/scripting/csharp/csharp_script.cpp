/**************************************************************************/
/*  csharp_script.cpp                                                     */

#include "csharp_script.h"

#include "host/dotnet_host_cache.h"
#include "host/dotnet_runtime.h"
#include "orblitsharp_defs.h"
#include "orblitsharp_dirs.h"
#include "signal_awaiter_utils.h"
#include "utils/macros.h"
#include "utils/naming_utils.h"
#include "utils/string_utils.h"

#ifdef ORBLIT_CSHARP_HOT_RELOAD
#include "managed_callable.h"
#include "utils/path_utils.h"
#endif

#ifdef DEBUG_ENABLED
#include "class_registry_api_json.h"
#endif // DEBUG_ENABLED

#ifdef TOOLS_ENABLED
#include "editor/editor_internal_calls.h"
#include "editor/script_templates/templates.gen.h"
#endif

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/script_debugger.h"
#include "core/io/file_access.h"
#include "core/object/class_registry.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "systems/text/text_system.h"

#ifdef TOOLS_ENABLED
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"

#ifdef ORBLIT_CSHARP_HOT_RELOAD
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#endif
#endif

// Types that will be skipped over (in favor of their base types) when setting up instance bindings.
// This must be a superset of `ignored_types` in bindings_generator.cpp.
const Vector<String> ignored_types = {};

CSharpLanguage *CSharpLanguage::singleton = nullptr;

NativeExtensionInstanceBindingCallbacks CSharpLanguage::_instance_binding_callbacks = {
	&_instance_binding_create_callback,
	&_instance_binding_free_callback,
	&_instance_binding_reference_callback
};

String CSharpLanguage::get_name() const {
	return "C#";
}

String CSharpLanguage::get_type() const {
	return "CSharpScript";
}

String CSharpLanguage::get_extension() const {
	return "cs";
}

void CSharpLanguage::init() {
#ifdef TOOLS_ENABLED
	if (OS::get_singleton()->get_cmdline_args().find("--generate-csharp-glue")) {
		print_verbose(".NET: Skipping runtime initialization because glue generation is enabled.");
		return;
	}
#endif
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_cmdline_args().find("--class-db-json")) {
		class_registry_api_to_json("user://class_registry_api.json", ClassRegistry::API_CORE);
#ifdef TOOLS_ENABLED
		class_registry_api_to_json("user://class_registry_api_editor.json", ClassRegistry::API_EDITOR);
#endif
	}
#endif // DEBUG_ENABLED

	DEFINE_PROJECT_SETTING("dotnet/project/assembly_name", "");
#ifdef TOOLS_ENABLED
	DEFINE_PROJECT_SETTING("dotnet/project/solution_directory", "");
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "dotnet/project/assembly_reload_attempts", PROPERTY_HINT_RANGE, "1,16,1,or_greater"), 3);
#endif

#ifdef TOOLS_ENABLED
	EditorNode::add_init_callback(&_editor_init_callback);
#endif

	dotnet_host = heap_new(DotNetHost(heap_new(InProcessDotNetRuntime)));

	// Initialize only if the project uses C#.
	if (dotnet_host->should_initialize()) {
		dotnet_host->initialize();
	}
}

void CSharpLanguage::finish() {
	finalize();
}

void CSharpLanguage::finalize() {
	if (finalized) {
		return;
	}

	if (dotnet_host && dotnet_host->is_runtime_initialized() && DotNetHostCache::orblit_api_cache_updated) {
		DotNetHostCache::managed_callbacks.DisposablesTracker_OnOrblitShuttingDown();
	}

	finalizing = true;

	// Make sure all script binding gchandles are released before finalizing DotNetHost.
	for (KeyValue<Object *, CSharpScriptBinding> &E : script_bindings) {
		CSharpScriptBinding &script_binding = E.value;

		if (!script_binding.gchandle.is_released()) {
			script_binding.gchandle.release();
			script_binding.inited = false;
		}

		// Make sure we clear all the instance binding callbacks so they don't get called
		// after finalizing the C# language.
		script_binding.owner->free_instance_binding(this);
	}

	if (dotnet_host) {
		heap_delete(dotnet_host);
		dotnet_host = nullptr;
	}

	// Clear here, after finalizing all domains to make sure there is nothing else referencing the elements.
	script_bindings.clear();

#ifdef DEBUG_ENABLED
	for (const KeyValue<ObjectID, int> &E : unsafe_object_references) {
		const ObjectID &id = E.key;
		Object *obj = ObjectRegistry::get_instance(id);

		if (obj) {
			PRINT_ERROR("Leaked unsafe reference to object: " + obj->to_string());
		} else {
			PRINT_ERROR("Leaked unsafe reference to deleted object: " + itos(id));
		}
	}
#endif // DEBUG_ENABLED

	heap_delete(managed_callable_middleman);

	finalizing = false;
	finalized = true;
}

Vector<String> CSharpLanguage::get_reserved_words() const {
	static const Vector<String> ret = {
		// Reserved keywords
		"abstract",
		"as",
		"base",
		"bool",
		"break",
		"byte",
		"case",
		"catch",
		"char",
		"checked",
		"class",
		"const",
		"continue",
		"decimal",
		"default",
		"delegate",
		"do",
		"double",
		"else",
		"enum",
		"event",
		"explicit",
		"extern",
		"false",
		"finally",
		"fixed",
		"float",
		"for",
		"foreach",
		"goto",
		"if",
		"implicit",
		"in",
		"int",
		"interface",
		"internal",
		"is",
		"lock",
		"long",
		"namespace",
		"new",
		"null",
		"object",
		"operator",
		"out",
		"override",
		"params",
		"private",
		"protected",
		"public",
		"readonly",
		"ref",
		"return",
		"sbyte",
		"sealed",
		"short",
		"sizeof",
		"stackalloc",
		"static",
		"string",
		"struct",
		"switch",
		"this",
		"throw",
		"true",
		"try",
		"typeof",
		"uint",
		"ulong",
		"unchecked",
		"unsafe",
		"ushort",
		"using",
		"virtual",
		"void",
		"volatile",
		"while",

		// Contextual keywords. Not reserved words, but I guess we should include
		// them because this seems to be used only for syntax highlighting.
		"add",
		"alias",
		"ascending",
		"async",
		"await",
		"by",
		"descending",
		"dynamic",
		"equals",
		"from",
		"get",
		"global",
		"group",
		"into",
		"join",
		"let",
		"nameof",
		"on",
		"orderby",
		"partial",
		"remove",
		"select",
		"set",
		"value",
		"var",
		"when",
		"where",
		"yield",
	};

	return ret;
}

bool CSharpLanguage::is_control_flow_keyword(const String &in_keyword_arg) const {
	return in_keyword_arg == "break" ||
			in_keyword_arg == "case" ||
			in_keyword_arg == "catch" ||
			in_keyword_arg == "continue" ||
			in_keyword_arg == "default" ||
			in_keyword_arg == "do" ||
			in_keyword_arg == "else" ||
			in_keyword_arg == "finally" ||
			in_keyword_arg == "for" ||
			in_keyword_arg == "foreach" ||
			in_keyword_arg == "goto" ||
			in_keyword_arg == "if" ||
			in_keyword_arg == "return" ||
			in_keyword_arg == "switch" ||
			in_keyword_arg == "throw" ||
			in_keyword_arg == "try" ||
			in_keyword_arg == "while";
}

Vector<String> CSharpLanguage::get_comment_delimiters() const {
	static const Vector<String> delimiters = {
		"//", // single-line comment
		"/* */" // delimited comment
	};
	return delimiters;
}

Vector<String> CSharpLanguage::get_doc_comment_delimiters() const {
	static const Vector<String> delimiters = {
		"///", // single-line doc comment
		"/** */" // delimited doc comment
	};
	return delimiters;
}

Vector<String> CSharpLanguage::get_string_delimiters() const {
	static const Vector<String> delimiters = {
		"' '", // character literal
		"\" \"", // regular string literal
		"@\" \"" // verbatim string literal
	};
	// Generic string highlighting suffices as a workaround for now.
	return delimiters;
}

static String get_base_class_name(const String &in_base_class_name, const String in_class_name) {
	String base_class = pascal_to_pascal_case(in_base_class_name);
	if (in_class_name == base_class) {
		base_class = "Orblit." + base_class;
	}
	return base_class;
}

bool CSharpLanguage::is_using_templates() {
	return true;
}

Ref<Script> CSharpLanguage::make_template(const String &in_template, const String &in_class_name, const String &in_base_class_name) const {
	Ref<CSharpScript> scr;
	scr.instantiate();

	String class_name_no_spaces = in_class_name.replace_char(' ', '_');
	String base_class_name = get_base_class_name(in_base_class_name, class_name_no_spaces);
	String processed_template = in_template;
	processed_template = processed_template.replace("_BINDINGS_NAMESPACE_", BINDINGS_NAMESPACE)
								 .replace("_BASE_", base_class_name)
								 .replace("_CLASS_", class_name_no_spaces)
								 .replace("_TS_", _get_indentation());
	scr->set_source_code(processed_template);
	return scr;
}

Vector<ScriptLanguage::ScriptTemplate> CSharpLanguage::get_built_in_templates(const StringName &in_object) {
	Vector<ScriptLanguage::ScriptTemplate> templates;
#ifdef TOOLS_ENABLED
	for (int i = 0; i < TEMPLATES_ARRAY_SIZE; i++) {
		if (TEMPLATES[i].inherit == in_object) {
			templates.append(TEMPLATES[i]);
		}
	}
#endif
	return templates;
}

String CSharpLanguage::validate_path(const String &in_path) const {
	String class_name = in_path.get_file().get_basename();
	if (get_reserved_words().has(class_name)) {
		return RTR("Class name can't be a reserved keyword");
	}
	if (!TS->is_valid_identifier(class_name)) {
		return RTR("Class name must be a valid identifier");
	}

	return "";
}

bool CSharpLanguage::supports_builtin_mode() const {
	return false;
}

ScriptLanguage::ScriptNameCasing CSharpLanguage::preferred_file_name_casing() const {
	return SCRIPT_NAME_CASING_PASCAL_CASE;
}

#ifdef TOOLS_ENABLED
String CSharpLanguage::make_function(const String &, const String &in_name_arg, const PackedStringArray &in_args) const {
	// The make_function() API does not work for C# scripts.
	// It will always append the generated function at the very end of the script. In C#, it will break compilation by
	// appending code after the final closing bracket (either the class' or the namespace's).
	// To prevent issues, we have can_make_function() returning false, and make_function() is never implemented.
	return String();
}
#else
String CSharpLanguage::make_function(const String &, const String &, const PackedStringArray &) const {
	return String();
}
#endif

String CSharpLanguage::_get_indentation() const {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		bool use_space_indentation = GET_EDITOR_SETTING("text_editor/behavior/indent/type");

		if (use_space_indentation) {
			int indent_size = GET_EDITOR_SETTING("text_editor/behavior/indent/size");
			return String(" ").repeat(indent_size);
		}
	}
#endif
	return "\t";
}

bool CSharpLanguage::handles_global_class_type(const String &in_type_arg) const {
	return in_type_arg == get_type();
}

String CSharpLanguage::get_global_class_name(const String &in_path, String *out_base_type, String *out_icon_path, bool *out_is_abstract, bool *out_is_tool) const {
	String class_name;
	DotNetHostCache::managed_callbacks.ScriptManagerBridge_GetGlobalClassName(&in_path, out_base_type, out_icon_path, out_is_abstract, out_is_tool, &class_name);
	return class_name;
}

String CSharpLanguage::debug_get_error() const {
	return _debug_error;
}

int CSharpLanguage::debug_get_stack_level_count() const {
	if (_debug_parse_err_line >= 0) {
		return 1;
	}

	// TODO: StackTrace
	return 1;
}

int CSharpLanguage::debug_get_stack_level_line(int in_level) const {
	if (_debug_parse_err_line >= 0) {
		return _debug_parse_err_line;
	}

	// TODO: StackTrace
	return 1;
}

String CSharpLanguage::debug_get_stack_level_function(int in_level) const {
	if (_debug_parse_err_line >= 0) {
		return String();
	}

	// TODO: StackTrace
	return String();
}

String CSharpLanguage::debug_get_stack_level_source(int in_level) const {
	if (_debug_parse_err_line >= 0) {
		return _debug_parse_err_file;
	}

	// TODO: StackTrace
	return String();
}

Vector<ScriptLanguage::StackInfo> CSharpLanguage::debug_get_current_stack_info() {
	// Printing an error here will result in endless recursion, so we must be careful
	static thread_local bool _recursion_flag_ = false;
	if (_recursion_flag_) {
		return Vector<StackInfo>();
	}
	_recursion_flag_ = true;
	SCOPE_EXIT {
		_recursion_flag_ = false; // clang-format off
	}; // clang-format on

	if (!dotnet_host || !dotnet_host->is_runtime_initialized()) {
		return Vector<StackInfo>();
	}

	Vector<StackInfo> si;

	if (DotNetHostCache::orblit_api_cache_updated) {
		DotNetHostCache::managed_callbacks.DebuggingUtils_GetCurrentStackInfo(&si);
	}

	return si;
}

void CSharpLanguage::post_unsafe_reference(Object *in_obj) {
#ifdef DEBUG_ENABLED
	MutexLock lock(unsafe_object_references_lock);
	ObjectID id = in_obj->get_instance_id();
	unsafe_object_references[id]++;
#endif // DEBUG_ENABLED
}

void CSharpLanguage::pre_unsafe_unreference(Object *in_obj) {
#ifdef DEBUG_ENABLED
	MutexLock lock(unsafe_object_references_lock);
	ObjectID id = in_obj->get_instance_id();
	HashMap<ObjectID, int>::Iterator elem = unsafe_object_references.find(id);
	RETURN_IF_NULL(elem);
	if (--elem->value == 0) {
		unsafe_object_references.remove(elem);
	}
#endif // DEBUG_ENABLED
}

void CSharpLanguage::frame() {
	if (dotnet_host && dotnet_host->is_runtime_initialized() && DotNetHostCache::orblit_api_cache_updated) {
		DotNetHostCache::managed_callbacks.ScriptManagerBridge_FrameCallback();
	}
}

struct CSharpScriptDepSort {
	// Must support sorting so inheritance works properly (parent must be reloaded first)
	bool operator()(const Ref<CSharpScript> &A, const Ref<CSharpScript> &B) const {
		if (A == B) {
			// Shouldn't happen but just in case...
			return false;
		}
		const Script *I = B->get_base_script().ptr();
		while (I) {
			if (I == A.ptr()) {
				// A is a base of B
				return true;
			}

			I = I->get_base_script().ptr();
		}

		// A isn't a base of B
		return false;
	}
};

void CSharpLanguage::reload_all_scripts() {
#ifdef ORBLIT_CSHARP_HOT_RELOAD
	if (is_assembly_reloading_needed()) {
		reload_assemblies();
	}
#endif
}

void CSharpLanguage::reload_scripts(const Array &in_scripts) {
#ifdef ORBLIT_CSHARP_HOT_RELOAD
	if (is_assembly_reloading_needed()) {
		reload_assemblies();
	}
#endif
}

void CSharpLanguage::reload_tool_script(const Ref<Script> &in_script) {
	CRASH_IF(!Engine::get_singleton()->is_editor_hint());

#ifdef TOOLS_ENABLED
	get_orblitsharp_editor()->get_entity(EntityPath("HotReloadAssemblyWatcher"))->call("RestartTimer");
#endif

#ifdef ORBLIT_CSHARP_HOT_RELOAD
	if (is_assembly_reloading_needed()) {
		reload_assemblies();
	}
#endif
}

#ifdef ORBLIT_CSHARP_HOT_RELOAD
bool CSharpLanguage::is_assembly_reloading_needed() {
	RETURN_VALUE_IF_NULL(dotnet_host, false);
	if (!dotnet_host->is_runtime_initialized()) {
		return false;
	}

	String assembly_path = dotnet_host->get_project_assembly_path();

	if (!assembly_path.is_empty()) {
		if (!FileAccess::exists(assembly_path)) {
			return false; // No assembly to load
		}

		if (FileAccess::get_modified_time(assembly_path) <= dotnet_host->get_project_assembly_modified_time()) {
			return false; // Already up to date
		}
	} else {
		String assembly_name = Path::get_csharp_project_name();

		assembly_path = OrblitSharpDirs::get_res_temp_assemblies_dir()
								.path_join(assembly_name + ".dll");
		assembly_path = ProjectSettings::get_singleton()->globalize_path(assembly_path);

		if (!FileAccess::exists(assembly_path)) {
			return false; // No assembly to load
		}
	}

	return true;
}

void CSharpLanguage::reload_assemblies() {
	RETURN_IF_NULL(dotnet_host);
	if (!dotnet_host->is_runtime_initialized()) {
		return;
	}

	if (!Engine::get_singleton()->is_editor_hint()) {
		// We disable collectible assemblies in the game player, because the limitations cause
		// issues with mocking libraries. As such, we can only reload assemblies in the editor.
		return;
	}

	print_verbose(".NET: Reloading assemblies...");

	// There is no soft reloading with Mono. It's always hard reloading.

	List<Ref<CSharpScript>> scripts;

	{
		MutexLock lock(script_instances_mutex);

		for (CSharpScript &script : script_list) {
			// Do not reload scripts with only non-collectible instances to avoid disrupting event subscriptions and such.
			bool is_reloadable = script.instances.is_empty();
			for (Object *obj : script.instances) {
				CONTINUE_IF(!obj->get_script_instance());
				CSharpInstance *csi = static_cast<CSharpInstance *>(obj->get_script_instance());
				if (DotNetHostCache::managed_callbacks.GCHandleBridge_GCHandleIsTargetCollectible(csi->get_gchandle_intptr())) {
					is_reloadable = true;
					break;
				}
			}
			if (is_reloadable) {
				// Cast to CSharpScript to avoid being erased by accident.
				scripts.push_back(Ref<CSharpScript>(&script));
			}
		}
	}

	scripts.sort_custom<CSharpScriptDepSort>(); // Update in inheritance dependency order

	// Serialize managed callables
	{
		MutexLock lock(ManagedCallable::instances_mutex);

		for (ManagedCallable &managed_callable : ManagedCallable::instances) {
			CONTINUE_IF(managed_callable.delegate_handle.value == nullptr);

			if (!DotNetHostCache::managed_callbacks.GCHandleBridge_GCHandleIsTargetCollectible(managed_callable.delegate_handle)) {
				continue;
			}

			Array serialized_data;

			bool success = DotNetHostCache::managed_callbacks.DelegateUtils_TrySerializeDelegateWithGCHandle(
					managed_callable.delegate_handle, &serialized_data);

			if (success) {
				ManagedCallable::instances_pending_reload.insert(&managed_callable, serialized_data);
			} else {
				if (OS::get_singleton()->is_stdout_verbose()) {
					OS::get_singleton()->print("Failed to serialize delegate.\n");
				}

				// We failed to serialize the delegate but we still have to release it;
				// otherwise, we won't be able to unload the assembly.
				managed_callable.release_delegate_handle();
			}
		}
	}

	List<Ref<CSharpScript>> to_reload;

	// We need to keep reference instances alive during reloading
	List<Ref<RefCounted>> rc_instances;

	for (const KeyValue<Object *, CSharpScriptBinding> &E : script_bindings) {
		const CSharpScriptBinding &script_binding = E.value;
		RefCounted *rc = Object::cast_to<RefCounted>(script_binding.owner);
		if (rc) {
			rc_instances.push_back(Ref<RefCounted>(rc));
		}
	}

	// As scripts are going to be reloaded, must proceed without locking here

	for (Ref<CSharpScript> &scr : scripts) {
		// If someone removes a script from a node, deletes the script, builds, adds a script to the
		// same node, then builds again, the script might have no path and also no script_class. In
		// that case, we can't (and don't need to) reload it.
		if (scr->get_path().is_empty() && !scr->valid) {
			continue;
		}

		to_reload.push_back(scr);

		// Script::instances are deleted during managed object disposal, which happens on domain finalize.
		// Only placeholders are kept. Therefore we need to keep a copy before that happens.

		for (Object *obj : scr->instances) {
			scr->pending_reload_instances.insert(obj->get_instance_id());

			// Since this script instance wasn't a placeholder, add it to the list of placeholders
			// that will have to be eventually replaced with a script instance in case it turns into one.
			// This list is not cleared after the reload and the collected instances only leave
			// the list if the script is instantiated or if it was a tool script but becomes a
			// non-tool script in a rebuild.
			scr->pending_replace_placeholders.insert(obj->get_instance_id());

			RefCounted *rc = Object::cast_to<RefCounted>(obj);
			if (rc) {
				rc_instances.push_back(Ref<RefCounted>(rc));
			}
		}

#ifdef TOOLS_ENABLED
		for (PlaceHolderScriptInstance *instance : scr->placeholders) {
			Object *obj = instance->get_owner();
			scr->pending_reload_instances.insert(obj->get_instance_id());

			RefCounted *rc = Object::cast_to<RefCounted>(obj);
			if (rc) {
				rc_instances.push_back(Ref<RefCounted>(rc));
			}
		}
#endif

		// Save state and remove script from instances
		RBMap<ObjectID, CSharpScript::StateBackup> &owners_map = scr->pending_reload_state;

		for (Object *obj : scr->instances) {
			CONTINUE_IF(!obj->get_script_instance());

			CSharpInstance *csi = static_cast<CSharpInstance *>(obj->get_script_instance());

			// Call OnBeforeSerialize and save instance info

			CSharpScript::StateBackup state;

			Dictionary properties;

			DotNetHostCache::managed_callbacks.CSharpInstanceBridge_SerializeState(
					csi->get_gchandle_intptr(), &properties, &state.event_signals);

			for (const Variant *s = properties.next(nullptr); s != nullptr; s = properties.next(s)) {
				StringName name = *s;
				Variant value = properties[*s];
				state.properties.push_back(Pair<StringName, Variant>(name, value));
			}

			owners_map[obj->get_instance_id()] = state;
		}
	}

	// After the state of all instances is saved, clear scripts and script instances
	for (Ref<CSharpScript> &scr : scripts) {
		while (scr->instances.begin()) {
			Object *obj = *scr->instances.begin();
			obj->set_script(Ref<RefCounted>()); // Remove script and existing script instances (placeholder are not removed before domain reload)
		}

		scr->was_tool_before_reload = scr->type_info.is_tool;
		scr->_clear();
	}

	// Release the delegates that were serialized earlier.
	{
		MutexLock lock(ManagedCallable::instances_mutex);

		for (KeyValue<ManagedCallable *, Array> &kv : ManagedCallable::instances_pending_reload) {
			kv.key->release_delegate_handle();
		}
	}

	// Do domain reload
	if (dotnet_host->reload_project_assemblies() != OK) {
		// Failed to reload the scripts domain
		// Make sure to add the scripts back to their owners before returning
		for (Ref<CSharpScript> &scr : to_reload) {
			for (const KeyValue<ObjectID, CSharpScript::StateBackup> &F : scr->pending_reload_state) {
				Object *obj = ObjectRegistry::get_instance(F.key);

				if (!obj) {
					continue;
				}

				ObjectID obj_id = obj->get_instance_id();

				// Use a placeholder for now to avoid losing the state when saving a scene

				PlaceHolderScriptInstance *placeholder = scr->placeholder_instance_create(obj);
				obj->set_script_instance(placeholder);

#ifdef TOOLS_ENABLED
				// Even though build didn't fail, this tells the placeholder to keep properties and
				// it allows using property_set_fallback for restoring the state without a valid script.
				scr->placeholder_fallback_enabled = true;
#endif

				// Restore Variant properties state, it will be kept by the placeholder until the next script reloading
				for (const Pair<StringName, Variant> &G : scr->pending_reload_state[obj_id].properties) {
					placeholder->property_set_fallback(G.first, G.second, nullptr);
				}

				scr->pending_reload_state.erase(obj_id);
			}

			scr->pending_reload_instances.clear();
			scr->pending_reload_state.clear();
		}

		return;
	}

	// Add all script types to script bridge before reloading exports,
	// so typed collections can be reconstructed correctly regardless of script load order.
	for (Ref<CSharpScript> &scr : to_reload) {
		if (!scr->get_path().is_empty() && !scr->get_path().begins_with("csharp://")) {
			String script_path = scr->get_path();

			bool valid = DotNetHostCache::managed_callbacks.ScriptManagerBridge_AddScriptBridge(scr.ptr(), &script_path);

			if (valid) {
				scr->valid = true;

				CSharpScript::update_script_class_info(scr);

				// Ensure that the next call to CSharpScript::reload will refresh the exports
				scr->reload_invalidated = true;
			}
		}
	}

	List<Ref<CSharpScript>> to_reload_state;

	for (Ref<CSharpScript> &scr : to_reload) {
#ifdef TOOLS_ENABLED
		scr->exports_invalidated = true;
#endif

		if (!scr->get_path().is_empty() && !scr->get_path().begins_with("csharp://")) {
			scr->reload();

			if (!scr->valid) {
				scr->pending_reload_instances.clear();
				scr->pending_reload_state.clear();
				continue;
			}
		} else {
			bool success = DotNetHostCache::managed_callbacks.ScriptManagerBridge_TryReloadRegisteredScriptWithClass(scr.ptr());

			if (!success) {
				// Couldn't reload
				scr->pending_reload_instances.clear();
				scr->pending_reload_state.clear();
				continue;
			}
		}

		StringName native_name = scr->get_instance_base_type();

		{
			for (const ObjectID &obj_id : scr->pending_reload_instances) {
				Object *obj = ObjectRegistry::get_instance(obj_id);

				if (!obj) {
					scr->pending_reload_state.erase(obj_id);
					continue;
				}

				if (!obj->is_class(native_name)) {
					// No longer inherits the same compatible type, can't reload
					scr->pending_reload_state.erase(obj_id);
					continue;
				}

				ScriptInstance *si = obj->get_script_instance();

				// Check if the script must be instantiated or kept as a placeholder
				// when the script may not be a tool (see #65266)
				bool replace_placeholder = scr->pending_replace_placeholders.has(obj->get_instance_id());
				if (!scr->is_tool() && scr->was_tool_before_reload) {
					// The script was a tool before the rebuild so the removal was intentional.
					replace_placeholder = false;
					scr->pending_replace_placeholders.erase(obj->get_instance_id());
				}

#ifdef TOOLS_ENABLED
				if (si) {
					// If the script instance is not null, then it must be a placeholder.
					// Non-placeholder script instances are removed in orblit_icall_Object_Disposed.
					CRASH_IF(!si->is_placeholder());

					if (replace_placeholder || scr->is_tool() || ScriptSystem::is_scripting_enabled()) {
						// Replace placeholder with a script instance.

						CSharpScript::StateBackup &state_backup = scr->pending_reload_state[obj_id];

						// Backup placeholder script instance state before replacing it with a script instance.
						si->get_property_state(state_backup.properties);

						ScriptInstance *instance = scr->instance_create(obj);

						if (instance) {
							scr->placeholders.erase(static_cast<PlaceHolderScriptInstance *>(si));
							scr->pending_replace_placeholders.erase(obj->get_instance_id());
							obj->set_script_instance(instance);
						}
					}

					continue;
				}
#else
				CRASH_IF(si != nullptr);
#endif

				// Re-create the script instance.
				if (replace_placeholder || scr->is_tool() || ScriptSystem::is_scripting_enabled()) {
					// Create script instance or replace placeholder with a script instance.
					ScriptInstance *instance = scr->instance_create(obj);

					if (instance) {
						scr->pending_replace_placeholders.erase(obj->get_instance_id());
						obj->set_script_instance(instance);
						continue;
					}
				}
				// The script instance could not be instantiated or wasn't in the list of placeholders to replace.
				obj->set_script(scr);
#ifdef DEBUG_ENABLED
				// If we reached here, the instantiated script must be a placeholder.
				CRASH_IF(!obj->get_script_instance()->is_placeholder());
#endif // DEBUG_ENABLED
			}
		}

		to_reload_state.push_back(scr);
	}

	// Deserialize managed callables.
	// This is done before reloading script's internal state, so potential callables invoked in properties work.
	{
		MutexLock lock(ManagedCallable::instances_mutex);

		for (const KeyValue<ManagedCallable *, Array> &elem : ManagedCallable::instances_pending_reload) {
			ManagedCallable *managed_callable = elem.key;
			const Array &serialized_data = elem.value;

			GCHandleIntPtr delegate = { nullptr };

			bool success = DotNetHostCache::managed_callbacks.DelegateUtils_TryDeserializeDelegateWithGCHandle(
					&serialized_data, &delegate);

			if (success) {
				CONTINUE_IF(delegate.value == nullptr);
				managed_callable->delegate_handle = delegate;
			} else if (OS::get_singleton()->is_stdout_verbose()) {
				OS::get_singleton()->print("Failed to deserialize delegate\n");
			}
		}

		ManagedCallable::instances_pending_reload.clear();
	}

	for (Ref<CSharpScript> &scr : to_reload_state) {
		for (const ObjectID &obj_id : scr->pending_reload_instances) {
			Object *obj = ObjectRegistry::get_instance(obj_id);

			if (!obj) {
				scr->pending_reload_state.erase(obj_id);
				continue;
			}

			CONTINUE_IF(!obj->get_script_instance());

			CSharpScript::StateBackup &state_backup = scr->pending_reload_state[obj_id];

			CSharpInstance *csi = CAST_CSHARP_INSTANCE(obj->get_script_instance());

			if (csi) {
				Dictionary properties;

				for (const Pair<StringName, Variant> &G : state_backup.properties) {
					properties[G.first] = G.second;
				}

				// Restore serialized state and call OnAfterDeserialize.
				DotNetHostCache::managed_callbacks.CSharpInstanceBridge_DeserializeState(
						csi->get_gchandle_intptr(), &properties, &state_backup.event_signals);
			}
		}

		scr->pending_reload_instances.clear();
		scr->pending_reload_state.clear();
	}

#ifdef TOOLS_ENABLED
	// FIXME: Hack to refresh editor in order to display new properties and signals. See if there is a better alternative.
	if (Engine::get_singleton()->is_editor_hint()) {
		InspectorDock::get_inspector_singleton()->update_tree();
		SignalsDock::get_singleton()->update_lists();
	}
#endif
}
#endif

#ifdef TOOLS_ENABLED
Error CSharpLanguage::open_in_external_editor(const Ref<Script> &in_script, int in_line, int in_col) {
	return (Error)(int)get_orblitsharp_editor()->call("OpenInExternalEditor", in_script, in_line, in_col);
}

bool CSharpLanguage::overrides_external_editor() {
	return get_orblitsharp_editor()->call("OverridesExternalEditor");
}
#endif

bool CSharpLanguage::debug_break_parse(const String &in_file, int in_line, const String &in_error_arg) {
	// Not a parser error in our case, but it's still used for other type of errors
	if (EngineDebugger::is_active() && Thread::get_caller_id() == Thread::get_main_id()) {
		_debug_parse_err_line = in_line;
		_debug_parse_err_file = in_file;
		_debug_error = in_error_arg;
		EngineDebugger::get_script_debugger()->debug(this, false, true);
		return true;
	} else {
		return false;
	}
}

bool CSharpLanguage::debug_break(const String &in_error_arg, bool in_allow_continue) {
	if (EngineDebugger::is_active() && Thread::get_caller_id() == Thread::get_main_id()) {
		_debug_parse_err_line = -1;
		_debug_parse_err_file = "";
		_debug_error = in_error_arg;
		EngineDebugger::get_script_debugger()->debug(this, in_allow_continue);
		return true;
	} else {
		return false;
	}
}

#ifdef TOOLS_ENABLED
void CSharpLanguage::_editor_init_callback() {
	// Load OrblitTools and initialize OrblitSharpEditor

	int32_t interop_funcs_size = 0;
	const void **interop_funcs = orblitsharp::get_editor_interop_funcs(interop_funcs_size);

	Object *editor_plugin_obj = DotNetHost::get_singleton()->get_plugin_callbacks().LoadToolsAssemblyCallback(
			OrblitSharpDirs::get_data_editor_tools_dir().path_join("OrblitTools.dll").utf16().get_data(),
			interop_funcs, interop_funcs_size);
	CRASH_IF(editor_plugin_obj == nullptr);

	EditorPlugin *orblitsharp_editor = Object::cast_to<EditorPlugin>(editor_plugin_obj);
	CRASH_IF(orblitsharp_editor == nullptr);

	// Add plugin to EditorNode and enable it
	EditorNode::add_editor_plugin(orblitsharp_editor);
	orblitsharp_editor->enable_plugin();

	get_singleton()->orblitsharp_editor = orblitsharp_editor;
}
#endif

void CSharpLanguage::set_language_index(int in_idx_arg) {
	RETURN_IF(lang_idx != -1);
	lang_idx = in_idx_arg;
}

void CSharpLanguage::release_script_gchandle(DotNetGCHandleData &in_gchandle) {
	if (!in_gchandle.is_released()) { // Do not lock unnecessarily
		MutexLock lock(get_singleton()->script_gchandle_release_mutex);
		in_gchandle.release();
	}
}

void CSharpLanguage::release_script_gchandle_thread_safe(GCHandleIntPtr in_gchandle_to_free, DotNetGCHandleData &out_gchandle) {
	if (!out_gchandle.is_released() && out_gchandle.get_intptr() == in_gchandle_to_free) { // Do not lock unnecessarily
		MutexLock lock(get_singleton()->script_gchandle_release_mutex);
		if (!out_gchandle.is_released() && out_gchandle.get_intptr() == in_gchandle_to_free) {
			out_gchandle.release();
		}
	}
}

void CSharpLanguage::release_binding_gchandle_thread_safe(GCHandleIntPtr in_gchandle_to_free, CSharpScriptBinding &out_script_binding) {
	DotNetGCHandleData &gchandle = out_script_binding.gchandle;
	if (!gchandle.is_released() && gchandle.get_intptr() == in_gchandle_to_free) { // Do not lock unnecessarily
		MutexLock lock(get_singleton()->script_gchandle_release_mutex);
		if (!gchandle.is_released() && gchandle.get_intptr() == in_gchandle_to_free) {
			gchandle.release();
			out_script_binding.inited = false; // Here too, to be thread safe
		}
	}
}

CSharpLanguage::CSharpLanguage() {
	RETURN_IF_MSG(singleton, "C# singleton already exists.");
	singleton = this;
}

CSharpLanguage::~CSharpLanguage() {
	finalize();
	singleton = nullptr;
}

bool CSharpLanguage::setup_csharp_script_binding(CSharpScriptBinding &out_script_binding, Object *in_object) {
#ifdef DEBUG_ENABLED
	// I don't trust you
	if (in_object->get_script_instance()) {
		CSharpInstance *csharp_instance = CAST_CSHARP_INSTANCE(in_object->get_script_instance());
		CRASH_IF(csharp_instance != nullptr && !csharp_instance->is_destructing_script_instance());
	}
#endif // DEBUG_ENABLED

	StringName type_name = in_object->get_class_name();

	const ClassRegistry::ClassInfo *classinfo = ClassRegistry::classes.getptr(type_name);

	// This skipping of NativeExtension classes, as well as whatever classes are in this list of ignored types, is a
	// workaround to allow NativeExtension classes to be used from C# so long as they're only used through base classes that
	// are registered from the engine. This will likely need to be removed whenever proper support for NativeExtension
	// classes is added to C#. See #75955 for more details.
	while (classinfo && (!classinfo->exposed || classinfo->native_extension || ignored_types.has(classinfo->class_descriptor->get_name()))) {
		classinfo = classinfo->inherits_ptr;
	}

	RETURN_VALUE_IF_NULL(classinfo, false);
	type_name = classinfo->class_descriptor->get_name();

	bool parent_is_object_class = in_object->is_class(type_name);
	RETURN_VALUE_IF_MSG(!parent_is_object_class, false,
			"Type inherits from native type '" + type_name + "', so it can't be instantiated in object of type: '" + in_object->get_class() + "'.");

#ifdef DEBUG_ENABLED
	CRASH_IF(!out_script_binding.gchandle.is_released());
#endif // DEBUG_ENABLED

	GCHandleIntPtr strong_gchandle =
			DotNetHostCache::managed_callbacks.ScriptManagerBridge_CreateManagedForOrblitObjectBinding(
					&type_name, in_object);

	RETURN_VALUE_IF_NULL(strong_gchandle.value, false);

	out_script_binding.inited = true;
	out_script_binding.type_name = type_name;
	out_script_binding.gchandle = DotNetGCHandleData(strong_gchandle, dotnet_host::GCHandleType::STRONG_HANDLE);
	out_script_binding.owner = in_object;

	// Tie managed to unmanaged
	RefCounted *rc = Object::cast_to<RefCounted>(in_object);

	if (rc) {
		// Unsafe refcount increment. The managed instance also counts as a reference.
		// This way if the unmanaged world has no references to our owner
		// but the managed instance is alive, the refcount will be 1 instead of 0.
		// See: orblit_icall_RefCounted_Dtor(MonoObject *in_obj, Object *in_ptr_arg)

		rc->reference();
		CSharpLanguage::get_singleton()->post_unsafe_reference(rc);
	}

	return true;
}

RBMap<Object *, CSharpScriptBinding>::Element *CSharpLanguage::insert_script_binding(Object *in_object, const CSharpScriptBinding &in_script_binding) {
	return script_bindings.insert(in_object, in_script_binding);
}

void *CSharpLanguage::_instance_binding_create_callback(void *, void *in_instance) {
	CSharpLanguage *csharp_lang = CSharpLanguage::get_singleton();

	MutexLock lock(csharp_lang->language_bind_mutex);

	RBMap<Object *, CSharpScriptBinding>::Element *match = csharp_lang->script_bindings.find((Object *)in_instance);
	if (match) {
		return (void *)match;
	}

	CSharpScriptBinding script_binding;

	return (void *)csharp_lang->insert_script_binding((Object *)in_instance, script_binding);
}

void CSharpLanguage::_instance_binding_free_callback(void *, void *, void *in_binding) {
	CSharpLanguage *csharp_lang = CSharpLanguage::get_singleton();

	if (DotNetHost::get_singleton() == nullptr) {
#ifdef DEBUG_ENABLED
		CRASH_IF(csharp_lang && !csharp_lang->script_bindings.is_empty());
#endif // DEBUG_ENABLED
	   // Mono runtime finalized, all the gchandle bindings were already released
		return;
	}

	if (csharp_lang->finalizing) {
		return; // inside CSharpLanguage::finish(), all the gchandle bindings are released there
	}

	{
		MutexLock lock(csharp_lang->language_bind_mutex);

		RBMap<Object *, CSharpScriptBinding>::Element *data = (RBMap<Object *, CSharpScriptBinding>::Element *)in_binding;

		CSharpScriptBinding &script_binding = data->value();

		if (script_binding.inited) {
			// Set the native instance field to IntPtr.Zero, if not yet garbage collected.
			// This is done to avoid trying to dispose the native instance from Dispose(bool).
			DotNetHostCache::managed_callbacks.ScriptManagerBridge_SetOrblitObjectPtr(
					script_binding.gchandle.get_intptr(), nullptr);

			script_binding.gchandle.release();
			script_binding.inited = false;
		}

		csharp_lang->script_bindings.erase(data);
	}
}

NativeExtensionBool CSharpLanguage::_instance_binding_reference_callback(void *in_token, void *in_binding, NativeExtensionBool in_reference) {
	// Instance bindings callbacks can only be called if the C# language is available.
	// Failing this assert usually means that we didn't clear the instance binding in some Object
	// and the C# language has already been finalized.
	ASSERT_IN_DEV_BUILD(CSharpLanguage::get_singleton() != nullptr);

	CRASH_IF(!in_binding);

	CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)in_binding)->get();

	RefCounted *rc_owner = Object::cast_to<RefCounted>(script_binding.owner);

#ifdef DEBUG_ENABLED
	CRASH_IF(!rc_owner);
#endif // DEBUG_ENABLED

	DotNetGCHandleData &gchandle = script_binding.gchandle;

	int refcount = rc_owner->get_reference_count();

	if (!script_binding.inited) {
		return refcount == 0;
	}

	if (in_reference) {
		// Refcount incremented
		if (refcount > 1 && gchandle.is_weak()) { // The managed side also holds a reference, hence 1 instead of 0
			// The reference count was increased after the managed side was the only one referencing our owner.
			// This means the owner is being referenced again by the unmanaged side,
			// so the owner must hold the managed side alive again to avoid it from being GCed.

			// Release the current weak handle and replace it with a strong handle.

			GCHandleIntPtr old_gchandle = gchandle.get_intptr();
			gchandle.handle = { nullptr }; // No longer owns the handle (released by swap function)

			GCHandleIntPtr new_gchandle = { nullptr };
			bool create_weak = false;
			bool target_alive = DotNetHostCache::managed_callbacks.ScriptManagerBridge_SwapGCHandleForType(
					old_gchandle, &new_gchandle, create_weak);

			if (!target_alive) {
				return false; // Called after the managed side was collected, so nothing to do here
			}

			gchandle = DotNetGCHandleData(new_gchandle, dotnet_host::GCHandleType::STRONG_HANDLE);
		}

		return false;
	} else {
		// Refcount decremented
		if (refcount == 1 && !gchandle.is_released() && !gchandle.is_weak()) { // The managed side also holds a reference, hence 1 instead of 0
			// If owner owner is no longer referenced by the unmanaged side,
			// the managed instance takes responsibility of deleting the owner when GCed.

			// Release the current strong handle and replace it with a weak handle.

			GCHandleIntPtr old_gchandle = gchandle.get_intptr();
			gchandle.handle = { nullptr }; // No longer owns the handle (released by swap function)

			GCHandleIntPtr new_gchandle = { nullptr };
			bool create_weak = true;
			bool target_alive = DotNetHostCache::managed_callbacks.ScriptManagerBridge_SwapGCHandleForType(
					old_gchandle, &new_gchandle, create_weak);

			if (!target_alive) {
				return refcount == 0; // Called after the managed side was collected, so nothing to do here
			}

			gchandle = DotNetGCHandleData(new_gchandle, dotnet_host::GCHandleType::WEAK_HANDLE);

			return false;
		}

		return refcount == 0;
	}
}

void *CSharpLanguage::get_instance_binding(Object *in_object) {
	return in_object->get_instance_binding(get_singleton(), &_instance_binding_callbacks);
}

void *CSharpLanguage::get_instance_binding_with_setup(Object *in_object) {
	void *binding = get_instance_binding(in_object);

	// Initially this was in `_instance_binding_create_callback`. However, after the new instance
	// binding re-write it was resulting in a deadlock in `_instance_binding_reference`, as
	// `setup_csharp_script_binding` may call `reference()`. It was moved here outside to fix that.

	if (binding) {
		CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)binding)->value();

		if (!script_binding.inited) {
			MutexLock lock(CSharpLanguage::get_singleton()->get_language_bind_mutex());

			if (!script_binding.inited) { // Another thread may have set it up
				CSharpLanguage::get_singleton()->setup_csharp_script_binding(script_binding, in_object);
			}
		}
	}

	return binding;
}

void *CSharpLanguage::get_existing_instance_binding(Object *in_object) {
#ifdef DEBUG_ENABLED
	CRASH_IF(in_object->has_instance_binding(in_object));
#endif // DEBUG_ENABLED
	return get_instance_binding(in_object);
}

bool CSharpLanguage::has_instance_binding(Object *in_object) {
	return in_object->has_instance_binding(get_singleton());
}
void CSharpLanguage::tie_native_managed_to_unmanaged(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged, const StringName *in_native_name, bool in_ref_counted) {
	// This method should not fail

	CRASH_IF(!in_unmanaged);

	// All mono objects created from the managed world (e.g.: 'new Player()')
	// need to have a CSharpScript in order for their methods to be callable from the unmanaged side

	RefCounted *rc = Object::cast_to<RefCounted>(in_unmanaged);

	CRASH_IF(in_ref_counted != (bool)rc);

	DotNetGCHandleData gchandle = DotNetGCHandleData(in_gchandle_intptr,
			in_ref_counted ? dotnet_host::GCHandleType::WEAK_HANDLE : dotnet_host::GCHandleType::STRONG_HANDLE);

	// If it's just a wrapper Orblit class and not a custom inheriting class, then attach a
	// script binding instead. One of the advantages of this is that if a script is attached
	// later and it's not a C# script, then the managed object won't have to be disposed.
	// Another reason for doing this is that this instance could outlive CSharpLanguage, which would
	// be problematic when using a script.

	if (in_ref_counted) {
		// Unsafe refcount increment. The managed instance also counts as a reference.
		// This way if the unmanaged world has no references to our owner
		// but the managed instance is alive, the refcount will be 1 instead of 0.
		// See: orblit_icall_RefCounted_Dtor(MonoObject *in_obj, Object *in_ptr_arg)

		// May not me referenced yet, so we must use init_ref() instead of reference()
		if (rc->init_ref()) {
			CSharpLanguage::get_singleton()->post_unsafe_reference(rc);
		}
	}

	// The object was just created, no script instance binding should have been attached
	CRASH_IF(CSharpLanguage::has_instance_binding(in_unmanaged));

	void *binding = CSharpLanguage::get_singleton()->get_instance_binding(in_unmanaged);

	CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)binding)->value();
	script_binding.inited = true;
	script_binding.type_name = *in_native_name;
	script_binding.gchandle = gchandle;
	script_binding.owner = in_unmanaged;
}

void CSharpLanguage::tie_user_managed_to_unmanaged(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged, Ref<CSharpScript> *in_script, bool in_ref_counted) {
	// This method should not fail

	Ref<CSharpScript> script = *in_script;
	// We take care of destructing this reference here, so the managed code won't need to do another P/Invoke call
	in_script->~Ref();

	CRASH_IF(!in_unmanaged);

	// All mono objects created from the managed world (e.g.: 'new Player()')
	// need to have a CSharpScript in order for their methods to be callable from the unmanaged side

	RefCounted *rc = Object::cast_to<RefCounted>(in_unmanaged);

	CRASH_IF(in_ref_counted != (bool)rc);

	DotNetGCHandleData gchandle = DotNetGCHandleData(in_gchandle_intptr,
			in_ref_counted ? dotnet_host::GCHandleType::WEAK_HANDLE : dotnet_host::GCHandleType::STRONG_HANDLE);

	CRASH_IF(script.is_null());

	CSharpInstance *csharp_instance = CSharpInstance::create_for_managed_type(in_unmanaged, script.ptr(), gchandle);

	in_unmanaged->set_script_instance(csharp_instance);

	csharp_instance->connect_event_signals();
}

void CSharpLanguage::tie_managed_to_unmanaged_with_pre_setup(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged) {
	// This method should not fail

	CRASH_IF(!in_unmanaged);

	CSharpInstance *instance = CAST_CSHARP_INSTANCE(in_unmanaged->get_script_instance());

	if (!instance) {
		// Native bindings don't need post-setup
		return;
	}

	CRASH_IF(!instance->gchandle.is_released());

	// Tie managed to unmanaged
	instance->gchandle = DotNetGCHandleData(in_gchandle_intptr, dotnet_host::GCHandleType::STRONG_HANDLE);

	if (instance->base_ref_counted) {
		instance->_reference_owner_unsafe(); // Here, after assigning the gchandle (for the refcount_incremented callback)
	}

	{
		MutexLock lock(CSharpLanguage::get_singleton()->get_script_instances_mutex());
		// instances is a set, so it's safe to insert multiple times (e.g.: from _internal_new_managed)
		instance->script->instances.insert(instance->owner);
	}

	instance->connect_event_signals();
}

CSharpInstance *CSharpInstance::create_for_managed_type(Object *in_owner, CSharpScript *in_script, const DotNetGCHandleData &in_gchandle) {
	CSharpInstance *instance = heap_new(CSharpInstance(Ref<CSharpScript>(in_script)));

	RefCounted *rc = Object::cast_to<RefCounted>(in_owner);

	instance->base_ref_counted = rc != nullptr;
	instance->owner = in_owner;
	instance->gchandle = in_gchandle;

	if (instance->base_ref_counted) {
		instance->_reference_owner_unsafe();
	}

	{
		MutexLock lock(CSharpLanguage::get_singleton()->get_script_instances_mutex());
		in_script->instances.insert(in_owner);
	}

	return instance;
}

Object *CSharpInstance::get_owner() {
	return owner;
}

bool CSharpInstance::set(const StringName &in_name_arg, const Variant &in_value) {
	RETURN_VALUE_IF(script.is_null(), false);

	const CSharpScript::PropertyTrampolines *trampolines = script->property_trampolines.getptr(in_name_arg);
	if (trampolines) {
		if (trampolines->setter.function_pointer == nullptr) {
			return false;
		}
		return DotNetHostCache::managed_callbacks.CSharpInstanceBridge_SetViaTrampoline(
				trampolines->setter, gchandle.get_intptr(), &in_value);
	}

	if (unlikely(script->should_fallback_to_legacy_trampolines)) {
		// The legacy CSharpInstanceBridge.Set already calls "_set" as a last resort,
		// so don't continue after this branch.
		return DotNetHostCache::managed_callbacks.CSharpInstanceBridge_Set(
				gchandle.get_intptr(), &in_name_arg, &in_value);
	}

	if (has_method(CACHED_NAME("_set"))) {
		Callable::CallError call_error;
		const Variant name_arg = in_name_arg;
		const Variant *args[2]{ &name_arg, &in_value };
		const Variant ret = _callp(CACHED_NAME("_set"), args, 2, call_error);

		if (ret.get_type() == Variant::NIL || call_error.error != Callable::CallError::CALL_OK) {
			return false;
		}

		return true;
	}

	return false;
}

bool CSharpInstance::get(const StringName &in_name_arg, Variant &out_ret) const {
	RETURN_VALUE_IF(script.is_null(), false);

	const CSharpScript::PropertyTrampolines *trampolines = script->property_trampolines.getptr(in_name_arg);
	if (trampolines) {
		if (trampolines->getter.function_pointer == nullptr) {
			return false;
		}

		Variant ret_value;
		if (likely(DotNetHostCache::managed_callbacks.CSharpInstanceBridge_GetViaTrampoline(
					trampolines->getter, gchandle.get_intptr(), &ret_value))) {
			out_ret = ret_value;
			return true;
		}

		return false;
	}

	if (unlikely(script->should_fallback_to_legacy_trampolines)) {
		// The legacy CSharpInstanceBridge.Get already handles signal and method objects,
		// and calls "_get" as a last resort, so don't continue after this branch.

		Variant ret_value;
		if (DotNetHostCache::managed_callbacks.CSharpInstanceBridge_Get(gchandle.get_intptr(), &in_name_arg, &ret_value)) {
			out_ret = ret_value;
			return true;
		}

		return false;
	}

	for (const KeyValue<CSharpScript::SignalKey, orblitsharp::RaiseSignalTrampoline> &kvp : script->raise_signal_trampolines) {
		if (kvp.key.name == in_name_arg) {
			out_ret = Signal(owner->get_instance_id(), in_name_arg);
			return true;
		}
	}

	if (script->_has_method_mapping_to_proxy_include_base(in_name_arg)) {
		out_ret = Callable(owner->get_instance_id(), in_name_arg);
		return true;
	}

	if (has_method(CACHED_NAME("_get"))) {
		Callable::CallError call_error;
		const Variant name_arg = in_name_arg;
		const Variant *args[1]{ &name_arg };
		const Variant ret = _callp(CACHED_NAME("_get"), args, 1, call_error);

		if (ret.get_type() == Variant::NIL || call_error.error != Callable::CallError::CALL_OK) {
			out_ret = Variant();
			return false;
		}

		out_ret = ret;
		return true;
	}

	return false;
}

void CSharpInstance::get_property_list(List<PropertyInfo> *out_properties) const {
	List<PropertyInfo> props;
	RETURN_IF(script.is_null());
#ifdef TOOLS_ENABLED
	for (const PropertyInfo &prop : script->exported_members_cache) {
		props.push_back(prop);
	}
#else
	for (const KeyValue<StringName, PropertyInfo> &E : script->member_info) {
		props.push_front(E.value);
	}
#endif

	for (PropertyInfo &prop : props) {
		validate_property(prop);
		out_properties->push_back(prop);
	}

	// Call _get_property_list

	StringName method = CACHED_NAME("_get_property_list");

	Callable::CallError call_error;
	Variant ret = _callp(method, nullptr, 0, call_error);

	// CALL_ERROR_INVALID_METHOD would simply mean it was not overridden
	if (call_error.error != Callable::CallError::CALL_ERROR_INVALID_METHOD) {
		if (call_error.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR("Error calling '_get_property_list': " + Variant::get_call_error_text(method, nullptr, 0, call_error));
		} else {
			Array array = ret;
			for (int i = 0, size = array.size(); i < size; i++) {
				out_properties->push_back(PropertyInfo::from_dict(array.get(i)));
			}
		}
	}

	CSharpScript *top = script.ptr()->base_script.ptr();
	while (top != nullptr) {
		props.clear();
#ifdef TOOLS_ENABLED
		for (const PropertyInfo &prop : top->exported_members_cache) {
			props.push_back(prop);
		}
#else
		for (const KeyValue<StringName, PropertyInfo> &E : top->member_info) {
			props.push_front(E.value);
		}
#endif

		for (PropertyInfo &prop : props) {
			validate_property(prop);
			out_properties->push_back(prop);
		}

		top = top->base_script.ptr();
	}
}

Variant::Type CSharpInstance::get_property_type(const StringName &in_name_arg, bool *out_is_valid) const {
	if (script->member_info.has(in_name_arg)) {
		if (out_is_valid) {
			*out_is_valid = true;
		}
		return script->member_info[in_name_arg].type;
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}

	return Variant::NIL;
}

bool CSharpInstance::property_can_revert(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(script.is_null(), false);

	Variant name_arg = in_name_arg;
	const Variant *args[1] = { &name_arg };

	Callable::CallError call_error;
	Variant ret = _callp(CACHED_NAME("_property_can_revert"), args, 1, call_error);

	if (call_error.error != Callable::CallError::CALL_OK) {
		return false;
	}

	return ret;
}

void CSharpInstance::validate_property(PropertyInfo &in_property) const {
	RETURN_IF(script.is_null());

	Variant property_arg = (Dictionary)in_property;
	const Variant *args[1] = { &property_arg };

	Callable::CallError call_error;
	_callp(CACHED_NAME("_validate_property"), args, 1, call_error);

	if (call_error.error != Callable::CallError::CALL_OK) {
		return;
	}

	in_property = PropertyInfo::from_dict(property_arg);
}

bool CSharpInstance::property_get_revert(const StringName &in_name_arg, Variant &out_ret) const {
	RETURN_VALUE_IF(script.is_null(), false);

	Variant name_arg = in_name_arg;
	const Variant *args[1] = { &name_arg };

	Callable::CallError call_error;
	Variant ret = _callp(CACHED_NAME("_property_get_revert"), args, 1, call_error);

	if (call_error.error != Callable::CallError::CALL_OK) {
		return false;
	}

	out_ret = ret;
	return true;
}

void CSharpInstance::get_method_list(List<MethodInfo> *out_list) const {
	if (!script->is_script_valid() || !script->valid) {
		return;
	}

	script->get_script_method_list(out_list);
}

bool CSharpInstance::has_method(const StringName &in_method) const {
	if (script.is_null()) {
		return false;
	}

	if (!DotNetHostCache::orblit_api_cache_updated) {
		return false;
	}

	if (script->_has_method_mapping_to_proxy_include_base(in_method)) {
		return true;
	}

	if (likely(!script->should_fallback_to_legacy_trampolines)) {
		return false;
	}

	return DotNetHostCache::managed_callbacks.CSharpInstanceBridge_HasMethodUnknownParams(
			gchandle.get_intptr(), &in_method);
}

int CSharpInstance::get_method_argument_count(const StringName &in_method, bool *out_is_valid) const {
	if (!script->is_script_valid() || !script->valid) {
		if (out_is_valid) {
			*out_is_valid = false;
		}
		return 0;
	}

	const CSharpScript *top = script.ptr();
	while (top != nullptr) {
		for (const CSharpScript::CSharpMethodInfo &E : top->methods) {
			if (E.name == in_method) {
				if (out_is_valid) {
					*out_is_valid = true;
				}
				return E.method_info.arguments.size();
			}
		}

		top = top->base_script.ptr();
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}
	return 0;
}

Variant CSharpInstance::_callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) const {
	RETURN_VALUE_IF(script.is_null(), Variant());

	const CSharpScript::MethodKey method_key{ in_method, in_argcount };

	const orblitsharp::MethodTrampoline *trampoline = script->method_trampolines.getptr(method_key);
	if (trampoline != nullptr) {
		Variant ret;
		DotNetHostCache::managed_callbacks.CSharpInstanceBridge_CallViaTrampoline(
				*trampoline, gchandle.get_intptr(), in_args, in_argcount, &out_error_arg, &ret);
		if (likely(out_error_arg.error == Callable::CallError::CALL_OK)) {
			return ret;
		}
		return Variant();
	}

	if (likely(!script->should_fallback_to_legacy_trampolines)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return Variant();
	}

	Variant ret;
	DotNetHostCache::managed_callbacks.CSharpInstanceBridge_Call(
			gchandle.get_intptr(), &in_method, in_args, in_argcount, &out_error_arg, &ret);

	return ret;
}

Variant CSharpInstance::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	return _callp(in_method, in_args, in_argcount, out_error_arg);
}

void CSharpInstance::raise_event_signal(const StringName &in_event_signal_name, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) const {
	bool owner_is_null = false;

	const orblitsharp::RaiseSignalTrampoline *trampoline = script->raise_signal_trampolines.getptr(
			CSharpScript::SignalKey{ in_event_signal_name, in_argcount });
	if (trampoline) {
		Callable::CallError call_error;
		DotNetHostCache::managed_callbacks.ScriptManagerBridge_RaiseEventSignalViaTrampoline(
				*trampoline, gchandle.get_intptr(), in_args, in_argcount, &call_error, &owner_is_null);

		if (call_error.error != Callable::CallError::CALL_OK) {
			// TODO: This is ignored for now, just in case. It's unlikely to cause regressions, so consider returning it.
			(void)call_error;
		}

		if (unlikely(owner_is_null)) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
		} else {
			out_error_arg.error = Callable::CallError::CALL_OK;
		}

		return;
	}

	if (likely(!script->should_fallback_to_legacy_trampolines)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return;
	}

	DotNetHostCache::managed_callbacks.ScriptManagerBridge_RaiseEventSignal(
			gchandle.get_intptr(), &in_event_signal_name,
			in_args, in_argcount, &owner_is_null);

	if (unlikely(owner_is_null)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
	} else {
		out_error_arg.error = Callable::CallError::CALL_OK;
	}
}

bool CSharpInstance::_reference_owner_unsafe() {
#ifdef DEBUG_ENABLED
	CRASH_IF(!base_ref_counted);
	CRASH_IF(owner == nullptr);
	CRASH_IF(unsafe_referenced); // already referenced
#endif // DEBUG_ENABLED

	// Unsafe refcount increment. The managed instance also counts as a reference.
	// This way if the unmanaged world has no references to our owner
	// but the managed instance is alive, the refcount will be 1 instead of 0.
	// See: _unreference_owner_unsafe()

	// May not be referenced yet, so we must use init_ref() instead of reference()
	if (static_cast<RefCounted *>(owner)->init_ref()) {
		CSharpLanguage::get_singleton()->post_unsafe_reference(owner);
		unsafe_referenced = true;
	}

	return unsafe_referenced;
}

bool CSharpInstance::_unreference_owner_unsafe() {
#ifdef DEBUG_ENABLED
	CRASH_IF(!base_ref_counted);
	CRASH_IF(owner == nullptr);
#endif // DEBUG_ENABLED

	if (!unsafe_referenced) {
		return false; // Already unreferenced
	}

	unsafe_referenced = false;

	// Called from CSharpInstance::mono_object_disposed() or ~CSharpInstance()

	// Unsafe refcount decrement. The managed instance also counts as a reference.
	// See: _reference_owner_unsafe()

	// Destroying the owner here means self destructing, so we defer the owner destruction to the caller.
	CSharpLanguage::get_singleton()->pre_unsafe_unreference(owner);
	return static_cast<RefCounted *>(owner)->unreference();
}

bool CSharpInstance::_internal_new_managed() {
	CSharpLanguage::get_singleton()->release_script_gchandle(gchandle);

	RETURN_VALUE_IF_NULL(owner, false);
	RETURN_VALUE_IF(script.is_null(), false);
	RETURN_VALUE_IF(!script->can_instantiate(), false);

	bool ok = DotNetHostCache::managed_callbacks.ScriptManagerBridge_CreateManagedForOrblitObjectScriptInstance(
			script.ptr(), owner, nullptr, 0);

	if (!ok) {
		// Important to clear this before destroying the script instance here
		script = Ref<CSharpScript>();
		owner = nullptr;

		return false;
	}

	CRASH_IF(gchandle.is_released());

	return true;
}

void CSharpInstance::mono_object_disposed(GCHandleIntPtr in_gchandle_to_free) {
	// Must make sure event signals are not left dangling
	disconnect_event_signals();

#ifdef DEBUG_ENABLED
	CRASH_IF(base_ref_counted);
	CRASH_IF(gchandle.is_released());
#endif // DEBUG_ENABLED
	CSharpLanguage::get_singleton()->release_script_gchandle_thread_safe(in_gchandle_to_free, gchandle);
}

void CSharpInstance::mono_object_disposed_baseref(GCHandleIntPtr in_gchandle_to_free, bool in_is_finalizer, bool &out_delete_owner, bool &out_remove_script_instance) {
#ifdef DEBUG_ENABLED
	CRASH_IF(!base_ref_counted);
	CRASH_IF(gchandle.is_released());
#endif // DEBUG_ENABLED

	// Must make sure event signals are not left dangling
	disconnect_event_signals();

	out_remove_script_instance = false;

	if (_unreference_owner_unsafe()) {
		// Safe to self destruct here with heap_delete(owner), but it's deferred to the caller to prevent future mistakes.
		out_delete_owner = true;
	} else {
		out_delete_owner = false;
		CSharpLanguage::get_singleton()->release_script_gchandle_thread_safe(in_gchandle_to_free, gchandle);

		if (!in_is_finalizer) {
			// If the native instance is still alive and Dispose() was called
			// (instead of the finalizer), then we remove the script instance.
			out_remove_script_instance = true;
			// TODO: Last usage of 'is_finalizing_scripts_domain'. It should be replaced with a check to determine if the load context is being unloaded.
		} else if (!DotNetHost::get_singleton()->is_finalizing_scripts_domain()) {
			// If the native instance is still alive and this is called from the finalizer,
			// then it was referenced from another thread before the finalizer could
			// unreference and delete it, so we want to keep it.
			// GC.ReRegisterForFinalize(this) is not safe because the objects referenced by 'this'
			// could have already been collected. Instead we will create a new managed instance here.
			if (!_internal_new_managed()) {
				out_remove_script_instance = true;
			}
		}
	}
}

void CSharpInstance::connect_event_signals() {
	const CSharpScript *top = script.ptr();
	while (top != nullptr && top->valid) {
		for (const CSharpScript::EventSignalInfo &signal : top->event_signals) {
			String signal_name = signal.name;

			// TODO: Use pooling for ManagedCallable instances.
			EventSignalCallable *event_signal_callable = heap_new(EventSignalCallable(owner, signal_name));

			Callable callable(event_signal_callable);
			connected_event_signals.push_back(callable);
			owner->connect(signal_name, callable);
		}
		top = top->base_script.ptr();
	}
}

void CSharpInstance::disconnect_event_signals() {
	for (const Callable &callable : connected_event_signals) {
		const EventSignalCallable *event_signal_callable = static_cast<const EventSignalCallable *>(callable.get_custom());
		owner->disconnect(event_signal_callable->get_signal(), callable);
	}

	connected_event_signals.clear();
}

void CSharpInstance::refcount_incremented() {
#ifdef DEBUG_ENABLED
	CRASH_IF(!base_ref_counted);
	CRASH_IF(owner == nullptr);
#endif // DEBUG_ENABLED

	RefCounted *rc_owner = Object::cast_to<RefCounted>(owner);

	if (rc_owner->get_reference_count() > 1 && gchandle.is_weak()) { // The managed side also holds a reference, hence 1 instead of 0
		// The reference count was increased after the managed side was the only one referencing our owner.
		// This means the owner is being referenced again by the unmanaged side,
		// so the owner must hold the managed side alive again to avoid it from being GCed.

		// Release the current weak handle and replace it with a strong handle.

		GCHandleIntPtr old_gchandle = gchandle.get_intptr();
		gchandle.handle = { nullptr }; // No longer owns the handle (released by swap function)

		GCHandleIntPtr new_gchandle = { nullptr };
		bool create_weak = false;
		bool target_alive = DotNetHostCache::managed_callbacks.ScriptManagerBridge_SwapGCHandleForType(
				old_gchandle, &new_gchandle, create_weak);

		if (!target_alive) {
			return; // Called after the managed side was collected, so nothing to do here
		}

		gchandle = DotNetGCHandleData(new_gchandle, dotnet_host::GCHandleType::STRONG_HANDLE);
	}
}

bool CSharpInstance::refcount_decremented() {
#ifdef DEBUG_ENABLED
	CRASH_IF(!base_ref_counted);
	CRASH_IF(owner == nullptr);
#endif // DEBUG_ENABLED

	RefCounted *rc_owner = Object::cast_to<RefCounted>(owner);

	int refcount = rc_owner->get_reference_count();

	if (refcount == 1 && !gchandle.is_weak()) { // The managed side also holds a reference, hence 1 instead of 0
		// If owner owner is no longer referenced by the unmanaged side,
		// the managed instance takes responsibility of deleting the owner when GCed.

		// Release the current strong handle and replace it with a weak handle.

		GCHandleIntPtr old_gchandle = gchandle.get_intptr();
		gchandle.handle = { nullptr }; // No longer owns the handle (released by swap function)

		GCHandleIntPtr new_gchandle = { nullptr };
		bool create_weak = true;
		bool target_alive = DotNetHostCache::managed_callbacks.ScriptManagerBridge_SwapGCHandleForType(
				old_gchandle, &new_gchandle, create_weak);

		if (!target_alive) {
			return refcount == 0; // Called after the managed side was collected, so nothing to do here
		}

		gchandle = DotNetGCHandleData(new_gchandle, dotnet_host::GCHandleType::WEAK_HANDLE);

		return false;
	}

	ref_dying = (refcount == 0);

	return ref_dying;
}

const Variant CSharpInstance::get_rpc_config() const {
	return script->get_rpc_config();
}

void CSharpInstance::notification(int in_notification, bool in_reversed) {
	if (in_notification == Object::NOTIFICATION_PREDELETE) {
		if (base_ref_counted) {
			// At this point, Dispose() was already called (manually or from the finalizer).
			// The RefCounted wouldn't have reached 0 otherwise, since the managed side
			// references it and Dispose() needs to be called to release it.
			// However, this means C# RefCounted scripts can't receive NOTIFICATION_PREDELETE, but
			// this is the case for any script language that frees from the managed side.
			return;
		}
	} else if (in_notification == Object::NOTIFICATION_PREDELETE_CLEANUP) {
		// When NOTIFICATION_PREDELETE_CLEANUP is sent, we also take the chance to call Dispose().
		// It's safe to call Dispose() multiple times and NOTIFICATION_PREDELETE_CLEANUP is guaranteed
		// to be sent at least once, which happens right before the call to the destructor.

		predelete_notified = true;

		if (base_ref_counted) {
			// At this point, Dispose() was already called (manually or from the finalizer).
			// The RefCounted wouldn't have reached 0 otherwise, since the managed side
			// references it and Dispose() needs to be called to release it.
			return;
		}

		// NOTIFICATION_PREDELETE_CLEANUP is not sent to scripts.
		// After calling Dispose() the C# instance can no longer be used,
		// so it should be the last thing we do.
		DotNetHostCache::managed_callbacks.CSharpInstanceBridge_CallDispose(
				gchandle.get_intptr(), /* okIfNull */ false);

		return;
	}

	_call_notification(in_notification, in_reversed);
}

void CSharpInstance::_call_notification(int in_notification, bool in_reversed) const {
	Variant arg = in_notification;
	const Variant *args[1] = { &arg };

	Callable::CallError call_error;
	_callp(CACHED_NAME("_notification"), args, 1, call_error);
}

String CSharpInstance::to_string(bool *out_valid) {
	String res;
	bool valid;

	DotNetHostCache::managed_callbacks.CSharpInstanceBridge_CallToString(
			gchandle.get_intptr(), &res, &valid);

	if (out_valid) {
		*out_valid = valid;
	}

	return res;
}

Script *CSharpInstance::get_script() const {
	return *script;
}

ScriptLanguage *CSharpInstance::get_language() {
	return CSharpLanguage::get_singleton();
}

CSharpInstance::CSharpInstance(const Ref<CSharpScript> &in_script) :
		script(in_script) {
}

CSharpInstance::~CSharpInstance() {
	destructing_script_instance = true;

	// Must make sure event signals are not left dangling
	disconnect_event_signals();

	if (!gchandle.is_released()) {
		if (!predelete_notified && !ref_dying) {
			// This destructor is not called from the owners destructor.
			// This could be being called from the owner's set_script_instance method,
			// meaning this script is being replaced with another one. If this is the case,
			// we must call Dispose here, because Dispose calls owner->set_script_instance(nullptr)
			// and that would mess up with the new script instance if called later.

			DotNetHostCache::managed_callbacks.CSharpInstanceBridge_CallDispose(
					gchandle.get_intptr(), /* okIfNull */ true);
		}

		gchandle.release(); // Make sure the gchandle is released
	}

	// If not being called from the owner's destructor, and we still hold a reference to the owner
	if (base_ref_counted && !ref_dying && owner && unsafe_referenced) {
		// The owner's script or script instance is being replaced (or removed)

		// Transfer ownership to an "instance binding"

		RefCounted *rc_owner = static_cast<RefCounted *>(owner);

		// We will unreference the owner before referencing it again, so we need to keep it alive
		Ref<RefCounted> scope_keep_owner_alive(rc_owner);
		(void)scope_keep_owner_alive;

		// Unreference the owner here, before the new "instance binding" references it.
		// Otherwise, the unsafe reference debug checks will incorrectly detect a bug.
		bool die = _unreference_owner_unsafe();
		CRASH_IF(die); // `owner_keep_alive` holds a reference, so it can't die

		void *data = CSharpLanguage::get_instance_binding_with_setup(owner);
		CRASH_IF(data == nullptr);
		CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->get();
		CRASH_IF(!script_binding.inited);

#ifdef DEBUG_ENABLED
		// The "instance binding" holds a reference so the refcount should be at least 2 before `scope_keep_owner_alive` goes out of scope
		CRASH_IF(rc_owner->get_reference_count() <= 1);
#endif // DEBUG_ENABLED
	}

	if (script.is_valid() && owner) {
		MutexLock lock(CSharpLanguage::get_singleton()->script_instances_mutex);

#ifdef DEBUG_ENABLED
		// CSharpInstance must not be created unless it's going to be added to the list for sure
		HashSet<Object *>::Iterator match = script->instances.find(owner);
		CRASH_IF(!match);
		script->instances.remove(match);
#else
		script->instances.erase(owner);
#endif // DEBUG_ENABLED
	}
}

#ifdef TOOLS_ENABLED
void CSharpScript::_placeholder_erased(PlaceHolderScriptInstance *in_placeholder) {
	placeholders.erase(in_placeholder);
}
#endif

#ifdef TOOLS_ENABLED
void CSharpScript::_update_exports_values(HashMap<StringName, Variant> &values, List<PropertyInfo> &propnames) {
	for (const KeyValue<StringName, Variant> &E : exported_members_defval_cache) {
		values[E.key] = E.value;
	}

	for (const PropertyInfo &prop_info : exported_members_cache) {
		propnames.push_back(prop_info);
	}

	if (base_script.is_valid()) {
		base_script->_update_exports_values(values, propnames);
	}
}
#endif

void ORBLIT_CLR_STDCALL CSharpScript::_add_property_info_list_callback(CSharpScript *in_script, const String *in_current_class_name, void *in_props, int32_t in_count) {
	DotNetHostCache::orblitsharp_property_info *props = (DotNetHostCache::orblitsharp_property_info *)in_props;

#ifdef TOOLS_ENABLED
	in_script->exported_members_cache.push_back(PropertyInfo(
			Variant::NIL, in_script->type_info.class_name, PROPERTY_HINT_NONE,
			in_script->get_path(), PROPERTY_USAGE_CATEGORY));
#endif

	for (int i = 0; i < in_count; i++) {
		const DotNetHostCache::orblitsharp_property_info &prop = props[i];

		StringName name = *reinterpret_cast<const StringName *>(&prop.name);
		String hint_string = *reinterpret_cast<const String *>(&prop.hint_string);

		StringName class_name;
		const StringName *class_name_ptr = reinterpret_cast<const StringName *>(prop.class_name);
		if (class_name_ptr != nullptr) {
			class_name = *class_name_ptr;
		}

		PropertyInfo pinfo(prop.type, name, prop.hint, hint_string, prop.usage, class_name);

		in_script->member_info[name] = pinfo;

		if (prop.exported) {
#ifdef TOOLS_ENABLED
			in_script->exported_members_cache.push_back(pinfo);
#endif

#if defined(TOOLS_ENABLED) || defined(DEBUG_ENABLED)
			in_script->exported_members_names.insert(name);
#endif // DEBUG_ENABLED
		}
	}
}

#ifdef TOOLS_ENABLED
void ORBLIT_CLR_STDCALL CSharpScript::_add_property_default_values_callback(CSharpScript *in_script, void *in_def_vals, int32_t in_count) {
	DotNetHostCache::orblitsharp_property_def_val_pair *def_vals = (DotNetHostCache::orblitsharp_property_def_val_pair *)in_def_vals;

	for (int i = 0; i < in_count; i++) {
		const DotNetHostCache::orblitsharp_property_def_val_pair &def_val_pair = def_vals[i];

		StringName name = *reinterpret_cast<const StringName *>(&def_val_pair.name);
		Variant value = *reinterpret_cast<const Variant *>(&def_val_pair.value);

		in_script->exported_members_defval_cache[name] = value;
	}
}
#endif

bool CSharpScript::_update_exports(PlaceHolderScriptInstance *in_instance_to_update) {
#ifdef TOOLS_ENABLED
	bool is_editor = Engine::get_singleton()->is_editor_hint();
	if (is_editor) {
		placeholder_fallback_enabled = true; // until proven otherwise
	}
#endif
	if (!valid) {
		return false;
	}

	bool changed = false;

#ifdef TOOLS_ENABLED
	if (exports_invalidated)
#endif
	{
#ifdef TOOLS_ENABLED
		exports_invalidated = false;
#endif

		changed = true;

		member_info.clear();

#ifdef TOOLS_ENABLED
		exported_members_cache.clear();
		exported_members_defval_cache.clear();
#endif

		if (DotNetHostCache::orblit_api_cache_updated) {
			DotNetHostCache::managed_callbacks.ScriptManagerBridge_GetPropertyInfoList(this, &_add_property_info_list_callback);

#ifdef TOOLS_ENABLED
			DotNetHostCache::managed_callbacks.ScriptManagerBridge_GetPropertyDefaultValues(this, &_add_property_default_values_callback);
#endif
		}
	}

#ifdef TOOLS_ENABLED
	if (is_editor) {
		placeholder_fallback_enabled = false;

		if ((changed || in_instance_to_update) && placeholders.size()) {
			// Update placeholders if any
			HashMap<StringName, Variant> values;
			List<PropertyInfo> propnames;
			_update_exports_values(values, propnames);

			if (changed) {
				for (PlaceHolderScriptInstance *instance : placeholders) {
					instance->update(propnames, values);
				}
			} else {
				in_instance_to_update->update(propnames, values);
			}
		} else if (placeholders.size()) {
			uint64_t script_modified_time = FileAccess::get_modified_time(get_path());
			uint64_t last_valid_build_time = DotNetHost::get_singleton()->get_project_assembly_modified_time();
			if (script_modified_time > last_valid_build_time) {
				for (PlaceHolderScriptInstance *instance : placeholders) {
					Object *owner = instance->get_owner();
					if (owner->get_script_instance() == instance) {
						owner->notify_property_list_changed();
					}
				}
			}
		}
	}
#endif

	return changed;
}

bool CSharpScript::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == CACHED_NAME("script/source")) {
		out_ret = get_source_code();
		return true;
	}

	return false;
}

bool CSharpScript::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == CACHED_NAME("script/source")) {
		set_source_code(in_value);
		reload();
		return true;
	}

	return false;
}

void CSharpScript::_get_property_list(List<PropertyInfo> *in_properties) const {
	in_properties->push_back(PropertyInfo(Variant::STRING, CACHED_NAME("script/source"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
}

void CSharpScript::register_members() {
	ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "new", &CSharpScript::_new, MethodInfo("new"));
}

void CSharpScript::reload_registered_script(Ref<CSharpScript> in_script) {
	// IMPORTANT:
	// This method must be called only after the CSharpScript and its associated type
	// have been added to the script bridge map in the ScriptManagerBridge C# class.
	// Other than that, it's the same as `CSharpScript::reload`.

	// This method should not fail, only assertions allowed.

	// Unlike `reload`, we print an error rather than silently returning,
	// as we can assert this won't be called a second time until invalidated.
	RETURN_IF(!in_script->reload_invalidated);

	in_script->valid = true;
	in_script->reload_invalidated = false;

	update_script_class_info(in_script);

	in_script->_update_exports();

#ifdef TOOLS_ENABLED
	// If the EditorFileSystem singleton is available, update the file;
	// otherwise, the file will be updated when the singleton becomes available.
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	if (efs && !in_script->get_path().is_empty()) {
		efs->update_file(in_script->get_path());
	}
#endif
}

void ORBLIT_CLR_STDCALL CSharpScript::_try_add_method_tramp(CSharpScript *in_scr, const StringName *in_name_arg, int32_t in_argc, orblitsharp::MethodTrampoline in_trampoline, bool in_is_static) {
	MethodKey method_key{ *in_name_arg, in_argc };
	if (!in_scr->method_trampolines.has(method_key)) {
		in_scr->method_trampolines.insert_new(method_key, in_trampoline);
	}
	// We add static methods to both `static_method_trampolines` and `method_trampolines`.
	// This allows static methods to be called on instances (e.g., `object.SomeStaticMethod()`).
	// While we could look up both maps at runtime, keeping them in a single map maintains
	// compatibility with how methods were resolved before trampolines were introduced.
	// For example, invoking `Foo` and `Bar` on an instance of `DerivedScript` should always
	// resolve to the declaration from the `DerivedScript` class:
	//     class BaseScript : Entity {
	//         void Foo() {}
	//         static void Bar() {}
	//     }
	//     class DerivedScript : BaseScript {
	//         static void Foo() {}
	//         void Bar() {}
	//     }
	if (in_is_static) {
		in_scr->static_method_trampolines.insert_new(method_key, in_trampoline);
	}
}

void ORBLIT_CLR_STDCALL CSharpScript::_try_add_property_tramp(CSharpScript *in_scr, const StringName *in_name_arg, orblitsharp::PropertyGetterTrampoline in_getter_trampoline, orblitsharp::PropertySetterTrampoline in_setter_trampoline) {
	ASSERT_IN_DEV_BUILD(in_getter_trampoline.function_pointer != nullptr || in_setter_trampoline.function_pointer != nullptr);

	PropertyTrampolines *found = in_scr->property_trampolines.getptr(*in_name_arg);
	if (found) {
		// Could not have added an entry where both are null.
		ASSERT_IN_DEV_BUILD(found->getter.function_pointer != nullptr || found->setter.function_pointer != nullptr);

		// If an entry already exists, we still replace one of the trampolines if it's null.
		// This matches the behavior of Get/SetOrblitClassPropertyValue, which will continue
		// looking in base classes if the property in the current class is readonly/writeonly.
		if (in_getter_trampoline.function_pointer && !found->getter.function_pointer) {
			found->getter = in_getter_trampoline;
		} else if (in_setter_trampoline.function_pointer && !found->setter.function_pointer) {
			found->setter = in_setter_trampoline;
		}
	} else {
		in_scr->property_trampolines.insert_new(*in_name_arg, { in_getter_trampoline, in_setter_trampoline });
	}
}

void ORBLIT_CLR_STDCALL CSharpScript::_try_add_raise_signal_tramp(CSharpScript *in_scr, const StringName *in_name_arg, int32_t in_argc, orblitsharp::RaiseSignalTrampoline in_trampoline) {
	SignalKey signal_key{ *in_name_arg, in_argc };
	if (!in_scr->raise_signal_trampolines.has(signal_key)) {
		in_scr->raise_signal_trampolines.insert_new(signal_key, in_trampoline);
	}
}

// Extract information about the script using the mono class.
void CSharpScript::update_script_class_info(Ref<CSharpScript> in_script) {
	in_script->static_method_trampolines.clear();
	in_script->method_trampolines.clear();
	in_script->property_trampolines.clear();
	in_script->raise_signal_trampolines.clear();

	DotNetHostCache::managed_callbacks.ScriptManagerBridge_UpdateScriptTrampolines(
			in_script.ptr(), &in_script->should_fallback_to_legacy_trampolines,
			&_try_add_method_tramp, &_try_add_property_tramp, &_try_add_raise_signal_tramp);

	TypeInfo type_info;

	// TODO: Use NativeExtension orblit_dictionary
	Array methods_array;
	methods_array.~Array();
	Dictionary rpc_functions_dict;
	rpc_functions_dict.~Dictionary();
	Dictionary signals_dict;
	signals_dict.~Dictionary();

	Ref<CSharpScript> base_script;
	DotNetHostCache::managed_callbacks.ScriptManagerBridge_UpdateScriptClassInfo(
			in_script.ptr(), &type_info,
			&methods_array, &rpc_functions_dict, &signals_dict, &base_script);

	in_script->type_info = type_info;

	in_script->rpc_config.clear();
	in_script->rpc_config = rpc_functions_dict;

	// Methods

	in_script->methods.clear();

	in_script->methods.resize(methods_array.size());
	int push_index = 0;

	for (int i = 0; i < methods_array.size(); i++) {
		Dictionary method_info_dict = methods_array[i];

		StringName name = method_info_dict["name"];

		MethodInfo mi;
		mi.name = name;

		mi.return_val = PropertyInfo::from_dict(method_info_dict["return_val"]);

		Array params = method_info_dict["params"];

		for (int j = 0; j < params.size(); j++) {
			Dictionary param = params[j];

			Variant::Type param_type = (Variant::Type)(int)param["type"];
			PropertyInfo arg_info = PropertyInfo(param_type, (String)param["name"]);
			arg_info.usage = (uint32_t)param["usage"];
			if (param.has("class_name")) {
				arg_info.class_name = (StringName)param["class_name"];
			}
			mi.arguments.push_back(arg_info);
		}

		mi.flags = (uint32_t)method_info_dict["flags"];

		in_script->methods.set(push_index++, CSharpMethodInfo{ name, mi });
	}

	// Event signals

	// Performance is not critical here as this will be replaced with source generators.

	in_script->event_signals.clear();

	// Sigh... can't we just have capacity?
	in_script->event_signals.resize(signals_dict.size());
	push_index = 0;

	for (const Variant *s = signals_dict.next(nullptr); s != nullptr; s = signals_dict.next(s)) {
		StringName name = *s;

		MethodInfo mi;
		mi.name = name;

		Array params = signals_dict[*s];

		for (int i = 0; i < params.size(); i++) {
			Dictionary param = params[i];

			Variant::Type param_type = (Variant::Type)(int)param["type"];
			PropertyInfo arg_info = PropertyInfo(param_type, (String)param["name"]);
			arg_info.usage = (uint32_t)param["usage"];
			if (param.has("class_name")) {
				arg_info.class_name = (StringName)param["class_name"];
			}
			mi.arguments.push_back(arg_info);
		}

		in_script->event_signals.set(push_index++, EventSignalInfo{ name, mi });
	}

	in_script->base_script = base_script;
}

bool CSharpScript::can_instantiate() const {
#ifdef TOOLS_ENABLED
	bool extra_cond = (type_info.is_tool || ScriptSystem::is_scripting_enabled()) && !Engine::get_singleton()->is_recovery_mode_hint();
#else
	bool extra_cond = true;
#endif

	// FIXME Need to think this through better.
	// For tool scripts, this will never fire if the class is not found. That's because we
	// don't know if it's a tool script if we can't find the class to access the attributes.
	if (extra_cond && !valid) {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "Cannot instantiate C# script because the associated class could not be found. Script: '" + get_path() + "'. Make sure the script exists and contains a class definition with a name that matches the filename of the script exactly (it's case-sensitive).");
	}

	return valid && type_info.can_instantiate() && extra_cond;
}

StringName CSharpScript::get_instance_base_type() const {
	return type_info.native_base_name;
}

CSharpInstance *CSharpScript::_create_instance(const Variant **in_args, int in_argcount, Object *in_owner, bool in_is_ref_counted, Callable::CallError &out_error_arg) {
	RETURN_VALUE_IF_MSG(!type_info.can_instantiate(), nullptr, "Cannot instantiate C# script. Script: '" + get_path() + "'.");

	/* STEP 1, CREATE */

	Ref<RefCounted> ref;
	if (in_is_ref_counted) {
		// Hold it alive. Important if we have to dispose a script instance binding before creating the CSharpInstance.
		ref = Ref<RefCounted>(static_cast<RefCounted *>(in_owner));
	}

	// If the object had a script instance binding, dispose it before adding the CSharpInstance
	if (CSharpLanguage::has_instance_binding(in_owner)) {
		void *data = CSharpLanguage::get_existing_instance_binding(in_owner);
		CRASH_IF(data == nullptr);

		CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->get();
		if (script_binding.inited && !script_binding.gchandle.is_released()) {
			DotNetHostCache::managed_callbacks.CSharpInstanceBridge_CallDispose(
					script_binding.gchandle.get_intptr(), /* okIfNull */ true);

			script_binding.gchandle.release(); // Just in case
			script_binding.inited = false;
		}
	}

	CSharpInstance *instance = heap_new(CSharpInstance(Ref<CSharpScript>(this)));
	instance->base_ref_counted = in_is_ref_counted;
	instance->owner = in_owner;
	instance->owner->set_script_instance(instance);

	/* STEP 2, INITIALIZE AND CONSTRUCT */

	bool ok = DotNetHostCache::managed_callbacks.ScriptManagerBridge_CreateManagedForOrblitObjectScriptInstance(
			this, in_owner, in_args, in_argcount);

	if (!ok) {
		// Important to clear this before destroying the script instance here
		instance->script = Ref<CSharpScript>();
		in_owner->set_script_instance(nullptr);
		instance->owner = nullptr;

		return nullptr;
	}

	CRASH_IF(instance->gchandle.is_released());

	/* STEP 3, PARTY */

	//@TODO make thread safe
	return instance;
}

Variant CSharpScript::_new(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (!valid) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return Variant();
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	StringName native_name;
	DotNetHostCache::managed_callbacks.ScriptManagerBridge_GetScriptNativeName(this, &native_name);

	RETURN_VALUE_IF(native_name == StringName(), Variant());

	Object *owner = ClassRegistry::instantiate(native_name);

	Ref<RefCounted> ref;
	RefCounted *r = Object::cast_to<RefCounted>(owner);
	if (r) {
		ref = Ref<RefCounted>(r);
	}

	CSharpInstance *instance = _create_instance(in_args, in_argcount, owner, r != nullptr, out_error_arg);
	if (!instance) {
		if (ref.is_null()) {
			heap_delete(owner); // no owner, sorry
		}
		return Variant();
	}

	if (ref.is_valid()) {
		return ref;
	} else {
		return owner;
	}
}

ScriptInstance *CSharpScript::instance_create(Object *in_this) {
#ifdef DEBUG_ENABLED
	CRASH_IF(!valid);
#endif // DEBUG_ENABLED

	StringName native_name;
	DotNetHostCache::managed_callbacks.ScriptManagerBridge_GetScriptNativeName(this, &native_name);

	RETURN_VALUE_IF(native_name == StringName(), nullptr);

	if (!in_this->is_class(native_name)) {
		if (EngineDebugger::is_active()) {
			CSharpLanguage::get_singleton()->debug_break_parse(get_path(), 0,
					"Script inherits from native type '" + String(native_name) +
							"', so it can't be assigned to an object of type: '" + in_this->get_class() + "'");
		}
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Script inherits from native type '" + String(native_name) + "', so it can't be assigned to an object of type: '" + in_this->get_class() + "'.");
	}

	Callable::CallError unchecked_error;
	return _create_instance(nullptr, 0, in_this, Object::cast_to<RefCounted>(in_this) != nullptr, unchecked_error);
}

PlaceHolderScriptInstance *CSharpScript::placeholder_instance_create(Object *in_this) {
#ifdef TOOLS_ENABLED
	PlaceHolderScriptInstance *si = heap_new(PlaceHolderScriptInstance(CSharpLanguage::get_singleton(), Ref<Script>(this), in_this));
	placeholders.insert(si);
	_update_exports(si);
	return si;
#else
	return nullptr;
#endif
}

bool CSharpScript::has_source_code() const {
	return !source.is_empty();
}

String CSharpScript::get_source_code() const {
	return source;
}

void CSharpScript::set_source_code(const String &in_code_arg) {
	if (source == in_code_arg) {
		return;
	}
	source = in_code_arg;
#ifdef TOOLS_ENABLED
	source_changed_cache = true;
#endif
}

void CSharpScript::get_script_method_list(List<MethodInfo> *in_list_arg) const {
	if (!valid) {
		return;
	}

	const CSharpScript *top = this;
	while (top != nullptr) {
		for (const CSharpMethodInfo &E : top->methods) {
			in_list_arg->push_back(E.method_info);
		}

		top = top->base_script.ptr();
	}
}

bool CSharpScript::_has_method_mapping_to_proxy_include_base(const StringName &in_name_arg) const {
	for (const KeyValue<MethodKey, orblitsharp::MethodTrampoline> &kvp : method_trampolines) {
		if (kvp.key.name == in_name_arg) {
			return true;
		}
	}

	return false;
}

bool CSharpScript::has_method(const StringName &in_method) const {
	if (!valid) {
		return false;
	}

	for (const CSharpMethodInfo &E : methods) {
		if (E.name == in_method) {
			return true;
		}
	}

	return false;
}

int CSharpScript::get_script_method_argument_count(const StringName &in_method, bool *out_is_valid) const {
	if (!valid) {
		if (out_is_valid) {
			*out_is_valid = false;
		}
		return 0;
	}

	for (const CSharpMethodInfo &E : methods) {
		if (E.name == in_method) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return E.method_info.arguments.size();
		}
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}
	return 0;
}

MethodInfo CSharpScript::get_method_info(const StringName &in_method) const {
	if (!valid) {
		return MethodInfo();
	}

	MethodInfo mi;
	for (const CSharpMethodInfo &E : methods) {
		if (E.name == in_method) {
			if (mi.name == in_method) {
				// We already found a method with the same name before so
				// that means this method has overloads, the best we can do
				// is return an empty MethodInfo.
				return MethodInfo();
			}
			mi = E.method_info;
		}
	}

	return mi;
}

bool CSharpScript::_callp_static(const CSharpScript *in_script, const StringName &in_method,
		const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, Variant &out_ret) {
	if (!in_script->valid) {
		return false;
	}

	const MethodKey method_key{ in_method, in_argcount };

	const orblitsharp::MethodTrampoline *trampoline = in_script->static_method_trampolines.getptr(method_key);
	if (trampoline != nullptr) {
		DotNetHostCache::managed_callbacks.ScriptManagerBridge_CallStaticWithTrampoline(
				*trampoline, in_args, in_argcount, &out_error_arg, &out_ret);
		if (likely(out_error_arg.error == Callable::CallError::CALL_OK)) {
			return true;
		}
		return false;
	}

	if (likely(!in_script->should_fallback_to_legacy_trampolines)) {
		return false;
	}

	Variant ret;
	return DotNetHostCache::managed_callbacks.ScriptManagerBridge_CallStatic(
			in_script, &in_method, in_args, in_argcount, &out_error_arg, &ret);
}

Variant CSharpScript::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	Variant ret;
	if (_callp_static(this, in_method, in_args, in_argcount, out_error_arg, ret)) {
		return ret;
	}

	return Script::callp(in_method, in_args, in_argcount, out_error_arg);
}

Error CSharpScript::reload(bool in_keep_state) {
	if (!reload_invalidated) {
		return OK;
	}

	// In the case of C#, reload doesn't really do any script reloading.
	// That's done separately via domain reloading.
	reload_invalidated = false;

	String script_path = get_path();

	valid = DotNetHostCache::managed_callbacks.ScriptManagerBridge_AddScriptBridge(this, &script_path);

	if (valid) {
#ifdef DEBUG_ENABLED
		print_verbose("Found class for script " + get_path());
#endif // DEBUG_ENABLED

		update_script_class_info(this);

		_update_exports();

#ifdef TOOLS_ENABLED
		// If the EditorFileSystem singleton is available, update the file;
		// otherwise, the file will be updated when the singleton becomes available.
		EditorFileSystem *efs = EditorFileSystem::get_singleton();
		if (efs) {
			efs->update_file(script_path);
		}
#endif
	}

	return OK;
}

ScriptLanguage *CSharpScript::get_language() const {
	return CSharpLanguage::get_singleton();
}

bool CSharpScript::get_property_default_value(const StringName &in_property, Variant &out_value_arg) const {
#ifdef TOOLS_ENABLED

	HashMap<StringName, Variant>::ConstIterator E = exported_members_defval_cache.find(in_property);
	if (E) {
		out_value_arg = E->value;
		return true;
	}

	if (base_script.is_valid()) {
		return base_script->get_property_default_value(in_property, out_value_arg);
	}

#endif
	return false;
}

void CSharpScript::update_exports() {
#ifdef TOOLS_ENABLED
	_update_exports();
#endif
}

bool CSharpScript::has_script_signal(const StringName &in_signal) const {
	if (!valid) {
		return false;
	}

	if (!DotNetHostCache::orblit_api_cache_updated) {
		return false;
	}

	for (const EventSignalInfo &signal : event_signals) {
		if (signal.name == in_signal) {
			return true;
		}
	}

	if (base_script.is_valid()) {
		return base_script->has_script_signal(in_signal);
	}

	return false;
}

void CSharpScript::_get_script_signal_list(List<MethodInfo> *out_signals, bool in_include_base) const {
	if (!valid) {
		return;
	}

	for (const EventSignalInfo &signal : event_signals) {
		out_signals->push_back(signal.method_info);
	}

	if (!in_include_base) {
		return;
	}

	if (base_script.is_valid()) {
		base_script->get_script_signal_list(out_signals);
	}
}

void CSharpScript::get_script_signal_list(List<MethodInfo> *out_signals) const {
	_get_script_signal_list(out_signals, /* include_base */ true);
}

bool CSharpScript::inherits_script(const Ref<Script> &in_script) const {
	Ref<CSharpScript> cs = in_script;
	if (cs.is_null()) {
		return false;
	}

	if (!valid || !cs->valid) {
		return false;
	}

	if (!DotNetHostCache::orblit_api_cache_updated) {
		return false;
	}

	return DotNetHostCache::managed_callbacks.ScriptManagerBridge_ScriptIsOrInherits(this, cs.ptr());
}

Ref<Script> CSharpScript::get_base_script() const {
	return base_script;
}

StringName CSharpScript::get_global_name() const {
	return type_info.is_global_class ? StringName(type_info.class_name) : StringName();
}

void CSharpScript::get_script_property_list(List<PropertyInfo> *out_list) const {
#ifdef TOOLS_ENABLED
	const CSharpScript *top = this;
	while (top != nullptr) {
		for (const PropertyInfo &E : top->exported_members_cache) {
			out_list->push_back(E);
		}

		top = top->base_script.ptr();
	}
#else
	const CSharpScript *top = this;
	while (top != nullptr) {
		List<PropertyInfo> props;

		for (const KeyValue<StringName, PropertyInfo> &E : top->member_info) {
			props.push_front(E.value);
		}

		for (const PropertyInfo &prop : props) {
			out_list->push_back(prop);
		}

		top = top->base_script.ptr();
	}
#endif
}

int CSharpScript::get_member_line(const StringName &in_member) const {
	// TODO omnisharp
	return -1;
}

const Variant CSharpScript::get_rpc_config() const {
	return rpc_config;
}

Error CSharpScript::load_source_code(const String &in_path) {
	Error ferr = read_all_file_utf8(in_path, source);

	RETURN_VALUE_IF_MSG(ferr != OK, ferr,
			ferr == ERR_INVALID_DATA
					? "Script '" + in_path + "' contains invalid unicode (UTF-8), so it was not loaded."
											 " Please ensure that scripts are saved in valid UTF-8 unicode."
					: "Failed to read file: '" + in_path + "'.");

#ifdef TOOLS_ENABLED
	source_changed_cache = true;
#endif

	return OK;
}

void CSharpScript::_clear() {
	type_info = TypeInfo();
	valid = false;
	reload_invalidated = true;
}

CSharpScript::CSharpScript() {
	_clear();

#ifdef DEBUG_ENABLED
	{
		MutexLock lock(CSharpLanguage::get_singleton()->script_instances_mutex);
		CSharpLanguage::get_singleton()->script_list.add(&script_list);
	}
#endif // DEBUG_ENABLED
}

CSharpScript::~CSharpScript() {
#ifdef DEBUG_ENABLED
	{
		MutexLock lock(CSharpLanguage::get_singleton()->script_instances_mutex);
		CSharpLanguage::get_singleton()->script_list.remove(&script_list);
	}
#endif // DEBUG_ENABLED

	if (DotNetHostCache::orblit_api_cache_updated) {
		DotNetHostCache::managed_callbacks.ScriptManagerBridge_RemoveScriptBridge(this);
	}
}

void CSharpScript::get_members(HashSet<StringName> *out_members) {
#ifdef DEBUG_ENABLED
	if (out_members) {
		for (const StringName &member_name : exported_members_names) {
			out_members->insert(member_name);
		}
	}
#endif // DEBUG_ENABLED
}

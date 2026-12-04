/**************************************************************************/
/*  script_language.cpp                                                   */

#include "script_language.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/sort_array.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/script_debugger.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/script_api.h"

ScriptLanguage *ScriptSystem::_languages[MAX_LANGUAGES];
int ScriptSystem::_language_count = 0;
bool ScriptSystem::languages_ready = false;
Mutex ScriptSystem::languages_mutex;
thread_local bool ScriptSystem::thread_entered = false;

bool ScriptSystem::scripting_enabled = true;
bool ScriptSystem::reload_scripts_on_save = false;

// These need to be the last static variables in this file, since we're exploiting the reverse-order destruction of static variables.
static bool is_program_exiting = false;
struct ProgramExitGuard {
	~ProgramExitGuard() {
		is_program_exiting = true;
	}
};
static ProgramExitGuard program_exit_guard;

void Script::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			if (EngineDebugger::is_active()) {
				member_callable(this, &Script::_set_debugger_break_language).call_deferred();
			}
		} break;
	}
}

Variant Script::_get_property_default_value(const StringName &in_property) {
	Variant ret;
	get_property_default_value(in_property, ret);
	return ret;
}

TypedArray<Dictionary> Script::_get_script_property_list() {
	TypedArray<Dictionary> ret;
	List<PropertyInfo> list;
	get_script_property_list(&list);
	for (const PropertyInfo &E : list) {
		ret.append(E.operator Dictionary());
	}
	return ret;
}

TypedArray<Dictionary> Script::_get_script_method_list() {
	TypedArray<Dictionary> ret;
	List<MethodInfo> list;
	get_script_method_list(&list);
	for (const MethodInfo &E : list) {
		ret.append(E.operator Dictionary());
	}
	return ret;
}

TypedArray<Dictionary> Script::_get_script_signal_list() {
	TypedArray<Dictionary> ret;
	List<MethodInfo> list;
	get_script_signal_list(&list);
	for (const MethodInfo &E : list) {
		ret.append(E.operator Dictionary());
	}
	return ret;
}

Dictionary Script::_get_script_constant_map() {
	Dictionary ret;
	HashMap<StringName, Variant> map;
	get_constants(&map);
	for (const KeyValue<StringName, Variant> &E : map) {
		ret[E.key] = E.value;
	}
	return ret;
}

void Script::_set_debugger_break_language() {
	if (EngineDebugger::is_active()) {
		EngineDebugger::get_script_debugger()->set_break_language(get_language());
	}
}

int Script::get_script_method_argument_count(const StringName &in_method, bool *out_is_valid) const {
	MethodInfo mi = get_method_info(in_method);

	if (mi == MethodInfo()) {
		if (out_is_valid) {
			*out_is_valid = false;
		}
		return 0;
	}

	if (out_is_valid) {
		*out_is_valid = true;
	}
	return mi.arguments.size();
}

#ifdef TOOLS_ENABLED

PropertyInfo Script::get_class_category() const {
	String path = get_path();
	String scr_name;

	if (is_built_in()) {
		if (get_name().is_empty()) {
			scr_name = TTR("Built-in script");
		} else {
			scr_name = vformat("%s (%s)", get_name(), TTR("Built-in"));
		}
	} else {
		if (get_name().is_empty()) {
			scr_name = path.get_file();
		} else {
			scr_name = get_name();
		}
	}

	return PropertyInfo(Variant::NIL, scr_name, PROPERTY_HINT_NONE, path, PROPERTY_USAGE_CATEGORY);
}

#endif // TOOLS_ENABLED

void Script::register_members() {
	ClassRegistry::bind_method(D_METHOD("can_instantiate"), &Script::can_instantiate);
	//ClassRegistry::bind_method(D_METHOD("instance_create","base_object"),&Script::instance_create);
	ClassRegistry::bind_method(D_METHOD("has_source_code"), &Script::has_source_code);
	ClassRegistry::bind_method(D_METHOD("get_source_code"), &Script::get_source_code);
	ClassRegistry::bind_method(D_METHOD("set_source_code", "source"), &Script::set_source_code);
	ClassRegistry::bind_method(D_METHOD("reload", "keep_state"), &Script::reload, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_base_script"), &Script::get_base_script);
	ClassRegistry::bind_method(D_METHOD("get_instance_base_type"), &Script::get_instance_base_type);

	ClassRegistry::bind_method(D_METHOD("get_global_name"), &Script::get_global_name);

	ClassRegistry::bind_method(D_METHOD("has_script_method", "method_name"), &Script::has_method);
	ClassRegistry::bind_method(D_METHOD("has_script_signal", "signal_name"), &Script::has_script_signal);

	ClassRegistry::bind_method(D_METHOD("get_script_property_list"), &Script::_get_script_property_list);
	ClassRegistry::bind_method(D_METHOD("get_script_method_list"), &Script::_get_script_method_list);
	ClassRegistry::bind_method(D_METHOD("get_script_signal_list"), &Script::_get_script_signal_list);
	ClassRegistry::bind_method(D_METHOD("get_script_constant_map"), &Script::_get_script_constant_map);
	ClassRegistry::bind_method(D_METHOD("get_property_default_value", "property"), &Script::_get_property_default_value);

	ClassRegistry::bind_method(D_METHOD("is_tool"), &Script::is_tool);
	ClassRegistry::bind_method(D_METHOD("is_abstract"), &Script::is_abstract);

	ClassRegistry::bind_method(D_METHOD("get_rpc_config"), &Script::_get_rpc_config_bind);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source_code", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_source_code", "get_source_code");
}

void Script::reload_from_file() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && is_tool()) {
		get_language()->reload_tool_script(this);
	} else {
		Array scripts = { this };
		get_language()->reload_scripts(scripts);
	}
#else
	Resource::reload_from_file();
#endif
}

void ScriptSystem::set_scripting_enabled(bool in_enabled) {
	scripting_enabled = in_enabled;
}

bool ScriptSystem::is_scripting_enabled() {
	return scripting_enabled;
}

ScriptLanguage *ScriptSystem::get_language(int in_idx_arg) {
	MutexLock lock(languages_mutex);
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, _language_count, nullptr);
	return _languages[in_idx_arg];
}

ScriptLanguage *ScriptSystem::get_language_for_extension(const String &in_extension) {
	MutexLock lock(languages_mutex);

	for (int i = 0; i < _language_count; i++) {
		if (_languages[i] && _languages[i]->get_extension() == in_extension) {
			return _languages[i];
		}
	}

	return nullptr;
}

Error ScriptSystem::register_language(ScriptLanguage *in_language) {
	MutexLock lock(languages_mutex);
	RETURN_VALUE_IF_NULL(in_language, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(_language_count >= MAX_LANGUAGES, ERR_UNAVAILABLE, "Script languages limit has been reach, cannot register more.");
	for (int i = 0; i < _language_count; i++) {
		const ScriptLanguage *other_language = _languages[i];
		RETURN_VALUE_IF_MSG(other_language->get_extension() == in_language->get_extension(), ERR_ALREADY_EXISTS, vformat("A script language with extension '%s' is already registered.", in_language->get_extension()));
		RETURN_VALUE_IF_MSG(other_language->get_name() == in_language->get_name(), ERR_ALREADY_EXISTS, vformat("A script language with name '%s' is already registered.", in_language->get_name()));
		RETURN_VALUE_IF_MSG(other_language->get_type() == in_language->get_type(), ERR_ALREADY_EXISTS, vformat("A script language with type '%s' is already registered.", in_language->get_type()));
	}
	_languages[_language_count++] = in_language;

	// Make sure the new language is initialized in case languages have already been initialized before
	// This happens when importing the NativeExtension for the first time in the editor
	if (languages_ready) {
		in_language->init();
	}

	return OK;
}

Error ScriptSystem::unregister_language(const ScriptLanguage *in_language) {
	MutexLock lock(languages_mutex);

	for (int i = 0; i < _language_count; i++) {
		if (_languages[i] == in_language) {
			_language_count--;
			if (i < _language_count) {
				SWAP(_languages[i], _languages[_language_count]);
			}
			return OK;
		}
	}
	return ERR_DOES_NOT_EXIST;
}

void ScriptSystem::init_languages() {
	{ // Load global classes.
		global_classes_clear();

		Array script_classes = ProjectSettings::get_singleton()->get_global_class_list();
		for (const Variant &script_class : script_classes) {
			Dictionary c = script_class;
			if (!c.has("class") || !c.has("language") || !c.has("path") || !c.has("base") || !c.has("is_abstract") || !c.has("is_tool")) {
				continue;
			}
			add_global_class(c["class"], c["base"], c["language"], c["path"], c["is_abstract"], c["is_tool"]);
		}
	}

	HashSet<ScriptLanguage *> langs_to_init;
	{
		MutexLock lock(languages_mutex);
		for (int i = 0; i < _language_count; i++) {
			if (_languages[i]) {
				langs_to_init.insert(_languages[i]);
			}
		}
	}

	for (ScriptLanguage *E : langs_to_init) {
		E->init();
	}

	{
		MutexLock lock(languages_mutex);
		languages_ready = true;
	}
}

void ScriptSystem::finish_languages() {
	HashSet<ScriptLanguage *> langs_to_finish;

	{
		MutexLock lock(languages_mutex);
		for (int i = 0; i < _language_count; i++) {
			if (_languages[i]) {
				langs_to_finish.insert(_languages[i]);
			}
		}
	}

	for (ScriptLanguage *E : langs_to_finish) {
		if (ScriptApi::OS::get_singleton()) {
			ScriptApi::OS::get_singleton()->remove_script_loggers(E); // Unregister loggers using this script language.
		}
		E->finish();
	}

	{
		MutexLock lock(languages_mutex);
		languages_ready = false;
	}

	global_classes_clear();
}

bool ScriptSystem::are_languages_initialized() {
	MutexLock lock(languages_mutex);
	return languages_ready;
}

bool ScriptSystem::thread_is_entered() {
	return thread_entered;
}

void ScriptSystem::set_reload_scripts_on_save(bool in_enable) {
	reload_scripts_on_save = in_enable;
}

bool ScriptSystem::is_reload_scripts_on_save_enabled() {
	return reload_scripts_on_save;
}

void ScriptSystem::thread_enter() {
	if (thread_entered) {
		return;
	}

	MutexLock lock(languages_mutex);
	if (!languages_ready) {
		return;
	}
	for (int i = 0; i < _language_count; i++) {
		_languages[i]->thread_enter();
	}

	thread_entered = true;
}

void ScriptSystem::thread_exit() {
	if (!thread_entered) {
		return;
	}

	MutexLock lock(languages_mutex);
	if (!languages_ready) {
		return;
	}
	for (int i = 0; i < _language_count; i++) {
		_languages[i]->thread_exit();
	}

	thread_entered = false;
}

HashMap<StringName, ScriptSystem::GlobalScriptClass> ScriptSystem::global_classes;
HashMap<StringName, Vector<StringName>> ScriptSystem::inheriters_cache;
bool ScriptSystem::inheriters_cache_dirty = true;

void ScriptSystem::global_classes_clear() {
	global_classes.clear();
	inheriters_cache.clear();
}

void ScriptSystem::add_global_class(const StringName &in_class, const StringName &in_base, const StringName &in_language, const String &in_path, bool in_is_abstract, bool in_is_tool) {
	RETURN_IF_MSG(in_class == in_base || (global_classes.has(in_base) && get_global_class_native_base(in_base) == in_class), "Cyclic inheritance in script class.");
	GlobalScriptClass *existing = global_classes.getptr(in_class);
	if (existing) {
		// Update an existing class (only set dirty if something changed).
		if (existing->base != in_base || existing->path != in_path || existing->language != in_language) {
			existing->base = in_base;
			existing->path = in_path;
			existing->language = in_language;
			existing->is_abstract = in_is_abstract;
			existing->is_tool = in_is_tool;
			inheriters_cache_dirty = true;
		}
	} else {
		// Add new class.
		GlobalScriptClass g;
		g.language = in_language;
		g.path = in_path;
		g.base = in_base;
		g.is_abstract = in_is_abstract;
		g.is_tool = in_is_tool;
		global_classes[in_class] = g;
		inheriters_cache_dirty = true;
	}
}

void ScriptSystem::remove_global_class(const StringName &in_class) {
	global_classes.erase(in_class);
	inheriters_cache_dirty = true;
}

void ScriptSystem::get_inheriters_list(const StringName &in_base_type, List<StringName> *out_classes) {
	if (inheriters_cache_dirty) {
		inheriters_cache.clear();
		for (const KeyValue<StringName, GlobalScriptClass> &K : global_classes) {
			if (!inheriters_cache.has(K.value.base)) {
				inheriters_cache[K.value.base] = Vector<StringName>();
			}
			inheriters_cache[K.value.base].push_back(K.key);
		}
		for (KeyValue<StringName, Vector<StringName>> &K : inheriters_cache) {
			K.value.sort_custom<StringName::AlphCompare>();
		}
		inheriters_cache_dirty = false;
	}

	if (!inheriters_cache.has(in_base_type)) {
		return;
	}

	const Vector<StringName> &v = inheriters_cache[in_base_type];
	for (int i = 0; i < v.size(); i++) {
		out_classes->push_back(v[i]);
	}
}

void ScriptSystem::get_indirect_inheriters_list(const StringName &in_base_type, List<StringName> *out_classes) {
	List<StringName> direct_inheritors;
	get_inheriters_list(in_base_type, &direct_inheritors);
	for (const StringName &inheritor : direct_inheritors) {
		out_classes->push_back(inheritor);
		get_indirect_inheriters_list(inheritor, out_classes);
	}
}

void ScriptSystem::remove_global_class_by_path(const String &in_path) {
	for (const KeyValue<StringName, GlobalScriptClass> &kv : global_classes) {
		if (kv.value.path == in_path) {
			global_classes.erase(kv.key);
			inheriters_cache_dirty = true;
			return;
		}
	}
}

bool ScriptSystem::is_global_class(const StringName &in_class) {
	return global_classes.has(in_class);
}

StringName ScriptSystem::get_global_class_language(const StringName &in_class) {
	RETURN_VALUE_IF(!global_classes.has(in_class), StringName());
	return global_classes[in_class].language;
}

String ScriptSystem::get_global_class_path(const String &in_class) {
	RETURN_VALUE_IF(!global_classes.has(in_class), String());
	return global_classes[in_class].path;
}

StringName ScriptSystem::get_global_class_base(const String &in_class) {
	RETURN_VALUE_IF(!global_classes.has(in_class), String());
	return global_classes[in_class].base;
}

StringName ScriptSystem::get_global_class_native_base(const String &in_class) {
	RETURN_VALUE_IF(!global_classes.has(in_class), String());
	String base = global_classes[in_class].base;
	while (global_classes.has(base)) {
		base = global_classes[base].base;
	}
	return base;
}

bool ScriptSystem::is_global_class_abstract(const String &in_class) {
	RETURN_VALUE_IF(!global_classes.has(in_class), false);
	return global_classes[in_class].is_abstract;
}

bool ScriptSystem::is_global_class_tool(const String &in_class) {
	RETURN_VALUE_IF(!global_classes.has(in_class), false);
	return global_classes[in_class].is_tool;
}

// This function only sorts items added by this function.
// If `out_global_classes` is not empty before calling and a global sort is needed, caller must handle that separately.
void ScriptSystem::get_global_class_list(LocalVector<StringName> &out_global_classes) {
	if (global_classes.is_empty()) {
		return;
	}
	out_global_classes.reserve(out_global_classes.size() + global_classes.size());
	for (const KeyValue<StringName, GlobalScriptClass> &global_class : global_classes) {
		out_global_classes.push_back(global_class.key);
	}
	SortArray<StringName, StringName::AlphCompare> sorter;
	sorter.sort(&out_global_classes[out_global_classes.size() - global_classes.size()], global_classes.size());
}

void ScriptSystem::save_global_classes() {
	Dictionary class_icons;

	Array script_classes = ProjectSettings::get_singleton()->get_global_class_list();
	for (const Variant &script_class : script_classes) {
		Dictionary d = script_class;
		if (!d.has("name") || !d.has("icon")) {
			continue;
		}
		class_icons[d["name"]] = d["icon"];
	}

	LocalVector<StringName> gc;
	get_global_class_list(gc);
	Array gcarr;
	for (const StringName &class_name : gc) {
		const GlobalScriptClass &global_class = global_classes[class_name];
		Dictionary d;
		d["class"] = class_name;
		d["language"] = global_class.language;
		d["path"] = global_class.path;
		d["base"] = global_class.base;
		d["icon"] = class_icons.get(class_name, "");
		d["is_abstract"] = global_class.is_abstract;
		d["is_tool"] = global_class.is_tool;
		gcarr.push_back(d);
	}
	ProjectSettings::get_singleton()->store_global_class_list(gcarr);
}

Vector<Ref<ScriptBacktrace>> ScriptSystem::capture_script_backtraces(bool in_include_variables) {
	if (is_program_exiting) {
		return Vector<Ref<ScriptBacktrace>>();
	}

	MutexLock lock(languages_mutex);
	if (!languages_ready) {
		return Vector<Ref<ScriptBacktrace>>();
	}

	Vector<Ref<ScriptBacktrace>> result;
	result.resize(_language_count);
	for (int i = 0; i < _language_count; i++) {
		result.write[i].instantiate(_languages[i], in_include_variables);
	}

	return result;
}

////////////////////

void ScriptLanguage::frame() {
}

void ScriptLanguage::register_members() {
	BIND_ENUM_VALUE(SCRIPT_NAME_CASING_AUTO);
	BIND_ENUM_VALUE(SCRIPT_NAME_CASING_PASCAL_CASE);
	BIND_ENUM_VALUE(SCRIPT_NAME_CASING_SNAKE_CASE);
	BIND_ENUM_VALUE(SCRIPT_NAME_CASING_KEBAB_CASE);
	BIND_ENUM_VALUE(SCRIPT_NAME_CASING_CAMEL_CASE);
}

bool PlaceHolderScriptInstance::set(const StringName &in_name_arg, const Variant &in_value) {
	if (script->is_placeholder_fallback_enabled()) {
		return false;
	}

	if (values.has(in_name_arg)) {
		Variant defval;
		if (script->get_property_default_value(in_name_arg, defval)) {
			// The evaluate function ensures that a NIL variant is equal to e.g. an empty Resource.
			// Simply doing defval == in_value does not do this.
			if (Variant::evaluate(Variant::OP_EQUAL, defval, in_value)) {
				values.erase(in_name_arg);
				return true;
			}
		}
		values[in_name_arg] = in_value;
		return true;
	} else {
		Variant defval;
		if (script->get_property_default_value(in_name_arg, defval)) {
			if (Variant::evaluate(Variant::OP_NOT_EQUAL, defval, in_value)) {
				values[in_name_arg] = in_value;
			}
			return true;
		}
	}
	return false;
}

bool PlaceHolderScriptInstance::get(const StringName &in_name_arg, Variant &out_ret) const {
	if (values.has(in_name_arg)) {
		out_ret = values[in_name_arg];
		return true;
	}

	if (constants.has(in_name_arg)) {
		out_ret = constants[in_name_arg];
		return true;
	}

	if (!script->is_placeholder_fallback_enabled()) {
		Variant defval;
		if (script->get_property_default_value(in_name_arg, defval)) {
			out_ret = defval;
			return true;
		}
	}

	return false;
}

void PlaceHolderScriptInstance::get_property_list(List<PropertyInfo> *out_properties) const {
	if (script->is_placeholder_fallback_enabled()) {
		for (const PropertyInfo &E : properties) {
			out_properties->push_back(E);
		}
	} else {
		for (const PropertyInfo &E : properties) {
			PropertyInfo pinfo = E;
			out_properties->push_back(E);
		}
	}
}

Variant::Type PlaceHolderScriptInstance::get_property_type(const StringName &in_name_arg, bool *out_is_valid) const {
	if (values.has(in_name_arg)) {
		if (out_is_valid) {
			*out_is_valid = true;
		}
		return values[in_name_arg].get_type();
	}

	if (constants.has(in_name_arg)) {
		if (out_is_valid) {
			*out_is_valid = true;
		}
		return constants[in_name_arg].get_type();
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}

	return Variant::NIL;
}

void PlaceHolderScriptInstance::get_method_list(List<MethodInfo> *out_list) const {
	if (script->is_placeholder_fallback_enabled()) {
		return;
	}

	if (script.is_valid()) {
		script->get_script_method_list(out_list);
	}
}

bool PlaceHolderScriptInstance::has_method(const StringName &in_method) const {
	if (script->is_placeholder_fallback_enabled()) {
		return false;
	}

	if (script.is_valid()) {
		Ref<Script> scr = script;
		while (scr.is_valid()) {
			if (scr->has_method(in_method)) {
				return true;
			}
			scr = scr->get_base_script();
		}
	}
	return false;
}

Variant PlaceHolderScriptInstance::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
#if TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return String("Attempt to call a method on a placeholder instance. Check if the script is in tool mode.");
	} else {
		return String("Attempt to call a method on a placeholder instance. Probably a bug, please report.");
	}
#else
	return Variant();
#endif // TOOLS_ENABLED
}

void PlaceHolderScriptInstance::update(const List<PropertyInfo> &in_properties, const HashMap<StringName, Variant> &in_values_arg) {
	HashSet<StringName> new_values;
	for (const PropertyInfo &E : in_properties) {
		if (E.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) {
			continue;
		}

		StringName n = E.name;
		new_values.insert(n);

		if (!values.has(n) || (E.type != Variant::NIL && values[n].get_type() != E.type)) {
			if (in_values_arg.has(n)) {
				values[n] = in_values_arg[n];
			}
		}
	}

	properties = in_properties;
	List<StringName> to_remove;

	for (KeyValue<StringName, Variant> &E : values) {
		if (!new_values.has(E.key)) {
			to_remove.push_back(E.key);
		}

		Variant defval;
		if (script->get_property_default_value(E.key, defval)) {
			//remove because it's the same as the default value
			if (defval == E.value) {
				to_remove.push_back(E.key);
			}
		}
	}

	while (to_remove.size()) {
		values.erase(to_remove.front()->get());
		to_remove.pop_front();
	}

	if (owner && owner->get_script_instance() == this) {
		owner->notify_property_list_changed();
	}
	//change notify

	constants.clear();
	script->get_constants(&constants);
}

void PlaceHolderScriptInstance::property_set_fallback(const StringName &in_name_arg, const Variant &in_value, bool *out_valid) {
	if (script->is_placeholder_fallback_enabled()) {
		HashMap<StringName, Variant>::Iterator E = values.find(in_name_arg);

		if (E) {
			E->value = in_value;
		} else {
			values.insert(in_name_arg, in_value);
		}

		bool found = false;
		for (const PropertyInfo &F : properties) {
			if (F.name == in_name_arg) {
				found = true;
				break;
			}
		}
		if (!found) {
			PropertyHint hint = PROPERTY_HINT_NONE;
			const Object *obj = in_value.get_validated_object();
			if (obj && obj->is_class("Entity")) {
				hint = PROPERTY_HINT_ENTITY_TYPE;
			}
			properties.push_back(PropertyInfo(in_value.get_type(), in_name_arg, hint, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_SCRIPT_VARIABLE));
		}
	}

	if (out_valid) {
		*out_valid = false; // Cannot change the value in either case
	}
}

Variant PlaceHolderScriptInstance::property_get_fallback(const StringName &in_name_arg, bool *out_valid) {
	if (script->is_placeholder_fallback_enabled()) {
		HashMap<StringName, Variant>::ConstIterator E = values.find(in_name_arg);

		if (E) {
			if (out_valid) {
				*out_valid = true;
			}
			return E->value;
		}

		E = constants.find(in_name_arg);
		if (E) {
			if (out_valid) {
				*out_valid = true;
			}
			return E->value;
		}
	}

	if (out_valid) {
		*out_valid = false;
	}

	return Variant();
}

PlaceHolderScriptInstance::PlaceHolderScriptInstance(ScriptLanguage *in_language, Ref<Script> in_script, Object *in_owner) :
		owner(in_owner),
		language(in_language),
		script(in_script) {
}

PlaceHolderScriptInstance::~PlaceHolderScriptInstance() {
	if (script.is_valid()) {
		script->_placeholder_erased(this);
	}
}

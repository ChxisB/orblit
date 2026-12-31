/**************************************************************************/
/*  project_settings.cpp                                                  */

#include "project_settings.h"

#include "core/containers/rb_set.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h" // IWYU pragma: keep. `TypedArray` return types.

// One setting as the inspector lists it, sorted by the setting's place and then by name.
struct ListedProjectSetting {
	String name;
	Variant::Type type = Variant::VARIANT_MAX;
	int order = 0;
	uint32_t usage = 0;

	bool operator<(const ListedProjectSetting &in_other) const {
		return order == in_other.order ? name < in_other.name : order < in_other.order;
	}
};

// The listing with the given hint, or a bare property of the value's type without one.
static PropertyInfo _describe_project_setting(const ListedProjectSetting &in_listed, const PropertyInfo *in_hint) {
	PropertyInfo info = in_hint ? *in_hint : PropertyInfo(in_listed.type, in_listed.name);
	info.name = in_listed.name;
	info.usage = in_listed.usage;
	return info;
}

uint32_t ProjectSettings::VariantContainer::get_usage(bool in_hidden) const {
	// A hidden prefix only keeps the setting out of the inspector. An internal setting
	// is also marked as such.
	uint32_t usage = PROPERTY_USAGE_STORAGE;
	if (internal) {
		usage |= PROPERTY_USAGE_INTERNAL;
	} else if (!in_hidden) {
		usage |= PROPERTY_USAGE_EDITOR;
	}
	if (basic) {
		usage |= PROPERTY_USAGE_EDITOR_BASIC_SETTING;
	}
	if (restart_if_changed) {
		usage |= PROPERTY_USAGE_RESTART_IF_CHANGED;
	}
	return usage;
}

bool ProjectSettings::_set(const StringName &in_name_arg, const Variant &in_value) {
	_THREAD_SAFE_METHOD_

	if (in_value.get_type() == Variant::NIL) {
		_erase_setting(in_name_arg);
	} else {
		const RBMap<StringName, VariantContainer>::Element *current = props.find(in_name_arg);
		if (current && current->value().variant == in_value) {
			return true; // Nothing changed, so nothing is told about it.
		}
		if (in_name_arg == CoreStringName(_custom_features)) {
			_add_custom_features(in_value);
		} else {
			_store_setting(in_name_arg, in_value);
		}
	}

	_version++;
	_queue_changed(in_name_arg);
	return true;
}

void ProjectSettings::_erase_setting(const StringName &in_name_arg) {
	props.erase(in_name_arg);

	const String name = in_name_arg.string();
	if (name.begins_with("globals/")) {
		autoloads.erase(name.get_slicec('/', 1));
	} else if (name.begins_with("global_group/")) {
		global_groups.erase(name.get_slicec('/', 1));
	}
}

// An export writes the features it was made with, and they are never stored as a setting.
void ProjectSettings::_add_custom_features(const String &in_comma_separated) {
	for (const String &feature : in_comma_separated.split(",")) {
		custom_features.insert(feature);
	}
}

void ProjectSettings::_store_setting(const StringName &in_name_arg, const Variant &in_value) {
	_register_feature_overrides(in_name_arg);

	if (props.has(in_name_arg)) {
		props[in_name_arg].variant = in_value;
	} else {
		props[in_name_arg] = VariantContainer(in_value, last_order++);
	}

	const String name = in_name_arg.string();
	if (name.begins_with("globals_prepend/")) {
		_register_autoload(name, in_value, true);
	} else if (name.begins_with("globals/")) {
		_register_autoload(name, in_value, false);
	} else if (name.begins_with("global_group/")) {
		add_global_group(name.get_slicec('/', 1), in_value);
	}
}

// "name.windows.editor" overrides "name" where either feature is present.
void ProjectSettings::_register_feature_overrides(const StringName &in_name_arg) {
	if (in_name_arg.string().find_char('.') == -1) {
		return;
	}
	const Vector<String> parts = in_name_arg.string().split(".");
	LocalVector<Pair<StringName, StringName>> &overrides = feature_overrides[parts[0]];
	for (int i = 1; i < parts.size(); i++) {
		overrides.push_back(Pair<StringName, StringName>(parts[i].strip_edges(), in_name_arg));
	}
}

void ProjectSettings::_register_autoload(const String &in_setting, const String &in_value, bool in_front_insert) {
	AutoloadInfo autoload;
	autoload.name = in_setting.get_slicec('/', 1);
	// A leading "*" makes the autoload a global singleton.
	autoload.is_singleton = in_value.begins_with("*");
	autoload.path = (autoload.is_singleton ? in_value.substr(1) : in_value).simplify_path();
	add_autoload(autoload, in_front_insert);
}

bool ProjectSettings::_get(const StringName &in_name_arg, Variant &out_ret) const {
	_THREAD_SAFE_METHOD_

	const RBMap<StringName, VariantContainer>::Element *found = props.find(in_name_arg);
	if (!found) {
		return false;
	}
	out_ret = found->value().variant;
	return true;
}

bool ProjectSettings::has_setting(const String &in_var_arg) const {
	_THREAD_SAFE_METHOD_

	return props.has(in_var_arg);
}

void ProjectSettings::set_setting(const String &in_setting, const Variant &in_value) {
	set(in_setting, in_value);
}

Variant ProjectSettings::get_setting(const String &in_setting, const Variant &in_default_value) const {
	return has_setting(in_setting) ? get(in_setting) : in_default_value;
}

Variant ProjectSettings::get_setting_with_override_and_custom_features(const StringName &in_name_arg, const Vector<String> &in_features) const {
	_THREAD_SAFE_METHOD_

	StringName name = in_name_arg;
	if (const LocalVector<Pair<StringName, StringName>> *overrides = feature_overrides.getptr(in_name_arg)) {
		for (const Pair<StringName, StringName> &candidate : *overrides) {
			if (in_features.has(String(candidate.first).to_lower()) && props.has(candidate.second)) {
				name = candidate.second;
				break;
			}
		}
	}

	const RBMap<StringName, VariantContainer>::Element *found = props.find(name);
	if (!found) {
		PRINT_WARNING("Property not found: " + String(name));
		return Variant();
	}
	return found->value().variant;
}

// Runs for every cached setting read after a change, so it allocates nothing.
Variant ProjectSettings::get_setting_with_override(const StringName &in_name_arg) const {
	_THREAD_SAFE_METHOD_

	if (const LocalVector<Pair<StringName, StringName>> *overrides = feature_overrides.getptr(in_name_arg)) {
		for (const Pair<StringName, StringName> &candidate : *overrides) {
			// OS::has_feature answers for the custom features too.
			if (!OS::get_singleton()->has_feature(candidate.first)) {
				continue;
			}
			if (const RBMap<StringName, VariantContainer>::Element *found = props.find(candidate.second)) {
				return found->value().variant;
			}
		}
	}

	const RBMap<StringName, VariantContainer>::Element *found = props.find(in_name_arg);
	if (!found) {
		PRINT_WARNING(vformat("Property not found: '%s'.", in_name_arg));
		return Variant();
	}
	return found->value().variant;
}

bool ProjectSettings::_is_hidden(const String &in_name) const {
	for (const String &prefix : hidden_prefixes) {
		if (in_name.begins_with(prefix)) {
			return true;
		}
	}
	return false;
}

// Each base setting is followed by its feature overrides.
void ProjectSettings::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	_THREAD_SAFE_METHOD_

	RBSet<ListedProjectSetting> bases;
	HashMap<String, LocalVector<ListedProjectSetting>> overrides;
	for (const KeyValue<StringName, VariantContainer> &E : props) {
		const String name = E.key;
		const ListedProjectSetting listed = { name, E.value.variant.get_type(), E.value.order, E.value.get_usage(_is_hidden(name)) };
		const int dot = name.rfind_char('.');
		if (dot != -1 && props.has(name.substr(0, dot))) {
			overrides[name.substr(0, dot)].push_back(listed);
		} else {
			bases.insert(listed);
		}
	}

	for (const ListedProjectSetting &base : bases) {
		const PropertyInfo *hint = custom_prop_info.getptr(base.name);
		PropertyInfo info = _describe_project_setting(base, hint);
#ifdef TOOLS_ENABLED
		if (!hint) {
			_copy_editor_setting_hint(base.name, info);
		}
#endif // TOOLS_ENABLED
		in_list_arg->push_back(info);

		const LocalVector<ListedProjectSetting> *variants = overrides.getptr(base.name);
		if (!variants) {
			continue;
		}
		for (const ListedProjectSetting &variant : *variants) {
			// An override without its own hint is edited like its base setting.
			const PropertyInfo *own = custom_prop_info.getptr(variant.name);
			in_list_arg->push_back(_describe_project_setting(variant, own ? own : hint));
		}
	}
}

#ifdef TOOLS_ENABLED
// A project's override of an editor setting is edited the way the editor setting is.
void ProjectSettings::_copy_editor_setting_hint(const String &in_name, PropertyInfo &out_info) const {
	if (!in_name.begins_with(EDITOR_SETTING_OVERRIDE_PREFIX)) {
		return;
	}
	const PropertyInfo *editor = editor_settings_info.getptr(in_name.trim_prefix(EDITOR_SETTING_OVERRIDE_PREFIX));
	if (editor) {
		out_info.usage = editor->usage;
		out_info.hint = editor->hint;
		out_info.hint_string = editor->hint_string;
	}
}

// Whether the method's first argument is the name of a setting.
static bool _takes_setting_name(const String &in_method) {
	static const char *const methods[] = { "has_setting", "set_setting", "get_setting", "get_setting_with_override",
		"set_order", "get_order", "set_initial_value", "set_as_basic", "set_as_internal", "set_restart_if_changed", "clear" };
	for (const char *method : methods) {
		if (in_method == method) {
			return true;
		}
	}
	return false;
}

void ProjectSettings::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	if (in_idx_arg == 0 && _takes_setting_name(in_function)) {
		for (const KeyValue<StringName, VariantContainer> &E : props) {
			out_options->push_back(String(E.key).quote());
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif // TOOLS_ENABLED

bool ProjectSettings::_property_can_revert(const StringName &in_name_arg) const {
	return props.has(in_name_arg) && !String(in_name_arg).begins_with(EDITOR_SETTING_OVERRIDE_PREFIX);
}

bool ProjectSettings::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	const RBMap<StringName, VariantContainer>::Element *found = props.find(in_name_arg);
	if (!found) {
		return false;
	}
	out_property = found->value().initial.duplicate();
	return true;
}

void ProjectSettings::set_initial_value(const String &in_name_arg, const Variant &in_value) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));

	// A copy, so editing an array or dictionary setting leaves its initial value alone.
	props[in_name_arg].initial = in_value.duplicate();
}

void ProjectSettings::set_restart_if_changed(const String &in_name_arg, bool in_restart) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].restart_if_changed = in_restart;
}

void ProjectSettings::set_as_basic(const String &in_name_arg, bool in_basic) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].basic = in_basic;
}

void ProjectSettings::set_as_internal(const String &in_name_arg, bool in_internal) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].internal = in_internal;
}

void ProjectSettings::set_ignore_value_in_docs(const String &in_name_arg, bool in_ignore) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
#ifdef DEBUG_ENABLED
	props[in_name_arg].ignore_value_in_docs = in_ignore;
#endif // DEBUG_ENABLED
}

bool ProjectSettings::get_ignore_value_in_docs(const String &in_name_arg) const {
	RETURN_VALUE_IF_MSG(!props.has(in_name_arg), false, vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
#ifdef DEBUG_ENABLED
	return props[in_name_arg].ignore_value_in_docs;
#else
	return false;
#endif // DEBUG_ENABLED
}

void ProjectSettings::add_hidden_prefix(const String &in_prefix) {
	RETURN_IF_MSG(hidden_prefixes.has(in_prefix), vformat("Hidden prefix '%s' already exists.", in_prefix));
	hidden_prefixes.push_back(in_prefix);
}

int ProjectSettings::get_order(const String &in_name_arg) const {
	RETURN_VALUE_IF_MSG(!props.has(in_name_arg), -1, vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	return props[in_name_arg].order;
}

void ProjectSettings::set_order(const String &in_name_arg, int in_order_arg) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].order = in_order_arg;
}

void ProjectSettings::set_builtin_order(const String &in_name_arg) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	if (props[in_name_arg].order >= NO_BUILTIN_ORDER_BASE) {
		props[in_name_arg].order = last_builtin_order++;
	}
}

bool ProjectSettings::is_builtin_setting(const String &in_name_arg) const {
	// Return true because a false negative is worse than a false positive.
	RETURN_VALUE_IF_MSG(!props.has(in_name_arg), true, vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	return props[in_name_arg].order < NO_BUILTIN_ORDER_BASE;
}

void ProjectSettings::clear(const String &in_name_arg) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	_erase_setting(in_name_arg);
	_queue_changed(in_name_arg);
}

void ProjectSettings::_add_property_info_bind(const Dictionary &in_info) {
	RETURN_IF_MSG(!in_info.has("name"), "Property info is missing \"name\" field.");
	RETURN_IF_MSG(!in_info.has("type"), "Property info is missing \"type\" field.");

	if (in_info.has("usage")) {
		PRINT_WARNING("\"usage\" is not supported in add_property_info().");
	}

	PropertyInfo pinfo;
	pinfo.name = in_info["name"];
	RETURN_IF(!props.has(pinfo.name));
	pinfo.type = Variant::Type(in_info["type"].operator int());
	RETURN_IF_BAD_INDEX(pinfo.type, Variant::VARIANT_MAX);

	if (in_info.has("hint")) {
		pinfo.hint = PropertyHint(in_info["hint"].operator int());
	}
	if (in_info.has("hint_string")) {
		pinfo.hint_string = in_info["hint_string"];
	}

	set_custom_property_info(pinfo);
}

void ProjectSettings::set_custom_property_info(const PropertyInfo &in_info) {
	const String &prop_name = in_info.name;
	RETURN_IF(!props.has(prop_name));
	custom_prop_info[prop_name] = in_info;
}

void ProjectSettings::_queue_changed(const StringName &in_name_arg) {
	changed_settings.insert(in_name_arg);

	// One deferred signal covers every change made before the queue next runs.
	const CallQueue *queue = MessageQueue::get_singleton();
	if (!is_changed && queue && queue->get_max_buffer_usage() != 0) {
		is_changed = true;
		member_callable(this, &ProjectSettings::_emit_changed).call_deferred();
	}
}

void ProjectSettings::_emit_changed() {
	if (is_changed) {
		is_changed = false;
		emit_signal("settings_changed");
		// Kept until now, so listeners can ask what changed.
		changed_settings.clear();
	}
}

PackedStringArray ProjectSettings::get_changed_settings() const {
	PackedStringArray names;
	for (const StringName &changed : changed_settings) {
		names.push_back(changed);
	}
	return names;
}

bool ProjectSettings::check_changed_settings_in_group(const String &in_setting_prefix) const {
	for (const StringName &changed : changed_settings) {
		if (String(changed).begins_with(in_setting_prefix)) {
			return true;
		}
	}
	return false;
}

void ProjectSettings::set_editor_setting_override(const String &in_setting, const Variant &in_value) {
	set_setting(EDITOR_SETTING_OVERRIDE_PREFIX + in_setting, in_value);
}

bool ProjectSettings::has_editor_setting_override(const String &in_setting) const {
	return has_setting(EDITOR_SETTING_OVERRIDE_PREFIX + in_setting);
}

Variant ProjectSettings::get_editor_setting_override(const String &in_setting) const {
	return get_setting(EDITOR_SETTING_OVERRIDE_PREFIX + in_setting);
}

void ProjectSettings::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_setting", "name"), &ProjectSettings::has_setting);
	ClassRegistry::bind_method(D_METHOD("set_setting", "name", "value"), &ProjectSettings::set_setting);
	ClassRegistry::bind_method(D_METHOD("get_setting", "name", "default_value"), &ProjectSettings::get_setting, DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("get_setting_with_override", "name"), &ProjectSettings::get_setting_with_override);
	ClassRegistry::bind_method(D_METHOD("get_global_class_list"), &ProjectSettings::get_global_class_list);
	ClassRegistry::bind_method(D_METHOD("get_setting_with_override_and_custom_features", "name", "features"), &ProjectSettings::get_setting_with_override_and_custom_features);
	ClassRegistry::bind_method(D_METHOD("set_order", "name", "position"), &ProjectSettings::set_order);
	ClassRegistry::bind_method(D_METHOD("get_order", "name"), &ProjectSettings::get_order);
	ClassRegistry::bind_method(D_METHOD("set_initial_value", "name", "value"), &ProjectSettings::set_initial_value);
	ClassRegistry::bind_method(D_METHOD("set_as_basic", "name", "basic"), &ProjectSettings::set_as_basic);
	ClassRegistry::bind_method(D_METHOD("set_as_internal", "name", "internal"), &ProjectSettings::set_as_internal);
	ClassRegistry::bind_method(D_METHOD("add_property_info", "hint"), &ProjectSettings::_add_property_info_bind);
	ClassRegistry::bind_method(D_METHOD("set_restart_if_changed", "name", "restart"), &ProjectSettings::set_restart_if_changed);
	ClassRegistry::bind_method(D_METHOD("clear", "name"), &ProjectSettings::clear);
	ClassRegistry::bind_method(D_METHOD("localize_path", "path"), &ProjectSettings::localize_path);
	ClassRegistry::bind_method(D_METHOD("globalize_path", "path"), &ProjectSettings::globalize_path);
	ClassRegistry::bind_method(D_METHOD("save"), &ProjectSettings::save);
	ClassRegistry::bind_method(D_METHOD("load_resource_pack", "pack", "replace_files", "offset"), &ProjectSettings::load_resource_pack, DEFVAL(true), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("save_custom", "file"), &ProjectSettings::_save_custom_bnd);

	ClassRegistry::bind_method(D_METHOD("get_changed_settings"), &ProjectSettings::get_changed_settings);
	ClassRegistry::bind_method(D_METHOD("check_changed_settings_in_group", "setting_prefix"), &ProjectSettings::check_changed_settings_in_group);
	ADD_SIGNAL(MethodInfo("settings_changed"));
}

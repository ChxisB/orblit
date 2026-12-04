/**************************************************************************/
/*  editor_scene_exporter_gltf_settings.cpp                               */

#include "editor_scene_exporter_gltf_settings.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"

const uint32_t PROP_EDITOR_SCRIPT_VAR = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_SCRIPT_VARIABLE;

bool EditorSceneExporterGLTFSettings::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name_str = String(in_name_arg);
	if (name_str.contains_char('/')) {
		return _set_extension_setting(name_str, in_value);
	}
	if (in_name_arg == StringName("image_format")) {
		_document->set_image_format(in_value);
		emit_signal(CoreStringName(property_list_changed));
		return true;
	}
	if (in_name_arg == StringName("lossy_quality")) {
		_document->set_lossy_quality(in_value);
		return true;
	}
	if (in_name_arg == StringName("fallback_image_format")) {
		_document->set_fallback_image_format(in_value);
		emit_signal(CoreStringName(property_list_changed));
		return true;
	}
	if (in_name_arg == StringName("fallback_image_quality")) {
		_document->set_fallback_image_quality(in_value);
		return true;
	}
	if (in_name_arg == StringName("root_node_mode")) {
		_document->set_root_node_mode((GLTFDocument::RootNodeMode)(int64_t)in_value);
		return true;
	}
	if (in_name_arg == StringName("visibility_mode")) {
		_document->set_visibility_mode((GLTFDocument::VisibilityMode)(int64_t)in_value);
		return true;
	}
	return false;
}

bool EditorSceneExporterGLTFSettings::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name_str = String(in_name_arg);
	if (name_str.contains_char('/')) {
		return _get_extension_setting(name_str, out_ret);
	}
	if (in_name_arg == StringName("image_format")) {
		out_ret = _document->get_image_format();
		return true;
	}
	if (in_name_arg == StringName("lossy_quality")) {
		out_ret = _document->get_lossy_quality();
		return true;
	}
	if (in_name_arg == StringName("fallback_image_format")) {
		out_ret = _document->get_fallback_image_format();
		return true;
	}
	if (in_name_arg == StringName("fallback_image_quality")) {
		out_ret = _document->get_fallback_image_quality();
		return true;
	}
	if (in_name_arg == StringName("root_node_mode")) {
		out_ret = _document->get_root_node_mode();
		return true;
	}
	if (in_name_arg == StringName("visibility_mode")) {
		out_ret = _document->get_visibility_mode();
		return true;
	}
	return false;
}

void EditorSceneExporterGLTFSettings::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (PropertyInfo prop : _property_list) {
		if (prop.name == "lossy_quality") {
			const String image_format = get("image_format");
			const bool is_image_format_lossy = image_format == "JPEG" || image_format.containsn("Lossy");
			prop.usage = is_image_format_lossy ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_STORAGE;
		}
		if (prop.name == "fallback_image_format") {
			const String image_format = get("image_format");
			const bool is_image_format_extension = image_format != "None" && image_format != "PNG" && image_format != "JPEG";
			prop.usage = is_image_format_extension ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_STORAGE;
		}
		if (prop.name == "fallback_image_quality") {
			const String image_format = get("image_format");
			const bool is_image_format_extension = image_format != "None" && image_format != "PNG" && image_format != "JPEG";
			const String fallback_format = get("fallback_image_format");
			prop.usage = (is_image_format_extension && fallback_format != "None") ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_STORAGE;
		}
		in_list_arg->push_back(prop);
	}
}

void EditorSceneExporterGLTFSettings::_on_extension_property_list_changed() {
	generate_property_list(_document);
	emit_signal(CoreStringName(property_list_changed));
}

bool EditorSceneExporterGLTFSettings::_set_extension_setting(const String &in_name_str, const Variant &in_value) {
	PackedStringArray split = String(in_name_str).split("/", true, 1);
	if (!_config_name_to_extension_map.has(split[0])) {
		return false;
	}
	Ref<GLTFDocumentExtension> extension = _config_name_to_extension_map[split[0]];
	bool valid;
	extension->set(split[1], in_value, &valid);
	return valid;
}

bool EditorSceneExporterGLTFSettings::_get_extension_setting(const String &in_name_str, Variant &out_ret) const {
	PackedStringArray split = String(in_name_str).split("/", true, 1);
	if (!_config_name_to_extension_map.has(split[0])) {
		return false;
	}
	Ref<GLTFDocumentExtension> extension = _config_name_to_extension_map[split[0]];
	bool valid;
	out_ret = extension->get(split[1], &valid);
	return valid;
}

String get_friendly_config_prefix(Ref<GLTFDocumentExtension> in_extension) {
	String config_prefix = in_extension->get_name();
	if (!config_prefix.is_empty()) {
		return config_prefix;
	}
	const Ref<Script> script = in_extension->get_script();
	if (script.is_valid()) {
		config_prefix = String(script->get_global_name()).trim_prefix("GLTFDocumentExtension").trim_suffix("GLTFDocumentExtension");
		if (!config_prefix.is_empty()) {
			return config_prefix;
		}
	}
	const String class_name = in_extension->get_class_name();
	config_prefix = class_name.trim_prefix("GLTFDocumentExtension").trim_suffix("GLTFDocumentExtension");
	if (!config_prefix.is_empty()) {
		return config_prefix;
	}
	PackedStringArray supported_extensions = in_extension->get_supported_extensions();
	if (supported_extensions.size() > 0) {
		return supported_extensions[0];
	}
	return "Unknown GLTFDocumentExtension";
}

bool is_any_node_invisible(Entity *in_node_arg) {
	Callable::CallError err;
	bool visible = in_node_arg->callp(SCENE_NAME(is_visible), nullptr, 0, err);
	if (err.error == Callable::CallError::CALL_OK && !visible) {
		return true;
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (is_any_node_invisible(in_node_arg->get_child(i))) {
			return true;
		}
	}
	return false;
}

// Run this before popping up the export settings, because the extensions may have changed.
void EditorSceneExporterGLTFSettings::generate_property_list(Ref<GLTFDocument> in_document, Entity *in_root) {
	_property_list.clear();
	_document = in_document;
	String image_format_hint_string = "None,PNG,JPEG";
	const Vector<Ref<GLTFDocumentExtension>> all_extensions = GLTFDocument::get_all_gltf_document_extensions();
	// If an extension allows saving images in different formats, add to the enum.
	for (const Ref<GLTFDocumentExtension> &extension : all_extensions) {
		PackedStringArray saveable_image_formats = extension->get_saveable_image_formats();
		for (int i = 0; i < saveable_image_formats.size(); i++) {
			image_format_hint_string += "," + saveable_image_formats[i];
		}
	}
	// Add top-level properties (in addition to what register_members registers).
	PropertyInfo image_format_prop = PropertyInfo(Variant::STRING, "image_format", PROPERTY_HINT_ENUM, image_format_hint_string);
	_property_list.push_back(image_format_prop);
	PropertyInfo lossy_quality_prop = PropertyInfo(Variant::FLOAT, "lossy_quality", PROPERTY_HINT_RANGE, "0,1,0.01");
	_property_list.push_back(lossy_quality_prop);
	PropertyInfo fallback_image_format_prop = PropertyInfo(Variant::STRING, "fallback_image_format", PROPERTY_HINT_ENUM, "None,PNG,JPEG");
	_property_list.push_back(fallback_image_format_prop);
	PropertyInfo fallback_image_quality_prop = PropertyInfo(Variant::FLOAT, "fallback_image_quality", PROPERTY_HINT_RANGE, "0,1,0.01");
	_property_list.push_back(fallback_image_quality_prop);
	PropertyInfo root_node_mode_prop = PropertyInfo(Variant::INT, "root_node_mode", PROPERTY_HINT_ENUM, "Single Root,Keep Root,Multi Root");
	_property_list.push_back(root_node_mode_prop);
	// If the scene contains any non-visible nodes, show the visibility mode setting.
	if (in_root != nullptr && is_any_node_invisible(in_root)) {
		PropertyInfo visibility_mode_prop = PropertyInfo(Variant::INT, "visibility_mode", PROPERTY_HINT_ENUM, "Include & Required,Include & Optional,Exclude");
		_property_list.push_back(visibility_mode_prop);
	}
	// Now that the above code set up base glTF stuff, add properties from all document extensions.
	for (const Ref<GLTFDocumentExtension> &extension : all_extensions) {
		// Set up to listen for property changes.
		const Callable on_prop_changed = member_callable(this, &EditorSceneExporterGLTFSettings::_on_extension_property_list_changed);
		if (!extension->is_connected(CoreStringName(property_list_changed), on_prop_changed)) {
			extension->connect(CoreStringName(property_list_changed), on_prop_changed);
		}
		const String config_prefix = get_friendly_config_prefix(extension);
		_config_name_to_extension_map[config_prefix] = extension;
		// Look through the extension's properties and find the relevant ones.
		List<PropertyInfo> export_prop_list = extension->export_get_property_list(in_root);
		for (const PropertyInfo &prop : export_prop_list) {
			PropertyInfo ext_prop = prop;
			ext_prop.name = config_prefix + "/" + prop.name;
			_property_list.push_back(ext_prop);
		}
		List<PropertyInfo> ext_prop_list;
		extension->get_property_list(&ext_prop_list);
		for (const PropertyInfo &prop : ext_prop_list) {
			// We only want properties that will show up in the exporter
			// settings list. Exclude Resource's properties, as they are
			// not relevant to the exporter. Include any user-defined script
			// variables exposed to the editor (PROP_EDITOR_SCRIPT_VAR).
			if ((prop.usage & PROP_EDITOR_SCRIPT_VAR) == PROP_EDITOR_SCRIPT_VAR) {
				PropertyInfo ext_prop = prop;
				ext_prop.name = config_prefix + "/" + prop.name;
				_property_list.push_back(ext_prop);
			}
		}
	}
}

String EditorSceneExporterGLTFSettings::get_copyright() const {
	return _copyright;
}

void EditorSceneExporterGLTFSettings::set_copyright(const String &in_copyright) {
	_copyright = in_copyright;
}

void EditorSceneExporterGLTFSettings::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_copyright"), &EditorSceneExporterGLTFSettings::get_copyright);
	ClassRegistry::bind_method(D_METHOD("set_copyright", "copyright"), &EditorSceneExporterGLTFSettings::set_copyright);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "copyright", PROPERTY_HINT_PLACEHOLDER_TEXT, "Example: 2014 Godette"), "set_copyright", "get_copyright");

	ClassRegistry::bind_method(D_METHOD("get_bake_fps"), &EditorSceneExporterGLTFSettings::get_bake_fps);
	ClassRegistry::bind_method(D_METHOD("set_bake_fps", "bake_fps"), &EditorSceneExporterGLTFSettings::set_bake_fps);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bake_fps", PROPERTY_HINT_RANGE, "0.001,120,0.0001,or_greater"), "set_bake_fps", "get_bake_fps");
}

double EditorSceneExporterGLTFSettings::get_bake_fps() const {
	return _bake_fps;
}

void EditorSceneExporterGLTFSettings::set_bake_fps(const double in_bake_fps) {
	_bake_fps = in_bake_fps;
}

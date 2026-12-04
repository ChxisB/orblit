/**************************************************************************/
/*  dedicated_server_export_plugin.cpp                                    */

#include "dedicated_server_export_plugin.h"

EditorExportPreset::FileExportMode DedicatedServerExportPlugin::_get_export_mode_for_path(const String &in_path) {
	Ref<EditorExportPreset> preset = get_export_preset();
	RETURN_VALUE_IF(preset.is_null(), EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED);

	EditorExportPreset::FileExportMode mode = preset->get_file_export_mode(in_path);
	if (mode != EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
		return mode;
	}

	String path = in_path;
	if (path.begins_with("res://")) {
		path = path.substr(6);
	}

	Vector<String> parts = path.split("/");

	while (parts.size() > 0) {
		parts.resize(parts.size() - 1);

		String test_path = "res://";
		if (parts.size() > 0) {
			test_path += String("/").join(parts) + "/";
		}

		mode = preset->get_file_export_mode(test_path);
		if (mode != EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
			break;
		}
	}

	return mode;
}

PackedStringArray DedicatedServerExportPlugin::_get_export_features(const Ref<EditorExportPlatform> &in_platform, bool in_debug) const {
	PackedStringArray ret;

	Ref<EditorExportPreset> preset = get_export_preset();
	RETURN_VALUE_IF(preset.is_null(), ret);

	if (preset->is_dedicated_server()) {
		ret.append("dedicated_server");
	}
	return ret;
}

uint64_t DedicatedServerExportPlugin::_get_customization_configuration_hash() const {
	Ref<EditorExportPreset> preset = get_export_preset();
	RETURN_VALUE_IF(preset.is_null(), 0);

	if (preset->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		return 0;
	}

	return preset->get_customized_files().hash();
}

bool DedicatedServerExportPlugin::_begin_customize_scenes(const Ref<EditorExportPlatform> &in_platform, const Vector<String> &in_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	RETURN_VALUE_IF(preset.is_null(), false);

	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;

	return preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
}

bool DedicatedServerExportPlugin::_begin_customize_resources(const Ref<EditorExportPlatform> &in_platform, const Vector<String> &in_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	RETURN_VALUE_IF(preset.is_null(), false);

	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;

	return preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
}

Entity *DedicatedServerExportPlugin::_customize_scene(Entity *in_root, const String &in_path) {
	// Simply set the export mode based on the scene path. All the real
	// customization happens in _customize_resource().
	current_export_mode = _get_export_mode_for_path(in_path);
	return nullptr;
}

Ref<Resource> DedicatedServerExportPlugin::_customize_resource(const Ref<Resource> &in_resource, const String &in_path) {
	// If the resource has a path, we use that to get our export mode. But if it
	// doesn't, we assume that this resource is embedded in the last resource with
	// a path.
	if (in_path != "") {
		current_export_mode = _get_export_mode_for_path(in_path);
	}

	if (in_resource.is_valid() && current_export_mode == EditorExportPreset::MODE_FILE_STRIP) {
		Callable::CallError err;
		Ref<Resource> result = in_resource->callp("create_placeholder", nullptr, 0, err);
		if (err.error == Callable::CallError::CALL_OK) {
			return result;
		}
	}

	return Ref<Resource>();
}

void DedicatedServerExportPlugin::_end_customize_scenes() {
	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
}

void DedicatedServerExportPlugin::_end_customize_resources() {
	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
}

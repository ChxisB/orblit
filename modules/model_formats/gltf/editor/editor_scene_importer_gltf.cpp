/**************************************************************************/
/*  editor_scene_importer_gltf.cpp                                        */

#include "editor_scene_importer_gltf.h"

#include "../gltf_defines.h"
#include "../gltf_document.h"

#include "core/io/resource_importer.h"

void EditorSceneFormatImporterGLTF::get_extensions(List<String> *out_extensions) const {
	out_extensions->push_back("gltf");
	out_extensions->push_back("glb");
}

Entity *EditorSceneFormatImporterGLTF::import_scene(const String &in_path, uint32_t in_flags_arg,
		const HashMap<StringName, Variant> &in_options,
		List<String> *out_missing_deps, Error *out_err) {
	Ref<GLTFDocument> gltf_doc;
	gltf_doc.instantiate();
	Ref<GLTFState> gltf_state;
	gltf_state.instantiate();
	if (in_options.has("gltf/naming_version")) {
		int naming_version = in_options["gltf/naming_version"];
		gltf_doc->set_naming_version(naming_version);
	}
	if (in_options.has("gltf/embedded_image_handling")) {
		int32_t enum_option = in_options["gltf/embedded_image_handling"];
		gltf_state->set_handle_binary_image_mode((GLTFState::HandleBinaryImageMode)enum_option);
	}
	if (in_options.has("gltf/texture_map_mode")) {
		int32_t enum_option = in_options["gltf/texture_map_mode"];
		gltf_doc->set_texture_map_mode((GLTFDocument::TextureMapMode)enum_option);
	}
	if (in_options.has(CACHED_NAME("nodes/import_as_skeleton_bones")) ? (bool)in_options[CACHED_NAME("nodes/import_as_skeleton_bones")] : false) {
		gltf_state->set_import_as_skeleton_bones(true);
	}
	if (in_options.has(CACHED_NAME("extract_path"))) {
		gltf_state->set_extract_path(in_options["extract_path"]);
	}
	gltf_state->set_bake_fps(in_options["animation/fps"]);
	Error err = gltf_doc->append_from_file(in_path, gltf_state, in_flags_arg);
	if (err != OK) {
		if (out_err) {
			*out_err = err;
		}
		return nullptr;
	}
	if (in_options.has("animation/import")) {
		gltf_state->set_create_animations(bool(in_options["animation/import"]));
	}

	return gltf_doc->generate_scene(gltf_state, gltf_state->get_bake_fps(), (bool)in_options["animation/trimming"], false);
}

void EditorSceneFormatImporterGLTF::get_import_options(const String &in_path,
		List<ResourceImporter::ImportOption> *out_options) {
	String file_extension = in_path.get_extension().to_lower();
	// Returns all the options when path is empty because that means it's for the Project Settings.
	if (in_path.is_empty() || file_extension == "gltf" || file_extension == "glb") {
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::INT, "gltf/naming_version", PROPERTY_HINT_ENUM, "Orblit 4.0 or 4.1,Orblit 4.2 to 4.4,Orblit 4.5 or later"), 2));
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::INT, "gltf/embedded_image_handling", PROPERTY_HINT_ENUM, "Discard All Textures,Extract Textures,Embed as Basis Universal,Embed as Uncompressed", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), GLTFState::HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES));
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::INT, "gltf/texture_map_mode", PROPERTY_HINT_ENUM, "Do Not Remap,Remap to StandardMaterial3D", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), GLTFDocument::TEXTURE_MAP_MODE_REMAP_TO_STANDARD_MATERIAL));
	}
}

void EditorSceneFormatImporterGLTF::handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {
	if (!in_import_params.has("gltf/texture_map_mode")) {
		// If an existing import file is missing the glTF
		// texture map mode, we need to use "Do Not Remap".
		in_import_params["gltf/texture_map_mode"] = (int64_t)GLTFDocument::TEXTURE_MAP_MODE_DO_NOT_REMAP;
	}
}

Variant EditorSceneFormatImporterGLTF::get_option_visibility(const String &in_path, const String &in_scene_import_type,
		const String &in_option, const HashMap<StringName, Variant> &in_options) {
	return true;
}

/**************************************************************************/
/*  editor_scene_importer_ufbx.cpp                                        */

#include "editor_scene_importer_ufbx.h"

#include "../fbx_document.h"
#include "editor_scene_importer_fbx2gltf.h"

#include "core/config/project_settings.h"
#include "core/io/resource_importer.h"

void EditorSceneFormatImporterUFBX::get_extensions(List<String> *out_extensions) const {
	out_extensions->push_back("fbx");
}

Entity *EditorSceneFormatImporterUFBX::import_scene(const String &in_path, uint32_t in_flags_arg,
		const HashMap<StringName, Variant> &in_options,
		List<String> *out_missing_deps, Error *out_err) {
	// FIXME: Hack to work around GH-86309.
	if (in_options.has("fbx/importer") && int(in_options["fbx/importer"]) == FBX_IMPORTER_FBX2GLTF && GET_PROJECT_SETTING_CACHED(bool, "filesystem/import/fbx2gltf/enabled")) {
		Ref<EditorSceneFormatImporterFBX2GLTF> fbx2gltf_importer;
		fbx2gltf_importer.instantiate();
		Entity *scene = fbx2gltf_importer->import_scene(in_path, in_flags_arg, in_options, out_missing_deps, out_err);
		if (out_err && *out_err == OK) {
			return scene;
		} else {
			return nullptr;
		}
	}
	Ref<FBXDocument> fbx;
	fbx.instantiate();
	Ref<FBXState> state;
	state.instantiate();
	print_verbose(vformat("FBX path: %s", in_path));
	String path = ProjectSettings::get_singleton()->globalize_path(in_path);
	if (in_options.has("fbx/naming_version")) {
		int naming_version = in_options["fbx/naming_version"];
		fbx->set_naming_version(naming_version);
	}
	bool allow_geometry_helper_nodes = in_options.has("fbx/allow_geometry_helper_nodes") ? (bool)in_options["fbx/allow_geometry_helper_nodes"] : false;
	if (allow_geometry_helper_nodes) {
		state->set_allow_geometry_helper_nodes(allow_geometry_helper_nodes);
	}
	if (in_options.has("fbx/embedded_image_handling")) {
		const int32_t enum_option = in_options["fbx/embedded_image_handling"];
		state->set_handle_binary_image_mode((GLTFState::HandleBinaryImageMode)enum_option);
	}
	if (in_options.has(CACHED_NAME("nodes/import_as_skeleton_bones")) ? (bool)in_options[CACHED_NAME("nodes/import_as_skeleton_bones")] : false) {
		state->set_import_as_skeleton_bones(true);
	}
	in_flags_arg |= EditorSceneFormatImporter::IMPORT_USE_NAMED_SKIN_BINDS;
	state->set_bake_fps(in_options["animation/fps"]);
	Error err = fbx->append_from_file(path, state, in_flags_arg, in_path.get_base_dir());
	if (err != OK) {
		if (out_err) {
			*out_err = FAILED;
		}
		return nullptr;
	}
	return fbx->generate_scene(state, state->get_bake_fps(), (bool)in_options["animation/trimming"], false);
}

Variant EditorSceneFormatImporterUFBX::get_option_visibility(const String &in_path, const String &in_scene_import_type,
		const String &in_option, const HashMap<StringName, Variant> &in_options) {
	return true;
}

void EditorSceneFormatImporterUFBX::get_import_options(const String &in_path,
		List<ResourceImporter::ImportOption> *out_options) {
	// Returns all the options when path is empty because that means it's for the Project Settings.
	if (in_path.is_empty() || in_path.has_extension("fbx")) {
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::INT, "fbx/importer", PROPERTY_HINT_ENUM, "ufbx,FBX2glTF"), FBX_IMPORTER_UFBX));
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::BOOL, "fbx/allow_geometry_helper_nodes"), false));
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::INT, "fbx/embedded_image_handling", PROPERTY_HINT_ENUM, "Discard All Textures,Extract Textures,Embed as Basis Universal,Embed as Uncompressed", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), FBXState::HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES));
		out_options->push_back(ResourceImporterScene::ImportOption(PropertyInfo(Variant::INT, "fbx/naming_version", PROPERTY_HINT_ENUM, "Orblit 4.0 or 4.1,Orblit 4.2 to 4.4,Orblit 4.5 or later"), 2));
	}
}

void EditorSceneFormatImporterUFBX::handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {
	if (!in_import_params.has("fbx/importer")) {
		in_import_params["fbx/importer"] = EditorSceneFormatImporterUFBX::FBX_IMPORTER_FBX2GLTF;
	}
}

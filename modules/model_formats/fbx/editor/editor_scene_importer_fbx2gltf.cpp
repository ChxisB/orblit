/**************************************************************************/
/*  editor_scene_importer_fbx2gltf.cpp                                    */

#include "editor_scene_importer_fbx2gltf.h"

#include "editor_scene_importer_ufbx.h"

#include "core/config/project_settings.h"
#include "core/io/resource_importer.h"
#include "core/os/os.h"
#include "editor/settings/editor_settings.h"

#include "modules/model_formats/gltf/gltf_document.h"

void EditorSceneFormatImporterFBX2GLTF::get_extensions(List<String> *out_extensions) const {
	out_extensions->push_back("fbx");
}

Entity *EditorSceneFormatImporterFBX2GLTF::import_scene(const String &in_path, uint32_t in_flags_arg,
		const HashMap<StringName, Variant> &in_options,
		List<String> *out_missing_deps, Error *out_err) {
	// FIXME: Hack to work around GH-86309.
	if (in_options.has("fbx/importer") && int(in_options["fbx/importer"]) == EditorSceneFormatImporterUFBX::FBX_IMPORTER_UFBX) {
		Ref<EditorSceneFormatImporterUFBX> fbx2gltf_importer;
		fbx2gltf_importer.instantiate();
		Entity *scene = fbx2gltf_importer->import_scene(in_path, in_flags_arg, in_options, out_missing_deps, out_err);
		if (out_err && *out_err == OK) {
			return scene;
		} else {
			return nullptr;
		}
	}

	// Get global paths for source and sink.

	// Don't use `c_escape()` as it can generate broken paths. These paths will be
	// enclosed in double quotes by OS::execute(), so we only need to escape those.
	// `c_escape_multiline()` seems to do this (escapes `\` and `"` only).
	const String source_global = ProjectSettings::get_singleton()->globalize_path(in_path).c_escape_multiline();
	const String sink = ProjectSettings::get_singleton()->get_imported_files_path().path_join(
			vformat("%s-%s.glb", in_path.get_file().get_basename(), in_path.md5_text()));
	const String sink_global = ProjectSettings::get_singleton()->globalize_path(sink).c_escape_multiline();

	// Run fbx2gltf.

	String fbx2gltf_path = GET_EDITOR_SETTING("filesystem/import/fbx/fbx2gltf_path");

	List<String> args;
	args.push_back("--pbr-metallic-roughness");
	args.push_back("--input");
	args.push_back(source_global);
	args.push_back("--output");
	args.push_back(sink_global);
	args.push_back("--binary");

	String standard_out;
	int ret;
	OS::get_singleton()->execute(fbx2gltf_path, args, &standard_out, &ret, true);
	print_verbose(fbx2gltf_path);
	print_verbose(standard_out);

	if (ret != 0) {
		if (out_err) {
			*out_err = ERR_SCRIPT_FAILED;
		}
		PRINT_ERROR(vformat("FBX conversion to glTF failed with error: %d.", ret));
		return nullptr;
	}

	// Import the generated glTF.

	// Use GLTFDocument instead of glTF importer to keep image references.
	Ref<GLTFDocument> gltf;
	gltf.instantiate();
	Ref<GLTFState> state;
	state.instantiate();
	if (in_options.has("fbx/naming_version")) {
		int naming_version = in_options["fbx/naming_version"];
		gltf->set_naming_version(naming_version);
	}
	if (in_options.has(CACHED_NAME("nodes/import_as_skeleton_bones")) ? (bool)in_options[CACHED_NAME("nodes/import_as_skeleton_bones")] : false) {
		state->set_import_as_skeleton_bones(true);
	}
	print_verbose(vformat("glTF path: %s", sink));
	Error err = gltf->append_from_file(sink, state, in_flags_arg, in_path.get_base_dir());
	if (err != OK) {
		if (out_err) {
			*out_err = FAILED;
		}
		return nullptr;
	}

	return gltf->generate_scene(state, (float)in_options["animation/fps"], (bool)in_options["animation/trimming"], false);
}

Variant EditorSceneFormatImporterFBX2GLTF::get_option_visibility(const String &in_path, const String &in_scene_import_type,
		const String &in_option, const HashMap<StringName, Variant> &in_options) {
	// Remove all the FBX options except for 'fbx/importer' if the importer is fbx2gltf.
	// These options are available only for ufbx.
	if (in_option.begins_with("fbx/") && in_option != "fbx/importer" && in_options.has("fbx/importer") && int(in_options["fbx/importer"]) == EditorSceneFormatImporterUFBX::FBX_IMPORTER_FBX2GLTF) {
		return false;
	}
	return true;
}

#define ADD_OPTION_ENUM(PATH, ENUM_HINT, VALUE) \
	out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::INT, CACHED_NAME(PATH), PROPERTY_HINT_ENUM, ENUM_HINT), VALUE));

void EditorSceneFormatImporterFBX2GLTF::get_import_options(const String &in_path,
		List<ResourceImporter::ImportOption> *out_options) {
	// This function must be empty to avoid both FBX2glTF and UFBX adding the same options to FBX files.
}

void EditorSceneFormatImporterFBX2GLTF::handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {
	if (!in_import_params.has("fbx/importer")) {
		in_import_params["fbx/importer"] = EditorSceneFormatImporterUFBX::FBX_IMPORTER_UFBX;
	}
}

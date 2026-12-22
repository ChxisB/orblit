/**************************************************************************/
/*  fbx_document.cpp                                                      */

#include "fbx_document.h"

#include "fbx_load.h"

#include "core/io/file_access.h"
#include "core/io/file_access_memory.h"
#include "scene/animation/animation_player.h"
#include "scene/spatial/entity_spatial.h"

#include "modules/model_formats/gltf/skin_tool.h"

namespace {

void apply_import_flags(FBXState &r_state, uint32_t in_flags) {
	r_state.set_use_named_skin_binds(in_flags & GLTFDocument::IMPORT_FLAG_USE_NAMED_SKIN_BINDS);
	r_state.set_discard_meshes_and_materials(in_flags & GLTFDocument::IMPORT_FLAG_DISCARD_MESHES_AND_MATERIALS);
}

// The entry an extension reads for one node, empty when the file carries none.
Dictionary node_json_of(const Dictionary &in_json, GLTFNodeIndex in_index) {
	if (!in_json.has("nodes")) {
		return Dictionary();
	}
	const Array nodes = in_json["nodes"];
	if (in_index < 0 || in_index >= nodes.size()) {
		return Dictionary();
	}
	return nodes[in_index];
}

} // namespace

Error FBXDocument::append_from_file(const String &in_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg, const String &in_base_path) {
	Ref<FBXState> state = in_state_arg;
	RETURN_VALUE_IF(state.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_path.is_empty(), ERR_FILE_NOT_FOUND);
	// Both are assigned directly. The setters would also pick an extraction folder.
	state->filename = in_path.get_file().get_basename();
	apply_import_flags(**state, in_flags_arg);
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	RETURN_VALUE_IF(err != OK, ERR_FILE_CANT_OPEN);
	RETURN_VALUE_IF(file.is_null(), ERR_FILE_CANT_OPEN);
	const String base_path = in_base_path.is_empty() ? in_path.get_base_dir() : in_base_path;
	state->base_path = base_path;
	err = _parse(state, base_path, file);
	RETURN_VALUE_IF(err != OK, err);
	return _run_post_parse(state);
}

Error FBXDocument::append_from_buffer(const PackedByteArray &in_bytes_arg, const String &in_base_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg) {
	Ref<FBXState> state = in_state_arg;
	RETURN_VALUE_IF(state.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_NULL(in_bytes_arg.ptr(), ERR_INVALID_DATA);
	apply_import_flags(**state, in_flags_arg);

	Ref<FileAccessMemory> file_access;
	file_access.instantiate();
	file_access->open_custom(in_bytes_arg.ptr(), in_bytes_arg.size());
	state->base_path = in_base_path.get_base_dir();
	const Error err = _parse(state, state->base_path, file_access);
	RETURN_VALUE_IF(err != OK, err);
	return _run_post_parse(state);
}

Error FBXDocument::_run_post_parse(Ref<FBXState> in_state_arg) {
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		const Error err = ext->import_post_parse(in_state_arg);
		RETURN_VALUE_IF(err != OK, err);
	}
	return OK;
}

Error FBXDocument::_parse(Ref<FBXState> in_state_arg, const String &in_path, Ref<FileAccess> in_file) {
	in_state_arg->scene.reset();
	if (in_file.is_null()) {
		return FAILED;
	}

	FBXLoad::Options options;
	options.geometry_helper_nodes = in_state_arg->get_allow_geometry_helper_nodes();
	options.discard_meshes_and_materials = in_state_arg->get_discard_meshes_and_materials();
	ufbx_error error;
	in_state_arg->scene.reset(FBXLoad::load_scene(in_file.ptr(), options, error));
	if (!in_state_arg->scene.get()) {
		char err_buf[512];
		ufbx_format_error(err_buf, sizeof(err_buf), &error);
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_PARSE_ERROR, err_buf);
	}
	FBXLoad::report_warnings(*in_state_arg->scene.get());

	// Each extension decides from the file whether it takes part.
	document_extensions.clear();
	for (Ref<GLTFDocumentExtension> ext : all_document_extensions) {
		CONTINUE_IF(ext.is_null());
		if (ext->import_preflight(in_state_arg, in_state_arg->json["extensionsUsed"]) == OK) {
			document_extensions.push_back(ext);
		}
	}

	const Error err = _parse_fbx_state(in_state_arg, in_path);
	RETURN_VALUE_IF(err != OK, err);
	return OK;
}

Error FBXDocument::_parse_fbx_state(Ref<FBXState> in_state_arg, const String &in_search_path) {
	RETURN_VALUE_IF_NULL(in_state_arg->scene.get(), ERR_PARSE_ERROR);

	// Skins decide the skeletons, and meshes, lights and clips refer to both.
	Error err = _read_hierarchy(in_state_arg, in_search_path);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	err = _build_skeletons(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	err = _read_content(in_state_arg);
	RETURN_VALUE_IF(err != OK, ERR_PARSE_ERROR);
	_assign_node_names(in_state_arg);

	// This node becomes the root of the scene. generate_scene() finds it as the
	// owner of the first root node.
	Entity3D *root = heap_new(Entity3D);
	for (const GLTFNodeIndex node : in_state_arg->root_nodes) {
		_generate_scene_node(in_state_arg, node, root, root);
	}
	return OK;
}

Error FBXDocument::_read_hierarchy(Ref<FBXState> in_state_arg, const String &in_search_path) {
	Error err = _parse_scenes(in_state_arg);
	if (err != OK) {
		return err;
	}
	err = _parse_nodes(in_state_arg);
	if (err != OK) {
		return err;
	}
	// Materials refer to images, so images come first.
	if (!in_state_arg->get_discard_meshes_and_materials()) {
		err = _parse_images(in_state_arg, in_search_path);
		if (err != OK) {
			return err;
		}
		err = _parse_materials(in_state_arg);
		if (err != OK) {
			return err;
		}
	}
	return _parse_skins(in_state_arg);
}

Error FBXDocument::_build_skeletons(Ref<FBXState> in_state_arg) {
	// With skeleton bones the whole file hangs from its root nodes. Otherwise each
	// skin finds its own root, and naming versions before 2 turn the plain nodes
	// under a joint into bones too.
	const bool as_bones = in_state_arg->get_import_as_skeleton_bones();
	const Vector<GLTFNodeIndex> single_roots = as_bones ? in_state_arg->root_nodes : Vector<GLTFNodeIndex>();
	Error err = SkinTool::_determine_skeletons(in_state_arg->skins, in_state_arg->nodes, in_state_arg->skeletons, single_roots, as_bones || _naming_version < 2);
	if (err != OK) {
		return err;
	}
	err = SkinTool::_create_skeletons(in_state_arg->unique_names, in_state_arg->skins, in_state_arg->nodes, in_state_arg->skeleton3d_to_fbx_skeleton, in_state_arg->skeletons, in_state_arg->scene_nodes, _naming_version);
	if (err != OK) {
		return err;
	}
	return SkinTool::_create_skins(in_state_arg->skins, in_state_arg->nodes, in_state_arg->get_use_named_skin_binds(), in_state_arg->unique_names);
}

Error FBXDocument::_read_content(Ref<FBXState> in_state_arg) {
	Error err = _parse_meshes(in_state_arg);
	if (err != OK) {
		return err;
	}
	err = _parse_lights(in_state_arg);
	if (err != OK) {
		return err;
	}
	err = _parse_cameras(in_state_arg);
	if (err != OK) {
		return err;
	}
	return _parse_animations(in_state_arg);
}

Entity *FBXDocument::generate_scene(Ref<GLTFState> in_state_arg, float in_bake_fps, bool in_trimming, bool in_remove_immutable_tracks) {
	Ref<FBXState> state = in_state_arg;
	RETURN_VALUE_IF(state.is_null(), nullptr);
	RETURN_VALUE_IF_BAD_INDEX(0, state->root_nodes.size(), nullptr);
	in_state_arg->set_bake_fps(in_bake_fps);
	Entity *root = state->get_scene_node(state->root_nodes[0]);
	if (root && root->get_owner() && root->get_owner() != root) {
		root = root->get_owner();
	}
	RETURN_VALUE_IF_NULL(root, nullptr);
	_process_mesh_instances(state);
	if (state->get_create_animations() && state->animations.size()) {
		AnimationPlayer *ap = heap_new(AnimationPlayer);
		root->add_child(ap, true);
		ap->set_owner(root);
		for (int i = 0; i < state->animations.size(); i++) {
			_import_animation(state, ap, i, in_trimming, in_remove_immutable_tracks);
		}
	}
	_import_extension_nodes(state);
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		const Error err = ext->import_post(in_state_arg, root);
		CONTINUE_IF(err != OK);
	}
	return root;
}

void FBXDocument::_import_extension_nodes(Ref<FBXState> in_state_arg) {
	for (const KeyValue<GLTFNodeIndex, Entity *> &E : in_state_arg->scene_nodes) {
		CONTINUE_IF(!E.value);
		for (Ref<GLTFDocumentExtension> ext : document_extensions) {
			CONTINUE_IF(ext.is_null());
			Dictionary node_json = node_json_of(in_state_arg->json, E.key);
			const Error err = ext->import_node(in_state_arg, in_state_arg->nodes[E.key], node_json, E.value);
			CONTINUE_IF(err != OK);
		}
	}
}

PackedByteArray FBXDocument::generate_buffer(Ref<GLTFState> in_state_arg) {
	return PackedByteArray();
}

Error FBXDocument::write_to_filesystem(Ref<GLTFState> in_state_arg, const String &in_path) {
	return ERR_UNAVAILABLE;
}

Error FBXDocument::append_from_scene(Entity *in_node_arg, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg) {
	return ERR_UNAVAILABLE;
}

void FBXDocument::set_naming_version(int in_version_arg) {
	_naming_version = in_version_arg;
}

int FBXDocument::get_naming_version() const {
	return _naming_version;
}

/**************************************************************************/
/*  editor_import_collada.cpp                                             */

#include "editor_import_collada.h"

#include "editor/import/spatial/collada_import.h"
#include "scene/animation/animation_player.h"
#include "scene/spatial/entity_spatial.h"

namespace {

// The imported animations go in a player at the root. The player is made even for none.
void add_animation_player(Entity3D *in_root, const Vector<Ref<Animation>> &in_animations) {
	AnimationPlayer *player = heap_new(AnimationPlayer);
	Ref<AnimationLibrary> library;
	for (const Ref<Animation> &animation : in_animations) {
		if (library.is_null()) {
			library.instantiate();
			player->add_animation_library("", library);
		}
		const String name = animation->get_name();
		library->add_animation(name.is_empty() ? String("default") : name, animation);
	}
	in_root->add_child(player, true);
	player->set_owner(in_root);
}

} // namespace

Error ColladaImport::load(const String &in_path, int in_flags_arg, bool in_force_make_tangents, bool in_use_compression) {
	const Error err = collada.load(in_path, in_flags_arg);
	RETURN_VALUE_IF_MSG(err, err, "Cannot load file '" + in_path + "'.");
	force_make_tangents = in_force_make_tangents;
	RETURN_VALUE_IF(!collada.state.visual_scene_map.has(collada.state.root_visual_scene), ERR_INVALID_DATA);
	const Vector<Collada::Node *> &roots = collada.state.visual_scene_map[collada.state.root_visual_scene].root_nodes;

	scene = heap_new(Entity3D);
	// Lights and skeletons are gathered first, because a node anywhere may depend on them.
	for (const Collada::Node *root : roots) {
		_pre_process_lights(root);
	}
	for (Collada::Node *root : roots) {
		_create_scene_skeletons(root);
	}
	for (Collada::Node *root : roots) {
		const Error err2 = _create_scene(root, scene);
		const Error err3 = err2 == OK ? _create_resources(root, in_use_compression) : OK;
		if (err2 != OK || err3 != OK) {
			heap_delete(scene);
			RETURN_VALUE_IF(err2, err2);
			RETURN_VALUE_IF(err3, err3);
		}
	}
	scene->set_transform(collada.get_root_transform()); // Carries the file's unit scale.
	return OK;
}

void EditorSceneFormatImporterCollada::get_extensions(List<String> *out_extensions) const {
	out_extensions->push_back("dae");
}

Entity *EditorSceneFormatImporterCollada::import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps, Error *out_err) {
	if (out_err) {
		*out_err = OK;
	}
	const bool animate = in_flags_arg & IMPORT_ANIMATION;
	ColladaImport state;
	state.use_mesh_builtin_materials = true;
	state.bake_fps = (float)in_options["animation/fps"];

	const uint32_t flags = Collada::IMPORT_FLAG_SCENE | (animate ? Collada::IMPORT_FLAG_ANIMATION : 0);
	const bool force_tangents = in_flags_arg & EditorSceneFormatImporter::IMPORT_GENERATE_TANGENT_ARRAYS;
	const bool compress = !(in_flags_arg & EditorSceneFormatImporter::IMPORT_FORCE_DISABLE_MESH_COMPRESSION);
	const Error err = state.load(in_path, flags, force_tangents, compress);
	if (out_err) {
		*out_err = err;
	}
	RETURN_VALUE_IF_MSG(err != OK, nullptr, "Cannot load scene from file '" + in_path + "'.");

	if (out_missing_deps) {
		for (const String &texture : state.missing_textures) {
			out_missing_deps->push_back(texture);
		}
	}
	if (animate) {
		state.create_animations(true);
		add_animation_player(state.scene, state.animations);
	}
	return state.scene;
}

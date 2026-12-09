/**************************************************************************/
/*  resource_importer_scene.cpp                                           */

#include "resource_importer_scene.h"

#include "core/error/error_macros.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/object/worker_thread_pool.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/settings/editor_settings.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/animation.h"
#include "scene/resources/bone_map.h"
#include "scene/resources/physics_material.h"
#include "scene/resources/prefab.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/resources/spatial/separation_ray_shape_spatial.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/resources/spatial/world_boundary_shape_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/spatial/occluder_instance_spatial.h"
#include "scene/spatial/physics/area_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/physics/vehicle_body_spatial.h"

void EditorSceneFormatImporter::get_extensions(List<String> *out_extensions) const {
	Vector<String> arr;
	ORBLIT_VIRTUAL_CALL(_get_extensions, arr);
	for (int i = 0; i < arr.size(); i++) {
		out_extensions->push_back(arr[i]);
	}
}

Entity *EditorSceneFormatImporter::import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps, Error *out_err) {
	Dictionary options_dict;
	for (const KeyValue<StringName, Variant> &elem : in_options) {
		options_dict[elem.key] = elem.value;
	}
	Object *ret = nullptr;
	ORBLIT_VIRTUAL_CALL(_import_scene, in_path, in_flags_arg, options_dict, ret);
	return Object::cast_to<Entity>(ret);
}

void EditorSceneFormatImporter::add_import_option(const String &in_name_arg, const Variant &in_default_value) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option() can only be called from get_import_options().");
	add_import_option_advanced(in_default_value.get_type(), in_name_arg, in_default_value);
}

void EditorSceneFormatImporter::add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint, const String &in_hint_string, int in_usage_flags) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option_advanced() can only be called from get_import_options().");
	current_option_list->push_back(ResourceImporter::ImportOption(PropertyInfo(in_type_arg, in_name_arg, in_hint, in_hint_string, in_usage_flags), in_default_value));
}

void EditorSceneFormatImporter::get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options) {
	current_option_list = out_options;
	ORBLIT_VIRTUAL_CALL(_get_import_options, in_path);
	current_option_list = nullptr;
}

Variant EditorSceneFormatImporter::get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) {
	Variant ret;
	// For compatibility with the old API, pass the import type as a boolean.
	ORBLIT_VIRTUAL_CALL(_get_option_visibility, in_path, in_scene_import_type == "AnimationLibrary", in_option, ret);
	return ret;
}

void EditorSceneFormatImporter::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_import_option", "name", "value"), &EditorSceneFormatImporter::add_import_option);
	ClassRegistry::bind_method(D_METHOD("add_import_option_advanced", "type", "name", "default_value", "hint", "hint_string", "usage_flags"), &EditorSceneFormatImporter::add_import_option_advanced, DEFVAL(PROPERTY_HINT_NONE), DEFVAL(""), DEFVAL(PROPERTY_USAGE_DEFAULT));

	ORBLIT_VIRTUAL_BIND(_get_extensions);
	ORBLIT_VIRTUAL_BIND(_import_scene, "path", "flags", "options");
	ORBLIT_VIRTUAL_BIND(_get_import_options, "path");
	ORBLIT_VIRTUAL_BIND(_get_option_visibility, "path", "for_animation", "option");

	BIND_FLAG_VALUE(IMPORT_SCENE);
	BIND_FLAG_VALUE(IMPORT_ANIMATION);
	BIND_FLAG_VALUE(IMPORT_FAIL_ON_MISSING_DEPENDENCIES);
	BIND_FLAG_VALUE(IMPORT_GENERATE_TANGENT_ARRAYS);
	BIND_FLAG_VALUE(IMPORT_USE_NAMED_SKIN_BINDS);
	BIND_FLAG_VALUE(IMPORT_DISCARD_MESHES_AND_MATERIALS);
	BIND_FLAG_VALUE(IMPORT_FORCE_DISABLE_MESH_COMPRESSION);
}

/////////////////////////////////
void EditorScenePostImport::register_members() {
	ORBLIT_VIRTUAL_BIND(_post_import, "scene")
	ClassRegistry::bind_method(D_METHOD("get_source_file"), &EditorScenePostImport::get_source_file);
}

Entity *EditorScenePostImport::post_import(Entity *in_scene_arg) {
	Object *ret;
	if (ORBLIT_VIRTUAL_CALL(_post_import, in_scene_arg, ret)) {
		return Object::cast_to<Entity>(ret);
	}

	return in_scene_arg;
}

String EditorScenePostImport::get_source_file() const {
	return source_file;
}

void EditorScenePostImport::init(const String &in_source_file) {
	source_file = in_source_file;
}

///////////////////////////////////////////////////////

Variant EditorScenePostImportPlugin::get_option_value(const StringName &in_name_arg) const {
	RETURN_VALUE_IF_MSG(current_options == nullptr && current_options_dict == nullptr, Variant(), "get_option_value called from a function where option values are not available.");
	RETURN_VALUE_IF_MSG(current_options && !current_options->has(in_name_arg), Variant(), "get_option_value called with unexisting option argument: " + String(in_name_arg));
	RETURN_VALUE_IF_MSG(current_options_dict && !current_options_dict->has(in_name_arg), Variant(), "get_option_value called with unexisting option argument: " + String(in_name_arg));
	if (current_options && current_options->has(in_name_arg)) {
		return (*current_options)[in_name_arg];
	}
	if (current_options_dict && current_options_dict->has(in_name_arg)) {
		return (*current_options_dict)[in_name_arg];
	}
	return Variant();
}
void EditorScenePostImportPlugin::add_import_option(const String &in_name_arg, const Variant &in_default_value) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option() can only be called from get_import_options().");
	add_import_option_advanced(in_default_value.get_type(), in_name_arg, in_default_value);
}
void EditorScenePostImportPlugin::add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint, const String &in_hint_string, int in_usage_flags) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option_advanced() can only be called from get_import_options().");
	current_option_list->push_back(ResourceImporter::ImportOption(PropertyInfo(in_type_arg, in_name_arg, in_hint, in_hint_string, in_usage_flags), in_default_value));
}

void EditorScenePostImportPlugin::get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) {
	current_option_list = out_options;
	ORBLIT_VIRTUAL_CALL(_get_internal_import_options, in_category);
	current_option_list = nullptr;
}

Variant EditorScenePostImportPlugin::get_internal_option_visibility(InternalImportCategory in_category, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	current_options = &in_options;
	Variant ret;
	// For compatibility with the old API, pass the import type as a boolean.
	ORBLIT_VIRTUAL_CALL(_get_internal_option_visibility, in_category, in_scene_import_type == "AnimationLibrary", in_option, ret);
	current_options = nullptr;
	return ret;
}

Variant EditorScenePostImportPlugin::get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	current_options = &in_options;
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_get_internal_option_update_view_required, in_category, in_option, ret);
	current_options = nullptr;
	return ret;
}

void EditorScenePostImportPlugin::internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) {
	current_options_dict = &in_options;
	ORBLIT_VIRTUAL_CALL(_internal_process, in_category, in_base_scene, in_node_arg, in_resource);
	current_options_dict = nullptr;
}

void EditorScenePostImportPlugin::get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options) {
	current_option_list = out_options;
	ORBLIT_VIRTUAL_CALL(_get_import_options, in_path);
	current_option_list = nullptr;
}
Variant EditorScenePostImportPlugin::get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	current_options = &in_options;
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_get_option_visibility, in_path, in_scene_import_type == "AnimationLibrary", in_option, ret);
	current_options = nullptr;
	return ret;
}

void EditorScenePostImportPlugin::pre_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) {
	current_options = &in_options;
	ORBLIT_VIRTUAL_CALL(_pre_process, in_scene_arg);
	current_options = nullptr;
}
void EditorScenePostImportPlugin::post_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) {
	current_options = &in_options;
	ORBLIT_VIRTUAL_CALL(_post_process, in_scene_arg);
	current_options = nullptr;
}

void EditorScenePostImportPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_option_value", "name"), &EditorScenePostImportPlugin::get_option_value);

	ClassRegistry::bind_method(D_METHOD("add_import_option", "name", "value"), &EditorScenePostImportPlugin::add_import_option);
	ClassRegistry::bind_method(D_METHOD("add_import_option_advanced", "type", "name", "default_value", "hint", "hint_string", "usage_flags"), &EditorScenePostImportPlugin::add_import_option_advanced, DEFVAL(PROPERTY_HINT_NONE), DEFVAL(""), DEFVAL(PROPERTY_USAGE_DEFAULT));

	ORBLIT_VIRTUAL_BIND(_get_internal_import_options, "category");
	ORBLIT_VIRTUAL_BIND(_get_internal_option_visibility, "category", "for_animation", "option");
	ORBLIT_VIRTUAL_BIND(_get_internal_option_update_view_required, "category", "option");
	ORBLIT_VIRTUAL_BIND(_internal_process, "category", "base_node", "node", "resource");
	ORBLIT_VIRTUAL_BIND(_get_import_options, "path");
	ORBLIT_VIRTUAL_BIND(_get_option_visibility, "path", "for_animation", "option");
	ORBLIT_VIRTUAL_BIND(_pre_process, "scene");
	ORBLIT_VIRTUAL_BIND(_post_process, "scene");

	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MESH);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MATERIAL);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_ANIMATION);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MAX);
}

/////////////////////////////////////////////////////////

const String ResourceImporterScene::material_extension[3] = { ".ores", ".oresb", ".omat" };

String ResourceImporterScene::get_importer_name() const {
	// For compatibility with 4.2 and earlier we need to keep the "scene" and "animation_library" names.
	// However this is arbitrary so for new import types we can use any string.
	if (_scene_import_type == "Prefab") {
		return "scene";
	} else if (_scene_import_type == "AnimationLibrary") {
		return "animation_library";
	}
	return _scene_import_type;
}

String ResourceImporterScene::get_visible_name() const {
	// This is displayed on the UI. Friendly names here are nice but not vital, so fall back to the type.
	if (_scene_import_type == "Prefab") {
		return "Scene";
	} else if (_scene_import_type == "ArrayMesh") {
		return "Single Mesh";
	}
	return _scene_import_type.capitalize();
}

void ResourceImporterScene::get_recognized_extensions(List<String> *in_extensions) const {
	get_scene_importer_extensions(in_extensions);
}

String ResourceImporterScene::get_save_extension() const {
	if (_scene_import_type == "Prefab") {
		return "oscnb";
	}
	return "oresb";
}

String ResourceImporterScene::get_resource_type() const {
	return _scene_import_type;
}

int ResourceImporterScene::get_format_version() const {
	return 1;
}

bool ResourceImporterScene::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_option.begins_with("mesh_library/")) {
		return _scene_import_type == "MeshLibrary";
	}
	if (in_option.begins_with("array_mesh/")) {
		return _scene_import_type == "ArrayMesh";
	}
	if (_scene_import_type == "Prefab") {
		if (in_option.begins_with("animation/")) {
			if (in_option != "animation/import" && !bool(in_options["animation/import"])) {
				return false;
			}
		}
	} else if (_scene_import_type == "AnimationLibrary") {
		if (in_option == "animation/import") { // Option ignored, animation always imported.
			return false;
		}
		if (in_option == "nodes/root_type" || in_option == "nodes/root_name" || in_option == "nodes/root_script" || in_option.begins_with("meshes/") || in_option.begins_with("skins/")) {
			return false; // Nothing to do here for animations.
		}
	} else if (_scene_import_type == "MeshLibrary") {
		if (in_option.begins_with("animation/") || in_option.begins_with("skins/") || in_option.begins_with("import_script/")) {
			return false;
		}
		if (in_option.begins_with("nodes/")) {
			return in_option == "nodes/root_scale";
		}
	} else if (_scene_import_type == "ArrayMesh") {
		if (in_option.begins_with("animation/") || in_option.begins_with("skins/") || in_option.begins_with("import_script/")) {
			return false;
		}
		if (in_option.begins_with("nodes/")) {
			return in_option == "nodes/root_scale";
		}
	}

	if (in_option == "nodes/use_node_type_suffixes" && in_options.has("nodes/use_name_suffixes")) {
		return in_options["nodes/use_name_suffixes"];
	}
	if (in_option == "meshes/lightmap_texel_size" && int(in_options["meshes/light_baking"]) != 2) {
		// Only display the lightmap texel size import option when using the Static Lightmaps light baking mode.
		return false;
	}

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		Variant ret = post_importer_plugins.write[i]->get_option_visibility(in_path, _scene_import_type, in_option, in_options);
		if (ret.get_type() == Variant::BOOL) {
			if (!ret) {
				return false;
			}
		}
	}

	for (Ref<EditorSceneFormatImporter> importer : scene_importers) {
		Variant ret = importer->get_option_visibility(in_path, _scene_import_type, in_option, in_options);
		if (ret.get_type() == Variant::BOOL) {
			if (!ret) {
				return false;
			}
		}
	}

	return true;
}

int ResourceImporterScene::get_preset_count() const {
	return 0;
}

String ResourceImporterScene::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterScene::_pre_fix_global(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) const {
	if (in_options.has("animation/import_rest_as_RESET") && (bool)in_options["animation/import_rest_as_RESET"]) {
		TypedArray<Entity> anim_players = in_scene_arg->find_children("*", "AnimationPlayer");
		if (anim_players.is_empty()) {
			AnimationPlayer *anim_player = heap_new(AnimationPlayer);
			anim_player->set_name("AnimationPlayer");
			in_scene_arg->add_child(anim_player);
			anim_player->set_owner(in_scene_arg);
			anim_players.append(anim_player);
		}
		Ref<Animation> reset_anim;
		for (int i = 0; i < anim_players.size(); i++) {
			AnimationPlayer *player = cast_to<AnimationPlayer>(anim_players[i]);
			if (player->has_animation(SCENE_NAME(RESET))) {
				reset_anim = player->get_animation(SCENE_NAME(RESET));
				break;
			}
		}
		if (reset_anim.is_null()) {
			AnimationPlayer *anim_player = cast_to<AnimationPlayer>(anim_players[0]);
			reset_anim.instantiate();
			Ref<AnimationLibrary> anim_library;
			if (anim_player->has_animation_library(StringName())) {
				anim_library = anim_player->get_animation_library(StringName());
			} else {
				anim_library.instantiate();
				anim_player->add_animation_library(StringName(), anim_library);
			}
			anim_library->add_animation(SCENE_NAME(RESET), reset_anim);
		}
		TypedArray<Entity> skeletons = in_scene_arg->find_children("*", "Skeleton3D");
		for (int i = 0; i < skeletons.size(); i++) {
			Skeleton3D *skeleton = cast_to<Skeleton3D>(skeletons[i]);
			EntityPath skeleton_path = in_scene_arg->get_path_to(skeleton);

			HashSet<EntityPath> existing_pos_tracks;
			HashSet<EntityPath> existing_rot_tracks;
			for (int trk_i = 0; trk_i < reset_anim->get_track_count(); trk_i++) {
				EntityPath np = reset_anim->track_get_path(trk_i);
				if (reset_anim->track_get_type(trk_i) == Animation::TYPE_POSITION_3D) {
					existing_pos_tracks.insert(np);
				}
				if (reset_anim->track_get_type(trk_i) == Animation::TYPE_ROTATION_3D) {
					existing_rot_tracks.insert(np);
				}
			}
			for (int bone_i = 0; bone_i < skeleton->get_bone_count(); bone_i++) {
				EntityPath bone_path(skeleton_path.get_names(), Vector<StringName>{ skeleton->get_bone_name(bone_i) }, false);
				if (!existing_pos_tracks.has(bone_path)) {
					int pos_t = reset_anim->add_track(Animation::TYPE_POSITION_3D);
					reset_anim->track_set_path(pos_t, bone_path);
					reset_anim->position_track_insert_key(pos_t, 0.0, skeleton->get_bone_rest(bone_i).origin);
					reset_anim->track_set_imported(pos_t, true);
				}
				if (!existing_rot_tracks.has(bone_path)) {
					int rot_t = reset_anim->add_track(Animation::TYPE_ROTATION_3D);
					reset_anim->track_set_path(rot_t, bone_path);
					reset_anim->rotation_track_insert_key(rot_t, 0.0, skeleton->get_bone_rest(bone_i).basis.get_rotation_quaternion());
					reset_anim->track_set_imported(rot_t, true);
				}
			}
		}
	}
}

static bool _teststr(const String &in_what, const String &in_str) {
	String what = in_what;

	// Remove trailing spaces and numbers, some apps like blender add ".number" to duplicates
	// (dot is replaced with _ as invalid character) so also compensate for this.
	while (what.length() && (is_digit(what[what.length() - 1]) || what[what.length() - 1] <= 32 || what[what.length() - 1] == '_')) {
		what = what.substr(0, what.length() - 1);
	}

	if (what.containsn("$" + in_str)) { // Blender and other stuff.
		return true;
	}
	if (what.to_lower().ends_with("-" + in_str)) { //collada only supports "_" and "-" besides letters
		return true;
	}
	if (what.to_lower().ends_with("_" + in_str)) { //collada only supports "_" and "-" besides letters
		return true;
	}
	return false;
}

static String _fixstr(const String &in_what, const String &in_str) {
	String what = in_what;

	// Remove trailing spaces and numbers, some apps like blender add ".number" to duplicates
	// (dot is replaced with _ as invalid character) so also compensate for this.
	while (what.length() && (is_digit(what[what.length() - 1]) || what[what.length() - 1] <= 32 || what[what.length() - 1] == '_')) {
		what = what.substr(0, what.length() - 1);
	}

	String end = in_what.substr(what.length());

	if (what.containsn("$" + in_str)) { // Blender and other stuff.
		return what.replace("$" + in_str, "") + end;
	}
	if (what.to_lower().ends_with("-" + in_str)) { //collada only supports "_" and "-" besides letters
		return what.substr(0, what.length() - (in_str.length() + 1)) + end;
	}
	if (what.to_lower().ends_with("_" + in_str)) { //collada only supports "_" and "-" besides letters
		return what.substr(0, what.length() - (in_str.length() + 1)) + end;
	}
	return what;
}

static void _pre_gen_shape_list(Ref<ImporterMesh> &mesh, Vector<Ref<Shape3D>> &out_shape_list, bool in_convex) {
	RETURN_IF_MSG(mesh.is_null(), "Cannot generate shape list with null mesh value.");
	if (!in_convex) {
		Ref<ConcavePolygonShape3D> shape = mesh->create_trimesh_shape();
		out_shape_list.push_back(shape);
	} else {
		Vector<Ref<Shape3D>> cd;
		cd.push_back(mesh->create_convex_shape(true, /*Passing false, otherwise VHACD will be used to simplify (Decompose) the Mesh.*/ false));
		if (cd.size()) {
			for (int i = 0; i < cd.size(); i++) {
				out_shape_list.push_back(cd[i]);
			}
		}
	}
}

struct ScalableNodeCollection {
	HashSet<Entity3D *> node_3ds;
	HashSet<Ref<ImporterMesh>> importer_meshes;
	HashSet<Ref<Skin>> skins;
	HashSet<Ref<Animation>> animations;
};

void _rescale_importer_mesh(Vector3 in_scale, Ref<ImporterMesh> in_mesh, bool is_shadow = false) {
	// MESH and SKIN data divide, to compensate for object position multiplying.

	const int surf_count = in_mesh->get_surface_count();
	const int blendshape_count = in_mesh->get_blend_shape_count();
	struct LocalSurfData {
		Mesh::PrimitiveType prim = {};
		Array arr;
		Array bsarr;
		Dictionary lods;
		String name;
		Ref<Material> mat;
		uint64_t fmt_compress_flags = 0;
	};

	Vector<LocalSurfData> surf_data_by_mesh;

	Vector<String> blendshape_names;
	for (int bsidx = 0; bsidx < blendshape_count; bsidx++) {
		blendshape_names.append(in_mesh->get_blend_shape_name(bsidx));
	}

	for (int surf_idx = 0; surf_idx < surf_count; surf_idx++) {
		Mesh::PrimitiveType prim = in_mesh->get_surface_primitive_type(surf_idx);
		const uint64_t fmt_compress_flags = in_mesh->get_surface_format(surf_idx);
		Array arr = in_mesh->get_surface_arrays(surf_idx);
		String name = in_mesh->get_surface_name(surf_idx);
		Dictionary lods;
		Ref<Material> mat = in_mesh->get_surface_material(surf_idx);
		{
			Vector<Vector3> vertex_array = arr[ArrayMesh::ARRAY_VERTEX];
			for (int vert_arr_i = 0; vert_arr_i < vertex_array.size(); vert_arr_i++) {
				vertex_array.write[vert_arr_i] = vertex_array[vert_arr_i] * in_scale;
			}
			arr[ArrayMesh::ARRAY_VERTEX] = vertex_array;
		}
		Array blendshapes;
		for (int bsidx = 0; bsidx < blendshape_count; bsidx++) {
			Array current_bsarr = in_mesh->get_surface_blend_shape_arrays(surf_idx, bsidx);
			Vector<Vector3> current_bs_vertex_array = current_bsarr[ArrayMesh::ARRAY_VERTEX];
			int current_bs_vert_arr_len = current_bs_vertex_array.size();
			for (int32_t bs_vert_arr_i = 0; bs_vert_arr_i < current_bs_vert_arr_len; bs_vert_arr_i++) {
				current_bs_vertex_array.write[bs_vert_arr_i] = current_bs_vertex_array[bs_vert_arr_i] * in_scale;
			}
			current_bsarr[ArrayMesh::ARRAY_VERTEX] = current_bs_vertex_array;
			blendshapes.push_back(current_bsarr);
		}

		LocalSurfData surf_data_dictionary = LocalSurfData();
		surf_data_dictionary.prim = prim;
		surf_data_dictionary.arr = arr;
		surf_data_dictionary.bsarr = blendshapes;
		surf_data_dictionary.lods = lods;
		surf_data_dictionary.fmt_compress_flags = fmt_compress_flags;
		surf_data_dictionary.name = name;
		surf_data_dictionary.mat = mat;

		surf_data_by_mesh.push_back(surf_data_dictionary);
	}

	in_mesh->clear();

	for (int bsidx = 0; bsidx < blendshape_count; bsidx++) {
		in_mesh->add_blend_shape(blendshape_names[bsidx]);
	}

	for (int surf_idx = 0; surf_idx < surf_count; surf_idx++) {
		const Mesh::PrimitiveType prim = surf_data_by_mesh[surf_idx].prim;
		const Array arr = surf_data_by_mesh[surf_idx].arr;
		const Array bsarr = surf_data_by_mesh[surf_idx].bsarr;
		const Dictionary lods = surf_data_by_mesh[surf_idx].lods;
		const uint64_t fmt_compress_flags = surf_data_by_mesh[surf_idx].fmt_compress_flags;
		const String name = surf_data_by_mesh[surf_idx].name;
		const Ref<Material> mat = surf_data_by_mesh[surf_idx].mat;

		in_mesh->add_surface(prim, arr, bsarr, lods, mat, name, fmt_compress_flags);
	}

	if (!is_shadow && in_mesh->get_shadow_mesh() != in_mesh && in_mesh->get_shadow_mesh().is_valid()) {
		_rescale_importer_mesh(in_scale, in_mesh->get_shadow_mesh(), true);
	}
}

void _rescale_skin(Vector3 in_scale, Ref<Skin> in_skin) {
	// MESH and SKIN data divide, to compensate for object position multiplying.
	for (int i = 0; i < in_skin->get_bind_count(); i++) {
		Transform3D transform = in_skin->get_bind_pose(i);
		in_skin->set_bind_pose(i, Transform3D(transform.basis, in_scale * transform.origin));
	}
}

void _rescale_animation(Vector3 in_scale, Ref<Animation> in_animation) {
	for (int track_idx = 0; track_idx < in_animation->get_track_count(); track_idx++) {
		if (in_animation->track_get_type(track_idx) == Animation::TYPE_POSITION_3D) {
			for (int key_idx = 0; key_idx < in_animation->track_get_key_count(track_idx); key_idx++) {
				Vector3 value = in_animation->track_get_key_value(track_idx, key_idx);
				value = in_scale * value;
				in_animation->track_set_key_value(track_idx, key_idx, value);
			}
		}
	}
}

void _apply_scale_to_scalable_node_collection(ScalableNodeCollection &in_collection, Vector3 in_scale) {
	for (Entity3D *node_3d : in_collection.node_3ds) {
		node_3d->set_position(in_scale * node_3d->get_position());
		Skeleton3D *skeleton_3d = Object::cast_to<Skeleton3D>(node_3d);
		if (skeleton_3d) {
			for (int i = 0; i < skeleton_3d->get_bone_count(); i++) {
				Transform3D rest = skeleton_3d->get_bone_rest(i);
				Vector3 position = skeleton_3d->get_bone_pose_position(i);
				skeleton_3d->set_bone_rest(i, Transform3D(rest.basis, in_scale * rest.origin));
				skeleton_3d->set_bone_pose_position(i, in_scale * position);
			}
		}
	}
	for (Ref<ImporterMesh> mesh : in_collection.importer_meshes) {
		_rescale_importer_mesh(in_scale, mesh, false);
	}
	for (Ref<Skin> skin : in_collection.skins) {
		_rescale_skin(in_scale, skin);
	}
	for (Ref<Animation> animation : in_collection.animations) {
		_rescale_animation(in_scale, animation);
	}
}

void _populate_scalable_nodes_collection(Entity *in_node_arg, ScalableNodeCollection &in_collection) {
	if (!in_node_arg) {
		return;
	}
	Entity3D *node_3d = Object::cast_to<Entity3D>(in_node_arg);
	if (node_3d) {
		in_collection.node_3ds.insert(node_3d);
		ImporterMeshInstance3D *mesh_instance_3d = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
		if (mesh_instance_3d) {
			Ref<ImporterMesh> mesh = mesh_instance_3d->get_mesh();
			if (mesh.is_valid()) {
				in_collection.importer_meshes.insert(mesh);
			}
			Ref<Skin> skin = mesh_instance_3d->get_skin();
			if (skin.is_valid()) {
				in_collection.skins.insert(skin);
			}
		}
	}
	AnimationPlayer *animation_player = Object::cast_to<AnimationPlayer>(in_node_arg);
	if (animation_player) {
		LocalVector<StringName> animation_list;
		animation_player->get_animation_list(&animation_list);

		for (const StringName &E : animation_list) {
			Ref<Animation> animation = animation_player->get_animation(E);
			in_collection.animations.insert(animation);
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *child = in_node_arg->get_child(i);
		_populate_scalable_nodes_collection(child, in_collection);
	}
}

void _apply_permanent_scale_to_descendants(Entity *in_root_node, Vector3 in_scale) {
	ScalableNodeCollection scalable_node_collection;
	_populate_scalable_nodes_collection(in_root_node, scalable_node_collection);
	_apply_scale_to_scalable_node_collection(scalable_node_collection, in_scale);
}

Entity *ResourceImporterScene::_pre_fix_node(Entity *in_node_arg, Entity *in_root, HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> &out_collision_map, Pair<PackedVector3Array, PackedInt32Array> *out_occluder_arrays, List<Pair<EntityPath, Entity *>> &out_node_renames, const HashMap<StringName, Variant> &in_options) {
	bool use_name_suffixes = true;
	if (in_options.has("nodes/use_name_suffixes")) {
		use_name_suffixes = in_options["nodes/use_name_suffixes"];
	}
	if (!use_name_suffixes) {
		return in_node_arg;
	}

	// Children first.
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *r = _pre_fix_node(in_node_arg->get_child(i), in_root, out_collision_map, out_occluder_arrays, out_node_renames, in_options);
		if (!r) {
			i--; // Was erased.
		}
	}

	String name = in_node_arg->get_name();
	EntityPath original_path = in_root->get_path_to(in_node_arg); // Used to detect renames due to import hints.

	Ref<Resource> original_meta = heap_new(Resource); // Create temp resource to hold original meta
	original_meta->merge_meta_from(in_node_arg);

	bool isroot = in_node_arg == in_root;

	if (!isroot && _teststr(name, "noimp")) {
		in_node_arg->set_owner(nullptr);
		heap_delete(in_node_arg);
		return nullptr;
	}

	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> m = mi->get_mesh();

		if (m.is_valid()) {
			for (int i = 0; i < m->get_surface_count(); i++) {
				Ref<BaseMaterial3D> mat = m->get_surface_material(i);
				if (mat.is_null()) {
					continue;
				}

				if (_teststr(mat->get_name(), "alpha")) {
					mat->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
					mat->set_name(_fixstr(mat->get_name(), "alpha"));
				}
				if (_teststr(mat->get_name(), "vcol")) {
					mat->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
					mat->set_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
					mat->set_name(_fixstr(mat->get_name(), "vcol"));
				}
			}
		}
	}

	if (Object::cast_to<AnimationPlayer>(in_node_arg)) {
		AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(in_node_arg);

		// Entity paths in animation tracks are relative to the following path (this is used to fix node paths below).
		Entity *ap_root = ap->get_entity(ap->get_root_node());
		EntityPath path_prefix = in_root->get_path_to(ap_root);

		bool nodes_were_renamed = out_node_renames.size() != 0;

		LocalVector<StringName> anims;
		ap->get_animation_list(&anims);
		for (const StringName &E : anims) {
			Ref<Animation> anim = ap->get_animation(E);
			CONTINUE_IF(anim.is_null());

			// Remove animation tracks referencing non-importable nodes.
			for (int i = 0; i < anim->get_track_count(); i++) {
				EntityPath path = anim->track_get_path(i);

				for (int j = 0; j < path.get_name_count(); j++) {
					String node = path.get_name(j);
					if (_teststr(node, "noimp")) {
						anim->remove_track(i);
						i--;
						break;
					}
				}
			}

			// Fix node paths in animations, in case nodes were renamed earlier due to import hints.
			if (nodes_were_renamed) {
				for (int i = 0; i < anim->get_track_count(); i++) {
					EntityPath path = anim->track_get_path(i);
					// Convert track path to absolute node path without subnames (some manual work because we are not in the scene tree).
					Vector<StringName> absolute_path_names = path_prefix.get_names();
					absolute_path_names.append_array(path.get_names());
					EntityPath absolute_path(absolute_path_names, false);
					absolute_path.simplify();
					// Fix paths to renamed nodes.
					for (const Pair<EntityPath, Entity *> &F : out_node_renames) {
						if (F.first == absolute_path) {
							EntityPath new_path(ap_root->get_path_to(F.second).get_names(), path.get_subnames(), false);
							print_verbose(vformat("Fix: Correcting node path in animation track: %s should be %s", path, new_path));
							anim->track_set_path(i, new_path);
							break; // Only one match is possible.
						}
					}
				}
			}

			String animname = E;
			const int loop_string_count = 3;
			static const char *loop_strings[loop_string_count] = { "loop_mode", "loop", "cycle" };
			for (int i = 0; i < loop_string_count; i++) {
				if (_teststr(animname, loop_strings[i])) {
					anim->set_loop_mode(Animation::LOOP_LINEAR);
					animname = _fixstr(animname, loop_strings[i]);

					Ref<AnimationLibrary> library = ap->get_animation_library(ap->find_animation_library(anim));
					library->rename_animation(E, animname);
				}
			}
		}
	}

	bool use_node_type_suffixes = true;
	if (in_options.has("nodes/use_node_type_suffixes")) {
		use_node_type_suffixes = in_options["nodes/use_node_type_suffixes"];
	}
	if (!use_node_type_suffixes) {
		return in_node_arg;
	}

	if (_teststr(name, "occ") || _teststr(name, "occonly")) {
		if (isroot) {
			return in_node_arg;
		}
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
		if (mi) {
			Ref<ImporterMesh> mesh = mi->get_mesh();

			if (mesh.is_valid()) {
				if (out_occluder_arrays) {
					OccluderInstance3D::bake_single_node(mi, 0.0f, out_occluder_arrays->first, out_occluder_arrays->second);
				}
				if (_teststr(name, "occ")) {
					String fixed_name = _fixstr(name, "occ");
					if (!fixed_name.is_empty()) {
						if (mi->get_parent() && !mi->get_parent()->has_entity(fixed_name)) {
							mi->set_name(fixed_name);
						}
					}
				} else {
					in_node_arg->set_owner(nullptr);
					heap_delete(in_node_arg);
					in_node_arg = nullptr;
				}
			}
		}
	} else if (_teststr(name, "navmesh") && Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		if (isroot) {
			return in_node_arg;
		}

		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> mesh = mi->get_mesh();
		RETURN_VALUE_IF(mesh.is_null(), nullptr);
		NavigationRegion3D *nmi = heap_new(NavigationRegion3D);

		nmi->set_name(_fixstr(name, "navmesh"));
		Ref<NavigationMesh> nmesh = mesh->create_navigation_mesh();
		nmi->set_navigation_mesh(nmesh);
		Object::cast_to<Entity3D>(nmi)->set_transform(mi->get_transform());
		_copy_meta(in_node_arg, nmi);
		in_node_arg->replace_by(nmi);
		in_node_arg->set_owner(nullptr);
		heap_delete(in_node_arg);
		in_node_arg = nmi;
	} else if (_teststr(name, "colonly") || _teststr(name, "convcolonly")) {
		if (isroot) {
			return in_node_arg;
		}

		String fixed_name;
		if (_teststr(name, "colonly")) {
			fixed_name = _fixstr(name, "colonly");
		} else if (_teststr(name, "convcolonly")) {
			fixed_name = _fixstr(name, "convcolonly");
		}

		if (fixed_name.is_empty()) {
			in_node_arg->set_owner(nullptr);
			heap_delete(in_node_arg);
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Skipped node `%s` because its name is empty after removing the suffix.", name));
		}

		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
		if (mi) {
			Ref<ImporterMesh> mesh = mi->get_mesh();

			if (mesh.is_valid()) {
				Vector<Ref<Shape3D>> shapes;
				if (out_collision_map.has(mesh)) {
					shapes = out_collision_map[mesh];
				} else if (_teststr(name, "colonly")) {
					_pre_gen_shape_list(mesh, shapes, false);
					out_collision_map[mesh] = shapes;
				} else if (_teststr(name, "convcolonly")) {
					_pre_gen_shape_list(mesh, shapes, true);
					out_collision_map[mesh] = shapes;
				}

				if (shapes.size()) {
					StaticBody3D *col = heap_new(StaticBody3D);
					col->set_transform(mi->get_transform());
					col->set_name(fixed_name);
					_copy_meta(in_node_arg, col);
					in_node_arg->replace_by(col);
					in_node_arg->set_owner(nullptr);
					heap_delete(in_node_arg);
					in_node_arg = col;

					_add_shapes(col, shapes);
				}
			}

		} else if (in_node_arg->has_meta("empty_draw_type")) {
			String empty_draw_type = String(in_node_arg->get_meta("empty_draw_type"));
			StaticBody3D *sb = heap_new(StaticBody3D);
			sb->set_name(fixed_name);
			Object::cast_to<Entity3D>(sb)->set_transform(Object::cast_to<Entity3D>(in_node_arg)->get_transform());
			_copy_meta(in_node_arg, sb);
			in_node_arg->replace_by(sb);
			in_node_arg->set_owner(nullptr);
			heap_delete(in_node_arg);
			in_node_arg = sb;
			CollisionShape3D *colshape = heap_new(CollisionShape3D);
			if (empty_draw_type == "CUBE") {
				Ref<BoxShape3D> boxShape;
				boxShape.instantiate();
				boxShape->set_size(Vector3(2, 2, 2));
				colshape->set_shape(boxShape);
			} else if (empty_draw_type == "SINGLE_ARROW") {
				Ref<SeparationRayShape3D> rayShape;
				rayShape.instantiate();
				rayShape->set_length(1);
				colshape->set_shape(rayShape);
				Object::cast_to<Entity3D>(sb)->rotate_x(Math::PI / 2);
			} else if (empty_draw_type == "IMAGE") {
				Ref<WorldBoundaryShape3D> world_boundary_shape;
				world_boundary_shape.instantiate();
				colshape->set_shape(world_boundary_shape);
			} else {
				Ref<SphereShape3D> sphereShape;
				sphereShape.instantiate();
				sphereShape->set_radius(1);
				colshape->set_shape(sphereShape);
			}
			sb->add_child(colshape, true);
			colshape->set_owner(sb->get_owner());
		}

	} else if (_teststr(name, "rigid") && Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		if (isroot) {
			return in_node_arg;
		}

		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
		Ref<ImporterMesh> mesh = mi->get_mesh();

		if (mesh.is_valid()) {
			Vector<Ref<Shape3D>> shapes;
			if (out_collision_map.has(mesh)) {
				shapes = out_collision_map[mesh];
			} else {
				_pre_gen_shape_list(mesh, shapes, true);
			}

			RigidBody3D *rigid_body = heap_new(RigidBody3D);
			String fixed_name = _fixstr(name, "rigid");
			rigid_body->set_name(fixed_name);
			mi->set_name(fixed_name);
			_copy_meta(in_node_arg, rigid_body);
			in_node_arg->replace_by(rigid_body);
			rigid_body->set_transform(mi->get_transform());
			in_node_arg = rigid_body;
			mi->set_transform(Transform3D());
			rigid_body->add_child(mi, true);
			mi->set_owner(rigid_body->get_owner());

			_add_shapes(rigid_body, shapes);
		}

	} else if ((_teststr(name, "col") || (_teststr(name, "convcol"))) && Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> mesh = mi->get_mesh();

		if (mesh.is_valid()) {
			Vector<Ref<Shape3D>> shapes;
			String fixed_name;
			if (out_collision_map.has(mesh)) {
				shapes = out_collision_map[mesh];
			} else if (_teststr(name, "col")) {
				_pre_gen_shape_list(mesh, shapes, false);
				out_collision_map[mesh] = shapes;
			} else if (_teststr(name, "convcol")) {
				_pre_gen_shape_list(mesh, shapes, true);
				out_collision_map[mesh] = shapes;
			}

			if (_teststr(name, "col")) {
				fixed_name = _fixstr(name, "col");
			} else if (_teststr(name, "convcol")) {
				fixed_name = _fixstr(name, "convcol");
			}

			if (!fixed_name.is_empty()) {
				if (mi->get_parent() && !mi->get_parent()->has_entity(fixed_name)) {
					mi->set_name(fixed_name);
				}
			}

			if (shapes.size()) {
				StaticBody3D *col = heap_new(StaticBody3D);
				mi->add_child(col, true);
				col->set_owner(mi->get_owner());

				_add_shapes(col, shapes);
			}
		}
	} else if (_teststr(name, "vehicle")) {
		if (isroot) {
			return in_node_arg;
		}

		Entity *owner = in_node_arg->get_owner();
		Entity3D *s = Object::cast_to<Entity3D>(in_node_arg);
		VehicleBody3D *bv = heap_new(VehicleBody3D);
		String n = _fixstr(in_node_arg->get_name(), "vehicle");
		bv->set_name(n);
		_copy_meta(in_node_arg, bv);
		in_node_arg->replace_by(bv);
		in_node_arg->set_name(n);
		bv->add_child(in_node_arg);
		bv->set_owner(owner);
		in_node_arg->set_owner(owner);
		bv->set_transform(s->get_transform());
		s->set_transform(Transform3D());

		in_node_arg = bv;
	} else if (_teststr(name, "wheel")) {
		if (isroot) {
			return in_node_arg;
		}

		Entity *owner = in_node_arg->get_owner();
		Entity3D *s = Object::cast_to<Entity3D>(in_node_arg);
		VehicleWheel3D *bv = heap_new(VehicleWheel3D);
		String n = _fixstr(in_node_arg->get_name(), "wheel");
		bv->set_name(n);
		_copy_meta(in_node_arg, bv);
		in_node_arg->replace_by(bv);
		in_node_arg->set_name(n);
		bv->add_child(in_node_arg);
		bv->set_owner(owner);
		in_node_arg->set_owner(owner);
		bv->set_transform(s->get_transform());
		s->set_transform(Transform3D());

		in_node_arg = bv;
	} else if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		//last attempt, maybe collision inside the mesh data

		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> mesh = mi->get_mesh();
		if (mesh.is_valid()) {
			Vector<Ref<Shape3D>> shapes;
			if (out_collision_map.has(mesh)) {
				shapes = out_collision_map[mesh];
			} else if (_teststr(mesh->get_name(), "col")) {
				_pre_gen_shape_list(mesh, shapes, false);
				out_collision_map[mesh] = shapes;
				mesh->set_name(_fixstr(mesh->get_name(), "col"));
			} else if (_teststr(mesh->get_name(), "convcol")) {
				_pre_gen_shape_list(mesh, shapes, true);
				out_collision_map[mesh] = shapes;
				mesh->set_name(_fixstr(mesh->get_name(), "convcol"));
			} else if (_teststr(mesh->get_name(), "occ")) {
				if (out_occluder_arrays) {
					OccluderInstance3D::bake_single_node(mi, 0.0f, out_occluder_arrays->first, out_occluder_arrays->second);
				}
				mesh->set_name(_fixstr(mesh->get_name(), "occ"));
			}

			if (shapes.size()) {
				StaticBody3D *col = heap_new(StaticBody3D);
				in_node_arg->add_child(col, true);
				col->set_owner(in_node_arg->get_owner());

				_add_shapes(col, shapes);
			}
		}
	}

	if (in_node_arg) {
		EntityPath new_path = in_root->get_path_to(in_node_arg);
		if (new_path != original_path) {
			print_verbose(vformat("Fix: Renamed %s to %s", original_path, new_path));
			out_node_renames.push_back({ original_path, in_node_arg });
		}
		// If we created new node instead, merge meta values from the original node.
		in_node_arg->merge_meta_from(*original_meta);
	}

	return in_node_arg;
}

Entity *ResourceImporterScene::_pre_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data, const Dictionary &in_animation_data, float in_animation_fps) {
	// children first
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *r = _pre_fix_animations(in_node_arg->get_child(i), in_root, in_node_data, in_animation_data, in_animation_fps);
		if (!r) {
			i--; //was erased
		}
	}

	String import_id = in_node_arg->get_meta("import_id", "PATH:" + String(in_root->get_path_to(in_node_arg)));

	Dictionary node_settings;
	if (in_node_data.has(import_id)) {
		node_settings = in_node_data[import_id];
	}

	{
		//make sure this is unique
		node_settings = node_settings.duplicate(true);
		//fill node settings for this node with default values
		List<ImportOption> iopts;
		get_internal_import_options(INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE, &iopts);
		for (const ImportOption &E : iopts) {
			if (!node_settings.has(E.option.name)) {
				node_settings[E.option.name] = E.default_value;
			}
		}
	}

	if (Object::cast_to<AnimationPlayer>(in_node_arg)) {
		AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(in_node_arg);
		LocalVector<StringName> anims;
		ap->get_animation_list(&anims);

		AnimationImportTracks import_tracks_mode[TRACK_CHANNEL_MAX] = {
			AnimationImportTracks(int(node_settings["import_tracks/position"])),
			AnimationImportTracks(int(node_settings["import_tracks/rotation"])),
			AnimationImportTracks(int(node_settings["import_tracks/scale"]))
		};

		if (!anims.is_empty() && (import_tracks_mode[0] != ANIMATION_IMPORT_TRACKS_IF_PRESENT || import_tracks_mode[1] != ANIMATION_IMPORT_TRACKS_IF_PRESENT || import_tracks_mode[2] != ANIMATION_IMPORT_TRACKS_IF_PRESENT)) {
			_optimize_track_usage(ap, import_tracks_mode);
		}
	}

	return in_node_arg;
}

Entity *ResourceImporterScene::_post_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data, const Dictionary &in_animation_data, float in_animation_fps, bool in_remove_immutable_tracks) {
	// children first
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *r = _post_fix_animations(in_node_arg->get_child(i), in_root, in_node_data, in_animation_data, in_animation_fps, in_remove_immutable_tracks);
		if (!r) {
			i--; //was erased
		}
	}

	String import_id = in_node_arg->get_meta("import_id", "PATH:" + String(in_root->get_path_to(in_node_arg)));

	Dictionary node_settings;
	if (in_node_data.has(import_id)) {
		node_settings = in_node_data[import_id];
	}

	{
		//make sure this is unique
		node_settings = node_settings.duplicate(true);
		//fill node settings for this node with default values
		List<ImportOption> iopts;
		get_internal_import_options(INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE, &iopts);
		for (const ImportOption &E : iopts) {
			if (!node_settings.has(E.option.name)) {
				node_settings[E.option.name] = E.default_value;
			}
		}
	}

	if (Object::cast_to<AnimationPlayer>(in_node_arg)) {
		AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(in_node_arg);
		LocalVector<StringName> anims;
		ap->get_animation_list(&anims);

		if (in_remove_immutable_tracks) {
			AnimationImportTracks import_tracks_mode[TRACK_CHANNEL_MAX] = {
				AnimationImportTracks(int(node_settings["import_tracks/position"])),
				AnimationImportTracks(int(node_settings["import_tracks/rotation"])),
				AnimationImportTracks(int(node_settings["import_tracks/scale"]))
			};
			HashMap<EntityPath, bool> used_tracks[TRACK_CHANNEL_MAX];

			for (const StringName &name : anims) {
				Ref<Animation> anim = ap->get_animation(name);
				int track_count = anim->get_track_count();
				LocalVector<int> tracks_to_keep;
				for (int track_i = 0; track_i < track_count; track_i++) {
					tracks_to_keep.push_back(track_i);
					int track_channel_type = 0;
					switch (anim->track_get_type(track_i)) {
						case Animation::TYPE_POSITION_3D:
							track_channel_type = TRACK_CHANNEL_POSITION;
							break;
						case Animation::TYPE_ROTATION_3D:
							track_channel_type = TRACK_CHANNEL_ROTATION;
							break;
						case Animation::TYPE_SCALE_3D:
							track_channel_type = TRACK_CHANNEL_SCALE;
							break;
						default:
							continue;
					}
					AnimationImportTracks track_mode = import_tracks_mode[track_channel_type];
					EntityPath path = anim->track_get_path(track_i);
					Entity *n = in_root->get_entity_or_null(path);
					if (!n) {
						// A skip import setting removed the node, so nothing is left for the track to drive.
						tracks_to_keep.remove_at(tracks_to_keep.size() - 1);
						continue;
					}
					Entity3D *n3d = Object::cast_to<Entity3D>(n);
					Skeleton3D *skel = Object::cast_to<Skeleton3D>(n);
					bool keep_track = false;
					Vector3 loc;
					Quaternion rot;
					Vector3 scale;
					if (skel && path.get_subname_count() > 0) {
						StringName bone = path.get_subname(0);
						int bone_idx = skel->find_bone(bone);
						if (bone_idx == -1) {
							continue;
						}
						// Note that this is using get_bone_pose to update the bone pose cache.
						Transform3D bone_rest = skel->get_bone_rest(bone_idx);
						loc = bone_rest.origin / skel->get_motion_scale();
						rot = bone_rest.basis.get_rotation_quaternion();
						scale = bone_rest.basis.get_scale();
					} else if (n3d) {
						loc = n3d->get_position();
						rot = n3d->get_transform().basis.get_rotation_quaternion();
						scale = n3d->get_scale();
					} else {
						continue;
					}

					if (track_mode == ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL) {
						if (used_tracks[track_channel_type].has(path)) {
							if (used_tracks[track_channel_type][path]) {
								continue;
							}
						} else {
							used_tracks[track_channel_type].insert(path, false);
						}
					}

					for (int key_i = 0; key_i < anim->track_get_key_count(track_i) && !keep_track; key_i++) {
						switch (track_channel_type) {
							case TRACK_CHANNEL_POSITION: {
								Vector3 key_pos;
								anim->position_track_get_key(track_i, key_i, &key_pos);
								if (!key_pos.is_equal_approx(loc)) {
									keep_track = true;
									if (track_mode == ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL) {
										used_tracks[track_channel_type][path] = true;
									}
								}
							} break;
							case TRACK_CHANNEL_ROTATION: {
								Quaternion key_rot;
								anim->rotation_track_get_key(track_i, key_i, &key_rot);
								if (!key_rot.is_equal_approx(rot)) {
									keep_track = true;
									if (track_mode == ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL) {
										used_tracks[track_channel_type][path] = true;
									}
								}
							} break;
							case TRACK_CHANNEL_SCALE: {
								Vector3 key_scl;
								anim->scale_track_get_key(track_i, key_i, &key_scl);
								if (!key_scl.is_equal_approx(scale)) {
									keep_track = true;
									if (track_mode == ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL) {
										used_tracks[track_channel_type][path] = true;
									}
								}
							} break;
							default:
								break;
						}
					}
					if (track_mode != ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL && !keep_track) {
						tracks_to_keep.remove_at(tracks_to_keep.size() - 1);
					}
				}
				for (int dst_track_i = 0; dst_track_i < (int)tracks_to_keep.size(); dst_track_i++) {
					int src_track_i = tracks_to_keep[dst_track_i];
					if (src_track_i != dst_track_i) {
						anim->track_swap(src_track_i, dst_track_i);
					}
				}
				for (int track_i = track_count - 1; track_i >= (int)tracks_to_keep.size(); track_i--) {
					anim->remove_track(track_i);
				}
			}
			for (const StringName &name : anims) {
				Ref<Animation> anim = ap->get_animation(name);
				int track_count = anim->get_track_count();
				LocalVector<int> tracks_to_keep;
				for (int track_i = 0; track_i < track_count; track_i++) {
					tracks_to_keep.push_back(track_i);
					int track_channel_type = 0;
					switch (anim->track_get_type(track_i)) {
						case Animation::TYPE_POSITION_3D:
							track_channel_type = TRACK_CHANNEL_POSITION;
							break;
						case Animation::TYPE_ROTATION_3D:
							track_channel_type = TRACK_CHANNEL_ROTATION;
							break;
						case Animation::TYPE_SCALE_3D:
							track_channel_type = TRACK_CHANNEL_SCALE;
							break;
						default:
							continue;
					}
					AnimationImportTracks track_mode = import_tracks_mode[track_channel_type];
					if (track_mode == ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL) {
						EntityPath path = anim->track_get_path(track_i);
						if (used_tracks[track_channel_type].has(path) && !used_tracks[track_channel_type][path]) {
							tracks_to_keep.remove_at(tracks_to_keep.size() - 1);
						}
					}
				}
				for (int dst_track_i = 0; dst_track_i < (int)tracks_to_keep.size(); dst_track_i++) {
					int src_track_i = tracks_to_keep[dst_track_i];
					if (src_track_i != dst_track_i) {
						anim->track_swap(src_track_i, dst_track_i);
					}
				}
				for (int track_i = track_count - 1; track_i >= (int)tracks_to_keep.size(); track_i--) {
					anim->remove_track(track_i);
				}
			}
		}

		bool use_optimizer = node_settings["optimizer/enabled"];
		float anim_optimizer_linerr = node_settings["optimizer/max_velocity_error"];
		float anim_optimizer_angerr = node_settings["optimizer/max_angular_error"];
		int anim_optimizer_preerr = node_settings["optimizer/max_precision_error"];

		if (use_optimizer) {
			_optimize_animations(ap, anim_optimizer_linerr, anim_optimizer_angerr, anim_optimizer_preerr);
		}

		bool use_compression = node_settings["compression/enabled"];
		int anim_compression_page_size = node_settings["compression/page_size"];

		if (use_compression) {
			_compress_animations(ap, anim_compression_page_size);
		}

		for (const StringName &name : anims) {
			Ref<Animation> anim = ap->get_animation(name);
			Array animation_slices;

			if (in_animation_data.has(name)) {
				Dictionary anim_settings = in_animation_data[name];

				{
					int slice_count = anim_settings["slices/amount"];

					for (int i = 0; i < slice_count; i++) {
						String slice_name = anim_settings["slice_" + itos(i + 1) + "/name"];
						int from_frame = anim_settings["slice_" + itos(i + 1) + "/start_frame"];
						int end_frame = anim_settings["slice_" + itos(i + 1) + "/end_frame"];
						Animation::LoopMode loop_mode = static_cast<Animation::LoopMode>((int)anim_settings["slice_" + itos(i + 1) + "/loop_mode"]);
						bool save_to_file = anim_settings["slice_" + itos(i + 1) + "/save_to_file/enabled"];
						String save_to_path = anim_settings["slice_" + itos(i + 1) + "/save_to_file/path"];
						bool save_to_file_keep_custom = anim_settings["slice_" + itos(i + 1) + "/save_to_file/keep_custom_tracks"];

						animation_slices.push_back(slice_name);
						animation_slices.push_back(from_frame / in_animation_fps);
						animation_slices.push_back(end_frame / in_animation_fps);
						animation_slices.push_back(loop_mode);
						animation_slices.push_back(save_to_file);
						animation_slices.push_back(save_to_path);
						animation_slices.push_back(save_to_file_keep_custom);
					}

					if (animation_slices.size() > 0) {
						_create_slices(ap, anim, animation_slices, true);
					}
				}
				{
					//fill with default values
					List<ImportOption> iopts;
					get_internal_import_options(INTERNAL_IMPORT_CATEGORY_ANIMATION, &iopts);
					for (const ImportOption &F : iopts) {
						if (!anim_settings.has(F.option.name)) {
							anim_settings[F.option.name] = F.default_value;
						}
					}
				}

				anim->set_loop_mode(static_cast<Animation::LoopMode>((int)anim_settings["settings/loop_mode"]));
				bool save = anim_settings["save_to_file/enabled"];
				String path = anim_settings["save_to_file/path"];
				bool keep_custom = anim_settings["save_to_file/keep_custom_tracks"];

				Ref<Animation> saved_anim = _save_animation_to_file(anim, save, path, keep_custom);

				if (saved_anim != anim) {
					Ref<AnimationLibrary> al = ap->get_animation_library(ap->find_animation_library(anim));
					al->add_animation(name, saved_anim); //replace
				}
			}
		}
	}

	return in_node_arg;
}

Entity *ResourceImporterScene::_replace_node_with_type_and_script(Entity *in_node_arg, String in_node_type, Ref<Script> in_script) {
	if (ResourceLoader::exists(in_node_type)) {
		// Selecting a global class will set it to the res:// path of the script file.
		// To make this work, we need to load the script asset and get its class name.
		Ref<Script> node_type_script = ResourceLoader::load(in_node_type);
		if (node_type_script.is_valid()) {
			String global_name = node_type_script->get_global_name();
			if (!global_name.is_empty()) {
				in_node_type = global_name;
			}
		}
	}
	if (in_script.is_valid()) {
		// Ensure the node type supports the script, or pick one that does.
		String script_base_type = in_script->get_instance_base_type();
		if (ClassRegistry::is_parent_class(script_base_type, "Entity")) {
			if (in_node_type.is_empty() || !ClassRegistry::is_parent_class(in_node_type, script_base_type)) {
				in_node_type = script_base_type;
			}
		}
	}
	if (!in_node_type.is_empty() && ScriptSystem::is_global_class(in_node_type)) {
		// If the user specified a script class, we need to get the base node type.
		if (in_script.is_null()) {
			in_script = ResourceLoader::load(ScriptSystem::get_global_class_path(in_node_type));
		}
		in_node_type = ScriptSystem::get_global_class_base(in_node_type);
		while (!in_node_type.is_empty()) {
			if (ScriptSystem::is_global_class(in_node_type)) {
				in_node_type = ScriptSystem::get_global_class_base(in_node_type);
			} else {
				break;
			}
		}
	}
	if (!in_node_type.is_empty() && in_node_arg->get_class_name() != in_node_type) {
		// If the user specified a Orblit node type that does not match
		// what the scene import gave us, replace the root node.
		Entity *new_base_node = Object::cast_to<Entity>(ClassRegistry::instantiate(in_node_type));
		if (new_base_node) {
			List<PropertyInfo> old_properties;
			in_node_arg->get_property_list(&old_properties);
			for (const PropertyInfo &prop : old_properties) {
				if (!(prop.usage & PROPERTY_USAGE_STORAGE)) {
					continue;
				}
				new_base_node->set(prop.name, in_node_arg->get(prop.name));
			}
			new_base_node->set_name(in_node_arg->get_name());
			_copy_meta(in_node_arg, new_base_node);
			in_node_arg->replace_by(new_base_node);
			in_node_arg->set_owner(nullptr);
			heap_delete(in_node_arg);
			in_node_arg = new_base_node;
		}
	}
	if (in_script.is_valid()) {
		in_node_arg->set_script(Variant(in_script));
	}
	return in_node_arg;
}

Entity *ResourceImporterScene::_post_fix_node(Entity *in_node_arg, Entity *in_root, HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> &collision_map, Pair<PackedVector3Array, PackedInt32Array> &out_occluder_arrays, HashSet<Ref<ImporterMesh>> &out_scanned_meshes, const Dictionary &in_node_data, const Dictionary &in_material_data, const Dictionary &in_animation_data, float in_animation_fps, float in_applied_root_scale, const String &in_source_file, const HashMap<StringName, Variant> &in_options) {
	// children first
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *r = _post_fix_node(in_node_arg->get_child(i), in_root, collision_map, out_occluder_arrays, out_scanned_meshes, in_node_data, in_material_data, in_animation_data, in_animation_fps, in_applied_root_scale, in_source_file, in_options);
		if (!r) {
			i--; //was erased
		}
	}

	int extract_mat = 0;
	if (in_options.has("materials/extract")) {
		extract_mat = in_options["materials/extract"];
	}

	String spath = in_source_file.get_base_dir();
	if (in_options.has("materials/extract_path")) {
		String extpath = in_options["materials/extract_path"];
		if (!extpath.is_empty()) {
			spath = extpath;
		}
	}

	bool isroot = in_node_arg == in_root;

	String import_id = in_node_arg->get_meta("import_id", "PATH:" + String(in_root->get_path_to(in_node_arg)));

	Dictionary node_settings;
	if (in_node_data.has(import_id)) {
		node_settings = in_node_data[import_id];
	}

	if (!isroot && (node_settings.has("import/skip_import") && bool(node_settings["import/skip_import"]))) {
		in_node_arg->set_owner(nullptr);
		heap_delete(in_node_arg);
		return nullptr;
	}

	{
		//make sure this is unique
		node_settings = node_settings.duplicate(true);
		//fill node settings for this node with default values
		List<ImportOption> iopts;
		if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
			get_internal_import_options(INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE, &iopts);
		} else if (Object::cast_to<AnimationPlayer>(in_node_arg)) {
			get_internal_import_options(INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE, &iopts);
		} else if (Object::cast_to<Skeleton3D>(in_node_arg)) {
			get_internal_import_options(INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE, &iopts);
		} else {
			get_internal_import_options(INTERNAL_IMPORT_CATEGORY_NODE, &iopts);
		}
		for (const ImportOption &E : iopts) {
			if (!node_settings.has(E.option.name)) {
				node_settings[E.option.name] = E.default_value;
			}
		}
	}

	{
		ObjectID node_id = in_node_arg->get_instance_id();
		for (int i = 0; i < post_importer_plugins.size(); i++) {
			post_importer_plugins.write[i]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_NODE, in_root, in_node_arg, Ref<Resource>(), node_settings);
			if (ObjectRegistry::get_instance(node_id) == nullptr) { //may have been erased, so do not continue
				break;
			}
		}
	}

	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ObjectID node_id = in_node_arg->get_instance_id();
		for (int i = 0; i < post_importer_plugins.size(); i++) {
			post_importer_plugins.write[i]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE, in_root, in_node_arg, Ref<Resource>(), node_settings);
			if (ObjectRegistry::get_instance(node_id) == nullptr) { //may have been erased, so do not continue
				break;
			}
		}
	}

	if (Object::cast_to<Skeleton3D>(in_node_arg)) {
		Ref<Animation> rest_animation;
		float rest_animation_timestamp = 0.0;
		Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg);
		if (skeleton != nullptr && int(node_settings.get("rest_pose/load_pose", 0)) != 0) {
			String selected_animation_name = node_settings.get("rest_pose/selected_animation", String());
			if (int(node_settings["rest_pose/load_pose"]) == 1) {
				TypedArray<Entity> children = in_root->find_children("*", "AnimationPlayer", true, false);
				for (int node_i = 0; node_i < children.size(); node_i++) {
					AnimationPlayer *anim_player = cast_to<AnimationPlayer>(children[node_i]);
					CONTINUE_IF(anim_player == nullptr);
					LocalVector<StringName> anim_list;
					anim_player->get_animation_list(&anim_list);
					if (anim_list.size() == 1) {
						selected_animation_name = anim_list[0];
					}
					rest_animation = anim_player->get_animation(selected_animation_name);
					if (rest_animation.is_valid()) {
						break;
					}
				}
			} else if (int(node_settings["rest_pose/load_pose"]) == 2) {
				Object *external_object = node_settings.get("rest_pose/external_animation_library", Variant());
				rest_animation = external_object;
				if (rest_animation.is_null()) {
					Ref<AnimationLibrary> library(external_object);
					if (library.is_valid()) {
						LocalVector<StringName> anim_list;
						library->get_animation_list(&anim_list);
						if (anim_list.size() == 1) {
							selected_animation_name = String(anim_list[0]);
						}
						rest_animation = library->get_animation(selected_animation_name);
					}
				}
			}
			rest_animation_timestamp = double(node_settings.get("rest_pose/selected_timestamp", 0.0));
			if (rest_animation.is_valid()) {
				for (int track_i = 0; track_i < rest_animation->get_track_count(); track_i++) {
					EntityPath path = rest_animation->track_get_path(track_i);
					StringName node_path = path.get_concatenated_names();
					if (String(node_path).begins_with("%")) {
						continue; // Unique node names are commonly used with retargeted animations, which we do not want to use.
					}
					StringName skeleton_bone = path.get_concatenated_subnames();
					if (skeleton_bone == StringName()) {
						continue;
					}
					int bone_idx = skeleton->find_bone(skeleton_bone);
					if (bone_idx == -1) {
						continue;
					}
					switch (rest_animation->track_get_type(track_i)) {
						case Animation::TYPE_POSITION_3D: {
							Vector3 bone_position = rest_animation->position_track_interpolate(track_i, rest_animation_timestamp);
							skeleton->set_bone_rest(bone_idx, Transform3D(skeleton->get_bone_rest(bone_idx).basis, bone_position));
						} break;
						case Animation::TYPE_ROTATION_3D: {
							Quaternion bone_rotation = rest_animation->rotation_track_interpolate(track_i, rest_animation_timestamp);
							Transform3D current_rest = skeleton->get_bone_rest(bone_idx);
							skeleton->set_bone_rest(bone_idx, Transform3D(Basis(bone_rotation).scaled(current_rest.basis.get_scale()), current_rest.origin));
						} break;
						default:
							break;
					}
				}
			}
		}

		ObjectID node_id = in_node_arg->get_instance_id();
		for (int i = 0; i < post_importer_plugins.size(); i++) {
			post_importer_plugins.write[i]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE, in_root, in_node_arg, Ref<Resource>(), node_settings);
			if (ObjectRegistry::get_instance(node_id) == nullptr) { //may have been erased, so do not continue
				break;
			}
		}
	}

	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> m = mi->get_mesh();

		if (m.is_valid()) {
			if (!out_scanned_meshes.has(m)) {
				for (int i = 0; i < m->get_surface_count(); i++) {
					Ref<Material> mat = m->get_surface_material(i);
					if (mat.is_null()) {
						continue;
					}
					const String mat_id = mat->get_meta("import_id", mat->get_name());
					if (mat_id.is_empty()) {
						continue;
					}
					// Start with per-material import settings, if any. This is populated by the
					// Advanced Import Settings dialog, but may be empty when using only the Import dock.
					Dictionary matdata;
					if (in_material_data.has(mat_id)) {
						matdata = in_material_data[mat_id];
					}
					String file_path;
					// Read any existing "use_external" settings to get the enabled status and file path.
					if (matdata.has("use_external/enabled")) {
						const bool enabled = bool(matdata["use_external/enabled"]);
						// If the user has explicitly overwrote this material to not be external, skip it.
						if (!enabled) {
							continue;
						}
						// Read any existing file path from this material's import settings, if present.
						if (matdata.has("use_external/fallback_path")) {
							file_path = matdata["use_external/fallback_path"];
						} else if (matdata.has("use_external/path")) {
							file_path = matdata["use_external/path"];
							if (file_path.begins_with("uid://")) {
								file_path = ResourceUID::get_singleton()->uid_to_path(file_path);
							}
						}
					}
					// For any material settings that are missing, fill them with default values.
					{
						List<ImportOption> iopts;
						get_internal_import_options(INTERNAL_IMPORT_CATEGORY_MATERIAL, &iopts);
						for (const ImportOption &E : iopts) {
							if (!matdata.has(E.option.name)) {
								matdata[E.option.name] = E.default_value;
							}
						}
					}
					for (int j = 0; j < post_importer_plugins.size(); j++) {
						post_importer_plugins.write[j]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MATERIAL, in_root, in_node_arg, mat, matdata);
					}
					if (extract_mat != 0) {
						// If no file path was specified, generate one based on the material name and the selected format.
						if (file_path.is_empty()) {
							const String ext = material_extension[in_options.has("materials/extract_format") ? (int)in_options["materials/extract_format"] : 0];
							file_path = spath.path_join(mat_id.validate_filename() + ext);
							const String uid_path = ResourceUID::path_to_uid(file_path);
							matdata["use_external/enabled"] = true;
							matdata["use_external/path"] = uid_path;
							matdata["use_external/fallback_path"] = file_path;
						}
						// Write the file if it doesn't exist, or if the user has selected to overwrite existing files.
						if (!FileAccess::exists(file_path) || extract_mat == 2 /*overwrite*/) {
							ResourceSaver::save(mat, file_path);
						}

						Ref<Material> external_mat = ResourceLoader::load(file_path, "", ResourceFormatLoader::CACHE_MODE_REPLACE);
						if (external_mat.is_valid()) {
							m->set_surface_material(i, external_mat);
						}
					}
					if (matdata.has("use_external/enabled") && bool(matdata["use_external/enabled"]) && matdata.has("use_external/path")) {
						String path = matdata["use_external/path"];
						Ref<Material> external_mat = ResourceLoader::load(path);
						if (external_mat.is_null()) {
							if (matdata.has("use_external/fallback_path")) {
								const String fallback_save_path = matdata["use_external/fallback_path"];
								if (!fallback_save_path.is_empty()) {
									external_mat = ResourceLoader::load(fallback_save_path);
									if (external_mat.is_valid()) {
										path = fallback_save_path;
									}
								}
							}
						}
						if (external_mat.is_valid()) {
							m->set_surface_material(i, external_mat);
							if (!path.begins_with("uid://")) {
								const ResourceUID::ID id = ResourceLoader::get_resource_uid(path);
								if (id != ResourceUID::INVALID_ID) {
									matdata["use_external/path"] = ResourceUID::get_singleton()->id_to_text(id);
								}
							}
							matdata["use_external/fallback_path"] = external_mat->get_path();
						}
					}
				}

				out_scanned_meshes.insert(m);
			}

			if (node_settings.has("generate/physics")) {
				int mesh_physics_mode = MeshPhysicsMode::MESH_PHYSICS_DISABLED;

				const bool generate_collider = node_settings["generate/physics"];
				if (generate_collider) {
					mesh_physics_mode = MeshPhysicsMode::MESH_PHYSICS_MESH_AND_STATIC_COLLIDER;
					if (node_settings.has("physics/body_type")) {
						const BodyType body_type = (BodyType)node_settings["physics/body_type"].operator int();
						switch (body_type) {
							case BODY_TYPE_STATIC:
								mesh_physics_mode = MeshPhysicsMode::MESH_PHYSICS_MESH_AND_STATIC_COLLIDER;
								break;
							case BODY_TYPE_DYNAMIC:
								mesh_physics_mode = MeshPhysicsMode::MESH_PHYSICS_RIGID_BODY_AND_MESH;
								break;
							case BODY_TYPE_AREA:
								mesh_physics_mode = MeshPhysicsMode::MESH_PHYSICS_AREA_ONLY;
								break;
						}
					}
				}

				if (mesh_physics_mode != MeshPhysicsMode::MESH_PHYSICS_DISABLED) {
					Vector<Ref<Shape3D>> shapes;
					if (collision_map.has(m)) {
						shapes = collision_map[m];
					} else {
						shapes = get_collision_shapes(
								m,
								node_settings,
								in_applied_root_scale);
					}

					if (shapes.size()) {
						CollisionObject3D *base = nullptr;
						switch (mesh_physics_mode) {
							case MESH_PHYSICS_MESH_AND_STATIC_COLLIDER: {
								StaticBody3D *col = heap_new(StaticBody3D);
								in_node_arg->add_child(col, true);
								col->set_owner(in_node_arg->get_owner());
								col->set_transform(get_collision_shapes_transform(node_settings));
								col->set_position(in_applied_root_scale * col->get_position());
								const Ref<PhysicsMaterial> &pmo = node_settings["physics/physics_material_override"];
								if (pmo.is_valid()) {
									col->set_physics_material_override(pmo);
								}
								base = col;
							} break;
							case MESH_PHYSICS_RIGID_BODY_AND_MESH: {
								EntityPath skeleton_path = mi->get_skeleton_path();
								Skeleton3D *skeleton = nullptr;
								if (!skeleton_path.is_empty()) {
									skeleton = Object::cast_to<Skeleton3D>(mi->get_entity_or_null(skeleton_path));
								}
								RigidBody3D *rigid_body = heap_new(RigidBody3D);
								rigid_body->set_name(in_node_arg->get_name());
								_copy_meta(in_node_arg, rigid_body);
								in_node_arg->replace_by(rigid_body);
								rigid_body->set_transform(mi->get_transform() * get_collision_shapes_transform(node_settings));
								rigid_body->set_position(in_applied_root_scale * rigid_body->get_position());
								in_node_arg = rigid_body;
								mi->set_transform(Transform3D());
								rigid_body->add_child(mi, true);
								mi->set_owner(rigid_body->get_owner());
								const Ref<PhysicsMaterial> &pmo = node_settings["physics/physics_material_override"];
								if (pmo.is_valid()) {
									rigid_body->set_physics_material_override(pmo);
								}
								base = rigid_body;
								if (skeleton) {
									skeleton_path = mi->get_path_to(skeleton);
									mi->set_skeleton_path(skeleton_path);
								}
							} break;
							case MESH_PHYSICS_STATIC_COLLIDER_ONLY: {
								StaticBody3D *col = heap_new(StaticBody3D);
								col->set_transform(mi->get_transform() * get_collision_shapes_transform(node_settings));
								col->set_position(in_applied_root_scale * col->get_position());
								col->set_name(in_node_arg->get_name());
								_copy_meta(in_node_arg, col);
								in_node_arg->replace_by(col);
								in_node_arg->set_owner(nullptr);
								heap_delete(in_node_arg);
								in_node_arg = col;
								const Ref<PhysicsMaterial> &pmo = node_settings["physics/physics_material_override"];
								if (pmo.is_valid()) {
									col->set_physics_material_override(pmo);
								}
								base = col;
							} break;
							case MESH_PHYSICS_AREA_ONLY: {
								Area3D *area = heap_new(Area3D);
								area->set_transform(mi->get_transform() * get_collision_shapes_transform(node_settings));
								area->set_position(in_applied_root_scale * area->get_position());
								area->set_name(in_node_arg->get_name());
								_copy_meta(in_node_arg, area);
								in_node_arg->replace_by(area);
								in_node_arg->set_owner(nullptr);
								heap_delete(in_node_arg);
								in_node_arg = area;
								base = area;

							} break;
						}

						base->set_collision_layer(node_settings["physics/layer"]);
						base->set_collision_mask(node_settings["physics/mask"]);

						for (const Ref<Shape3D> &E : shapes) {
							CollisionShape3D *cshape = heap_new(CollisionShape3D);
							cshape->set_shape(E);
							base->add_child(cshape, true);

							cshape->set_owner(base->get_owner());
						}
					}
				}
			}
		}
	}

	//navmesh (node may have changed type above)
	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> m = mi->get_mesh();

		if (m.is_valid()) {
			if (node_settings.has("generate/navmesh")) {
				int navmesh_mode = node_settings["generate/navmesh"];

				if (navmesh_mode != NAVMESH_DISABLED) {
					NavigationRegion3D *nmi = heap_new(NavigationRegion3D);

					Ref<NavigationMesh> nmesh = m->create_navigation_mesh();
					nmi->set_navigation_mesh(nmesh);

					if (navmesh_mode == NAVMESH_NAVMESH_ONLY) {
						nmi->set_transform(mi->get_transform());
						_copy_meta(in_node_arg, nmi);
						in_node_arg->replace_by(nmi);
						in_node_arg->set_owner(nullptr);
						heap_delete(in_node_arg);
						in_node_arg = nmi;
					} else {
						mi->add_child(nmi, true);
						nmi->set_owner(mi->get_owner());
					}
				}
			}
		}
	}

	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		Ref<ImporterMesh> m = mi->get_mesh();

		if (m.is_valid()) {
			if (node_settings.has("generate/occluder")) {
				int occluder_mode = node_settings["generate/occluder"];

				if (occluder_mode != OCCLUDER_DISABLED) {
					float simplification_dist = 0.0f;
					if (node_settings.has("occluder/simplification_distance")) {
						simplification_dist = node_settings["occluder/simplification_distance"];
					}

					OccluderInstance3D::bake_single_node(mi, simplification_dist, out_occluder_arrays.first, out_occluder_arrays.second);

					if (occluder_mode == OCCLUDER_OCCLUDER_ONLY) {
						in_node_arg->set_owner(nullptr);
						heap_delete(in_node_arg);
						in_node_arg = nullptr;
					}
				}
			}
		}
	}

	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);

		if (node_settings.has("mesh_instance/layers")) {
			mi->set_layer_mask(node_settings["mesh_instance/layers"]);
		}

		if (node_settings.has("mesh_instance/visibility_range_begin")) {
			mi->set_visibility_range_begin(node_settings["mesh_instance/visibility_range_begin"]);
		}

		if (node_settings.has("mesh_instance/visibility_range_begin_margin")) {
			mi->set_visibility_range_begin_margin(node_settings["mesh_instance/visibility_range_begin_margin"]);
		}

		if (node_settings.has("mesh_instance/visibility_range_end")) {
			mi->set_visibility_range_end(node_settings["mesh_instance/visibility_range_end"]);
		}

		if (node_settings.has("mesh_instance/visibility_range_end_margin")) {
			mi->set_visibility_range_end_margin(node_settings["mesh_instance/visibility_range_end_margin"]);
		}

		if (node_settings.has("mesh_instance/visibility_range_fade_mode")) {
			const GeometryInstance3D::VisibilityRangeFadeMode range_fade_mode = (GeometryInstance3D::VisibilityRangeFadeMode)node_settings["mesh_instance/visibility_range_fade_mode"].operator int();
			mi->set_visibility_range_fade_mode(range_fade_mode);
		}

		if (node_settings.has("mesh_instance/cast_shadow")) {
			const GeometryInstance3D::ShadowCastingSetting cast_shadows = (GeometryInstance3D::ShadowCastingSetting)node_settings["mesh_instance/cast_shadow"].operator int();
			mi->set_cast_shadows_setting(cast_shadows);
		}
	}

	if (Object::cast_to<AnimationPlayer>(in_node_arg)) {
		AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(in_node_arg);

		for (int i = 0; i < post_importer_plugins.size(); i++) {
			post_importer_plugins.write[i]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE, in_root, in_node_arg, Ref<Resource>(), node_settings);
		}

		if (post_importer_plugins.size()) {
			LocalVector<StringName> anims;
			ap->get_animation_list(&anims);
			for (const StringName &name : anims) {
				if (in_animation_data.has(name)) {
					Ref<Animation> anim = ap->get_animation(name);
					Dictionary anim_settings = in_animation_data[name];
					{
						//fill with default values
						List<ImportOption> iopts;
						get_internal_import_options(INTERNAL_IMPORT_CATEGORY_ANIMATION, &iopts);
						for (const ImportOption &F : iopts) {
							if (!anim_settings.has(F.option.name)) {
								anim_settings[F.option.name] = F.default_value;
							}
						}
					}

					for (int i = 0; i < post_importer_plugins.size(); i++) {
						post_importer_plugins.write[i]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION, in_root, in_node_arg, anim, anim_settings);
					}
				}
			}
		}
	}

	String node_type = node_settings.get("node/node_type", "");
	Ref<Script> node_script = node_settings.get("node/script", Ref<Script>());
	in_node_arg = _replace_node_with_type_and_script(in_node_arg, node_type, node_script);

	return in_node_arg;
}

Ref<Animation> ResourceImporterScene::_save_animation_to_file(Ref<Animation> anim, bool in_save_to_file, const String &in_save_to_path, bool in_keep_custom_tracks) {
	String res_path = ResourceUID::ensure_path(in_save_to_path);
	if (!in_save_to_file || !res_path.is_resource_file()) {
		return anim;
	}

	if (FileAccess::exists(res_path) && in_keep_custom_tracks) {
		// Copy custom animation tracks from previously imported files.
		Ref<Animation> old_anim = ResourceLoader::load(res_path, "Animation", ResourceFormatLoader::CACHE_MODE_IGNORE);
		if (old_anim.is_valid()) {
			for (int i = 0; i < old_anim->get_track_count(); i++) {
				if (!old_anim->track_is_imported(i)) {
					old_anim->copy_track(i, anim);
				}
			}
			anim->set_loop_mode(old_anim->get_loop_mode());
		}
	}

	if (ResourceCache::has(res_path)) {
		Ref<Animation> old_anim = ResourceCache::get_ref(res_path);
		if (old_anim.is_valid()) {
			old_anim->copy_from(anim);
			anim = old_anim;
		}
	}
	anim->set_path(res_path, true); // Set path to save externally.
	Error err = ResourceSaver::save(anim, res_path, ResourceSaver::FLAG_CHANGE_PATH);

	RETURN_VALUE_IF_MSG(err != OK, anim, "Saving of animation failed: " + res_path);
	if (in_save_to_path.begins_with("uid://")) {
		// slow
		ResourceSaver::set_uid(res_path, ResourceUID::get_singleton()->text_to_id(in_save_to_path));
	}
	return anim;
}

void ResourceImporterScene::_create_slices(AnimationPlayer *ap, Ref<Animation> anim, const Array &in_slices, bool in_bake_all) {
	Ref<AnimationLibrary> al = ap->get_animation_library(ap->find_animation_library(anim));

	for (int i = 0; i < in_slices.size(); i += 7) {
		String name = in_slices[i];
		float from = in_slices[i + 1];
		float to = in_slices[i + 2];
		Animation::LoopMode loop_mode = static_cast<Animation::LoopMode>((int)in_slices[i + 3]);
		bool save_to_file = in_slices[i + 4];
		String save_to_path = in_slices[i + 5];
		bool keep_current = in_slices[i + 6];
		if (from >= to) {
			continue;
		}

		Ref<Animation> new_anim = heap_new(Animation);

		for (int j = 0; j < anim->get_track_count(); j++) {
			int kc = anim->track_get_key_count(j);
			int dtrack = -1;
			for (int k = 0; k < kc; k++) {
				float kt = anim->track_get_key_time(j, k);
				if (kt >= from && kt < to) {
					//found a key within range, so create track
					if (dtrack == -1) {
						new_anim->add_track(anim->track_get_type(j));
						dtrack = new_anim->get_track_count() - 1;
						new_anim->track_set_path(dtrack, anim->track_get_path(j));
						new_anim->track_set_imported(dtrack, true);

						if (kt > (from + 0.01) && k > 0) {
							if (anim->track_get_type(j) == Animation::TYPE_POSITION_3D) {
								Vector3 p;
								anim->try_position_track_interpolate(j, from, &p);
								new_anim->position_track_insert_key(dtrack, 0, p);
							} else if (anim->track_get_type(j) == Animation::TYPE_ROTATION_3D) {
								Quaternion r;
								anim->try_rotation_track_interpolate(j, from, &r);
								new_anim->rotation_track_insert_key(dtrack, 0, r);
							} else if (anim->track_get_type(j) == Animation::TYPE_SCALE_3D) {
								Vector3 s;
								anim->try_scale_track_interpolate(j, from, &s);
								new_anim->scale_track_insert_key(dtrack, 0, s);
							} else if (anim->track_get_type(j) == Animation::TYPE_VALUE) {
								Variant var = anim->value_track_interpolate(j, from);
								new_anim->track_insert_key(dtrack, 0, var);
							} else if (anim->track_get_type(j) == Animation::TYPE_BLEND_SHAPE) {
								float interp;
								anim->try_blend_shape_track_interpolate(j, from, &interp);
								new_anim->blend_shape_track_insert_key(dtrack, 0, interp);
							}
						}
					}

					if (anim->track_get_type(j) == Animation::TYPE_POSITION_3D) {
						Vector3 p;
						anim->position_track_get_key(j, k, &p);
						new_anim->position_track_insert_key(dtrack, kt - from, p);
					} else if (anim->track_get_type(j) == Animation::TYPE_ROTATION_3D) {
						Quaternion r;
						anim->rotation_track_get_key(j, k, &r);
						new_anim->rotation_track_insert_key(dtrack, kt - from, r);
					} else if (anim->track_get_type(j) == Animation::TYPE_SCALE_3D) {
						Vector3 s;
						anim->scale_track_get_key(j, k, &s);
						new_anim->scale_track_insert_key(dtrack, kt - from, s);
					} else if (anim->track_get_type(j) == Animation::TYPE_VALUE) {
						Variant var = anim->track_get_key_value(j, k);
						new_anim->track_insert_key(dtrack, kt - from, var);
					} else if (anim->track_get_type(j) == Animation::TYPE_BLEND_SHAPE) {
						float interp;
						anim->blend_shape_track_get_key(j, k, &interp);
						new_anim->blend_shape_track_insert_key(dtrack, kt - from, interp);
					}
				}

				if (dtrack != -1 && kt >= to) {
					if (anim->track_get_type(j) == Animation::TYPE_POSITION_3D) {
						Vector3 p;
						anim->try_position_track_interpolate(j, to, &p);
						new_anim->position_track_insert_key(dtrack, to - from, p);
					} else if (anim->track_get_type(j) == Animation::TYPE_ROTATION_3D) {
						Quaternion r;
						anim->try_rotation_track_interpolate(j, to, &r);
						new_anim->rotation_track_insert_key(dtrack, to - from, r);
					} else if (anim->track_get_type(j) == Animation::TYPE_SCALE_3D) {
						Vector3 s;
						anim->try_scale_track_interpolate(j, to, &s);
						new_anim->scale_track_insert_key(dtrack, to - from, s);
					} else if (anim->track_get_type(j) == Animation::TYPE_VALUE) {
						Variant var = anim->value_track_interpolate(j, to);
						new_anim->track_insert_key(dtrack, to - from, var);
					} else if (anim->track_get_type(j) == Animation::TYPE_BLEND_SHAPE) {
						float interp;
						anim->try_blend_shape_track_interpolate(j, to, &interp);
						new_anim->blend_shape_track_insert_key(dtrack, to - from, interp);
					}
				}
			}

			if (dtrack == -1 && in_bake_all) {
				new_anim->add_track(anim->track_get_type(j));
				dtrack = new_anim->get_track_count() - 1;
				new_anim->track_set_path(dtrack, anim->track_get_path(j));
				new_anim->track_set_imported(dtrack, true);
				if (anim->track_get_type(j) == Animation::TYPE_POSITION_3D) {
					Vector3 p;
					anim->try_position_track_interpolate(j, from, &p);
					new_anim->position_track_insert_key(dtrack, 0, p);
					anim->try_position_track_interpolate(j, to, &p);
					new_anim->position_track_insert_key(dtrack, to - from, p);
				} else if (anim->track_get_type(j) == Animation::TYPE_ROTATION_3D) {
					Quaternion r;
					anim->try_rotation_track_interpolate(j, from, &r);
					new_anim->rotation_track_insert_key(dtrack, 0, r);
					anim->try_rotation_track_interpolate(j, to, &r);
					new_anim->rotation_track_insert_key(dtrack, to - from, r);
				} else if (anim->track_get_type(j) == Animation::TYPE_SCALE_3D) {
					Vector3 s;
					anim->try_scale_track_interpolate(j, from, &s);
					new_anim->scale_track_insert_key(dtrack, 0, s);
					anim->try_scale_track_interpolate(j, to, &s);
					new_anim->scale_track_insert_key(dtrack, to - from, s);
				} else if (anim->track_get_type(j) == Animation::TYPE_VALUE) {
					Variant var = anim->value_track_interpolate(j, from);
					new_anim->track_insert_key(dtrack, 0, var);
					Variant to_var = anim->value_track_interpolate(j, to);
					new_anim->track_insert_key(dtrack, to - from, to_var);
				} else if (anim->track_get_type(j) == Animation::TYPE_BLEND_SHAPE) {
					float interp;
					anim->try_blend_shape_track_interpolate(j, from, &interp);
					new_anim->blend_shape_track_insert_key(dtrack, 0, interp);
					anim->try_blend_shape_track_interpolate(j, to, &interp);
					new_anim->blend_shape_track_insert_key(dtrack, to - from, interp);
				}
			}
		}

		new_anim->set_name(name);
		new_anim->set_loop_mode(loop_mode);
		new_anim->set_length(to - from);
		new_anim->set_step(anim->get_step());

		al->add_animation(name, new_anim);

		Ref<Animation> saved_anim = _save_animation_to_file(new_anim, save_to_file, save_to_path, keep_current);
		if (saved_anim != new_anim) {
			al->add_animation(name, saved_anim);
		}
	}

	al->remove_animation(ap->find_animation(anim)); // Remove original animation (no longer needed).
}

void ResourceImporterScene::_optimize_animations(AnimationPlayer *anim, float in_max_vel_error, float in_max_ang_error, int in_prc_error) {
	LocalVector<StringName> anim_names;
	anim->get_animation_list(&anim_names);
	for (const StringName &E : anim_names) {
		Ref<Animation> a = anim->get_animation(E);
		a->optimize(in_max_vel_error, in_max_ang_error, in_prc_error);
	}
}

void ResourceImporterScene::_compress_animations(AnimationPlayer *anim, int in_page_size_kb) {
	LocalVector<StringName> anim_names;
	anim->get_animation_list(&anim_names);
	for (const StringName &E : anim_names) {
		Ref<Animation> a = anim->get_animation(E);
		a->compress(in_page_size_kb * 1024);
	}
}

Error ResourceImporterScene::_save_scene_as_mesh_library(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg) {
	TypedArray<Entity> mesh_instances = in_orblit_scene->find_children("*", "MeshInstance3D", true, false);
	const int mesh_inst_count = mesh_instances.size();

	struct MeshData {
		Vector<MeshLibrary::ShapeData> shapes;
		Ref<NavigationMesh> nav_mesh;
		String category;
	};
	AHashMap<Ref<Mesh>, MeshData> unique_meshes;

	const bool use_node_names_as_mesh_names = in_options.has("mesh_library/use_node_names_as_mesh_names") && in_options["mesh_library/use_node_names_as_mesh_names"];
	const bool create_categories_from_hierarchy = in_options.has("mesh_library/create_categories_from_hierarchy") && in_options["mesh_library/create_categories_from_hierarchy"];

	for (int mesh_inst_i = 0; mesh_inst_i < mesh_inst_count; mesh_inst_i++) {
		MeshInstance3D *mesh_inst = Object::cast_to<MeshInstance3D>(mesh_instances[mesh_inst_i]);
		Ref<Mesh> mesh = mesh_inst->get_mesh();
		if (mesh.is_null() || unique_meshes.has(mesh)) {
			continue;
		}

		if (use_node_names_as_mesh_names) {
			mesh->set_name(mesh_inst->get_name());
		}

		MeshData mesh_data;
		for (const Entity *node : mesh_inst->iterate_children()) {
			// Shapes
			const StaticBody3D *body = Object::cast_to<StaticBody3D>(node);
			if (body) {
				for (const Entity *node2 : body->iterate_children()) {
					const CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(node2);
					Ref<Shape3D> shape = collision->get_shape();
					if (shape.is_valid()) {
						MeshLibrary::ShapeData shape_data;
						shape_data.shape = shape;
						shape_data.local_transform = collision->get_transform();
						mesh_data.shapes.push_back(shape_data);
					}
				}
				continue;
			}

			// Navigation Mesh
			const NavigationRegion3D *region = Object::cast_to<NavigationRegion3D>(node);
			if (region) {
				Ref<NavigationMesh> nav = region->get_navigation_mesh();
				if (nav.is_valid() && mesh_data.nav_mesh.is_null()) {
					mesh_data.nav_mesh = nav;
				}
			}
		}

		// Category
		String category;
		if (create_categories_from_hierarchy) {
			Entity *parent = mesh_inst->get_parent();
			while (parent) {
				category = category.path_join(parent->get_name());
				parent = parent->get_parent();
			}
		}
		mesh_data.category = category;

		unique_meshes.insert(mesh, mesh_data);
	}

	Ref<MeshLibrary> mesh_library;
	mesh_library.instantiate();
	for (KeyValue<Ref<Mesh>, MeshData> kv : unique_meshes) {
		// The scene importers guarantee mesh names to be unique and non-empty, so we can use it safely without fallback.
		const String mesh_name = kv.key->get_name();
		const int id = mesh_library->get_last_unused_item_id();
		mesh_library->create_item(id);
		mesh_library->set_item_name(id, mesh_name);
		mesh_library->set_item_mesh(id, kv.key);
		mesh_library->set_item_shapes(id, kv.value.shapes);
		mesh_library->set_item_navigation_mesh(id, kv.value.nav_mesh);
		mesh_library->set_item_category(id, kv.value.category);
	}

	return ResourceSaver::save(mesh_library, in_save_path + ".oresb", in_flags_arg);
}

Error ResourceImporterScene::_save_scene_as_single_mesh(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg) {
	TypedArray<Entity> mesh_instance_nodes = in_orblit_scene->find_children("*", "MeshInstance3D", true, false);
	const int mesh_inst_count = mesh_instance_nodes.size();
	RETURN_VALUE_IF_MSG(mesh_inst_count == 0, ERR_INVALID_DATA, "Cannot import GLTF file " + in_source_file + " as a single mesh, because it contains no meshes.");
	const String save_file_path = in_save_path + ".oresb";
	// If there is just one mesh, we can save it directly, preserving that one mesh exactly as it is.
	if (mesh_inst_count == 1) {
		MeshInstance3D *mesh_inst_node = Object::cast_to<MeshInstance3D>(mesh_instance_nodes[0]);
		Ref<ArrayMesh> array_mesh = mesh_inst_node->get_mesh();
		if (array_mesh.is_valid()) {
			array_mesh->set_path(save_file_path, true);
			return ResourceSaver::save(array_mesh, save_file_path, in_flags_arg);
		}
	}
	// If the file contains multiple meshes, we have to merge them into a single mesh, based on their positions in the scene.
	TypedArray<ImporterMesh> importer_mesh_instances;
	TypedArray<Transform3D> relative_transforms;
	for (int i = 0; i < mesh_inst_count; i++) {
		MeshInstance3D *mesh_inst_node = Object::cast_to<MeshInstance3D>(mesh_instance_nodes[i]);
		Ref<ArrayMesh> array_mesh = mesh_inst_node->get_mesh();
		if (array_mesh.is_valid()) {
			Transform3D global_transform = mesh_inst_node->get_transform();
			Entity3D *parent = Object::cast_to<Entity3D>(mesh_inst_node->get_parent());
			while (parent != nullptr) {
				global_transform = parent->get_transform() * global_transform;
				parent = Object::cast_to<Entity3D>(parent->get_parent());
			}
			importer_mesh_instances.append(ImporterMesh::from_mesh(array_mesh));
			relative_transforms.append(global_transform);
		}
	}
	const bool deduplicate_surfaces = in_options.has("array_mesh/deduplicate_surfaces") && in_options["array_mesh/deduplicate_surfaces"];
	Ref<ImporterMesh> merged_mesh = ImporterMesh::merge_importer_meshes(importer_mesh_instances, relative_transforms, deduplicate_surfaces);
	return ResourceSaver::save(merged_mesh->get_mesh(), save_file_path, in_flags_arg);
}

void ResourceImporterScene::get_internal_import_options(InternalImportCategory in_category, List<ImportOption> *out_options) const {
	switch (in_category) {
		case INTERNAL_IMPORT_CATEGORY_NODE: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "node/node_type", PROPERTY_HINT_TYPE_STRING, "Entity"), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "node/script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name()), Variant()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "import/skip_import", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "node/script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name()), Variant()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "import/skip_import", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "generate/physics", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "generate/navmesh", PROPERTY_HINT_ENUM, "Disabled,Mesh + NavMesh,NavMesh Only"), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "physics/body_type", PROPERTY_HINT_ENUM, "StaticBody3D,RigidBody3D,Area3D"), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "physics/shape_type", PROPERTY_HINT_ENUM, "Decompose Convex (Slow),Single Convex (Average),Trimesh (Slow),Box (Fast),Sphere (Fast),Cylinder (Average),Capsule (Fast),Automatic", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 7));
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "physics/physics_material_override", PROPERTY_HINT_RESOURCE_TYPE, PhysicsMaterial::get_static_class_name()), Variant()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "physics/layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), 1));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "physics/mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), 1));

			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "mesh_instance/layers", PROPERTY_HINT_LAYERS_3D_RENDER), 1));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "mesh_instance/visibility_range_begin", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), 0.0f));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "mesh_instance/visibility_range_begin_margin", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), 0.0f));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "mesh_instance/visibility_range_end", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), 0.0f));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "mesh_instance/visibility_range_end_margin", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), 0.0f));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "mesh_instance/visibility_range_fade_mode", PROPERTY_HINT_ENUM, "Disabled,Self,Dependencies"), GeometryInstance3D::VISIBILITY_RANGE_FADE_DISABLED));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "mesh_instance/cast_shadow", PROPERTY_HINT_ENUM, "Off,On,Double-Sided,Shadows Only"), GeometryInstance3D::SHADOW_CASTING_SETTING_ON));

			// Decomposition
			Ref<MeshConvexDecompositionSettings> decomposition_default = Ref<MeshConvexDecompositionSettings>();
			decomposition_default.instantiate();
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "decomposition/advanced", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/precision", PROPERTY_HINT_RANGE, "1,10,1"), 5));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "decomposition/max_concavity", PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_DEFAULT), decomposition_default->get_max_concavity()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "decomposition/symmetry_planes_clipping_bias", PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_DEFAULT), decomposition_default->get_symmetry_planes_clipping_bias()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "decomposition/revolution_axes_clipping_bias", PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_DEFAULT), decomposition_default->get_revolution_axes_clipping_bias()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "decomposition/min_volume_per_convex_hull", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), decomposition_default->get_min_volume_per_convex_hull()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/resolution", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), decomposition_default->get_resolution()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/max_num_vertices_per_convex_hull", PROPERTY_HINT_RANGE, "5,512,1", PROPERTY_USAGE_DEFAULT), decomposition_default->get_max_num_vertices_per_convex_hull()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/plane_downsampling", PROPERTY_HINT_RANGE, "1,16,1", PROPERTY_USAGE_DEFAULT), decomposition_default->get_plane_downsampling()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/convexhull_downsampling", PROPERTY_HINT_RANGE, "1,16,1", PROPERTY_USAGE_DEFAULT), decomposition_default->get_convex_hull_downsampling()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "decomposition/normalize_mesh", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), decomposition_default->get_normalize_mesh()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/mode", PROPERTY_HINT_ENUM, "Voxel,Tetrahedron", PROPERTY_USAGE_DEFAULT), static_cast<int>(decomposition_default->get_mode())));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "decomposition/convexhull_approximation", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), decomposition_default->get_convex_hull_approximation()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "decomposition/max_convex_hulls", PROPERTY_HINT_RANGE, "1,100,1", PROPERTY_USAGE_DEFAULT), decomposition_default->get_max_convex_hulls()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "decomposition/project_hull_vertices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), decomposition_default->get_project_hull_vertices()));

			// Primitives: Box, Sphere, Cylinder, Capsule.
			out_options->push_back(ImportOption(PropertyInfo(Variant::VECTOR3, "primitive/size", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), Vector3(2.0, 2.0, 2.0)));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "primitive/height", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), 1.0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "primitive/radius", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), 1.0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::VECTOR3, "primitive/position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), Vector3()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::VECTOR3, "primitive/rotation", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), Vector3()));

			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "generate/occluder", PROPERTY_HINT_ENUM, "Disabled,Mesh + Occluder,Occluder Only", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "occluder/simplification_distance", PROPERTY_HINT_RANGE, "0.0,2.0,0.01", PROPERTY_USAGE_DEFAULT), 0.1f));
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "save_to_file/enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "save_to_file/path", PROPERTY_HINT_SAVE_FILE, "*.oresb,*.ores"), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "save_to_file/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "generate/shadow_meshes", PROPERTY_HINT_ENUM, "Default,Enable,Disable"), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "generate/lightmap_uv", PROPERTY_HINT_ENUM, "Default,Enable,Disable"), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "generate/lods", PROPERTY_HINT_ENUM, "Default,Enable,Disable"), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "lods/normal_merge_angle", PROPERTY_HINT_RANGE, "0,180,1,degrees"), 20.0f));
		} break;
		case INTERNAL_IMPORT_CATEGORY_MATERIAL: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "use_external/enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "use_external/path", PROPERTY_HINT_FILE, "*.omat,*.oresb,*.ores"), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "use_external/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), ""));
		} break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "settings/loop_mode", PROPERTY_HINT_ENUM, "None,Linear,Pingpong"), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "save_to_file/enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "save_to_file/path", PROPERTY_HINT_SAVE_FILE, "*.oresb,*.anim,*.ores"), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "save_to_file/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "save_to_file/keep_custom_tracks"), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slices/amount", PROPERTY_HINT_RANGE, "0,256,1", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 0));

			for (int i = 0; i < 256; i++) {
				out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "slice_" + itos(i + 1) + "/name"), ""));
				out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slice_" + itos(i + 1) + "/start_frame"), 0));
				out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slice_" + itos(i + 1) + "/end_frame"), 0));
				out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slice_" + itos(i + 1) + "/loop_mode", PROPERTY_HINT_ENUM, "None,Linear,Pingpong"), 0));
				out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "slice_" + itos(i + 1) + "/save_to_file/enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
				out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "slice_" + itos(i + 1) + "/save_to_file/path", PROPERTY_HINT_SAVE_FILE, "*.oresb,*.anim,*.ores"), ""));
				out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "slice_" + itos(i + 1) + "/save_to_file/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), ""));
				out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "slice_" + itos(i + 1) + "/save_to_file/keep_custom_tracks"), false));
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "node/script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name()), Variant()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "import/skip_import", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "optimizer/enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), true));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "optimizer/max_velocity_error", PROPERTY_HINT_RANGE, "0,1,0.01"), 0.01));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "optimizer/max_angular_error", PROPERTY_HINT_RANGE, "0,1,0.01"), 0.01));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "optimizer/max_precision_error", PROPERTY_HINT_NONE, "1,6,1"), 3));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "compression/enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compression/page_size", PROPERTY_HINT_RANGE, "4,512,1,suffix:kb"), 8));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "import_tracks/position", PROPERTY_HINT_ENUM, "IfPresent,IfPresentForAll,Never"), 1));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "import_tracks/rotation", PROPERTY_HINT_ENUM, "IfPresent,IfPresentForAll,Never"), 1));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "import_tracks/scale", PROPERTY_HINT_ENUM, "IfPresent,IfPresentForAll,Never"), 1));
		} break;
		case INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE: {
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "node/script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name()), Variant()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "import/skip_import", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "rest_pose/load_pose", PROPERTY_HINT_ENUM, "Default Pose,Use AnimationPlayer,Load External Animation", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 0));
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "rest_pose/external_animation_library", PROPERTY_HINT_RESOURCE_TYPE, "Animation,AnimationLibrary", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), Variant()));
			out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "rest_pose/selected_animation", PROPERTY_HINT_ENUM, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), ""));
			out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "rest_pose/selected_timestamp", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:s", PROPERTY_USAGE_DEFAULT), 0.0f));
			String mismatched_or_empty_profile_warning = String(
					"The external rest animation is missing some bones. "
					"Consider disabling Remove Immutable Tracks on the other file."); // TODO: translate.
			out_options->push_back(ImportOption(
					PropertyInfo(
							Variant::STRING, U"rest_pose/\u26A0_validation_warning/mismatched_or_empty_profile",
							PROPERTY_HINT_MULTILINE_TEXT, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY),
					Variant(mismatched_or_empty_profile_warning)));
			String profile_must_not_be_retargeted_warning = String(
					"This external rest animation appears to have been imported with a BoneMap. "
					"Disable the bone map when exporting a rest animation from the reference model."); // TODO: translate.
			out_options->push_back(ImportOption(
					PropertyInfo(
							Variant::STRING, U"rest_pose/\u26A0_validation_warning/profile_must_not_be_retargeted",
							PROPERTY_HINT_MULTILINE_TEXT, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY),
					Variant(profile_must_not_be_retargeted_warning)));
			String no_animation_warning = String(
					"Select an animation: Find a FBX or glTF in a compatible rest pose "
					"and export a compatible animation from its import settings."); // TODO: translate.
			out_options->push_back(ImportOption(
					PropertyInfo(
							Variant::STRING, U"rest_pose//no_animation_chosen",
							PROPERTY_HINT_MULTILINE_TEXT, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY),
					Variant(no_animation_warning)));
			out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "retarget/bone_map", PROPERTY_HINT_RESOURCE_TYPE, BoneMap::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), Variant()));
		} break;
		default: {
		}
	}

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		post_importer_plugins.write[i]->get_internal_import_options(EditorScenePostImportPlugin::InternalImportCategory(in_category), out_options);
	}
}

bool ResourceImporterScene::get_internal_option_visibility(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_options.has("import/skip_import") && in_option != "import/skip_import" && bool(in_options["import/skip_import"])) {
		return false; //if skip import
	}
	switch (in_category) {
		case INTERNAL_IMPORT_CATEGORY_NODE: {
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE: {
			const bool generate_physics =
					in_options.has("generate/physics") &&
					in_options["generate/physics"].operator bool();

			if (in_option.contains("physics/")) {
				// Show if need to generate collisions.
				return generate_physics;
			}

			if (in_option.contains("decomposition/")) {
				// Show if need to generate collisions.
				if (generate_physics &&
						// Show if convex is enabled.
						in_options["physics/shape_type"] == Variant(SHAPE_TYPE_DECOMPOSE_CONVEX)) {
					if (in_option == "decomposition/advanced") {
						return true;
					}

					const bool decomposition_advanced =
							in_options.has("decomposition/advanced") &&
							in_options["decomposition/advanced"].operator bool();

					if (in_option == "decomposition/precision") {
						return !decomposition_advanced;
					} else {
						return decomposition_advanced;
					}
				}

				return false;
			}

			if (in_option == "primitive/position" || in_option == "primitive/rotation") {
				const ShapeType physics_shape = (ShapeType)in_options["physics/shape_type"].operator int();
				return generate_physics &&
						physics_shape >= SHAPE_TYPE_BOX;
			}

			if (in_option == "primitive/size") {
				const ShapeType physics_shape = (ShapeType)in_options["physics/shape_type"].operator int();
				return generate_physics &&
						physics_shape == SHAPE_TYPE_BOX;
			}

			if (in_option == "primitive/radius") {
				const ShapeType physics_shape = (ShapeType)in_options["physics/shape_type"].operator int();
				return generate_physics &&
						(physics_shape == SHAPE_TYPE_SPHERE ||
								physics_shape == SHAPE_TYPE_CYLINDER ||
								physics_shape == SHAPE_TYPE_CAPSULE);
			}

			if (in_option == "primitive/height") {
				const ShapeType physics_shape = (ShapeType)in_options["physics/shape_type"].operator int();
				return generate_physics &&
						(physics_shape == SHAPE_TYPE_CYLINDER ||
								physics_shape == SHAPE_TYPE_CAPSULE);
			}

			if (in_option == "occluder/simplification_distance") {
				// Show only if occluder generation is enabled
				return in_options.has("generate/occluder") && in_options["generate/occluder"].operator signed int() != OCCLUDER_DISABLED;
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH: {
			if (in_option == "save_to_file/path") {
				return in_options["save_to_file/enabled"];
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_MATERIAL: {
			if (in_option == "use_external/path") {
				return in_options["use_external/enabled"];
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION: {
			if (in_option == "save_to_file/path" || in_option == "save_to_file/keep_custom_tracks") {
				return in_options["save_to_file/enabled"];
			}
			if (in_option.begins_with("slice_")) {
				int max_slice = in_options["slices/amount"];
				int slice = in_option.get_slicec('_', 1).to_int() - 1;
				if (slice >= max_slice) {
					return false;
				}
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE: {
			if (in_option.begins_with("optimizer/") && in_option != "optimizer/enabled" && !bool(in_options["optimizer/enabled"])) {
				return false;
			}
			if (in_option.begins_with("compression/") && in_option != "compression/enabled" && !bool(in_options["compression/enabled"])) {
				return false;
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE: {
			const bool use_retarget = Object::cast_to<BoneMap>(in_options["retarget/bone_map"].get_validated_object()) != nullptr;
			if (!use_retarget && in_option != "retarget/bone_map" && in_option.begins_with("retarget/")) {
				return false;
			}
			int rest_warning = 0;
			if (in_option.begins_with("rest_pose/")) {
				if (!in_options.has("rest_pose/load_pose") || int(in_options["rest_pose/load_pose"]) == 0) {
					if (in_option != "rest_pose/load_pose") {
						return false;
					}
				} else if (int(in_options["rest_pose/load_pose"]) == 1) {
					if (in_option == "rest_pose/external_animation_library") {
						return false;
					}
				} else if (int(in_options["rest_pose/load_pose"]) == 2) {
					Object *res = in_options["rest_pose/external_animation_library"];
					Ref<Animation> anim(res);
					if (anim.is_valid() && in_option == "rest_pose/selected_animation") {
						return false;
					}
					Ref<AnimationLibrary> library(res);
					String selected_animation_name = in_options["rest_pose/selected_animation"];
					if (library.is_valid()) {
						LocalVector<StringName> anim_list;
						library->get_animation_list(&anim_list);
						if (anim_list.size() == 1) {
							selected_animation_name = String(anim_list[0]);
						}
						if (library->has_animation(selected_animation_name)) {
							anim = library->get_animation(selected_animation_name);
						}
					}
					int found_bone_count = 0;
					Ref<BoneMap> bone_map;
					Ref<SkeletonProfile> prof;
					if (in_options.has("retarget/bone_map")) {
						bone_map = in_options["retarget/bone_map"];
					}
					if (bone_map.is_valid()) {
						prof = bone_map->get_profile();
					}
					if (anim.is_valid()) {
						HashSet<StringName> target_bones;
						if (bone_map.is_valid() && prof.is_valid()) {
							for (int target_i = 0; target_i < prof->get_bone_size(); target_i++) {
								StringName skeleton_bone_name = bone_map->get_skeleton_bone_name(prof->get_bone_name(target_i));
								if (skeleton_bone_name) {
									target_bones.insert(skeleton_bone_name);
								}
							}
						}
						for (int track_i = 0; track_i < anim->get_track_count(); track_i++) {
							if (anim->track_get_type(track_i) != Animation::TYPE_POSITION_3D && anim->track_get_type(track_i) != Animation::TYPE_ROTATION_3D) {
								continue;
							}
							EntityPath path = anim->track_get_path(track_i);
							StringName node_path = path.get_concatenated_names();
							StringName skeleton_bone = path.get_concatenated_subnames();
							if (skeleton_bone) {
								if (String(node_path).begins_with("%")) {
									rest_warning = 1;
								}
								if (target_bones.has(skeleton_bone)) {
									target_bones.erase(skeleton_bone);
								}
								found_bone_count++;
							}
						}
						if ((found_bone_count < 15 || !target_bones.is_empty()) && rest_warning != 1) {
							rest_warning = 2; // heuristic: animation targeted too few bones.
						}
					} else {
						rest_warning = 3;
					}
				}
				if (in_option.begins_with("rest_pose/") && in_option.ends_with("profile_must_not_be_retargeted")) {
					return rest_warning == 1;
				}
				if (in_option.begins_with("rest_pose/") && in_option.ends_with("mismatched_or_empty_profile")) {
					return rest_warning == 2;
				}
				if (in_option.begins_with("rest_pose/") && in_option.ends_with("no_animation_chosen")) {
					return rest_warning == 3;
				}
			}
		} break;
		default: {
		}
	}

	// TODO: If there are more than 2 or equal get_internal_option_visibility method, visibility state is broken.
	for (int i = 0; i < post_importer_plugins.size(); i++) {
		Variant ret = post_importer_plugins.write[i]->get_internal_option_visibility(EditorScenePostImportPlugin::InternalImportCategory(in_category), _scene_import_type, in_option, in_options);
		if (ret.get_type() == Variant::BOOL) {
			return ret;
		}
	}

	return true;
}

bool ResourceImporterScene::get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	switch (in_category) {
		case INTERNAL_IMPORT_CATEGORY_NODE: {
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE: {
			if (
					in_option == "generate/physics" ||
					in_option == "physics/shape_type" ||
					in_option.contains("decomposition/") ||
					in_option.contains("primitive/")) {
				return true;
			}
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH: {
		} break;
		case INTERNAL_IMPORT_CATEGORY_MATERIAL: {
		} break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION: {
		} break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE: {
		} break;
		case INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE: {
		} break;
		default: {
		}
	}

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		Variant ret = post_importer_plugins.write[i]->get_internal_option_update_view_required(EditorScenePostImportPlugin::InternalImportCategory(in_category), in_option, in_options);
		if (ret.get_type() == Variant::BOOL) {
			return ret;
		}
	}

	return false;
}

void ResourceImporterScene::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "nodes/root_type", PROPERTY_HINT_TYPE_STRING, "Entity"), ""));
	out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "nodes/root_name"), ""));
	out_options->push_back(ImportOption(PropertyInfo(Variant::OBJECT, "nodes/root_script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name()), Variant()));

	List<String> script_extensions;
	ResourceLoader::get_recognized_extensions_for_type("Script", &script_extensions);

	String script_ext_hint;

	for (const String &E : script_extensions) {
		if (!script_ext_hint.is_empty()) {
			script_ext_hint += ",";
		}
		script_ext_hint += "*." + E;
	}
	bool trimming_defaults_on = in_path.has_extension("fbx");

	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "mesh_library/use_node_names_as_mesh_names"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "mesh_library/create_categories_from_hierarchy"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "array_mesh/deduplicate_surfaces"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "nodes/apply_root_scale"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "nodes/root_scale", PROPERTY_HINT_RANGE, "0.001,1000,0.001"), 1.0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "nodes/import_as_skeleton_bones"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "nodes/use_name_suffixes", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "nodes/use_node_type_suffixes"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "meshes/ensure_tangents"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "meshes/generate_lods"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "meshes/create_shadow_meshes"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "meshes/light_baking", PROPERTY_HINT_ENUM, "Disabled,Static,Static Lightmaps,Dynamic", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "meshes/lightmap_texel_size", PROPERTY_HINT_RANGE, "0.001,100,0.001"), 0.2));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "meshes/force_disable_compression"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "skins/use_named_skins"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "animation/import"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "animation/fps", PROPERTY_HINT_RANGE, "1,120,1"), 30));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "animation/trimming"), trimming_defaults_on));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "animation/remove_immutable_tracks"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "animation/import_rest_as_RESET"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "import_script/path", PROPERTY_HINT_FILE, script_ext_hint), ""));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "materials/extract", PROPERTY_HINT_ENUM, "Keep Internal,Extract Once,Extract and Overwrite"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "materials/extract_format", PROPERTY_HINT_ENUM, "Text (*.ores),Binary (*.oresb),Material (*.material)"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "materials/extract_path", PROPERTY_HINT_DIR, ""), ""));

	out_options->push_back(ImportOption(PropertyInfo(Variant::DICTIONARY, "_subresources", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), Dictionary()));

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		post_importer_plugins.write[i]->get_import_options(in_path, out_options);
	}

	for (Ref<EditorSceneFormatImporter> importer_elem : scene_importers) {
		importer_elem->get_import_options(in_path, out_options);
	}
}

void ResourceImporterScene::handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {
	for (Ref<EditorSceneFormatImporter> importer_elem : scene_importers) {
		importer_elem->handle_compatibility_options(in_import_params);
	}
}

void ResourceImporterScene::_replace_owner(Entity *in_node_arg, Entity *in_scene_arg, Entity *in_new_owner) {
	if (in_node_arg != in_new_owner && in_node_arg->get_owner() == in_scene_arg) {
		in_node_arg->set_owner(in_new_owner);
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *n = in_node_arg->get_child(i);
		_replace_owner(n, in_scene_arg, in_new_owner);
	}
}

Array ResourceImporterScene::_get_skinned_pose_transforms(ImporterMeshInstance3D *in_src_mesh_node) {
	Array skin_pose_transform_array;

	const Ref<Skin> skin = in_src_mesh_node->get_skin();
	if (skin.is_valid()) {
		EntityPath skeleton_path = in_src_mesh_node->get_skeleton_path();
		const Entity *node = in_src_mesh_node->get_entity_or_null(skeleton_path);
		const Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(node);
		if (skeleton) {
			int bind_count = skin->get_bind_count();

			for (int i = 0; i < bind_count; i++) {
				Transform3D bind_pose = skin->get_bind_pose(i);
				String bind_name = skin->get_bind_name(i);

				int bone_idx = bind_name.is_empty() ? skin->get_bind_bone(i) : skeleton->find_bone(bind_name);
				RETURN_VALUE_IF(bone_idx >= skeleton->get_bone_count(), Array());

				Transform3D bp_global_rest;
				if (bone_idx >= 0) {
					bp_global_rest = skeleton->get_bone_global_pose(bone_idx);
				} else {
					bp_global_rest = skeleton->get_bone_global_pose(i);
				}

				skin_pose_transform_array.push_back(bp_global_rest * bind_pose);
			}
		}
	}

	return skin_pose_transform_array;
}

void ResourceImporterScene::process_mesh_jobs(LocalVector<MeshJob> &in_jobs) {
	if (in_jobs.is_empty()) {
		return;
	}
	if (jobs_share_arrays(in_jobs)) {
		for (uint32_t i = 0; i < in_jobs.size(); i++) {
			_process_mesh_job(in_jobs.ptr(), i);
		}
		return;
	}
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const WorkerThreadPool::GroupID group = pool->add_native_group_task(&_process_mesh_job, in_jobs.ptr(), in_jobs.size(), -1, true, "Generate mesh LODs");
	pool->wait_for_group_task_completion(group);
}

bool ResourceImporterScene::jobs_share_arrays(const LocalVector<MeshJob> &in_jobs) {
	HashSet<const void *> seen;
	for (const MeshJob &job : in_jobs) {
		for (int i = 0; i < job.mesh->get_surface_count(); i++) {
			const void *arrays = job.mesh->get_surface_arrays(i).id();
			if (seen.has(arrays)) {
				return true;
			}
			seen.insert(arrays);
		}
	}
	return false;
}

void ResourceImporterScene::_process_mesh_job(void *in_jobs, uint32_t in_index) {
	MeshJob &job = static_cast<MeshJob *>(in_jobs)[in_index];
	if (job.generate_lods) {
		job.mesh->generate_lods(job.normal_merge_angle, job.skin_pose_transforms);
	}
	if (job.create_shadow_mesh) {
		job.mesh->create_shadow_mesh();
	}
	job.mesh->optimize_indices();
}

void ResourceImporterScene::_collect_mesh_jobs(Entity *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs) {
	ImporterMeshInstance3D *src_mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (src_mesh_node) {
		Ref<ImporterMesh> importer_mesh = src_mesh_node->get_mesh();
		if (importer_mesh.is_valid() && !importer_mesh->has_mesh() && !out_jobs.meshes.has(importer_mesh.ptr())) {
			out_jobs.meshes.insert(importer_mesh.ptr());
			_add_mesh_job(src_mesh_node, in_options, out_jobs);
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_collect_mesh_jobs(in_node_arg->get_child(i), in_options, out_jobs);
	}
}

void ResourceImporterScene::_apply_mesh_override(const Dictionary &in_mesh_settings, const String &in_key, bool &out_value_arg) {
	if (!in_mesh_settings.has(in_key)) {
		return;
	}
	const int value = in_mesh_settings[in_key];
	if (value == MESH_OVERRIDE_ENABLE) {
		out_value_arg = true;
	} else if (value == MESH_OVERRIDE_DISABLE) {
		out_value_arg = false;
	}
}

void ResourceImporterScene::_apply_mesh_settings(ImporterMeshInstance3D *in_node_arg, Dictionary &out_mesh_settings, MeshJob &out_job, bool &out_bake_lightmaps) {
	// The import file stores only changed options, and post import plugins read them all.
	List<ImportOption> iopts;
	get_internal_import_options(INTERNAL_IMPORT_CATEGORY_MESH, &iopts);
	for (const ImportOption &E : iopts) {
		if (!out_mesh_settings.has(E.option.name)) {
			out_mesh_settings[E.option.name] = E.default_value;
		}
	}

	_apply_mesh_override(out_mesh_settings, "generate/shadow_meshes", out_job.create_shadow_mesh);
	_apply_mesh_override(out_mesh_settings, "generate/lightmap_uv", out_bake_lightmaps);
	_apply_mesh_override(out_mesh_settings, "generate/lods", out_job.generate_lods);

	if (out_mesh_settings.has("lods/normal_merge_angle")) {
		out_job.normal_merge_angle = out_mesh_settings["lods/normal_merge_angle"];
	}

	if (bool(out_mesh_settings.get("save_to_file/enabled", false))) {
		out_job.save_to_file = out_mesh_settings.get("save_to_file/path", String());
		if (!ResourceUID::ensure_path(out_job.save_to_file).is_resource_file()) {
			out_job.save_to_file = "";
		}
	}

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		post_importer_plugins.write[i]->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH, nullptr, in_node_arg, out_job.mesh, out_mesh_settings);
	}
	// The node is rebuilt from the mesh the plugins were given, so a mesh a plugin sets on the node is not used.
	in_node_arg->set_mesh(out_job.mesh);
}

void ResourceImporterScene::_add_mesh_job(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs) {
	MeshJob job;
	job.mesh = in_node_arg->get_mesh();
	job.generate_lods = in_options.generate_lods;
	job.create_shadow_mesh = in_options.create_shadow_meshes;
	bool bake_lightmaps = in_options.light_bake_mode == LIGHT_BAKE_STATIC_LIGHTMAPS;

	String mesh_id = job.mesh->get_meta("import_id", job.mesh->get_name());
	if (!mesh_id.is_empty() && in_options.mesh_data.has(mesh_id)) {
		Dictionary mesh_settings = in_options.mesh_data[mesh_id];
		_apply_mesh_settings(in_node_arg, mesh_settings, job, bake_lightmaps);
	}

	if (bake_lightmaps) {
		_unwrap_lightmap(in_node_arg, in_options, out_jobs.lightmap_caches);
	}

	if (job.generate_lods) {
		job.skin_pose_transforms = _get_skinned_pose_transforms(in_node_arg);
	}

	out_jobs.list.push_back(job);
}

void ResourceImporterScene::_unwrap_lightmap(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, Vector<Vector<uint8_t>> &out_lightmap_caches) {
	Transform3D xf;
	Entity3D *n = in_node_arg;
	while (n) {
		xf = n->get_transform() * xf;
		n = n->get_parent_entity_3d();
	}

	Vector<uint8_t> lightmap_cache;
	in_node_arg->get_mesh()->lightmap_unwrap_cached(xf, in_options.lightmap_texel_size, in_options.src_lightmap_cache, lightmap_cache);

	if (lightmap_cache.is_empty()) {
		return;
	}

	// MD5 is stored at the beginning of the cache data
	const String new_md5 = String::md5(lightmap_cache.ptr());

	for (int i = 0; i < out_lightmap_caches.size(); i++) {
		String md5 = String::md5(out_lightmap_caches[i].ptr());
		if (new_md5 < md5) {
			out_lightmap_caches.insert(i, lightmap_cache);
			return;
		}

		if (new_md5 == md5) {
			return;
		}
	}
	out_lightmap_caches.push_back(lightmap_cache);
}

void ResourceImporterScene::_save_meshes(const LocalVector<MeshJob> &in_jobs) {
	for (const MeshJob &job : in_jobs) {
		if (job.save_to_file.is_empty()) {
			continue;
		}
		String save_res_path = ResourceUID::ensure_path(job.save_to_file);
		Ref<Mesh> existing = ResourceCache::get_ref(save_res_path);
		if (existing.is_valid()) {
			//if somehow an existing one is useful, create
			existing->reset_state();
		}
		Ref<ArrayMesh> mesh = job.mesh->get_mesh(existing);
		if (mesh.is_null()) {
			continue;
		}

		Error err = ResourceSaver::save(mesh, save_res_path); //override
		if (err != OK) {
			PRINT_WARNING(vformat("Failed to save mesh %s to '%s'.", mesh->get_name(), save_res_path));
		}
		if (err == OK && job.save_to_file.begins_with("uid://")) {
			// slow
			ResourceSaver::set_uid(save_res_path, ResourceUID::get_singleton()->text_to_id(job.save_to_file));
		}

		mesh->set_path(save_res_path, true); //takeover existing, if needed
	}
}

Entity *ResourceImporterScene::_generate_meshes(Entity *in_node_arg, LightBakeMode in_light_bake_mode) {
	ImporterMeshInstance3D *src_mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (src_mesh_node) {
		//is mesh
		MeshInstance3D *mesh_node = heap_new(MeshInstance3D);
		mesh_node->set_name(src_mesh_node->get_name());
		mesh_node->set_transform(src_mesh_node->get_transform());
		mesh_node->set_skin(src_mesh_node->get_skin());
		mesh_node->set_skeleton_path(src_mesh_node->get_skeleton_path());
		mesh_node->merge_meta_from(src_mesh_node);

		Ref<ImporterMesh> importer_mesh = src_mesh_node->get_mesh();
		if (importer_mesh.is_valid()) {
			Ref<ArrayMesh> mesh = importer_mesh->get_mesh();

			if (mesh.is_valid()) {
				_copy_meta(importer_mesh.ptr(), mesh.ptr());
				mesh_node->set_mesh(mesh);
				for (int i = 0; i < mesh->get_surface_count(); i++) {
					mesh_node->set_surface_override_material(i, src_mesh_node->get_surface_material(i));
				}
				mesh->merge_meta_from(*importer_mesh);
			}
		}

		switch (in_light_bake_mode) {
			case LIGHT_BAKE_DISABLED: {
				mesh_node->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
			} break;
			case LIGHT_BAKE_DYNAMIC: {
				mesh_node->set_gi_mode(GeometryInstance3D::GI_MODE_DYNAMIC);
			} break;
			case LIGHT_BAKE_STATIC:
			case LIGHT_BAKE_STATIC_LIGHTMAPS: {
				mesh_node->set_gi_mode(GeometryInstance3D::GI_MODE_STATIC);
			} break;
		}

		mesh_node->set_layer_mask(src_mesh_node->get_layer_mask());
		mesh_node->set_cast_shadows_setting(src_mesh_node->get_cast_shadows_setting());
		mesh_node->set_visible(src_mesh_node->is_visible());
		mesh_node->set_visibility_range_begin(src_mesh_node->get_visibility_range_begin());
		mesh_node->set_visibility_range_begin_margin(src_mesh_node->get_visibility_range_begin_margin());
		mesh_node->set_visibility_range_end(src_mesh_node->get_visibility_range_end());
		mesh_node->set_visibility_range_end_margin(src_mesh_node->get_visibility_range_end_margin());
		mesh_node->set_visibility_range_fade_mode(src_mesh_node->get_visibility_range_fade_mode());

		_copy_meta(in_node_arg, mesh_node);

		in_node_arg->replace_by(mesh_node);
		in_node_arg->set_owner(nullptr);
		heap_delete(in_node_arg);
		in_node_arg = mesh_node;
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_generate_meshes(in_node_arg->get_child(i), in_light_bake_mode);
	}

	return in_node_arg;
}

void ResourceImporterScene::_add_shapes(Entity *in_node_arg, const Vector<Ref<Shape3D>> &in_shapes) {
	for (const Ref<Shape3D> &E : in_shapes) {
		CollisionShape3D *cshape = heap_new(CollisionShape3D);
		cshape->set_shape(E);
		in_node_arg->add_child(cshape, true);

		cshape->set_owner(in_node_arg->get_owner());
	}
}

void ResourceImporterScene::_copy_meta(Object *in_src_object, Object *in_dst_object) {
	List<StringName> meta_list;
	in_src_object->get_meta_list(&meta_list);
	for (const StringName &meta_key : meta_list) {
		Variant meta_value = in_src_object->get_meta(meta_key);
		in_dst_object->set_meta(meta_key, meta_value);
	}
}

void ResourceImporterScene::_optimize_track_usage(AnimationPlayer *in_player, AnimationImportTracks *in_track_actions) {
	LocalVector<StringName> anims;
	in_player->get_animation_list(&anims);
	Entity *parent = in_player->get_parent();
	RETURN_IF_NULL(parent);
	HashMap<EntityPath, uint32_t> used_tracks[TRACK_CHANNEL_MAX];
	bool tracks_to_add = false;
	static const Animation::TrackType track_types[TRACK_CHANNEL_MAX] = { Animation::TYPE_POSITION_3D, Animation::TYPE_ROTATION_3D, Animation::TYPE_SCALE_3D, Animation::TYPE_BLEND_SHAPE };
	for (const StringName &I : anims) {
		Ref<Animation> anim = in_player->get_animation(I);
		for (int i = 0; i < anim->get_track_count(); i++) {
			for (int j = 0; j < TRACK_CHANNEL_MAX; j++) {
				if (anim->track_get_type(i) != track_types[j]) {
					continue;
				}
				switch (in_track_actions[j]) {
					case ANIMATION_IMPORT_TRACKS_IF_PRESENT: {
						// Do Nothing.
					} break;
					case ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL: {
						used_tracks[j].insert(anim->track_get_path(i), 0);
						tracks_to_add = true;
					} break;
					case ANIMATION_IMPORT_TRACKS_NEVER: {
						anim->remove_track(i);
						i--;
					} break;
				}
			}
		}
	}

	if (!tracks_to_add) {
		return;
	}

	uint32_t pass = 0;
	for (const StringName &I : anims) {
		Ref<Animation> anim = in_player->get_animation(I);
		for (int j = 0; j < TRACK_CHANNEL_MAX; j++) {
			if (in_track_actions[j] != ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL) {
				continue;
			}

			pass++;

			for (int i = 0; i < anim->get_track_count(); i++) {
				if (anim->track_get_type(i) != track_types[j]) {
					continue;
				}

				EntityPath path = anim->track_get_path(i);

				CONTINUE_IF(!used_tracks[j].has(path)); // Should never happen.

				used_tracks[j][path] = pass;
			}

			for (const KeyValue<EntityPath, uint32_t> &J : used_tracks[j]) {
				if (J.value == pass) {
					continue;
				}

				EntityPath path = J.key;
				Entity *n = parent->get_entity(path);

				if (j == TRACK_CHANNEL_BLEND_SHAPE) {
					MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(n);
					if (mi && path.get_subname_count() > 0) {
						StringName bs = path.get_subname(0);
						bool valid;
						float value = mi->get(bs, &valid);
						if (valid) {
							int track_idx = anim->add_track(track_types[j]);
							anim->track_set_path(track_idx, path);
							anim->track_set_imported(track_idx, true);
							anim->blend_shape_track_insert_key(track_idx, 0, value);
						}
					}

				} else {
					Skeleton3D *skel = Object::cast_to<Skeleton3D>(n);
					Entity3D *n3d = Object::cast_to<Entity3D>(n);
					Vector3 loc;
					Quaternion rot;
					Vector3 scale;
					if (skel && path.get_subname_count() > 0) {
						StringName bone = path.get_subname(0);
						int bone_idx = skel->find_bone(bone);
						if (bone_idx == -1) {
							continue;
						}
						// Note that this is using get_bone_pose to update the bone pose cache.
						_ALLOW_DISCARD_ skel->get_bone_pose(bone_idx);
						loc = skel->get_bone_pose_position(bone_idx);
						rot = skel->get_bone_pose_rotation(bone_idx);
						scale = skel->get_bone_pose_scale(bone_idx);
					} else if (n3d) {
						loc = n3d->get_position();
						rot = n3d->get_transform().basis.get_rotation_quaternion();
						scale = n3d->get_scale();
					} else {
						continue;
					}

					// Ensure insertion keeps tracks together and ordered by type (loc/rot/scale)
					int insert_at_pos = -1;
					for (int k = 0; k < anim->get_track_count(); k++) {
						EntityPath tpath = anim->track_get_path(k);

						if (path == tpath) {
							Animation::TrackType ttype = anim->track_get_type(k);
							if (insert_at_pos == -1) {
								// First insert, determine whether replacing or kicking back
								if (track_types[j] < ttype) {
									insert_at_pos = k;
									break; // No point in continuing.
								} else {
									insert_at_pos = k + 1;
								}
							} else if (ttype < track_types[j]) {
								// Kick back.
								insert_at_pos = k + 1;
							}
						} else if (insert_at_pos >= 0) {
							break;
						}
					}
					int track_idx = anim->add_track(track_types[j], insert_at_pos);

					anim->track_set_path(track_idx, path);
					anim->track_set_imported(track_idx, true);
					switch (j) {
						case TRACK_CHANNEL_POSITION: {
							anim->position_track_insert_key(track_idx, 0, loc);
						} break;
						case TRACK_CHANNEL_ROTATION: {
							anim->rotation_track_insert_key(track_idx, 0, rot);
						} break;
						case TRACK_CHANNEL_SCALE: {
							anim->scale_track_insert_key(track_idx, 0, scale);
						} break;
						default: {
						}
					}
				}
			}
		}
	}
}

Entity *ResourceImporterScene::pre_import(const String &in_source_file, const HashMap<StringName, Variant> &in_options) {
	Ref<EditorSceneFormatImporter> importer;
	String ext = in_source_file.get_extension().to_lower();

	// TRANSLATORS: This is an editor progress label.
	EditorProgress progress("pre-import", TTR("Pre-Import Scene"), 0);
	progress.step(TTR("Importing Scene..."), 0);

	for (Ref<EditorSceneFormatImporter> importer_elem : scene_importers) {
		List<String> extensions;
		importer_elem->get_extensions(&extensions);

		for (const String &F : extensions) {
			if (F.to_lower() == ext) {
				importer = importer_elem;
				break;
			}
		}

		if (importer.is_valid()) {
			break;
		}
	}

	RETURN_VALUE_IF(importer.is_null(), nullptr);
	RETURN_VALUE_IF(in_options.is_empty(), nullptr);

	Error err = OK;

	Entity *scene = importer->import_scene(in_source_file, EditorSceneFormatImporter::IMPORT_ANIMATION | EditorSceneFormatImporter::IMPORT_GENERATE_TANGENT_ARRAYS | EditorSceneFormatImporter::IMPORT_FORCE_DISABLE_MESH_COMPRESSION, in_options, nullptr, &err);
	if (!scene || err != OK) {
		return nullptr;
	}

	_pre_fix_global(scene, in_options);

	HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> collision_map;
	List<Pair<EntityPath, Entity *>> node_renames;
	_pre_fix_node(scene, scene, collision_map, nullptr, node_renames, in_options);

	return scene;
}

static Error convert_path_to_uid(ResourceUID::ID in_source_id, const String &in_hash_str, Dictionary &in_settings, const String &in_path_key, const String &in_fallback_path_key) {
	const String &raw_save_path = in_settings[in_path_key];
	String save_path = ResourceUID::ensure_path(raw_save_path);
	if (raw_save_path.begins_with("uid://")) {
		if (save_path.is_empty() || !DirAccess::exists(save_path.get_base_dir())) {
			if (in_settings.has(in_fallback_path_key)) {
				String fallback_save_path = in_settings[in_fallback_path_key];
				if (!fallback_save_path.is_empty() && DirAccess::exists(fallback_save_path.get_base_dir())) {
					save_path = fallback_save_path;
					ResourceUID::get_singleton()->add_id(ResourceUID::get_singleton()->text_to_id(raw_save_path), save_path);
				}
			}
		} else {
			in_settings[in_fallback_path_key] = save_path;
		}
	}
	RETURN_VALUE_IF(!save_path.is_empty() && !DirAccess::exists(save_path.get_base_dir()), ERR_FILE_BAD_PATH);
	if (!save_path.is_empty() && !raw_save_path.begins_with("uid://")) {
		const ResourceUID::ID id = ResourceLoader::get_resource_uid(save_path);
		if (id != ResourceUID::INVALID_ID) {
			in_settings[in_path_key] = ResourceUID::get_singleton()->id_to_text(id);
		} else {
			ResourceUID::ID save_id = hash64_murmur3_64(in_hash_str.hash64(), in_source_id) & 0x7FFFFFFFFFFFFFFF;
			if (ResourceUID::get_singleton()->has_id(save_id)) {
				if (save_path != ResourceUID::get_singleton()->get_id_path(save_id)) {
					// The user has specified a path which does not match the default UID.
					save_id = ResourceUID::get_singleton()->create_id_for_path(save_path);
				}
			}
			in_settings[in_path_key] = ResourceUID::get_singleton()->id_to_text(save_id);
			ResourceUID::get_singleton()->add_id(save_id, save_path);
		}
		in_settings[in_fallback_path_key] = save_path;
	}
	return OK;
}

Error ResourceImporterScene::_check_resource_save_paths(ResourceUID::ID in_source_id, const String &in_hash_suffix, const Dictionary &in_data_arg) {
	for (const KeyValue<Variant, Variant> &kv : in_data_arg) {
		Dictionary settings = kv.value;

		if (bool(settings.get("save_to_file/enabled", false)) && settings.has("save_to_file/path")) {
			String to_hash = kv.key.operator String() + in_hash_suffix;
			Error ret = convert_path_to_uid(in_source_id, to_hash, settings, "save_to_file/path", "save_to_file/fallback_path");
			RETURN_VALUE_IF_MSG(ret != OK, ret, vformat("Resource save path %s not valid. Ensure parent directory has been created.", settings.has("save_to_file/path")));
		}

		if (settings.has("slices/amount")) {
			int slice_count = settings["slices/amount"];
			for (int si = 0; si < slice_count; si++) {
				if (bool(settings.get("slice_" + itos(si + 1) + "/save_to_file/enabled", false)) &&
						settings.has("slice_" + itos(si + 1) + "/save_to_file/path")) {
					String to_hash = kv.key.operator String() + in_hash_suffix + itos(si + 1);
					Error ret = convert_path_to_uid(in_source_id, to_hash, settings,
							"slice_" + itos(si + 1) + "/save_to_file/path",
							"slice_" + itos(si + 1) + "/save_to_file/fallback_path");
					RETURN_VALUE_IF_MSG(ret != OK, ret, vformat("Slice save path %s not valid. Ensure parent directory has been created.", settings.has("save_to_file/path")));
				}
			}
		}
	}

	return OK;
}

Error ResourceImporterScene::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	const String &src_path = in_source_file;

	Ref<EditorSceneFormatImporter> importer;
	String ext = src_path.get_extension().to_lower();

	EditorProgress progress("import", TTR("Import Scene"), 104);
	progress.step(TTR("Importing Scene..."), 0);

	for (Ref<EditorSceneFormatImporter> importer_elem : scene_importers) {
		List<String> extensions;
		importer_elem->get_extensions(&extensions);

		for (const String &F : extensions) {
			if (F.to_lower() == ext) {
				importer = importer_elem;
				break;
			}
		}

		if (importer.is_valid()) {
			break;
		}
	}

	RETURN_VALUE_IF(importer.is_null(), ERR_FILE_UNRECOGNIZED);
	RETURN_VALUE_IF(in_options.is_empty(), ERR_BUG);

	int import_flags = 0;

	if (_scene_import_type == "AnimationLibrary") {
		import_flags |= EditorSceneFormatImporter::IMPORT_ANIMATION;
		import_flags |= EditorSceneFormatImporter::IMPORT_DISCARD_MESHES_AND_MATERIALS;
	} else if (bool(in_options["animation/import"])) {
		import_flags |= EditorSceneFormatImporter::IMPORT_ANIMATION;
	}

	if (bool(in_options["skins/use_named_skins"])) {
		import_flags |= EditorSceneFormatImporter::IMPORT_USE_NAMED_SKIN_BINDS;
	}

	bool ensure_tangents = in_options["meshes/ensure_tangents"];
	if (ensure_tangents) {
		import_flags |= EditorSceneFormatImporter::IMPORT_GENERATE_TANGENT_ARRAYS;
	}

	bool force_disable_compression = in_options["meshes/force_disable_compression"];
	if (force_disable_compression) {
		import_flags |= EditorSceneFormatImporter::IMPORT_FORCE_DISABLE_MESH_COMPRESSION;
	}

	Dictionary subresources = in_options["_subresources"];

	Error err = OK;

	// Check whether any of the meshes or animations have nonexistent save paths
	// and if they do, fail the import immediately.
	if (subresources.has("meshes")) {
		err = _check_resource_save_paths(in_source_id, "m", subresources["meshes"]);
		if (err != OK) {
			return err;
		}
	}

	if (subresources.has("animations")) {
		err = _check_resource_save_paths(in_source_id, "a", subresources["animations"]);
		if (err != OK) {
			return err;
		}
	}

	List<String> missing_deps; // for now, not much will be done with this
	Entity *scene = importer->import_scene(src_path, import_flags, in_options, &missing_deps, &err);
	if (!scene || err != OK) {
		return err;
	}

	bool apply_root = true;
	if (in_options.has("nodes/apply_root_scale")) {
		apply_root = in_options["nodes/apply_root_scale"];
		if (_scene_import_type == "ArrayMesh" || _scene_import_type == "MeshLibrary") {
			apply_root = true;
		}
	}
	real_t root_scale = 1;
	if (in_options.has("nodes/root_scale")) {
		root_scale = in_options["nodes/root_scale"];
	}
	if (Object::cast_to<Entity3D>(scene)) {
		Entity3D *scene_3d = Object::cast_to<Entity3D>(scene);
		Vector3 scale = Vector3(root_scale, root_scale, root_scale);
		if (apply_root) {
			_apply_permanent_scale_to_descendants(scene, scale);
		} else {
			scene_3d->scale(scale);
		}
	}

	_pre_fix_global(scene, in_options);

	HashSet<Ref<ImporterMesh>> scanned_meshes;
	HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> collision_map;
	Pair<PackedVector3Array, PackedInt32Array> occluder_arrays;
	List<Pair<EntityPath, Entity *>> node_renames;

	_pre_fix_node(scene, scene, collision_map, &occluder_arrays, node_renames, in_options);

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		post_importer_plugins.write[i]->pre_process(scene, in_options);
	}

	// data in _subresources may be modified by pre_process(), so wait until now to check.
	Dictionary node_data;
	if (subresources.has("nodes")) {
		node_data = subresources["nodes"];
	}

	Dictionary material_data;
	if (subresources.has("materials")) {
		material_data = subresources["materials"];
	}

	Dictionary animation_data;
	if (subresources.has("animations")) {
		animation_data = subresources["animations"];
	}

	Dictionary mesh_data;
	if (subresources.has("meshes")) {
		mesh_data = subresources["meshes"];
	}

	float fps = 30;
	if (in_options.has(CACHED_NAME("animation/fps"))) {
		fps = (float)in_options[CACHED_NAME("animation/fps")];
	}
	bool remove_immutable_tracks = in_options.has("animation/remove_immutable_tracks") ? (bool)in_options["animation/remove_immutable_tracks"] : true;
	_pre_fix_animations(scene, scene, node_data, animation_data, fps);
	_post_fix_node(scene, scene, collision_map, occluder_arrays, scanned_meshes, node_data, material_data, animation_data, fps, apply_root ? root_scale : 1.0, in_source_file, in_options);
	_post_fix_animations(scene, scene, node_data, animation_data, fps, remove_immutable_tracks);

	String root_type = in_options["nodes/root_type"];
	Ref<Script> root_script = in_options["nodes/root_script"];
	scene = _replace_node_with_type_and_script(scene, root_type, root_script);

	String root_name = in_options["nodes/root_name"];
	if (!root_name.is_empty() && root_name != "Scene Root") {
		// TODO: Remove `&& root_name != "Scene Root"` for Orblit 5.0.
		// For backwards compatibility with existing .import files,
		// treat "Scene Root" as having no root name override.
		scene->set_name(root_name);
	} else if (String(scene->get_name()).is_empty()) {
		scene->set_name(in_save_path.get_file().get_basename());
	}

	if (!occluder_arrays.first.is_empty() && !occluder_arrays.second.is_empty()) {
		Ref<ArrayOccluder3D> occ = heap_new(ArrayOccluder3D);
		occ->set_arrays(occluder_arrays.first, occluder_arrays.second);
		OccluderInstance3D *occluder_instance = heap_new(OccluderInstance3D);
		occluder_instance->set_occluder(occ);
		scene->add_child(occluder_instance, true);
		occluder_instance->set_owner(scene);
	}

	bool gen_lods = bool(in_options["meshes/generate_lods"]);
	bool create_shadow_meshes = bool(in_options["meshes/create_shadow_meshes"]);
	int light_bake_mode = in_options["meshes/light_baking"];
	float texel_size = in_options["meshes/lightmap_texel_size"];
	float lightmap_texel_size = MAX(0.001, texel_size);

	Vector<uint8_t> src_lightmap_cache;

	{
		src_lightmap_cache = FileAccess::get_file_as_bytes(in_source_file + ".unwrap_cache", &err);
		if (err != OK) {
			src_lightmap_cache.clear();
		}
	}

	MeshGenerateOptions mesh_options;
	mesh_options.mesh_data = mesh_data;
	mesh_options.src_lightmap_cache = src_lightmap_cache;
	mesh_options.light_bake_mode = LightBakeMode(light_bake_mode);
	mesh_options.lightmap_texel_size = lightmap_texel_size;
	mesh_options.generate_lods = gen_lods;
	mesh_options.create_shadow_meshes = create_shadow_meshes;

	MeshJobs mesh_jobs;
	_collect_mesh_jobs(scene, mesh_options, mesh_jobs);
	process_mesh_jobs(mesh_jobs.list);
	_save_meshes(mesh_jobs.list);
	scene = _generate_meshes(scene, LightBakeMode(light_bake_mode));
	const Vector<Vector<uint8_t>> &mesh_lightmap_caches = mesh_jobs.lightmap_caches;

	if (mesh_lightmap_caches.size()) {
		Ref<FileAccess> f = FileAccess::open(in_source_file + ".unwrap_cache", FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_32(mesh_lightmap_caches.size());
			for (int i = 0; i < mesh_lightmap_caches.size(); i++) {
				f->store_buffer(mesh_lightmap_caches[i].ptr(), mesh_lightmap_caches[i].size());
			}
		}
	}
	err = OK;

	progress.step(TTR("Running Custom Script..."), 2);

	String post_import_script_path = in_options["import_script/path"];

	Ref<EditorScenePostImport> post_import_script;

	if (!post_import_script_path.is_empty()) {
		if (post_import_script_path.is_relative_path()) {
			post_import_script_path = in_source_file.get_base_dir().path_join(post_import_script_path);
		}
		Ref<Script> scr = ResourceLoader::load(post_import_script_path);
		if (scr.is_null()) {
			EditorNode::add_io_error(TTR("Couldn't load post-import script:") + " " + post_import_script_path);
		} else if (scr->get_instance_base_type() != "EditorScenePostImport") {
			EditorNode::add_io_error(TTR("Script is not a subtype of EditorScenePostImport:") + " " + post_import_script_path);
		} else {
			post_import_script.instantiate();
			post_import_script->set_script(scr);
			if (!post_import_script->get_script_instance()) {
				EditorNode::add_io_error(TTR("Invalid/broken script for post-import (check console):") + " " + post_import_script_path);
				post_import_script.unref();
				return ERR_CANT_CREATE;
			}
		}
	}

	// Apply RESET animation before serializing.
	if (_scene_import_type == "Prefab") {
		int scene_child_count = scene->get_child_count();
		for (int i = 0; i < scene_child_count; i++) {
			AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(scene->get_child(i));
			if (ap) {
				if (ap->can_apply_reset()) {
					ap->apply_reset();
				}
			}
		}
	}

	if (post_import_script.is_valid()) {
		post_import_script->init(in_source_file);
		scene = post_import_script->post_import(scene);
		if (!scene) {
			EditorNode::add_io_error(
					TTR("Error running post-import script:") + " " + post_import_script_path + "\n" +
					TTR("Did you return a Node-derived object in the `_post_import()` method?"));
			return err;
		}
	}

	for (int i = 0; i < post_importer_plugins.size(); i++) {
		post_importer_plugins.write[i]->post_process(scene, in_options);
	}

	progress.step(TTR("Saving..."), 104);

	int flags = 0;
	if (EditorSettings::get_singleton() && GET_EDITOR_SETTING("filesystem/on_save/compress_binary_resources")) {
		flags |= ResourceSaver::FLAG_COMPRESS;
	}

	if (_scene_import_type == "AnimationLibrary") {
		Ref<AnimationLibrary> library;
		for (int i = 0; i < scene->get_child_count(); i++) {
			AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(scene->get_child(i));
			if (ap) {
				LocalVector<StringName> libs;
				ap->get_animation_library_list(&libs);
				if (libs.size()) {
					library = ap->get_animation_library(libs[0]);
					break;
				}
			}
		}

		if (library.is_null()) {
			library.instantiate(); // Will be empty
		}

		print_verbose("Saving animation to: " + in_save_path + ".oresb");
		err = ResourceSaver::save(library, in_save_path + ".oresb", flags); //do not take over, let the changed files reload themselves
		RETURN_VALUE_IF_MSG(err != OK, err, "Cannot save animation to file '" + in_save_path + ".oresb'.");
	} else if (_scene_import_type == "Prefab") {
		Ref<Prefab> packer = heap_new(Prefab);
		packer->pack(scene);
		print_verbose("Saving scene to: " + in_save_path + ".oscnb");
		err = ResourceSaver::save(packer, in_save_path + ".oscnb", flags); //do not take over, let the changed files reload themselves
		RETURN_VALUE_IF_MSG(err != OK, err, "Cannot save scene to file '" + in_save_path + ".oscnb'.");
		EditorInterface::get_singleton()->make_scene_preview(in_source_file, scene, 1024);
	} else if (_scene_import_type == "ArrayMesh") {
		_save_scene_as_single_mesh(in_source_file, in_save_path, scene, in_options, flags);
	} else if (_scene_import_type == "MeshLibrary") {
		_save_scene_as_mesh_library(in_source_file, in_save_path, scene, in_options, flags);
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_UNRECOGNIZED, "Unknown scene import type: " + _scene_import_type);
	}

	heap_delete(scene);

	//this is not the time to reimport, wait until import process is done, import file is saved, etc.
	//EditorNode::get_singleton()->reload_scene(in_source_file);

	return OK;
}

Vector<Ref<EditorSceneFormatImporter>> ResourceImporterScene::scene_importers;
Vector<Ref<EditorScenePostImportPlugin>> ResourceImporterScene::post_importer_plugins;

bool ResourceImporterScene::has_advanced_options() const {
	return true;
}

void ResourceImporterScene::show_advanced_options(const String &in_path) {
	SceneImportSettingsDialog::get_singleton()->open_settings(in_path, _scene_import_type);
}

ResourceImporterScene::ResourceImporterScene(const String &in_scene_import_type) {
	_scene_import_type = in_scene_import_type;
}

void ResourceImporterScene::add_scene_importer(Ref<EditorSceneFormatImporter> in_importer, bool in_first_priority) {
	RETURN_IF(in_importer.is_null());
	if (in_first_priority) {
		scene_importers.insert(0, in_importer);
	} else {
		scene_importers.push_back(in_importer);
	}
}

void ResourceImporterScene::remove_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin) {
	post_importer_plugins.erase(in_plugin);
}

void ResourceImporterScene::add_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin, bool in_first_priority) {
	RETURN_IF(in_plugin.is_null());
	if (in_first_priority) {
		post_importer_plugins.insert(0, in_plugin);
	} else {
		post_importer_plugins.push_back(in_plugin);
	}
}

void ResourceImporterScene::remove_scene_importer(Ref<EditorSceneFormatImporter> in_importer) {
	scene_importers.erase(in_importer);
}

void ResourceImporterScene::clean_up_importer_plugins() {
	scene_importers.clear();
	post_importer_plugins.clear();
}

void ResourceImporterScene::get_scene_importer_extensions(List<String> *in_extensions) {
	for (Ref<EditorSceneFormatImporter> importer_elem : scene_importers) {
		importer_elem->get_extensions(in_extensions);
	}
}

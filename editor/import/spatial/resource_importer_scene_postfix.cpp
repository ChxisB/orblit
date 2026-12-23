/**************************************************************************/
/*  resource_importer_scene_postfix.cpp                                   */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/physics_material.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/spatial/occluder_instance_spatial.h"
#include "scene/spatial/physics/area_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

using SceneImportRules::NavMeshMode;
using SceneImportRules::OccluderMode;
using SceneImportRules::PhysicsMode;

ResourceImporterScene::InternalImportCategory post_category_of(const Entity *in_node) {
	if (Object::cast_to<ImporterMeshInstance3D>(in_node)) {
		return ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE;
	}
	if (Object::cast_to<AnimationPlayer>(in_node)) {
		return ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE;
	}
	if (Object::cast_to<Skeleton3D>(in_node)) {
		return ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE;
	}
	return ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_NODE;
}

void post_delete_node(Entity *in_node) {
	in_node->set_owner(nullptr);
	heap_delete(in_node);
}

// The scene root is the only node that keeps its place when the node is not imported.
bool post_is_skipped(const Dictionary &in_stored, bool in_is_root) {
	return !in_is_root && in_stored.has("import/skip_import") && bool(in_stored["import/skip_import"]);
}

// The settings come by value because the handle is shared and a missing key reads as null.
template <typename B>
void post_set_material(B *in_body, Dictionary in_settings) {
	const Ref<PhysicsMaterial> &material = in_settings["physics/physics_material_override"];
	if (material.is_valid()) {
		in_body->set_physics_material_override(material);
	}
}

// The collider sits where the mesh sat, moved by the offset of the shape options and the root scale.
void post_place_collider(Entity3D *in_body, const Transform3D &in_mesh_transform, const Dictionary &in_settings, float in_scale) {
	in_body->set_transform(in_mesh_transform * ResourceImporterScene::get_collision_shapes_transform(in_settings));
	in_body->set_position(in_scale * in_body->get_position());
}

template <typename F>
void post_if_has(const Dictionary &in_settings, const char *in_key, const F &in_apply) {
	if (in_settings.has(in_key)) {
		in_apply(in_settings[in_key]);
	}
}

// A plugin may have freed the node, and then the plugins that follow have nothing to work on.
bool post_is_alive(ObjectID in_id) {
	return ObjectRegistry::get_instance(in_id) != nullptr;
}

void post_copy_stored_properties(Object *in_from, Object *in_to) {
	List<PropertyInfo> properties;
	in_from->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.usage & PROPERTY_USAGE_STORAGE) {
			in_to->set(property.name, in_from->get(property.name));
		}
	}
}

// A global class is picked by the path of its script, so the class name comes from the script.
String post_global_class_name(const String &in_type) {
	if (!ResourceLoader::exists(in_type)) {
		return in_type;
	}
	const Ref<Script> type_script = ResourceLoader::load(in_type);
	if (type_script.is_valid() && !type_script->get_global_name().is_empty()) {
		return type_script->get_global_name();
	}
	return in_type;
}

// The node type has to support the script, or it gives way to a type that does.
String post_type_for_script(const String &in_type, const Ref<Script> &in_script) {
	const String base = in_script->get_instance_base_type();
	if (!ClassRegistry::is_parent_class(base, "Entity")) {
		return in_type;
	}
	if (in_type.is_empty() || !ClassRegistry::is_parent_class(in_type, base)) {
		return base;
	}
	return in_type;
}

// A script class stands for the engine class below it, and brings its script along.
String post_engine_type(String in_type, Ref<Script> &io_script) {
	if (in_type.is_empty() || !ScriptSystem::is_global_class(in_type)) {
		return in_type;
	}
	if (io_script.is_null()) {
		io_script = ResourceLoader::load(ScriptSystem::get_global_class_path(in_type));
	}
	in_type = ScriptSystem::get_global_class_base(in_type);
	while (!in_type.is_empty() && ScriptSystem::is_global_class(in_type)) {
		in_type = ScriptSystem::get_global_class_base(in_type);
	}
	return in_type;
}

} //namespace

void ResourceImporterScene::_run_node_plugins(InternalImportCategory in_category, Entity *in_node_arg, const PostFixState &in_state, const Dictionary &in_settings) {
	const ObjectID node_id = in_node_arg->get_instance_id();
	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->internal_process(EditorScenePostImportPlugin::InternalImportCategory(in_category), in_state.root, in_node_arg, Ref<Resource>(), in_settings);
		if (!post_is_alive(node_id)) {
			break;
		}
	}
}

Ref<Animation> ResourceImporterScene::_find_rest_pose(Entity *in_root, const Dictionary &in_settings) {
	const int source = in_settings.get("rest_pose/load_pose", 0);
	String selected = in_settings.get("rest_pose/selected_animation", String());
	Ref<Animation> pose;
	if (source == 1) {
		const TypedArray<Entity> players = in_root->find_children("*", "AnimationPlayer", true, false);
		for (int i = 0; i < players.size() && pose.is_null(); i++) {
			const AnimationPlayer *player = Object::cast_to<AnimationPlayer>(players[i]);
			if (player == nullptr) {
				continue;
			}
			LocalVector<StringName> names;
			player->get_animation_list(&names);
			if (names.size() == 1) {
				selected = names[0];
			}
			pose = player->get_animation(selected);
		}
	} else if (source == 2) {
		Object *external = in_settings.get("rest_pose/external_animation_library", Variant());
		pose = external;
		const Ref<AnimationLibrary> library(external);
		if (pose.is_null() && library.is_valid()) {
			LocalVector<StringName> names;
			library->get_animation_list(&names);
			if (names.size() == 1) {
				selected = String(names[0]);
			}
			pose = library->get_animation(selected);
		}
	}
	return pose;
}

void ResourceImporterScene::_load_rest_pose(Skeleton3D *in_skeleton, Entity *in_root, const Dictionary &in_settings) {
	if (int(in_settings.get("rest_pose/load_pose", 0)) == 0) {
		return;
	}
	const Ref<Animation> pose = _find_rest_pose(in_root, in_settings);
	if (pose.is_null()) {
		return;
	}

	const double timestamp = double(in_settings.get("rest_pose/selected_timestamp", 0.0));
	for (int track = 0; track < pose->get_track_count(); track++) {
		const EntityPath path = pose->track_get_path(track);
		// Unique node names are common in retargeted animations, and those are left out.
		if (String(path.get_concatenated_names()).begins_with("%")) {
			continue;
		}
		const StringName bone_name = path.get_concatenated_subnames();
		const int bone = bone_name == StringName() ? -1 : in_skeleton->find_bone(bone_name);
		if (bone == -1) {
			continue;
		}
		const Transform3D rest = in_skeleton->get_bone_rest(bone);
		if (pose->track_get_type(track) == Animation::TYPE_POSITION_3D) {
			in_skeleton->set_bone_rest(bone, Transform3D(rest.basis, pose->position_track_interpolate(track, timestamp)));
		} else if (pose->track_get_type(track) == Animation::TYPE_ROTATION_3D) {
			const Quaternion rotation = pose->rotation_track_interpolate(track, timestamp);
			in_skeleton->set_bone_rest(bone, Transform3D(Basis(rotation).scaled(rest.basis.get_scale()), rest.origin));
		}
	}
}

void ResourceImporterScene::_run_category_plugins(Entity *in_node_arg, const PostFixState &in_state, const Dictionary &in_settings) {
	_run_node_plugins(INTERNAL_IMPORT_CATEGORY_NODE, in_node_arg, in_state, in_settings);
	if (Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		_run_node_plugins(INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE, in_node_arg, in_state, in_settings);
	}
	if (Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg)) {
		_load_rest_pose(skeleton, in_state.root, in_settings);
		_run_node_plugins(INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE, in_node_arg, in_state, in_settings);
	}
}

void ResourceImporterScene::_extract_material(MaterialSlot &io_slot, const PostFixState &in_state) {
	const HashMap<StringName, Variant> &options = *in_state.options;
	String folder = in_state.source_file.get_base_dir();
	if (options.has("materials/extract_path") && !String(options["materials/extract_path"]).is_empty()) {
		folder = options["materials/extract_path"];
	}

	if (io_slot.file_path.is_empty()) {
		// With no path chosen yet, the file is named after the material, in the chosen format.
		const int format = options.has("materials/extract_format") ? (int)options["materials/extract_format"] : 0;
		io_slot.file_path = folder.path_join(io_slot.id.validate_filename() + material_extension[format]);
		io_slot.data["use_external/enabled"] = true;
		io_slot.data["use_external/path"] = ResourceUID::path_to_uid(io_slot.file_path);
		io_slot.data["use_external/fallback_path"] = io_slot.file_path;
	}
	const bool overwrite = int(options["materials/extract"]) == 2;
	if (!FileAccess::exists(io_slot.file_path) || overwrite) {
		ResourceSaver::save(io_slot.material, io_slot.file_path);
	}

	const Ref<Material> saved = ResourceLoader::load(io_slot.file_path, "", ResourceFormatLoader::CACHE_MODE_REPLACE);
	if (saved.is_valid()) {
		io_slot.mesh->set_surface_material(io_slot.surface, saved);
	}
}

void ResourceImporterScene::_link_external_material(MaterialSlot &io_slot) {
	Dictionary &data = io_slot.data;
	const bool linked = data.has("use_external/enabled") && bool(data["use_external/enabled"]) && data.has("use_external/path");
	if (!linked) {
		return;
	}

	String path = data["use_external/path"];
	Ref<Material> external = ResourceLoader::load(path);
	if (external.is_null() && data.has("use_external/fallback_path")) {
		const String fallback = data["use_external/fallback_path"];
		if (!fallback.is_empty()) {
			external = ResourceLoader::load(fallback);
			path = external.is_valid() ? fallback : path;
		}
	}
	if (external.is_null()) {
		return;
	}

	io_slot.mesh->set_surface_material(io_slot.surface, external);
	if (!path.begins_with("uid://")) {
		const ResourceUID::ID id = ResourceLoader::get_resource_uid(path);
		if (id != ResourceUID::INVALID_ID) {
			data["use_external/path"] = ResourceUID::get_singleton()->id_to_text(id);
		}
	}
	data["use_external/fallback_path"] = external->get_path();
}

// The path that an earlier import wrote down for the material, or an empty one.
bool ResourceImporterScene::_read_material_path(MaterialSlot &io_slot) {
	if (!io_slot.data.has("use_external/enabled")) {
		return true;
	}
	// A material that is set to stay inside the file is left alone.
	if (!bool(io_slot.data["use_external/enabled"])) {
		return false;
	}
	if (io_slot.data.has("use_external/fallback_path")) {
		io_slot.file_path = io_slot.data["use_external/fallback_path"];
	} else if (io_slot.data.has("use_external/path")) {
		io_slot.file_path = io_slot.data["use_external/path"];
		if (io_slot.file_path.begins_with("uid://")) {
			io_slot.file_path = ResourceUID::get_singleton()->uid_to_path(io_slot.file_path);
		}
	}
	return true;
}

void ResourceImporterScene::_scan_mesh_materials(ImporterMeshInstance3D *in_mesh_node, PostFixState &io_state) {
	const Ref<ImporterMesh> mesh = in_mesh_node->get_mesh();
	const bool extracts = io_state.options->has("materials/extract") && int((*io_state.options)["materials/extract"]) != 0;

	for (int surface = 0; surface < mesh->get_surface_count(); surface++) {
		MaterialSlot slot;
		slot.mesh = mesh;
		slot.surface = surface;
		slot.material = mesh->get_surface_material(surface);
		if (slot.material.is_null()) {
			continue;
		}
		slot.id = slot.material->get_meta("import_id", slot.material->get_name());
		if (slot.id.is_empty()) {
			continue;
		}

		// The Advanced Import Settings fill these in. They stay empty when only the Import dock was used.
		if (io_state.material_data.has(slot.id)) {
			slot.data = io_state.material_data[slot.id];
		}
		if (!_read_material_path(slot)) {
			continue;
		}

		_fill_missing_defaults(slot.data, INTERNAL_IMPORT_CATEGORY_MATERIAL);
		for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
			plugin->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MATERIAL, io_state.root, in_mesh_node, slot.material, slot.data);
		}
		if (extracts) {
			_extract_material(slot, io_state);
		}
		_link_external_material(slot);
	}
}

Entity *ResourceImporterScene::_attach_static_collider(Entity *in_node_arg, Dictionary in_settings, float in_scale) {
	StaticBody3D *body = heap_new(StaticBody3D);
	in_node_arg->add_child(body, true);
	body->set_owner(in_node_arg->get_owner());
	body->set_transform(get_collision_shapes_transform(in_settings));
	body->set_position(in_scale * body->get_position());
	post_set_material(body, in_settings);
	return body;
}

Entity *ResourceImporterScene::_swap_in_rigid_body(Entity *&io_node, Dictionary in_settings, float in_scale) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(io_node);
	// The skin of the mesh points at its skeleton by a path, which changes when the mesh moves under the body.
	Skeleton3D *skeleton = nullptr;
	if (!mesh_node->get_skeleton_path().is_empty()) {
		skeleton = Object::cast_to<Skeleton3D>(mesh_node->get_entity_or_null(mesh_node->get_skeleton_path()));
	}

	RigidBody3D *body = heap_new(RigidBody3D);
	body->set_name(io_node->get_name());
	_copy_meta(io_node, body);
	io_node->replace_by(body);
	post_place_collider(body, mesh_node->get_transform(), in_settings, in_scale);
	io_node = body;
	mesh_node->set_transform(Transform3D());
	body->add_child(mesh_node, true);
	mesh_node->set_owner(body->get_owner());
	post_set_material(body, in_settings);
	if (skeleton) {
		mesh_node->set_skeleton_path(mesh_node->get_path_to(skeleton));
	}
	return body;
}

Entity *ResourceImporterScene::_swap_in_area(Entity *&io_node, const Dictionary &in_settings, float in_scale) {
	const Transform3D mesh_transform = Object::cast_to<ImporterMeshInstance3D>(io_node)->get_transform();
	Area3D *area = heap_new(Area3D);
	post_place_collider(area, mesh_transform, in_settings, in_scale);
	area->set_name(io_node->get_name());
	_copy_meta(io_node, area);
	io_node->replace_by(area);
	post_delete_node(io_node);
	io_node = area;
	return area;
}

Entity *ResourceImporterScene::_generate_physics(Entity *in_node_arg, Dictionary in_settings, PostFixState &io_state) {
	const Ref<ImporterMesh> mesh = Object::cast_to<ImporterMeshInstance3D>(in_node_arg)->get_mesh();
	if (!in_settings.has("generate/physics")) {
		return in_node_arg;
	}

	const int body_type = in_settings.has("physics/body_type") ? in_settings["physics/body_type"].operator int() : 0;
	const PhysicsMode mode = SceneImportRules::get_physics_mode(in_settings["generate/physics"], in_settings.has("physics/body_type") ? &body_type : nullptr);
	if (mode == PhysicsMode::NONE) {
		return in_node_arg;
	}
	const Vector<Ref<Shape3D>> shapes = io_state.collision_map->has(mesh) ? (*io_state.collision_map)[mesh] : get_collision_shapes(mesh, in_settings, io_state.applied_root_scale);
	if (shapes.is_empty()) {
		return in_node_arg;
	}

	Entity *node = in_node_arg;
	Entity *holder = nullptr;
	switch (mode) {
		case PhysicsMode::RIGID_AND_MESH:
			holder = _swap_in_rigid_body(node, in_settings, io_state.applied_root_scale);
			break;
		case PhysicsMode::AREA_ONLY:
			holder = _swap_in_area(node, in_settings, io_state.applied_root_scale);
			break;
		default:
			holder = _attach_static_collider(node, in_settings, io_state.applied_root_scale);
			break;
	}

	CollisionObject3D *collider = Object::cast_to<CollisionObject3D>(holder);
	collider->set_collision_layer(in_settings["physics/layer"]);
	collider->set_collision_mask(in_settings["physics/mask"]);
	_add_shapes(collider, shapes);
	return node;
}

Entity *ResourceImporterScene::_generate_navmesh(Entity *in_node_arg, const Dictionary &in_settings) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (!mesh_node || mesh_node->get_mesh().is_null() || !in_settings.has("generate/navmesh")) {
		return in_node_arg;
	}
	const NavMeshMode mode = NavMeshMode(int(in_settings["generate/navmesh"]));
	if (mode == NavMeshMode::DISABLED) {
		return in_node_arg;
	}

	NavigationRegion3D *region = heap_new(NavigationRegion3D);
	region->set_navigation_mesh(mesh_node->get_mesh()->create_navigation_mesh());
	if (mode != NavMeshMode::NAVMESH_ONLY) {
		mesh_node->add_child(region, true);
		region->set_owner(mesh_node->get_owner());
		return in_node_arg;
	}

	region->set_transform(mesh_node->get_transform());
	_copy_meta(in_node_arg, region);
	in_node_arg->replace_by(region);
	post_delete_node(in_node_arg);
	return region;
}

Entity *ResourceImporterScene::_generate_occluder(Entity *in_node_arg, const Dictionary &in_settings, PostFixState &io_state) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (!mesh_node || mesh_node->get_mesh().is_null() || !in_settings.has("generate/occluder")) {
		return in_node_arg;
	}
	const OccluderMode mode = OccluderMode(int(in_settings["generate/occluder"]));
	if (mode == OccluderMode::DISABLED) {
		return in_node_arg;
	}

	const float simplification = in_settings.has("occluder/simplification_distance") ? float(in_settings["occluder/simplification_distance"]) : 0.0f;
	OccluderInstance3D::bake_single_node(mesh_node, simplification, io_state.occluder_arrays->first, io_state.occluder_arrays->second);
	if (mode != OccluderMode::OCCLUDER_ONLY) {
		return in_node_arg;
	}
	post_delete_node(in_node_arg);
	return nullptr;
}

void ResourceImporterScene::_apply_mesh_instance_settings(ImporterMeshInstance3D *in_node_arg, const Dictionary &in_settings) {
	ImporterMeshInstance3D &mesh = *in_node_arg;
	post_if_has(in_settings, "mesh_instance/layers", [&](const Variant &v) { mesh.set_layer_mask(v); });
	post_if_has(in_settings, "mesh_instance/visibility_range_begin", [&](const Variant &v) { mesh.set_visibility_range_begin(v); });
	post_if_has(in_settings, "mesh_instance/visibility_range_begin_margin", [&](const Variant &v) { mesh.set_visibility_range_begin_margin(v); });
	post_if_has(in_settings, "mesh_instance/visibility_range_end", [&](const Variant &v) { mesh.set_visibility_range_end(v); });
	post_if_has(in_settings, "mesh_instance/visibility_range_end_margin", [&](const Variant &v) { mesh.set_visibility_range_end_margin(v); });
	post_if_has(in_settings, "mesh_instance/visibility_range_fade_mode", [&](const Variant &v) { mesh.set_visibility_range_fade_mode((GeometryInstance3D::VisibilityRangeFadeMode)v.operator int()); });
	post_if_has(in_settings, "mesh_instance/cast_shadow", [&](const Variant &v) { mesh.set_cast_shadows_setting((GeometryInstance3D::ShadowCastingSetting)v.operator int()); });
}

Entity *ResourceImporterScene::_post_fix_mesh_node(Entity *in_node_arg, const Dictionary &in_settings, PostFixState &io_state) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (mesh_node && mesh_node->get_mesh().is_valid()) {
		const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
		if (!io_state.scanned_meshes.has(mesh)) {
			_scan_mesh_materials(mesh_node, io_state);
			io_state.scanned_meshes.insert(mesh);
		}
		in_node_arg = _generate_physics(in_node_arg, in_settings, io_state);
	}

	// Each step looks at the node again, as the one before may have replaced it.
	in_node_arg = _generate_navmesh(in_node_arg, in_settings);
	in_node_arg = _generate_occluder(in_node_arg, in_settings, io_state);
	if (ImporterMeshInstance3D *kept = Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		_apply_mesh_instance_settings(kept, in_settings);
	}
	return in_node_arg;
}

void ResourceImporterScene::_run_animation_plugins(AnimationPlayer *in_player, const Dictionary &in_settings, const PostFixState &in_state) {
	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE, in_state.root, in_player, Ref<Resource>(), in_settings);
	}
	if (post_importer_plugins.is_empty()) {
		return;
	}

	LocalVector<StringName> names;
	in_player->get_animation_list(&names);
	for (const StringName &name : names) {
		if (!in_state.animation_data.has(name)) {
			continue;
		}
		Dictionary clip_settings = in_state.animation_data[name];
		_fill_missing_defaults(clip_settings, INTERNAL_IMPORT_CATEGORY_ANIMATION);
		for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
			plugin->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION, in_state.root, in_player, in_player->get_animation(name), clip_settings);
		}
	}
}

Entity *ResourceImporterScene::_post_fix_node(Entity *in_node_arg, PostFixState &io_state) {
	// Children go first, as a child may be replaced or removed.
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (!_post_fix_node(in_node_arg->get_child(i), io_state)) {
			i--;
		}
	}

	Dictionary stored;
	const String import_id = _get_import_id(in_node_arg, io_state.root);
	if (io_state.node_data.has(import_id)) {
		stored = io_state.node_data[import_id];
	}
	if (post_is_skipped(stored, in_node_arg == io_state.root)) {
		post_delete_node(in_node_arg);
		return nullptr;
	}
	const Dictionary settings = _make_node_settings(stored, post_category_of(in_node_arg));

	_run_category_plugins(in_node_arg, io_state, settings);
	in_node_arg = _post_fix_mesh_node(in_node_arg, settings, io_state);
	if (AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node_arg)) {
		_run_animation_plugins(player, settings, io_state);
	}
	if (!in_node_arg) {
		return nullptr;
	}

	const String node_type = settings.get("node/node_type", "");
	const Ref<Script> node_script = settings.get("node/script", Ref<Script>());
	return _replace_node_with_type_and_script(in_node_arg, node_type, node_script);
}

Entity *ResourceImporterScene::_replace_node_with_type_and_script(Entity *in_node_arg, String in_node_type, Ref<Script> in_script) {
	in_node_type = post_global_class_name(in_node_type);
	if (in_script.is_valid()) {
		in_node_type = post_type_for_script(in_node_type, in_script);
	}
	in_node_type = post_engine_type(in_node_type, in_script);

	if (!in_node_type.is_empty() && in_node_arg->get_class_name() != in_node_type) {
		// The type that was asked for is not the one the importer made, so the node is made again.
		Entity *replacement = Object::cast_to<Entity>(ClassRegistry::instantiate(in_node_type));
		if (replacement) {
			post_copy_stored_properties(in_node_arg, replacement);
			replacement->set_name(in_node_arg->get_name());
			_copy_meta(in_node_arg, replacement);
			in_node_arg->replace_by(replacement);
			post_delete_node(in_node_arg);
			in_node_arg = replacement;
		}
	}
	if (in_script.is_valid()) {
		in_node_arg->set_script(Variant(in_script));
	}
	return in_node_arg;
}

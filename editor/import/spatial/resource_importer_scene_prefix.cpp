/**************************************************************************/
/*  resource_importer_scene_prefix.cpp                                    */

#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/spatial/separation_ray_shape_spatial.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/resources/spatial/world_boundary_shape_spatial.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/spatial/occluder_instance_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/physics/vehicle_body_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

using SceneImportRules::get_node_role;
using SceneImportRules::has_name_hint;
using SceneImportRules::NodeRole;
using SceneImportRules::strip_name_hint;

bool prefix_option_on(const HashMap<StringName, Variant> &in_options, const StringName &in_key) {
	return !in_options.has(in_key) || bool(in_options[in_key]);
}

void prefix_delete_node(Entity *in_node) {
	in_node->set_owner(nullptr);
	heap_delete(in_node);
}

// Swaps a node for another one that takes its place, name, transform and meta values aside.
void prefix_replace(Entity *in_old, Entity *in_new) {
	in_old->replace_by(in_new);
	in_old->set_owner(nullptr);
	heap_delete(in_old);
}

Ref<Animation> prefix_get_reset_animation(Entity *in_scene) {
	TypedArray<Entity> players = in_scene->find_children("*", "AnimationPlayer");
	if (players.is_empty()) {
		AnimationPlayer *created = heap_new(AnimationPlayer);
		created->set_name("AnimationPlayer");
		in_scene->add_child(created);
		created->set_owner(in_scene);
		players.append(created);
	}
	for (int i = 0; i < players.size(); i++) {
		const AnimationPlayer *player = Object::cast_to<AnimationPlayer>(players[i]);
		if (player->has_animation(SCENE_NAME(RESET))) {
			return player->get_animation(SCENE_NAME(RESET));
		}
	}

	AnimationPlayer *first = Object::cast_to<AnimationPlayer>(players[0]);
	Ref<AnimationLibrary> library;
	if (first->has_animation_library(StringName())) {
		library = first->get_animation_library(StringName());
	} else {
		library.instantiate();
		first->add_animation_library(StringName(), library);
	}
	Ref<Animation> reset;
	reset.instantiate();
	library->add_animation(SCENE_NAME(RESET), reset);
	return reset;
}

void prefix_add_rest_key(const Ref<Animation> &in_reset, Animation::TrackType in_type, const EntityPath &in_path, const Variant &in_rest) {
	const int track = in_reset->add_track(in_type);
	in_reset->track_set_path(track, in_path);
	if (in_type == Animation::TYPE_POSITION_3D) {
		in_reset->position_track_insert_key(track, 0.0, in_rest);
	} else {
		in_reset->rotation_track_insert_key(track, 0.0, in_rest);
	}
	in_reset->track_set_imported(track, true);
}

void prefix_add_rest_tracks(const Ref<Animation> &in_reset, Skeleton3D *in_skeleton, const EntityPath &in_skeleton_path) {
	HashSet<EntityPath> positioned;
	HashSet<EntityPath> rotated;
	for (int track = 0; track < in_reset->get_track_count(); track++) {
		const Animation::TrackType type = in_reset->track_get_type(track);
		if (type == Animation::TYPE_POSITION_3D) {
			positioned.insert(in_reset->track_get_path(track));
		}
		if (type == Animation::TYPE_ROTATION_3D) {
			rotated.insert(in_reset->track_get_path(track));
		}
	}

	for (int bone = 0; bone < in_skeleton->get_bone_count(); bone++) {
		const EntityPath bone_path(in_skeleton_path.get_names(), Vector<StringName>{ in_skeleton->get_bone_name(bone) }, false);
		const Transform3D rest = in_skeleton->get_bone_rest(bone);
		if (!positioned.has(bone_path)) {
			prefix_add_rest_key(in_reset, Animation::TYPE_POSITION_3D, bone_path, rest.origin);
		}
		if (!rotated.has(bone_path)) {
			prefix_add_rest_key(in_reset, Animation::TYPE_ROTATION_3D, bone_path, rest.basis.get_rotation_quaternion());
		}
	}
}

void prefix_drop_noimp_tracks(const Ref<Animation> &in_animation) {
	for (int track = 0; track < in_animation->get_track_count(); track++) {
		const EntityPath path = in_animation->track_get_path(track);
		for (int part = 0; part < path.get_name_count(); part++) {
			if (has_name_hint(String(path.get_name(part)), "noimp")) {
				in_animation->remove_track(track);
				track--;
				break;
			}
		}
	}
}

// A node moved because of a hint, so the tracks that name it have to follow.
void prefix_follow_renames(const Ref<Animation> &in_animation, const Entity *in_player_root, const EntityPath &in_prefix, const List<Pair<EntityPath, Entity *>> &in_renames) {
	for (int track = 0; track < in_animation->get_track_count(); track++) {
		const EntityPath path = in_animation->track_get_path(track);
		// The tree is not running, so the absolute path without subnames is built by hand.
		Vector<StringName> names = in_prefix.get_names();
		names.append_array(path.get_names());
		EntityPath absolute(names, false);
		absolute.simplify();

		for (const Pair<EntityPath, Entity *> &renamed : in_renames) {
			if (renamed.first != absolute) {
				continue;
			}
			const EntityPath moved(in_player_root->get_path_to(renamed.second).get_names(), path.get_subnames(), false);
			print_verbose(vformat("Fix: Correcting node path in animation track: %s should be %s", path, moved));
			in_animation->track_set_path(track, moved);
			break;
		}
	}
}

// A clip named like "walk-loop" loops, and loses the hint from its name.
void prefix_apply_loop_hints(AnimationPlayer *in_player, const StringName &in_name, const Ref<Animation> &in_animation) {
	String shown = in_name;
	for (const char *hint : { "loop_mode", "loop", "cycle" }) {
		if (!has_name_hint(shown, hint)) {
			continue;
		}
		in_animation->set_loop_mode(Animation::LOOP_LINEAR);
		shown = strip_name_hint(shown, hint);
		const Ref<AnimationLibrary> library = in_player->get_animation_library(in_player->find_animation_library(in_animation));
		library->rename_animation(in_name, shown);
	}
}

// Fills an empty node of a modeling tool with the collision shape its draw type stands for.
void prefix_add_empty_shape(StaticBody3D *in_body, const String &in_draw_type) {
	CollisionShape3D *holder = heap_new(CollisionShape3D);
	if (in_draw_type == "CUBE") {
		Ref<BoxShape3D> box;
		box.instantiate();
		box->set_size(Vector3(2, 2, 2));
		holder->set_shape(box);
	} else if (in_draw_type == "SINGLE_ARROW") {
		Ref<SeparationRayShape3D> ray;
		ray.instantiate();
		ray->set_length(1);
		holder->set_shape(ray);
		in_body->rotate_x(Math::PI / 2);
	} else if (in_draw_type == "IMAGE") {
		Ref<WorldBoundaryShape3D> boundary;
		boundary.instantiate();
		holder->set_shape(boundary);
	} else {
		Ref<SphereShape3D> sphere;
		sphere.instantiate();
		sphere->set_radius(1);
		holder->set_shape(sphere);
	}
	in_body->add_child(holder, true);
	holder->set_owner(in_body->get_owner());
}

} //namespace

void ResourceImporterScene::_pre_fix_global(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) const {
	if (!in_options.has("animation/import_rest_as_RESET") || !bool(in_options["animation/import_rest_as_RESET"])) {
		return;
	}

	const Ref<Animation> reset = prefix_get_reset_animation(in_scene_arg);
	const TypedArray<Entity> skeletons = in_scene_arg->find_children("*", "Skeleton3D");
	for (int i = 0; i < skeletons.size(); i++) {
		Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(skeletons[i]);
		prefix_add_rest_tracks(reset, skeleton, in_scene_arg->get_path_to(skeleton));
	}
}

Vector<Ref<Shape3D>> ResourceImporterScene::_get_mesh_shapes(const Ref<ImporterMesh> &in_mesh, bool in_convex, bool in_remember, HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> &io_map) {
	if (io_map.has(in_mesh)) {
		return io_map[in_mesh];
	}
	Vector<Ref<Shape3D>> shapes;
	_append_mesh_shapes(in_mesh, shapes, in_convex);
	if (in_remember) {
		io_map[in_mesh] = shapes;
	}
	return shapes;
}

void ResourceImporterScene::_fix_material_hints(ImporterMeshInstance3D *in_mesh_node) {
	const Ref<ImporterMesh> mesh = in_mesh_node->get_mesh();
	if (mesh.is_null()) {
		return;
	}
	for (int i = 0; i < mesh->get_surface_count(); i++) {
		const Ref<BaseMaterial3D> material = mesh->get_surface_material(i);
		if (material.is_null()) {
			continue;
		}
		if (has_name_hint(material->get_name(), "alpha")) {
			material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
			material->set_name(strip_name_hint(material->get_name(), "alpha"));
		}
		if (has_name_hint(material->get_name(), "vcol")) {
			material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
			material->set_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
			material->set_name(strip_name_hint(material->get_name(), "vcol"));
		}
	}
}

void ResourceImporterScene::_fix_animation_hints(AnimationPlayer *in_player, const PreFixState &in_state) {
	// Tracks are relative to the root node of the player, which the paths below start from.
	Entity *player_root = in_player->get_entity(in_player->get_root_node());
	const EntityPath prefix = in_state.root->get_path_to(player_root);
	const bool any_renamed = in_state.renames->size() != 0;

	LocalVector<StringName> names;
	in_player->get_animation_list(&names);
	for (const StringName &name : names) {
		const Ref<Animation> animation = in_player->get_animation(name);
		CONTINUE_IF(animation.is_null());

		prefix_drop_noimp_tracks(animation);
		if (any_renamed) {
			prefix_follow_renames(animation, player_root, prefix, *in_state.renames);
		}
		prefix_apply_loop_hints(in_player, name, animation);
	}
}

Entity *ResourceImporterScene::_fix_occluder_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (!mesh_node || mesh_node->get_mesh().is_null()) {
		return in_node_arg;
	}

	if (io_state.occluder_arrays) {
		OccluderInstance3D::bake_single_node(mesh_node, 0.0f, io_state.occluder_arrays->first, io_state.occluder_arrays->second);
	}
	if (!has_name_hint(in_name, "occ")) {
		// An occluder-only node is just the source of the occluder.
		prefix_delete_node(in_node_arg);
		return nullptr;
	}

	const String shown = strip_name_hint(in_name, "occ");
	Entity *parent = mesh_node->get_parent();
	if (!shown.is_empty() && parent && !parent->has_entity(shown)) {
		mesh_node->set_name(shown);
	}
	return in_node_arg;
}

Entity *ResourceImporterScene::_fix_navmesh_node(Entity *in_node_arg, const String &in_name) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
	RETURN_VALUE_IF(mesh.is_null(), nullptr);

	NavigationRegion3D *region = heap_new(NavigationRegion3D);
	region->set_name(strip_name_hint(in_name, "navmesh"));
	region->set_navigation_mesh(mesh->create_navigation_mesh());
	region->set_transform(mesh_node->get_transform());
	_copy_meta(in_node_arg, region);
	prefix_replace(in_node_arg, region);
	return region;
}

Entity *ResourceImporterScene::_fix_collision_only_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state) {
	const bool concave = has_name_hint(in_name, "colonly");
	const String shown = strip_name_hint(in_name, concave ? "colonly" : "convcolonly");
	if (shown.is_empty()) {
		prefix_delete_node(in_node_arg);
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Skipped node `%s` because its name is empty after removing the suffix.", in_name));
	}

	const ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (mesh_node) {
		const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
		if (mesh.is_null()) {
			return in_node_arg;
		}
		const Vector<Ref<Shape3D>> shapes = _get_mesh_shapes(mesh, !concave, true, *io_state.collision_map);
		if (shapes.is_empty()) {
			return in_node_arg;
		}
		StaticBody3D *body = heap_new(StaticBody3D);
		body->set_transform(mesh_node->get_transform());
		body->set_name(shown);
		_copy_meta(in_node_arg, body);
		prefix_replace(in_node_arg, body);
		_add_shapes(body, shapes);
		return body;
	}

	if (!in_node_arg->has_meta("empty_draw_type")) {
		return in_node_arg;
	}
	const String draw_type = String(in_node_arg->get_meta("empty_draw_type"));
	StaticBody3D *body = heap_new(StaticBody3D);
	body->set_name(shown);
	body->set_transform(Object::cast_to<Entity3D>(in_node_arg)->get_transform());
	_copy_meta(in_node_arg, body);
	prefix_replace(in_node_arg, body);
	prefix_add_empty_shape(body, draw_type);
	return body;
}

Entity *ResourceImporterScene::_fix_rigid_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
	if (mesh.is_null()) {
		return in_node_arg;
	}
	// The shapes of a rigid body are not remembered, as the mesh may also be used as a static collider.
	const Vector<Ref<Shape3D>> shapes = _get_mesh_shapes(mesh, true, false, *io_state.collision_map);

	RigidBody3D *body = heap_new(RigidBody3D);
	const String shown = strip_name_hint(in_name, "rigid");
	body->set_name(shown);
	mesh_node->set_name(shown);
	_copy_meta(in_node_arg, body);
	in_node_arg->replace_by(body);
	body->set_transform(mesh_node->get_transform());
	mesh_node->set_transform(Transform3D());
	body->add_child(mesh_node, true);
	mesh_node->set_owner(body->get_owner());
	_add_shapes(body, shapes);
	return body;
}

void ResourceImporterScene::_fix_collision_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
	if (mesh.is_null()) {
		return;
	}

	const bool concave = has_name_hint(in_name, "col");
	const Vector<Ref<Shape3D>> shapes = _get_mesh_shapes(mesh, !concave, true, *io_state.collision_map);
	const String shown = strip_name_hint(in_name, concave ? "col" : "convcol");
	Entity *parent = mesh_node->get_parent();
	if (!shown.is_empty() && parent && !parent->has_entity(shown)) {
		mesh_node->set_name(shown);
	}

	if (!shapes.is_empty()) {
		StaticBody3D *body = heap_new(StaticBody3D);
		mesh_node->add_child(body, true);
		body->set_owner(mesh_node->get_owner());
		_add_shapes(body, shapes);
	}
}

Entity *ResourceImporterScene::_fix_vehicle_part(Entity *in_node_arg, Entity3D *in_part, const String &in_hint) {
	Entity *owner = in_node_arg->get_owner();
	Entity3D *source = Object::cast_to<Entity3D>(in_node_arg);
	const String shown = strip_name_hint(in_node_arg->get_name(), in_hint);

	in_part->set_name(shown);
	_copy_meta(in_node_arg, in_part);
	in_node_arg->replace_by(in_part);
	in_node_arg->set_name(shown);
	in_part->add_child(in_node_arg);
	in_part->set_owner(owner);
	in_node_arg->set_owner(owner);
	in_part->set_transform(source->get_transform());
	source->set_transform(Transform3D());
	return in_part;
}

// The mesh itself can carry the hint when the node name has none.
void ResourceImporterScene::_fix_mesh_data_hints(Entity *in_node_arg, PreFixState &io_state) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
	if (mesh.is_null()) {
		return;
	}

	Vector<Ref<Shape3D>> shapes;
	if (io_state.collision_map->has(mesh)) {
		shapes = (*io_state.collision_map)[mesh];
	} else {
		const String mesh_name = mesh->get_name();
		const bool concave = has_name_hint(mesh_name, "col");
		if (concave || has_name_hint(mesh_name, "convcol")) {
			_append_mesh_shapes(mesh, shapes, !concave);
			(*io_state.collision_map)[mesh] = shapes;
			mesh->set_name(strip_name_hint(mesh_name, concave ? "col" : "convcol"));
		} else if (has_name_hint(mesh_name, "occ")) {
			if (io_state.occluder_arrays) {
				OccluderInstance3D::bake_single_node(mesh_node, 0.0f, io_state.occluder_arrays->first, io_state.occluder_arrays->second);
			}
			mesh->set_name(strip_name_hint(mesh_name, "occ"));
		}
	}

	if (!shapes.is_empty()) {
		StaticBody3D *body = heap_new(StaticBody3D);
		in_node_arg->add_child(body, true);
		body->set_owner(in_node_arg->get_owner());
		_add_shapes(body, shapes);
	}
}

// The root keeps its type, whatever its name says, unless the name only marks mesh data or collision.
static bool prefix_root_keeps_type(bool in_is_root, NodeRole in_role) {
	const bool retypes = in_role == NodeRole::COLLISION || in_role == NodeRole::MESH_DATA || in_role == NodeRole::PLAIN;
	return in_is_root && !retypes;
}

Entity *ResourceImporterScene::_apply_node_role(Entity *in_node_arg, NodeRole in_role, const String &in_name, PreFixState &io_state) {
	switch (in_role) {
		case NodeRole::OCCLUDER:
			return _fix_occluder_node(in_node_arg, in_name, io_state);
		case NodeRole::NAVMESH:
			return _fix_navmesh_node(in_node_arg, in_name);
		case NodeRole::COLLISION_ONLY:
			return _fix_collision_only_node(in_node_arg, in_name, io_state);
		case NodeRole::RIGID_BODY:
			return _fix_rigid_node(in_node_arg, in_name, io_state);
		case NodeRole::VEHICLE:
			return _fix_vehicle_part(in_node_arg, heap_new(VehicleBody3D), "vehicle");
		case NodeRole::WHEEL:
			return _fix_vehicle_part(in_node_arg, heap_new(VehicleWheel3D), "wheel");
		case NodeRole::COLLISION:
			_fix_collision_node(in_node_arg, in_name, io_state);
			break;
		case NodeRole::MESH_DATA:
			_fix_mesh_data_hints(in_node_arg, io_state);
			break;
		case NodeRole::PLAIN:
			break;
	}
	return in_node_arg;
}

Entity *ResourceImporterScene::_pre_fix_node(Entity *in_node_arg, PreFixState &io_state) {
	const HashMap<StringName, Variant> &options = *io_state.options;
	if (!prefix_option_on(options, "nodes/use_name_suffixes")) {
		return in_node_arg;
	}

	// Children go first, as a child may be replaced or removed.
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (!_pre_fix_node(in_node_arg->get_child(i), io_state)) {
			i--;
		}
	}

	const String name = in_node_arg->get_name();
	const EntityPath original_path = io_state.root->get_path_to(in_node_arg);
	Ref<Resource> original_meta = heap_new(Resource);
	original_meta->merge_meta_from(in_node_arg);
	const bool is_root = in_node_arg == io_state.root;

	if (!is_root && has_name_hint(name, "noimp")) {
		prefix_delete_node(in_node_arg);
		return nullptr;
	}
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (mesh_node) {
		_fix_material_hints(mesh_node);
	}
	if (AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node_arg)) {
		_fix_animation_hints(player, io_state);
	}
	if (!prefix_option_on(options, "nodes/use_node_type_suffixes")) {
		return in_node_arg;
	}

	const NodeRole role = get_node_role(name, mesh_node != nullptr);
	if (prefix_root_keeps_type(is_root, role)) {
		return in_node_arg;
	}
	in_node_arg = _apply_node_role(in_node_arg, role, name, io_state);
	if (!in_node_arg) {
		return nullptr;
	}

	const EntityPath new_path = io_state.root->get_path_to(in_node_arg);
	if (new_path != original_path) {
		print_verbose(vformat("Fix: Renamed %s to %s", original_path, new_path));
		io_state.renames->push_back({ original_path, in_node_arg });
	}
	// A node made in place of the original takes its meta values over.
	in_node_arg->merge_meta_from(*original_meta);
	return in_node_arg;
}

String ResourceImporterScene::_get_import_id(const Entity *in_node_arg, const Entity *in_root) {
	return in_node_arg->get_meta("import_id", "PATH:" + String(in_root->get_path_to(in_node_arg)));
}

void ResourceImporterScene::_fill_missing_defaults(Dictionary &io_settings, InternalImportCategory in_category) const {
	List<ImportOption> defaults;
	get_internal_import_options(in_category, &defaults);
	for (const ImportOption &entry : defaults) {
		if (!io_settings.has(entry.option.name)) {
			io_settings[entry.option.name] = entry.default_value;
		}
	}
}

Dictionary ResourceImporterScene::_make_node_settings(const Dictionary &in_stored, InternalImportCategory in_category) const {
	// The stored settings are shared, so the node works on its own copy.
	Dictionary settings = in_stored.duplicate(true);
	_fill_missing_defaults(settings, in_category);
	return settings;
}

Entity *ResourceImporterScene::_pre_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_pre_fix_animations(in_node_arg->get_child(i), in_root, in_node_data);
	}

	const String import_id = _get_import_id(in_node_arg, in_root);
	Dictionary stored;
	if (in_node_data.has(import_id)) {
		stored = in_node_data[import_id];
	}
	const Dictionary settings = _make_node_settings(stored, INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE);

	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node_arg);
	if (!player) {
		return in_node_arg;
	}
	using SceneImportRules::TrackMode;
	TrackMode modes[SceneImportRules::CHANNEL_COUNT] = {
		TrackMode(int(settings["import_tracks/position"])),
		TrackMode(int(settings["import_tracks/rotation"])),
		TrackMode(int(settings["import_tracks/scale"])),
	};
	LocalVector<StringName> names;
	player->get_animation_list(&names);
	const bool trimmed = modes[0] != TrackMode::IF_PRESENT || modes[1] != TrackMode::IF_PRESENT || modes[2] != TrackMode::IF_PRESENT;
	if (!names.is_empty() && trimmed) {
		_optimize_track_usage(player, modes);
	}
	return in_node_arg;
}

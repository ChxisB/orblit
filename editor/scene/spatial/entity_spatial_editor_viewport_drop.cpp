/**************************************************************************/
/*  entity_spatial_editor_viewport_drop.cpp                               */

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_drop_rules.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/audio_stream_player_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/collision_object_spatial.h"
#include "scene/spatial/sprite_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/rich_text_label.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"
#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

namespace {

// What the dragged files can become. A drop can hold several kinds at once.
constexpr int DROP_SCENE = 1 << 0;
constexpr int DROP_TEXTURE = 1 << 1;
constexpr int DROP_AUDIO = 1 << 2;
constexpr int DROP_MESH = 1 << 3;
constexpr int DROP_MATERIAL = 1 << 4;
constexpr int DROP_SCRIPT = 1 << 5;

void collect_collision_rids(Entity *in_node, HashSet<RID> &out_rids) {
	if (CollisionObject3D *collision_object = Object::cast_to<CollisionObject3D>(in_node)) {
		out_rids.insert(collision_object->get_rid());
	} else if (in_node->is_class("CSGShape3D")) { // HACK: We should avoid referencing module logic.
		out_rids.insert(in_node->call("_get_root_collision_instance"));
	}

	for (int i = 0; i < in_node->get_child_count(); i++) {
		collect_collision_rids(in_node->get_child(i), out_rids);
	}
}

// The preview shows a node that the real scene cannot keep. A node that does not draw anything is swapped for a
// plain one that keeps the placement.
Entity *replace_with_plain_spatial(Entity *in_node) {
	Entity3D *source = Object::cast_to<Entity3D>(in_node);
	Entity3D *replacement = heap_new(Entity3D);
	replacement->set_name(in_node->get_name());
	if (source) {
		replacement->set_visible(source->is_visible());
		replacement->set_transform(source->get_transform());
		replacement->set_rotation_edit_mode(source->get_rotation_edit_mode());
		replacement->set_rotation_order(source->get_rotation_order());
		replacement->set_as_top_level(source->is_set_as_top_level());
	}
	in_node->replace_by(replacement);
	heap_delete(in_node);
	return replacement;
}

Sprite3D *make_billboard_icon(const Ref<Texture2D> &in_icon) {
	Sprite3D *sprite = heap_new(Sprite3D);
	sprite->set_texture(in_icon);
	sprite->set_billboard_mode(StandardMaterial3D::BILLBOARD_ENABLED);
	sprite->set_pixel_size(0.005);
	return sprite;
}

// The file name is expected to be in snake_case, but other names work too.
String get_node_name_from_path(const String &in_path) {
	return Entity::adjust_name_casing(in_path.get_file().get_basename());
}

Transform3D get_global_gizmo_or_identity(Entity *in_node) {
	const Entity3D *spatial = Object::cast_to<Entity3D>(in_node);
	return spatial ? spatial->get_global_gizmo_transform() : Transform3D();
}

String get_placement_help(int in_file_count) {
	return "[ul]" +
			TPL(in_file_count, TTR("[b]Default:[/b] Add as sibling of selected node (except when root is selected)."), TTR("[b]Default:[/b] Add as siblings of selected node (except when root is selected).")) + "\n" +
			TPL(in_file_count, TTR("[b]Hold Shift:[/b] Add as child of selected node."), TTR("[b]Hold Shift:[/b] Add as children of selected node.")) + "\n" +
			vformat(TPL(in_file_count, TTR("[b]Hold %s:[/b] Add as child of root node."), TTR("[b]Hold %s:[/b] Add as children of root node.")), keycode_get_string((Key)KeyModifierMask::ALT));
}

String get_material_help() {
	return "[ul]" +
			vformat(TTR("[b]Default:[/b] Place in Geometry's Material Override slot.") + "\n" + TTR("[b]Hold %s:[/b] Place in Mesh's Surface Material Override slot."),
					keycode_get_string(Key::CTRL));
}

} //namespace

void Entity3DEditorViewport::assign_pending_data_pointers(Entity3D *in_preview_node, AABB *in_preview_bounds, AcceptDialog *in_accept) {
	preview_node = in_preview_node;
	preview_bounds = in_preview_bounds;
	accept = in_accept;
}

Vector3 Entity3DEditorViewport::_get_instance_position(const Point2 &in_pos_arg, Entity3D *in_node_arg) const {
	const Vector3 world_ray = get_ray(in_pos_arg);
	const Vector3 world_pos = get_ray_pos(in_pos_arg);

	PS3DT::RayParameters ray_params;
	_collect_drop_exclusions(ray_params.exclude);
	ray_params.from = world_pos;
	ray_params.to = world_pos + world_ray * camera->get_far();

	PhysicsDirectSpaceState3D *space = get_stage()->get_root()->get_world_3d()->get_direct_space_state();
	PS3DT::RayResult result;
	if (space->intersect_ray(ray_params, result) && (preview_node->get_child_count() > 0 || !preview_node->is_inside_stage())) {
		return _get_surface_rest_position(result.position, result.normal, in_node_arg);
	}

	EntityDropRules::AirParams air;
	air.ray_origin = world_pos;
	air.ray_direction = world_ray;
	air.orthogonal = camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL;
	air.cursor_position = Vector3(view_3d_controller->cursor.pos_x, view_3d_controller->cursor.pos_y, view_3d_controller->cursor.pos_z);
	air.cursor_distance = view_3d_controller->cursor.distance;
	return EntityDropRules::get_air_position(air);
}

// The node that is being dragged around must not block the ray that places it.
void Entity3DEditorViewport::_collect_drop_exclusions(HashSet<RID> &out_rids) const {
	if (preview_node && preview_node->get_child_count() > 0) {
		collect_collision_rids(preview_node, out_rids);
	} else if (!preview_node->is_inside_stage() && !ruler->is_inside_stage()) {
		const List<Entity *> &selection = editor_selection->get_top_selected_node_list();
		if (!selection.is_empty()) {
			if (Entity3D *first_selected = Object::cast_to<Entity3D>(selection.front()->get())) {
				collect_collision_rids(first_selected, out_rids);
			}
		}
	}
}

// The position at which the bounding box of the node rests on a surface with its face touching the surface.
Vector3 Entity3DEditorViewport::_get_surface_rest_position(const Vector3 &in_hit, const Vector3 &in_normal, Entity3D *in_node) const {
	// An AABB in the basis of the surface gives the face distance as the X extent behind the origin.
	const Transform3D surface_space(EntityDropRules::get_surface_basis(in_normal), in_node->get_global_transform().origin);
	const AABB bounds = _calculate_spatial_bounds(in_node, true, &surface_space);
	const float offset_distance = -bounds.position.x;
	return in_hit + in_normal * offset_distance;
}

AABB Entity3DEditorViewport::_calculate_spatial_bounds(const Entity3D *in_parent, bool in_omit_top_level, const Transform3D *in_bounds_orientation) {
	if (!in_parent) {
		return AABB(Vector3(-0.2, -0.2, -0.2), Vector3(0.4, 0.4, 0.4));
	}
	const Transform3D parent_transform = in_parent->get_global_transform();
	if (!parent_transform.is_finite()) {
		return AABB();
	}

	const Transform3D bounds_orientation = in_bounds_orientation ? *in_bounds_orientation : parent_transform;
	const Transform3D to_orientation = in_bounds_orientation ? in_bounds_orientation->affine_inverse() * parent_transform : Transform3D();

	const VisualInstance3D *visual_instance = Object::cast_to<VisualInstance3D>(in_parent);
	AABB bounds = to_orientation.xform(visual_instance ? visual_instance->get_aabb() : AABB());
	for (int i = 0; i < in_parent->get_child_count(); i++) {
		const Entity3D *child = Object::cast_to<Entity3D>(in_parent->get_child(i));
		if (child && !(in_omit_top_level && child->is_set_as_top_level())) {
			bounds.merge_with(_calculate_spatial_bounds(child, in_omit_top_level, &bounds_orientation));
		}
	}
	return bounds;
}

Entity *Entity3DEditorViewport::_sanitize_preview_node(Entity *in_node_arg) const {
	const bool draws_something = Object::cast_to<VisualInstance3D>(in_node_arg) != nullptr;
	Entity *node = draws_something ? in_node_arg : replace_with_plain_spatial(in_node_arg);

	for (int i = 0; i < node->get_child_count(); i++) {
		_sanitize_preview_node(node->get_child(i));
	}
	return node;
}

bool Entity3DEditorViewport::_add_preview_content(const Ref<Resource> &in_resource) const {
	bool added = false;

	const Ref<Prefab> scene = in_resource;
	if (scene.is_valid()) {
		if (Entity *instance = scene->instantiate()) {
			instance = _sanitize_preview_node(instance);
			preview_node->add_child(instance);
			if (Entity3D *spatial = Object::cast_to<Entity3D>(instance)) {
				spatial->set_as_top_level(false);
			}
		}
		added = true;
	}

	const Ref<Mesh> mesh = in_resource;
	if (mesh.is_valid()) {
		MeshInstance3D *mesh_instance = heap_new(MeshInstance3D);
		mesh_instance->set_mesh(mesh);
		preview_node->add_child(mesh_instance);
		added = true;
	}

	const Ref<AudioStream> audio = in_resource;
	if (audio.is_valid()) {
		preview_node->add_child(make_billboard_icon(get_editor_theme_icon(CACHED_NAME("Gizmo3DSamplePlayer"))));
		added = true;
	}

	const Ref<Script> script = in_resource;
	if (script.is_valid()) {
		const String class_name = script->get_global_name();
		const String base_type = script->get_instance_base_type();
		preview_node->add_child(make_billboard_icon(EditorNode::get_singleton()->get_class_icon(class_name.is_empty() ? base_type : class_name)));
		added = true;
	}
	return added;
}

void Entity3DEditorViewport::_create_preview_node(const Vector<String> &files) const {
	bool add_preview = false;
	for (const String &path : files) {
		const Ref<Resource> res = ResourceLoader::load(path);
		if (res.is_valid() && _add_preview_content(res)) {
			add_preview = true;
		}
	}
	if (add_preview) {
		EditorNode::get_singleton()->get_scene_root()->add_child(preview_node);
		*preview_bounds = _calculate_spatial_bounds(preview_node);
	}
}

void Entity3DEditorViewport::_remove_preview_node() {
	tooltip_panel->hide();
	set_message("");

	if (!preview_node->get_parent()) {
		return;
	}
	for (int i = preview_node->get_child_count() - 1; i >= 0; i--) {
		Entity *node = preview_node->get_child(i);
		node->queue_destroy();
		preview_node->remove_child(node);
	}
	EditorNode::get_singleton()->get_scene_root()->remove_child(preview_node);
}

// Returns the index of the surface that the ray hits first, or -1 when it hits none.
int Entity3DEditorViewport::_find_surface_under_ray(const MeshInstance3D &in_mesh_instance, const Point2 &in_point) const {
	const Ref<Mesh> mesh = in_mesh_instance.get_mesh();
	if (mesh.is_null()) {
		return -1;
	}
	const Vector3 world_ray = get_ray(in_point);
	const Vector3 world_pos = get_ray_pos(in_point);

	// The mesh is hit in its own space, so the ray moves there once instead of every hit moving out.
	const Transform3D global = in_mesh_instance.get_global_transform();
	const Transform3D inverse = global.affine_inverse();
	const Vector3 local_ray = inverse.basis.xform(world_ray).normalized();
	const Vector3 local_pos = inverse.xform(world_pos);

	int closest_surface = -1;
	float closest_dist = 1e20;
	for (int surface_idx = 0; surface_idx < mesh->get_surface_count(); surface_idx++) {
		const Ref<TriangleMesh> surface_mesh = mesh->generate_surface_triangle_mesh(surface_idx);
		Vector3 hit_pos, hit_normal;
		if (!surface_mesh->intersect_ray(local_pos, local_ray, hit_pos, hit_normal)) {
			continue;
		}
		const real_t dist = world_pos.distance_to(global.xform(hit_pos));
		if (dist < closest_dist) {
			closest_surface = surface_idx;
			closest_dist = dist;
		}
	}
	return closest_surface;
}

bool Entity3DEditorViewport::_apply_preview_material(ObjectID in_target, const Point2 &in_point) const {
	_reset_preview_material();
	if (in_target.is_null()) {
		return false;
	}
	spatial_editor->set_preview_material_target(in_target);

	Object *target = ObjectRegistry::get_instance(in_target);
	MeshInstance3D *mesh_instance = Object::cast_to<MeshInstance3D>(target);
	if (Input::get_singleton()->is_key_pressed(Key::CTRL) && mesh_instance) {
		const int surface_index = _find_surface_under_ray(*mesh_instance, in_point);
		if (surface_index == -1) {
			return false;
		}
		spatial_editor->set_preview_material_surface(surface_index);
		spatial_editor->set_preview_reset_material(mesh_instance->get_surface_override_material(surface_index));
		mesh_instance->set_surface_override_material(surface_index, spatial_editor->get_preview_material());
		return true;
	}

	GeometryInstance3D *geometry_instance = Object::cast_to<GeometryInstance3D>(target);
	if (!geometry_instance) {
		return false;
	}
	spatial_editor->set_preview_material_surface(-1);
	spatial_editor->set_preview_reset_material(geometry_instance->get_material_override());
	geometry_instance->set_material_override(spatial_editor->get_preview_material());
	return true;
}

void Entity3DEditorViewport::_reset_preview_material() const {
	const ObjectID last_target = spatial_editor->get_preview_material_target();
	if (last_target.is_null()) {
		return;
	}

	Object *target = ObjectRegistry::get_instance(last_target);
	MeshInstance3D *mesh_instance = Object::cast_to<MeshInstance3D>(target);
	GeometryInstance3D *geometry_instance = Object::cast_to<GeometryInstance3D>(target);
	if (mesh_instance && spatial_editor->get_preview_material_surface() != -1) {
		mesh_instance->set_surface_override_material(spatial_editor->get_preview_material_surface(), spatial_editor->get_preview_reset_material());
	} else if (geometry_instance) {
		geometry_instance->set_material_override(spatial_editor->get_preview_reset_material());
	}
}

void Entity3DEditorViewport::_remove_preview_material() {
	tooltip_panel->hide();

	spatial_editor->set_preview_material(Ref<Material>());
	spatial_editor->set_preview_reset_material(Ref<Material>());
	spatial_editor->set_preview_material_target(ObjectID());
	spatial_editor->set_preview_material_surface(-1);
}

bool Entity3DEditorViewport::_cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node) const {
	if (in_desired_node->get_scene_file_path() == in_target_scene_path) {
		return true;
	}
	for (int i = 0; i < in_desired_node->get_child_count(); i++) {
		if (_cyclical_dependency_exists(in_target_scene_path, in_desired_node->get_child(i))) {
			return true;
		}
	}
	return false;
}

// Adds the undo steps that put the new node under the parent and select it. Returns the name that the node gets.
String Entity3DEditorViewport::_add_dropped_node_steps(Entity *in_parent, Entity *in_node) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(in_parent, "add_child", in_node, true);
	undo_redo->add_do_method(in_node, "set_owner", EditorNode::get_singleton()->get_edited_scene());
	undo_redo->add_do_reference(in_node);
	undo_redo->add_undo_method(in_parent, "remove_child", in_node);
	undo_redo->add_do_method(editor_selection, "add_entity", in_node);
	return in_parent->validate_child_name(in_node);
}

// The running game follows the edit. The first argument is a path or a class, depending on the method.
void Entity3DEditorViewport::_add_live_debug_steps(Entity *in_parent, const char *in_create_method, const Variant &in_source, const String &in_new_name) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	const EntityPath parent_path = EditorNode::get_singleton()->get_edited_scene()->get_path_to(in_parent);
	undo_redo->add_do_method(debugger, in_create_method, parent_path, in_source, in_new_name);
	undo_redo->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(parent_path) + "/" + in_new_name));
}

void Entity3DEditorViewport::_add_dropped_placement_step(Entity *in_parent, Entity *in_node, const Transform3D &in_local, bool in_top_level) {
	const Transform3D placed = EntityDropRules::get_child_placement(get_global_gizmo_or_identity(in_parent), in_local, preview_node_pos, in_top_level);
	EditorUndoRedoManager::get_singleton()->add_do_method(in_node, "set_transform", placed);
}

bool Entity3DEditorViewport::_create_instance(Entity *in_parent, const String &in_path) {
	const Ref<Resource> res = ResourceLoader::load(in_path);
	RETURN_VALUE_IF(res.is_null(), false);

	const Ref<Prefab> scene = res;
	const Ref<Mesh> mesh = res;
	Entity *instantiated = nullptr;
	if (mesh.is_valid()) {
		MeshInstance3D *mesh_instance = heap_new(MeshInstance3D);
		mesh_instance->set_mesh(mesh);
		const String node_name = get_node_name_from_path(in_path);
		if (!node_name.is_empty()) {
			mesh_instance->set_name(node_name);
		}
		instantiated = mesh_instance;
	} else if (scene.is_valid()) {
		instantiated = scene->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	}
	if (instantiated == nullptr) {
		return false;
	}

	const String edited_scene_path = EditorNode::get_singleton()->get_edited_scene()->get_scene_file_path();
	if (!edited_scene_path.is_empty() && _cyclical_dependency_exists(edited_scene_path, instantiated)) {
		heap_delete(instantiated);
		return false;
	}
	if (scene.is_valid()) {
		instantiated->set_scene_file_path(ProjectSettings::get_singleton()->localize_path(in_path));
	}

	const String new_name = _add_dropped_node_steps(in_parent, instantiated);
	_add_live_debug_steps(in_parent, "live_debug_instantiate_node", in_path, new_name);
	if (Entity3D *spatial = Object::cast_to<Entity3D>(instantiated)) {
		_add_dropped_placement_step(in_parent, spatial, spatial->get_transform(), spatial->is_set_as_top_level());
	}
	return true;
}

bool Entity3DEditorViewport::_create_audio_node(Entity *in_parent, const String &in_path) {
	const Ref<AudioStream> audio = ResourceLoader::load(in_path);
	RETURN_VALUE_IF(audio.is_null(), false);

	AudioStreamPlayer3D *audio_player = heap_new(AudioStreamPlayer3D);
	audio_player->set_stream(audio);
	const String node_name = get_node_name_from_path(in_path);
	if (!node_name.is_empty()) {
		audio_player->set_name(node_name);
	}

	const String new_name = _add_dropped_node_steps(in_parent, audio_player);
	_add_live_debug_steps(in_parent, "live_debug_create_node", audio_player->get_class(), new_name);
	_add_dropped_placement_step(in_parent, audio_player, audio_player->get_transform(), false);
	return true;
}

bool Entity3DEditorViewport::_create_script_node(Entity *in_parent, const String &in_path) {
	const Ref<Script> script = ResourceLoader::load(in_path);
	if (script.is_null()) {
		return false;
	}

	const String class_name = script->get_global_name();
	Object *object = ClassRegistry::instantiate(script->get_instance_base_type());
	Entity *instantiated_node = Object::cast_to<Entity>(object);
	if (!instantiated_node) { // Error on instantiation.
		return false;
	}
	if (class_name.is_empty()) {
		const String node_name = get_node_name_from_path(in_path);
		if (!node_name.is_empty()) {
			instantiated_node->set_name(node_name);
		}
	} else {
		instantiated_node->set_name(class_name);
		PropertyUtils::assign_custom_type_script(object, script);
	}
	instantiated_node->set_script(script);

	const String new_name = _add_dropped_node_steps(in_parent, instantiated_node);
	_add_live_debug_steps(in_parent, "live_debug_create_node", instantiated_node->get_class(), new_name);
	if (ClassRegistry::has_property(instantiated_node->get_class(), "transform")) {
		Transform3D local = instantiated_node->get("transform");
		local.origin = instantiated_node->get("position");
		_add_dropped_placement_step(in_parent, instantiated_node, local, false);
	}
	return true;
}

void Entity3DEditorViewport::_drop_material() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const ObjectID target = spatial_editor->get_preview_material_target();
	GeometryInstance3D *geometry_instance = ObjectRegistry::get_instance<GeometryInstance3D>(target);
	MeshInstance3D *mesh_instance = ObjectRegistry::get_instance<MeshInstance3D>(target);
	const int surface_index = spatial_editor->get_preview_material_surface();

	if (mesh_instance && surface_index != -1) {
		undo_redo->create_action(vformat(TTR("Set Surface %d Override Material"), surface_index));
		undo_redo->add_do_method(geometry_instance, "set_surface_override_material", surface_index, spatial_editor->get_preview_material());
		undo_redo->add_undo_method(geometry_instance, "set_surface_override_material", surface_index, spatial_editor->get_preview_reset_material());
		undo_redo->commit_action();
	} else if (geometry_instance) {
		undo_redo->create_action(TTR("Set Material Override"));
		undo_redo->add_do_method(geometry_instance, "set_material_override", spatial_editor->get_preview_material());
		undo_redo->add_undo_method(geometry_instance, "set_material_override", spatial_editor->get_preview_reset_material());
		undo_redo->commit_action();
	}
	_remove_preview_material();
}

void Entity3DEditorViewport::_perform_drop_data() {
	if (spatial_editor->get_preview_material_target().is_valid()) {
		_drop_material();
		return;
	}
	_remove_preview_node();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Node"), UndoRedo::MERGE_DISABLE, target_node);
	undo_redo->add_do_method(editor_selection, "clear");

	PackedStringArray error_files;
	for (const String &path : selected_files) {
		const Ref<Resource> res = ResourceLoader::load(path);
		if (res.is_null()) {
			continue;
		}

		const Ref<Prefab> scene = res;
		const Ref<Mesh> mesh = res;
		const Ref<AudioStream> audio = res;
		const Ref<Script> script = res;
		bool created = true;
		if (mesh.is_valid() || scene.is_valid()) {
			created = created && _create_instance(target_node, path);
		}
		if (audio.is_valid()) {
			created = created && _create_audio_node(target_node, path);
		}
		if (script.is_valid()) {
			created = created && _create_script_node(target_node, path);
		}
		if (!created) {
			error_files.push_back(path.get_file());
		}
	}
	undo_redo->commit_action();

	if (error_files.size() > 0) {
		accept->set_text(vformat(TTR("Error instantiating scene from %s."), String(", ").join(error_files)));
		accept->popup_centered();
	}
}

void Entity3DEditorViewport::_show_tooltip(const String &in_title, const String &in_description) const {
	tooltip_panel->set_text(
			vformat("[font_size=%s][b][color=%s]%s[/color][/b][/font_size]\n%s",
					get_theme_default_font_size() + 2,
					get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)).to_html(false),
					in_title, in_description));
	tooltip_panel->show();
}

bool Entity3DEditorViewport::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (previewing) {
		return false;
	}
	if (in_point == Vector2(Math::INF, Math::INF)) {
		tooltip_panel->hide();
		return false;
	}
	preview_node_viewport_pos = in_point;

	const Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type") || String(drag_data["type"]) != "files") {
		tooltip_panel->hide();
		return false;
	}
	const Vector<String> files = drag_data["files"];

	// If we already have a preview material or preview node, we just need to update them.
	if (spatial_editor->get_preview_material().is_valid()) {
		return _apply_preview_material(_select_ray(in_point), in_point);
	}
	if (preview_node->is_inside_stage()) {
		update_preview_node = true;
		return true;
	}

	// This is the first visit of this function. The files must be checked for being droppable.
	DropScan scan;
	_scan_dropped_files(files, scan);

	const String title = TPL(files.size(), TTR("Can't drop the file..."), TTR("Can't drop the files..."));
	if (!scan.error_message.is_empty()) {
		_show_tooltip(title, scan.error_message);
		return false;
	}
	if (scan.is_cyclical) {
		_show_tooltip(title, vformat(TTR("Circular dependency found at %s."), scan.error_file));
		return false;
	}
	if (scan.kinds == 0) {
		_show_tooltip(title, TTR("File format is not supported."));
		return false;
	}

	// Only droppable files make it to this point on the first frame, which is the time to create the previews.
	_create_preview_node(files);
	preview_node->hide();
	_show_drop_help(files.size(), scan);
	return true;
}

void Entity3DEditorViewport::_scan_dropped_files(const Vector<String> &in_files, DropScan &out_scan) {
	// Once one file other than a scene is valid, the rest are only checked if they are scenes that cannot nest themselves.
	bool is_other_valid = false;

	for (const String &file : in_files) {
		const String type = ResourceLoader::get_resource_type(file);
		const bool droppable = ClassRegistry::is_parent_class(type, "Prefab") || ClassRegistry::is_parent_class(type, "Mesh") || ClassRegistry::is_parent_class(type, "Material") || ClassRegistry::is_parent_class(type, "Texture") || ClassRegistry::is_parent_class(type, "AudioStream") || ClassRegistry::is_parent_class(type, "Script");
		if (!droppable) {
			continue;
		}
		const Ref<Resource> res = ResourceLoader::load(file);
		if (res.is_null()) {
			continue;
		}

		const Ref<Prefab> scene = res;
		if (scene.is_valid()) {
			if (!_scan_dropped_scene(scene, file, out_scan)) {
				break;
			}
		} else if (!is_other_valid) {
			is_other_valid = _scan_dropped_other(res, out_scan);
		}
	}
}

// Returns false when the scan must stop because the scene would contain itself.
bool Entity3DEditorViewport::_scan_dropped_scene(const Ref<Prefab> &in_scene, const String &in_file, DropScan &io_scan) {
	Entity *instantiated = in_scene->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	if (!instantiated) {
		return true;
	}

	const Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	const bool cyclical = edited_scene && !edited_scene->get_scene_file_path().is_empty() && _cyclical_dependency_exists(edited_scene->get_scene_file_path(), instantiated);
	heap_delete(instantiated);
	if (cyclical) {
		io_scan.is_cyclical = true;
		io_scan.error_file = in_file.get_file();
		return false;
	}
	io_scan.kinds |= DROP_SCENE;
	return true;
}

// Returns true when the resource makes the drop valid. Materials and textures become the preview material.
bool Entity3DEditorViewport::_scan_dropped_other(const Ref<Resource> &in_resource, DropScan &io_scan) {
	const Ref<Material> dropped_material = in_resource;
	if (dropped_material.is_valid()) {
		const Ref<BaseMaterial3D> base_material = in_resource;
		const Ref<ShaderMaterial> shader_material = in_resource;
		if (base_material.is_null() && shader_material.is_null()) {
			return false;
		}
		spatial_editor->set_preview_material(dropped_material);
		io_scan.kinds |= DROP_MATERIAL;
		return true;
	}

	const Ref<Mesh> mesh = in_resource;
	if (mesh.is_valid()) {
		io_scan.kinds |= DROP_MESH;
		return true;
	}

	const Ref<Texture2D> texture = in_resource;
	if (texture.is_valid()) {
		Ref<StandardMaterial3D> texture_material;
		texture_material.instantiate();
		texture_material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, texture);
		spatial_editor->set_preview_material(texture_material);
		io_scan.kinds |= DROP_TEXTURE;
		return true;
	}

	const Ref<AudioStream> audio = in_resource;
	if (audio.is_valid()) {
		io_scan.kinds |= DROP_AUDIO;
		return true;
	}

	const Ref<Script> script = in_resource;
	if (!script.is_valid()) {
		return false;
	}
	const StringName base_type = script->get_instance_base_type();
	if (!ClassRegistry::is_parent_class(base_type, "Entity")) {
		io_scan.error_message = TTR("This script is not a valid node.");
		return false;
	}
	const StringName global_name = script->get_global_name();
	io_scan.script_node_type = global_name.is_empty() ? base_type : global_name;
	io_scan.kinds |= DROP_SCRIPT;
	return true;
}

void Entity3DEditorViewport::_show_drop_help(int in_file_count, const DropScan &in_scan) const {
	String title;
	String desc = get_placement_help(in_file_count);

	if (in_file_count > 1) {
		title = TTR("Dropping multiple files...");
	} else if (in_scan.kinds & DROP_SCENE) {
		title = TTR("Dropping a Scene file...");
	} else if (in_scan.kinds & DROP_MESH) {
		title = TTR("Dropping a Mesh file...");
	} else if (in_scan.kinds & DROP_AUDIO) {
		title = TTR("Dropping an Audio file...");
	} else if (in_scan.kinds & (DROP_MATERIAL | DROP_TEXTURE)) {
		title = TTR("Dropping a Material...");
		desc = get_material_help();
	} else if (in_scan.kinds & DROP_SCRIPT) {
		title = vformat(TTR("Dropping a Script as a %s node..."), in_scan.script_node_type);
	}
	_show_tooltip(title, desc + "[/ul]");
}

void Entity3DEditorViewport::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	selected_files.clear();
	const Dictionary drag_data = in_data_arg;
	if (drag_data.has("type") && String(drag_data["type"]) == "files") {
		selected_files = drag_data["files"];
	}

	target_node = _get_drop_target();
	_perform_drop_data();
}

Entity *Entity3DEditorViewport::_get_drop_target() {
	const List<Entity *> &selected_nodes = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	Entity *root_node = EditorNode::get_singleton()->get_edited_scene();

	if (selected_nodes.is_empty()) {
		if (!root_node) {
			// Create a root node so we can add child nodes to it.
			StageDock::get_singleton()->add_root_entity(heap_new(Entity3D));
			return get_stage()->get_edited_scene_root();
		}
		return root_node;
	}

	Entity *selected_node = selected_nodes.front()->get();
	const bool alt = Input::get_singleton()->is_key_pressed(Key::ALT);
	const bool shift = Input::get_singleton()->is_key_pressed(Key::SHIFT);
	switch (EntityDropRules::choose_parent(alt, shift, selected_node == root_node)) {
		case EntityDropRules::ParentChoice::ROOT:
			return root_node;
		case EntityDropRules::ParentChoice::SELECTED:
			return selected_node;
		case EntityDropRules::ParentChoice::SELECTED_PARENT:
			break;
	}
	return selected_node->get_parent();
}

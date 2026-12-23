/**************************************************************************/
/*  entity_spatial_editor_viewport_selection.cpp                          */

#include "core/math/projection.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Only the owner of a node decides if the viewport may select it: the scene root, a node that the
// scene owns, or a node inside an instance that was opened for editing.
bool is_owned_by_edited_scene(Entity *in_node, Entity *in_edited_scene) {
	Entity *owner = in_node->get_owner();
	return owner == in_edited_scene || (owner != nullptr && in_edited_scene->is_editable_instance(owner));
}

// A node in a group is selected as the group. The group is marked on the topmost node, so the walk goes
// all the way up and keeps the last mark it sees.
Entity3D *find_group_root(Entity *in_start, Entity3D *in_fallback) {
	Entity *above_scene = EditorNode::get_singleton()->get_edited_scene()->get_parent();
	Entity3D *root = in_fallback;
	for (Entity *node = in_start; node && node != above_scene; node = node->get_parent()) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		if (spatial && node->has_meta("_edit_group_")) {
			root = spatial;
		}
	}
	return root;
}

// Shows a single selected node in the inspector. A larger selection leaves the inspector alone.
void inspect_lone_selection(EditorSelection &in_selection) {
	const List<Entity *> &top_nodes = in_selection.get_top_selected_node_list();
	if (top_nodes.size() == 1) {
		EditorNode::get_singleton()->edit_entity(top_nodes.front()->get());
	}
}

// The camera that the cursor describes, without the lag of the smoothing.
Transform3D get_cursor_camera_transform(const View3DController::Cursor &in_cursor) {
	Transform3D transform;
	transform.translate_local(Vector3(in_cursor.pos_x, in_cursor.pos_y, in_cursor.pos_z));
	transform.basis.rotate(Vector3(1, 0, 0), -in_cursor.x_rot);
	transform.basis.rotate(Vector3(0, 1, 0), -in_cursor.y_rot);
	transform.translate_local(0, 0, in_cursor.distance);
	return transform;
}

// The topmost node that a frustum hit stands for. A node that the scene does not own has no
// such node.
Entity *find_frustum_target(Entity3D *in_hit, Entity *in_edited_scene) {
	Entity *node = Object::cast_to<Entity>(in_hit);
	if (node == in_edited_scene) {
		return node;
	}
	if (!node->get_owner() || !in_edited_scene->is_ancestor_of(node)) {
		return nullptr;
	}

	node = in_edited_scene->get_deepest_editable_node(node);
	while (node != in_edited_scene && !is_owned_by_edited_scene(node, in_edited_scene)) {
		node = node->get_parent();
	}
	return node;
}

} //namespace

int Entity3DEditorViewport::get_selected_count() const {
	int count = 0;
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		Entity3D *spatial = ObjectRegistry::get_instance<Entity3D>(entry.key);
		if (spatial && editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(spatial)) {
			count++;
		}
	}
	return count;
}

bool Entity3DEditorViewport::_is_node_locked(const Entity *in_node_arg) const {
	return in_node_arg->get_meta("_edit_lock_", false);
}

bool Entity3DEditorViewport::_has_unlocked_selection() const {
	for (Entity *node : editor_selection->get_top_selected_node_list()) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		if (spatial && !_is_node_locked(spatial)) {
			return true;
		}
	}
	return false;
}

void Entity3DEditorViewport::_clear_selected() {
	if (previewing) {
		return;
	}

	_edit.gizmo = Ref<EditorEntity3DGizmo>();
	_edit.gizmo_handle = -1;
	_edit.gizmo_handle_secondary = false;
	_edit.gizmo_initial_value = Variant();

	Entity3D *selected = spatial_editor->get_single_selected_node();
	Entity3DEditorSelectedItem *item = selected ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(selected) : nullptr;
	if (!item || item->gizmo.is_null()) {
		editor_selection->clear();
		Entity3DEditor::get_singleton()->edit(nullptr);
		return;
	}

	// A node with sub-gizmo handles only loses the handles first. A second click clears the node.
	item->subgizmos.clear();
	item->gizmo->redraw();
	item->gizmo.unref();
	spatial_editor->update_transform_gizmo();
}

void Entity3DEditorViewport::_select_clicked(bool in_allow_locked) {
	const ObjectID clicked_id = clicked;
	clicked = ObjectID();
	if (previewing) {
		return;
	}

	Entity *node = ObjectRegistry::get_instance<Entity3D>(clicked_id);
	Entity3D *selected = Object::cast_to<Entity3D>(node);
	if (!selected) {
		return;
	}

	// Nodes that the edited scene does not own are not selectable. The click selects the closest owned parent.
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	while (node && node != edited_scene->get_parent()) {
		if (node == edited_scene || is_owned_by_edited_scene(node, edited_scene)) {
			break;
		}
		node = node->get_parent();
		selected = Object::cast_to<Entity3D>(node);
	}

	if (!in_allow_locked) {
		selected = find_group_root(node, selected);
	}
	if (!in_allow_locked && (selected == nullptr || _is_node_locked(selected))) {
		return;
	}

	if (!clicked_wants_append) {
		if (!editor_selection->is_selected(selected)) {
			editor_selection->clear();
			editor_selection->add_entity(selected);
			EditorNode::get_singleton()->edit_entity(selected);
		}
	} else if (!editor_selection->is_selected(selected)) {
		editor_selection->add_entity(selected);
	} else {
		// Clicking a selected node with the append key drops it. When it was not the active node, it is
		// added again at the end of the list, so that it becomes the active node.
		const List<Entity *> &top_nodes = editor_selection->get_top_selected_node_list();
		const Entity *active = top_nodes.is_empty() ? nullptr : top_nodes.back()->get();
		editor_selection->remove_entity(selected);
		if (selected != active) {
			editor_selection->add_entity(selected);
		}
	}
	inspect_lone_selection(*editor_selection);
}

ObjectID Entity3DEditorViewport::_select_ray(const Point2 &in_pos_arg) const {
	const Vector3 ray = get_ray(in_pos_arg);
	const Vector3 origin = get_ray_pos(in_pos_arg);

	if (viewport->get_debug_draw() == Viewport::DEBUG_DRAW_SDFGI_PROBES) {
		RS::get_singleton()->sdfgi_set_debug_probe_select(origin, ray);
	}

	Entity *edited_scene = get_stage()->get_edited_scene_root();
	const Vector<Entity3D *> candidates = Entity3DEditor::get_singleton()->gizmo_bvh_ray_query(origin, origin + ray * camera->get_far());

	HashSet<Ref<EditorEntity3DGizmo>> tested;
	ObjectID closest;
	float closest_distance = 1e20;
	for (Entity3D *candidate : candidates) {
		if (!candidate || _is_node_locked(candidate)) {
			continue;
		}

		for (const Ref<Entity3DGizmo> &gizmo : candidate->get_gizmos()) {
			const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
			// A gizmo can be shared by several nodes, and it is tested once.
			if (editor_gizmo.is_null() || tested.has(editor_gizmo)) {
				continue;
			}
			tested.insert(editor_gizmo);

			real_t distance = 0;
			if (!_intersect_gizmo(editor_gizmo, in_pos_arg, origin, distance) || !(distance < closest_distance)) {
				continue;
			}

			Entity *item = candidate;
			if (item != edited_scene) {
				item = edited_scene->get_deepest_editable_node(item);
			}
			closest = item->get_instance_id();
			closest_distance = distance;
		}
	}
	return closest;
}

float Entity3DEditorViewport::_min_screen_dist_to_aabb(const AABB &in_aabb_arg, const Transform3D &in_transform, const Point2 &in_cursor) const {
	Point2 screen_min;
	Point2 screen_max;
	for (int corner = 0; corner < 8; corner++) {
		const Vector3 world_corner = in_transform.xform(in_aabb_arg.get_endpoint(corner));
		// A box that reaches behind the camera has no usable screen rectangle.
		if (camera->is_position_behind(world_corner)) {
			return 0.0f;
		}

		const Point2 screen_corner = camera->unproject_position(world_corner);
		screen_min = corner == 0 ? screen_corner : screen_min.min(screen_corner);
		screen_max = corner == 0 ? screen_corner : screen_max.max(screen_corner);
	}

	const float dx = MAX(screen_min.x - in_cursor.x, MAX(0.0f, in_cursor.x - screen_max.x));
	const float dy = MAX(screen_min.y - in_cursor.y, MAX(0.0f, in_cursor.y - screen_max.y));
	return Math::sqrt(dx * dx + dy * dy);
}

void Entity3DEditorViewport::_find_items_at_pos(const Point2 &in_pos_arg, Vector<_RayResult> &out_results, bool in_include_locked_nodes) {
	const Vector3 ray = get_ray(in_pos_arg);
	const Vector3 origin = get_ray_pos(in_pos_arg);

	HashSet<Entity3D *> hit_nodes;
	for (Entity3D *candidate : Entity3DEditor::get_singleton()->gizmo_bvh_ray_query(origin, origin + ray * camera->get_far())) {
		if (!candidate || hit_nodes.has(candidate) || (!in_include_locked_nodes && _is_node_locked(candidate))) {
			continue;
		}

		// The first gizmo of a node that the ray meets stands for the node.
		for (const Ref<Entity3DGizmo> &gizmo : candidate->get_gizmos()) {
			const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
			real_t distance = 0;
			if (editor_gizmo.is_null() || !_intersect_gizmo(editor_gizmo, in_pos_arg, origin, distance)) {
				continue;
			}

			hit_nodes.insert(candidate);
			_RayResult result;
			result.item = candidate;
			result.depth = distance;
			out_results.push_back(result);
			break;
		}
	}

	out_results.sort();
}

Vector3 Entity3DEditorViewport::_get_screen_to_space(const Vector3 &in_vector3) {
	const real_t near_plane = get_znear() + in_vector3.z;
	const real_t aspect = get_size().aspect();

	Projection projection;
	if (view_3d_controller->is_orthogonal()) {
		projection.set_orthogonal(camera->get_size(), aspect, near_plane, get_zfar());
	} else {
		projection.set_perspective(get_fov(), aspect, near_plane, get_zfar());
	}
	const Vector2 half_extents = projection.get_viewport_half_extents();

	// The screen point goes from pixels to -1..1, with y pointing up, and then out to the near plane.
	const double ndc_x = (in_vector3.x / get_size().width) * 2.0 - 1.0;
	const double ndc_y = (1.0 - (in_vector3.y / get_size().height)) * 2.0 - 1.0;
	return get_cursor_camera_transform(view_3d_controller->cursor).xform(Vector3(ndc_x * half_extents.x, ndc_y * half_extents.y, -near_plane));
}

Vector<Plane> Entity3DEditorViewport::_build_screen_frustum(const Point2 &in_min, const Point2 &in_max) {
	const real_t z_offset = MAX(0.0, 5.0 - get_znear());
	const Vector3 corners[4] = {
		Vector3(in_min.x, in_min.y, z_offset),
		Vector3(in_max.x, in_min.y, z_offset),
		Vector3(in_max.x, in_max.y, z_offset),
		Vector3(in_min.x, in_max.y, z_offset),
	};

	const bool orthogonal = view_3d_controller->is_orthogonal();
	const Vector3 camera_pos = _get_camera_position();

	// One side plane per edge of the screen rectangle.
	Vector<Plane> frustum;
	for (int edge = 0; edge < 4; edge++) {
		const Vector3 from = _get_screen_to_space(corners[edge]);
		const Vector3 to = _get_screen_to_space(corners[(edge + 1) % 4]);
		frustum.push_back(orthogonal ? Plane((from - to).normalized(), from) : Plane(from, to, camera_pos));
	}

	Plane near_plane(-_get_camera_normal(), camera_pos);
	near_plane.d -= get_znear();
	Plane far_plane = -near_plane;
	far_plane.d += get_zfar();
	frustum.push_back(near_plane);
	frustum.push_back(far_plane);
	return frustum;
}

bool Entity3DEditorViewport::_select_subgizmos_in_frustum(const Vector<Plane> &in_frustum) {
	Entity3D *single = spatial_editor->get_single_selected_node();
	Entity3DEditorSelectedItem *item = single ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(single) : nullptr;
	if (!item) {
		return false;
	}

	Ref<EditorEntity3DGizmo> previous_gizmo;
	if (!clicked_wants_append) {
		item->subgizmos.clear();
		previous_gizmo = item->gizmo;
		item->gizmo.unref();
	}

	bool found = false;
	for (const Ref<Entity3DGizmo> &gizmo : single->get_gizmos()) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		// Once a gizmo holds the sub-selection, other gizmos of the node stay out of it.
		if (editor_gizmo.is_null() || (item->gizmo.is_valid() && item->gizmo != editor_gizmo)) {
			continue;
		}

		const Vector<int> hits = editor_gizmo->subgizmos_intersect_frustum(camera, in_frustum);
		if (hits.is_empty()) {
			continue;
		}
		item->gizmo = editor_gizmo;
		for (const int id : hits) {
			if (!item->subgizmos.has(id)) {
				item->subgizmos.insert(id, item->gizmo->get_subgizmo_transform(id));
			}
		}
		found = true;
		break;
	}

	if (!clicked_wants_append || found) {
		if (item->gizmo.is_valid()) {
			item->gizmo->redraw();
		}
		if (previous_gizmo != item->gizmo && previous_gizmo.is_valid()) {
			previous_gizmo->redraw();
		}
		spatial_editor->update_transform_gizmo();
	}
	return found;
}

void Entity3DEditorViewport::_select_nodes_in_frustum(const Vector<Plane> &in_frustum) {
	Entity *edited_scene = get_stage()->get_edited_scene_root();
	if (edited_scene == nullptr) {
		return;
	}

	HashSet<Entity3D *> visited;
	Vector<Entity *> hits;
	for (Entity3D *candidate : Entity3DEditor::get_singleton()->gizmo_bvh_frustum_query(in_frustum)) {
		if (!candidate || _is_node_locked(candidate) || visited.has(candidate)) {
			continue;
		}
		visited.insert(candidate);

		Entity *target = find_frustum_target(candidate, edited_scene);
		if (!target) {
			continue;
		}
		if (Entity3D *spatial = Object::cast_to<Entity3D>(target)) {
			target = find_group_root(target, spatial);
		}
		if (_is_node_locked(target)) {
			continue;
		}

		for (const Ref<Entity3DGizmo> &gizmo : candidate->get_gizmos()) {
			const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
			if (editor_gizmo.is_valid() && editor_gizmo->intersect_frustum(camera, in_frustum)) {
				hits.push_back(target);
				break;
			}
		}
	}

	for (Entity *hit : hits) {
		if (!editor_selection->is_selected(hit)) {
			editor_selection->add_entity(hit);
		}
	}
	inspect_lone_selection(*editor_selection);
}

void Entity3DEditorViewport::_select_region() {
	const Point2 region_begin = view_3d_controller->cursor.region_begin;
	const Point2 region_end = view_3d_controller->cursor.region_end;

	if (region_begin == region_end) {
		if (!clicked_wants_append) {
			_clear_selected();
		}
		return;
	}

	const Vector<Plane> frustum = _build_screen_frustum(region_begin.min(region_end), region_begin.max(region_end));
	if (_select_subgizmos_in_frustum(frustum)) {
		return;
	}

	if (!clicked_wants_append) {
		_clear_selected();
	}
	_select_nodes_in_frustum(frustum);
}

/**************************************************************************/
/*  entity_spatial_editor_vertex_snap.cpp                                 */

#include "editor/scene/spatial/entity_spatial_editor_vertex_snap.h"

#include "core/containers/local_vector.h"
#include "core/math/triangle_mesh.h"
#include "editor/editor_data.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"

namespace {

bool has_snap_source_gizmo(Entity3D &in_node) {
	for (const Ref<Entity3DGizmo> &gizmo : in_node.get_gizmos()) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		if (editor_gizmo.is_valid() && editor_gizmo->get_collision_meshes_are_snap_source()) {
			return true;
		}
	}
	return false;
}

// The node itself or one of its parents is in the set.
bool is_under_any(const Entity *in_node, const HashMap<ObjectID, Vector3> &in_set) {
	for (const Entity *current = in_node; current; current = current->get_parent()) {
		if (in_set.has(current->get_instance_id())) {
			return true;
		}
	}
	return false;
}

} //namespace

namespace EntityVertexSnap {

bool is_snap_source(Entity *in_node, bool in_use_collision) {
	if (!in_use_collision) {
		return Object::cast_to<GeometryInstance3D>(in_node);
	}
	if (Object::cast_to<CollisionShape3D>(in_node)) {
		return true;
	}
	Entity3D *spatial = Object::cast_to<Entity3D>(in_node);
	return spatial && has_snap_source_gizmo(*spatial);
}

bool has_snap_target(Entity *in_node, bool in_use_collision) {
	if (is_snap_source(in_node, in_use_collision)) {
		return true;
	}
	for (int i = 0; i < in_node->get_child_count(); i++) {
		if (has_snap_target(in_node->get_child(i), in_use_collision)) {
			return true;
		}
	}
	return false;
}

} //namespace EntityVertexSnap

using Entity3DEditorConstants::VERTEX_SNAP_THRESHOLD;

bool Entity3DEditorViewport::_snap_to_vertex(const Vector3 &in_world_vertex, const Point2 &in_screen_pos, float &io_closest_screen_dist, Vector3 &out_vertex_world) const {
	if (camera->is_position_behind(in_world_vertex)) {
		return false;
	}

	const float distance = camera->unproject_position(in_world_vertex).distance_to(in_screen_pos);
	if (!(distance < io_closest_screen_dist)) {
		return false;
	}
	io_closest_screen_dist = distance;
	out_vertex_world = in_world_vertex;
	return true;
}

// Walks the bounding volume tree of the mesh. A branch whose screen rectangle is further away than the best vertex so far is skipped.
bool Entity3DEditorViewport::_snap_to_mesh_vertices(const TriangleMesh &in_mesh, const Transform3D &in_global, const Point2 &in_screen_pos, float &io_closest_screen_dist, Vector3 &out_vertex_world) const {
	const Vector<TriangleMesh::BVH> &tree = in_mesh.get_bvh();
	if (tree.is_empty()) {
		return false;
	}
	const Vector<TriangleMesh::Triangle> &triangles = in_mesh.get_triangles();
	const Vector<Vector3> &vertices = in_mesh.get_vertices();

	bool found = false;
	LocalVector<int> pending;
	pending.push_back(tree.size() - 1);
	while (!pending.is_empty()) {
		const TriangleMesh::BVH &branch = tree[pending[pending.size() - 1]];
		pending.resize(pending.size() - 1);

		if (_min_screen_dist_to_aabb(branch.aabb, in_global, in_screen_pos) >= io_closest_screen_dist) {
			continue;
		}
		if (branch.face_index < 0) {
			pending.push_back(branch.left);
			pending.push_back(branch.right);
			continue;
		}

		for (const int corner : triangles[branch.face_index].indices) {
			if (_snap_to_vertex(in_global.xform(vertices[corner]), in_screen_pos, io_closest_screen_dist, out_vertex_world)) {
				found = true;
			}
		}
	}
	return found;
}

bool Entity3DEditorViewport::_find_closest_vertex_on_node(const Point2 &in_screen_pos, Entity3D *in_node_arg, float &out_closest_screen_dist, Vector3 &out_vertex_world) const {
	const bool use_collision = Entity3DEditor::get_singleton()->is_vertex_snap_use_collision();
	// A collision shape is drawn from line segments, so their end points are vertices too.
	const bool walk_segments = use_collision && Object::cast_to<CollisionShape3D>(in_node_arg);
	const Transform3D global = in_node_arg->get_global_transform();

	bool found = false;
	for (const Ref<Entity3DGizmo> &gizmo : in_node_arg->get_gizmos()) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		if (editor_gizmo.is_null()) {
			continue;
		}

		if (walk_segments) {
			for (const Vector3 &end_point : editor_gizmo->get_collision_segments()) {
				if (_snap_to_vertex(global.xform(end_point), in_screen_pos, out_closest_screen_dist, out_vertex_world)) {
					found = true;
				}
			}
		}

		if (use_collision && !editor_gizmo->get_collision_meshes_are_snap_source()) {
			continue;
		}
		for (const Ref<TriangleMesh> &mesh : editor_gizmo->get_collision_meshes()) {
			if (mesh.is_valid() && mesh->is_valid() && _snap_to_mesh_vertices(*mesh.ptr(), global, in_screen_pos, out_closest_screen_dist, out_vertex_world)) {
				found = true;
			}
		}
	}
	return found;
}

bool Entity3DEditorViewport::_find_closest_vertex_in_scene(const Point2 &in_screen_pos, float in_threshold, Vector3 &out_vertex_world, const HashMap<ObjectID, Vector3> *in_exclude) {
	const Point2 corner_min(in_screen_pos.x - in_threshold, in_screen_pos.y - in_threshold);
	const Point2 corner_max(in_screen_pos.x + in_threshold, in_screen_pos.y + in_threshold);
	const bool use_collision = Entity3DEditor::get_singleton()->is_vertex_snap_use_collision();

	float closest = in_threshold;
	bool found = false;
	for (Entity3D *candidate : Entity3DEditor::get_singleton()->gizmo_bvh_frustum_query(_build_screen_frustum(corner_min, corner_max))) {
		if (!candidate || !EntityVertexSnap::is_snap_source(candidate, use_collision)) {
			continue;
		}
		// The nodes that are being dragged cannot snap to themselves.
		if (in_exclude && is_under_any(candidate, *in_exclude)) {
			continue;
		}
		if (_find_closest_vertex_on_node(in_screen_pos, candidate, closest, out_vertex_world)) {
			found = true;
		}
	}
	return found;
}

bool Entity3DEditorViewport::_find_closest_vertex_in_selection(const Point2 &in_screen_pos, float &io_threshold, Vector3 &out_vertex_world, bool &out_has_snap_source) const {
	const bool use_collision = spatial_editor->is_vertex_snap_use_collision();

	bool found = false;
	for (Entity *selected : editor_selection->get_top_selected_node_list()) {
		Entity3D *root = Object::cast_to<Entity3D>(selected);
		if (!root) {
			continue;
		}

		// Depth first through the spatial descendants. Later children are looked at first.
		LocalVector<Entity3D *> pending;
		pending.push_back(root);
		while (!pending.is_empty()) {
			Entity3D *node = pending[pending.size() - 1];
			pending.resize(pending.size() - 1);

			if (EntityVertexSnap::is_snap_source(node, use_collision)) {
				out_has_snap_source = true;
				if (_find_closest_vertex_on_node(in_screen_pos, node, io_threshold, out_vertex_world)) {
					found = true;
				}
			}
			for (int i = 0; i < node->get_child_count(); i++) {
				if (Entity3D *child = Object::cast_to<Entity3D>(node->get_child(i))) {
					pending.push_back(child);
				}
			}
		}
	}
	return found;
}

void Entity3DEditorViewport::_vertex_snap_update_source(const Point2 &in_screen_pos) {
	if (editor_selection->get_top_selected_node_list().is_empty()) {
		vertex_snap_has_source = false;
		return;
	}

	float threshold = VERTEX_SNAP_THRESHOLD * EDSCALE;
	Vector3 vertex;
	bool found = false;
	if (spatial_editor->is_vertex_snap_origin_mode()) {
		found = _find_closest_vertex_in_scene(in_screen_pos, threshold, vertex);
	} else {
		// The selection snaps by its own vertices. Only a selection with nothing to snap by falls back to the scene.
		bool selection_has_snap_source = false;
		found = _find_closest_vertex_in_selection(in_screen_pos, threshold, vertex, selection_has_snap_source);
		if (!found && !selection_has_snap_source) {
			found = _find_closest_vertex_in_scene(in_screen_pos, threshold, vertex);
		}
	}

	vertex_snap_has_source = found;
	if (found) {
		vertex_snap_source = vertex;
	}
}

void Entity3DEditorViewport::_vertex_snap_commit() {
	// The source follows the first node that still exists by how far that node was moved.
	for (const KeyValue<ObjectID, Vector3> &original : vertex_snap_original_positions) {
		if (Entity3D *node = ObjectRegistry::get_instance<Entity3D>(original.key)) {
			vertex_snap_source += node->get_global_position() - original.value;
			break;
		}
	}

	const HashMap<ObjectID, Vector3> moved(vertex_snap_original_positions);
	vertex_snap_dragging = false;
	vertex_snap_has_target = false;
	vertex_snap_original_positions.clear();
	if (!vertex_snap_mode) {
		vertex_snap_has_source = false;
		set_message("");
	}
	surface->queue_redraw();

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Vertex Snap"));
	for (const KeyValue<ObjectID, Vector3> &original : moved) {
		if (Entity3D *node = ObjectRegistry::get_instance<Entity3D>(original.key)) {
			history->add_do_method(node, "set_global_position", node->get_global_position());
			history->add_undo_method(node, "set_global_position", original.value);
		}
	}
	history->commit_action(false);
	_reset_follow_mode_count();
}

void Entity3DEditorViewport::_vertex_snap_cancel() {
	vertex_snap_mode = false;
	vertex_snap_keycode = Key::NONE;
	vertex_snap_dragging = false;
	vertex_snap_has_source = false;
	vertex_snap_has_target = false;

	for (const KeyValue<ObjectID, Vector3> &original : vertex_snap_original_positions) {
		if (Entity3D *node = ObjectRegistry::get_instance<Entity3D>(original.key)) {
			node->set_global_position(original.value);
		}
	}
	vertex_snap_original_positions.clear();

	set_message(TTR("Vertex snap canceled."), 3);
	surface->queue_redraw();
}

bool Entity3DEditorViewport::_is_vertex_occluded(const Vector3 &in_world_pos, const Vector2 &in_screen_pos) const {
	const Vector3 origin = get_ray_pos(in_screen_pos);
	const float vertex_distance = origin.distance_to(in_world_pos);

	for (Entity3D *candidate : Entity3DEditor::get_singleton()->gizmo_bvh_ray_query(origin, origin + get_ray(in_screen_pos) * camera->get_far())) {
		if (!candidate) {
			continue;
		}
		for (const Ref<Entity3DGizmo> &gizmo : candidate->get_gizmos()) {
			const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
			real_t distance = 0;
			// A small margin keeps the surface that holds the vertex from hiding it.
			if (editor_gizmo.is_valid() && _intersect_gizmo(editor_gizmo, in_screen_pos, origin, distance) && distance < vertex_distance - 0.01f) {
				return true;
			}
		}
	}
	return false;
}

bool Entity3DEditorViewport::_intersect_gizmo(const Ref<EditorEntity3DGizmo> &in_gizmo, const Point2 &in_screen_pos, const Vector3 &in_origin, real_t &out_distance) const {
	Vector3 point;
	Vector3 normal;
	if (!in_gizmo->intersect_ray(camera, in_screen_pos, point, normal)) {
		return false;
	}
	out_distance = in_origin.distance_to(point);
	return true;
}

bool Entity3DEditorViewport::_handle_vertex_snap_key(const Ref<InputEventKey> &in_key) {
	const bool pressed = in_key->is_pressed();
	const bool active = vertex_snap_mode || vertex_snap_dragging;

	if (!active && pressed && _edit.mode == TRANSFORM_NONE) {
		// The shortcut counts with or without Shift, so Shift can still extend the selection.
		const Ref<InputEventKey> without_shift = in_key->duplicate();
		without_shift->set_shift_pressed(false);
		if (ED_IS_SHORTCUT("spatial_editor/vertex_snap", without_shift)) {
			vertex_snap_mode = true;
			vertex_snap_keycode = in_key->get_physical_keycode() != Key::NONE ? in_key->get_physical_keycode() : in_key->get_keycode();
			_disable_follow_mode();
			set_message(TTR("Vertex Snap"));
			_vertex_snap_update_source(_edit.mouse_pos);
			surface->queue_redraw();
			return false;
		}
	}

	if (vertex_snap_mode && !pressed && in_key->get_physical_keycode() == vertex_snap_keycode) {
		vertex_snap_mode = false;
		vertex_snap_keycode = Key::NONE;
		if (!vertex_snap_dragging) {
			vertex_snap_has_source = false;
			vertex_snap_has_target = false;
			set_message("");
			surface->queue_redraw();
		}
		return false;
	}

	if (active && pressed && in_key->get_keycode() == Key::ESCAPE) {
		if (vertex_snap_dragging) {
			_vertex_snap_cancel();
		} else {
			vertex_snap_has_source = false;
			surface->queue_redraw();
		}
		vertex_snap_mode = false;
		vertex_snap_keycode = Key::NONE;
		set_message("");
		return true;
	}
	return false;
}

bool Entity3DEditorViewport::_handle_vertex_snap_click(const Ref<InputEventMouseButton> &in_button) {
	if (!vertex_snap_mode && !vertex_snap_dragging) {
		return false;
	}

	const MouseButton button = in_button->get_button_index();
	if (button == MouseButton::RIGHT && in_button->is_pressed() && vertex_snap_dragging) {
		_vertex_snap_cancel();
		return true;
	}
	if (button != MouseButton::LEFT) {
		return false;
	}

	if (in_button->is_pressed()) {
		_vertex_snap_press(in_button->get_position());
	} else if (vertex_snap_dragging) {
		_vertex_snap_commit();
	}
	return true;
}

void Entity3DEditorViewport::_vertex_snap_press(const Point2 &in_pos) {
	const List<Entity *> &selection = editor_selection->get_top_selected_node_list();

	// Without a node that has vertices to snap from, the origin of the selection is the source.
	bool use_origin_snap = spatial_editor->is_vertex_snap_origin_mode();
	if (!use_origin_snap) {
		bool has_target = false;
		for (Entity *node : selection) {
			if (EntityVertexSnap::has_snap_target(node, spatial_editor->is_vertex_snap_use_collision())) {
				has_target = true;
				break;
			}
		}
		use_origin_snap = !has_target;
	}

	if (use_origin_snap || !vertex_snap_has_source) {
		_vertex_snap_update_source(in_pos);
	}
	if (!vertex_snap_has_source || selection.is_empty()) {
		return;
	}

	vertex_snap_original_positions.clear();
	for (Entity *node : selection) {
		if (Entity3D *spatial = Object::cast_to<Entity3D>(node)) {
			vertex_snap_original_positions[spatial->get_instance_id()] = spatial->get_global_position();
		}
	}

	if (use_origin_snap) {
		_snap_selection_to_source();
		vertex_snap_original_positions.clear();
		spatial_editor->update_transform_gizmo();
		_reset_follow_mode_count();
	} else {
		vertex_snap_dragging = true;
		vertex_snap_drag_plane = Plane(camera->get_global_transform().basis.get_column(2), vertex_snap_source);
	}
	surface->queue_redraw();
}

void Entity3DEditorViewport::_snap_selection_to_source() {
	Entity3D *selected = spatial_editor->get_single_selected_node();
	Entity3DEditorSelectedItem *item = selected ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(selected) : nullptr;

	if (item && item->gizmo.is_valid() && !item->subgizmos.is_empty()) {
		const Vector3 local_target = selected->get_global_transform().affine_inverse().xform(vertex_snap_source);
		Vector<int> ids;
		Vector<Transform3D> restores;
		for (const KeyValue<int, Transform3D> &entry : item->subgizmos) {
			const Transform3D original = item->gizmo->get_subgizmo_transform(entry.key);
			ids.push_back(entry.key);
			restores.push_back(original);

			Transform3D snapped = original;
			snapped.origin = local_target;
			item->gizmo->set_subgizmo_transform(entry.key, snapped);
		}
		item->gizmo->commit_subgizmos(ids, restores, false);
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Vertex Snap"));
	for (const KeyValue<ObjectID, Vector3> &original : vertex_snap_original_positions) {
		if (Entity3D *node = ObjectRegistry::get_instance<Entity3D>(original.key)) {
			node->set_global_position(vertex_snap_source);
			history->add_do_method(node, "set_global_position", vertex_snap_source);
			history->add_undo_method(node, "set_global_position", original.value);
		}
	}
	history->commit_action(false);
}

void Entity3DEditorViewport::_vertex_snap_move(const Point2 &in_pos) {
	surface->queue_redraw();
	if (!vertex_snap_dragging) {
		_vertex_snap_update_source(in_pos);
		return;
	}

	Vector3 displacement;
	bool has_displacement = false;
	Vector3 target;
	if (_find_closest_vertex_in_scene(in_pos, VERTEX_SNAP_THRESHOLD * EDSCALE, target, &vertex_snap_original_positions)) {
		vertex_snap_target = target;
		vertex_snap_has_target = true;
		displacement = target - vertex_snap_source;
		has_displacement = true;
		set_message(TTR("Vertex Snap (Snapped)"));
	} else {
		vertex_snap_has_target = false;
		Vector3 intersection;
		if (vertex_snap_drag_plane.intersects_ray(get_ray_pos(in_pos), get_ray(in_pos), &intersection)) {
			displacement = intersection - vertex_snap_source;
			has_displacement = true;
		}
		set_message(TTR("Vertex Snap"));
	}
	if (!has_displacement) {
		return;
	}

	for (const KeyValue<ObjectID, Vector3> &original : vertex_snap_original_positions) {
		if (Entity3D *node = ObjectRegistry::get_instance<Entity3D>(original.key)) {
			node->set_global_position(original.value + displacement);
		}
	}
}

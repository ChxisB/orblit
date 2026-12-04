/**************************************************************************/
/*  runtime_entity_select_picking.cpp                                     */

#ifdef DEBUG_ENABLED

#include "scene/debugger/runtime_entity_select.h"

#ifndef SPATIAL_DISABLED

#include "core/math/geometry_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/popup_menu.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#include "scene/spatial/physics/collision_object_spatial.h"
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"
#endif

// The hits of one box selection. A node is listed once, at its first hit.
struct RuntimeSelectRectHits {
	Vector3 distance_origin;
	Vector<DebuggerHelpers::SelectResult> &items;
	HashSet<Entity *> listed;

	// Nearer nodes get a higher order, so they sort first.
	[[nodiscard]] int order_of(const Vector3 &in_point) const { return -distance_origin.distance_to(in_point); }

	void add(Entity *in_node, int in_order) {
		if (!in_node || listed.has(in_node)) {
			return;
		}
		listed.insert(in_node);
		DebuggerHelpers::SelectResult hit;
		hit.item = in_node;
		hit.order = in_order;
		items.push_back(hit);
	}
};

#ifndef PHYSICS_SPATIAL_DISABLED
// The nodes behind a body's collision shapes are selectable too.
static Vector<Entity *> _runtime_select_shape_owners(CollisionObject3D *in_body) {
	Vector<Entity *> owners;
	if (!in_body) {
		return owners;
	}
	List<uint32_t> ids;
	in_body->get_shape_owners(&ids);
	for (const uint32_t id : ids) {
		Entity *owner = Object::cast_to<Entity>(in_body->shape_owner_get_owner(id));
		if (owner) {
			owners.push_back(owner);
		}
	}
	return owners;
}

// Every body and area along the ray: it is cast again with each one excluded.
static void _runtime_select_ray_bodies(const Window *in_root, const Vector3 &in_from, const Vector3 &in_to, Vector<DebuggerHelpers::SelectResult> &r_items) {
	PhysicsDirectSpaceState3D *space = in_root->get_world_3d()->get_direct_space_state();
	PS3DT::RayResult result;
	HashSet<RID> excluded;
	PS3DT::RayParameters params;
	params.from = in_from;
	params.to = in_to;
	params.collide_with_areas = true;

	for (;;) {
		params.exclude = excluded;
		if (!space->intersect_ray(params, result)) {
			return;
		}
		excluded.insert(result.rid);

		DebuggerHelpers::SelectResult hit;
		hit.order = -in_from.distance_to(result.position);
		for (Entity *owner : _runtime_select_shape_owners(ObjectRegistry::get_instance<CollisionObject3D>(result.collider_id))) {
			hit.item = owner;
			r_items.push_back(hit);
		}
		hit.item = ObjectRegistry::get_instance<Entity>(result.collider_id);
		// A body made through the physics server may have no node behind it.
		if (hit.item) {
			r_items.push_back(hit);
		}
	}
}

// Bodies and areas inside the frustum, up to what one shape query returns.
static void _runtime_select_frustum_bodies(const Window *in_root, const Vector<Plane> &in_frustum, RuntimeSelectRectHits &r_hits) {
	Ref<ConvexPolygonShape3D> shape;
	shape.instantiate();
	shape->set_points(Geometry3D::compute_convex_mesh_points(in_frustum.ptr(), in_frustum.size()));

	PhysicsDirectSpaceState3D *space = in_root->get_world_3d()->get_direct_space_state();
	PS3DT::ShapeResult results[32];
	PS3DT::ShapeParameters params;
	params.shape_rid = shape->get_rid();
	params.collide_with_areas = true;
	const int count = space->intersect_shape(params, results, 32);

	for (int i = 0; i < count; i++) {
		const Entity3D *body = ObjectRegistry::get_instance<Entity3D>(results[i].collider_id);
		if (!body) {
			continue;
		}
		const int order = r_hits.order_of(body->get_global_transform().origin);
		for (Entity *owner : _runtime_select_shape_owners(ObjectRegistry::get_instance<CollisionObject3D>(results[i].collider_id))) {
			r_hits.add(owner, order);
		}
		r_hits.add(ObjectRegistry::get_instance<Entity>(results[i].collider_id), order);
	}
}
#endif // PHYSICS_SPATIAL_DISABLED

// Tests the triangles themselves, as the culled bounds are too loose to click.
static void _runtime_select_ray_meshes(const Window *in_root, const Vector3 &in_from, const Vector3 &in_ray, real_t in_length, Vector<DebuggerHelpers::SelectResult> &r_items) {
	const Vector<ObjectID> instances = RS::get_singleton()->instances_cull_ray(in_from, in_from + in_ray * in_length, in_root->get_world_3d()->get_scenario());
	for (const ObjectID instance : instances) {
		GeometryInstance3D *geometry = ObjectRegistry::get_instance<GeometryInstance3D>(instance);
		if (!geometry) {
			continue;
		}
		const Ref<TriangleMesh> triangles = geometry->generate_triangle_mesh();
		if (triangles.is_null()) {
			continue;
		}

		const Transform3D global = geometry->get_global_transform();
		const Transform3D local = global.affine_inverse();
		Vector3 point;
		Vector3 normal;
		if (triangles->intersect_ray(local.xform(in_from), local.basis.xform(in_ray).normalized(), point, normal)) {
			DebuggerHelpers::SelectResult hit;
			hit.item = geometry;
			hit.order = -in_from.distance_to(global.xform(point));
			r_items.push_back(hit);
		}
	}
}

static bool _runtime_select_mesh_in_frustum(GeometryInstance3D *in_geometry, const Vector<Plane> &in_frustum) {
	const Ref<TriangleMesh> triangles = in_geometry->generate_triangle_mesh();
	if (triangles.is_null()) {
		return false;
	}

	// The triangle mesh takes scale separately from the rotation and position.
	Transform3D global = in_geometry->get_global_transform();
	const Vector3 mesh_scale = global.get_basis().get_scale();
	global.orthonormalize();
	const Transform3D local = global.affine_inverse();

	Vector<Plane> planes;
	planes.resize(in_frustum.size());
	for (int i = 0; i < in_frustum.size(); i++) {
		planes.write[i] = local.xform(in_frustum[i]);
	}
	const Vector<Vector3> points = Geometry3D::compute_convex_mesh_points(planes.ptr(), planes.size());
	return triangles->inside_convex_shape(planes.ptr(), planes.size(), points.ptr(), points.size(), mesh_scale);
}

static void _runtime_select_frustum_meshes(const Window *in_root, const Vector<Plane> &in_frustum, RuntimeSelectRectHits &r_hits) {
	const Vector<ObjectID> instances = RS::get_singleton()->instances_cull_convex(in_frustum, in_root->get_world_3d()->get_scenario());
	for (const ObjectID instance : instances) {
		GeometryInstance3D *geometry = ObjectRegistry::get_instance<GeometryInstance3D>(instance);
		if (geometry && _runtime_select_mesh_in_frustum(geometry, in_frustum)) {
			r_hits.add(geometry, r_hits.order_of(geometry->get_global_transform().orthonormalized().origin));
		}
	}
}

// The world point under a screen position, `in_point.z` past the near plane.
static Vector3 _runtime_select_screen_to_world(const Window *in_root, const Camera3D *in_camera, const Vector3 &in_point) {
	const Size2 size = in_root->get_size();
	const real_t depth = in_camera->get_near() + in_point.z;
	const Projection projection = Projection::create_perspective(in_camera->get_fov(), size.aspect(), depth, in_camera->get_far());
	const Vector2 half = projection.get_viewport_half_extents();
	const real_t x = ((in_point.x / size.width) * 2.0 - 1.0) * half.x;
	const real_t y = ((1.0 - (in_point.y / size.height)) * 2.0 - 1.0) * half.y;
	return in_camera->get_camera_transform().xform(Vector3(x, y, -depth));
}

// Four sides through the camera and the rect, then the near and far planes.
static Vector<Plane> _runtime_select_frustum(const Window *in_root, const Camera3D *in_camera, const Rect2 &in_rect) {
	const Vector3 camera_position = in_camera->get_global_position();
	const real_t znear = in_camera->get_near();
	// Corners taken too near the camera make unstable planes.
	const real_t depth = MAX(0.0, 5.0 - znear);
	const Rect2 rect = in_rect.abs();
	const Point2 end = rect.position + rect.size;
	const Vector3 corners[4] = {
		Vector3(rect.position.x, rect.position.y, depth),
		Vector3(end.x, rect.position.y, depth),
		Vector3(end.x, end.y, depth),
		Vector3(rect.position.x, end.y, depth),
	};

	Vector<Plane> frustum;
	for (int i = 0; i < 4; i++) {
		const Vector3 from = _runtime_select_screen_to_world(in_root, in_camera, corners[i]);
		const Vector3 to = _runtime_select_screen_to_world(in_root, in_camera, corners[(i + 1) % 4]);
		frustum.push_back(Plane(from, to, camera_position));
	}

	Plane near_plane(in_camera->get_global_transform().basis.get_column(2), camera_position);
	near_plane.d -= znear;
	frustum.push_back(near_plane);

	Plane far_plane = -near_plane;
	far_plane.d += in_camera->get_far();
	frustum.push_back(far_plane);
	return frustum;
}

// A grouped node stands for its outermost group.
static DebuggerHelpers::SelectResult _runtime_select_group_of(const Window *in_root, const DebuggerHelpers::SelectResult &in_hit, const Point2 &in_click) {
	DebuggerHelpers::SelectResult result = in_hit;
	for (Entity *node = in_hit.item; node && node != in_root; node = node->get_parent()) {
		if (!node->has_meta("_edit_group_")) {
			continue;
		}
		result.item = node;
		// A 3D group sorts by its own distance, not by that of the hit.
		const Entity3D *node_3d = Object::cast_to<Entity3D>(node);
		if (node_3d) {
			const Vector3 eye = in_root->get_camera_3d()->project_ray_origin(in_click);
			result.order = -eye.distance_to(node_3d->get_global_transform().origin);
		}
	}
	return result;
}

static void _runtime_select_drop_repeats(Vector<DebuggerHelpers::SelectResult> &r_items) {
	HashSet<Entity *> seen;
	for (int i = 0; i < r_items.size(); i++) {
		if (seen.has(r_items[i].item)) {
			r_items.remove_at(i);
			i--;
		} else {
			seen.insert(r_items[i].item);
		}
	}
}

void RuntimeEntitySelect::_find_3d_items_at_pos(const Point2 &in_pos_arg, Vector<DebuggerHelpers::SelectResult> &out_items) const {
	const Window *root = Stage::get_singleton()->get_root();
	const Camera3D *camera = root->get_camera_3d();
	if (!camera) {
		return;
	}

	const Vector3 ray = camera->project_ray_normal(in_pos_arg);
	const Vector3 from = camera->project_ray_origin(in_pos_arg);
#ifndef PHYSICS_SPATIAL_DISABLED
	_runtime_select_ray_bodies(root, from, from + ray * camera->get_far(), out_items);
#endif
	_runtime_select_ray_meshes(root, from, ray, camera->get_far(), out_items);
}

void RuntimeEntitySelect::_find_3d_items_at_rect(const Rect2 &in_rect_arg, Vector<DebuggerHelpers::SelectResult> &out_items) const {
	const Window *root = Stage::get_singleton()->get_root();
	const Camera3D *camera = root->get_camera_3d();
	if (!camera) {
		return;
	}

	RuntimeSelectRectHits hits{ camera->project_ray_origin(in_rect_arg.position + in_rect_arg.size / 2), out_items, {} };
	const Vector<Plane> frustum = _runtime_select_frustum(root, camera, in_rect_arg);
#ifndef PHYSICS_SPATIAL_DISABLED
	_runtime_select_frustum_bodies(root, frustum, hits);
#endif
	_runtime_select_frustum_meshes(root, frustum, hits);
}

void RuntimeEntitySelect::_physics_frame() {
	if (node_select_type != NODE_TYPE_3D) {
		return;
	}
	// A box is picked once released, and a click only while one is pending.
	if (selection_drag_state != SELECTION_DRAG_END && (selection_drag_state == SELECTION_DRAG_MOVE || !selection_position.is_finite())) {
		return;
	}

	const Window *root = Stage::get_singleton()->get_root();
	Vector<DebuggerHelpers::SelectResult> items;
	if (selection_drag_state == SELECTION_DRAG_END && selection_drag_area.get_area() > SELECTION_MIN_AREA) {
		_find_3d_items_at_rect(selection_drag_area, items);
	} else if (selection_position.is_finite()) {
		_find_3d_items_at_pos(selection_position, items);
	}

	if ((prefer_group_selection || avoid_locked_nodes) && !list_shortcut_pressed && node_select_mode == SELECT_MODE_SINGLE) {
		_apply_group_and_lock_rules(root, items);
	}
	_runtime_select_drop_repeats(items);
	items.sort();

	if (selection_drag_state == SELECTION_DRAG_END) {
		if (_finish_3d_box_drag(items)) {
			return;
		}
	} else if (_start_3d_box_drag(items)) {
		return;
	}
	_take_3d_click(items);
}

void RuntimeEntitySelect::_apply_group_and_lock_rules(const Window *in_root, Vector<DebuggerHelpers::SelectResult> &r_items) const {
	for (int i = 0; i < r_items.size(); i++) {
		DebuggerHelpers::SelectResult picked = r_items[i];
		if (prefer_group_selection) {
			picked = _runtime_select_group_of(in_root, picked, selection_position);
		}
		if (avoid_locked_nodes && CanvasItemManipulator::is_node_locked(picked.item)) {
			r_items.remove_at(i);
			i--;
			continue;
		}
		r_items.write[i] = picked;
	}
}

// Returns whether the box was big enough to select with. A smaller one is
// handled as a click.
bool RuntimeEntitySelect::_finish_3d_box_drag(const Vector<DebuggerHelpers::SelectResult> &in_items) {
	selection_position = Point2(Math::INF, Math::INF);
	selection_drag_state = SELECTION_DRAG_NONE;

	const bool is_box = selection_drag_area.get_area() > SELECTION_MIN_AREA;
	if (is_box && !in_items.is_empty()) {
		Vector<Entity *> nodes;
		for (const DebuggerHelpers::SelectResult &hit : in_items) {
			nodes.append(hit.item);
		}
		_send_ids(nodes, multi_shortcut_pressed);
	}
	_update_selection_drag();
	return is_box;
}

// Starts a box drag on empty space, or anywhere with the multi select key held.
// Returns whether the click has to wait for the release.
bool RuntimeEntitySelect::_start_3d_box_drag(const Vector<DebuggerHelpers::SelectResult> &in_items) {
	const bool wants_list = list_shortcut_pressed || node_select_mode == SELECT_MODE_LIST;
	if (wants_list || (!multi_shortcut_pressed && !in_items.is_empty())) {
		return false;
	}

	if (!multi_shortcut_pressed && (!selected_ci_nodes.is_empty() || !selected_3d_nodes.is_empty())) {
		_clear_selection();
	}
	selection_drag_state = SELECTION_DRAG_MOVE;
	selection_drag_area.position = selection_position;
	return multi_shortcut_pressed;
}

void RuntimeEntitySelect::_take_3d_click(const Vector<DebuggerHelpers::SelectResult> &in_items) {
	const bool wants_list = list_shortcut_pressed || node_select_mode == SELECT_MODE_LIST;
	const bool take_top = in_items.size() == 1 || (!list_shortcut_pressed && node_select_mode == SELECT_MODE_SINGLE);
	if (!in_items.is_empty() && take_top) {
		selection_position = Point2(Math::INF, Math::INF);
		_send_ids({ in_items[0].item }, multi_shortcut_pressed, true);
		return;
	}

	if (!in_items.is_empty() && !selection_list && wants_list) {
		Array nodes;
		nodes.reserve(in_items.size());
		for (const DebuggerHelpers::SelectResult &hit : in_items) {
			nodes.append(hit.item);
		}
		_open_selection_list(nodes, selection_position, multi_shortcut_pressed);
	}
	selection_position = Point2(Math::INF, Math::INF);
}

#endif // SPATIAL_DISABLED

#endif // DEBUG_ENABLED

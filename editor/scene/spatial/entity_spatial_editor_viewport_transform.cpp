/**************************************************************************/
/*  entity_spatial_editor_viewport_transform.cpp                          */

#include "core/math/math_funcs.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_data.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_selection_walk.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/camera_spatial.h"

using namespace Entity3DEditorConstants;
using EntitySelectionWalk::for_each_selected_item;

namespace {

struct PreservedChild {
	Entity3D *node = nullptr;
	Transform3D global;
};

// The direct children that keep their place in the world while their parent is transformed.
Vector<PreservedChild> collect_preserved_children(Entity3D &in_parent, bool in_can_preserve_owned) {
	Vector<PreservedChild> preserved;
	for (Entity *entry : in_parent.iterate_children()) {
		Entity3D *child = Object::cast_to<Entity3D>(entry);
		if (child && (in_can_preserve_owned || child->get_owner() != &in_parent)) {
			PreservedChild keep;
			keep.node = child;
			keep.global = child->get_global_transform();
			preserved.push_back(keep);
		}
	}
	return preserved;
}

// A request without a kind is a bug of the caller. It reports an error and leaves the node where it is.
Transform3D compute_transform_or_report(const EntityTransformRules::TransformRequest &in_request) {
	Transform3D transform;
	if (!EntityTransformRules::compute_transform(in_request, transform)) {
		PRINT_ERROR("Invalid mode in '_compute_transform'");
	}
	return transform;
}

// A rotation or move is announced in the status line before the mouse has moved.
String describe_start(EntityTransformRules::Kind in_kind) {
	switch (in_kind) {
		case EntityTransformRules::Kind::ROTATE:
			return vformat(TTR("Rotating %s degrees."), String::num(0, 0));
		case EntityTransformRules::Kind::TRANSLATE:
			return vformat(TTR("Translating: %s"), vformat("%.0v", Vector3()));
		case EntityTransformRules::Kind::SCALE:
			return vformat(TTR("Scaling: %s"), vformat("%.0v", Vector3()));
		case EntityTransformRules::Kind::NONE:
			break;
	}
	return String();
}

struct NumericEdit {
	Vector3 motion;
	double extra = 0.0;
	String message;
};

// Turns typed digits into a motion. The status line shows what the digits mean for the kind of edit.
NumericEdit make_numeric_edit(EntityTransformRules::Kind in_kind, double in_value, const Vector3 &in_axes) {
	NumericEdit edit;
	edit.motion = in_axes;
	switch (in_kind) {
		case EntityTransformRules::Kind::TRANSLATE:
			edit.motion *= in_value;
			edit.message = vformat(TTR("Translating %s."), edit.motion);
			break;
		case EntityTransformRules::Kind::ROTATE:
			edit.extra = Math::deg_to_rad(in_value);
			edit.message = vformat(TTR("Rotating %f degrees."), in_value);
			break;
		case EntityTransformRules::Kind::SCALE:
			// The typed value is the change from a size of one, so a typed -0.5 halves a node.
			edit.motion *= (in_value - 1.0);
			edit.message = vformat(TTR("Scaling %s."), edit.motion);
			break;
		case EntityTransformRules::Kind::NONE:
			break;
	}
	return edit;
}

void remember_original(Entity3DEditorSelectedItem &in_item) {
	in_item.original_local = in_item.sp->get_local_gizmo_transform();
	in_item.original = in_item.sp->get_global_gizmo_transform();
}

} //namespace

void Entity3DEditorViewport::_compute_edit(const Point2 &in_point) {
	_edit.original_local = spatial_editor->are_local_coords_enabled();
	_edit.click_ray = get_ray(in_point);
	_edit.click_ray_pos = get_ray_pos(in_point);
	_edit.plane = TRANSFORM_VIEW;
	spatial_editor->update_transform_gizmo();
	_edit.center = spatial_editor->get_gizmo_transform().origin;

	Entity3D *single = spatial_editor->get_single_selected_node();
	Entity3DEditorSelectedItem *single_item = single ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(single) : nullptr;
	const List<Entity *> &top_nodes = editor_selection->get_top_selected_node_list();

	if (single_item && single_item->gizmo.is_valid()) {
		// Sub-gizmos move on their own, so the node keeps its transform from the start.
		for (const KeyValue<int, Transform3D> &entry : single_item->subgizmos) {
			single_item->subgizmos[entry.key] = single_item->gizmo->get_subgizmo_transform(entry.key);
		}
		single_item->original_local = single->get_transform();
		single_item->original = single->get_global_transform();
	} else {
		for (Entity *node : top_nodes) {
			Entity3D *spatial = Object::cast_to<Entity3D>(node);
			Entity3DEditorSelectedItem *item = spatial ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(spatial) : nullptr;
			if (item) {
				remember_original(*item);
			}
		}
	}

	if (!spatial_editor->is_preserve_children_transform_enabled() || !_edit.children_original_globals.is_empty()) {
		return;
	}
	for (Entity *node : top_nodes) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		if (!spatial) {
			continue;
		}
		for (Entity *entry : spatial->iterate_children()) {
			if (Entity3D *child = Object::cast_to<Entity3D>(entry)) {
				_edit.children_original_globals[child] = child->get_global_transform();
			}
		}
	}
}

real_t Entity3DEditorViewport::_screen_space_selection_cost(const Vector3 &in_center, const float in_radius, const Vector3 &in_pos_arg) {
	const Vector3 camera_up = camera->get_transform().basis.get_column(1).normalized();

	// The distance of the hit from the center, in units of the size that the handle has on screen. Squared, so
	// that a hit near the center of a small handle beats a hit near the edge of a big one.
	const Point2 center_on_screen = point_to_screen(in_center);
	const real_t handle_size = center_on_screen.distance_to(point_to_screen(in_center + camera_up * in_radius));
	const real_t hit_distance = center_on_screen.distance_to(point_to_screen(in_pos_arg));
	return Math::pow(hit_distance / MAX(handle_size, 1.0), 2.0);
}

bool Entity3DEditorViewport::_pick_grab_handle(const EntityGizmoPicking::GizmoFrame &in_frame, const EntityGizmoPicking::PickRay &in_ray, const Point2 &in_screen_pos, bool in_highlight_only, bool in_scale) {
	EntityGizmoPicking::ArrowLayout layout;
	layout.offset = in_scale ? GIZMO_SCALE_OFFSET : GIZMO_ARROW_OFFSET;
	layout.size = in_scale ? GIZMO_SCALE_SIZE : GIZMO_ARROW_SIZE;

	Vector<EntityGizmoPicking::GrabCandidate> candidates;
	EntityGizmoPicking::collect_arrow_candidates(in_frame, in_ray, layout, candidates);
	const bool orthogonal = camera->get_projection() == Camera3D::ProjectionType::PROJECTION_ORTHOGONAL;
	EntityGizmoPicking::collect_plane_candidates(in_frame, in_ray, camera->get_global_position(), orthogonal, candidates);

	// The handle that looks closest to the pointer wins. Handles that are equally close go to the first one.
	const EntityGizmoPicking::GrabCandidate *picked = nullptr;
	real_t picked_cost = 1e20;
	for (const EntityGizmoPicking::GrabCandidate &candidate : candidates) {
		const real_t cost = _screen_space_selection_cost(candidate.center, candidate.radius, candidate.hit);
		if (cost < picked_cost) {
			picked_cost = cost;
			picked = &candidate;
		}
	}
	if (!picked) {
		return false;
	}

	if (in_highlight_only) {
		const int first_highlight = in_scale ? 9 : 0;
		const int plane_offset = in_scale ? 3 : 6;
		spatial_editor->select_gizmo_highlight_axis(picked->axis + first_highlight + (picked->is_plane ? plane_offset : 0));
		return true;
	}

	_edit.mode = in_scale ? TRANSFORM_SCALE : TRANSFORM_TRANSLATE;
	_compute_edit(in_screen_pos);
	_edit.plane = TransformPlane(TRANSFORM_X_AXIS + picked->axis + (picked->is_plane ? 3 : 0));
	return true;
}

void Entity3DEditorViewport::_begin_rotation_edit(const Point2 &in_screen_pos, TransformPlane in_plane, const Vector3 &in_axis) {
	_edit.mode = TRANSFORM_ROTATE;
	_compute_edit(in_screen_pos);
	_edit.plane = in_plane;
	_edit.accumulated_rotation_angle = 0.0;
	_edit.rotation_angle = 0.0;
	_edit.rotation_axis = in_axis;
	_edit.gizmo_initiated = true;
}

bool Entity3DEditorViewport::_pick_rotation_handle(const EntityGizmoPicking::GizmoFrame &in_frame, const EntityGizmoPicking::PickRay &in_ray, const Point2 &in_screen_pos, bool in_highlight_only) {
	EntityGizmoPicking::RotationOptions options;
	options.camera_normal = _get_camera_normal();
	options.view_ring_scale = spatial_editor->gizmo_view_rotation_scale;
	options.trackball_enabled = spatial_editor->is_trackball_enabled();

	const EntityGizmoPicking::RotationPick pick = EntityGizmoPicking::pick_rotation_handle(in_frame, in_ray, options);
	using Kind = EntityGizmoPicking::RotationPick::Kind;
	if (pick.kind == Kind::NONE) {
		return false;
	}

	if (in_highlight_only) {
		const int highlight = pick.kind == Kind::AXIS ? pick.axis + 3 : (pick.kind == Kind::VIEW_RING ? GIZMO_HIGHLIGHT_AXIS_VIEW_ROTATION : GIZMO_HIGHLIGHT_AXIS_TRACKBALL);
		spatial_editor->select_gizmo_highlight_axis(highlight);
		return true;
	}

	switch (pick.kind) {
		case Kind::VIEW_RING:
			_begin_rotation_edit(in_screen_pos, TRANSFORM_VIEW, options.camera_normal);
			_edit.view_axis_local = spatial_editor->get_gizmo_transform().basis.xform_inv(options.camera_normal).normalized();
			break;
		case Kind::TRACKBALL:
			_begin_rotation_edit(in_screen_pos, TRANSFORM_VIEW, options.camera_normal);
			_edit.is_trackball = true;
			_edit.show_rotation_line = false;
			spatial_editor->select_gizmo_highlight_axis(-1);
			break;
		default:
			_begin_rotation_edit(in_screen_pos, TransformPlane(TRANSFORM_X_AXIS + pick.axis), in_frame.transform.basis.get_column(pick.axis).normalized());
			break;
	}
	return true;
}

bool Entity3DEditorViewport::_transform_gizmo_select(const Vector2 &in_screenpos, bool in_highlight_only) {
	if (!spatial_editor->is_gizmo_visible()) {
		return false;
	}
	if (get_selected_count() == 0) {
		if (in_highlight_only) {
			spatial_editor->select_gizmo_highlight_axis(-1);
		}
		return false;
	}

	EntityGizmoPicking::GizmoFrame frame;
	frame.transform = spatial_editor->get_gizmo_transform();
	frame.scale = gizmo_scale;
	EntityGizmoPicking::PickRay ray;
	ray.origin = get_ray_pos(in_screenpos);
	ray.direction = get_ray(in_screenpos);

	const Entity3DEditor::ToolMode mode = spatial_editor->get_tool_mode();
	const bool transform_tool = mode == Entity3DEditor::TOOL_MODE_TRANSFORM;
	bool handled = false;
	if (transform_tool || mode == Entity3DEditor::TOOL_MODE_MOVE) {
		handled = _pick_grab_handle(frame, ray, in_screenpos, in_highlight_only, false);
	}
	if (!handled && (transform_tool || mode == Entity3DEditor::TOOL_MODE_ROTATE)) {
		handled = _pick_rotation_handle(frame, ray, in_screenpos, in_highlight_only);
	}
	if (!handled && mode == Entity3DEditor::TOOL_MODE_SCALE) {
		handled = _pick_grab_handle(frame, ray, in_screenpos, in_highlight_only, true);
	}

	if (!handled && in_highlight_only) {
		spatial_editor->select_gizmo_highlight_axis(-1);
	}
	return handled;
}

void Entity3DEditorViewport::_transform_gizmo_apply(Entity3D *in_node_arg, const Transform3D &in_transform, bool in_local) {
	if (in_transform.basis.determinant() == 0) {
		return;
	}

	Vector<PreservedChild> preserved;
	const bool preserve_children = spatial_editor->is_preserve_children_transform_enabled();
	if (preserve_children) {
		preserved = collect_preserved_children(*in_node_arg, spatial_editor->can_preserve_owned_children_transform(in_node_arg));
	}

	if (in_local) {
		in_node_arg->set_transform(in_transform);
	} else {
		in_node_arg->set_global_transform(in_transform);
	}

	for (const PreservedChild &child : preserved) {
		child.node->set_global_transform(child.global);
	}
}

void Entity3DEditorViewport::_reset_transform(TransformType in_type_arg) {
	const List<Entity *> selection = editor_selection->get_full_selected_node_list();
	if (selection.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Reset Transform"));
	for (Entity *node : selection) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		if (!spatial) {
			continue;
		}

		switch (in_type_arg) {
			case TransformType::POSITION:
				history->add_undo_method(spatial, "set_position", spatial->get_position());
				history->add_do_method(spatial, "set_position", Vector3());
				break;
			case TransformType::ROTATION:
				history->add_undo_method(spatial, "set_rotation", spatial->get_rotation());
				history->add_do_method(spatial, "set_rotation", Vector3());
				break;
			case TransformType::SCALE:
				history->add_undo_method(spatial, "set_scale", spatial->get_scale());
				history->add_do_method(spatial, "set_scale", Vector3(1, 1, 1));
				break;
		}
	}
	history->commit_action();
}

void Entity3DEditorViewport::cancel_transform() {
	for_each_selected_item(*editor_selection, [](Entity3D &in_spatial, Entity3DEditorSelectedItem &in_item) {
		if (in_item.gizmo.is_valid()) {
			Vector<int> ids;
			Vector<Transform3D> initial;
			for (const KeyValue<int, Transform3D> &entry : in_item.subgizmos) {
				ids.push_back(entry.key);
				initial.push_back(entry.value);
			}
			in_item.gizmo->commit_subgizmos(ids, initial, true);
		}
		in_spatial.set_global_transform(in_item.original);
	});

	for (const KeyValue<Entity3D *, Transform3D> &child : _edit.children_original_globals) {
		child.key->set_global_transform(child.value);
	}

	collision_reposition = false;
	finish_transform();
	set_message(TTRC("Transform Aborted."), 3);
}

void Entity3DEditorViewport::begin_transform(TransformMode in_mode, bool instant) {
	if (previewing || get_selected_count() == 0 || !_has_unlocked_selection()) {
		return;
	}

	_edit.children_original_globals.clear();
	_edit.mode = in_mode;
	_compute_edit(_edit.mouse_pos);
	_edit.instant = instant;
	_reset_drag_progress();
	_edit.gizmo_initiated = false;

	if (in_mode == TRANSFORM_ROTATE) {
		_edit.show_rotation_line = true;
	}
	if (in_mode != TRANSFORM_NONE) {
		set_message(describe_start(static_cast<EntityTransformRules::Kind>(in_mode)));
	}
	update_transform_gizmo_view();
	set_input_enabled(instant);
	surface->queue_redraw();
}

// Applies the current transform operation to the undo history.
void Entity3DEditorViewport::commit_transform() {
	RETURN_IF(_edit.mode == TRANSFORM_NONE);
	static const char *const ACTION_NAMES[4] = {
		TTRC("None"),
		TTRC("Rotate"),
		// TRANSLATORS: This refers to the movement that changes the position of an object.
		TTRC("Translate"),
		TTRC("Scale"),
	};

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(ACTION_NAMES[_edit.mode]);

	static const char *const CHANNELS[4] = { "", "rotation", "position", "scale" };
	const String channel = CHANNELS[_edit.mode];
	AnimationPlayerEditor *animation_editor = AnimationPlayerEditor::get_singleton();
	for_each_selected_item(*editor_selection, [history, animation_editor, &channel](Entity3D &in_spatial, Entity3DEditorSelectedItem &in_item) {
		history->add_do_method(&in_spatial, "set_transform", in_spatial.get_local_gizmo_transform());
		history->add_undo_method(&in_spatial, "set_transform", in_item.original_local);
		animation_editor->note_change(&in_spatial, channel);
		// Turning or resizing around a shared center moves things too.
		if (!in_spatial.get_local_gizmo_transform().origin.is_equal_approx(in_item.original_local.origin)) {
			animation_editor->note_change(&in_spatial, "position");
		}
	});

	for (const KeyValue<Entity3D *, Transform3D> &child : _edit.children_original_globals) {
		history->add_do_method(child.key, "set_global_transform", child.key->get_global_transform());
		history->add_undo_method(child.key, "set_global_transform", child.value);
		// A child that stays put has moved within its parent, so playback needs its key too.
		animation_editor->note_change(child.key, channel);
		animation_editor->note_change(child.key, "position");
	}
	history->commit_action();

	collision_reposition = false;
	finish_transform();
	_reset_follow_mode_count();
	set_message("");
}

// Cleans up after a transform operation was committed or canceled.
void Entity3DEditorViewport::finish_transform() {
	_edit.mode = TRANSFORM_NONE;
	_edit.instant = false;
	_edit.numeric_input = 0;
	_edit.numeric_next_decimal = 0;
	_edit.numeric_negate = false;
	_edit.is_trackball = false;
	_reset_drag_progress();
	_edit.gizmo_initiated = false;
	_edit.children_original_globals.clear();

	spatial_editor->set_local_coords_enabled(_edit.original_local);
	spatial_editor->update_transform_gizmo();
	surface->queue_redraw();
	set_input_enabled(false);
	clicked = ObjectID();
}

void Entity3DEditorViewport::_reset_drag_progress() {
	_edit.initial_click_vector = Vector3();
	_edit.previous_rotation_vector = Vector3();
	_edit.accumulated_rotation_angle = 0.0;
	_edit.rotation_angle = 0.0;
}

bool Entity3DEditorViewport::_drag_uses_local_coords() const {
	// A drag in the view plane works in the world. Rotations and axis drags follow the local setting.
	const bool view_plane_drag = _edit.plane == TRANSFORM_VIEW && _edit.mode != TRANSFORM_ROTATE;
	return spatial_editor->are_local_coords_enabled() && !view_plane_drag;
}

void Entity3DEditorViewport::_apply_subgizmo_transforms(Entity3DEditorSelectedItem &in_item, const EntityTransformRules::TransformRequest &in_request) {
	for (KeyValue<int, Transform3D> &sub : in_item.subgizmos) {
		EntityTransformRules::TransformRequest request = in_request;
		request.original = in_item.original * sub.value;
		request.original_local = sub.value;
		// A sub-gizmo is always orthogonal, except in the view plane.
		request.orthogonal = _edit.plane != TRANSFORM_VIEW;

		Transform3D result = compute_transform_or_report(request);
		if (!in_request.local) {
			result = in_item.original.affine_inverse() * result;
		}
		in_item.gizmo->set_subgizmo_transform(sub.key, result);
	}
}

void Entity3DEditorViewport::apply_transform(Vector3 in_motion, double in_snap) {
	const bool local_coords = _drag_uses_local_coords();

	EntityTransformRules::TransformRequest base;
	base.kind = static_cast<EntityTransformRules::Kind>(_edit.mode);
	base.motion = in_motion;
	base.extra = in_snap;
	base.local = local_coords;
	base.view_axis = _edit.plane == TRANSFORM_VIEW && (_edit.mode != TRANSFORM_ROTATE || !spatial_editor->are_local_coords_enabled());
	base.snap = spatial_editor->is_snap_enabled();
	base.center = _edit.center;

	for (Entity *node : editor_selection->get_top_selected_node_list()) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		Entity3DEditorSelectedItem *item = spatial ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(spatial) : nullptr;
		if (!item || (spatial->has_meta("_edit_lock_") && !spatial_editor->is_gizmo_visible())) {
			continue;
		}

		if (item->gizmo.is_valid()) {
			_apply_subgizmo_transforms(*item, base);
			continue;
		}

		EntityTransformRules::TransformRequest request = base;
		request.original = item->original;
		request.original_local = item->original_local;
		request.orthogonal = spatial->get_rotation_edit_mode() != Entity3D::ROTATION_EDIT_MODE_BASIS && _edit.plane != TRANSFORM_VIEW;

		_transform_gizmo_apply(item->sp, compute_transform_or_report(request), local_coords);
	}

	spatial_editor->update_transform_gizmo();
	surface->queue_redraw();
}

EntityTransformRules::DragContext Entity3DEditorViewport::_get_drag_context() const {
	EntityTransformRules::DragContext context;
	context.gizmo_basis = spatial_editor->get_gizmo_transform().basis;
	context.center = _edit.center;
	context.camera_normal = _get_camera_normal();
	return context;
}

// Where the pointer ray, and the ray of the first click, meet a plane.
bool Entity3DEditorViewport::_intersect_drag_plane(const Plane &in_plane, Vector3 &out_click, Vector3 &out_point) const {
	return in_plane.intersects_ray(get_ray_pos(_edit.mouse_pos), get_ray(_edit.mouse_pos), &out_point) && in_plane.intersects_ray(_edit.click_ray_pos, _edit.click_ray, &out_click);
}

void Entity3DEditorViewport::_update_scale_drag(bool in_shift, double in_default_step) {
	const EntityTransformRules::Handle handle = static_cast<EntityTransformRules::Handle>(_edit.plane);
	const EntityTransformRules::DragContext context = _get_drag_context();
	const EntityTransformRules::DragSurface drag_surface = EntityTransformRules::get_drag_surface(handle, EntityTransformRules::Kind::SCALE, context);

	Vector3 click;
	Vector3 point;
	Vector3 motion;
	if (!_intersect_drag_plane(drag_surface.plane, click, point) || !EntityTransformRules::get_scale_motion(drag_surface, handle, in_shift, context, click, point, motion)) {
		return;
	}

	const double step = spatial_editor->is_snap_enabled() ? spatial_editor->get_scale_snap() / 100 : in_default_step;
	Vector3 shown = motion;
	shown.snapf(step);
	// TRANSLATORS: Refers to changing the scale of a node in the 3D editor.
	set_message(vformat(TTR("Scaling: %s"), vformat("%.*v", Math::range_step_decimals(in_default_step), shown)));

	if (_drag_uses_local_coords()) {
		motion = _edit.original.basis.inverse().xform(motion);
	}
	apply_transform(motion, step);
}

void Entity3DEditorViewport::_update_translate_drag(double in_default_step) {
	const EntityTransformRules::Handle handle = static_cast<EntityTransformRules::Handle>(_edit.plane);
	const EntityTransformRules::DragSurface drag_surface = EntityTransformRules::get_drag_surface(handle, EntityTransformRules::Kind::TRANSLATE, _get_drag_context());

	Vector3 click;
	Vector3 point;
	if (!_intersect_drag_plane(drag_surface.plane, click, point)) {
		return;
	}

	Vector3 motion = EntityTransformRules::get_translate_motion(drag_surface, handle, click, point);
	const double step = spatial_editor->is_snap_enabled() ? spatial_editor->get_translate_snap() : in_default_step;
	Vector3 shown = motion;
	shown.snapf(step);
	// TRANSLATORS: Refers to changing the position of a node in the 3D editor.
	set_message(vformat(TTR("Translating: %s"), vformat("%.*v", Math::range_step_decimals(in_default_step), shown)));

	if (_drag_uses_local_coords()) {
		motion = spatial_editor->get_gizmo_transform().basis.inverse().xform(motion);
	}
	apply_transform(motion, step);
}

void Entity3DEditorViewport::_update_trackball_drag() {
	const Vector2 pointer_input = (_edit.mouse_pos - _edit.original_mouse_pos) * (TRACKBALL_SENSITIVITY * EDSCALE);

	// The ball turns about the camera axes: sideways drags about the up axis, and vertical drags about the right axis.
	const Transform3D camera_pose = view_3d_controller->to_camera_transform();
	const Vector3 camera_right = camera_pose.basis.get_column(0).normalized();
	const Vector3 camera_up = camera_pose.basis.get_column(1).normalized();
	Vector3 axis = camera_up * pointer_input.x + camera_right * pointer_input.y;

	real_t angle = axis.length();
	if (!(angle > 0.0f)) {
		return;
	}
	axis /= angle;

	if (spatial_editor->is_snap_enabled()) {
		double degrees = Math::rad_to_deg(angle);
		degrees = Math::snapped(degrees, spatial_editor->get_rotate_snap());
		angle = Math::deg_to_rad(degrees);
	}

	set_message(vformat(TTR("Rotating %s degrees."), String::num(Math::rad_to_deg(angle), 2)));
	apply_transform(axis, angle);
}

// Adds the turn since the last event to the total, and works out the angle that is shown and applied.
void Entity3DEditorViewport::_track_rotation_angle(const EntityTransformRules::RotationAxes &in_axes, const Plane &in_plane, const Vector3 &in_click, const Vector3 &in_point, double in_default_step) {
	const Vector3 current_vector = (in_point - _edit.center).normalized();
	if (_edit.previous_rotation_vector != Vector3()) {
		_edit.accumulated_rotation_angle += _edit.previous_rotation_vector.signed_angle_to(current_vector, in_axes.global_axis);
	}
	_edit.previous_rotation_vector = current_vector;

	const bool snapping = spatial_editor->is_snap_enabled();
	const double step = snapping ? spatial_editor->get_rotate_snap() : in_default_step;

	// An axis that is nearly edge-on to the camera cannot be followed around the center, and the turn comes from the motion along the rim.
	static const float edge_on_threshold = Math::cos(Math::deg_to_rad(85.0f));
	if (Math::abs(in_plane.normal.dot(in_axes.global_axis)) < edge_on_threshold) {
		_edit.show_rotation_line = false;
		const Vector3 rim_direction = in_plane.normal.cross(in_axes.global_axis);
		const float along_rim = (in_point - in_click).dot(rim_direction);
		const double rim_angle = (along_rim * (Math::PI / 2.0f)) / (gizmo_scale * GIZMO_CIRCLE_SIZE);
		_edit.rotation_angle = snapping ? EntityTransformRules::snap_angle(rim_angle, step) : rim_angle;
	} else {
		_edit.show_rotation_line = true;
		_edit.rotation_angle = snapping ? EntityTransformRules::snap_angle(_edit.accumulated_rotation_angle, step) : _edit.accumulated_rotation_angle;
	}

	const int decimals = Math::range_step_decimals(step);
	set_message(vformat(TTR("Rotating %s degrees."), String::num(Math::rad_to_deg(_edit.rotation_angle), decimals)));
}

void Entity3DEditorViewport::_update_rotate_drag(double in_default_step) {
	if (_edit.is_trackball) {
		_update_trackball_drag();
		return;
	}

	const EntityTransformRules::DragContext context = _get_drag_context();
	const bool perspective = camera->get_projection() == Camera3D::PROJECTION_PERSPECTIVE;
	const Plane rotation_plane = EntityTransformRules::get_rotation_plane(context, _get_camera_position(), perspective);
	const EntityTransformRules::RotationAxes axes = EntityTransformRules::get_rotation_axes(static_cast<EntityTransformRules::Handle>(_edit.plane), _edit.view_axis_local, context);

	Vector3 click;
	Vector3 point;
	if (!_intersect_drag_plane(rotation_plane, click, point)) {
		return;
	}

	// The first event of a drag fixes where the turn starts. The ray of the click is taken on the plane of the axis when it can be.
	if (_edit.initial_click_vector == Vector3()) {
		Vector3 on_axis_plane;
		const bool hit_axis_plane = Plane(axes.global_axis, _edit.center).intersects_ray(_edit.click_ray_pos, _edit.click_ray, &on_axis_plane);
		_edit.initial_click_vector = ((hit_axis_plane ? on_axis_plane : click) - _edit.center).normalized();
		_edit.previous_rotation_vector = (point - _edit.center).normalized();
		_edit.accumulated_rotation_angle = 0.0;
		_edit.rotation_angle = 0.0;
	}

	_track_rotation_angle(axes, rotation_plane, click, point, in_default_step);
	apply_transform(_drag_uses_local_coords() ? axes.local_axis : axes.global_axis, _edit.rotation_angle);
}

// Updates the current transform operation in response to input.
void Entity3DEditorViewport::update_transform(bool in_shift) {
	const double default_step = GET_EDITOR_SETTING("interface/inspector/default_float_step");

	switch (_edit.mode) {
		case TRANSFORM_SCALE:
			_update_scale_drag(in_shift, default_step);
			break;
		case TRANSFORM_TRANSLATE:
			_update_translate_drag(default_step);
			break;
		case TRANSFORM_ROTATE:
			_update_rotate_drag(default_step);
			break;
		default:
			break;
	}
}

void Entity3DEditorViewport::update_transform_numeric() {
	if (_edit.mode == TRANSFORM_NONE) {
		RETURN_AFTER_ERROR_MSG("_edit.mode cannot be TRANSFORM_NONE in update_transform_numeric.");
	}

	const auto kind = static_cast<EntityTransformRules::Kind>(_edit.mode);
	const double value = _edit.numeric_input * (_edit.numeric_negate ? -1 : 1);
	const NumericEdit edit = make_numeric_edit(kind, value, EntityTransformRules::get_numeric_axes(static_cast<EntityTransformRules::Handle>(_edit.plane), kind, _edit.view_axis_local));
	if (!edit.message.is_empty()) {
		set_message(edit.message);
	}
	apply_transform(edit.motion, edit.extra);
}

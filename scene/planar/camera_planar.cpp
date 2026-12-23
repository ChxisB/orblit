/**************************************************************************/
/*  camera_planar.cpp                                                         */

#include "camera_planar.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"

namespace {

// Keeps the camera within the drag margins of its target along one axis. The
// reaches are negative when the zoom mirrors that axis.
real_t drag_toward(real_t in_camera, real_t in_target, real_t in_begin_reach, real_t in_end_reach) {
	const real_t one_bound = in_target + in_begin_reach;
	const real_t other_bound = in_target - in_end_reach;
	return CLAMP(in_camera, MIN(one_bound, other_bound), MAX(one_bound, other_bound));
}

// Where a drag offset from -1 to 1 puts the camera, relative to its target.
real_t drag_displacement(real_t in_half_view, real_t in_offset, real_t in_begin_margin, real_t in_end_margin) {
	return in_half_view * (in_offset < 0 ? in_end_margin : in_begin_margin) * in_offset;
}

// The move along one axis that puts a view inside the limits. Limits too narrow
// to hold the view center it on them.
real_t shift_into_limits(real_t in_start, real_t in_size, real_t in_begin, real_t in_end) {
	if (in_begin > in_end - in_size) {
		return (in_begin + in_end - in_size) / 2 - in_start;
	}
	return CLAMP(in_start, in_begin, in_end - in_size) - in_start;
}

} // namespace

bool Camera2D::_is_custom_viewport_freed() const {
	return custom_viewport_id.is_valid() && !ObjectRegistry::get_instance(custom_viewport_id);
}

Viewport *Camera2D::_find_custom_viewport() const {
	return Object::cast_to<Viewport>(ObjectRegistry::get_instance(custom_viewport_id));
}

// Null outside a stage, and once the custom viewport has been freed.
Viewport *Camera2D::_get_target_viewport() const {
	return _is_custom_viewport_freed() ? nullptr : viewport;
}

Size2 Camera2D::_get_camera_screen_size() const {
	if (is_part_of_edited_scene()) {
		return Size2(GET_PROJECT_SETTING_CACHED(real_t, "display/window/size/viewport_width"), GET_PROJECT_SETTING_CACHED(real_t, "display/window/size/viewport_height"));
	}
	RETURN_VALUE_IF_NULL(viewport, Size2());
	return viewport->get_visible_rect().size;
}

// The share of the remaining way covered this tick. Capped so that a long tick
// arrives instead of overshooting.
real_t Camera2D::_get_smoothing_weight(real_t in_speed) const {
	const bool on_step = process_callback == CAMERA2D_PROCESS_PHYSICS || is_physics_interpolated_and_enabled();
	const real_t delta = on_step ? get_step_delta() : get_frame_delta();
	return MIN(in_speed * delta, (real_t)1.0);
}

Vector2 Camera2D::_get_drag_displacement(const Size2 &in_view_size) const {
	// In world units like the drag margins, so an offset of one lands on a margin.
	const Size2 half = in_view_size * 0.5 * zoom_scale;
	return Vector2(
			drag_displacement(half.x, drag_horizontal_offset, drag_margin[SIDE_LEFT], drag_margin[SIDE_RIGHT]),
			drag_displacement(half.y, drag_vertical_offset, drag_margin[SIDE_TOP], drag_margin[SIDE_BOTTOM]));
}

// Maps the screen onto the part of the world seen with the camera at in_position.
Transform2D Camera2D::_get_view_transform(const Point2 &in_position, const Size2 &in_view_size) const {
	Transform2D view(camera_angle, zoom_scale, 0, Point2());
	const bool centered = anchor_mode == ANCHOR_MODE_DRAG_CENTER;
	view.columns[2] = centered ? in_position - view.basis_xform(in_view_size * 0.5) : in_position;
	return view;
}

// Works on the box around the view, so a turned or mirrored view stays inside.
Vector2 Camera2D::_get_limit_shift(const Transform2D &in_view, const Size2 &in_view_size) const {
	const Rect2 bounds = in_view.xform(Rect2(Point2(), in_view_size));
	return Vector2(
			shift_into_limits(bounds.position.x, bounds.size.x, limit[SIDE_LEFT], limit[SIDE_RIGHT]),
			shift_into_limits(bounds.position.y, bounds.size.y, limit[SIDE_TOP], limit[SIDE_BOTTOM]));
}

void Camera2D::_follow_target(const Point2 &in_target, const Size2 &in_view_size) {
	if (anchor_mode == ANCHOR_MODE_FIXED_TOP_LEFT) {
		camera_pos = in_target;
		return;
	}

	const Point2 placed = in_target + _get_drag_displacement(in_view_size);
	const Size2 reach = in_view_size * 0.5 * zoom_scale;
	const bool may_drag = !is_part_of_edited_scene();

	if (may_drag && drag_horizontal_enabled && !drag_horizontal_offset_changed) {
		camera_pos.x = drag_toward(camera_pos.x, in_target.x, reach.x * drag_margin[SIDE_LEFT], reach.x * drag_margin[SIDE_RIGHT]);
	} else {
		camera_pos.x = placed.x;
		drag_horizontal_offset_changed = false;
	}

	if (may_drag && drag_vertical_enabled && !drag_vertical_offset_changed) {
		camera_pos.y = drag_toward(camera_pos.y, in_target.y, reach.y * drag_margin[SIDE_TOP], reach.y * drag_margin[SIDE_BOTTOM]);
	} else {
		camera_pos.y = placed.y;
		drag_vertical_offset_changed = false;
	}
}

// Moves the camera towards its target. With position smoothing, what shows
// trails behind the camera.
void Camera2D::_update_position(const Size2 &in_view_size) {
	const Point2 target = get_global_position();
	if (first) {
		first = false;
		camera_pos = target;
		smoothed_camera_pos = target;
		return;
	}

	_follow_target(target, in_view_size);
	if (limit_enabled && limit_smoothing_enabled) {
		camera_pos += _get_limit_shift(_get_view_transform(camera_pos, in_view_size), in_view_size);
	}

	if (position_smoothing_enabled && !is_part_of_edited_scene()) {
		smoothed_camera_pos += (camera_pos - smoothed_camera_pos) * _get_smoothing_weight(position_smoothing_speed);
	} else {
		smoothed_camera_pos = camera_pos;
	}
}

// A rotating camera starts at its own angle and then eases into later turns.
void Camera2D::_update_rotation(bool in_snaps) {
	if (ignore_rotation) {
		return;
	}
	const real_t target = get_global_rotation();
	if (!in_snaps && rotation_smoothing_enabled && !is_part_of_edited_scene()) {
		camera_angle = Math::lerp_angle(camera_angle, target, _get_smoothing_weight(rotation_smoothing_speed));
	} else {
		camera_angle = target;
	}
}

Transform2D Camera2D::get_camera_transform() {
	if (!get_stage()) {
		return Transform2D();
	}
	RETURN_VALUE_IF(_is_custom_viewport_freed(), Transform2D());

	const Size2 view_size = _get_camera_screen_size();
	const bool snaps = first;
	_update_position(view_size);
	_update_rotation(snaps);

	Transform2D view = _get_view_transform(smoothed_camera_pos, view_size);
	if (limit_enabled && (!position_smoothing_enabled || !limit_smoothing_enabled)) {
		view.columns[2] += _get_limit_shift(view, view_size);
	}
	view.columns[2] += offset;

	camera_screen_center = view.xform(view_size * 0.5);
	return view.affine_inverse();
}

void Camera2D::_update_scroll() {
	Viewport *target = _get_target_viewport();
	if (!is_inside_stage() || !target) {
		return;
	}
	if (is_part_of_edited_scene()) {
		queue_redraw();
		return;
	}
	if (!is_current()) {
		return;
	}

	const Size2 screen_size = _get_camera_screen_size();
	Transform2D xform;
	if (is_physics_interpolated_and_enabled()) {
		xform = _interpolation_data.xform_prev.interpolate_with(_interpolation_data.xform_curr, Engine::get_singleton()->get_physics_interpolation_fraction());
		camera_screen_center = xform.affine_inverse().xform(screen_size * 0.5);
	} else {
		xform = get_camera_transform();
	}
	target->set_canvas_transform(xform);

	const Point2 screen_origin = camera_screen_center - screen_size * 0.5;
	get_stage()->call_group(group_name, CACHED_NAME("_camera_moved"), screen_origin);
}

// Shows a changed setting at once without counting it as a smoothing tick.
void Camera2D::_rescroll() {
	const Point2 smoothed = smoothed_camera_pos;
	_update_scroll();
	smoothed_camera_pos = smoothed;
}

// Chooses which frame callbacks keep the view up to date.
void Camera2D::_update_process_callback() {
	bool on_frame = false;
	bool on_step = false;
	if (is_physics_interpolated_and_enabled()) {
		on_frame = is_current();
		on_step = on_frame;
#ifdef TOOLS_ENABLED
		if (process_callback == CAMERA2D_PROCESS_IDLE) {
			PRINT_WARNING_ONCE("Camera2D overridden to physics process mode due to use of physics interpolation.");
		}
#endif
	} else if (!is_part_of_edited_scene()) {
		on_frame = process_callback == CAMERA2D_PROCESS_IDLE;
		on_step = !on_frame;
	}
	set_internal_frame_enabled(on_frame);
	set_internal_step_enabled(on_step);
}

// Keeps the previous transform one physics tick behind the current one. A moved
// transform can arrive before the tick's own update, so both call this first.
void Camera2D::_ensure_update_interpolation_data() {
	const uint64_t tick = Engine::get_singleton()->get_physics_frames();
	if (_interpolation_data.last_update_physics_tick != tick) {
		_interpolation_data.xform_prev = _interpolation_data.xform_curr;
		_interpolation_data.last_update_physics_tick = tick;
	}
}

void Camera2D::_join_viewport() {
	Viewport *custom = _find_custom_viewport();
	viewport = custom ? custom : get_viewport();

	group_name = "__cameras_" + itos(viewport->get_viewport_rid().get_id());
	canvas_group_name = "__cameras_c" + itos(canvas.get_id());
	add_to_group(group_name);
	add_to_group(canvas_group_name);
}

// Hands the viewport to another camera if this one is showing in it.
void Camera2D::_leave_viewport() {
	remove_from_group(group_name);
	remove_from_group(canvas_group_name);
	if (is_current()) {
		clear_current();
	}
}

void Camera2D::_enter_stage() {
	canvas = get_canvas();
	if (_is_custom_viewport_freed()) {
		custom_viewport_id = ObjectID();
	}
	_join_viewport();

	if (!is_part_of_edited_scene() && enabled && !viewport->get_camera_2d()) {
		make_current();
	}

	_update_process_callback();
	first = true;
	_update_scroll();

	// The reset sent on entering came before there was a viewport to measure.
	if (is_physics_interpolated_and_enabled()) {
		_interpolation_data.xform_curr = get_camera_transform();
		_interpolation_data.xform_prev = _interpolation_data.xform_curr;
	}
	_interpolation_data.accepting_resets = true;
}

void Camera2D::_exit_stage() {
	_leave_viewport();
	viewport = nullptr;
	just_exited_tree = true;
	_interpolation_data.accepting_resets = false;
	member_callable(this, &Camera2D::_reset_just_exited).call_deferred();
}

void Camera2D::_follow_transform_change() {
	const bool interpolated = is_physics_interpolated_and_enabled();
	if ((!position_smoothing_enabled && !interpolated) || is_part_of_edited_scene()) {
		_update_scroll();
	}
	if (interpolated) {
		_ensure_update_interpolation_data();
		if (Engine::get_singleton()->is_in_physics_frame()) {
			_interpolation_data.xform_curr = get_camera_transform();
		}
	}
}

#ifdef TOOLS_ENABLED
void Camera2D::_project_settings_changed() {
	if (screen_drawing_enabled) {
		queue_redraw();
	}
}

// Outlines an area of the game screen where it falls in the edited scene.
void Camera2D::_draw_screen_outline(const Rect2 &in_area, const Color &in_color, real_t in_width) {
	const Transform2D to_local = get_global_transform().affine_inverse() * get_camera_transform().affine_inverse();
	const Point2 end = in_area.get_end();
	const Point2 corners[4] = {
		to_local.xform(in_area.position),
		to_local.xform(Point2(end.x, in_area.position.y)),
		to_local.xform(end),
		to_local.xform(Point2(in_area.position.x, end.y)),
	};
	for (int i = 0; i < 4; i++) {
		draw_line(corners[i], corners[(i + 1) % 4], in_color, in_width);
	}
}

void Camera2D::_draw_editor_guides() {
	const real_t width = is_current() ? 3 : -1;
	const Size2 screen_size = _get_camera_screen_size();

	if (screen_drawing_enabled) {
		_draw_screen_outline(Rect2(Point2(), screen_size), Color(1, 0.4, 1, 0.63), width);
	}
	if (limit_enabled && limit_drawing_enabled) {
		draw_set_transform_matrix(get_global_transform().affine_inverse());
		draw_rect(get_limit_rect(), Color(1, 1, 0.25, 0.63), false, width);
		draw_set_transform_matrix(Transform2D());
	}
	if (margin_drawing_enabled) {
		const Size2 half = screen_size * 0.5;
		const Point2 begin = half - half * Vector2(drag_margin[SIDE_LEFT], drag_margin[SIDE_TOP]);
		const Point2 end = half + half * Vector2(drag_margin[SIDE_RIGHT], drag_margin[SIDE_BOTTOM]);
		_draw_screen_outline(Rect2(begin, end - begin), Color(0.25, 1, 1, 0.63), width);
	}
}
#endif // TOOLS_ENABLED

void Camera2D::_notification(int in_what) {
	switch (in_what) {
#ifdef TOOLS_ENABLED
		case NOTIFICATION_START: {
			if (is_part_of_edited_scene()) {
				ProjectSettings::get_singleton()->connect(CACHED_NAME("settings_changed"), member_callable(this, &Camera2D::_project_settings_changed));
			}
		} break;

		case NOTIFICATION_DRAW: {
			if (is_inside_stage() && is_part_of_edited_scene()) {
				_draw_editor_guides();
			}
		} break;
#endif

		case NOTIFICATION_INTERNAL_FRAME: {
			_update_scroll();
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			if (is_physics_interpolated_and_enabled()) {
				_ensure_update_interpolation_data();
				_interpolation_data.xform_curr = get_camera_transform();
			} else {
				_update_scroll();
			}
		} break;

		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			if (_interpolation_data.accepting_resets) {
				_interpolation_data.xform_curr = get_camera_transform();
				_interpolation_data.xform_prev = _interpolation_data.xform_curr;
				_update_process_callback();
			}
		} break;

		case NOTIFICATION_SUSPENDED:
		case NOTIFICATION_PAUSED: {
			if (is_physics_interpolated_and_enabled()) {
				_update_scroll();
			}
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_follow_transform_change();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_enter_stage();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_exit_stage();
		} break;
	}
}

void Camera2D::_make_current(Object *in_which) {
	Viewport *target = _get_target_viewport();
	if (!is_inside_stage() || !target) {
		return;
	}
	queue_redraw();

	if (in_which == this) {
		target->_camera_2d_set(this);
	} else if (target->get_camera_2d() == this) {
		target->_camera_2d_set(nullptr);
	}
	// A camera earlier in the group may already have taken the viewport, so
	// every camera checks its callbacks.
	_update_process_callback();
}

void Camera2D::make_current() {
	RETURN_IF(!enabled || !is_inside_stage());
	get_stage()->call_group(group_name, "_make_current", this);
	// The group call skips a camera that left the tree earlier in this frame.
	if (just_exited_tree) {
		_make_current(this);
	}
	_update_scroll();
	_update_process_callback();
}

void Camera2D::clear_current() {
	RETURN_IF(!is_current());

	Viewport *target = _get_target_viewport();
	if (target->is_inside_stage()) {
		target->assign_next_enabled_camera_2d(group_name);
	} else {
		target->_camera_2d_set(nullptr);
	}
	// Under physics interpolation only the current camera processes, so the one
	// that took over has to be switched on.
	Camera2D *next = target->get_camera_2d();
	if (next) {
		next->_update_process_callback();
	}
	_update_process_callback();
}

bool Camera2D::is_current() const {
	const Viewport *target = _get_target_viewport();
	return target && target->get_camera_2d() == this;
}

void Camera2D::set_enabled(bool in_enabled) {
	if (enabled == in_enabled) {
		return;
	}
	enabled = in_enabled;

	const Viewport *target = _get_target_viewport();
	if (!is_inside_stage() || !target) {
		return;
	}
	if (enabled && !target->get_camera_2d()) {
		make_current();
	} else if (!enabled && is_current()) {
		clear_current();
	}
}

bool Camera2D::is_enabled() const {
	return enabled;
}

void Camera2D::set_custom_viewport(Entity *in_viewport) {
	const Viewport *custom = Object::cast_to<Viewport>(in_viewport);
	const ObjectID id = custom ? custom->get_instance_id() : ObjectID();
	if (id == custom_viewport_id) {
		return;
	}

	const bool inside = is_inside_stage();
	if (inside) {
		_leave_viewport();
	}
	custom_viewport_id = id;
	if (inside) {
		_join_viewport();
	}
}

Entity *Camera2D::get_custom_viewport() const {
	return _find_custom_viewport();
}

void Camera2D::set_process_callback(Camera2DProcessCallback in_mode) {
	if (process_callback == in_mode) {
		return;
	}
	process_callback = in_mode;
	_update_process_callback();
}

Camera2D::Camera2DProcessCallback Camera2D::get_process_callback() const {
	return process_callback;
}

void Camera2D::set_zoom(const Vector2 &in_zoom) {
	// The view transform has no inverse at zero zoom.
	RETURN_IF_MSG(Math::is_zero_approx(in_zoom.x) || Math::is_zero_approx(in_zoom.y), "Zoom level must be different from 0 (can be negative).");

	zoom = in_zoom;
	zoom_scale = Vector2(1, 1) / zoom;
	_rescroll();
}

Vector2 Camera2D::get_zoom() const {
	return zoom;
}

void Camera2D::set_offset(const Vector2 &in_offset_arg) {
	if (offset == in_offset_arg) {
		return;
	}
	offset = in_offset_arg;
	_rescroll();
}

Vector2 Camera2D::get_offset() const {
	return offset;
}

void Camera2D::set_anchor_mode(AnchorMode in_anchor_mode) {
	if (anchor_mode == in_anchor_mode) {
		return;
	}
	anchor_mode = in_anchor_mode;
	_rescroll();
}

Camera2D::AnchorMode Camera2D::get_anchor_mode() const {
	return anchor_mode;
}

void Camera2D::set_ignore_rotation(bool in_ignore) {
	if (ignore_rotation == in_ignore) {
		return;
	}
	ignore_rotation = in_ignore;
	if (ignore_rotation) {
		camera_angle = 0.0;
	}
	_rescroll();
}

bool Camera2D::is_ignoring_rotation() const {
	return ignore_rotation;
}

void Camera2D::set_limit_enabled(bool in_limit_enabled) {
	if (limit_enabled == in_limit_enabled) {
		return;
	}
	limit_enabled = in_limit_enabled;
	_rescroll();
}

bool Camera2D::is_limit_enabled() const {
	return limit_enabled;
}

void Camera2D::set_limit(Side in_side, int in_limit) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	if (limit[in_side] == in_limit) {
		return;
	}
	limit[in_side] = in_limit;
	_rescroll();
}

int Camera2D::get_limit(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0);
	return limit[in_side];
}

void Camera2D::set_limit_rect(const Rect2i &in_limit_rect) {
	const Point2i end = in_limit_rect.get_end();
	set_limit(SIDE_LEFT, in_limit_rect.position.x);
	set_limit(SIDE_TOP, in_limit_rect.position.y);
	set_limit(SIDE_RIGHT, end.x);
	set_limit(SIDE_BOTTOM, end.y);
}

Rect2i Camera2D::get_limit_rect() const {
	return Rect2i(limit[SIDE_LEFT], limit[SIDE_TOP], limit[SIDE_RIGHT] - limit[SIDE_LEFT], limit[SIDE_BOTTOM] - limit[SIDE_TOP]);
}

void Camera2D::set_limit_smoothing_enabled(bool in_enabled) {
	if (limit_smoothing_enabled == in_enabled) {
		return;
	}
	limit_smoothing_enabled = in_enabled;
	_rescroll();
}

bool Camera2D::is_limit_smoothing_enabled() const {
	return limit_smoothing_enabled;
}

void Camera2D::set_drag_margin(Side in_side, real_t in_drag_margin) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	if (drag_margin[in_side] == in_drag_margin) {
		return;
	}
	drag_margin[in_side] = in_drag_margin;
	queue_redraw();
}

real_t Camera2D::get_drag_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0);
	return drag_margin[in_side];
}

void Camera2D::set_drag_horizontal_enabled(bool in_enabled) {
	drag_horizontal_enabled = in_enabled;
}

bool Camera2D::is_drag_horizontal_enabled() const {
	return drag_horizontal_enabled;
}

void Camera2D::set_drag_vertical_enabled(bool in_enabled) {
	drag_vertical_enabled = in_enabled;
}

bool Camera2D::is_drag_vertical_enabled() const {
	return drag_vertical_enabled;
}

void Camera2D::set_drag_horizontal_offset(real_t in_offset_arg) {
	if (drag_horizontal_offset == in_offset_arg) {
		return;
	}
	drag_horizontal_offset = in_offset_arg;
	drag_horizontal_offset_changed = true;
	_rescroll();
}

real_t Camera2D::get_drag_horizontal_offset() const {
	return drag_horizontal_offset;
}

void Camera2D::set_drag_vertical_offset(real_t in_offset_arg) {
	if (drag_vertical_offset == in_offset_arg) {
		return;
	}
	drag_vertical_offset = in_offset_arg;
	drag_vertical_offset_changed = true;
	_rescroll();
}

real_t Camera2D::get_drag_vertical_offset() const {
	return drag_vertical_offset;
}

Vector2 Camera2D::get_camera_position() const {
	return camera_pos;
}

Point2 Camera2D::get_camera_screen_center() const {
	return camera_screen_center;
}

real_t Camera2D::get_screen_rotation() const {
	return camera_angle;
}

void Camera2D::force_update_scroll() {
	_update_scroll();
}

void Camera2D::reset_smoothing() {
	_update_scroll();
	smoothed_camera_pos = camera_pos;
	// Draws from the destination, also while paused.
	_rescroll();
}

void Camera2D::align() {
	RETURN_IF(_is_custom_viewport_freed());

	const Point2 target = get_global_position();
	if (anchor_mode == ANCHOR_MODE_DRAG_CENTER) {
		camera_pos = target + _get_drag_displacement(_get_camera_screen_size());
	} else {
		camera_pos = target;
	}
	_update_scroll();
}

void Camera2D::set_position_smoothing_enabled(bool in_enabled) {
	position_smoothing_enabled = in_enabled;
}

bool Camera2D::is_position_smoothing_enabled() const {
	return position_smoothing_enabled;
}

void Camera2D::set_position_smoothing_speed(real_t in_speed) {
	position_smoothing_speed = MAX(0, in_speed);
}

real_t Camera2D::get_position_smoothing_speed() const {
	return position_smoothing_speed;
}

void Camera2D::set_rotation_smoothing_enabled(bool in_enabled) {
	rotation_smoothing_enabled = in_enabled;
}

bool Camera2D::is_rotation_smoothing_enabled() const {
	return rotation_smoothing_enabled;
}

void Camera2D::set_rotation_smoothing_speed(real_t in_speed) {
	rotation_smoothing_speed = MAX(0, in_speed);
}

real_t Camera2D::get_rotation_smoothing_speed() const {
	return rotation_smoothing_speed;
}

void Camera2D::set_screen_drawing_enabled(bool in_enabled) {
	screen_drawing_enabled = in_enabled;
#ifdef TOOLS_ENABLED
	queue_redraw();
#endif
}

bool Camera2D::is_screen_drawing_enabled() const {
	return screen_drawing_enabled;
}

void Camera2D::set_limit_drawing_enabled(bool in_enabled) {
	limit_drawing_enabled = in_enabled;
#ifdef TOOLS_ENABLED
	queue_redraw();
#endif
}

bool Camera2D::is_limit_drawing_enabled() const {
	return limit_drawing_enabled;
}

void Camera2D::set_margin_drawing_enabled(bool in_enabled) {
	margin_drawing_enabled = in_enabled;
#ifdef TOOLS_ENABLED
	queue_redraw();
#endif
}

bool Camera2D::is_margin_drawing_enabled() const {
	return margin_drawing_enabled;
}

void Camera2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &Camera2D::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &Camera2D::get_offset);

	ClassRegistry::bind_method(D_METHOD("set_anchor_mode", "anchor_mode"), &Camera2D::set_anchor_mode);
	ClassRegistry::bind_method(D_METHOD("get_anchor_mode"), &Camera2D::get_anchor_mode);

	ClassRegistry::bind_method(D_METHOD("set_ignore_rotation", "ignore"), &Camera2D::set_ignore_rotation);
	ClassRegistry::bind_method(D_METHOD("is_ignoring_rotation"), &Camera2D::is_ignoring_rotation);

	ClassRegistry::bind_method(D_METHOD("_update_scroll"), &Camera2D::_update_scroll);

	ClassRegistry::bind_method(D_METHOD("set_process_callback", "mode"), &Camera2D::set_process_callback);
	ClassRegistry::bind_method(D_METHOD("get_process_callback"), &Camera2D::get_process_callback);

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &Camera2D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &Camera2D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("make_current"), &Camera2D::make_current);
	ClassRegistry::bind_method(D_METHOD("is_current"), &Camera2D::is_current);
	ClassRegistry::bind_method(D_METHOD("_make_current"), &Camera2D::_make_current);

	ClassRegistry::bind_method(D_METHOD("set_limit_enabled", "limit_enabled"), &Camera2D::set_limit_enabled);
	ClassRegistry::bind_method(D_METHOD("is_limit_enabled"), &Camera2D::is_limit_enabled);

	ClassRegistry::bind_method(D_METHOD("set_limit", "margin", "limit"), &Camera2D::set_limit);
	ClassRegistry::bind_method(D_METHOD("get_limit", "margin"), &Camera2D::get_limit);
	ClassRegistry::bind_method(D_METHOD("_set_limit_rect", "rect"), &Camera2D::set_limit_rect);

	ClassRegistry::bind_method(D_METHOD("set_limit_smoothing_enabled", "limit_smoothing_enabled"), &Camera2D::set_limit_smoothing_enabled);
	ClassRegistry::bind_method(D_METHOD("is_limit_smoothing_enabled"), &Camera2D::is_limit_smoothing_enabled);

	ClassRegistry::bind_method(D_METHOD("set_drag_vertical_enabled", "enabled"), &Camera2D::set_drag_vertical_enabled);
	ClassRegistry::bind_method(D_METHOD("is_drag_vertical_enabled"), &Camera2D::is_drag_vertical_enabled);

	ClassRegistry::bind_method(D_METHOD("set_drag_horizontal_enabled", "enabled"), &Camera2D::set_drag_horizontal_enabled);
	ClassRegistry::bind_method(D_METHOD("is_drag_horizontal_enabled"), &Camera2D::is_drag_horizontal_enabled);

	ClassRegistry::bind_method(D_METHOD("set_drag_vertical_offset", "offset"), &Camera2D::set_drag_vertical_offset);
	ClassRegistry::bind_method(D_METHOD("get_drag_vertical_offset"), &Camera2D::get_drag_vertical_offset);

	ClassRegistry::bind_method(D_METHOD("set_drag_horizontal_offset", "offset"), &Camera2D::set_drag_horizontal_offset);
	ClassRegistry::bind_method(D_METHOD("get_drag_horizontal_offset"), &Camera2D::get_drag_horizontal_offset);

	ClassRegistry::bind_method(D_METHOD("set_drag_margin", "margin", "drag_margin"), &Camera2D::set_drag_margin);
	ClassRegistry::bind_method(D_METHOD("get_drag_margin", "margin"), &Camera2D::get_drag_margin);

	ClassRegistry::bind_method(D_METHOD("get_target_position"), &Camera2D::get_camera_position);
	ClassRegistry::bind_method(D_METHOD("get_screen_center_position"), &Camera2D::get_camera_screen_center);
	ClassRegistry::bind_method(D_METHOD("get_screen_rotation"), &Camera2D::get_screen_rotation);

	ClassRegistry::bind_method(D_METHOD("set_zoom", "zoom"), &Camera2D::set_zoom);
	ClassRegistry::bind_method(D_METHOD("get_zoom"), &Camera2D::get_zoom);

	ClassRegistry::bind_method(D_METHOD("set_custom_viewport", "viewport"), &Camera2D::set_custom_viewport);
	ClassRegistry::bind_method(D_METHOD("get_custom_viewport"), &Camera2D::get_custom_viewport);

	ClassRegistry::bind_method(D_METHOD("set_position_smoothing_speed", "position_smoothing_speed"), &Camera2D::set_position_smoothing_speed);
	ClassRegistry::bind_method(D_METHOD("get_position_smoothing_speed"), &Camera2D::get_position_smoothing_speed);

	ClassRegistry::bind_method(D_METHOD("set_position_smoothing_enabled", "enabled"), &Camera2D::set_position_smoothing_enabled);
	ClassRegistry::bind_method(D_METHOD("is_position_smoothing_enabled"), &Camera2D::is_position_smoothing_enabled);

	ClassRegistry::bind_method(D_METHOD("set_rotation_smoothing_enabled", "enabled"), &Camera2D::set_rotation_smoothing_enabled);
	ClassRegistry::bind_method(D_METHOD("is_rotation_smoothing_enabled"), &Camera2D::is_rotation_smoothing_enabled);

	ClassRegistry::bind_method(D_METHOD("set_rotation_smoothing_speed", "speed"), &Camera2D::set_rotation_smoothing_speed);
	ClassRegistry::bind_method(D_METHOD("get_rotation_smoothing_speed"), &Camera2D::get_rotation_smoothing_speed);

	ClassRegistry::bind_method(D_METHOD("force_update_scroll"), &Camera2D::force_update_scroll);
	ClassRegistry::bind_method(D_METHOD("reset_smoothing"), &Camera2D::reset_smoothing);
	ClassRegistry::bind_method(D_METHOD("align"), &Camera2D::align);

	ClassRegistry::bind_method(D_METHOD("set_screen_drawing_enabled", "screen_drawing_enabled"), &Camera2D::set_screen_drawing_enabled);
	ClassRegistry::bind_method(D_METHOD("is_screen_drawing_enabled"), &Camera2D::is_screen_drawing_enabled);

	ClassRegistry::bind_method(D_METHOD("set_limit_drawing_enabled", "limit_drawing_enabled"), &Camera2D::set_limit_drawing_enabled);
	ClassRegistry::bind_method(D_METHOD("is_limit_drawing_enabled"), &Camera2D::is_limit_drawing_enabled);

	ClassRegistry::bind_method(D_METHOD("set_margin_drawing_enabled", "margin_drawing_enabled"), &Camera2D::set_margin_drawing_enabled);
	ClassRegistry::bind_method(D_METHOD("is_margin_drawing_enabled"), &Camera2D::is_margin_drawing_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "anchor_mode", PROPERTY_HINT_ENUM, "Fixed Top Left,Drag Center"), "set_anchor_mode", "get_anchor_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ignore_rotation"), "set_ignore_rotation", "is_ignoring_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "zoom", PROPERTY_HINT_LINK), "set_zoom", "get_zoom");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "custom_viewport", PROPERTY_HINT_RESOURCE_TYPE, Viewport::get_static_class_name(), PROPERTY_USAGE_NONE), "set_custom_viewport", "get_custom_viewport");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "process_callback", PROPERTY_HINT_ENUM, "Physics,Idle"), "set_process_callback", "get_process_callback");

	ADD_GROUP("Limit", "limit_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "limit_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_limit_enabled", "is_limit_enabled");
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "limit_left", PROPERTY_HINT_NONE, "suffix:px"), "set_limit", "get_limit", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "limit_top", PROPERTY_HINT_NONE, "suffix:px"), "set_limit", "get_limit", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "limit_right", PROPERTY_HINT_NONE, "suffix:px"), "set_limit", "get_limit", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "limit_bottom", PROPERTY_HINT_NONE, "suffix:px"), "set_limit", "get_limit", SIDE_BOTTOM);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "limit_smoothed"), "set_limit_smoothing_enabled", "is_limit_smoothing_enabled");

	ADD_GROUP("Position Smoothing", "position_smoothing_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "position_smoothing_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_position_smoothing_enabled", "is_position_smoothing_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "position_smoothing_speed", PROPERTY_HINT_NONE, "suffix:px/s"), "set_position_smoothing_speed", "get_position_smoothing_speed");

	ADD_GROUP("Rotation Smoothing", "rotation_smoothing_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rotation_smoothing_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_rotation_smoothing_enabled", "is_rotation_smoothing_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rotation_smoothing_speed"), "set_rotation_smoothing_speed", "get_rotation_smoothing_speed");

	ADD_GROUP("Drag", "drag_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_horizontal_enabled"), "set_drag_horizontal_enabled", "is_drag_horizontal_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_vertical_enabled"), "set_drag_vertical_enabled", "is_drag_vertical_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag_horizontal_offset", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_drag_horizontal_offset", "get_drag_horizontal_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag_vertical_offset", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_drag_vertical_offset", "get_drag_vertical_offset");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "drag_left_margin", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_drag_margin", "get_drag_margin", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "drag_top_margin", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_drag_margin", "get_drag_margin", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "drag_right_margin", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_drag_margin", "get_drag_margin", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "drag_bottom_margin", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_drag_margin", "get_drag_margin", SIDE_BOTTOM);

	ADD_GROUP("Editor", "editor_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_draw_screen"), "set_screen_drawing_enabled", "is_screen_drawing_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_draw_limits"), "set_limit_drawing_enabled", "is_limit_drawing_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_draw_drag_margin"), "set_margin_drawing_enabled", "is_margin_drawing_enabled");

	BIND_ENUM_VALUE(ANCHOR_MODE_FIXED_TOP_LEFT);
	BIND_ENUM_VALUE(ANCHOR_MODE_DRAG_CENTER);
	BIND_ENUM_VALUE(CAMERA2D_PROCESS_PHYSICS);
	BIND_ENUM_VALUE(CAMERA2D_PROCESS_IDLE);
}

Camera2D::Camera2D() {
	set_notify_transform(true);
	set_hide_clip_children(true);
}

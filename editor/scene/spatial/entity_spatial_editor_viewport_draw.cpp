/**************************************************************************/
/*  entity_spatial_editor_viewport_draw.cpp                               */

#include "core/config/project_settings.h"
#include "core/math/math_funcs.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_overlay_math.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/label.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

namespace {

constexpr int ARC_SEGMENTS = 64;

// A vertical bar at the left edge, filled to a fraction, with an icon and a caption under it.
void draw_indicator_bar(Control &in_surface, real_t in_fill, const Ref<Texture2D> &in_icon, const Ref<Font> &in_font, int in_font_size, const String &in_text, const Color &in_color) {
	const Vector2 surface_size = in_surface.get_size();
	const real_t h = surface_size.y / 2.0;
	const real_t y = (surface_size.y - h) / 2.0;

	const Rect2 r(10 * EDSCALE, y, 6 * EDSCALE, h);
	const real_t sy = r.size.y * in_fill;

	// The bar appears over the viewport, so it has to stay readable on any background. A dark and a bright
	// layer account for that.
	in_surface.draw_rect(r, in_color * Color(1, 1, 1, 0.2));
	in_surface.draw_rect(Rect2(r.position.x, r.position.y + r.size.y - sy, r.size.x, sy), in_color * Color(1, 1, 1, 0.6));
	in_surface.draw_rect(r.grow(1), Color(0, 0, 0, 0.7), false, Math::round(EDSCALE));

	const Vector2 icon_size = in_icon->get_size();
	const Vector2 icon_pos = Vector2(r.position.x - (icon_size.x - r.size.x) / 2, r.position.y + r.size.y + 2 * EDSCALE);
	in_surface.draw_texture(in_icon, icon_pos, in_color);

	const Vector2 text_pos(icon_pos.x, icon_pos.y + icon_size.y + 16 * EDSCALE);
	in_surface.draw_string_outline(in_font, text_pos, in_text, HORIZONTAL_ALIGNMENT_LEFT, -1.f, in_font_size, Math::round(4 * EDSCALE), Color(0, 0, 0));
	in_surface.draw_string(in_font, text_pos, in_text, HORIZONTAL_ALIGNMENT_LEFT, -1.f, in_font_size, in_color);
}

} //namespace

void Entity3DEditorViewport::_draw() {
	EditorNode::get_singleton()->get_editor_plugins_over()->forward_3d_draw_over_viewport(surface);
	EditorNode::get_singleton()->get_editor_plugins_force_over()->forward_3d_force_draw_over_viewport(surface);

	// A ring around a view that fills the window would run under every panel.
	const bool fills_window = surface->get_global_rect().encloses(get_viewport()->get_visible_rect());
	if (!fills_window && (surface->has_focus() || rotation_control->has_focus())) {
		const Rect2 frame = Rect2(Point2(), surface->get_size());
		get_theme_stylebox(CACHED_NAME("FocusViewport"), EditorStringName(EditorStyles))->draw(surface->get_canvas_item(), frame);
	}

	_draw_region_select();
	_draw_guides();
	_draw_message();
	_draw_vertex_snap_markers();
	if (_edit.mode == TRANSFORM_ROTATE) {
		_draw_rotation_feedback();
	}

	if (previewing) {
		_draw_preview_frame();
	} else if (zoom_indicator_delay > 0.0) {
		if (view_3d_controller->is_freelook_enabled()) {
			_draw_speed_indicator();
		} else {
			_draw_zoom_indicator();
		}
	}
}

void Entity3DEditorViewport::_draw_region_select() {
	const View3DController::Cursor &cursor = view_3d_controller->cursor;
	if (!cursor.region_select || !movement_threshold_passed) {
		return;
	}
	const Rect2 selection_rect = Rect2(cursor.region_begin, cursor.region_end - cursor.region_begin);
	surface->draw_rect(selection_rect, get_theme_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor)));
	surface->draw_rect(selection_rect, get_theme_color(CACHED_NAME("box_selection_stroke_color"), EditorStringName(Editor)), false, Math::round(EDSCALE));
}

void Entity3DEditorViewport::_draw_message() {
	if (message_time <= 0) {
		return;
	}
	const RID canvas = surface->get_canvas_item();
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Point2 position = overlay->get_position() + Point2(10 * EDSCALE, overlay->get_size().y - 14 * EDSCALE);

	// Two dark copies at an offset give the text an outline that reads on any scene.
	font->draw_string(canvas, position + Point2(1, 1), message, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(0, 0, 0, 0.8));
	font->draw_string(canvas, position + Point2(-1, -1), message, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(0, 0, 0, 0.8));
	font->draw_string(canvas, position, message, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(1, 1, 1, 1));
}

void Entity3DEditorViewport::_draw_vertex_snap_markers() {
	if (!(vertex_snap_mode || vertex_snap_dragging) || !vertex_snap_has_source) {
		return;
	}

	// While a drag is going on the source follows the first node that still exists.
	Vector3 source_display = vertex_snap_source;
	if (vertex_snap_dragging) {
		for (const KeyValue<ObjectID, Vector3> &original : vertex_snap_original_positions) {
			if (Entity3D *node = ObjectRegistry::get_instance<Entity3D>(original.key)) {
				source_display = vertex_snap_source + (node->get_global_position() - original.value);
				break;
			}
		}
	}
	_draw_snap_marker(source_display, Color(1, 1, 0));

	if (vertex_snap_dragging && vertex_snap_has_target) {
		_draw_snap_marker(vertex_snap_target, Color(0, 1, 0));
	}
}

// A dot with a dark ring. A point that is hidden behind geometry is drawn faint.
void Entity3DEditorViewport::_draw_snap_marker(const Vector3 &in_world_pos, const Color &in_color) {
	if (camera->is_position_behind(in_world_pos)) {
		return;
	}
	const float circle_radius = 6.0f * EDSCALE;
	const float outline_width = 2.0f * EDSCALE;
	const float occluded_alpha = 0.30f;

	const Vector2 screen_pos = camera->unproject_position(in_world_pos);
	const float alpha = _is_vertex_occluded(in_world_pos, screen_pos) ? occluded_alpha : 1.0f;
	surface->draw_circle(screen_pos, circle_radius + outline_width, Color(0, 0, 0, 0.6 * alpha), true, -1.0, true);
	surface->draw_circle(screen_pos, circle_radius, Color(in_color.r, in_color.g, in_color.b, alpha), true, -1.0, true);
}

Color Entity3DEditorViewport::_get_rotation_handle_color() const {
	switch (_edit.plane) {
		case TRANSFORM_VIEW:
			return get_theme_color(CACHED_NAME("axis_view_plane_color"), EditorStringName(Editor));
		case TRANSFORM_X_AXIS:
			return get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor));
		case TRANSFORM_Y_AXIS:
			return get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor));
		case TRANSFORM_Z_AXIS:
			return get_theme_color(CACHED_NAME("axis_z_color"), EditorStringName(Editor));
		default:
			return get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	}
}

void Entity3DEditorViewport::_draw_rotation_feedback() {
	Color handle_color = _get_rotation_handle_color();
	if (!_edit.is_trackball && _is_rotation_arc_visible() && !_edit.initial_click_vector.is_zero_approx()) {
		_draw_rotation_arc(handle_color);
	}

	if (_edit.show_rotation_line) {
		handle_color = handle_color.from_hsv(handle_color.get_h(), handle_color.get_s() * 0.25, 1.0, handle_color.a);
		RenderingSystem::get_singleton()->canvas_item_add_line(surface->get_canvas_item(), _edit.mouse_pos, point_to_screen(_edit.center), handle_color, Math::round(2 * EDSCALE));
	}
}

// The arc shows the angle turned so far as a pie around the center, with the ring it belongs to.
void Entity3DEditorViewport::_draw_rotation_arc(const Color &in_handle_color) {
	const RID canvas = surface->get_canvas_item();
	const Point2 center = point_to_screen(_edit.center);
	const EntityOverlayMath::ArcFrame frame = EntityOverlayMath::get_arc_frame(_edit.rotation_axis, _edit.initial_click_vector);
	const real_t rotation_radius = (_edit.plane == TRANSFORM_VIEW) ? spatial_editor->gizmo_view_rotation_scale : GIZMO_CIRCLE_SIZE;
	const real_t extent = gizmo_scale * rotation_radius;

	Vector<Point2> circle_points;
	for (int i = 0; i <= ARC_SEGMENTS; i++) {
		const float angle = (float(i) / float(ARC_SEGMENTS)) * Math::TAU;
		circle_points.push_back(point_to_screen(EntityOverlayMath::get_ring_point(_edit.center, extent, frame, angle)));
	}
	const Color circle_color = in_handle_color.from_hsv(in_handle_color.get_h(), in_handle_color.get_s() * 0.6, 1.0, 0.8);
	Vector<Color> circle_colors;
	circle_colors.resize(circle_points.size());
	circle_colors.fill(circle_color);
	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas, circle_points, circle_colors, Math::round(2 * EDSCALE), true);

	const EntityOverlayMath::DisplayAngle display = EntityOverlayMath::get_display_angle(_edit.rotation_angle);
	_draw_rotation_fan(center, frame, extent, display);

	const Color edge_color = in_handle_color.from_hsv(in_handle_color.get_h(), in_handle_color.get_s() * 0.8, 1.0, 0.7);
	const Vector3 start_point = _edit.center + extent * frame.right;
	const Vector3 end_point = EntityOverlayMath::get_ring_point(_edit.center, extent, frame, display.angle);
	RenderingSystem::get_singleton()->canvas_item_add_line(canvas, center, point_to_screen(start_point), edge_color, Math::round(2 * EDSCALE), true);
	RenderingSystem::get_singleton()->canvas_item_add_line(canvas, center, point_to_screen(end_point), edge_color, Math::round(2 * EDSCALE), true);
}

void Entity3DEditorViewport::_draw_rotation_fan(const Point2 &in_center, const EntityOverlayMath::ArcFrame &in_frame, real_t in_extent, const EntityOverlayMath::DisplayAngle &in_display) {
	const int num_segments = EntityOverlayMath::get_fan_segment_count(in_display.abs_angle);
	const bool is_counterclockwise = in_display.angle > 0;
	const float start_angle = is_counterclockwise ? 0.0f : in_display.angle;
	const float end_angle = is_counterclockwise ? in_display.angle : 0.0f;

	const Color fill_color = Color(1.0, 1.0, 1.0, 0.2);
	Vector<Color> triangle_colors;
	triangle_colors.resize(3);
	triangle_colors.fill(fill_color);

	for (int i = 0; i < num_segments; i++) {
		const float angle1 = Math::lerp(start_angle, end_angle, float(i) / float(num_segments));
		const float angle2 = Math::lerp(start_angle, end_angle, float(i + 1) / float(num_segments));

		Vector<Point2> triangle_points;
		triangle_points.push_back(in_center);
		triangle_points.push_back(point_to_screen(EntityOverlayMath::get_ring_point(_edit.center, in_extent, in_frame, angle1)));
		triangle_points.push_back(point_to_screen(EntityOverlayMath::get_ring_point(_edit.center, in_extent, in_frame, angle2)));
		RenderingSystem::get_singleton()->canvas_item_add_polygon(surface->get_canvas_item(), triangle_points, triangle_colors);
	}
}

void Entity3DEditorViewport::_draw_preview_frame() {
	const Size2 project_size = Size2(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	const bool keep_width = previewing->get_keep_aspect_mode() == Camera3D::KEEP_WIDTH;
	const Rect2 frame = EntityOverlayMath::get_preview_frame(get_size(), project_size.aspect(), keep_width);
	surface->draw_rect(frame, Color(0.6, 0.6, 0.1, 0.5), false, Math::round(2 * EDSCALE));
}

void Entity3DEditorViewport::_draw_speed_indicator() {
	const real_t min_speed = MAX(camera->get_near() * 4, View3DControllerConsts::ZOOM_FREELOOK_MIN);
	const real_t max_speed = MIN(camera->get_far() / 4, View3DControllerConsts::ZOOM_FREELOOK_MAX);
	const real_t range_length = max_speed - min_speed;
	if (Math::is_zero_approx(range_length)) {
		return;
	}

	// The speed is shown to give a better sense of scale.
	const float freelook_speed = view_3d_controller->get_freelook_speed();
	const int precision = freelook_speed < 1.0 ? 2 : 1;
	draw_indicator_bar(
			*surface,
			1.0 - EntityOverlayMath::get_log_bar_position(freelook_speed, min_speed, range_length),
			get_editor_theme_icon(CACHED_NAME("ViewportSpeed")),
			get_theme_font("bold", EditorStringName(EditorFonts)),
			get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label")),
			vformat("%s m/s", String::num(freelook_speed).pad_decimals(precision)),
			Color(1.0, 0.95, 0.7));
}

void Entity3DEditorViewport::_draw_zoom_indicator() {
	zoom_limit_label->set_visible(zoom_failed_attempts_count > 15);

	const real_t min_distance = MAX(camera->get_near() * 4, View3DControllerConsts::ZOOM_FREELOOK_MIN);
	const real_t max_distance = MIN(camera->get_far() / 4, View3DControllerConsts::ZOOM_FREELOOK_MAX);
	const real_t range_length = max_distance - min_distance;
	if (Math::is_zero_approx(range_length)) {
		return;
	}

	// The distance of the zoom center is shown to give a better sense of scale.
	const real_t distance = view_3d_controller->cursor.distance;
	const int precision = distance < 1.0 ? 2 : 1;
	draw_indicator_bar(
			*surface,
			EntityOverlayMath::get_log_bar_position(distance, min_distance, range_length),
			get_editor_theme_icon(CACHED_NAME("ViewportZoom")),
			get_theme_font("bold", EditorStringName(EditorFonts)),
			get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label")),
			vformat("%s m", String::num(distance).pad_decimals(precision)),
			Color(0.7, 0.95, 1.0));
}

/**************************************************************************/
/*  abstract_polygon_planar_editor_draw.cpp                               */

#include "editor/editor_string_names.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/planar/abstract_polygon_planar_editor.h"
#include "editor/scene/planar/polygon_edit_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/font.h"
#include "scene/resources/texture.h"

struct AbstractPolygon2DEditor::OverlayStyle {
	Transform2D to_screen;
	Ref<Texture2D> point_icon;
	Ref<Texture2D> origin_icon;
	Ref<Font> font;
	int font_size = 0;
	Color font_color;

	// Text centered on a canvas position, outlined so it reads on any background.
	void draw_label(Control *in_overlay, const Vector2 &in_center, const String &in_text) const {
		const Vector2 corner = in_center - font->get_string_size(in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size) * 0.5;
		const float outline_size = 4 * EDSCALE;
		in_overlay->draw_string_outline(font, corner, in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, outline_size, font_color.inverted());
		in_overlay->draw_string(font, corner, in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, font_color);
	}

	void draw_marker(Control *in_overlay, const Vector2 &in_center, const Color &in_modulate, const String &in_text) const {
		in_overlay->draw_texture(origin_icon, in_center - origin_icon->get_size() * 0.5, in_modulate);
		draw_label(in_overlay, in_center, in_text);
	}
};

static void draw_outline_segment(Control *in_overlay, const Vector2 &in_from, const Vector2 &in_to, const Color &in_color) {
	in_overlay->draw_line(in_from, in_to, in_color, Math::round(2 * EDSCALE));
}

// The segments between neighbors. The segment that closes a polygon is not part of it.
static void draw_point_chain(Control *in_overlay, const Vector<Vector2> &in_points, const Color &in_color) {
	for (int i = 0; i + 1 < in_points.size(); i++) {
		draw_outline_segment(in_overlay, in_points[i], in_points[i + 1], in_color);
	}
}

void AbstractPolygon2DEditor::forward_canvas_draw_over_viewport(Control *in_overlay) {
	if (!_is_node_shown()) {
		return;
	}
	OverlayStyle style;
	style.to_screen = _get_node_to_canvas();
	style.point_icon = get_editor_theme_icon(CACHED_NAME("EditorPathSharpHandle"));
	style.origin_icon = get_editor_theme_icon(CACHED_NAME("EditorPathNullHandle"));
	style.font = get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
	style.font_size = 1.3 * get_theme_font_size(CACHED_NAME("bold_size"), EditorStringName(EditorFonts));
	style.font_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));

	if (edit_origin_and_center) {
		_draw_origin_markers(in_overlay, style);
	}
	const int count = _get_polygon_count();
	for (int j = -1; j < count; j++) {
		if (_is_polygon_drawn(j)) {
			_draw_polygon(in_overlay, j, style);
		}
	}
	if (edge_point.valid()) {
		const Ref<Texture2D> add_icon = get_editor_theme_icon(CACHED_NAME("EditorHandleAdd"));
		in_overlay->draw_texture(add_icon, edge_point.pos - add_icon->get_size() * 0.5);
	}
}

// "c" marks the geometric center and "o" the origin. "o" turns yellow when both meet.
void AbstractPolygon2DEditor::_draw_origin_markers(Control *in_overlay, const OverlayStyle &in_style) const {
	const Vector2 center = _get_geometric_center();
	if (!center.is_zero_approx()) {
		in_style.draw_marker(in_overlay, in_style.to_screen.xform(center), Color(1, 1, 0.4), "c");
	}
	const Color origin_color = center.is_equal_approx(Vector2()) ? Color(1, 1, 0.4) : Color(1, 0.4, 1);
	in_style.draw_marker(in_overlay, in_style.to_screen.xform(Vector2()), origin_color, "o");
}

// Polygon -1 only exists while it is drawn.
bool AbstractPolygon2DEditor::_is_polygon_drawn(int in_polygon) const {
	if (wip_active && wip_destructive && in_polygon != -1) {
		return false;
	}
	return in_polygon != -1 || (wip_active && edited_point.polygon == -1);
}

void AbstractPolygon2DEditor::_draw_polygon(Control *in_overlay, int in_polygon, const OverlayStyle &in_style) const {
	const bool is_wip = wip_active && in_polygon == edited_point.polygon;
	Vector<Vector2> points = wip;
	Vector2 offset;
	if (!is_wip) {
		points = _get_polygon(in_polygon);
		offset = _get_offset(in_polygon);
	}
	_draw_previous_outline(in_overlay, in_polygon, in_style);

	Vector<Vector2> shown;
	shown.resize(points.size());
	for (int i = 0; i < points.size(); i++) {
		const bool dragged = Vertex(in_polygon, i) == edited_point;
		shown.write[i] = in_style.to_screen.xform(dragged ? edited_point.pos : points[i] + offset);
	}

	const Color outline = Color(1, 0.3, 0.1, 0.8);
	draw_point_chain(in_overlay, shown, outline);
	if (!_is_line() && !shown.is_empty()) {
		// The open end of a drawing follows the pointer.
		const Vector2 end = is_wip ? in_style.to_screen.xform(edited_point.pos) : shown[0];
		draw_outline_segment(in_overlay, shown[shown.size() - 1], end, outline);
	}
	_draw_point_handles(in_overlay, in_polygon, shown, in_style);
}

// Where the polygon was before the drag that is going on.
void AbstractPolygon2DEditor::_draw_previous_outline(Control *in_overlay, int in_polygon, const OverlayStyle &in_style) const {
	if (wip_active || in_polygon != edited_point.polygon || !bool(GET_EDITOR_SETTING("editors/polygon_editor/show_previous_outline"))) {
		return;
	}
	const Vector<Vector2> previous = in_style.to_screen.xform(PolygonEditRules::move_points(pre_move_edit, _get_offset(in_polygon)));
	const Color gray = Color(0.5, 0.5, 0.5);
	draw_point_chain(in_overlay, previous, gray);
	if (!_is_line() && !previous.is_empty()) {
		draw_outline_segment(in_overlay, previous[previous.size() - 1], previous[0], gray);
	}
}

void AbstractPolygon2DEditor::_draw_point_handles(Control *in_overlay, int in_polygon, const Vector<Vector2> &in_shown, const OverlayStyle &in_style) const {
	const Vertex active_point = get_active_point();
	for (int i = 0; i < in_shown.size(); i++) {
		const Vertex vertex(in_polygon, i);
		const Color modulate = vertex == active_point ? Color(0.4, 1, 1) : Color(1, 1, 1);
		in_overlay->draw_texture(in_style.point_icon, in_shown[i] - in_style.point_icon->get_size() * 0.5, modulate);
		if (vertex == hover_point) {
			in_style.draw_label(in_overlay, in_shown[i], String::num_int64(i));
		}
	}
}

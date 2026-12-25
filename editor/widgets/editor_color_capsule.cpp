/**************************************************************************/
/*  editor_color_capsule.cpp                                              */

#include "editor_color_capsule.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"

static constexpr int SWATCH_RADIUS = 8;
static constexpr int SWATCH_SIDES = 24;
static constexpr int GAP = 8;

String EditorColorCapsule::get_hex() const {
	const Color picked = get_pick_color();
	return "#" + picked.to_html(picked.a < 1.0).to_upper();
}

// Parts are laid out from the leading edge, which is the right one in a right-to-left layout.
Point2 EditorColorCapsule::_place(real_t in_from_start, real_t in_top, real_t in_width) const {
	const real_t x = is_layout_rtl() ? get_size().x - in_from_start - in_width : in_from_start;
	return Point2(x, in_top).round();
}

void EditorColorCapsule::_draw_swatch(const Point2 &in_centre, real_t in_radius) {
	const Color picked = get_pick_color();
	if (picked.a < 1.0) {
		const Ref<Texture2D> checker = get_theme_icon(CACHED_NAME("bg"), CACHED_NAME("ColorPickerButton"));
		Vector<Point2> points;
		Vector<Point2> uvs;
		for (int i = 0; i < SWATCH_SIDES; i++) {
			const Point2 point = in_centre + Vector2::from_angle(Math::TAU * i / SWATCH_SIDES) * in_radius;
			points.push_back(point);
			uvs.push_back(point / checker->get_size());
		}
		draw_colored_polygon(points, Color(1, 1, 1), uvs, checker);
	}
	draw_circle(in_centre, in_radius, picked, true, -1.0, true);

	// A hex code stops at full brightness, so a brighter colour is marked.
	if (picked.r > 1.0 || picked.g > 1.0 || picked.b > 1.0) {
		draw_texture(get_theme_icon(CACHED_NAME("overbright_indicator"), CACHED_NAME("ColorPicker")), in_centre - Point2(in_radius, in_radius));
	}
}

// The chevron gives way before the hex code does.
void EditorColorCapsule::_draw_hex(real_t in_from_start, real_t in_end) {
	const Ref<Font> font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
	const int font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));
	const String hex = get_hex();
	const real_t needed = font->get_string_size(hex, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;

	const Ref<Texture2D> arrow = get_theme_icon(CACHED_NAME("arrow"), CACHED_NAME("OptionButton"));
	const real_t arrow_at = in_end - arrow->get_width();
	if (in_from_start + needed + EDSCALE_RND(GAP) <= arrow_at) {
		draw_texture(arrow, _place(arrow_at, (get_size().y - arrow->get_height()) / 2, arrow->get_width()));
	}

	const real_t width = MIN(needed, in_end - in_from_start);
	if (width > 0) {
		const real_t baseline = (get_size().y - font->get_height(font_size)) / 2 + font->get_ascent(font_size);
		draw_string(font, _place(in_from_start, baseline, width), hex, HORIZONTAL_ALIGNMENT_LEFT, width, font_size, get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)));
	}
}

void EditorColorCapsule::_draw_color() {
	const Ref<StyleBox> box = get_theme_stylebox(CoreStringName(normal));
	const real_t radius = EDSCALE_RND(SWATCH_RADIUS);
	const real_t left = box->get_margin(SIDE_LEFT);
	_draw_swatch(_place(left, get_size().y / 2, radius * 2) + Point2(radius, 0), radius);
	_draw_hex(left + radius * 2 + EDSCALE_RND(GAP), get_size().x - box->get_margin(SIDE_RIGHT));
}

EditorColorCapsule::EditorColorCapsule() {
	set_texture_repeat(TEXTURE_REPEAT_ENABLED);
}

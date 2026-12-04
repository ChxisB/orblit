/**************************************************************************/
/*  canvas_item_drawing.cpp                                               */

#include "scene/resources/atlas_texture.h"
#include "scene/resources/font.h"
#include "scene/resources/mesh.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/style_box.h"
#include "scene/stage/canvas_item.h"
#include "systems/rendering/rendering_system.h"

// Draw calls fill the command list of this item, which only the draw pass may do.
#define RETURN_IF_CANNOT_DRAW \
	RETURN_IF_WRONG_THREAD; \
	RETURN_IF_MSG(!drawing, "Drawing is only allowed inside this node's `_draw()`, functions connected to its `draw` signal, or when it receives NOTIFICATION_DRAW.")

static RID canvas_item_texture_rid(const Ref<Texture2D> &in_texture) {
	return in_texture.is_valid() ? in_texture->get_rid() : RID();
}

// The segment ends of a dashed line, or nothing if it is too short to dash.
// An aligned line starts and ends on a dash.
static Vector<Point2> canvas_item_dash_points(const Point2 &in_from, const Point2 &in_to, real_t in_dash, bool in_aligned) {
	const float length = (in_to - in_from).length();
	const Vector2 direction = (in_to - in_from).normalized();
	const Vector2 step = in_dash * direction;
	Vector<Point2> points;
	if (length < in_dash || step == Vector2()) {
		return points;
	}

	int segments = in_aligned ? Math::ceil(length / in_dash) : Math::floor(length / in_dash);
	if (segments % 2 == 0) {
		segments--;
	}
	// Alignment splits the leftover length between the two ends.
	const Point2 start = in_aligned ? in_from + direction * (length - segments * in_dash) / 2.0 : in_from;

	points.resize(segments + 1);
	Point2 *write = points.ptrw();
	Point2 cursor = start;
	for (int i = 0; i < segments; i += 2) {
		write[i] = i == 0 ? in_from : cursor;
		write[i + 1] = in_aligned && i == segments - 1 ? in_to : cursor + step;
		cursor += step * 2;
	}
	return points;
}

static Vector<Point2> canvas_item_arc_points(const Vector2 &in_center, const Vector2 &in_radii, real_t in_start_angle, real_t in_end_angle, int in_point_count) {
	Vector<Point2> points;
	points.resize(in_point_count);
	Point2 *write = points.ptrw();

	// Never more than one turn, so the arc cannot overlap itself.
	const real_t sweep = CLAMP(in_end_angle - in_start_angle, -Math::TAU, Math::TAU);
	for (int i = 0; i < in_point_count; i++) {
		const real_t angle = (i / (in_point_count - 1.0f)) * sweep + in_start_angle;
		write[i] = in_center + Vector2(in_radii.x * Math::cos(angle), in_radii.y * Math::sin(angle));
	}
	return points;
}

static Vector<Point2> canvas_item_ellipse_outline(const Point2 &in_center, real_t in_major, real_t in_minor) {
	// Keep in step with the segment count of RendererCanvasCull::canvas_item_add_circle().
	constexpr int SEGMENTS = 64;
	const real_t angle_step = Math::TAU / SEGMENTS;

	Vector<Point2> points;
	points.resize(SEGMENTS + 1);
	Point2 *write = points.ptrw();
	for (int i = 0; i < SEGMENTS; i++) {
		const float angle = i * angle_step;
		write[i] = Point2(Math::cos(angle) * in_major, Math::sin(angle) * in_minor) + in_center;
	}
	write[SEGMENTS] = write[0];
	return points;
}

/* LINES */

void CanvasItem::draw_line(const Point2 &in_from, const Point2 &in_to, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_line(canvas_item, in_from, in_to, in_color, in_width_arg, in_antialiased);
}

void CanvasItem::draw_dashed_line(const Point2 &in_from, const Point2 &in_to, const Color &in_color, real_t in_width_arg, real_t in_dash, bool in_aligned, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	RETURN_IF(in_dash <= 0.0);
	// The segment count is cast to int, which is undefined for an infinite or NaN length.
	RETURN_IF_MSG(!in_from.is_finite() || !in_to.is_finite() || !Math::is_finite(in_dash), "Dashed line endpoints and dash length must be finite.");

	const Vector<Point2> dashes = canvas_item_dash_points(in_from, in_to, in_dash, in_aligned);
	if (dashes.is_empty()) {
		RenderingSystem::get_singleton()->canvas_item_add_line(canvas_item, in_from, in_to, in_color, in_width_arg, in_antialiased);
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_multiline(canvas_item, dashes, { in_color }, in_width_arg, in_antialiased);
}

void CanvasItem::draw_polyline(const Vector<Point2> &in_points_arg, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, in_points_arg, { in_color }, in_width_arg, in_antialiased);
}

void CanvasItem::draw_polyline_colors(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, in_points_arg, in_colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_multiline(const Vector<Point2> &in_points_arg, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_multiline(canvas_item, in_points_arg, { in_color }, in_width_arg, in_antialiased);
}

void CanvasItem::draw_multiline_colors(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_multiline(canvas_item, in_points_arg, in_colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_arc(const Vector2 &in_center, real_t in_radius, real_t in_start_angle, real_t in_end_angle, int in_point_count, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	draw_ellipse_arc(in_center, in_radius, in_radius, in_start_angle, in_end_angle, in_point_count, in_color, in_width_arg, in_antialiased);
}

void CanvasItem::draw_ellipse_arc(const Vector2 &in_center, real_t in_major, real_t in_minor, real_t in_start_angle, real_t in_end_angle, int in_point_count, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	const Vector<Point2> arc = canvas_item_arc_points(in_center, Vector2(in_major, in_minor), in_start_angle, in_end_angle, in_point_count);
	draw_polyline(arc, in_color, in_width_arg, in_antialiased);
}

/* SHAPES */

void CanvasItem::draw_rect(const Rect2 &in_rect_arg, const Color &in_color, bool in_filled, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	const Rect2 rect = in_rect_arg.abs();
	if (in_filled) {
		if (in_width_arg != -1.0) {
			PRINT_WARNING("The draw_rect() \"width\" argument has no effect when \"filled\" is \"true\".");
		}
		RenderingSystem::get_singleton()->canvas_item_add_rect(canvas_item, rect, in_color, in_antialiased);
		return;
	}
	// A border as wide as the rect covers it, so a grown rect stands in.
	if (in_width_arg >= rect.size.width || in_width_arg >= rect.size.height) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(canvas_item, rect.grow(0.5f * in_width_arg), in_color, in_antialiased);
		return;
	}

	const Point2 begin = rect.position;
	const Point2 end = rect.position + rect.size;
	const Vector<Point2> outline = { begin, Point2(end.x, begin.y), end, Point2(begin.x, end.y), begin };
	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, outline, { in_color }, in_width_arg, in_antialiased);
}

void CanvasItem::draw_ellipse(const Point2 &in_pos_arg, real_t in_major, real_t in_minor, const Color &in_color, bool in_filled, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	if (in_filled) {
		if (in_width_arg != -1.0) {
			PRINT_WARNING("The \"width\" argument has no effect when \"filled\" is \"true\".");
		}
		RenderingSystem::get_singleton()->canvas_item_add_ellipse(canvas_item, in_pos_arg, in_major, in_minor, in_color, in_antialiased);
		return;
	}
	// A border wider than the shape leaves no hole.
	if (in_width_arg >= 2.0 * MAX(in_major, in_minor)) {
		const real_t half_width = 0.5 * in_width_arg;
		RenderingSystem::get_singleton()->canvas_item_add_ellipse(canvas_item, in_pos_arg, in_major + half_width, in_minor + half_width, in_color, in_antialiased);
		return;
	}
	const Vector<Point2> outline = canvas_item_ellipse_outline(in_pos_arg, in_major, in_minor);
	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, outline, { in_color }, in_width_arg, in_antialiased);
}

void CanvasItem::draw_circle(const Point2 &in_pos_arg, real_t in_radius, const Color &in_color, bool in_filled, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_CANNOT_DRAW;
	draw_ellipse(in_pos_arg, in_radius, in_radius, in_color, in_filled, in_width_arg, in_antialiased);
}

void CanvasItem::draw_primitive(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_primitive(canvas_item, in_points_arg, in_colors, in_uvs, canvas_item_texture_rid(in_texture));
}

void CanvasItem::draw_polygon(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture) {
	RETURN_IF_CANNOT_DRAW;
	const Ref<AtlasTexture> atlas = in_texture;
	if (atlas.is_null() || atlas->get_atlas().is_null()) {
		RenderingSystem::get_singleton()->canvas_item_add_polygon(canvas_item, in_points_arg, in_colors, in_uvs, canvas_item_texture_rid(in_texture));
		return;
	}

	// The server samples the whole sheet, so the UVs move into the atlas region.
	const Ref<Texture2D> &sheet = atlas->get_atlas();
	const Vector2 sheet_size = sheet->get_size();
	const Vector2 region_begin = atlas->get_region().position / sheet_size;
	const Vector2 region_end = atlas->get_region().get_end() / sheet_size;

	PackedVector2Array sheet_uvs = in_uvs;
	for (Vector2 &uv : sheet_uvs) {
		uv.x = Math::remap(uv.x, 0, 1, region_begin.x, region_end.x);
		uv.y = Math::remap(uv.y, 0, 1, region_begin.y, region_end.y);
	}
	RenderingSystem::get_singleton()->canvas_item_add_polygon(canvas_item, in_points_arg, in_colors, sheet_uvs, sheet->get_rid());
}

void CanvasItem::draw_colored_polygon(const Vector<Point2> &in_points_arg, const Color &in_color, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture) {
	// draw_polygon() checks that drawing is allowed.
	draw_polygon(in_points_arg, { in_color }, in_uvs, in_texture);
}

// Meshes are also accepted outside the draw pass.
void CanvasItem::draw_mesh(RequiredParam<Mesh> in_mesh, const Ref<Texture2D> &in_texture, const Transform2D &in_transform, const Color &in_modulate) {
	RETURN_IF_WRONG_THREAD;
	EXTRACT_PARAM_OR_FAIL(mesh, in_mesh);
	RenderingSystem::get_singleton()->canvas_item_add_mesh(canvas_item, mesh->get_rid(), in_transform, in_modulate, canvas_item_texture_rid(in_texture));
}

void CanvasItem::draw_multimesh(RequiredParam<MultiMesh> in_multimesh, const Ref<Texture2D> &in_texture) {
	RETURN_IF_WRONG_THREAD;
	EXTRACT_PARAM_OR_FAIL(multimesh, in_multimesh);
	RenderingSystem::get_singleton()->canvas_item_add_multimesh(canvas_item, multimesh->get_rid(), canvas_item_texture_rid(in_texture));
}

/* TEXTURES */

void CanvasItem::draw_texture(RequiredParam<Texture2D> in_texture, const Point2 &in_pos_arg, const Color &in_modulate) {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	texture->draw(canvas_item, in_pos_arg, in_modulate, false);
}

void CanvasItem::draw_texture_rect(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	texture->draw_rect(canvas_item, in_rect_arg, in_tile, in_modulate, in_transpose);
}

void CanvasItem::draw_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	texture->draw_rect_region(canvas_item, in_rect_arg, in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

void CanvasItem::draw_msdf_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, double in_outline, double in_pixel_range, double in_scale) {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	RenderingSystem::get_singleton()->canvas_item_add_msdf_texture_rect_region(canvas_item, in_rect_arg, texture->get_rid(), in_src_rect, in_modulate, in_outline, in_pixel_range, in_scale);
}

void CanvasItem::draw_lcd_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate) {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	RenderingSystem::get_singleton()->canvas_item_add_lcd_texture_rect_region(canvas_item, in_rect_arg, texture->get_rid(), in_src_rect, in_modulate);
}

void CanvasItem::draw_style_box(RequiredParam<StyleBox> in_style_box, const Rect2 &in_rect_arg) {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(style_box, in_style_box);
	style_box->draw(canvas_item, in_rect_arg);
}

/* TEXT */

void CanvasItem::draw_string(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, const Color &in_modulate, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	font->draw_string(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_modulate, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_multiline_string(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, const Color &in_modulate, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	font->draw_multiline_string(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_max_lines, in_modulate, in_brk_flags, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_string_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_size_arg, const Color &in_modulate, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	font->draw_string_outline(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_size_arg, in_modulate, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_multiline_string_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, int in_size_arg, const Color &in_modulate, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_CANNOT_DRAW;
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	font->draw_multiline_string_outline(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_max_lines, in_size_arg, in_modulate, in_brk_flags, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

// A character is given as a string of length one.
void CanvasItem::draw_char(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_char, int in_font_size, const Color &in_modulate, float in_oversampling) const {
	RETURN_IF_CANNOT_DRAW;
	RETURN_IF(in_char.length() != 1);
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	font->draw_char(canvas_item, in_pos_arg, in_char[0], in_font_size, in_modulate, in_oversampling);
}

void CanvasItem::draw_char_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_char, int in_font_size, int in_size_arg, const Color &in_modulate, float in_oversampling) const {
	RETURN_IF_CANNOT_DRAW;
	RETURN_IF(in_char.length() != 1);
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	font->draw_char_outline(canvas_item, in_pos_arg, in_char[0], in_font_size, in_size_arg, in_modulate, in_oversampling);
}

/* STATE FOR LATER CALLS */

void CanvasItem::draw_set_transform(const Point2 &in_offset_arg, real_t in_rot, const Size2 &in_scale) {
	RETURN_IF_CANNOT_DRAW;
	const Transform2D transform(in_rot, in_scale, 0.0, in_offset_arg);
	RenderingSystem::get_singleton()->canvas_item_add_set_transform(canvas_item, transform);
}

void CanvasItem::draw_set_transform_matrix(const Transform2D &in_matrix) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_set_transform(canvas_item, in_matrix);
}

void CanvasItem::draw_animation_slice(double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg) {
	RETURN_IF_CANNOT_DRAW;
	RenderingSystem::get_singleton()->canvas_item_add_animation_slice(canvas_item, in_animation_length, in_slice_begin, in_slice_end, in_offset_arg);
}

void CanvasItem::draw_end_animation() {
	RETURN_IF_CANNOT_DRAW;
	// A slice longer than its period stays shown, which ends the slicing.
	RenderingSystem::get_singleton()->canvas_item_add_animation_slice(canvas_item, 1, 0, 2, 0);
}

/**************************************************************************/
/*  canvas_item_editor_draw.cpp                                           */

#include "core/config/project_settings.h"
#include "core/string/translation_system.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_editor_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box.h"
#include "scene/stage/viewport.h"
#include "scene/ui/scroll_bar.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Text with a thick outline underneath so it reads on any background.
struct OutlinedText {
	CanvasItem *canvas = nullptr;
	Ref<Font> font;
	int size = 0;
	int outline_width = 0;
	Color outline_color;

	void draw(const Point2 &in_pos, const String &in_text, const Color &in_fill) const {
		canvas->draw_string_outline(font, in_pos, in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, outline_width, outline_color);
		canvas->draw_string(font, in_pos, in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, in_fill);
	}
};

// The bold label font that guides and the ruler tool share.
OutlinedText make_measure_text(const Control *in_theme_owner, CanvasItem *in_canvas, int in_outline_width, const Color &in_font_color) {
	OutlinedText text;
	text.canvas = in_canvas;
	text.font = in_theme_owner->get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
	text.size = 1.3 * in_theme_owner->get_theme_font_size(CACHED_NAME("bold_size"), EditorStringName(EditorFonts));
	text.outline_width = in_outline_width;
	text.outline_color = in_font_color.inverted();
	return text;
}

// Pixels per scene unit, rounded so lines stay crisp on high density screens.
real_t line_width() {
	return Math::round(EDSCALE);
}

String format_with(const String &in_format, const Variant &in_value, const String &in_lang) {
	return TranslationSystem::get_singleton()->format_number(vformat(in_format, in_value), in_lang);
}

} // namespace

void CanvasItemEditor::_draw_text_at_position(Point2 in_position, const String &in_string_arg, Side in_side) {
	Color color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	color.a = 0.8;
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Size2 text_size = font->get_string_size(in_string_arg, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size);
	in_position += CanvasItemEditorRules::label_offset_for_side(in_side, text_size);
	viewport->draw_string(font, in_position, in_string_arg, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color);
}

void CanvasItemEditor::_draw_margin_at_position(int in_value, Point2 in_position, Side in_side) {
	if (in_value == 0) {
		return;
	}
	_draw_text_at_position(in_position, format_with("%d " + TTR("px"), in_value, _get_locale()), in_side);
}

void CanvasItemEditor::_draw_percentage_at_position(real_t in_value, Point2 in_position, Side in_side) {
	if (in_value == 0) {
		return;
	}
	const String lang = _get_locale();
	const String text = format_with("%.1f ", in_value * 100.0, lang) + TranslationSystem::get_singleton()->get_percent_sign(lang);
	_draw_text_at_position(in_position, text, in_side);
}

void CanvasItemEditor::_draw_focus() {
	if (!viewport->has_focus()) {
		return;
	}
	get_theme_stylebox(CACHED_NAME("FocusViewport"), EditorStringName(EditorStyles))->draw(viewport->get_canvas_item(), Rect2(Point2(), viewport->get_size()));
}

void CanvasItemEditor::_draw_guides() {
	const Color guide_color = GET_EDITOR_SETTING("editors/planar/guides_color");
	const Transform2D xform = viewport_scrollable->get_transform() * transform;
	const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();

	if (Entity *scene = EditorNode::get_singleton()->get_edited_scene()) {
		const int skipped = ci_manipulator->get_dragged_guide_index();
		const Size2 view_size = viewport->get_size();
		const Array vertical = scene->get_meta("_edit_vertical_guides_", Array());
		for (int i = 0; i < vertical.size(); i++) {
			if (drag == CanvasItemManipulator::DRAG_V_GUIDE && i == skipped) {
				continue;
			}
			const real_t x = xform.xform(Point2(vertical[i], 0)).x;
			viewport->draw_line(Point2(x, 0), Point2(x, view_size.y), guide_color, line_width());
		}
		const Array horizontal = scene->get_meta("_edit_horizontal_guides_", Array());
		for (int i = 0; i < horizontal.size(); i++) {
			if (drag == CanvasItemManipulator::DRAG_H_GUIDE && i == skipped) {
				continue;
			}
			const real_t y = xform.xform(Point2(0, horizontal[i])).y;
			viewport->draw_line(Point2(0, y), Point2(view_size.x, y), guide_color, line_width());
		}
	}

	if (drag == CanvasItemManipulator::DRAG_DOUBLE_GUIDE || drag == CanvasItemManipulator::DRAG_V_GUIDE) {
		_draw_dragged_guide(true, guide_color);
	}
	if (drag == CanvasItemManipulator::DRAG_DOUBLE_GUIDE || drag == CanvasItemManipulator::DRAG_H_GUIDE) {
		_draw_dragged_guide(false, guide_color);
	}
}

// The guide under the cursor gets a line and a label with its position in scene units.
void CanvasItemEditor::_draw_dragged_guide(bool in_vertical, const Color &in_guide_color) {
	const Transform2D xform = viewport_scrollable->get_transform() * transform;
	const Point2 dragged = ci_manipulator->get_dragged_guide_position();
	const real_t ruler_width = ci_manipulator->get_ruler_width();
	const Size2 view_size = viewport->get_size();

	const Color text_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	const OutlinedText text = make_measure_text(this, viewport, 2, text_color);

	const real_t scene_position = xform.affine_inverse().xform(dragged)[in_vertical ? 0 : 1];
	const String label = format_with("%d px", Math::round(scene_position), _get_locale());
	const real_t half_height = text.font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, text.size).y / 2;

	if (in_vertical) {
		text.draw(Point2(dragged.x + 10, ruler_width + half_height + 10), label, text_color);
		viewport->draw_line(Point2(dragged.x, 0), Point2(dragged.x, view_size.y), in_guide_color, line_width());
	} else {
		text.draw(Point2(ruler_width + 10, dragged.y + half_height + 10), label, text_color);
		viewport->draw_line(Point2(0, dragged.y), Point2(view_size.x, dragged.y), in_guide_color, line_width());
	}
}

void CanvasItemEditor::_draw_smart_snapping() {
	const Color line_color = GET_EDITOR_SETTING("editors/planar/smart_snapping_line_color");
	const Transform2D snapped_space = viewport->get_transform() * transform * ci_manipulator->get_snap_transform();
	const auto snap_target = ci_manipulator->get_snap_target();

	// Grid snapping has its own lines, so only the smart targets get one here.
	const auto draws_line = [](CanvasItemManipulator::SnapTarget in_target) {
		return in_target != CanvasItemManipulator::SNAP_TARGET_NONE && in_target != CanvasItemManipulator::SNAP_TARGET_GRID;
	};
	const auto draw_snap_line = [&](const Point2 &in_from, const Point2 &in_to) {
		viewport->draw_set_transform_matrix(snapped_space);
		viewport->draw_line(in_from, in_to, line_color);
		viewport->draw_set_transform_matrix(viewport->get_transform());
	};

	constexpr float REACH = 1.0e+10F;
	if (draws_line(snap_target.first)) {
		draw_snap_line(Point2(0, -REACH), Point2(0, REACH));
	}
	if (draws_line(snap_target.second)) {
		draw_snap_line(Point2(-REACH, 0), Point2(REACH, 0));
	}
}

namespace {

// Everything one ruler needs to place its graduations.
struct RulerLook {
	CanvasItem *canvas = nullptr;
	Color background;
	Color graduation;
	Color text;
	Ref<Font> font;
	int font_size = 8;
	real_t width = 0;
	String lang;
	Transform2D to_screen; // From ruler units to screen pixels.
	Transform2D units; // From ruler units to scene units, for the labels.
	Point2 first_tick;
	Point2 last_tick;
};

constexpr int MAJOR_SUBDIVISION = 2;
constexpr int MINOR_SUBDIVISION = 5;

String ruler_label(real_t in_value, const String &in_lang) {
	return format_with(((int)in_value == in_value) ? "%d" : "%.1f", in_value, in_lang);
}

// Draws the top ruler when `in_horizontal` is set, the left ruler otherwise.
void draw_ruler(const RulerLook &in_look, bool in_horizontal, const Size2 &in_view_size) {
	const int axis = in_horizontal ? 0 : 1;
	const real_t width = in_look.width;
	in_look.canvas->draw_rect(in_horizontal ? Rect2(Point2(width, 0), Size2(in_view_size.x, width)) : Rect2(Point2(0, width), Size2(width, in_view_size.y)), in_look.background);

	for (int i = Math::ceil(in_look.first_tick[axis]); i < in_look.last_tick[axis]; i++) {
		const Point2 tick = in_horizontal ? Point2(i, 0) : Point2(0, i);
		const real_t along = in_look.to_screen.xform(tick).round()[axis];
		const auto draw_tick = [&](real_t in_start) {
			if (in_horizontal) {
				in_look.canvas->draw_line(Point2(along, in_start), Point2(along, width), in_look.graduation, line_width());
			} else {
				in_look.canvas->draw_line(Point2(in_start, along), Point2(width, along), in_look.graduation, line_width());
			}
		};

		if (i % (MAJOR_SUBDIVISION * MINOR_SUBDIVISION) != 0) {
			draw_tick(width * ((i % MINOR_SUBDIVISION == 0) ? 0.33 : 0.75));
			continue;
		}

		draw_tick(0);
		const String label = ruler_label(in_look.units.xform(tick)[axis], in_look.lang);
		const real_t ascent = in_look.font->get_ascent(in_look.font_size);
		if (in_horizontal) {
			in_look.canvas->draw_string(in_look.font, Point2(along + MAX(Math::round(in_look.font_size / 8.0), 2), ascent + line_width()), label, HORIZONTAL_ALIGNMENT_LEFT, -1, in_look.font_size, in_look.text);
			continue;
		}
		// Vertical labels are turned a quarter turn so they read along the ruler.
		const Transform2D turned = Transform2D(-Math::PI / 2.0, Point2(ascent + line_width(), along - 2));
		in_look.canvas->draw_set_transform_matrix(in_look.canvas->get_transform() * turned);
		in_look.canvas->draw_string(in_look.font, Point2(), label, HORIZONTAL_ALIGNMENT_LEFT, -1, in_look.font_size, in_look.text);
		in_look.canvas->draw_set_transform_matrix(in_look.canvas->get_transform());
	}
}

} // namespace

// Maps one ruler unit to scene units. The unit follows the grid when it is shown, and the zoom otherwise.
Transform2D CanvasItemEditor::_ruler_unit_transform(real_t in_tick_scale) {
	Transform2D units;
	if (!(ci_manipulator->is_grid_snap_enabled() || is_grid_visible())) {
		const real_t step = CanvasItemEditorRules::ruler_base_step(zoom, in_tick_scale);
		units.scale(Size2(step, step));
		return units;
	}

	const List<CanvasItem *> selection = _get_edited_canvas_items();
	const bool relative = ci_manipulator->is_snap_relative_enabled() && selection.size() > 0;
	units.translate_local(relative ? _get_encompassing_rect_from_list(selection).position : ci_manipulator->get_grid_offset());
	units.scale_basis(ci_manipulator->get_grid_step() * Math::pow(2.0, ci_manipulator->get_grid_step_multiplier()));
	while ((transform * units).get_scale().x < 50.0 * in_tick_scale || (transform * units).get_scale().y < 50.0 * in_tick_scale) {
		units.scale_basis(Point2(2, 2));
	}
	return units;
}

void CanvasItemEditor::_draw_rulers() {
	RulerLook look;
	look.canvas = viewport;
	look.background = get_theme_color(CACHED_NAME("ruler_color"), EditorStringName(Editor));
	const Color font_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	look.graduation = font_color.lerp(look.background, 0.5);
	look.text = font_color;
	look.text.a = 0.9;
	look.font = get_theme_font(CACHED_NAME("rulers"), EditorStringName(EditorFonts));
	look.font_size = ruler_font_size;
	look.width = ci_manipulator->get_ruler_width();
	look.lang = _get_locale();

	Transform2D major_subdivide;
	major_subdivide.scale(Size2(1.0 / MAJOR_SUBDIVISION, 1.0 / MAJOR_SUBDIVISION));
	Transform2D minor_subdivide;
	minor_subdivide.scale(Size2(1.0 / MINOR_SUBDIVISION, 1.0 / MINOR_SUBDIVISION));

	const Transform2D ruler_transform = _ruler_unit_transform(look.width / 15.0);
	look.units = ruler_transform * major_subdivide * minor_subdivide;
	// Multiplied left to right so the rounding matches the labels' own transform.
	look.to_screen = transform * ruler_transform * major_subdivide * minor_subdivide;
	// The graduations that fall inside the view, in ruler space.
	const Transform2D from_screen = look.to_screen.affine_inverse();
	look.first_tick = from_screen.xform(Point2(look.width, look.width));
	look.last_tick = from_screen.xform(viewport->get_size());

	draw_ruler(look, true, viewport->get_size());
	draw_ruler(look, false, viewport->get_size());
	viewport->draw_rect(Rect2(Point2(), Size2(look.width, look.width)), look.graduation);
}

namespace {

struct GridLook {
	CanvasItem *canvas = nullptr;
	Transform2D to_scene;
	Size2 view_size;
	Point2 offset;
	Point2 step;
	int step_multiplier = 0;
	Vector2i primary_step;
	Color secondary;
	Color primary;
};

// Draws the grid lines that run across one axis. Axis 0 draws vertical lines.
void draw_grid_lines(const GridLook &in_look, int in_axis) {
	if (in_look.step[in_axis] == 0) {
		return;
	}
	const double cell_size = in_look.step[in_axis] * Math::pow(2.0, in_look.step_multiplier);
	const real_t pixels = in_axis == 0 ? in_look.view_size.width : in_look.view_size.height;

	int previous_cell = 0;
	for (int i = 0; i < pixels; i++) {
		const Vector2 probe = in_axis == 0 ? Vector2(i, 0) : Vector2(0, i);
		const int cell = Math::fast_ftoi(Math::floor((in_look.to_scene.xform(probe)[in_axis] - in_look.offset[in_axis]) / cell_size));
		if (i == 0) {
			previous_cell = cell;
		}
		if (previous_cell != cell) {
			const Color color = CanvasItemEditorRules::is_primary_grid_line(cell, in_look.primary_step[in_axis]) ? in_look.primary : in_look.secondary;
			if (in_axis == 0) {
				in_look.canvas->draw_line(Point2(i, 0), Point2(i, in_look.view_size.height), color, line_width());
			} else {
				in_look.canvas->draw_line(Point2(0, i), Point2(in_look.view_size.width, i), color, line_width());
			}
		}
		previous_cell = cell;
	}
}

} // namespace

void CanvasItemEditor::_draw_grid() {
	if (!is_grid_visible()) {
		return;
	}

	GridLook look;
	look.canvas = viewport;
	look.to_scene = transform.affine_inverse();
	look.view_size = viewport->get_size();
	look.step = ci_manipulator->get_grid_step();
	look.step_multiplier = ci_manipulator->get_grid_step_multiplier();
	look.primary_step = primary_grid_step;

	const List<CanvasItem *> selection = _get_edited_canvas_items();
	if (ci_manipulator->is_snap_relative_enabled() && selection.size() > 0) {
		// A relative grid starts at the selection, so the offset is the remainder of its corner.
		const Vector2 corner = _get_encompassing_rect_from_list(selection).position;
		const real_t scale = (real_t)Math::pow(2.0, look.step_multiplier);
		look.offset = Vector2(std::fmod(corner.x, look.step.x * scale), std::fmod(corner.y, look.step.y * scale));
	} else {
		look.offset = ci_manipulator->get_grid_offset();
	}

	// Every few lines a stronger one makes measuring easier. The Configure Snap dialog sets how many.
	look.secondary = GET_EDITOR_SETTING("editors/planar/grid_color");
	look.primary = Color(look.secondary.r, look.secondary.g, look.secondary.b, look.secondary.a * 2.5);

	draw_grid_lines(look, 0);
	draw_grid_lines(look, 1);
}

namespace {

// What the ruler tool paints, in screen pixels unless noted.
struct RulerToolInput {
	OutlinedText text;
	Color fill;
	Color secondary_fill;
	Color line;
	Color secondary_line;
	Point2 begin;
	Point2 end;
	Point2 origin; // In scene units. Shown when both ends meet.
	Point2 grid_step;
	Size2 canvas_size;
	real_t zoom = 1;
	bool grid_snap = false;
	String lang;
	Ref<Texture2D> position_icon;
	Point2 icon_position;
};

class RulerToolPainter final {
	static constexpr float TEXT_WIDTH = 76;
	static constexpr float ANGLE_TEXT_WIDTH = 54;

	const RulerToolInput &in;
	CanvasItem *canvas;
	Point2 corner;
	Vector2 length_vector; // The measured span in scene units.
	real_t horizontal_angle = 0;
	real_t vertical_angle = 0;
	bool has_triangle = false;
	float text_height = 0;

	[[nodiscard]] String pixels(real_t in_value) const { return format_with("%.1f px", in_value, in.lang); }
	[[nodiscard]] String degrees(int in_value) const { return format_with(U"%d°", in_value, in.lang); }
	[[nodiscard]] String units(const String &in_format, const Variant &in_value) const { return format_with(in_format + TTR("units"), in_value, in.lang); }

	[[nodiscard]] Point2 centered_label(real_t in_min_y, real_t in_max_y_margin, real_t in_y_shift) const;
	[[nodiscard]] Point2 label_beside_begin(const Point2 &in_main) const;
	[[nodiscard]] Point2 label_beside_end(const Point2 &in_main, real_t in_end_nudge) const;
	void draw_triangle() const;
	void draw_triangle_labels(const Point2 &in_main) const;
	[[nodiscard]] Point2 vertical_angle_position(const Point2 &in_beside_begin) const;
	[[nodiscard]] Point2 horizontal_angle_position(const Point2 &in_main, const Point2 &in_beside_end) const;
	void draw_grid_units() const;

public:
	explicit RulerToolPainter(const RulerToolInput &in_input);
	void draw() const;
};

RulerToolPainter::RulerToolPainter(const RulerToolInput &in_input) :
		in(in_input), canvas(in_input.text.canvas) {
	corner = Point2(in.begin.x, in.end.y);
	length_vector = (in.begin - in.end).abs() / in.zoom;
	horizontal_angle = length_vector.angle();
	vertical_angle = Math::PI / 2.0 - horizontal_angle;
	has_triangle = !(Math::is_equal_approx(in.begin.y, corner.y) || Math::is_equal_approx(in.end.x, corner.x));
	text_height = in.text.font->get_height(in.text.size);
}

// The main label sits between the two ends and stays inside the canvas.
Point2 RulerToolPainter::centered_label(real_t in_min_y, real_t in_max_y_margin, real_t in_y_shift) const {
	Point2 position = (in.begin + in.end) / 2 + Vector2(-TEXT_WIDTH / 2, in_y_shift);
	position.x = CLAMP(position.x, TEXT_WIDTH / 2, in.canvas_size.x - TEXT_WIDTH * 1.5);
	position.y = CLAMP(position.y, in_min_y, in.canvas_size.y - in_max_y_margin);
	return position;
}

Point2 RulerToolPainter::label_beside_begin(const Point2 &in_main) const {
	Point2 position = in_main;
	position.x = in.begin.x < in_main.x ? MIN(in_main.x - TEXT_WIDTH, in.begin.x - TEXT_WIDTH / 2) : MAX(in_main.x + TEXT_WIDTH, in.begin.x - TEXT_WIDTH / 2);
	return position;
}

Point2 RulerToolPainter::label_beside_end(const Point2 &in_main, real_t in_end_nudge) const {
	Point2 position = in_main;
	position.y = in.end.y < in_main.y ? MIN(in_main.y - text_height * 2, in.end.y + in_end_nudge) : MAX(in_main.y + text_height * 2, in.end.y + in_end_nudge);
	return position;
}

void RulerToolPainter::draw_triangle() const {
	canvas->draw_line(in.begin, corner, in.secondary_line, line_width());
	canvas->draw_line(corner, in.end, in.secondary_line, line_width());

	const CanvasItemEditorRules::AngleArcs arcs = CanvasItemEditorRules::angle_arcs(in.end - in.begin, horizontal_angle, length_vector.length() * in.zoom);
	constexpr int ARC_POINTS = 8;
	const real_t arc_width = Math::round(EDSCALE * 2.0);
	canvas->draw_arc(in.begin, arcs.first_radius, arcs.first_start, arcs.first_end, ARC_POINTS, in.line, arc_width);
	canvas->draw_arc(in.end, arcs.second_radius, arcs.second_start, arcs.second_end, ARC_POINTS, in.line, arc_width);
}

Point2 RulerToolPainter::vertical_angle_position(const Point2 &in_beside_begin) const {
	Point2 position;
	position.x = CLAMP(in.begin.x - ANGLE_TEXT_WIDTH / 2, ANGLE_TEXT_WIDTH / 2, in.canvas_size.x - ANGLE_TEXT_WIDTH);
	position.y = in.begin.y < in.end.y ? MIN(in_beside_begin.y - 2 * text_height, in.begin.y - text_height * 0.5) : MAX(in_beside_begin.y + text_height * 3, in.begin.y + text_height * 1.5);
	return position;
}

// The label drops below or rises above the end, and gives way to the length label when they collide.
Point2 RulerToolPainter::horizontal_angle_position(const Point2 &in_main, const Point2 &in_beside_end) const {
	Point2 position;
	position.x = CLAMP(in.end.x - ANGLE_TEXT_WIDTH / 2, ANGLE_TEXT_WIDTH / 2, in.canvas_size.x - ANGLE_TEXT_WIDTH);
	const bool collides = Math::abs(in_beside_end.x - position.x) < TEXT_WIDTH;
	if (in.begin.y < in.end.y) {
		position.y = in.end.y + text_height * 1.5;
		if (collides) {
			const int rows = 1.5 + (int)in.grid_snap;
			position.y = MAX(in_main.y + rows * text_height, MAX(in.end.y + text_height * 1.5, in_beside_end.y + rows * text_height));
		}
	} else {
		position.y = in.end.y - text_height * 0.5;
		if (collides) {
			const int rows = 1 + (int)in.grid_snap;
			position.y = MIN(in_main.y - rows * text_height, MIN(in.end.y - text_height * 0.5, in_beside_end.y - rows * text_height));
		}
	}
	return position;
}

void RulerToolPainter::draw_triangle_labels(const Point2 &in_main) const {
	const Point2 beside_begin = label_beside_begin(in_main);
	in.text.draw(beside_begin, pixels(length_vector.y), in.secondary_fill);
	in.text.draw(vertical_angle_position(beside_begin), degrees(std::round(180 * vertical_angle / Math::PI)), in.secondary_fill);

	const Point2 beside_end = label_beside_end(in_main, -text_height / 2);
	in.text.draw(beside_end, pixels(length_vector.x), in.secondary_fill);
	in.text.draw(horizontal_angle_position(in_main, beside_end), degrees(std::round(180 * horizontal_angle / Math::PI)), in.secondary_fill);
}

// With grid snapping on, the span is also given in grid cells below the pixel labels.
void RulerToolPainter::draw_grid_units() const {
	const Point2 main = centered_label(text_height * 2.5, text_height / 2, text_height / 2);
	if (!has_triangle) {
		in.text.draw(main, units("%d ", std::round((length_vector / in.grid_step).length())), in.fill);
		return;
	}
	in.text.draw(main, units("%.2f ", (length_vector / in.grid_step).length()), in.fill);
	in.text.draw(label_beside_begin(main), units("%d ", std::round(length_vector.y / in.grid_step.y)), in.secondary_fill);
	in.text.draw(label_beside_end(main, text_height / 2), units("%d ", std::round(length_vector.x / in.grid_step.x)), in.secondary_fill);
}

void RulerToolPainter::draw() const {
	canvas->draw_line(in.begin, in.end, in.line, Math::round(EDSCALE * 3));
	if (has_triangle) {
		draw_triangle();
	}

	const Point2 main = centered_label(text_height * 1.5, text_height * 1.5, -text_height / 2);
	if (in.begin.is_equal_approx(in.end)) {
		in.text.draw(main, (String)in.origin, in.fill);
		canvas->draw_texture(in.position_icon, in.icon_position);
		return;
	}

	in.text.draw(main, pixels(length_vector.length()), in.fill);
	if (has_triangle) {
		draw_triangle_labels(main);
	}
	if (in.grid_snap) {
		draw_grid_units();
	}
}

} // namespace

void CanvasItemEditor::_draw_ruler_tool() {
	if (ci_manipulator->get_tool() != CanvasItemManipulator::TOOL_RULER) {
		return;
	}

	RulerToolInput input;
	input.origin = ci_manipulator->get_ruler_tool_origin();
	input.grid_snap = ci_manipulator->is_grid_snap_enabled();
	input.position_icon = get_editor_theme_icon(CACHED_NAME("EditorPosition"));
	input.icon_position = (input.origin - view_offset) * zoom - input.position_icon->get_size() / 2;
	if (!ci_manipulator->is_ruler_tool_active()) {
		if (input.grid_snap) {
			viewport->draw_texture(input.position_icon, input.icon_position);
		}
		return;
	}

	input.line = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	input.secondary_line = input.line;
	input.secondary_line.a = 0.5;
	input.begin = (input.origin - view_offset) * zoom;
	input.end = ci_manipulator->snap_point(viewport->get_local_mouse_position() / zoom + view_offset) * zoom - view_offset * zoom;
	input.zoom = zoom;
	input.canvas_size = viewport->get_rect().size;
	input.grid_step = ci_manipulator->get_grid_step();
	input.lang = _get_locale();

	input.fill = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	input.secondary_fill = input.fill;
	input.secondary_fill.set_v(input.secondary_fill.get_v() > 0.5 ? 0.7 : 0.3);
	input.text = make_measure_text(this, viewport, 4, input.fill);
	RulerToolPainter(input).draw();
}

void CanvasItemEditor::_draw_straight_line(Point2 in_from, Point2 in_to, Color in_color) {
	const Vector<Point2> hits = CanvasItemEditorRules::line_through_view(transform.xform(in_from), transform.xform(in_to), viewport->get_size());
	if (hits.size() >= 2) {
		RenderingSystem::get_singleton()->canvas_item_add_line(viewport->get_canvas_item(), hits[0], hits[1], in_color);
	}
}

void CanvasItemEditor::_draw_axis() {
	if (show_origin) {
		_draw_straight_line(Point2(), Point2(1, 0), get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor)) * Color(1, 1, 1, 0.75));
		_draw_straight_line(Point2(), Point2(0, 1), get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor)) * Color(1, 1, 1, 0.75));
	}
	if (!show_viewport) {
		return;
	}

	// The border of the game window, as set in the project settings.
	const Color border_color = GET_EDITOR_SETTING("editors/planar/viewport_border_color");
	const Size2 window_size = Size2(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	const Vector2 corners[4] = {
		transform.xform(Vector2(0, 0)),
		transform.xform(Vector2(window_size.width, 0)),
		transform.xform(Vector2(window_size.width, window_size.height)),
		transform.xform(Vector2(0, window_size.height))
	};
	for (int i = 0; i < 4; i++) {
		RenderingSystem::get_singleton()->canvas_item_add_line(viewport->get_canvas_item(), corners[i], corners[(i + 1) % 4], border_color);
	}
}

void CanvasItemEditor::_draw_hover() {
	const Vector2 icon_size = Vector2(1, 1) * get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Color faded(1.0, 1.0, 1.0, 0.5);

	List<Rect2> placed;
	for (const _HoverResult &result : hovering_results) {
		const Size2 name_size = font->get_string_size(result.name, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size);
		const Size2 item_size = Size2(icon_size.x + 4 + name_size.x, MAX(icon_size.y, name_size.y - 3));

		Point2 pos = transform.xform(result.position) - Point2(0, item_size.y) + (Point2(icon_size.x, -icon_size.y) / 4);
		// Labels that would overlap an earlier one are lifted above it.
		for (const Rect2 &other : placed) {
			if (other.intersects(Rect2(pos, item_size))) {
				pos.y = other.get_position().y - item_size.y;
			}
		}
		placed.push_back(Rect2(pos, item_size));

		viewport->draw_texture_rect(result.icon, Rect2(pos, icon_size), false, faded);
		viewport->draw_string(font, pos + Point2(icon_size.x + 4, item_size.y - 3), result.name, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, faded);
	}
}

// Sets the text that names the running drag. A drag with no text of its own leaves the old text alone.
void CanvasItemEditor::_update_drag_message() {
	const CanvasItemManipulator::DragType drag_type = ci_manipulator->get_drag_type();
	if (drag_type == CanvasItemManipulator::DRAG_NONE) {
		return;
	}
	const TypedArray<CanvasItem> dragged = ci_manipulator->get_drag_selection();
	if (dragged.is_empty() || !dragged.front()) {
		return;
	}

	const Transform2D current = Object::cast_to<CanvasItem>(dragged.front())->get_global_transform();
	const bool local_space = ci_manipulator->is_local_space_enabled();
	const int decimals = Math::range_step_decimals((double)GET_EDITOR_SETTING("interface/inspector/default_float_step"));
	const String lang = _get_locale();
	const auto number = [&](double in_value) {
		return TranslationSystem::get_singleton()->format_number(String::num(in_value, decimals), lang);
	};

	switch (drag_type) {
		case CanvasItemManipulator::DRAG_MOVE:
		case CanvasItemManipulator::DRAG_MOVE_X:
		case CanvasItemManipulator::DRAG_MOVE_Y: {
			const Vector2 delta = current.get_origin() - original_transform.get_origin();
			if (drag_type == CanvasItemManipulator::DRAG_MOVE || local_space) {
				message = TTR("Moving:") + " (" + number(delta.x) + ", " + number(delta.y) + ") px";
			} else {
				message = TTR("Moving:") + " " + number(drag_type == CanvasItemManipulator::DRAG_MOVE_X ? delta.x : delta.y) + " px";
			}
		} break;

		case CanvasItemManipulator::DRAG_ROTATE:
			message = TTR("Rotating:") + " " + number(Math::rad_to_deg(current.get_rotation() - original_transform.get_rotation())) + String::utf8(" °");
			break;

		case CanvasItemManipulator::DRAG_SCALE_X:
		case CanvasItemManipulator::DRAG_SCALE_Y:
		case CanvasItemManipulator::DRAG_SCALE_BOTH: {
			const Vector2 before = original_transform.get_scale();
			const Vector2 safe_before = (Math::is_zero_approx(before.x) || Math::is_zero_approx(before.y)) ? Vector2(CMP_EPSILON, CMP_EPSILON) : before;
			const Vector2 ratio = current.get_scale() / safe_before;
			if (drag_type == CanvasItemManipulator::DRAG_SCALE_BOTH || !local_space) {
				message = TTR("Scaling:") + String::utf8(" ×(") + number(ratio.x) + ", " + number(ratio.y) + ")";
			} else {
				message = TTR("Scaling:") + String::utf8(" ×") + number(drag_type == CanvasItemManipulator::DRAG_SCALE_X ? ratio.x : ratio.y);
			}
		} break;

		default:
			break;
	}
}

void CanvasItemEditor::_draw_message() {
	_update_drag_message();
	if (message.is_empty()) {
		return;
	}

	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Point2 anchor = Point2(ci_manipulator->get_ruler_width() + 10 * EDSCALE, viewport->get_size().y - 14 * EDSCALE);
	// Two dark copies shifted diagonally keep the text readable over any scene.
	const Color shadow(0, 0, 0, 0.8);
	viewport->draw_string(font, anchor + Point2(1, 1), message, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, shadow);
	viewport->draw_string(font, anchor + Point2(-1, -1), message, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, shadow);
	viewport->draw_string(font, anchor, message, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(1, 1, 1, 1));
}

void CanvasItemEditor::_draw_viewport() {
	// The canvas transform follows the zoom and the scroll position.
	transform = Transform2D();
	transform.scale_basis(Size2(zoom, zoom));
	transform.columns[2] = -view_offset * zoom;
	EditorNode::get_singleton()->get_scene_root()->set_global_canvas_transform(transform);

	_draw_grid();
	_draw_ruler_tool();
	_draw_axis();
	if (Entity *scene = EditorNode::get_singleton()->get_edited_scene()) {
		_draw_locks_and_groups(scene);
		_draw_invisible_nodes_positions(scene);
	}
	_draw_selection();

	RenderingSystem::get_singleton()->canvas_item_add_set_transform(viewport->get_canvas_item(), Transform2D());

	EditorNode::get_singleton()->get_editor_plugins_over()->forward_canvas_draw_over_viewport(viewport);
	EditorNode::get_singleton()->get_editor_plugins_force_over()->forward_canvas_force_draw_over_viewport(viewport);

	if (ci_manipulator->is_showing_rulers()) {
		_draw_rulers();
	}
	if (ci_manipulator->is_showing_guides()) {
		_draw_guides();
	}
	_draw_smart_snapping();
	_draw_focus();
	_draw_hover();
	_draw_message();
}

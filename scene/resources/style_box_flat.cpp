/**************************************************************************/
/*  style_box_flat.cpp                                                    */

#include "style_box_flat.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/style_box_flat_mesh.h"
#include "systems/text/text_system.h"

float StyleBoxFlat::get_style_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0.0);
	return border_width[in_side];
}

void StyleBoxFlat::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (!anti_aliased && in_property.name == "anti_aliasing_size") {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

void StyleBoxFlat::set_bg_color(const Color &in_color) {
	bg_color = in_color;
	emit_changed();
}

Color StyleBoxFlat::get_bg_color() const {
	return bg_color;
}

void StyleBoxFlat::set_border_color(const Color &in_color) {
	border_color = in_color;
	emit_changed();
}

Color StyleBoxFlat::get_border_color() const {
	return border_color;
}

void StyleBoxFlat::set_border_width_all(int in_size_arg) {
	for (real_t &width : border_width) {
		width = in_size_arg;
	}
	emit_changed();
}

int StyleBoxFlat::get_border_width_min() const {
	return MIN(MIN(border_width[0], border_width[1]), MIN(border_width[2], border_width[3]));
}

void StyleBoxFlat::set_border_width(Side in_side, int in_width_arg) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	border_width[in_side] = in_width_arg;
	emit_changed();
}

int StyleBoxFlat::get_border_width(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0);
	return border_width[in_side];
}

void StyleBoxFlat::set_border_blend(bool in_blend) {
	blend_border = in_blend;
	emit_changed();
}

bool StyleBoxFlat::get_border_blend() const {
	return blend_border;
}

void StyleBoxFlat::set_corner_radius(const Corner in_corner, const int radius) {
	RETURN_IF_BAD_INDEX((int)in_corner, 4);
	corner_radius[in_corner] = radius;
	emit_changed();
}

void StyleBoxFlat::set_corner_radius_all(int radius) {
	for (int i = 0; i < 4; i++) {
		corner_radius[i] = radius;
	}

	emit_changed();
}

void StyleBoxFlat::set_corner_radius_individual(const int radius_top_left, const int radius_top_right, const int radius_bottom_right, const int radius_bottom_left) {
	corner_radius[0] = radius_top_left;
	corner_radius[1] = radius_top_right;
	corner_radius[2] = radius_bottom_right;
	corner_radius[3] = radius_bottom_left;

	emit_changed();
}

int StyleBoxFlat::get_corner_radius(const Corner in_corner) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_corner, 4, 0);
	return corner_radius[in_corner];
}

void StyleBoxFlat::set_corner_detail(const int &in_corner_detail) {
	corner_detail = CLAMP(in_corner_detail, 1, 20);
	emit_changed();
}

int StyleBoxFlat::get_corner_detail() const {
	return corner_detail;
}

void StyleBoxFlat::set_expand_margin(Side in_side, float in_size_arg) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	expand_margin[in_side] = in_size_arg;
	emit_changed();
}

void StyleBoxFlat::set_expand_margin_all(float in_expand_margin_size) {
	for (int i = 0; i < 4; i++) {
		expand_margin[i] = in_expand_margin_size;
	}
	emit_changed();
}

void StyleBoxFlat::set_expand_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom) {
	expand_margin[SIDE_LEFT] = in_left_arg;
	expand_margin[SIDE_TOP] = in_top;
	expand_margin[SIDE_RIGHT] = in_right_arg;
	expand_margin[SIDE_BOTTOM] = in_bottom;
	emit_changed();
}

float StyleBoxFlat::get_expand_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0.0);
	return expand_margin[in_side];
}

void StyleBoxFlat::set_draw_center(bool in_enabled) {
	draw_center = in_enabled;
	emit_changed();
}

bool StyleBoxFlat::is_draw_center_enabled() const {
	return draw_center;
}

void StyleBoxFlat::set_skew(Vector2 in_skew) {
	skew = in_skew;
	emit_changed();
}

Vector2 StyleBoxFlat::get_skew() const {
	return skew;
}

void StyleBoxFlat::set_shadow_color(const Color &in_color) {
	shadow_color = in_color;
	emit_changed();
}

Color StyleBoxFlat::get_shadow_color() const {
	return shadow_color;
}

void StyleBoxFlat::set_shadow_size(const int &in_size_arg) {
	shadow_size = in_size_arg;
	emit_changed();
}

int StyleBoxFlat::get_shadow_size() const {
	return shadow_size;
}

void StyleBoxFlat::set_shadow_offset(const Point2 &in_offset_arg) {
	shadow_offset = in_offset_arg;
	emit_changed();
}

Point2 StyleBoxFlat::get_shadow_offset() const {
	return shadow_offset;
}

void StyleBoxFlat::set_anti_aliased(const bool &in_anti_aliased) {
	anti_aliased = in_anti_aliased;
	emit_changed();
	notify_property_list_changed();
}

bool StyleBoxFlat::is_anti_aliased() const {
	return anti_aliased;
}

void StyleBoxFlat::set_aa_size(const real_t in_aa_size) {
	aa_size = CLAMP(in_aa_size, 0.01, 10);
	emit_changed();
}

real_t StyleBoxFlat::get_aa_size() const {
	return aa_size;
}

namespace {

// Two sizes that share a length, and the most each may take of it.
struct BoxSpan {
	int first;
	int second;
	real_t length;
	real_t first_max;
	real_t second_max;
};

// Scales a pair down to fit. Each entry keeps the smallest size any span gave it.
void fit_box_span(const BoxSpan &in_span, const real_t *in_sizes, real_t *r_fitted) {
	const real_t first = in_sizes[in_span.first];
	const real_t second = in_sizes[in_span.second];
	const real_t factor = (first + second == 0.0) ? 1.0 : MIN(1.0, in_span.length / (first + second));
	r_fitted[in_span.first] = MIN(MIN(first * factor, in_span.first_max), r_fitted[in_span.first]);
	r_fitted[in_span.second] = MIN(MIN(second * factor, in_span.second_max), r_fitted[in_span.second]);
}

// Grows each side of a rect by its width times the factor.
Rect2 grow_box_sides(const Rect2 &in_rect, const real_t *in_widths, real_t in_factor) {
	return in_rect.grow_individual(in_widths[SIDE_LEFT] * in_factor, in_widths[SIDE_TOP] * in_factor, in_widths[SIDE_RIGHT] * in_factor, in_widths[SIDE_BOTTOM] * in_factor);
}

// The feather on the sides that have a border, or else on those that lack one.
void feather_sides(const real_t *in_border, bool in_bordered, real_t in_feather, real_t *r_widths) {
	for (int i = 0; i < 4; i++) {
		r_widths[i] = (in_border[i] > 0) == in_bordered ? in_feather : 0;
	}
}

} //namespace

bool StyleBoxFlat::_has_border() const {
	return border_width[0] > 0 || border_width[1] > 0 || border_width[2] > 0 || border_width[3] > 0;
}

// Sharp boxes without a skew stay crisp and cheap, so they get no fade.
real_t StyleBoxFlat::_get_feather() const {
	const bool rounded = corner_radius[0] > 0 || corner_radius[1] > 0 || corner_radius[2] > 0 || corner_radius[3] > 0;
	if (!anti_aliased || (!rounded && skew.is_zero_approx())) {
		return 0;
	}
	// The fade keeps its width on screen however much the canvas is scaled.
	real_t oversampling = TextSystem::get_current_drawn_item_oversampling();
	if (oversampling == 0.0) {
		oversampling = 1.0;
	}
	return aa_size / oversampling;
}

Color StyleBoxFlat::_get_color_inside_border() const {
	return draw_center ? bg_color : Color(border_color, 0);
}

Rect2 StyleBoxFlat::get_draw_rect(const Rect2 &in_rect_arg) const {
	Rect2 draw_rect = in_rect_arg.grow_individual(expand_margin[SIDE_LEFT], expand_margin[SIDE_TOP], expand_margin[SIDE_RIGHT], expand_margin[SIDE_BOTTOM]);

	if (shadow_size > 0) {
		Rect2 shadow_rect = draw_rect.grow(shadow_size);
		shadow_rect.position += shadow_offset;
		draw_rect = draw_rect.merge(shadow_rect);
	}

	return draw_rect;
}

StyleBoxFlat::Layout StyleBoxFlat::_lay_out(const Rect2 &in_style_rect) const {
	Layout layout;
	layout.style_rect = in_style_rect;
	layout.frame = in_style_rect;
	layout.feather = _get_feather();

	const real_t width = MAX(in_style_rect.size.width - layout.feather * 2, 0);
	const real_t height = MAX(in_style_rect.size.height - layout.feather * 2, 0);

	// Opposite borders and radii are cut down until they no longer overlap.
	real_t border[4] = { 1000000, 1000000, 1000000, 1000000 };
	fit_box_span({ SIDE_TOP, SIDE_BOTTOM, height, height, height }, border_width, border);
	fit_box_span({ SIDE_LEFT, SIDE_RIGHT, width, width, width }, border_width, border);

	const real_t above_bottom = height - border[SIDE_BOTTOM];
	const real_t below_top = height - border[SIDE_TOP];
	const real_t before_right = width - border[SIDE_RIGHT];
	const real_t after_left = width - border[SIDE_LEFT];
	fit_box_span({ CORNER_TOP_RIGHT, CORNER_BOTTOM_RIGHT, height, above_bottom, below_top }, corner_radius, layout.radius);
	fit_box_span({ CORNER_TOP_LEFT, CORNER_BOTTOM_LEFT, height, above_bottom, below_top }, corner_radius, layout.radius);
	fit_box_span({ CORNER_TOP_LEFT, CORNER_TOP_RIGHT, width, before_right, after_left }, corner_radius, layout.radius);
	fit_box_span({ CORNER_BOTTOM_LEFT, CORNER_BOTTOM_RIGHT, width, before_right, after_left }, corner_radius, layout.radius);

	layout.infill = grow_box_sides(in_style_rect, border, -1);
	for (int i = 0; i < 4; i++) {
		if (layout.feather > 0 && border_width[i] > 0) {
			layout.frame = layout.frame.grow_side(Side(i), -layout.feather);
		}
	}
	return layout;
}

void StyleBoxFlat::_add_shadow(StyleBoxFlatMesh &r_mesh, const Rect2 &in_style_rect) const {
	Rect2 core = in_style_rect;
	core.position += shadow_offset;
	Rect2 reach = in_style_rect.grow(shadow_size);
	reach.position += shadow_offset;

	r_mesh.set_frame(core);
	r_mesh.add_ring(reach, core, shadow_color, Color(shadow_color, 0));
	if (draw_center) {
		r_mesh.add_fill(core, shadow_color);
	}
}

void StyleBoxFlat::_add_hard_body(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const {
	if (_has_border()) {
		const Color inner_color = blend_border ? _get_color_inside_border() : border_color;
		r_mesh.add_ring(in_layout.frame, in_layout.infill, inner_color, border_color);
	}
	if (draw_center) {
		r_mesh.add_fill(in_layout.infill, bg_color);
	}
}

void StyleBoxFlat::_add_soft_body(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const {
	// A blended border runs into the fill, so the fill needs no fade then.
	if (draw_center && blend_border && _has_border()) {
		r_mesh.add_fill(in_layout.infill, bg_color);
	} else if (draw_center) {
		_add_soft_center(r_mesh, in_layout);
	}
	if (_has_border()) {
		_add_soft_border(r_mesh, in_layout);
	}
}

// The fill fades out by itself along the sides that have no border to do it.
void StyleBoxFlat::_add_soft_center(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const {
	real_t fade[4];
	feather_sides(border_width, false, in_layout.feather, fade);
	const Rect2 faded = grow_box_sides(in_layout.infill, fade, 0.5);
	const Rect2 solid = grow_box_sides(faded, fade, -1);

	r_mesh.add_fill(solid, bg_color);
	r_mesh.add_ring(faded, solid, bg_color, Color(bg_color, 0));
}

// Each bordered side fades on both edges, half a feather to either side.
void StyleBoxFlat::_add_soft_border(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const {
	real_t fade[4];
	feather_sides(border_width, true, in_layout.feather, fade);
	const Rect2 inner_solid = grow_box_sides(in_layout.infill, fade, 0.5);
	const Rect2 outer_faded = grow_box_sides(in_layout.style_rect, fade, 0.5);
	const Rect2 outer_solid = grow_box_sides(in_layout.frame, fade, 0.5);

	if (blend_border) {
		r_mesh.add_ring(outer_solid, in_layout.infill, _get_color_inside_border(), border_color);
	} else {
		r_mesh.add_ring(outer_solid, inner_solid, border_color, border_color);
		r_mesh.add_ring(inner_solid, grow_box_sides(inner_solid, fade, -1), _get_color_inside_border(), border_color);
	}
	r_mesh.add_ring(outer_faded, outer_solid, border_color, Color(border_color, 0));
}

void StyleBoxFlat::draw(RID in_canvas_item, const Rect2 &in_rect_arg) const {
	if (!_has_border() && !draw_center && shadow_size <= 0) {
		return;
	}
	const Rect2 style_rect = in_rect_arg.grow_individual(expand_margin[SIDE_LEFT], expand_margin[SIDE_TOP], expand_margin[SIDE_RIGHT], expand_margin[SIDE_BOTTOM]);
	if (Math::is_zero_approx(style_rect.size.width) || Math::is_zero_approx(style_rect.size.height)) {
		return;
	}

	const Layout layout = _lay_out(style_rect);
	StyleBoxFlatMesh mesh(layout.radius, corner_detail, skew);
	if (shadow_size > 0) {
		_add_shadow(mesh, style_rect);
	}

	mesh.set_frame(layout.frame);
	if (layout.feather > 0) {
		_add_soft_body(mesh, layout);
	} else {
		_add_hard_body(mesh, layout);
	}
	mesh.draw(in_canvas_item, style_rect.grow(layout.feather));
}

void StyleBoxFlat::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_bg_color", "color"), &StyleBoxFlat::set_bg_color);
	ClassRegistry::bind_method(D_METHOD("get_bg_color"), &StyleBoxFlat::get_bg_color);

	ClassRegistry::bind_method(D_METHOD("set_border_color", "color"), &StyleBoxFlat::set_border_color);
	ClassRegistry::bind_method(D_METHOD("get_border_color"), &StyleBoxFlat::get_border_color);

	ClassRegistry::bind_method(D_METHOD("set_border_width_all", "width"), &StyleBoxFlat::set_border_width_all);
	ClassRegistry::bind_method(D_METHOD("get_border_width_min"), &StyleBoxFlat::get_border_width_min);

	ClassRegistry::bind_method(D_METHOD("set_border_width", "margin", "width"), &StyleBoxFlat::set_border_width);
	ClassRegistry::bind_method(D_METHOD("get_border_width", "margin"), &StyleBoxFlat::get_border_width);

	ClassRegistry::bind_method(D_METHOD("set_border_blend", "blend"), &StyleBoxFlat::set_border_blend);
	ClassRegistry::bind_method(D_METHOD("get_border_blend"), &StyleBoxFlat::get_border_blend);

	ClassRegistry::bind_method(D_METHOD("set_corner_radius_all", "radius"), &StyleBoxFlat::set_corner_radius_all);

	ClassRegistry::bind_method(D_METHOD("set_corner_radius", "corner", "radius"), &StyleBoxFlat::set_corner_radius);
	ClassRegistry::bind_method(D_METHOD("get_corner_radius", "corner"), &StyleBoxFlat::get_corner_radius);

	ClassRegistry::bind_method(D_METHOD("set_expand_margin", "margin", "size"), &StyleBoxFlat::set_expand_margin);
	ClassRegistry::bind_method(D_METHOD("set_expand_margin_all", "size"), &StyleBoxFlat::set_expand_margin_all);
	ClassRegistry::bind_method(D_METHOD("get_expand_margin", "margin"), &StyleBoxFlat::get_expand_margin);

	ClassRegistry::bind_method(D_METHOD("set_draw_center", "draw_center"), &StyleBoxFlat::set_draw_center);
	ClassRegistry::bind_method(D_METHOD("is_draw_center_enabled"), &StyleBoxFlat::is_draw_center_enabled);

	ClassRegistry::bind_method(D_METHOD("set_skew", "skew"), &StyleBoxFlat::set_skew);
	ClassRegistry::bind_method(D_METHOD("get_skew"), &StyleBoxFlat::get_skew);

	ClassRegistry::bind_method(D_METHOD("set_shadow_color", "color"), &StyleBoxFlat::set_shadow_color);
	ClassRegistry::bind_method(D_METHOD("get_shadow_color"), &StyleBoxFlat::get_shadow_color);

	ClassRegistry::bind_method(D_METHOD("set_shadow_size", "size"), &StyleBoxFlat::set_shadow_size);
	ClassRegistry::bind_method(D_METHOD("get_shadow_size"), &StyleBoxFlat::get_shadow_size);

	ClassRegistry::bind_method(D_METHOD("set_shadow_offset", "offset"), &StyleBoxFlat::set_shadow_offset);
	ClassRegistry::bind_method(D_METHOD("get_shadow_offset"), &StyleBoxFlat::get_shadow_offset);

	ClassRegistry::bind_method(D_METHOD("set_anti_aliased", "anti_aliased"), &StyleBoxFlat::set_anti_aliased);
	ClassRegistry::bind_method(D_METHOD("is_anti_aliased"), &StyleBoxFlat::is_anti_aliased);

	ClassRegistry::bind_method(D_METHOD("set_aa_size", "size"), &StyleBoxFlat::set_aa_size);
	ClassRegistry::bind_method(D_METHOD("get_aa_size"), &StyleBoxFlat::get_aa_size);

	ClassRegistry::bind_method(D_METHOD("set_corner_detail", "detail"), &StyleBoxFlat::set_corner_detail);
	ClassRegistry::bind_method(D_METHOD("get_corner_detail"), &StyleBoxFlat::get_corner_detail);

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "bg_color"), "set_bg_color", "get_bg_color");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_center"), "set_draw_center", "is_draw_center_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "skew"), "set_skew", "get_skew");

	ADD_GROUP("Border Width", "border_width_");
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "border_width_left", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_border_width", "get_border_width", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "border_width_top", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_border_width", "get_border_width", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "border_width_right", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_border_width", "get_border_width", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "border_width_bottom", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_border_width", "get_border_width", SIDE_BOTTOM);

	ADD_GROUP("Border", "border_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "border_color"), "set_border_color", "get_border_color");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "border_blend"), "set_border_blend", "get_border_blend");

	ADD_GROUP("Corner Radius", "corner_radius_");
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "corner_radius_top_left", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_corner_radius", "get_corner_radius", CORNER_TOP_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "corner_radius_top_right", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_corner_radius", "get_corner_radius", CORNER_TOP_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "corner_radius_bottom_right", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_corner_radius", "get_corner_radius", CORNER_BOTTOM_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "corner_radius_bottom_left", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_corner_radius", "get_corner_radius", CORNER_BOTTOM_LEFT);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "corner_detail", PROPERTY_HINT_RANGE, "1,20,1"), "set_corner_detail", "get_corner_detail");

	ADD_GROUP("Expand Margins", "expand_margin_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_left", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_top", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_right", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_bottom", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_BOTTOM);

	ADD_GROUP("Shadow", "shadow_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shadow_color"), "set_shadow_color", "get_shadow_color");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_size", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_shadow_size", "get_shadow_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "shadow_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_shadow_offset", "get_shadow_offset");

	ADD_GROUP("Anti Aliasing", "anti_aliasing_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "anti_aliasing"), "set_anti_aliased", "is_anti_aliased");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "anti_aliasing_size", PROPERTY_HINT_RANGE, "0.01,10,0.001,suffix:px"), "set_aa_size", "get_aa_size");
}

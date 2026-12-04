/**************************************************************************/
/*  style_box_texture.cpp                                                 */

#include "style_box_texture.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

float StyleBoxTexture::get_style_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0.0);

	return texture_margin[in_side];
}

void StyleBoxTexture::set_texture(Ref<Texture2D> in_texture) {
	if (texture == in_texture) {
		return;
	}
	texture = in_texture;
	emit_changed();
}

Ref<Texture2D> StyleBoxTexture::get_texture() const {
	return texture;
}

void StyleBoxTexture::set_texture_margin(Side in_side, float in_size_arg) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);

	texture_margin[in_side] = in_size_arg;
	emit_changed();
}

void StyleBoxTexture::set_texture_margin_all(float in_size_arg) {
	for (int i = 0; i < 4; i++) {
		texture_margin[i] = in_size_arg;
	}
	emit_changed();
}

void StyleBoxTexture::set_texture_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom) {
	texture_margin[SIDE_LEFT] = in_left_arg;
	texture_margin[SIDE_TOP] = in_top;
	texture_margin[SIDE_RIGHT] = in_right_arg;
	texture_margin[SIDE_BOTTOM] = in_bottom;
	emit_changed();
}

float StyleBoxTexture::get_texture_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0.0);

	return texture_margin[in_side];
}

void StyleBoxTexture::set_expand_margin(Side in_side, float in_size_arg) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	expand_margin[in_side] = in_size_arg;
	emit_changed();
}

void StyleBoxTexture::set_expand_margin_all(float in_expand_margin_size) {
	for (int i = 0; i < 4; i++) {
		expand_margin[i] = in_expand_margin_size;
	}
	emit_changed();
}

void StyleBoxTexture::set_expand_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom) {
	expand_margin[SIDE_LEFT] = in_left_arg;
	expand_margin[SIDE_TOP] = in_top;
	expand_margin[SIDE_RIGHT] = in_right_arg;
	expand_margin[SIDE_BOTTOM] = in_bottom;
	emit_changed();
}

float StyleBoxTexture::get_expand_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0);
	return expand_margin[in_side];
}

void StyleBoxTexture::set_region_rect(const Rect2 &in_region_rect) {
	if (region_rect == in_region_rect) {
		return;
	}

	region_rect = in_region_rect;
	emit_changed();
}

Rect2 StyleBoxTexture::get_region_rect() const {
	return region_rect;
}

void StyleBoxTexture::set_draw_center(bool in_enabled) {
	draw_center = in_enabled;
	emit_changed();
}

bool StyleBoxTexture::is_draw_center_enabled() const {
	return draw_center;
}

void StyleBoxTexture::set_h_axis_stretch_mode(AxisStretchMode in_mode) {
	RETURN_IF_BAD_INDEX((int)in_mode, 3);
	axis_h = in_mode;
	emit_changed();
}

StyleBoxTexture::AxisStretchMode StyleBoxTexture::get_h_axis_stretch_mode() const {
	return axis_h;
}

void StyleBoxTexture::set_v_axis_stretch_mode(AxisStretchMode in_mode) {
	RETURN_IF_BAD_INDEX((int)in_mode, 3);
	axis_v = in_mode;
	emit_changed();
}

StyleBoxTexture::AxisStretchMode StyleBoxTexture::get_v_axis_stretch_mode() const {
	return axis_v;
}

void StyleBoxTexture::set_modulate(const Color &in_modulate) {
	if (modulate == in_modulate) {
		return;
	}
	modulate = in_modulate;
	emit_changed();
}

Color StyleBoxTexture::get_modulate() const {
	return modulate;
}

Rect2 StyleBoxTexture::get_draw_rect(const Rect2 &in_rect_arg) const {
	return in_rect_arg.grow_individual(expand_margin[SIDE_LEFT], expand_margin[SIDE_TOP], expand_margin[SIDE_RIGHT], expand_margin[SIDE_BOTTOM]);
}

void StyleBoxTexture::draw(RID in_canvas_item, const Rect2 &in_rect_arg) const {
	if (texture.is_null()) {
		return;
	}

	Rect2 rect = in_rect_arg;
	Rect2 src_rect = region_rect;

	texture->get_rect_region(rect, src_rect, rect, src_rect);

	rect.position.x -= expand_margin[SIDE_LEFT];
	rect.position.y -= expand_margin[SIDE_TOP];
	rect.size.x += expand_margin[SIDE_LEFT] + expand_margin[SIDE_RIGHT];
	rect.size.y += expand_margin[SIDE_TOP] + expand_margin[SIDE_BOTTOM];

	Vector2 start_offset = Vector2(texture_margin[SIDE_LEFT], texture_margin[SIDE_TOP]);
	Vector2 end_offset = Vector2(texture_margin[SIDE_RIGHT], texture_margin[SIDE_BOTTOM]);

	RenderingSystem::get_singleton()->canvas_item_add_nine_patch(in_canvas_item, rect, src_rect, texture->get_scaled_rid(), start_offset, end_offset, RenderingSystemEnums::NinePatchAxisMode(axis_h), RenderingSystemEnums::NinePatchAxisMode(axis_v), draw_center, modulate);
}

void StyleBoxTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &StyleBoxTexture::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &StyleBoxTexture::get_texture);

	ClassRegistry::bind_method(D_METHOD("set_texture_margin", "margin", "size"), &StyleBoxTexture::set_texture_margin);
	ClassRegistry::bind_method(D_METHOD("set_texture_margin_all", "size"), &StyleBoxTexture::set_texture_margin_all);
	ClassRegistry::bind_method(D_METHOD("get_texture_margin", "margin"), &StyleBoxTexture::get_texture_margin);

	ClassRegistry::bind_method(D_METHOD("set_expand_margin", "margin", "size"), &StyleBoxTexture::set_expand_margin);
	ClassRegistry::bind_method(D_METHOD("set_expand_margin_all", "size"), &StyleBoxTexture::set_expand_margin_all);
	ClassRegistry::bind_method(D_METHOD("get_expand_margin", "margin"), &StyleBoxTexture::get_expand_margin);

	ClassRegistry::bind_method(D_METHOD("set_region_rect", "region"), &StyleBoxTexture::set_region_rect);
	ClassRegistry::bind_method(D_METHOD("get_region_rect"), &StyleBoxTexture::get_region_rect);

	ClassRegistry::bind_method(D_METHOD("set_draw_center", "enable"), &StyleBoxTexture::set_draw_center);
	ClassRegistry::bind_method(D_METHOD("is_draw_center_enabled"), &StyleBoxTexture::is_draw_center_enabled);

	ClassRegistry::bind_method(D_METHOD("set_modulate", "color"), &StyleBoxTexture::set_modulate);
	ClassRegistry::bind_method(D_METHOD("get_modulate"), &StyleBoxTexture::get_modulate);

	ClassRegistry::bind_method(D_METHOD("set_h_axis_stretch_mode", "mode"), &StyleBoxTexture::set_h_axis_stretch_mode);
	ClassRegistry::bind_method(D_METHOD("get_h_axis_stretch_mode"), &StyleBoxTexture::get_h_axis_stretch_mode);

	ClassRegistry::bind_method(D_METHOD("set_v_axis_stretch_mode", "mode"), &StyleBoxTexture::set_v_axis_stretch_mode);
	ClassRegistry::bind_method(D_METHOD("get_v_axis_stretch_mode"), &StyleBoxTexture::get_v_axis_stretch_mode);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture");

	ADD_GROUP("Texture Margins", "texture_margin_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "texture_margin_left", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_texture_margin", "get_texture_margin", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "texture_margin_top", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_texture_margin", "get_texture_margin", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "texture_margin_right", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_texture_margin", "get_texture_margin", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "texture_margin_bottom", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_texture_margin", "get_texture_margin", SIDE_BOTTOM);

	ADD_GROUP("Expand Margins", "expand_margin_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_left", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_top", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_right", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "expand_margin_bottom", PROPERTY_HINT_RANGE, "0,2048,1,suffix:px"), "set_expand_margin", "get_expand_margin", SIDE_BOTTOM);

	ADD_GROUP("Axis Stretch", "axis_stretch_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "axis_stretch_horizontal", PROPERTY_HINT_ENUM, "Stretch,Tile,Tile Fit"), "set_h_axis_stretch_mode", "get_h_axis_stretch_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "axis_stretch_vertical", PROPERTY_HINT_ENUM, "Stretch,Tile,Tile Fit"), "set_v_axis_stretch_mode", "get_v_axis_stretch_mode");

	ADD_GROUP("Sub-Region", "region_");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "region_rect", PROPERTY_HINT_NONE, "suffix:px"), "set_region_rect", "get_region_rect");

	ADD_GROUP("Modulate", "modulate_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "modulate_color"), "set_modulate", "get_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_center"), "set_draw_center", "is_draw_center_enabled");

	BIND_ENUM_VALUE(AXIS_STRETCH_MODE_STRETCH);
	BIND_ENUM_VALUE(AXIS_STRETCH_MODE_TILE);
	BIND_ENUM_VALUE(AXIS_STRETCH_MODE_TILE_FIT);
}

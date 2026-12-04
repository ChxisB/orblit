/**************************************************************************/
/*  label_settings.cpp                                                    */

#include "label_settings.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void LabelSettings::_font_changed() {
	emit_changed();
}

void LabelSettings::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_line_spacing", "spacing"), &LabelSettings::set_line_spacing);
	ClassRegistry::bind_method(D_METHOD("get_line_spacing"), &LabelSettings::get_line_spacing);

	ClassRegistry::bind_method(D_METHOD("set_paragraph_spacing", "spacing"), &LabelSettings::set_paragraph_spacing);
	ClassRegistry::bind_method(D_METHOD("get_paragraph_spacing"), &LabelSettings::get_paragraph_spacing);

	ClassRegistry::bind_method(D_METHOD("set_font", "font"), &LabelSettings::set_font);
	ClassRegistry::bind_method(D_METHOD("get_font"), &LabelSettings::get_font);

	ClassRegistry::bind_method(D_METHOD("set_font_size", "size"), &LabelSettings::set_font_size);
	ClassRegistry::bind_method(D_METHOD("get_font_size"), &LabelSettings::get_font_size);

	ClassRegistry::bind_method(D_METHOD("set_font_color", "color"), &LabelSettings::set_font_color);
	ClassRegistry::bind_method(D_METHOD("get_font_color"), &LabelSettings::get_font_color);

	ClassRegistry::bind_method(D_METHOD("set_outline_size", "size"), &LabelSettings::set_outline_size);
	ClassRegistry::bind_method(D_METHOD("get_outline_size"), &LabelSettings::get_outline_size);

	ClassRegistry::bind_method(D_METHOD("set_outline_color", "color"), &LabelSettings::set_outline_color);
	ClassRegistry::bind_method(D_METHOD("get_outline_color"), &LabelSettings::get_outline_color);

	ClassRegistry::bind_method(D_METHOD("set_shadow_size", "size"), &LabelSettings::set_shadow_size);
	ClassRegistry::bind_method(D_METHOD("get_shadow_size"), &LabelSettings::get_shadow_size);

	ClassRegistry::bind_method(D_METHOD("set_shadow_color", "color"), &LabelSettings::set_shadow_color);
	ClassRegistry::bind_method(D_METHOD("get_shadow_color"), &LabelSettings::get_shadow_color);

	ClassRegistry::bind_method(D_METHOD("set_shadow_offset", "offset"), &LabelSettings::set_shadow_offset);
	ClassRegistry::bind_method(D_METHOD("get_shadow_offset"), &LabelSettings::get_shadow_offset);

	// Stacked outlines
	ClassRegistry::bind_method(D_METHOD("get_stacked_outline_count"), &LabelSettings::get_stacked_outline_count);
	ClassRegistry::bind_method(D_METHOD("set_stacked_outline_count", "count"), &LabelSettings::set_stacked_outline_count);
	ClassRegistry::bind_method(D_METHOD("add_stacked_outline", "index"), &LabelSettings::add_stacked_outline, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_stacked_outline", "from_index", "to_position"), &LabelSettings::move_stacked_outline);
	ClassRegistry::bind_method(D_METHOD("remove_stacked_outline", "index"), &LabelSettings::remove_stacked_outline);
	ClassRegistry::bind_method(D_METHOD("set_stacked_outline_size", "index", "size"), &LabelSettings::set_stacked_outline_size);
	ClassRegistry::bind_method(D_METHOD("get_stacked_outline_size", "index"), &LabelSettings::get_stacked_outline_size);
	ClassRegistry::bind_method(D_METHOD("set_stacked_outline_color", "index", "color"), &LabelSettings::set_stacked_outline_color);
	ClassRegistry::bind_method(D_METHOD("get_stacked_outline_color", "index"), &LabelSettings::get_stacked_outline_color);

	// Stacked shadows
	ClassRegistry::bind_method(D_METHOD("get_stacked_shadow_count"), &LabelSettings::get_stacked_shadow_count);
	ClassRegistry::bind_method(D_METHOD("set_stacked_shadow_count", "count"), &LabelSettings::set_stacked_shadow_count);
	ClassRegistry::bind_method(D_METHOD("add_stacked_shadow", "index"), &LabelSettings::add_stacked_shadow, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_stacked_shadow", "from_index", "to_position"), &LabelSettings::move_stacked_shadow);
	ClassRegistry::bind_method(D_METHOD("remove_stacked_shadow", "index"), &LabelSettings::remove_stacked_shadow);
	ClassRegistry::bind_method(D_METHOD("set_stacked_shadow_offset", "index", "offset"), &LabelSettings::set_stacked_shadow_offset);
	ClassRegistry::bind_method(D_METHOD("get_stacked_shadow_offset", "index"), &LabelSettings::get_stacked_shadow_offset);
	ClassRegistry::bind_method(D_METHOD("set_stacked_shadow_color", "index", "color"), &LabelSettings::set_stacked_shadow_color);
	ClassRegistry::bind_method(D_METHOD("get_stacked_shadow_color", "index"), &LabelSettings::get_stacked_shadow_color);
	ClassRegistry::bind_method(D_METHOD("set_stacked_shadow_outline_size", "index", "size"), &LabelSettings::set_stacked_shadow_outline_size);
	ClassRegistry::bind_method(D_METHOD("get_stacked_shadow_outline_size", "index"), &LabelSettings::get_stacked_shadow_outline_size);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "line_spacing", PROPERTY_HINT_NONE, "suffix:px"), "set_line_spacing", "get_line_spacing");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "paragraph_spacing", PROPERTY_HINT_NONE, "suffix:px"), "set_paragraph_spacing", "get_paragraph_spacing");

	ADD_GROUP("Font", "font_");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "font", PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name()), "set_font", "get_font");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_size", PROPERTY_HINT_RANGE, "1,1024,1,or_greater,suffix:px"), "set_font_size", "get_font_size");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "font_color"), "set_font_color", "get_font_color");

	ADD_GROUP("Outline", "outline_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "outline_size", PROPERTY_HINT_RANGE, "0,127,1,or_greater,suffix:px"), "set_outline_size", "get_outline_size");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "outline_color"), "set_outline_color", "get_outline_color");

	ADD_GROUP("Shadow", "shadow_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_size", PROPERTY_HINT_RANGE, "0,127,1,or_greater,suffix:px"), "set_shadow_size", "get_shadow_size");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shadow_color"), "set_shadow_color", "get_shadow_color");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "shadow_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_shadow_offset", "get_shadow_offset");

	ADD_GROUP("Stacked Effects", "");
	ADD_ARRAY_COUNT("Stacked Outlines", "stacked_outline_count", "set_stacked_outline_count", "get_stacked_outline_count", "stacked_outline_");
	ADD_ARRAY_COUNT("Stacked Shadows", "stacked_shadow_count", "set_stacked_shadow_count", "get_stacked_shadow_count", "stacked_shadow_");

	constexpr StackedOutlineData stacked_outline_defaults;

	stacked_outline_base_property_helper.set_prefix("stacked_outline_");
	stacked_outline_base_property_helper.set_array_length_getter(&LabelSettings::get_stacked_outline_count);
	stacked_outline_base_property_helper.register_property(PropertyInfo(Variant::INT, "size", PROPERTY_HINT_NONE, "0,127,1,or_greater,suffix:px"), stacked_outline_defaults.size, &LabelSettings::set_stacked_outline_size, &LabelSettings::get_stacked_outline_size);
	stacked_outline_base_property_helper.register_property(PropertyInfo(Variant::COLOR, "color"), stacked_outline_defaults.color, &LabelSettings::set_stacked_outline_color, &LabelSettings::get_stacked_outline_color);
	PropertyListHelper::register_base_helper(get_static_class_name(), &stacked_outline_base_property_helper);

	constexpr StackedShadowData stacked_shadow_defaults;

	stacked_shadow_base_property_helper.set_prefix("stacked_shadow_");
	stacked_shadow_base_property_helper.set_array_length_getter(&LabelSettings::get_stacked_shadow_count);
	stacked_shadow_base_property_helper.register_property(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), stacked_shadow_defaults.offset, &LabelSettings::set_stacked_shadow_offset, &LabelSettings::get_stacked_shadow_offset);
	stacked_shadow_base_property_helper.register_property(PropertyInfo(Variant::COLOR, "color"), stacked_shadow_defaults.color, &LabelSettings::set_stacked_shadow_color, &LabelSettings::get_stacked_shadow_color);
	stacked_shadow_base_property_helper.register_property(PropertyInfo(Variant::INT, "outline_size", PROPERTY_HINT_NONE, "0,127,1,or_greater,suffix:px"), stacked_shadow_defaults.outline_size, &LabelSettings::set_stacked_shadow_outline_size, &LabelSettings::get_stacked_shadow_outline_size);
	PropertyListHelper::register_base_helper(get_static_class_name(), &stacked_shadow_base_property_helper);
}

void LabelSettings::set_line_spacing(real_t in_spacing) {
	if (line_spacing != in_spacing) {
		line_spacing = in_spacing;
		emit_changed();
	}
}

real_t LabelSettings::get_line_spacing() const {
	return line_spacing;
}

void LabelSettings::set_paragraph_spacing(real_t in_spacing) {
	if (paragraph_spacing != in_spacing) {
		paragraph_spacing = in_spacing;
		emit_changed();
	}
}

real_t LabelSettings::get_paragraph_spacing() const {
	return paragraph_spacing;
}

void LabelSettings::set_font(const Ref<Font> &in_font) {
	if (font != in_font) {
		if (font.is_valid()) {
			font->disconnect_changed(member_callable(this, &LabelSettings::_font_changed));
		}
		font = in_font;
		if (font.is_valid()) {
			font->connect_changed(member_callable(this, &LabelSettings::_font_changed), CONNECT_REFERENCE_COUNTED);
		}
		emit_changed();
	}
}

Ref<Font> LabelSettings::get_font() const {
	return font;
}

void LabelSettings::set_font_size(int in_size_arg) {
	if (font_size != in_size_arg) {
		font_size = in_size_arg;
		emit_changed();
	}
}

int LabelSettings::get_font_size() const {
	return font_size;
}

void LabelSettings::set_font_color(const Color &in_color) {
	if (font_color != in_color) {
		font_color = in_color;
		emit_changed();
	}
}

Color LabelSettings::get_font_color() const {
	return font_color;
}

void LabelSettings::set_outline_size(int in_size_arg) {
	if (outline_size != in_size_arg) {
		outline_size = in_size_arg;
		emit_changed();
	}
}

int LabelSettings::get_outline_size() const {
	return outline_size;
}

void LabelSettings::set_outline_color(const Color &in_color) {
	if (outline_color != in_color) {
		outline_color = in_color;
		emit_changed();
	}
}

Color LabelSettings::get_outline_color() const {
	return outline_color;
}

void LabelSettings::set_shadow_size(int in_size_arg) {
	if (shadow_size != in_size_arg) {
		shadow_size = in_size_arg;
		emit_changed();
	}
}

int LabelSettings::get_shadow_size() const {
	return shadow_size;
}

void LabelSettings::set_shadow_color(const Color &in_color) {
	if (shadow_color != in_color) {
		shadow_color = in_color;
		emit_changed();
	}
}

Color LabelSettings::get_shadow_color() const {
	return shadow_color;
}

void LabelSettings::set_shadow_offset(const Vector2 &in_offset_arg) {
	if (shadow_offset != in_offset_arg) {
		shadow_offset = in_offset_arg;
		emit_changed();
	}
}

Vector2 LabelSettings::get_shadow_offset() const {
	return shadow_offset;
}

Vector<LabelSettings::StackedOutlineData> LabelSettings::get_stacked_outline_data() const {
	return stacked_outline_data;
}

int LabelSettings::get_stacked_outline_count() const {
	return stacked_outline_data.size();
}

void LabelSettings::set_stacked_outline_count(int in_count) {
	RETURN_IF(in_count < 0);
	if (stacked_outline_data.size() != in_count) {
		stacked_outline_data.resize(in_count);
		notify_property_list_changed();
		emit_changed();
	}
}

void LabelSettings::add_stacked_outline(int in_index) {
	if (in_index < 0) {
		in_index = stacked_outline_data.size();
	}
	RETURN_IF_BAD_INDEX(in_index, stacked_outline_data.size() + 1);
	stacked_outline_data.insert(in_index, StackedOutlineData());
	notify_property_list_changed();
	emit_changed();
}

void LabelSettings::move_stacked_outline(int in_from_index, int in_to_position) {
	RETURN_IF_BAD_INDEX(in_from_index, stacked_outline_data.size());
	RETURN_IF_BAD_INDEX(in_to_position, stacked_outline_data.size() + 1);
	stacked_outline_data.insert(in_to_position, stacked_outline_data[in_from_index]);
	stacked_outline_data.remove_at(in_to_position < in_from_index ? in_from_index + 1 : in_from_index);
	notify_property_list_changed();
	emit_changed();
}

void LabelSettings::remove_stacked_outline(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, stacked_outline_data.size());
	stacked_outline_data.remove_at(in_index);
	notify_property_list_changed();
	emit_changed();
}

void LabelSettings::set_stacked_outline_size(int in_index, int in_size_arg) {
	RETURN_IF_BAD_INDEX(in_index, stacked_outline_data.size());
	if (stacked_outline_data[in_index].size != in_size_arg) {
		stacked_outline_data.write[in_index].size = in_size_arg;
		emit_changed();
	}
}

int LabelSettings::get_stacked_outline_size(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, stacked_outline_data.size(), 0);
	return stacked_outline_data[in_index].size;
}

void LabelSettings::set_stacked_outline_color(int in_index, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_index, stacked_outline_data.size());
	if (stacked_outline_data[in_index].color != in_color) {
		stacked_outline_data.write[in_index].color = in_color;
		emit_changed();
	}
}

Color LabelSettings::get_stacked_outline_color(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, stacked_outline_data.size(), Color());
	return stacked_outline_data[in_index].color;
}

Vector<LabelSettings::StackedShadowData> LabelSettings::get_stacked_shadow_data() const {
	return stacked_shadow_data;
}

int LabelSettings::get_stacked_shadow_count() const {
	return stacked_shadow_data.size();
}

void LabelSettings::set_stacked_shadow_count(int in_count) {
	RETURN_IF(in_count < 0);
	if (stacked_shadow_data.size() != in_count) {
		stacked_shadow_data.resize(in_count);
		notify_property_list_changed();
		emit_changed();
	}
}

void LabelSettings::add_stacked_shadow(int in_index) {
	if (in_index < 0) {
		in_index = stacked_shadow_data.size();
	}
	RETURN_IF_BAD_INDEX(in_index, stacked_shadow_data.size() + 1);
	stacked_shadow_data.insert(in_index, StackedShadowData());
	notify_property_list_changed();
	emit_changed();
}

void LabelSettings::move_stacked_shadow(int in_from_index, int in_to_position) {
	RETURN_IF_BAD_INDEX(in_from_index, stacked_shadow_data.size());
	RETURN_IF_BAD_INDEX(in_to_position, stacked_shadow_data.size() + 1);
	stacked_shadow_data.insert(in_to_position, stacked_shadow_data[in_from_index]);
	stacked_shadow_data.remove_at(in_to_position < in_from_index ? in_from_index + 1 : in_from_index);
	notify_property_list_changed();
	emit_changed();
}

void LabelSettings::remove_stacked_shadow(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, stacked_shadow_data.size());
	stacked_shadow_data.remove_at(in_index);
	notify_property_list_changed();
	emit_changed();
}

void LabelSettings::set_stacked_shadow_offset(int in_index, const Vector2 &in_offset_arg) {
	RETURN_IF_BAD_INDEX(in_index, stacked_shadow_data.size());
	if (stacked_shadow_data[in_index].offset != in_offset_arg) {
		stacked_shadow_data.write[in_index].offset = in_offset_arg;
		emit_changed();
	}
}

Vector2 LabelSettings::get_stacked_shadow_offset(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, stacked_shadow_data.size(), Vector2());
	return stacked_shadow_data[in_index].offset;
}

void LabelSettings::set_stacked_shadow_color(int in_index, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_index, stacked_shadow_data.size());
	if (stacked_shadow_data[in_index].color != in_color) {
		stacked_shadow_data.write[in_index].color = in_color;
		emit_changed();
	}
}

Color LabelSettings::get_stacked_shadow_color(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, stacked_shadow_data.size(), Color());
	return stacked_shadow_data[in_index].color;
}

void LabelSettings::set_stacked_shadow_outline_size(int in_index, int in_size_arg) {
	RETURN_IF_BAD_INDEX(in_index, stacked_shadow_data.size());
	if (stacked_shadow_data[in_index].outline_size != in_size_arg) {
		stacked_shadow_data.write[in_index].outline_size = in_size_arg;
		emit_changed();
	}
}

int LabelSettings::get_stacked_shadow_outline_size(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, stacked_shadow_data.size(), 0);
	return stacked_shadow_data[in_index].outline_size;
}

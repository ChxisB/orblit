/**************************************************************************/
/*  label_settings.h                                                      */

#pragma once

#include "core/io/resource.h"
#include "scene/property_list_helper.h"
#include "scene/resources/font.h"

/*************************************************************************/

class LabelSettings : public Resource {
	ORBLIT_CLASS(LabelSettings, Resource);

public:
	struct StackedOutlineData {
		int32_t size = 0;
		Color color;
	};
	struct StackedShadowData {
		Vector2 offset = Vector2(1, 1);
		Color color;
		int32_t outline_size = 0;
	};

private:
	real_t line_spacing = 3;
	real_t paragraph_spacing = 0;

	Ref<Font> font;
	int font_size = Font::DEFAULT_FONT_SIZE;
	Color font_color = Color(1, 1, 1);

	int outline_size = 0;
	Color outline_color = Color(1, 1, 1);

	int shadow_size = 1;
	Color shadow_color = Color(0, 0, 0, 0);
	Vector2 shadow_offset = Vector2(1, 1);

	Vector<StackedOutlineData> stacked_outline_data;
	Vector<StackedShadowData> stacked_shadow_data;

	static inline PropertyListHelper stacked_outline_base_property_helper;
	static inline PropertyListHelper stacked_shadow_base_property_helper;
	PropertyListHelper stacked_outline_property_helper;
	PropertyListHelper stacked_shadow_property_helper;

	void _font_changed();

protected:
	static void register_members();
	bool _set(const StringName &in_name_arg, const Variant &in_value) {
		return stacked_outline_property_helper.property_set_value(in_name_arg, in_value) || stacked_shadow_property_helper.property_set_value(in_name_arg, in_value);
	}
	bool _get(const StringName &in_name_arg, Variant &out_ret) const {
		return stacked_outline_property_helper.property_get_value(in_name_arg, out_ret) || stacked_shadow_property_helper.property_get_value(in_name_arg, out_ret);
	}
	void _get_property_list(List<PropertyInfo> *in_list_arg) const {
		stacked_outline_property_helper.get_property_list(in_list_arg);
		stacked_shadow_property_helper.get_property_list(in_list_arg);
	}
	bool _property_can_revert(const StringName &in_name_arg) const {
		return stacked_outline_property_helper.property_can_revert(in_name_arg) || stacked_shadow_property_helper.property_can_revert(in_name_arg);
	}
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
		return stacked_outline_property_helper.property_get_revert(in_name_arg, out_property) || stacked_shadow_property_helper.property_get_revert(in_name_arg, out_property);
	}

public:
	void set_line_spacing(real_t in_spacing);
	real_t get_line_spacing() const;

	void set_paragraph_spacing(real_t in_spacing);
	real_t get_paragraph_spacing() const;

	void set_font(const Ref<Font> &in_font);
	Ref<Font> get_font() const;

	void set_font_size(int in_size_arg);
	int get_font_size() const;

	void set_font_color(const Color &in_color);
	Color get_font_color() const;

	void set_outline_size(int in_size_arg);
	int get_outline_size() const;

	void set_outline_color(const Color &in_color);
	Color get_outline_color() const;

	void set_shadow_size(int in_size_arg);
	int get_shadow_size() const;

	void set_shadow_color(const Color &in_color);
	Color get_shadow_color() const;

	void set_shadow_offset(const Vector2 &in_offset_arg);
	Vector2 get_shadow_offset() const;

	Vector<StackedOutlineData> get_stacked_outline_data() const;
	int get_stacked_outline_count() const;
	void set_stacked_outline_count(int in_count);
	void add_stacked_outline(int in_index = -1);
	void move_stacked_outline(int in_from_index, int in_to_position);
	void remove_stacked_outline(int in_index);
	void set_stacked_outline_size(int in_index, int in_size_arg);
	int get_stacked_outline_size(int in_index) const;
	void set_stacked_outline_color(int in_index, const Color &in_color);
	Color get_stacked_outline_color(int in_index) const;

	Vector<StackedShadowData> get_stacked_shadow_data() const;
	int get_stacked_shadow_count() const;
	void set_stacked_shadow_count(int in_count);
	void add_stacked_shadow(int in_index = -1);
	void move_stacked_shadow(int in_from_index, int in_to_position);
	void remove_stacked_shadow(int in_index);
	void set_stacked_shadow_offset(int in_index, const Vector2 &in_offset_arg);
	Vector2 get_stacked_shadow_offset(int in_index) const;
	void set_stacked_shadow_color(int in_index, const Color &in_color);
	Color get_stacked_shadow_color(int in_index) const;
	void set_stacked_shadow_outline_size(int in_index, int in_size_arg);
	int get_stacked_shadow_outline_size(int in_index) const;

	LabelSettings() {
		stacked_outline_property_helper.setup_for_instance(stacked_outline_base_property_helper, this);
		stacked_shadow_property_helper.setup_for_instance(stacked_shadow_base_property_helper, this);
	}
};

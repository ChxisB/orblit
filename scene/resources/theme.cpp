/**************************************************************************/
/*  theme.cpp                                                             */

#include "theme.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"

// Dynamic properties.
bool Theme::_set(const StringName &in_name_arg, const Variant &in_value) {
	String sname = in_name_arg;

	if (sname.contains_char('/')) {
		String type = sname.get_slicec('/', 1);
		String theme_type = sname.get_slicec('/', 0);
		String prop_name = sname.get_slicec('/', 2);

		if (type == "icons") {
			set_icon(prop_name, theme_type, in_value);
		} else if (type == "styles") {
			set_stylebox(prop_name, theme_type, in_value);
		} else if (type == "fonts") {
			set_font(prop_name, theme_type, in_value);
		} else if (type == "font_sizes") {
			set_font_size(prop_name, theme_type, in_value);
		} else if (type == "colors") {
			set_color(prop_name, theme_type, in_value);
		} else if (type == "constants") {
			set_constant(prop_name, theme_type, in_value);
		} else if (type == "sounds") {
			set_sound(prop_name, theme_type, in_value);
		} else if (type == "base_type") {
			set_type_variation(theme_type, in_value);
		} else {
			return false;
		}

		return true;
	}

	return false;
}

bool Theme::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String sname = in_name_arg;

	if (sname.contains_char('/')) {
		String type = sname.get_slicec('/', 1);
		String theme_type = sname.get_slicec('/', 0);
		String prop_name = sname.get_slicec('/', 2);

		if (type == "icons") {
			if (!has_icon(prop_name, theme_type)) {
				out_ret = Ref<Texture2D>();
			} else {
				out_ret = get_icon(prop_name, theme_type);
			}
		} else if (type == "styles") {
			if (!has_stylebox(prop_name, theme_type)) {
				out_ret = Ref<StyleBox>();
			} else {
				out_ret = get_stylebox(prop_name, theme_type);
			}
		} else if (type == "fonts") {
			if (!has_font(prop_name, theme_type)) {
				out_ret = Ref<Font>();
			} else {
				out_ret = get_font(prop_name, theme_type);
			}
		} else if (type == "font_sizes") {
			out_ret = get_font_size(prop_name, theme_type);
		} else if (type == "colors") {
			out_ret = get_color(prop_name, theme_type);
		} else if (type == "constants") {
			out_ret = get_constant(prop_name, theme_type);
		} else if (type == "sounds") {
			if (!has_sound(prop_name, theme_type)) {
				out_ret = Ref<AudioStream>();
			} else {
				out_ret = get_sound(prop_name, theme_type);
			}
		} else if (type == "base_type") {
			out_ret = get_type_variation_base(theme_type);
		} else {
			return false;
		}

		return true;
	}

	return false;
}

void Theme::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	List<PropertyInfo> list;

	// Type variations.
	for (const KeyValue<StringName, StringName> &E : variation_map) {
		list.push_back(PropertyInfo(Variant::STRING_NAME, String() + E.key + "/base_type"));
	}

	// Icons.
	for (const KeyValue<StringName, ThemeIconMap> &E : icon_map) {
		for (const KeyValue<StringName, Ref<Texture2D>> &F : E.value) {
			list.push_back(PropertyInfo(Variant::OBJECT, String() + E.key + "/icons/" + F.key, PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_STORE_IF_NULL));
		}
	}

	// Styles.
	for (const KeyValue<StringName, ThemeStyleMap> &E : style_map) {
		for (const KeyValue<StringName, Ref<StyleBox>> &F : E.value) {
			list.push_back(PropertyInfo(Variant::OBJECT, String() + E.key + "/styles/" + F.key, PROPERTY_HINT_RESOURCE_TYPE, StyleBox::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_STORE_IF_NULL));
		}
	}

	// Fonts.
	for (const KeyValue<StringName, ThemeFontMap> &E : font_map) {
		for (const KeyValue<StringName, Ref<Font>> &F : E.value) {
			list.push_back(PropertyInfo(Variant::OBJECT, String() + E.key + "/fonts/" + F.key, PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_STORE_IF_NULL));
		}
	}

	// Font sizes.
	for (const KeyValue<StringName, ThemeFontSizeMap> &E : font_size_map) {
		for (const KeyValue<StringName, int> &F : E.value) {
			list.push_back(PropertyInfo(Variant::INT, String() + E.key + "/font_sizes/" + F.key, PROPERTY_HINT_RANGE, "0,256,1,or_greater,suffix:px"));
		}
	}

	// Colors.
	for (const KeyValue<StringName, ThemeColorMap> &E : color_map) {
		for (const KeyValue<StringName, Color> &F : E.value) {
			list.push_back(PropertyInfo(Variant::COLOR, String() + E.key + "/colors/" + F.key));
		}
	}

	// Constants.
	for (const KeyValue<StringName, ThemeConstantMap> &E : constant_map) {
		for (const KeyValue<StringName, int> &F : E.value) {
			list.push_back(PropertyInfo(Variant::INT, String() + E.key + "/constants/" + F.key));
		}
	}

	// Sounds.
	for (const KeyValue<StringName, ThemeSoundMap> &E : sound_map) {
		for (const KeyValue<StringName, Ref<AudioStream>> &F : E.value) {
			list.push_back(PropertyInfo(Variant::OBJECT, String() + E.key + "/sounds/" + F.key, PROPERTY_HINT_RESOURCE_TYPE, AudioStream::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_STORE_IF_NULL));
		}
	}

	// Sort and store properties.
	list.sort();
	String prev_type;
	for (const PropertyInfo &E : list) {
		// Add groups for types so that their names are left unchanged in the inspector.
		String current_type = E.name.get_slicec('/', 0);
		if (prev_type != current_type) {
			in_list_arg->push_back(PropertyInfo(Variant::NIL, current_type, PROPERTY_HINT_NONE, current_type + "/", PROPERTY_USAGE_GROUP));
			prev_type = current_type;
		}

		in_list_arg->push_back(E);
	}
}

// Static helpers.
bool Theme::is_valid_type_name(const String &in_name_arg) {
	int len = in_name_arg.length();
	const char32_t *str = in_name_arg.ptr();
	for (int i = 0; i < len; i++) {
		if (!is_ascii_identifier_char(str[i])) {
			return false;
		}
	}
	return true;
}

bool Theme::is_valid_item_name(const String &in_name_arg) {
	if (in_name_arg.is_empty()) {
		return false;
	}
	int len = in_name_arg.length();
	const char32_t *str = in_name_arg.ptr();
	for (int i = 0; i < len; i++) {
		if (!is_ascii_identifier_char(str[i])) {
			return false;
		}
	}
	return true;
}

String Theme::validate_type_name(const String &in_name_arg) {
	String type_name = in_name_arg.strip_edges();
	int len = type_name.length();
	char32_t *buffer = type_name.ptrw();
	for (int i = 0; i < len; i++) {
		if (!is_ascii_identifier_char(buffer[i])) {
			buffer[i] = '_';
		}
	}
	return type_name;
}

// Fallback values for theme item types, configurable per theme.
void Theme::set_default_base_scale(float in_base_scale) {
	if (default_base_scale == in_base_scale) {
		return;
	}

	default_base_scale = in_base_scale;

	_emit_theme_changed();
}

float Theme::get_default_base_scale() const {
	return default_base_scale;
}

bool Theme::has_default_base_scale() const {
	return default_base_scale > 0.0;
}

void Theme::set_default_font(const Ref<Font> &in_default_font) {
	if (default_font == in_default_font) {
		return;
	}

	if (default_font.is_valid()) {
		default_font->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	default_font = in_default_font;

	if (default_font.is_valid()) {
		default_font->connect_changed(member_callable(this, &Theme::_emit_theme_changed).bind(false), CONNECT_REFERENCE_COUNTED);
	}

	_emit_theme_changed();
}

Ref<Font> Theme::get_default_font() const {
	return default_font;
}

bool Theme::has_default_font() const {
	return default_font.is_valid();
}

void Theme::set_default_font_size(int in_font_size) {
	if (default_font_size == in_font_size) {
		return;
	}

	default_font_size = in_font_size;

	_emit_theme_changed();
}

int Theme::get_default_font_size() const {
	return default_font_size;
}

bool Theme::has_default_font_size() const {
	return default_font_size > 0;
}

// Icons.
void Theme::set_icon(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<Texture2D> &in_icon) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = false;
	if (icon_map[in_theme_type].has(in_name_arg) && icon_map[in_theme_type][in_name_arg].is_valid()) {
		existing = true;
		icon_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	icon_map[in_theme_type][in_name_arg] = in_icon;

	if (in_icon.is_valid()) {
		icon_map[in_theme_type][in_name_arg]->connect_changed(member_callable(this, &Theme::_emit_theme_changed).bind(false), CONNECT_REFERENCE_COUNTED);
	}

	_emit_theme_changed(!existing);
}

Ref<Texture2D> Theme::get_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (icon_map.has(in_theme_type) && icon_map[in_theme_type].has(in_name_arg) && icon_map[in_theme_type][in_name_arg].is_valid()) {
		return icon_map[in_theme_type][in_name_arg];
	} else {
		return ThemeDB::get_singleton()->get_fallback_icon();
	}
}

bool Theme::has_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (icon_map.has(in_theme_type) && icon_map[in_theme_type].has(in_name_arg) && icon_map[in_theme_type][in_name_arg].is_valid());
}

bool Theme::has_icon_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (icon_map.has(in_theme_type) && icon_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_icon(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!icon_map.has(in_theme_type), "Cannot rename the icon '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(icon_map[in_theme_type].has(in_name_arg), "Cannot rename the icon '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!icon_map[in_theme_type].has(in_old_name), "Cannot rename the icon '" + String(in_old_name) + "' because it does not exist.");

	icon_map[in_theme_type][in_name_arg] = icon_map[in_theme_type][in_old_name];
	icon_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_icon(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!icon_map.has(in_theme_type), "Cannot clear the icon '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!icon_map[in_theme_type].has(in_name_arg), "Cannot clear the icon '" + String(in_name_arg) + "' because it does not exist.");

	if (icon_map[in_theme_type][in_name_arg].is_valid()) {
		icon_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	icon_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_icon_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!icon_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, Ref<Texture2D>> &E : icon_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_icon_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (icon_map.has(in_theme_type)) {
		return;
	}
	icon_map[in_theme_type] = ThemeIconMap();
}

void Theme::remove_icon_type(const StringName &in_theme_type) {
	if (!icon_map.has(in_theme_type)) {
		return;
	}

	_freeze_change_propagation();

	for (const KeyValue<StringName, Ref<Texture2D>> &E : icon_map[in_theme_type]) {
		Ref<Texture2D> icon = E.value;
		if (icon.is_valid()) {
			icon->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
		}
	}

	icon_map.erase(in_theme_type);

	_unfreeze_and_propagate_changes();
}

void Theme::rename_icon_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!icon_map.has(in_old_theme_type) || icon_map.has(in_theme_type)) {
		return;
	}

	icon_map[in_theme_type] = icon_map[in_old_theme_type];
	icon_map.erase(in_old_theme_type);
}

void Theme::get_icon_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeIconMap> &E : icon_map) {
		in_list_arg->push_back(E.key);
	}
}

// Styleboxes.
void Theme::set_stylebox(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<StyleBox> &in_style) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = false;
	if (style_map[in_theme_type].has(in_name_arg) && style_map[in_theme_type][in_name_arg].is_valid()) {
		existing = true;
		style_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	style_map[in_theme_type][in_name_arg] = in_style;

	if (in_style.is_valid()) {
		style_map[in_theme_type][in_name_arg]->connect_changed(member_callable(this, &Theme::_emit_theme_changed).bind(false), CONNECT_REFERENCE_COUNTED);
	}

	_emit_theme_changed(!existing);
}

Ref<StyleBox> Theme::get_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (style_map.has(in_theme_type) && style_map[in_theme_type].has(in_name_arg) && style_map[in_theme_type][in_name_arg].is_valid()) {
		return style_map[in_theme_type][in_name_arg];
	} else {
		return ThemeDB::get_singleton()->get_fallback_stylebox();
	}
}

bool Theme::has_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (style_map.has(in_theme_type) && style_map[in_theme_type].has(in_name_arg) && style_map[in_theme_type][in_name_arg].is_valid());
}

bool Theme::has_stylebox_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (style_map.has(in_theme_type) && style_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_stylebox(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!style_map.has(in_theme_type), "Cannot rename the stylebox '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(style_map[in_theme_type].has(in_name_arg), "Cannot rename the stylebox '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!style_map[in_theme_type].has(in_old_name), "Cannot rename the stylebox '" + String(in_old_name) + "' because it does not exist.");

	style_map[in_theme_type][in_name_arg] = style_map[in_theme_type][in_old_name];
	style_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!style_map.has(in_theme_type), "Cannot clear the stylebox '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!style_map[in_theme_type].has(in_name_arg), "Cannot clear the stylebox '" + String(in_name_arg) + "' because it does not exist.");

	if (style_map[in_theme_type][in_name_arg].is_valid()) {
		style_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	style_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_stylebox_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!style_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, Ref<StyleBox>> &E : style_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_stylebox_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (style_map.has(in_theme_type)) {
		return;
	}
	style_map[in_theme_type] = ThemeStyleMap();
}

void Theme::remove_stylebox_type(const StringName &in_theme_type) {
	if (!style_map.has(in_theme_type)) {
		return;
	}

	_freeze_change_propagation();

	for (const KeyValue<StringName, Ref<StyleBox>> &E : style_map[in_theme_type]) {
		Ref<StyleBox> style = E.value;
		if (style.is_valid()) {
			style->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
		}
	}

	style_map.erase(in_theme_type);

	_unfreeze_and_propagate_changes();
}

void Theme::rename_stylebox_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!style_map.has(in_old_theme_type) || style_map.has(in_theme_type)) {
		return;
	}

	style_map[in_theme_type] = style_map[in_old_theme_type];
	style_map.erase(in_old_theme_type);
}

void Theme::get_stylebox_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeStyleMap> &E : style_map) {
		in_list_arg->push_back(E.key);
	}
}

// Fonts.
void Theme::set_font(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<Font> &in_font) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = false;
	if (font_map[in_theme_type][in_name_arg].is_valid()) {
		existing = true;
		font_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	font_map[in_theme_type][in_name_arg] = in_font;

	if (in_font.is_valid()) {
		font_map[in_theme_type][in_name_arg]->connect_changed(member_callable(this, &Theme::_emit_theme_changed).bind(false), CONNECT_REFERENCE_COUNTED);
	}

	_emit_theme_changed(!existing);
}

Ref<Font> Theme::get_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (font_map.has(in_theme_type) && font_map[in_theme_type].has(in_name_arg) && font_map[in_theme_type][in_name_arg].is_valid()) {
		return font_map[in_theme_type][in_name_arg];
	} else if (has_default_font()) {
		return default_font;
	} else {
		return ThemeDB::get_singleton()->get_fallback_font();
	}
}

bool Theme::has_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return ((font_map.has(in_theme_type) && font_map[in_theme_type].has(in_name_arg) && font_map[in_theme_type][in_name_arg].is_valid()) || has_default_font());
}

bool Theme::has_font_no_default(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (font_map.has(in_theme_type) && font_map[in_theme_type].has(in_name_arg) && font_map[in_theme_type][in_name_arg].is_valid());
}

bool Theme::has_font_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (font_map.has(in_theme_type) && font_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_font(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!font_map.has(in_theme_type), "Cannot rename the font '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(font_map[in_theme_type].has(in_name_arg), "Cannot rename the font '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!font_map[in_theme_type].has(in_old_name), "Cannot rename the font '" + String(in_old_name) + "' because it does not exist.");

	font_map[in_theme_type][in_name_arg] = font_map[in_theme_type][in_old_name];
	font_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_font(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!font_map.has(in_theme_type), "Cannot clear the font '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!font_map[in_theme_type].has(in_name_arg), "Cannot clear the font '" + String(in_name_arg) + "' because it does not exist.");

	if (font_map[in_theme_type][in_name_arg].is_valid()) {
		font_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	font_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_font_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!font_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, Ref<Font>> &E : font_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_font_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (font_map.has(in_theme_type)) {
		return;
	}
	font_map[in_theme_type] = ThemeFontMap();
}

void Theme::remove_font_type(const StringName &in_theme_type) {
	if (!font_map.has(in_theme_type)) {
		return;
	}

	_freeze_change_propagation();

	for (const KeyValue<StringName, Ref<Font>> &E : font_map[in_theme_type]) {
		Ref<Font> font = E.value;
		if (font.is_valid()) {
			font->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
		}
	}

	font_map.erase(in_theme_type);

	_unfreeze_and_propagate_changes();
}

void Theme::rename_font_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!font_map.has(in_old_theme_type) || font_map.has(in_theme_type)) {
		return;
	}

	font_map[in_theme_type] = font_map[in_old_theme_type];
	font_map.erase(in_old_theme_type);
}

void Theme::get_font_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeFontMap> &E : font_map) {
		in_list_arg->push_back(E.key);
	}
}

// Font sizes.
void Theme::set_font_size(const StringName &in_name_arg, const StringName &in_theme_type, int in_font_size) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = has_font_size_nocheck(in_name_arg, in_theme_type);
	font_size_map[in_theme_type][in_name_arg] = in_font_size;

	_emit_theme_changed(!existing);
}

int Theme::get_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (font_size_map.has(in_theme_type) && font_size_map[in_theme_type].has(in_name_arg) && (font_size_map[in_theme_type][in_name_arg] > 0)) {
		return font_size_map[in_theme_type][in_name_arg];
	} else if (has_default_font_size()) {
		return default_font_size;
	} else {
		return ThemeDB::get_singleton()->get_fallback_font_size();
	}
}

bool Theme::has_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return ((font_size_map.has(in_theme_type) && font_size_map[in_theme_type].has(in_name_arg) && (font_size_map[in_theme_type][in_name_arg] > 0)) || has_default_font_size());
}

bool Theme::has_font_size_no_default(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (font_size_map.has(in_theme_type) && font_size_map[in_theme_type].has(in_name_arg) && (font_size_map[in_theme_type][in_name_arg] > 0));
}

bool Theme::has_font_size_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (font_size_map.has(in_theme_type) && font_size_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_font_size(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!font_size_map.has(in_theme_type), "Cannot rename the font size '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(font_size_map[in_theme_type].has(in_name_arg), "Cannot rename the font size '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!font_size_map[in_theme_type].has(in_old_name), "Cannot rename the font size '" + String(in_old_name) + "' because it does not exist.");

	font_size_map[in_theme_type][in_name_arg] = font_size_map[in_theme_type][in_old_name];
	font_size_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_font_size(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!font_size_map.has(in_theme_type), "Cannot clear the font size '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!font_size_map[in_theme_type].has(in_name_arg), "Cannot clear the font size '" + String(in_name_arg) + "' because it does not exist.");

	font_size_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_font_size_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!font_size_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, int> &E : font_size_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_font_size_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (font_size_map.has(in_theme_type)) {
		return;
	}
	font_size_map[in_theme_type] = ThemeFontSizeMap();
}

void Theme::remove_font_size_type(const StringName &in_theme_type) {
	if (!font_size_map.has(in_theme_type)) {
		return;
	}

	font_size_map.erase(in_theme_type);
}

void Theme::rename_font_size_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!font_size_map.has(in_old_theme_type) || font_size_map.has(in_theme_type)) {
		return;
	}

	font_size_map[in_theme_type] = font_size_map[in_old_theme_type];
	font_size_map.erase(in_old_theme_type);
}

void Theme::get_font_size_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeFontSizeMap> &E : font_size_map) {
		in_list_arg->push_back(E.key);
	}
}

// Colors.
void Theme::set_color(const StringName &in_name_arg, const StringName &in_theme_type, const Color &in_color) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = has_color_nocheck(in_name_arg, in_theme_type);
	color_map[in_theme_type][in_name_arg] = in_color;

	_emit_theme_changed(!existing);
}

Color Theme::get_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (color_map.has(in_theme_type) && color_map[in_theme_type].has(in_name_arg)) {
		return color_map[in_theme_type][in_name_arg];
	} else {
		return Color();
	}
}

bool Theme::has_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (color_map.has(in_theme_type) && color_map[in_theme_type].has(in_name_arg));
}

bool Theme::has_color_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (color_map.has(in_theme_type) && color_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_color(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!color_map.has(in_theme_type), "Cannot rename the color '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(color_map[in_theme_type].has(in_name_arg), "Cannot rename the color '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!color_map[in_theme_type].has(in_old_name), "Cannot rename the color '" + String(in_old_name) + "' because it does not exist.");

	color_map[in_theme_type][in_name_arg] = color_map[in_theme_type][in_old_name];
	color_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_color(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!color_map.has(in_theme_type), "Cannot clear the color '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!color_map[in_theme_type].has(in_name_arg), "Cannot clear the color '" + String(in_name_arg) + "' because it does not exist.");

	color_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_color_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!color_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, Color> &E : color_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_color_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (color_map.has(in_theme_type)) {
		return;
	}
	color_map[in_theme_type] = ThemeColorMap();
}

void Theme::remove_color_type(const StringName &in_theme_type) {
	if (!color_map.has(in_theme_type)) {
		return;
	}

	color_map.erase(in_theme_type);
}

void Theme::rename_color_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!color_map.has(in_old_theme_type) || color_map.has(in_theme_type)) {
		return;
	}

	color_map[in_theme_type] = color_map[in_old_theme_type];
	color_map.erase(in_old_theme_type);
}

void Theme::get_color_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeColorMap> &E : color_map) {
		in_list_arg->push_back(E.key);
	}
}

// Theme constants.
void Theme::set_constant(const StringName &in_name_arg, const StringName &in_theme_type, int in_constant) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = has_constant_nocheck(in_name_arg, in_theme_type);
	constant_map[in_theme_type][in_name_arg] = in_constant;

	_emit_theme_changed(!existing);
}

int Theme::get_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (constant_map.has(in_theme_type) && constant_map[in_theme_type].has(in_name_arg)) {
		return constant_map[in_theme_type][in_name_arg];
	} else {
		return 0;
	}
}

bool Theme::has_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (constant_map.has(in_theme_type) && constant_map[in_theme_type].has(in_name_arg));
}

bool Theme::has_constant_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (constant_map.has(in_theme_type) && constant_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_constant(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!constant_map.has(in_theme_type), "Cannot rename the constant '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(constant_map[in_theme_type].has(in_name_arg), "Cannot rename the constant '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!constant_map[in_theme_type].has(in_old_name), "Cannot rename the constant '" + String(in_old_name) + "' because it does not exist.");

	constant_map[in_theme_type][in_name_arg] = constant_map[in_theme_type][in_old_name];
	constant_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_constant(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!constant_map.has(in_theme_type), "Cannot clear the constant '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!constant_map[in_theme_type].has(in_name_arg), "Cannot clear the constant '" + String(in_name_arg) + "' because it does not exist.");

	constant_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_constant_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!constant_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, int> &E : constant_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_constant_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (constant_map.has(in_theme_type)) {
		return;
	}
	constant_map[in_theme_type] = ThemeConstantMap();
}

void Theme::remove_constant_type(const StringName &in_theme_type) {
	if (!constant_map.has(in_theme_type)) {
		return;
	}

	constant_map.erase(in_theme_type);
}

void Theme::rename_constant_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!constant_map.has(in_old_theme_type) || constant_map.has(in_theme_type)) {
		return;
	}

	constant_map[in_theme_type] = constant_map[in_old_theme_type];
	constant_map.erase(in_old_theme_type);
}

void Theme::get_constant_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeConstantMap> &E : constant_map) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::set_sound(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<AudioStream> &in_sound) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	bool existing = false;
	if (sound_map[in_theme_type][in_name_arg].is_valid()) {
		existing = true;
		sound_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	sound_map[in_theme_type][in_name_arg] = in_sound;

	if (in_sound.is_valid()) {
		sound_map[in_theme_type][in_name_arg]->connect_changed(member_callable(this, &Theme::_emit_theme_changed).bind(false), CONNECT_REFERENCE_COUNTED);
	}

	_emit_theme_changed(!existing);
}

Ref<AudioStream> Theme::get_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (sound_map.has(in_theme_type) && sound_map[in_theme_type].has(in_name_arg) && sound_map[in_theme_type][in_name_arg].is_valid()) {
		return sound_map[in_theme_type][in_name_arg];
	} else {
		return ThemeDB::get_singleton()->get_fallback_sound();
	}
}

bool Theme::has_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (sound_map.has(in_theme_type) && sound_map[in_theme_type].has(in_name_arg) && sound_map[in_theme_type][in_name_arg].is_valid());
}

bool Theme::has_sound_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const {
	return (sound_map.has(in_theme_type) && sound_map[in_theme_type].has(in_name_arg));
}

void Theme::rename_sound(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_item_name(in_name_arg), vformat("Invalid item name: '%s'", in_name_arg));
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!sound_map.has(in_theme_type), "Cannot rename the sound '" + String(in_old_name) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(sound_map[in_theme_type].has(in_name_arg), "Cannot rename the sound '" + String(in_old_name) + "' because the new name '" + String(in_name_arg) + "' already exists.");
	RETURN_IF_MSG(!sound_map[in_theme_type].has(in_old_name), "Cannot rename the sound '" + String(in_old_name) + "' because it does not exist.");

	sound_map[in_theme_type][in_name_arg] = sound_map[in_theme_type][in_old_name];
	sound_map[in_theme_type].erase(in_old_name);

	_emit_theme_changed(true);
}

void Theme::clear_sound(const StringName &in_name_arg, const StringName &in_theme_type) {
	RETURN_IF_MSG(!sound_map.has(in_theme_type), "Cannot clear the sound '" + String(in_name_arg) + "' because the node type '" + String(in_theme_type) + "' does not exist.");
	RETURN_IF_MSG(!sound_map[in_theme_type].has(in_name_arg), "Cannot clear the sound '" + String(in_name_arg) + "' because it does not exist.");

	if (sound_map[in_theme_type][in_name_arg].is_valid()) {
		sound_map[in_theme_type][in_name_arg]->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
	}

	sound_map[in_theme_type].erase(in_name_arg);

	_emit_theme_changed(true);
}

void Theme::get_sound_list(StringName in_theme_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!sound_map.has(in_theme_type)) {
		return;
	}

	for (const KeyValue<StringName, Ref<AudioStream>> &E : sound_map[in_theme_type]) {
		in_list_arg->push_back(E.key);
	}
}

void Theme::add_sound_type(const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (sound_map.has(in_theme_type)) {
		return;
	}
	sound_map[in_theme_type] = ThemeSoundMap();
}

void Theme::remove_sound_type(const StringName &in_theme_type) {
	if (!sound_map.has(in_theme_type)) {
		return;
	}

	_freeze_change_propagation();

	for (const KeyValue<StringName, Ref<AudioStream>> &E : sound_map[in_theme_type]) {
		Ref<AudioStream> sound = E.value;
		if (sound.is_valid()) {
			sound->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
		}
	}

	sound_map.erase(in_theme_type);

	_unfreeze_and_propagate_changes();
}

void Theme::rename_sound_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));

	if (!sound_map.has(in_old_theme_type) || sound_map.has(in_theme_type)) {
		return;
	}

	sound_map[in_theme_type] = sound_map[in_old_theme_type];
	sound_map.erase(in_old_theme_type);
}

void Theme::get_sound_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	for (const KeyValue<StringName, ThemeSoundMap> &E : sound_map) {
		in_list_arg->push_back(E.key);
	}
}

// Generic methods for managing theme items.
void Theme::set_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type, const Variant &in_value) {
	switch (in_data_type) {
		case DATA_TYPE_COLOR: {
			RETURN_IF_MSG(in_value.get_type() != Variant::COLOR, "Theme item's data type (Color) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			Color color_value = in_value;
			set_color(in_name_arg, in_theme_type, color_value);
		} break;
		case DATA_TYPE_CONSTANT: {
			RETURN_IF_MSG(in_value.get_type() != Variant::INT, "Theme item's data type (int) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			int constant_value = in_value;
			set_constant(in_name_arg, in_theme_type, constant_value);
		} break;
		case DATA_TYPE_FONT: {
			RETURN_IF_MSG(in_value.get_type() != Variant::OBJECT, "Theme item's data type (Object) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			Ref<Font> font_value = Object::cast_to<Font>(in_value.get_validated_object());
			set_font(in_name_arg, in_theme_type, font_value);
		} break;
		case DATA_TYPE_FONT_SIZE: {
			RETURN_IF_MSG(in_value.get_type() != Variant::INT, "Theme item's data type (int) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			int font_size_value = in_value;
			set_font_size(in_name_arg, in_theme_type, font_size_value);
		} break;
		case DATA_TYPE_ICON: {
			RETURN_IF_MSG(in_value.get_type() != Variant::OBJECT, "Theme item's data type (Object) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			Ref<Texture2D> icon_value = Object::cast_to<Texture2D>(in_value.get_validated_object());
			set_icon(in_name_arg, in_theme_type, icon_value);
		} break;
		case DATA_TYPE_STYLEBOX: {
			RETURN_IF_MSG(in_value.get_type() != Variant::OBJECT, "Theme item's data type (Object) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			Ref<StyleBox> stylebox_value = Object::cast_to<StyleBox>(in_value.get_validated_object());
			set_stylebox(in_name_arg, in_theme_type, stylebox_value);
		} break;
		case DATA_TYPE_SOUND: {
			RETURN_IF_MSG(in_value.get_type() != Variant::OBJECT, "Theme item's data type (Object) does not match Variant's type (" + Variant::get_type_name(in_value.get_type()) + ").");

			Ref<AudioStream> sound_value = Object::cast_to<AudioStream>(in_value.get_validated_object());
			set_sound(in_name_arg, in_theme_type, sound_value);
		} break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

Variant Theme::get_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			return get_color(in_name_arg, in_theme_type);
		case DATA_TYPE_CONSTANT:
			return get_constant(in_name_arg, in_theme_type);
		case DATA_TYPE_FONT:
			return get_font(in_name_arg, in_theme_type);
		case DATA_TYPE_FONT_SIZE:
			return get_font_size(in_name_arg, in_theme_type);
		case DATA_TYPE_ICON:
			return get_icon(in_name_arg, in_theme_type);
		case DATA_TYPE_STYLEBOX:
			return get_stylebox(in_name_arg, in_theme_type);
		case DATA_TYPE_SOUND:
			return get_sound(in_name_arg, in_theme_type);
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return Variant();
}

bool Theme::has_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			return has_color(in_name_arg, in_theme_type);
		case DATA_TYPE_CONSTANT:
			return has_constant(in_name_arg, in_theme_type);
		case DATA_TYPE_FONT:
			if (!variation_map.has(in_theme_type)) {
				return has_font(in_name_arg, in_theme_type);
			} else {
				return has_font_no_default(in_name_arg, in_theme_type);
			}
		case DATA_TYPE_FONT_SIZE:
			if (!variation_map.has(in_theme_type)) {
				return has_font_size(in_name_arg, in_theme_type);
			} else {
				return has_font_size_no_default(in_name_arg, in_theme_type);
			}
		case DATA_TYPE_ICON:
			return has_icon(in_name_arg, in_theme_type);
		case DATA_TYPE_STYLEBOX:
			return has_stylebox(in_name_arg, in_theme_type);
		case DATA_TYPE_SOUND:
			return has_sound(in_name_arg, in_theme_type);
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return false;
}

bool Theme::has_theme_item_nocheck(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			return has_color_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_CONSTANT:
			return has_constant_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_FONT:
			return has_font_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_FONT_SIZE:
			return has_font_size_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_ICON:
			return has_icon_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_STYLEBOX:
			return has_stylebox_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_SOUND:
			return has_sound_nocheck(in_name_arg, in_theme_type);
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return false;
}

void Theme::rename_theme_item(DataType in_data_type, const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type) {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			rename_color(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_CONSTANT:
			rename_constant(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_FONT:
			rename_font(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_FONT_SIZE:
			rename_font_size(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_ICON:
			rename_icon(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_STYLEBOX:
			rename_stylebox(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_SOUND:
			rename_sound(in_old_name, in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

void Theme::clear_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			clear_color(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_CONSTANT:
			clear_constant(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_FONT:
			clear_font(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_FONT_SIZE:
			clear_font_size(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_ICON:
			clear_icon(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_STYLEBOX:
			clear_stylebox(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_SOUND:
			clear_sound(in_name_arg, in_theme_type);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

void Theme::get_theme_item_list(DataType in_data_type, const StringName &in_theme_type, List<StringName> *in_list_arg) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			get_color_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_CONSTANT:
			get_constant_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_FONT:
			get_font_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_FONT_SIZE:
			get_font_size_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_ICON:
			get_icon_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_STYLEBOX:
			get_stylebox_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_SOUND:
			get_sound_list(in_theme_type, in_list_arg);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

void Theme::add_theme_item_type(DataType in_data_type, const StringName &in_theme_type) {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			add_color_type(in_theme_type);
			break;
		case DATA_TYPE_CONSTANT:
			add_constant_type(in_theme_type);
			break;
		case DATA_TYPE_FONT:
			add_font_type(in_theme_type);
			break;
		case DATA_TYPE_FONT_SIZE:
			add_font_size_type(in_theme_type);
			break;
		case DATA_TYPE_ICON:
			add_icon_type(in_theme_type);
			break;
		case DATA_TYPE_STYLEBOX:
			add_stylebox_type(in_theme_type);
			break;
		case DATA_TYPE_SOUND:
			add_sound_type(in_theme_type);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

void Theme::remove_theme_item_type(DataType in_data_type, const StringName &in_theme_type) {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			remove_color_type(in_theme_type);
			break;
		case DATA_TYPE_CONSTANT:
			remove_constant_type(in_theme_type);
			break;
		case DATA_TYPE_FONT:
			remove_font_type(in_theme_type);
			break;
		case DATA_TYPE_FONT_SIZE:
			remove_font_size_type(in_theme_type);
			break;
		case DATA_TYPE_ICON:
			remove_icon_type(in_theme_type);
			break;
		case DATA_TYPE_STYLEBOX:
			remove_stylebox_type(in_theme_type);
			break;
		case DATA_TYPE_SOUND:
			remove_sound_type(in_theme_type);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

void Theme::rename_theme_item_type(DataType in_data_type, const StringName &in_old_theme_type, const StringName &in_theme_type) {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			rename_color_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_CONSTANT:
			rename_constant_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_FONT:
			rename_font_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_FONT_SIZE:
			rename_font_size_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_ICON:
			rename_icon_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_STYLEBOX:
			rename_stylebox_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_SOUND:
			rename_sound_type(in_old_theme_type, in_theme_type);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

void Theme::get_theme_item_type_list(DataType in_data_type, List<StringName> *in_list_arg) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			get_color_type_list(in_list_arg);
			break;
		case DATA_TYPE_CONSTANT:
			get_constant_type_list(in_list_arg);
			break;
		case DATA_TYPE_FONT:
			get_font_type_list(in_list_arg);
			break;
		case DATA_TYPE_FONT_SIZE:
			get_font_size_type_list(in_list_arg);
			break;
		case DATA_TYPE_ICON:
			get_icon_type_list(in_list_arg);
			break;
		case DATA_TYPE_STYLEBOX:
			get_stylebox_type_list(in_list_arg);
			break;
		case DATA_TYPE_SOUND:
			get_sound_type_list(in_list_arg);
			break;
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}
}

// Theme type variations.
void Theme::set_type_variation(const StringName &in_theme_type, const StringName &in_base_type) {
	RETURN_IF_MSG(!is_valid_type_name(in_theme_type), vformat("Invalid type name: '%s'", in_theme_type));
	RETURN_IF_MSG(!is_valid_type_name(in_base_type), vformat("Invalid type name: '%s'", in_base_type));
	RETURN_IF_MSG(in_theme_type == StringName(), vformat("An empty theme type cannot be marked as a variation of another type (\"%s\").", in_base_type));
	RETURN_IF_MSG(ClassRegistry::class_exists(in_theme_type), vformat("A type associated with a built-in class cannot be marked as a variation of another type (variation: \"%s\", base: \"%s\").", in_theme_type, in_base_type));
	RETURN_IF_MSG(in_base_type == StringName(), "An empty theme type cannot be the base type of a variation. Use clear_type_variation() instead if you want to unmark '" + String(in_theme_type) + "' as a variation.");

	if (variation_map.has(in_theme_type)) {
		StringName old_base = variation_map[in_theme_type];
		variation_base_map[old_base].erase(in_theme_type);
	}

	variation_map[in_theme_type] = in_base_type;
	variation_base_map[in_base_type].push_back(in_theme_type);

	_emit_theme_changed(true);
}

bool Theme::is_type_variation(const StringName &in_theme_type, const StringName &in_base_type) const {
	return (variation_map.has(in_theme_type) && variation_map[in_theme_type] == in_base_type);
}

void Theme::clear_type_variation(const StringName &in_theme_type) {
	RETURN_IF_MSG(!variation_map.has(in_theme_type), "Cannot clear the type variation '" + String(in_theme_type) + "' because it does not exist.");

	StringName base_type = variation_map[in_theme_type];
	variation_base_map[base_type].erase(in_theme_type);
	variation_map.erase(in_theme_type);

	_emit_theme_changed(true);
}

StringName Theme::get_type_variation_base(const StringName &in_theme_type) const {
	if (!variation_map.has(in_theme_type)) {
		return StringName();
	}

	return variation_map[in_theme_type];
}

void Theme::get_type_variation_list(const StringName &in_base_type, List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	if (!variation_base_map.has(in_base_type)) {
		return;
	}

	for (const StringName &E : variation_base_map[in_base_type]) {
		// Prevent infinite loops if variants were set to be cross-dependent (that's still invalid usage, but handling for stability sake).
		if (in_list_arg->find(E)) {
			continue;
		}

		in_list_arg->push_back(E);
		// Continue looking for sub-variations.
		get_type_variation_list(E, in_list_arg);
	}
}

// Theme types.
void Theme::add_type(const StringName &in_theme_type) {
	// Add a record to every data type map.
	for (int i = 0; i < Theme::DATA_TYPE_MAX; i++) {
		Theme::DataType dt = (Theme::DataType)i;
		add_theme_item_type(dt, in_theme_type);
	}

	_emit_theme_changed(true);
}

void Theme::remove_type(const StringName &in_theme_type) {
	// Gracefully remove the record from every data type map.
	for (int i = 0; i < Theme::DATA_TYPE_MAX; i++) {
		Theme::DataType dt = (Theme::DataType)i;
		remove_theme_item_type(dt, in_theme_type);
	}

	// If type is a variation, remove that connection.
	if (get_type_variation_base(in_theme_type) != StringName()) {
		clear_type_variation(in_theme_type);
	}

	// If type is a variation base, remove all those connections.
	List<StringName> names;
	get_type_variation_list(in_theme_type, &names);
	for (const StringName &E : names) {
		clear_type_variation(E);
	}

	_emit_theme_changed(true);
}

void Theme::rename_type(const StringName &in_old_theme_type, const StringName &in_theme_type) {
	// Gracefully rename the record in every data type map.
	for (int i = 0; i < Theme::DATA_TYPE_MAX; i++) {
		Theme::DataType dt = (Theme::DataType)i;
		rename_theme_item_type(dt, in_old_theme_type, in_theme_type);
	}

	// If type is a variation, replace that connection.
	const StringName base_type = get_type_variation_base(in_old_theme_type);
	if (base_type != StringName()) {
		clear_type_variation(in_old_theme_type);
		if (in_theme_type != StringName() && !ClassRegistry::class_exists(in_theme_type)) {
			set_type_variation(in_theme_type, base_type);
		}
	}

	// If type is a variation base, replace all those connections.
	List<StringName> names;
	get_type_variation_list(in_old_theme_type, &names);
	for (const StringName &E : names) {
		clear_type_variation(E);
		if (in_theme_type != StringName()) {
			set_type_variation(E, in_theme_type);
		}
	}

	_emit_theme_changed(true);
}

void Theme::get_type_list(List<StringName> *in_list_arg) const {
	RETURN_IF_NULL(in_list_arg);

	// This Set guarantees uniqueness.
	// Because each map can have the same type defined, but for this method
	// we only want one occurrence of each type.
	HashSet<StringName> types;

	// Icons.
	for (const KeyValue<StringName, ThemeIconMap> &E : icon_map) {
		types.insert(E.key);
	}

	// Styles.
	for (const KeyValue<StringName, ThemeStyleMap> &E : style_map) {
		types.insert(E.key);
	}

	// Fonts.
	for (const KeyValue<StringName, ThemeFontMap> &E : font_map) {
		types.insert(E.key);
	}

	// Font sizes.
	for (const KeyValue<StringName, ThemeFontSizeMap> &E : font_size_map) {
		types.insert(E.key);
	}

	// Colors.
	for (const KeyValue<StringName, ThemeColorMap> &E : color_map) {
		types.insert(E.key);
	}

	// Constants.
	for (const KeyValue<StringName, ThemeConstantMap> &E : constant_map) {
		types.insert(E.key);
	}

	// Sounds.
	for (const KeyValue<StringName, ThemeSoundMap> &E : sound_map) {
		types.insert(E.key);
	}

	// Variations.
	for (const KeyValue<StringName, StringName> &E : variation_map) {
		types.insert(E.key);
	}

	// If it's the default theme, ask also ThemeDB, in case some types don't have assigned items.
	if (ThemeDB::get_singleton()->get_default_theme() == this) {
		ThemeDB::get_singleton()->get_class_list(types);
	}

	for (const StringName &E : types) {
		in_list_arg->push_back(E);
	}
}

void Theme::get_type_dependencies(const StringName &in_base_type, const StringName &in_type_variation, Vector<StringName> &out_result) {
	// Build the dependency chain for type variations.
	if (in_type_variation != StringName()) {
		StringName variation_name = in_type_variation;
		while (variation_name != StringName()) {
			out_result.push_back(variation_name);
			variation_name = get_type_variation_base(variation_name);

			// If we have reached the base type dependency, it's safe to stop (assuming no funny business was done to the Theme).
			if (variation_name == in_base_type) {
				break;
			}
		}
	}

	// Continue building the chain using native class hierarchy.
	ThemeDB::get_singleton()->get_native_type_dependencies(in_base_type, out_result);
}

// Internal methods for getting lists as a Vector of String (compatible with public API).
Vector<String> Theme::_get_icon_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_icon_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_icon_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_icon_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_stylebox_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_stylebox_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_stylebox_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_stylebox_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_font_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_font_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_font_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_font_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_font_size_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_font_size_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_font_size_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_font_size_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_color_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_color_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_color_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_color_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_constant_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_constant_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_constant_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_constant_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_sound_list(const String &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_sound_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_sound_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_sound_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_theme_item_list(DataType in_data_type, const String &in_theme_type) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			return _get_color_list(in_theme_type);
		case DATA_TYPE_CONSTANT:
			return _get_constant_list(in_theme_type);
		case DATA_TYPE_FONT:
			return _get_font_list(in_theme_type);
		case DATA_TYPE_FONT_SIZE:
			return _get_font_size_list(in_theme_type);
		case DATA_TYPE_ICON:
			return _get_icon_list(in_theme_type);
		case DATA_TYPE_STYLEBOX:
			return _get_stylebox_list(in_theme_type);
		case DATA_TYPE_SOUND:
			return _get_sound_list(in_theme_type);
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return Vector<String>();
}

Vector<String> Theme::_get_theme_item_type_list(DataType in_data_type) const {
	switch (in_data_type) {
		case DATA_TYPE_COLOR:
			return _get_color_type_list();
		case DATA_TYPE_CONSTANT:
			return _get_constant_type_list();
		case DATA_TYPE_FONT:
			return _get_font_type_list();
		case DATA_TYPE_FONT_SIZE:
			return _get_font_size_type_list();
		case DATA_TYPE_ICON:
			return _get_icon_type_list();
		case DATA_TYPE_STYLEBOX:
			return _get_stylebox_type_list();
		case DATA_TYPE_SOUND:
			return _get_sound_type_list();
		case DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return Vector<String>();
}

Vector<String> Theme::_get_type_variation_list(const StringName &in_theme_type) const {
	Vector<String> ilret;
	List<StringName> il;

	get_type_variation_list(in_theme_type, &il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

Vector<String> Theme::_get_type_list() const {
	Vector<String> ilret;
	List<StringName> il;

	get_type_list(&il);
	ilret.resize(il.size());

	int i = 0;
	String *w = ilret.ptrw();
	for (List<StringName>::Element *E = il.front(); E; E = E->next(), i++) {
		w[i] = E->get();
	}
	return ilret;
}

// Theme bulk manipulations.
void Theme::_emit_theme_changed(bool in_notify_list_changed) {
	if (no_change_propagation) {
		return;
	}

	if (in_notify_list_changed) {
		notify_property_list_changed();
	}
	emit_changed();
}

void Theme::_freeze_change_propagation() {
	no_change_propagation = true;
}

void Theme::_unfreeze_and_propagate_changes() {
	no_change_propagation = false;
	_emit_theme_changed(true);
}

void Theme::merge_with(const Ref<Theme> &in_other) {
	if (in_other.is_null()) {
		return;
	}

	_freeze_change_propagation();

	// Colors.
	{
		for (const KeyValue<StringName, ThemeColorMap> &E : in_other->color_map) {
			for (const KeyValue<StringName, Color> &F : E.value) {
				set_color(F.key, E.key, F.value);
			}
		}
	}

	// Constants.
	{
		for (const KeyValue<StringName, ThemeConstantMap> &E : in_other->constant_map) {
			for (const KeyValue<StringName, int> &F : E.value) {
				set_constant(F.key, E.key, F.value);
			}
		}
	}

	// Fonts.
	{
		for (const KeyValue<StringName, ThemeFontMap> &E : in_other->font_map) {
			for (const KeyValue<StringName, Ref<Font>> &F : E.value) {
				set_font(F.key, E.key, F.value);
			}
		}
	}

	// Font sizes.
	{
		for (const KeyValue<StringName, ThemeFontSizeMap> &E : in_other->font_size_map) {
			for (const KeyValue<StringName, int> &F : E.value) {
				set_font_size(F.key, E.key, F.value);
			}
		}
	}

	// Icons.
	{
		for (const KeyValue<StringName, ThemeIconMap> &E : in_other->icon_map) {
			for (const KeyValue<StringName, Ref<Texture2D>> &F : E.value) {
				set_icon(F.key, E.key, F.value);
			}
		}
	}

	// Styleboxes.
	{
		for (const KeyValue<StringName, ThemeStyleMap> &E : in_other->style_map) {
			for (const KeyValue<StringName, Ref<StyleBox>> &F : E.value) {
				set_stylebox(F.key, E.key, F.value);
			}
		}
	}

	// Sounds.
	{
		for (const KeyValue<StringName, ThemeSoundMap> &E : in_other->sound_map) {
			for (const KeyValue<StringName, Ref<AudioStream>> &F : E.value) {
				set_sound(F.key, E.key, F.value);
			}
		}
	}

	// Type variations.
	{
		for (const KeyValue<StringName, StringName> &E : in_other->variation_map) {
			set_type_variation(E.key, E.value);
		}
	}

	// Defaults.
	if (in_other->has_default_font()) {
		set_default_font(in_other->default_font);
	}
	if (in_other->has_default_font_size()) {
		set_default_font_size(in_other->default_font_size);
	}
	if (in_other->has_default_base_scale()) {
		set_default_base_scale(in_other->default_base_scale);
	}

	_unfreeze_and_propagate_changes();
}

void Theme::clear() {
	// These items need disconnecting.
	{
		for (const KeyValue<StringName, ThemeIconMap> &E : icon_map) {
			for (const KeyValue<StringName, Ref<Texture2D>> &F : E.value) {
				if (F.value.is_valid()) {
					Ref<Texture2D> icon = F.value;
					icon->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
				}
			}
		}
	}

	{
		for (const KeyValue<StringName, ThemeStyleMap> &E : style_map) {
			for (const KeyValue<StringName, Ref<StyleBox>> &F : E.value) {
				if (F.value.is_valid()) {
					Ref<StyleBox> style = F.value;
					style->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
				}
			}
		}
	}

	{
		for (const KeyValue<StringName, ThemeFontMap> &E : font_map) {
			for (const KeyValue<StringName, Ref<Font>> &F : E.value) {
				if (F.value.is_valid()) {
					Ref<Font> font = F.value;
					font->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
				}
			}
		}
	}

	{
		for (const KeyValue<StringName, ThemeSoundMap> &E : sound_map) {
			for (const KeyValue<StringName, Ref<AudioStream>> &F : E.value) {
				if (F.value.is_valid()) {
					Ref<AudioStream> sound = F.value;
					sound->disconnect_changed(member_callable(this, &Theme::_emit_theme_changed));
				}
			}
		}
	}

	icon_map.clear();
	style_map.clear();
	font_map.clear();
	font_size_map.clear();
	color_map.clear();
	constant_map.clear();
	sound_map.clear();

	variation_map.clear();
	variation_base_map.clear();

	_emit_theme_changed(true);
}

void Theme::reset_state() {
	clear();
}

void Theme::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_icon", "name", "theme_type", "texture"), &Theme::set_icon);
	ClassRegistry::bind_method(D_METHOD("get_icon", "name", "theme_type"), &Theme::get_icon);
	ClassRegistry::bind_method(D_METHOD("has_icon", "name", "theme_type"), &Theme::has_icon);
	ClassRegistry::bind_method(D_METHOD("rename_icon", "old_name", "name", "theme_type"), &Theme::rename_icon);
	ClassRegistry::bind_method(D_METHOD("clear_icon", "name", "theme_type"), &Theme::clear_icon);
	ClassRegistry::bind_method(D_METHOD("get_icon_list", "theme_type"), &Theme::_get_icon_list);
	ClassRegistry::bind_method(D_METHOD("get_icon_type_list"), &Theme::_get_icon_type_list);

	ClassRegistry::bind_method(D_METHOD("set_stylebox", "name", "theme_type", "texture"), &Theme::set_stylebox);
	ClassRegistry::bind_method(D_METHOD("get_stylebox", "name", "theme_type"), &Theme::get_stylebox);
	ClassRegistry::bind_method(D_METHOD("has_stylebox", "name", "theme_type"), &Theme::has_stylebox);
	ClassRegistry::bind_method(D_METHOD("rename_stylebox", "old_name", "name", "theme_type"), &Theme::rename_stylebox);
	ClassRegistry::bind_method(D_METHOD("clear_stylebox", "name", "theme_type"), &Theme::clear_stylebox);
	ClassRegistry::bind_method(D_METHOD("get_stylebox_list", "theme_type"), &Theme::_get_stylebox_list);
	ClassRegistry::bind_method(D_METHOD("get_stylebox_type_list"), &Theme::_get_stylebox_type_list);

	ClassRegistry::bind_method(D_METHOD("set_font", "name", "theme_type", "font"), &Theme::set_font);
	ClassRegistry::bind_method(D_METHOD("get_font", "name", "theme_type"), &Theme::get_font);
	ClassRegistry::bind_method(D_METHOD("has_font", "name", "theme_type"), &Theme::has_font);
	ClassRegistry::bind_method(D_METHOD("rename_font", "old_name", "name", "theme_type"), &Theme::rename_font);
	ClassRegistry::bind_method(D_METHOD("clear_font", "name", "theme_type"), &Theme::clear_font);
	ClassRegistry::bind_method(D_METHOD("get_font_list", "theme_type"), &Theme::_get_font_list);
	ClassRegistry::bind_method(D_METHOD("get_font_type_list"), &Theme::_get_font_type_list);

	ClassRegistry::bind_method(D_METHOD("set_font_size", "name", "theme_type", "font_size"), &Theme::set_font_size);
	ClassRegistry::bind_method(D_METHOD("get_font_size", "name", "theme_type"), &Theme::get_font_size);
	ClassRegistry::bind_method(D_METHOD("has_font_size", "name", "theme_type"), &Theme::has_font_size);
	ClassRegistry::bind_method(D_METHOD("rename_font_size", "old_name", "name", "theme_type"), &Theme::rename_font_size);
	ClassRegistry::bind_method(D_METHOD("clear_font_size", "name", "theme_type"), &Theme::clear_font_size);
	ClassRegistry::bind_method(D_METHOD("get_font_size_list", "theme_type"), &Theme::_get_font_size_list);
	ClassRegistry::bind_method(D_METHOD("get_font_size_type_list"), &Theme::_get_font_size_type_list);

	ClassRegistry::bind_method(D_METHOD("set_color", "name", "theme_type", "color"), &Theme::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color", "name", "theme_type"), &Theme::get_color);
	ClassRegistry::bind_method(D_METHOD("has_color", "name", "theme_type"), &Theme::has_color);
	ClassRegistry::bind_method(D_METHOD("rename_color", "old_name", "name", "theme_type"), &Theme::rename_color);
	ClassRegistry::bind_method(D_METHOD("clear_color", "name", "theme_type"), &Theme::clear_color);
	ClassRegistry::bind_method(D_METHOD("get_color_list", "theme_type"), &Theme::_get_color_list);
	ClassRegistry::bind_method(D_METHOD("get_color_type_list"), &Theme::_get_color_type_list);

	ClassRegistry::bind_method(D_METHOD("set_constant", "name", "theme_type", "constant"), &Theme::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant", "name", "theme_type"), &Theme::get_constant);
	ClassRegistry::bind_method(D_METHOD("has_constant", "name", "theme_type"), &Theme::has_constant);
	ClassRegistry::bind_method(D_METHOD("rename_constant", "old_name", "name", "theme_type"), &Theme::rename_constant);
	ClassRegistry::bind_method(D_METHOD("clear_constant", "name", "theme_type"), &Theme::clear_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant_list", "theme_type"), &Theme::_get_constant_list);
	ClassRegistry::bind_method(D_METHOD("get_constant_type_list"), &Theme::_get_constant_type_list);

	ClassRegistry::bind_method(D_METHOD("set_sound", "name", "theme_type", "sound"), &Theme::set_sound);
	ClassRegistry::bind_method(D_METHOD("get_sound", "name", "theme_type"), &Theme::get_sound);
	ClassRegistry::bind_method(D_METHOD("has_sound", "name", "theme_type"), &Theme::has_sound);
	ClassRegistry::bind_method(D_METHOD("rename_sound", "old_name", "name", "theme_type"), &Theme::rename_sound);
	ClassRegistry::bind_method(D_METHOD("clear_sound", "name", "theme_type"), &Theme::clear_sound);
	ClassRegistry::bind_method(D_METHOD("get_sound_list", "theme_type"), &Theme::_get_sound_list);
	ClassRegistry::bind_method(D_METHOD("get_sound_type_list"), &Theme::_get_sound_type_list);

	ClassRegistry::bind_method(D_METHOD("set_default_base_scale", "base_scale"), &Theme::set_default_base_scale);
	ClassRegistry::bind_method(D_METHOD("get_default_base_scale"), &Theme::get_default_base_scale);
	ClassRegistry::bind_method(D_METHOD("has_default_base_scale"), &Theme::has_default_base_scale);

	ClassRegistry::bind_method(D_METHOD("set_default_font", "font"), &Theme::set_default_font);
	ClassRegistry::bind_method(D_METHOD("get_default_font"), &Theme::get_default_font);
	ClassRegistry::bind_method(D_METHOD("has_default_font"), &Theme::has_default_font);

	ClassRegistry::bind_method(D_METHOD("set_default_font_size", "font_size"), &Theme::set_default_font_size);
	ClassRegistry::bind_method(D_METHOD("get_default_font_size"), &Theme::get_default_font_size);
	ClassRegistry::bind_method(D_METHOD("has_default_font_size"), &Theme::has_default_font_size);

	ClassRegistry::bind_method(D_METHOD("set_theme_item", "data_type", "name", "theme_type", "value"), &Theme::set_theme_item);
	ClassRegistry::bind_method(D_METHOD("get_theme_item", "data_type", "name", "theme_type"), &Theme::get_theme_item);
	ClassRegistry::bind_method(D_METHOD("has_theme_item", "data_type", "name", "theme_type"), &Theme::has_theme_item);
	ClassRegistry::bind_method(D_METHOD("rename_theme_item", "data_type", "old_name", "name", "theme_type"), &Theme::rename_theme_item);
	ClassRegistry::bind_method(D_METHOD("clear_theme_item", "data_type", "name", "theme_type"), &Theme::clear_theme_item);
	ClassRegistry::bind_method(D_METHOD("get_theme_item_list", "data_type", "theme_type"), &Theme::_get_theme_item_list);
	ClassRegistry::bind_method(D_METHOD("get_theme_item_type_list", "data_type"), &Theme::_get_theme_item_type_list);

	ClassRegistry::bind_method(D_METHOD("set_type_variation", "theme_type", "base_type"), &Theme::set_type_variation);
	ClassRegistry::bind_method(D_METHOD("is_type_variation", "theme_type", "base_type"), &Theme::is_type_variation);
	ClassRegistry::bind_method(D_METHOD("clear_type_variation", "theme_type"), &Theme::clear_type_variation);
	ClassRegistry::bind_method(D_METHOD("get_type_variation_base", "theme_type"), &Theme::get_type_variation_base);
	ClassRegistry::bind_method(D_METHOD("get_type_variation_list", "base_type"), &Theme::_get_type_variation_list);

	ClassRegistry::bind_method(D_METHOD("add_type", "theme_type"), &Theme::add_type);
	ClassRegistry::bind_method(D_METHOD("remove_type", "theme_type"), &Theme::remove_type);
	ClassRegistry::bind_method(D_METHOD("rename_type", "old_theme_type", "theme_type"), &Theme::rename_type);
	ClassRegistry::bind_method(D_METHOD("get_type_list"), &Theme::_get_type_list);

	ClassRegistry::bind_method(D_METHOD("merge_with", "other"), &Theme::merge_with);
	ClassRegistry::bind_method(D_METHOD("clear"), &Theme::clear);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "default_base_scale", PROPERTY_HINT_RANGE, "0.0,2.0,0.01,or_greater"), "set_default_base_scale", "get_default_base_scale");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "default_font", PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name()), "set_default_font", "get_default_font");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_font_size", PROPERTY_HINT_RANGE, "0,256,1,or_greater,suffix:px"), "set_default_font_size", "get_default_font_size");

	BIND_ENUM_VALUE(DATA_TYPE_COLOR);
	BIND_ENUM_VALUE(DATA_TYPE_CONSTANT);
	BIND_ENUM_VALUE(DATA_TYPE_FONT);
	BIND_ENUM_VALUE(DATA_TYPE_FONT_SIZE);
	BIND_ENUM_VALUE(DATA_TYPE_ICON);
	BIND_ENUM_VALUE(DATA_TYPE_STYLEBOX);
	BIND_ENUM_VALUE(DATA_TYPE_SOUND);
	BIND_ENUM_VALUE(DATA_TYPE_MAX);
}

Theme::Theme() {
}

Theme::~Theme() {
}

/**************************************************************************/
/*  dynamic_font_import_settings_data.cpp                                 */

#include "dynamic_font_import_settings_data.h"

#include "editor/import/dynamic_font_import_settings.h"
#include "systems/text/text_system.h"

static bool is_hidden_font_option(const String &p_name, bool p_msdf) {
	if (p_msdf) {
		return p_name == "size" || p_name == "outline_size" || p_name == "oversampling";
	}
	return p_name == "msdf_pixel_range" || p_name == "msdf_size";
}

template <typename T>
static Array font_selection_to_array(const HashSet<T> &p_set) {
	Array array;
	for (const T &value : p_set) {
		array.push_back(value);
	}
	return array;
}

bool DynamicFontImportSettingsData::_set(const StringName &in_name_arg, const Variant &in_value) {
	const Variant *default_value = defaults.getptr(in_name_arg);
	if (default_value && *default_value == in_value) {
		settings.erase(in_name_arg);
	} else {
		settings[in_name_arg] = in_value;
	}
	return true;
}

bool DynamicFontImportSettingsData::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const Variant *value = settings.getptr(in_name_arg);
	if (!value) {
		value = defaults.getptr(in_name_arg);
	}
	if (!value) {
		return false;
	}
	out_ret = *value;
	return true;
}

void DynamicFontImportSettingsData::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	// Distance field fonts have no fixed sizes, and raster fonts have no field to configure.
	const bool filtered = owner && owner->import_settings_data.is_valid();
	const bool msdf = filtered && owner->import_settings_data->get("multichannel_signed_distance_field").operator bool();
	for (const ResourceImporter::ImportOption &entry : options) {
		if (filtered && is_hidden_font_option(entry.option.name, msdf)) {
			continue;
		}
		in_list_arg->push_back(entry.option);
	}
}

bool DynamicFontImportSettingsData::is_char_selected(char32_t p_char) const {
	return selected_chars.has(p_char) || selected_glyphs.has(fd->get_glyph_index(16, p_char));
}

void DynamicFontImportSettingsData::toggle_char(char32_t p_char) {
	if (selected_chars.erase(p_char)) {
		return;
	}
	if (fd.is_valid() && selected_glyphs.erase(fd->get_glyph_index(16, p_char))) {
		return;
	}
	selected_chars.insert(p_char);
}

bool DynamicFontImportSettingsData::is_range_selected(int32_t p_first, int32_t p_last) const {
	for (int32_t c = p_first; c <= p_last; c++) {
		if (fd->has_char(c) && !is_char_selected(c)) {
			return false;
		}
	}
	return true;
}

void DynamicFontImportSettingsData::set_range_selected(int32_t p_first, int32_t p_last, bool p_selected) {
	for (int32_t c = p_first; c <= p_last; c++) {
		if (!fd->has_char(c)) {
			continue;
		}
		if (p_selected) {
			selected_chars.insert(c);
			continue;
		}
		selected_chars.erase(c);
		if (fd.is_valid()) {
			selected_glyphs.erase(fd->get_glyph_index(16, c));
		}
	}
}

int DynamicFontImportSettingsData::get_preload_count() const {
	int linked_glyphs = 0;
	for (const char32_t &c : selected_chars) {
		if (selected_glyphs.has(fd->get_glyph_index(16, c))) {
			linked_glyphs++;
		}
	}
	return int(selected_glyphs.size()) - linked_glyphs + int(selected_chars.size());
}

void DynamicFontImportSettingsData::select_text_glyphs(const String &p_text, const Dictionary &p_features, const String &p_language) {
	const RID shaped = TS->create_shaped_text();
	if (!shaped.is_valid()) {
		return;
	}
	TS->shaped_text_add_string(shaped, p_text, fd->get_rids(), 16, p_features, p_language);
	TS->shaped_text_shape(shaped);
	const Glyph *glyphs = TS->shaped_text_get_glyphs(shaped);
	const int count = TS->shaped_text_get_glyph_count(shaped);
	for (int i = 0; i < count; i++) {
		if (glyphs[i].font_rid.is_valid() && glyphs[i].index != 0) {
			selected_glyphs.insert(glyphs[i].index);
		}
	}
	TS->free_rid(shaped);
}

bool DynamicFontImportSettingsData::has_same_settings(const DynamicFontImportSettingsData &p_other) const {
	if (settings.size() != p_other.settings.size()) {
		return false;
	}
	// A lookup must not add the key, or the other configuration would save an empty value for it.
	for (const KeyValue<StringName, Variant> &setting : settings) {
		const Variant *theirs = p_other.settings.getptr(setting.key);
		if (!theirs || !(*theirs == setting.value)) {
			return false;
		}
	}
	return true;
}

Dictionary DynamicFontImportSettingsData::to_preload_config(const String &p_name) const {
	Dictionary config;
	config["name"] = p_name;
	Size2i size = Vector2i(16, 0);
	for (const KeyValue<StringName, Variant> &setting : settings) {
		// The two sizes are saved together as one vector.
		if (setting.key == "outline_size") {
			size.y = setting.value;
			continue;
		}
		if (setting.key == "size") {
			size.x = setting.value;
		}
		config[setting.key] = setting.value;
	}
	config["size"] = size;
	config["chars"] = font_selection_to_array(selected_chars);
	config["glyphs"] = font_selection_to_array(selected_glyphs);
	return config;
}

void DynamicFontImportSettingsData::load_preload_config(const Dictionary &p_config) {
	const Vector2i size = p_config.get("size", Vector2i(16, 0)).operator Vector2i();
	set("size", size.x);
	set("outline_size", size.y);
	set("variation_opentype", p_config.get("variation_opentype", Dictionary()).operator Dictionary());
	set("variation_embolden", p_config.get("variation_embolden", 0).operator double());
	set("variation_face_index", p_config.get("variation_face_index", 0).operator int());
	set("variation_transform", p_config.get("variation_transform", Transform2D()).operator Transform2D());

	const Array chars = p_config.get("chars", Array());
	for (int i = 0; i < chars.size(); i++) {
		const char32_t c = chars[i].operator int();
		selected_chars.insert(c);
	}
	const Array glyphs = p_config.get("glyphs", Array());
	for (int i = 0; i < glyphs.size(); i++) {
		const int32_t glyph = glyphs[i];
		selected_glyphs.insert(glyph);
	}
}

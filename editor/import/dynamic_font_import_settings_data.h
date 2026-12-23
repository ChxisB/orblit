/**************************************************************************/
/*  dynamic_font_import_settings_data.h                                   */

#pragma once

#include "core/io/resource_importer.h"
#include "scene/resources/font.h"

class DynamicFontImportSettingsDialog;

// The options of one inspector in the font import dialog, plus the glyphs chosen for it.
class DynamicFontImportSettingsData : public RefCounted {
	ORBLIT_CLASS(DynamicFontImportSettingsData, RefCounted)
	friend class DynamicFontImportSettingsDialog;

	// Only values that differ from their default are stored.
	HashMap<StringName, Variant> settings;
	HashMap<StringName, Variant> defaults;
	List<ResourceImporter::ImportOption> options;
	DynamicFontImportSettingsDialog *owner = nullptr;

	HashSet<char32_t> selected_chars;
	HashSet<int32_t> selected_glyphs;

	Ref<FontFile> fd;

public:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	Ref<FontFile> get_font() const { return fd; }

	// A character counts as selected when it or its glyph was chosen.
	[[nodiscard]] bool is_char_selected(char32_t p_char) const;
	void toggle_char(char32_t p_char);
	// Both ends of a range are included. Characters the font lacks are skipped.
	[[nodiscard]] bool is_range_selected(int32_t p_first, int32_t p_last) const;
	void set_range_selected(int32_t p_first, int32_t p_last, bool p_selected);
	// Selected characters plus the selected glyphs that none of them maps to.
	[[nodiscard]] int get_preload_count() const;
	void select_text_glyphs(const String &p_text, const Dictionary &p_features, const String &p_language);

	[[nodiscard]] bool has_same_settings(const DynamicFontImportSettingsData &p_other) const;
	[[nodiscard]] Dictionary to_preload_config(const String &p_name) const;
	void load_preload_config(const Dictionary &p_config);
};

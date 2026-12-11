/**************************************************************************/
/*  dynamic_font_import_settings.h                                        */

#pragma once

#include "editor/import/dynamic_font_import_settings_data.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/text_edit.h"
#include "scene/ui/tree.h"

class EditorInspector;
class HSplitContainer;

// Advanced import settings of a vector font: rendering options and the glyphs to pre-render.
class DynamicFontImportSettingsDialog : public ConfirmationDialog {
	ORBLIT_CLASS(DynamicFontImportSettingsDialog, ConfirmationDialog)
	friend class DynamicFontImportSettingsData;

	enum ItemButton {
		BUTTON_ADD_VAR,
		BUTTON_REMOVE_VAR,
	};

	static DynamicFontImportSettingsDialog *singleton;

	String base_path;
	bool is_pixel = false;

	Ref<DynamicFontImportSettingsData> import_settings_data;
	Ref<DynamicFontImportSettingsData> text_settings_data;
	List<ResourceImporter::ImportOption> options_general;
	List<ResourceImporter::ImportOption> options_text;
	List<ResourceImporter::ImportOption> options_variations;

	// The preview follows the rendering options. The main copy never uses a distance field, so
	// the glyph table and the shaping see the plain glyphs.
	Ref<FontFile> font_preview;
	Ref<FontFile> font_main;

	Label *label_warn = nullptr;
	TabContainer *main_pages = nullptr;

	// Rendering options page.
	Label *font_name_label = nullptr;
	Label *font_preview_label = nullptr;
	EditorInspector *inspector_general = nullptr;

	// Pre-render configurations page.
	Button *add_var = nullptr;
	Tree *vars_list = nullptr;
	TreeItem *vars_list_root = nullptr;
	EditorInspector *inspector_vars = nullptr;
	TabContainer *preload_pages = nullptr;
	Label *label_glyphs = nullptr;

	// Glyphs from translations.
	Tree *locale_tree = nullptr;
	TreeItem *locale_root = nullptr;
	Button *btn_fill_locales = nullptr;

	// Glyphs from a text.
	TextEdit *text_edit = nullptr;
	EditorInspector *inspector_text = nullptr;
	Button *btn_fill = nullptr;

	// Glyphs from the character map.
	Tree *glyph_table = nullptr;
	Tree *glyph_tree = nullptr;
	TreeItem *glyph_root = nullptr;

	void _define_options();
	void _build_rendering_page();
	void _build_configurations_page();
	void _build_configuration_list(HSplitContainer *p_page);
	void _build_preload_tabs(HSplitContainer *p_page);
	void _build_translations_tab();
	void _build_text_tab();
	void _build_character_map_tab();
	void _build_glyph_table(HSplitContainer *p_parent);
	void _build_range_tree(HSplitContainer *p_parent);
	void _add_glyph_range_item(int32_t in_start, int32_t in_end_arg, const String &in_name_arg);

	void _load_locale_list();
	void _load_preview_font(const Vector<uint8_t> &p_data);
	void _reset_for_font(const Vector<uint8_t> &p_data);
	void _load_import_settings(const String &p_path);
	void _re_import();

	void _main_prop_changed(const String &in_edited_property);
	void _apply_preview_settings();
	void _show_preview_font();
	String _get_rendering_notes() const;

	Ref<DynamicFontImportSettingsData> _get_selected_data() const;
	Ref<DynamicFontImportSettingsData> _new_variation_data();
	void _setup_config_item(TreeItem *p_item, const String &p_name);
	void _load_configurations(const Array &p_configurations);
	void _variation_add();
	void _variation_selected();
	void _variation_remove(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _variation_changed(const String &in_edited_property);
	void _variations_validate();
	void _update_fill_buttons();

	void _change_text_opts();
	void _glyph_clear();
	void _glyph_update_lbl();
	void _glyph_text_selected();
	void _locale_edited();
	void _process_locales();

	void _glyph_selected();
	void _update_range_check(TreeItem *p_range, const DynamicFontImportSettingsData &p_data);
	void _range_edited();
	void _range_selected();
	void _edit_range(int32_t in_start, int32_t in_end_arg);
	void _range_update(int32_t in_start, int32_t in_end_arg);

protected:
	void _notification(int in_what);

public:
	// Whether every edge of a glyph outline is a straight, axis aligned line.
	[[nodiscard]] static bool is_pixel_outline(const PackedVector3Array &p_points, const PackedInt32Array &p_contours);

	void open_settings(const String &in_path);
	static DynamicFontImportSettingsDialog *get_singleton();

	DynamicFontImportSettingsDialog();
};

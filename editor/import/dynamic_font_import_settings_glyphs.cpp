/**************************************************************************/
/*  dynamic_font_import_settings_glyphs.cpp                               */

#include "core/io/resource_loader.h"
#include "core/string/translation.h"
#include "editor/editor_string_names.h"
#include "editor/import/dynamic_font_import_settings.h"

static constexpr int32_t FONT_GLYPH_RANGE_PAGE = 512;

struct FontGlyphCellStyle {
	const FontFile *font = nullptr;
	const DynamicFontImportSettingsData *data = nullptr;
	Color selected_text;
	Color selected_fill;
	Color missing_fill;
};

static String pad_font_code_point(int32_t p_code) {
	const String hex = String::num_int64(p_code, 16);
	return String("0").repeat(CLAMP(5 - hex.length(), 0, 5)) + hex;
}

static void highlight_font_glyph_cell(TreeItem *p_item, int p_column, const Color &p_text, const Color &p_fill) {
	p_item->set_custom_color(p_column, p_text);
	p_item->set_custom_bg_color(p_column, p_fill);
}

static void fill_font_glyph_cell(TreeItem *p_item, int p_column, int32_t p_code, const FontGlyphCellStyle &p_style) {
	if (p_code != 0 && p_style.font->has_char(p_code)) {
		p_item->set_text(p_column, String::chr(p_code));
		if (p_style.data->is_char_selected(p_code)) {
			highlight_font_glyph_cell(p_item, p_column, p_style.selected_text, p_style.selected_fill);
		}
	} else {
		p_item->set_custom_bg_color(p_column, p_style.missing_fill);
	}
	p_item->set_metadata(p_column, p_code);
	p_item->set_text_alignment(p_column, HORIZONTAL_ALIGNMENT_CENTER);
	p_item->set_selectable(p_column, true);
}

static Color get_font_table_selection_fill(const Tree *p_table) {
	Color fill = p_table->get_theme_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor));
	fill.a = 1.f;
	return fill;
}

// A block longer than one page is listed as several rows.
void DynamicFontImportSettingsDialog::_add_glyph_range_item(int32_t in_start, int32_t in_end_arg, const String &in_name_arg) {
	for (int32_t start = in_start; start < in_end_arg; start += FONT_GLYPH_RANGE_PAGE) {
		const int32_t end = MIN(start + FONT_GLYPH_RANGE_PAGE, in_end_arg);
		TreeItem *item = glyph_tree->create_item(glyph_root);
		RETURN_IF_NULL(item);
		item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		item->set_text(0, in_name_arg + " (" + pad_font_code_point(start) + "-" + pad_font_code_point(end) + ")");
		item->set_metadata(0, Vector2i(start, end));
	}
}

void DynamicFontImportSettingsDialog::_change_text_opts() {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}

	Ref<FontVariation> text_font;
	text_font.instantiate();
	text_font->set_base_font(font_main);
	text_font->set_opentype_features(text_settings_data->get("opentype_features"));
	text_font->set_variation_opentype(font_data->get("variation_opentype"));
	text_font->set_variation_embolden(font_data->get("variation_embolden"));
	text_font->set_variation_face_index(font_data->get("variation_face_index"));
	text_font->set_variation_transform(font_data->get("variation_transform"));

	text_edit->add_theme_font_override(SCENE_NAME(font), text_font);
}

void DynamicFontImportSettingsDialog::_glyph_update_lbl() {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}
	label_glyphs->set_text(vformat(TTR("Preloaded glyphs: %d"), font_data->get_preload_count()));
}

void DynamicFontImportSettingsDialog::_glyph_clear() {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}
	font_data->selected_glyphs.clear();
	_glyph_update_lbl();
	_range_selected();
}

void DynamicFontImportSettingsDialog::_glyph_text_selected() {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}
	font_data->select_text_glyphs(text_edit->get_text(), text_settings_data->get("opentype_features"), text_settings_data->get("language"));
	_glyph_update_lbl();
	_range_selected();
}

void DynamicFontImportSettingsDialog::_locale_edited() {
	TreeItem *item = locale_tree->get_selected();
	RETURN_IF_NULL(item);
	item->set_checked(0, !item->is_checked(0));
}

void DynamicFontImportSettingsDialog::_process_locales() {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}
	for (int i = 0; i < locale_root->get_child_count(); i++) {
		TreeItem *item = locale_root->get_child(i);
		if (!item || !item->is_checked(0)) {
			continue;
		}
		const Ref<Translation> translation = ResourceLoader::load(item->get_text(0));
		if (translation.is_null()) {
			continue;
		}
		for (const String &message : translation->get_translated_message_list()) {
			font_data->select_text_glyphs(message, Dictionary(), translation->get_locale());
		}
	}
	_glyph_update_lbl();
	_range_selected();
}

void DynamicFontImportSettingsDialog::_update_range_check(TreeItem *p_range, const DynamicFontImportSettingsData &p_data) {
	const Vector2i range = p_range->get_metadata(0);
	int present = range.y - range.x;
	int selected = 0;
	for (int i = range.x; i < range.y; i++) {
		if (!font_main->has_char(i)) {
			present--;
		}
		if (p_data.selected_chars.has(i)) {
			selected++;
		}
	}

	if (selected == present) {
		p_range->set_checked(0, true);
	} else if (selected > 0) {
		p_range->set_indeterminate(0, true);
	} else {
		p_range->set_checked(0, false);
	}
}

void DynamicFontImportSettingsDialog::_glyph_selected() {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}

	TreeItem *item = glyph_table->get_selected();
	RETURN_IF_NULL(item);

	const int column = glyph_table->get_selected_column();
	const int32_t c = item->get_metadata(column);
	if (font_main->has_char(c)) {
		const bool select = !font_data->is_char_selected(c);
		font_data->toggle_char(c);
		if (select) {
			highlight_font_glyph_cell(item, column, glyph_table->get_theme_color(CACHED_NAME("font_selected_color"), EditorStringName(Editor)), get_font_table_selection_fill(glyph_table));
		} else {
			item->clear_custom_color(column);
			item->clear_custom_bg_color(column);
		}
	}
	_glyph_update_lbl();

	item = glyph_tree->get_selected();
	RETURN_IF_NULL(item);
	_update_range_check(item, **font_data);
}

void DynamicFontImportSettingsDialog::_range_edited() {
	TreeItem *item = glyph_tree->get_selected();
	RETURN_IF_NULL(item);
	const Vector2i range = item->get_metadata(0);
	_range_update(range.x, range.y);
}

void DynamicFontImportSettingsDialog::_range_selected() {
	TreeItem *item = glyph_tree->get_selected();
	if (item) {
		const Vector2i range = item->get_metadata(0);
		_edit_range(range.x, range.y);
	}
}

void DynamicFontImportSettingsDialog::_edit_range(int32_t in_start, int32_t in_end_arg) {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}

	glyph_table->clear();
	TreeItem *root = glyph_table->create_item();
	RETURN_IF_NULL(root);

	FontGlyphCellStyle style;
	style.font = font_main.ptr();
	style.data = font_data.ptr();
	style.selected_text = glyph_table->get_theme_color(CACHED_NAME("font_selected_color"), EditorStringName(Editor));
	style.selected_fill = get_font_table_selection_fill(glyph_table);
	style.missing_fill = glyph_table->get_theme_color(CACHED_NAME("dark_color_2"), EditorStringName(Editor));
	const Color label_fill = glyph_table->get_theme_color(CACHED_NAME("dark_color_3"), EditorStringName(Editor));
	const Ref<Font> cell_font = font_main->duplicate();
	const int cell_font_size = get_theme_font_size(SCENE_NAME(font_size)) * 2;

	TreeItem *item = nullptr;
	for (int32_t c = in_start; c <= in_end_arg; c++) {
		// Column 0 names the row, so the sixteen characters start at column 1.
		const int column = (c - in_start) % 16 + 1;
		if (column == 1) {
			item = glyph_table->create_item(root);
			RETURN_IF_NULL(item);
			item->set_text(0, pad_font_code_point(c));
			item->set_text_alignment(0, HORIZONTAL_ALIGNMENT_LEFT);
			item->set_text_overrun_behavior(0, TextSystem::OVERRUN_NO_TRIMMING);
			item->set_selectable(0, false);
			item->set_custom_bg_color(0, label_fill);
		}
		fill_font_glyph_cell(item, column, c, style);
		item->set_custom_font(column, cell_font);
		item->set_custom_font_size(column, cell_font_size);
	}
	_glyph_update_lbl();
}

void DynamicFontImportSettingsDialog::_range_update(int32_t in_start, int32_t in_end_arg) {
	const Ref<DynamicFontImportSettingsData> font_data = _get_selected_data();
	if (font_data.is_null()) {
		return;
	}

	const bool select = !font_data->is_range_selected(in_start, in_end_arg);
	font_data->set_range_selected(in_start, in_end_arg, select);
	_edit_range(in_start, in_end_arg);

	TreeItem *item = glyph_tree->get_selected();
	RETURN_IF_NULL(item);
	item->set_checked(0, select);
}

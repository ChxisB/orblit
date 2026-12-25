/**************************************************************************/
/*  dynamic_font_import_settings_build.cpp                                */

#include "core/object/callable_mp.h"
#include "editor/import/dynamic_font_import_settings.h"
#include "editor/import/unicode_ranges.inc"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/split_container.h"

using FontImportOption = ResourceImporter::ImportOption;

static FontImportOption font_option_group(const char *p_name, const char *p_prefix = "") {
	return FontImportOption(PropertyInfo(Variant::NIL, p_name, PROPERTY_HINT_NONE, p_prefix, PROPERTY_USAGE_GROUP), Variant());
}

static FontImportOption font_option(Variant::Type p_type, const char *p_name, const Variant &p_default) {
	return FontImportOption(PropertyInfo(p_type, p_name), p_default);
}

static FontImportOption font_range_option(Variant::Type p_type, const char *p_name, const char *p_range, const Variant &p_default) {
	return FontImportOption(PropertyInfo(p_type, p_name, PROPERTY_HINT_RANGE, p_range), p_default);
}

static FontImportOption font_enum_option(const char *p_name, const char *p_choices, int p_default) {
	return FontImportOption(PropertyInfo(Variant::INT, p_name, PROPERTY_HINT_ENUM, p_choices), p_default);
}

static void font_dialog_expand(Control *p_control) {
	p_control->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	p_control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
}

template <typename T>
static T *font_dialog_add(Entity *p_parent) {
	T *child = heap_new(T);
	p_parent->add_child(child);
	return child;
}

static TabContainer *font_dialog_add_tabs(Entity *p_parent) {
	TabContainer *tabs = heap_new(TabContainer);
	tabs->set_tab_alignment(TabBar::ALIGNMENT_CENTER);
	font_dialog_expand(tabs);
	p_parent->add_child(tabs);
	return tabs;
}

static VBoxContainer *font_dialog_add_page(TabContainer *p_tabs, const String &p_title) {
	VBoxContainer *page = heap_new(VBoxContainer);
	page->set_name(p_title);
	p_tabs->add_child(page);
	return page;
}

static void font_dialog_add_description(Entity *p_parent, const String &p_text) {
	Label *description = heap_new(Label);
	description->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	description->set_text(p_text);
	description->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	description->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	description->set_custom_minimum_size(Size2(300 * EDSCALE, 1));
	p_parent->add_child(description);
}

static Button *font_dialog_add_button(Entity *p_parent, const String &p_text, const Callable &p_pressed) {
	Button *button = heap_new(Button);
	button->set_text(p_text);
	p_parent->add_child(button);
	button->connect(SCENE_NAME(pressed), p_pressed);
	return button;
}

static HBoxContainer *font_dialog_add_row(Entity *p_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	p_parent->add_child(row);
	return row;
}

static HSplitContainer *font_dialog_add_split(Entity *p_parent) {
	HSplitContainer *split = heap_new(HSplitContainer);
	font_dialog_expand(split);
	p_parent->add_child(split);
	return split;
}

void DynamicFontImportSettingsDialog::_define_options() {
	options_general = {
		font_option_group("Rendering"),
		font_enum_option("antialiasing", "None,Grayscale,LCD Subpixel", 1),
		font_option(Variant::BOOL, "generate_mipmaps", false),
		font_option(Variant::BOOL, "disable_embedded_bitmaps", true),
		FontImportOption(PropertyInfo(Variant::BOOL, "multichannel_signed_distance_field", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), true),
		font_range_option(Variant::INT, "msdf_pixel_range", "1,100,1", 8),
		font_range_option(Variant::INT, "msdf_size", "1,250,1", 48),
		font_option(Variant::BOOL, "allow_system_fallback", true),
		font_option(Variant::BOOL, "force_autohinter", false),
		font_option(Variant::BOOL, "modulate_color_glyphs", false),
		font_enum_option("hinting", "None,Light,Normal,Light (Except Pixel Fonts),Normal (Except Pixel Fonts)", 3),
		font_enum_option("subpixel_positioning", "Disabled,Auto,One Half of a Pixel,One Quarter of a Pixel,Auto (Except Pixel Fonts)", 4),
		font_option(Variant::BOOL, "keep_rounding_remainders", true),
		font_range_option(Variant::FLOAT, "oversampling", "0,10,0.1", 0.0),

		font_option_group("Metadata Overrides"),
		font_option(Variant::DICTIONARY, "language_support", Dictionary()),
		font_option(Variant::DICTIONARY, "script_support", Dictionary()),
		font_option(Variant::DICTIONARY, "opentype_features", Dictionary()),

		font_option_group("Fallbacks"),
		FontImportOption(PropertyInfo(Variant::ARRAY, "fallbacks", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("Font")), Array()),

		font_option_group("Compress"),
		font_option(Variant::BOOL, "compress", false),
	};

	options_text = {
		font_option(Variant::DICTIONARY, "opentype_features", Dictionary()),
		FontImportOption(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), ""),
	};

	options_variations = {
		font_range_option(Variant::INT, "size", "0,127,1", 16),
		font_range_option(Variant::INT, "outline_size", "0,127,1", 0),
		font_option_group("Variation", "variation"),
		font_option(Variant::DICTIONARY, "variation_opentype", Dictionary()),
		// The integer default is part of what gets saved, even though the property is a float.
		font_range_option(Variant::FLOAT, "variation_embolden", "-2,2,0.01", 0),
		font_option(Variant::INT, "variation_face_index", 0),
		font_option(Variant::TRANSFORM2D, "variation_transform", Transform2D()),
	};
}

void DynamicFontImportSettingsDialog::_build_rendering_page() {
	VBoxContainer *page = font_dialog_add_page(main_pages, TTR("Rendering Options"));

	Label *description = font_dialog_add<Label>(page);
	description->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	description->set_text(TTR("Select font rendering options, fallback font, and metadata override:"));
	description->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	HSplitContainer *split = font_dialog_add_split(page);
	VBoxContainer *preview = font_dialog_add<VBoxContainer>(split);
	font_dialog_expand(preview);

	font_name_label = font_dialog_add<Label>(preview);
	font_name_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	font_name_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	font_name_label->set_clip_text(true);
	font_name_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	font_preview_label = font_dialog_add<Label>(preview);
	font_preview_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	font_preview_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	font_preview_label->set_autowrap_mode(TextSystem::AUTOWRAP_ARBITRARY);
	font_preview_label->set_clip_text(true);
	font_dialog_expand(font_preview_label);

	inspector_general = heap_new(EditorInspector);
	inspector_general->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector_general->set_custom_minimum_size(Size2(300 * EDSCALE, 250 * EDSCALE));
	inspector_general->set_theme_type_variation("ScrollContainerSecondary");
	split->add_child(inspector_general);
	inspector_general->connect("property_edited", member_callable(this, &DynamicFontImportSettingsDialog::_main_prop_changed));
}

void DynamicFontImportSettingsDialog::_build_configurations_page() {
	VBoxContainer *page = font_dialog_add_page(main_pages, TTR("Pre-render Configurations"));
	font_dialog_add_description(page, TTR("Add font size, and variation coordinates, and select glyphs to pre-render:"));

	HSplitContainer *split = font_dialog_add_split(page);
	_build_configuration_list(split);
	_build_preload_tabs(split);
}

void DynamicFontImportSettingsDialog::_build_configuration_list(HSplitContainer *p_page) {
	VBoxContainer *side = font_dialog_add<VBoxContainer>(p_page);
	HBoxContainer *header = font_dialog_add<HBoxContainer>(side);

	Label *title_label = font_dialog_add<Label>(header);
	title_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	title_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	title_label->set_text(TTR("Configuration:"));

	add_var = font_dialog_add<Button>(header);
	add_var->set_tooltip_text(TTR("Add new font variation configuration."));
	add_var->connect(SCENE_NAME(pressed), member_callable(this, &DynamicFontImportSettingsDialog::_variation_add));

	vars_list = heap_new(Tree);
	vars_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	vars_list->set_accessibility_name(TTRC("Configuration:"));
	vars_list->set_custom_minimum_size(Size2(300 * EDSCALE, 0));
	vars_list->set_hide_root(true);
	// The second column holds the remove button.
	vars_list->set_columns(2);
	vars_list->set_column_expand(0, true);
	vars_list->set_column_custom_minimum_width(0, 80 * EDSCALE);
	vars_list->set_column_expand(1, false);
	vars_list->set_column_custom_minimum_width(1, 50 * EDSCALE);
	vars_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vars_list->set_theme_type_variation("TreeSecondary");
	side->add_child(vars_list);
	vars_list->connect(SCENE_NAME(item_selected), member_callable(this, &DynamicFontImportSettingsDialog::_variation_selected));
	vars_list->connect("button_clicked", member_callable(this, &DynamicFontImportSettingsDialog::_variation_remove));

	inspector_vars = heap_new(EditorInspector);
	inspector_vars->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector_vars->set_theme_type_variation("ScrollContainerSecondary");
	side->add_child(inspector_vars);
	inspector_vars->connect("property_edited", member_callable(this, &DynamicFontImportSettingsDialog::_variation_changed));
}

void DynamicFontImportSettingsDialog::_build_preload_tabs(HSplitContainer *p_page) {
	VBoxContainer *column = font_dialog_add<VBoxContainer>(p_page);
	preload_pages = font_dialog_add_tabs(column);

	HBoxContainer *summary = font_dialog_add_row(column);
	label_glyphs = font_dialog_add<Label>(summary);
	label_glyphs->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label_glyphs->set_text(vformat(TTR("Preloaded glyphs: %d"), 0));
	label_glyphs->set_custom_minimum_size(Size2(50 * EDSCALE, 0));
	font_dialog_add_button(summary, TTR("Clear Glyph List"), member_callable(this, &DynamicFontImportSettingsDialog::_glyph_clear));

	_build_translations_tab();
	_build_text_tab();
	_build_character_map_tab();
}

void DynamicFontImportSettingsDialog::_build_translations_tab() {
	VBoxContainer *page = font_dialog_add_page(preload_pages, TTR("Glyphs from the Translations"));
	font_dialog_add_description(page, TTR("Select translations to add all required glyphs to pre-render list:"));

	locale_tree = heap_new(Tree);
	locale_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	locale_tree->set_columns(1);
	locale_tree->set_hide_root(true);
	locale_tree->set_column_expand(0, true);
	locale_tree->set_column_custom_minimum_width(0, 120 * EDSCALE);
	locale_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	locale_tree->set_theme_type_variation("TreeSecondary");
	page->add_child(locale_tree);
	locale_tree->connect("item_activated", member_callable(this, &DynamicFontImportSettingsDialog::_locale_edited));
	locale_root = locale_tree->create_item();

	HBoxContainer *actions = font_dialog_add_row(page);
	btn_fill_locales = font_dialog_add_button(actions, TTR("Shape all Strings in the Translations and Add Glyphs"), member_callable(this, &DynamicFontImportSettingsDialog::_process_locales));
}

void DynamicFontImportSettingsDialog::_build_text_tab() {
	VBoxContainer *page = font_dialog_add_page(preload_pages, TTR("Glyphs from the Text"));
	font_dialog_add_description(page, TTR("Enter a text and select OpenType features to shape and add all required glyphs to pre-render list:"));

	HSplitContainer *split = font_dialog_add_split(page);
	inspector_text = heap_new(EditorInspector);
	inspector_text->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector_text->set_custom_minimum_size(Size2(300 * EDSCALE, 250 * EDSCALE));
	inspector_text->set_theme_type_variation("ScrollContainerSecondary");
	split->add_child(inspector_text);
	inspector_text->connect("property_edited", member_callable(this, &DynamicFontImportSettingsDialog::_change_text_opts));

	text_edit = font_dialog_add<TextEdit>(split);
	font_dialog_expand(text_edit);

	HBoxContainer *actions = font_dialog_add_row(page);
	btn_fill = font_dialog_add_button(actions, TTR("Shape Text and Add Glyphs"), member_callable(this, &DynamicFontImportSettingsDialog::_glyph_text_selected));
}

void DynamicFontImportSettingsDialog::_build_character_map_tab() {
	VBoxContainer *page = font_dialog_add_page(preload_pages, TTR("Glyphs from the Character Map"));
	font_dialog_add_description(page, TTR("Add or remove glyphs from the character map to pre-render list:\nNote: Some stylistic alternatives and glyph variants do not have one-to-one correspondence to character, and not shown in this map, use \"Glyphs from the text\" tab to add these."));

	HSplitContainer *split = font_dialog_add_split(page);
	_build_glyph_table(split);
	_build_range_tree(split);
}

void DynamicFontImportSettingsDialog::_build_glyph_table(HSplitContainer *p_parent) {
	glyph_table = heap_new(Tree);
	glyph_table->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	glyph_table->set_custom_minimum_size(Size2((30 * 16 + 100) * EDSCALE, 0));
	glyph_table->set_theme_type_variation("TreeTable");
	// One column for the row's first code point, then sixteen characters.
	glyph_table->set_columns(17);
	glyph_table->set_column_expand(0, false);
	glyph_table->set_hide_root(true);
	glyph_table->set_hide_folding(true);
	glyph_table->set_allow_reselect(true);
	glyph_table->set_select_mode(Tree::SELECT_SINGLE);
	glyph_table->set_column_titles_visible(true);
	for (int i = 0; i < 16; i++) {
		glyph_table->set_column_title(i + 1, String::num_int64(i, 16));
	}
	glyph_table->add_theme_style_override("selected", glyph_table->get_theme_stylebox(SCENE_NAME(panel)));
	glyph_table->add_theme_style_override("selected_focus", glyph_table->get_theme_stylebox(SCENE_NAME(panel)));
	glyph_table->add_theme_constant_override("h_separation", 0);
	glyph_table->set_theme_type_variation("TreeSecondary");
	font_dialog_expand(glyph_table);
	p_parent->add_child(glyph_table);
	glyph_table->connect("item_activated", member_callable(this, &DynamicFontImportSettingsDialog::_glyph_selected));
}

void DynamicFontImportSettingsDialog::_build_range_tree(HSplitContainer *p_parent) {
	glyph_tree = heap_new(Tree);
	glyph_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	glyph_tree->set_custom_minimum_size(Size2(300 * EDSCALE, 0));
	glyph_tree->set_columns(1);
	glyph_tree->set_hide_root(true);
	glyph_tree->set_column_expand(0, true);
	glyph_tree->set_hide_folding(true);
	glyph_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	glyph_tree->set_theme_type_variation("TreeSecondary");
	glyph_root = glyph_tree->create_item();
	for (int i = 0; !unicode_ranges[i].name.is_empty(); i++) {
		_add_glyph_range_item(unicode_ranges[i].start, unicode_ranges[i].end, unicode_ranges[i].name);
	}
	p_parent->add_child(glyph_tree);
	glyph_tree->connect("item_activated", member_callable(this, &DynamicFontImportSettingsDialog::_range_edited));
	glyph_tree->connect(SCENE_NAME(item_selected), member_callable(this, &DynamicFontImportSettingsDialog::_range_selected));
}

DynamicFontImportSettingsDialog::DynamicFontImportSettingsDialog() {
	singleton = this;
	_define_options();

	VBoxContainer *root = font_dialog_add<VBoxContainer>(this);
	main_pages = font_dialog_add_tabs(root);

	label_warn = heap_new(Label);
	label_warn->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label_warn->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	label_warn->set_text("");
	root->add_child(label_warn);
	label_warn->hide();

	_build_rendering_page();
	_build_configurations_page();

	import_settings_data.instantiate();
	import_settings_data->owner = this;

	set_ok_button_text(TTR("Reimport"));
	set_cancel_button_text(TTR("Close"));
}

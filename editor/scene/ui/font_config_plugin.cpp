/**************************************************************************/
/*  font_config_plugin.cpp                                                */

#include "editor/scene/ui/font_config_plugin.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/translation_system.h"
#include "editor/import/dynamic_font_import_settings.h"
#include "editor/scene/ui/font_preview.h"
#include "editor/settings/editor_settings.h"
#include "editor/translations/editor_locale_dialog.h"
#include "scene/ui/popup_menu.h"

namespace {

// Submenu titles, in the order of FontConfigRules::FeatureGroup.
constexpr const char *FEATURE_GROUP_TITLES[FontConfigRules::GROUP_NONE] = {
	TTRC("Stylistic Sets"),
	TTRC("Character Variants"),
	TTRC("Capitals"),
	TTRC("Ligatures"),
	TTRC("Alternates"),
	TTRC("East Asian Language"),
	TTRC("East Asian Widths"),
	TTRC("Numeral Alignment"),
	TTRC("Custom"),
};

// The families every platform maps to a font of its own.
constexpr const char *GENERIC_FONT_FAMILIES[] = { "Sans-Serif", "Serif", "Monospace", "Fantasy", "Cursive" };

// The font whose axes and features are listed. The import window edits a
// stand-in, which holds the font it shows.
Ref<Font> edited_font_of(Object *in_edited) {
	DynamicFontImportSettingsData *settings = Object::cast_to<DynamicFontImportSettingsData>(in_edited);
	return settings ? Ref<Font>(settings->get_font()) : Ref<Font>(Object::cast_to<Font>(in_edited));
}

// An axis that has no value yet shows its default.
void fill_missing_coordinates(Dictionary &r_coordinates, const Dictionary &in_axes) {
	for (const KeyValue<Variant, Variant> &axis : in_axes) {
		const int tag = axis.key;
		if (r_coordinates.get(tag, Variant()).get_type() == Variant::NIL) {
			r_coordinates[tag] = Vector3i(axis.value).z;
		}
	}
}

[[nodiscard]] bool is_feature_listed(const Dictionary &in_info, bool in_show_hidden) {
	return in_show_hidden || !in_info.get("hidden", Variant()).operator bool();
}

String feature_title(const String &in_name, const Dictionary &in_info) {
	const String title = in_name.capitalize();
	return in_info.has("label") ? vformat("%s (%s)", title, in_info["label"].operator String()) : title;
}

EditorPropertyInteger *make_number_row(int in_min, int in_max, bool in_hide_control) {
	EditorPropertyInteger *row = heap_new(EditorPropertyInteger);
	EditorPropertyRangeHint hint;
	hint.min = in_min;
	hint.max = in_max;
	hint.hide_control = in_hide_control;
	hint.or_greater = false;
	hint.or_less = false;
	row->setup(hint);
	return row;
}

// A feature is a switch, a number or nothing. Other types give no row.
EditorProperty *make_feature_row(Variant::Type in_type) {
	switch (in_type) {
		case Variant::NIL:
			return heap_new(EditorPropertyNil);
		case Variant::BOOL:
			return heap_new(EditorPropertyCheck);
		case Variant::INT:
			return make_number_row(0, 255, false);
		default:
			return nullptr;
	}
}

} // namespace

EditorPropertyFontMetaOverride::EditorPropertyFontMetaOverride(bool in_script) :
		script_editor(in_script) {
	object.instantiate();
	section.add_button(this, member_callable(this, &EditorPropertyFontMetaOverride::_edit_pressed));

	menu = heap_new(PopupMenu);
	if (script_editor) {
		_fill_script_menu();
	}
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyFontMetaOverride::_add_script));

	locale_select = heap_new(EditorLocaleDialog);
	locale_select->connect("locale_selected", member_callable(this, &EditorPropertyFontMetaOverride::_add_code));
	add_child(locale_select);
}

void EditorPropertyFontMetaOverride::_fill_script_menu() {
	const TranslationSystem *translations = TranslationSystem::get_singleton();
	script_codes = translations->get_all_scripts();
	for (const String &code : script_codes) {
		menu->add_item(translations->get_script_name(code) + " (" + code + ")", menu->get_item_count());
	}
}

void EditorPropertyFontMetaOverride::update_property() {
	const Dictionary overrides = get_edited_property_value();
	section.set_title(vformat(TTR("Overrides (%d)"), overrides.size()));

	const bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	section.show_fold(unfolded);
	if (!unfolded) {
		section.close(this);
		return;
	}

	section.begin_rows(this, overrides.size(), member_callable(this, &EditorPropertyFontMetaOverride::_page_changed));
	_add_rows(overrides.duplicate());
	section.add(_make_add_button());
	section.end_rows();
}

void EditorPropertyFontMetaOverride::_add_rows(const Dictionary &in_overrides) {
	object->set_dict(in_overrides);
	const TranslationSystem *translations = TranslationSystem::get_singleton();
	for (int i = 0; i < section.row_count(); i++) {
		const String code = in_overrides.get_key_at_index(i);
		EditorProperty *row = heap_new(EditorPropertyCheck);
		row->set_object_and_property(object.ptr(), "keys/" + code);
		setup_font_row(row,
				{ script_editor ? translations->get_script_name(code) : translations->get_locale_name(code), code,
						member_callable(this, &EditorPropertyFontMetaOverride::_property_changed),
						member_callable(this, &EditorPropertyFontMetaOverride::_object_id_selected) });
		section.add_removable(row, get_editor_theme_icon(CACHED_NAME("Remove")), member_callable(this, &EditorPropertyFontMetaOverride::_remove), code);
		row->update_property();
	}
}

EditorInspectorActionButton *EditorPropertyFontMetaOverride::_make_add_button() {
	String title = TTRC("Add Locale");
	if (script_editor) {
		// TRANSLATORS: Script refers to a writing system.
		title = TTR("Add Script", "Locale");
	}

	EditorInspectorActionButton *add_button = heap_new(EditorInspectorActionButton(title, CACHED_NAME("Add")));
	if (script_editor) {
		// Only the font import window lists scripts, and it is closed while the
		// editor's language changes. The title translated above stays right.
		add_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	}
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyFontMetaOverride::_add_menu));
	return add_button;
}

void EditorPropertyFontMetaOverride::_edit_pressed() {
	section.apply_fold(this);
	update_property();
}

void EditorPropertyFontMetaOverride::_page_changed(int in_page) {
	if (section.is_rebuilding()) {
		return;
	}
	section.set_page(in_page);
	update_property();
}

void EditorPropertyFontMetaOverride::_property_changed(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	if (!FontConfigRules::is_row_property(in_property)) {
		return;
	}
	Dictionary overrides = object->get_dict();
	overrides[FontConfigRules::row_key(in_property)] = (bool)in_value;
	commit_font_dictionary(this, object.ptr(), overrides, true);
}

void EditorPropertyFontMetaOverride::_add_menu() {
	if (script_editor) {
		popup_menu_below(this, menu);
	} else {
		locale_select->popup_locale_dialog();
	}
}

void EditorPropertyFontMetaOverride::_add_script(int in_option) {
	_add_code(script_codes[in_option]);
}

void EditorPropertyFontMetaOverride::_add_code(const String &in_code) {
	Dictionary overrides = object->get_dict();
	overrides[in_code] = true;
	_store(overrides);
}

void EditorPropertyFontMetaOverride::_remove(const String &in_code) {
	Dictionary overrides = object->get_dict();
	overrides.erase(in_code);
	_store(overrides);
}

void EditorPropertyFontMetaOverride::_store(const Dictionary &in_overrides) {
	commit_font_dictionary(this, object.ptr(), in_overrides, false);
	update_property();
}

EditorPropertyOTVariation::EditorPropertyOTVariation() {
	object.instantiate();
	section.add_button(this, member_callable(this, &EditorPropertyOTVariation::_edit_pressed));
}

void EditorPropertyOTVariation::update_property() {
	Dictionary coordinates = get_edited_property_value();
	const Ref<Font> font = edited_font_of(get_edited_object());
	const Dictionary axes = font.is_valid() ? font->get_supported_variation_list() : Dictionary();
	fill_missing_coordinates(coordinates, axes);
	section.set_title(vformat(TTR("Variation Coordinates (%d)"), axes.size()));

	const bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	section.show_fold(unfolded);
	if (!unfolded) {
		section.close(this);
		return;
	}

	section.begin_rows(this, axes.size(), member_callable(this, &EditorPropertyOTVariation::_page_changed));
	object->set_dict(coordinates.duplicate());
	object->set_defaults(axes);
	for (int i = 0; i < section.row_count(); i++) {
		_add_row(axes.get_key_at_index(i), axes.get_value_at_index(i), i > 0);
	}
	section.end_rows();
}

void EditorPropertyOTVariation::_add_row(int in_tag, const Vector3i &in_range, bool in_spaced) {
	EditorPropertyInteger *row = make_number_row(in_range.x, in_range.y, true);
	row->set_object_and_property(object.ptr(), "keys/" + itos(in_tag));
	const String name = TS->tag_to_name(in_tag);
	setup_font_row(row,
			{ FontConfigRules::axis_label(name, in_spaced), name,
					member_callable(this, &EditorPropertyOTVariation::_property_changed),
					member_callable(this, &EditorPropertyOTVariation::_object_id_selected) });
	section.add(row);
	row->update_property();
}

void EditorPropertyOTVariation::_edit_pressed() {
	section.apply_fold(this);
	update_property();
}

void EditorPropertyOTVariation::_page_changed(int in_page) {
	if (section.is_rebuilding()) {
		return;
	}
	section.set_page(in_page);
	update_property();
}

void EditorPropertyOTVariation::_property_changed(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	if (!FontConfigRules::is_row_property(in_property)) {
		return;
	}
	Dictionary coordinates = object->get_dict();
	coordinates[FontConfigRules::row_key(in_property).to_int()] = (int)in_value;
	commit_font_dictionary(this, object.ptr(), coordinates, true);
}

EditorPropertyOTFeatures::EditorPropertyOTFeatures() {
	object.instantiate();
	section.add_button(this, member_callable(this, &EditorPropertyOTFeatures::_edit_pressed));
	menu = _make_feature_menu(this);
	for (PopupMenu *&group_menu : group_menus) {
		group_menu = _make_feature_menu(menu);
	}
}

PopupMenu *EditorPropertyOTFeatures::_make_feature_menu(Entity *in_parent) {
	PopupMenu *made = heap_new(PopupMenu);
	in_parent->add_child(made);
	made->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyOTFeatures::_add_feature));
	return made;
}

void EditorPropertyOTFeatures::update_property() {
	const Dictionary features = get_edited_property_value();
	const Ref<Font> font = edited_font_of(get_edited_object());
	const Dictionary supported = font.is_valid() ? font->get_supported_feature_list() : Dictionary();
	if (supported.is_empty()) {
		section.set_title(vformat(TTR("No supported features")));
		section.close(this);
		return;
	}
	section.set_title(vformat(TTR("Features (%d of %d set)"), features.size(), supported.size()));

	const bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	section.show_fold(unfolded);
	if (!unfolded) {
		section.close(this);
		return;
	}

	section.begin_rows(this, features.size(), member_callable(this, &EditorPropertyOTFeatures::_page_changed));
	const bool show_hidden = GET_EDITOR_SETTING("interface/inspector/show_low_level_opentype_features");
	_fill_add_menu(supported, show_hidden);
	_add_rows(features.duplicate(), supported, show_hidden);

	EditorInspectorActionButton *add_button = heap_new(EditorInspectorActionButton(TTRC("Add Feature"), CACHED_NAME("Add")));
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyOTFeatures::_add_menu));
	section.add(add_button);
	section.end_rows();
}

void EditorPropertyOTFeatures::_fill_add_menu(const Dictionary &in_supported, bool in_show_hidden) {
	menu->clear(false);
	for (PopupMenu *group_menu : group_menus) {
		group_menu->clear();
	}

	for (const KeyValue<Variant, Variant> &feature : in_supported) {
		const int tag = feature.key;
		const Dictionary info = feature.value;
		if (!is_feature_listed(info, in_show_hidden)) {
			continue;
		}
		const String name = TS->tag_to_name(tag);
		const FontConfigRules::FeatureGroup group = FontConfigRules::feature_group(name);
		PopupMenu *listed_in = group == FontConfigRules::GROUP_NONE ? menu : group_menus[group];
		listed_in->add_item(feature_title(name, info), tag);
	}

	for (int group = 0; group < FontConfigRules::GROUP_NONE; group++) {
		if (group_menus[group]->get_item_count() > 0) {
			menu->add_submenu_entity_item(TTR(FEATURE_GROUP_TITLES[group]), group_menus[group]);
		}
	}
}

void EditorPropertyOTFeatures::_add_rows(const Dictionary &in_features, const Dictionary &in_supported, bool in_show_hidden) {
	object->set_dict(in_features);
	for (int i = 0; i < section.row_count(); i++) {
		const int tag = in_features.get_key_at_index(i);
		if (!in_supported.has(tag) || !is_feature_listed(in_supported[tag], in_show_hidden)) {
			continue;
		}
		const Dictionary info = in_supported[tag];
		const Variant::Type type = Variant::Type(info.get("type", Variant()).operator int());
		EditorProperty *row = make_feature_row(type);
		CONTINUE_IF_MSG(!row, vformat("Unsupported OT feature data type %s", Variant::get_type_name(type)));
		_add_row(row, tag, info);
	}
}

void EditorPropertyOTFeatures::_add_row(EditorProperty *in_row, int in_tag, const Dictionary &in_info) {
	in_row->set_object_and_property(object.ptr(), "keys/" + itos(in_tag));
	const String name = TS->tag_to_name(in_tag);
	setup_font_row(in_row,
			{ feature_title(name, in_info), name,
					member_callable(this, &EditorPropertyOTFeatures::_property_changed),
					member_callable(this, &EditorPropertyOTFeatures::_object_id_selected) });
	section.add_removable(in_row, get_editor_theme_icon(CACHED_NAME("Remove")), member_callable(this, &EditorPropertyOTFeatures::_remove), in_tag);
	in_row->update_property();
}

void EditorPropertyOTFeatures::_edit_pressed() {
	section.apply_fold(this);
	update_property();
}

void EditorPropertyOTFeatures::_page_changed(int in_page) {
	if (section.is_rebuilding()) {
		return;
	}
	section.set_page(in_page);
	update_property();
}

void EditorPropertyOTFeatures::_property_changed(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	if (!FontConfigRules::is_row_property(in_property)) {
		return;
	}
	Dictionary features = object->get_dict();
	features[FontConfigRules::row_key(in_property).to_int()] = (int)in_value;
	commit_font_dictionary(this, object.ptr(), features, true);
}

void EditorPropertyOTFeatures::_add_menu() {
	popup_menu_below(this, menu);
}

void EditorPropertyOTFeatures::_add_feature(int in_tag) {
	Dictionary features = object->get_dict();
	features[in_tag] = 1;
	_store(features);
}

void EditorPropertyOTFeatures::_remove(int in_tag) {
	Dictionary features = object->get_dict();
	features.erase(in_tag);
	_store(features);
}

void EditorPropertyOTFeatures::_store(const Dictionary &in_features) {
	commit_font_dictionary(this, object.ptr(), in_features, false);
	update_property();
}

bool EditorInspectorPluginFontVariation::can_handle(Object *in_object) {
	return Object::cast_to<FontVariation>(in_object) || Object::cast_to<DynamicFontImportSettingsData>(in_object);
}

bool EditorInspectorPluginFontVariation::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	EditorProperty *editor = nullptr;
	if (in_path == "variation_opentype") {
		editor = heap_new(EditorPropertyOTVariation);
	} else if (in_path == "opentype_features") {
		editor = heap_new(EditorPropertyOTFeatures);
	} else if (in_path == "language_support" || in_path == "script_support") {
		editor = heap_new(EditorPropertyFontMetaOverride(in_path == "script_support"));
	} else {
		return false;
	}
	add_property_editor(in_path, editor);
	return true;
}

EditorPropertyFontNamesArray::EditorPropertyFontNamesArray() {
	menu = heap_new(PopupMenu);
	// An item's id is its place in the menu, which is how _add_font finds its text.
	for (const char *family : GENERIC_FONT_FAMILIES) {
		menu->add_item(family, menu->get_item_count());
	}
	menu->add_separator();
	_add_system_fonts();
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyFontNamesArray::_add_font));
}

void EditorPropertyFontNamesArray::_add_system_fonts() {
	if (!OS::get_singleton()) {
		return;
	}
	Vector<String> families = OS::get_singleton()->get_system_fonts();
	families.sort();
	for (const String &family : families) {
		menu->add_item(family, menu->get_item_count());
	}
}

void EditorPropertyFontNamesArray::_add_element() {
	popup_menu_below(this, menu);
}

void EditorPropertyFontNamesArray::_add_font(int in_option) {
	if (updating) {
		return;
	}
	Variant names = object->get_array();
	names.call("append", menu->get_item_text(in_option));
	emit_changed(get_edited_property(), names, "", false);
	object->set_array(names);
	update_property();
}

bool EditorInspectorPluginSystemFont::can_handle(Object *in_object) {
	return Object::cast_to<SystemFont>(in_object) != nullptr;
}

bool EditorInspectorPluginSystemFont::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (in_path != "font_names") {
		return false;
	}
	EditorPropertyFontNamesArray *editor = heap_new(EditorPropertyFontNamesArray);
	editor->setup(in_type_arg, in_hint_text);
	add_property_editor(in_path, editor);
	return true;
}

FontEditorPlugin::FontEditorPlugin() {
	EditorInspector::add_inspector_plugin(Ref<EditorInspectorPluginFontVariation>(heap_new(EditorInspectorPluginFontVariation)));
	EditorInspector::add_inspector_plugin(Ref<EditorInspectorPluginSystemFont>(heap_new(EditorInspectorPluginSystemFont)));
	EditorInspector::add_inspector_plugin(Ref<EditorInspectorPluginFontPreview>(heap_new(EditorInspectorPluginFontPreview)));
}

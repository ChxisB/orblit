/**************************************************************************/
/*  font_config_plugin.h                                                  */

#pragma once

#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/ui/font_config_rules.h"
#include "editor/scene/ui/font_dictionary_objects.h"
#include "editor/scene/ui/font_dictionary_section.h"

// Edits the language or script overrides of a font: one flag for each code.
class EditorPropertyFontMetaOverride : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyFontMetaOverride, EditorProperty);

	FontDictionarySection section;
	Ref<EditorPropertyFontMetaObject> object;

	// Scripts are picked from a menu, locales from a dialog.
	PopupMenu *menu = nullptr;
	EditorLocaleDialog *locale_select = nullptr;
	Vector<String> script_codes;
	bool script_editor = false;

	void _fill_script_menu();
	void _add_rows(const Dictionary &in_overrides);
	[[nodiscard]] EditorInspectorActionButton *_make_add_button();
	void _store(const Dictionary &in_overrides);

	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false);
	void _object_id_selected(const StringName &in_property, ObjectID in_id) { emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id); }

	void _add_menu();
	void _add_script(int in_option);
	void _add_code(const String &in_code);
	void _remove(const String &in_code);

public:
	virtual void update_property() override;

	explicit EditorPropertyFontMetaOverride(bool in_script);
};

// Edits `variation_opentype`: one number for each axis the font has.
class EditorPropertyOTVariation : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyOTVariation, EditorProperty);

	FontDictionarySection section;
	Ref<EditorPropertyFontOTObject> object;

	void _add_row(int in_tag, const Vector3i &in_range, bool in_spaced);

	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false);
	void _object_id_selected(const StringName &in_property, ObjectID in_id) { emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id); }

public:
	virtual void update_property() override;

	EditorPropertyOTVariation();
};

// Edits `opentype_features`: the features that are set, and a menu to add more.
class EditorPropertyOTFeatures : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyOTFeatures, EditorProperty);

	FontDictionarySection section;
	Ref<EditorPropertyFontOTObject> object;

	PopupMenu *menu = nullptr;
	PopupMenu *group_menus[FontConfigRules::GROUP_NONE] = {};

	[[nodiscard]] PopupMenu *_make_feature_menu(Entity *in_parent);
	void _fill_add_menu(const Dictionary &in_supported, bool in_show_hidden);
	void _add_rows(const Dictionary &in_features, const Dictionary &in_supported, bool in_show_hidden);
	void _add_row(EditorProperty *in_row, int in_tag, const Dictionary &in_info);
	void _store(const Dictionary &in_features);

	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false);
	void _object_id_selected(const StringName &in_property, ObjectID in_id) { emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id); }

	void _add_menu();
	void _add_feature(int in_tag);
	void _remove(int in_tag);

public:
	virtual void update_property() override;

	EditorPropertyOTFeatures();
};

class EditorInspectorPluginFontVariation : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginFontVariation, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

// The names of a system font, picked from the families this machine has.
class EditorPropertyFontNamesArray : public EditorPropertyArray {
	ORBLIT_CLASS(EditorPropertyFontNamesArray, EditorPropertyArray);

	PopupMenu *menu = nullptr;

	void _add_system_fonts();
	void _add_font(int in_option);

protected:
	virtual void _add_element() override;

public:
	EditorPropertyFontNamesArray();
};

class EditorInspectorPluginSystemFont : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginSystemFont, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

class FontEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(FontEditorPlugin, EditorPlugin);

public:
	FontEditorPlugin();

	virtual String get_plugin_name() const override { return "Font"; }
};

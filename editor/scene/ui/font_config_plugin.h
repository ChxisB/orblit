/**************************************************************************/
/*  font_config_plugin.h                                                  */

#pragma once

#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/plugins/editor_plugin.h"

/*************************************************************************/

class EditorPropertyFontMetaObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyFontMetaObject, RefCounted);

	Dictionary dict;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;

public:
	void set_dict(const Dictionary &in_dict_arg);
	Dictionary get_dict();
};

/*************************************************************************/

class EditorPropertyFontOTObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyFontOTObject, RefCounted);

	Dictionary dict;
	Dictionary defaults_dict;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

public:
	void set_dict(const Dictionary &in_dict_arg);
	Dictionary get_dict();

	void set_defaults(const Dictionary &in_dict_arg);
	Dictionary get_defaults();
};

/*************************************************************************/

class EditorPropertyFontMetaOverride : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyFontMetaOverride, EditorProperty);

	Ref<EditorPropertyFontMetaObject> object;

	MarginContainer *container = nullptr;
	VBoxContainer *property_vbox = nullptr;

	Button *edit = nullptr;
	PopupMenu *menu = nullptr;
	EditorLocaleDialog *locale_select = nullptr;

	Vector<String> script_codes;

	bool script_editor = false;
	bool updating = false;
	int page_length = 20;
	int page_index = 0;
	EditorPaginator *paginator = nullptr;

protected:
	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false);
	void _remove(Object *in_button, const String &in_key);
	void _add_menu();
	void _add_script(int in_option);
	void _add_lang(const String &in_locale);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);

public:
	virtual void update_property() override;

	EditorPropertyFontMetaOverride(bool in_script);
};

/*************************************************************************/

class EditorPropertyOTVariation : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyOTVariation, EditorProperty);

	Ref<EditorPropertyFontOTObject> object;

	MarginContainer *container = nullptr;
	VBoxContainer *property_vbox = nullptr;

	Button *edit = nullptr;

	bool updating = false;
	int page_length = 20;
	int page_index = 0;
	EditorPaginator *paginator = nullptr;

protected:
	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);

public:
	virtual void update_property() override;

	EditorPropertyOTVariation();
};

/*************************************************************************/

class EditorPropertyOTFeatures : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyOTFeatures, EditorProperty);

	enum FeatureGroups {
		FGRP_STYLISTIC_SET,
		FGRP_CHARACTER_VARIANT,
		FGRP_CAPITLS,
		FGRP_LIGATURES,
		FGRP_ALTERNATES,
		FGRP_EAL,
		FGRP_EAW,
		FGRP_NUMAL,
		FGRP_CUSTOM,
		FGRP_MAX,
	};

	Ref<EditorPropertyFontOTObject> object;

	MarginContainer *container = nullptr;
	VBoxContainer *property_vbox = nullptr;

	Button *edit = nullptr;
	PopupMenu *menu = nullptr;
	PopupMenu *menu_sub[FGRP_MAX];
	String group_names[FGRP_MAX];

	bool updating = false;
	int page_length = 20;
	int page_index = 0;
	EditorPaginator *paginator = nullptr;

protected:
	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false);
	void _remove(Object *in_button, int in_key);
	void _add_menu();
	void _add_feature(int in_option);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);

public:
	virtual void update_property() override;

	EditorPropertyOTFeatures();
};

/*************************************************************************/

class EditorInspectorPluginFontVariation : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginFontVariation, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

/*************************************************************************/

class FontPreview : public Control {
	ORBLIT_CLASS(FontPreview, Control);

protected:
	void _notification(int in_what);

	Ref<Font> prev_font;

	void _preview_changed();

public:
	virtual Size2 get_minimum_size() const override;

	void set_data(const Ref<Font> &in_f);

	FontPreview();
};

/*************************************************************************/

class EditorInspectorPluginFontPreview : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginFontPreview, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

/*************************************************************************/

class EditorPropertyFontNamesArray : public EditorPropertyArray {
	ORBLIT_CLASS(EditorPropertyFontNamesArray, EditorPropertyArray);

	PopupMenu *menu = nullptr;

protected:
	virtual void _add_element() override;

	void _add_font(int in_option);

public:
	EditorPropertyFontNamesArray();
};

/*************************************************************************/

class EditorInspectorPluginSystemFont : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginSystemFont, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

/*************************************************************************/

class FontEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(FontEditorPlugin, EditorPlugin);

public:
	FontEditorPlugin();

	virtual String get_plugin_name() const override { return "Font"; }
};

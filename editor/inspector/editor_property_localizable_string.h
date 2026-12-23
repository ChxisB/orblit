/**************************************************************************/
/*  editor_property_localizable_string.h                                  */

#pragma once

#include "editor/inspector/editor_collection_proxies.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/translations/editor_locale_dialog.h"

class Button;
class MarginContainer;

// Edits a dictionary from locale to translated text.
class EditorPropertyLocalizableString : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyLocalizableString, EditorProperty);

	Ref<EditorPropertyDictionaryObject> object;
	EditorLocaleDialog *locale_select = nullptr;
	Button *edit = nullptr;

	// Present only while the property is unfolded.
	MarginContainer *panel = nullptr;
	VBoxContainer *rows = nullptr;
	EditorPaginator *paginator = nullptr;

	int page_length = 20;
	int page_index = 0;
	bool updating = false;

	void _build_body();
	void _close_body();
	void _clear_rows();
	void _fill_rows(const Dictionary &in_dict);
	void _add_translation_row(const Variant &in_locale, int in_index);
	void _add_translation_button();

	void _edit_pressed();
	void _page_changed(int in_page);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false);
	void _add_locale_popup();
	void _add_locale(const String &in_locale);
	void _remove_item(Object *in_button, int in_index);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);

public:
	EditorPropertyLocalizableString();
	virtual void update_property() override;
};

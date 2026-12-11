/**************************************************************************/
/*  editor_property_dictionary.h                                          */

#pragma once

#include "editor/inspector/collection_property_rules.h"
#include "editor/inspector/editor_collection_proxies.h"
#include "editor/inspector/editor_inspector.h"

class Button;
class EditorVariantTypePopupMenu;

// Edits a dictionary, one page of entries at a time, with a row pair below to compose a new one.
class EditorPropertyDictionary : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyDictionary, EditorProperty);

	// The row of one entry, or one of the two rows that compose a new one.
	struct Slot {
		HBoxContainer *container = nullptr;
		EditorProperty *prop = nullptr;
		// The read only view of the key. The rows that compose a new entry have none.
		EditorProperty *prop_key = nullptr;
		Button *edit_button = nullptr;
		Button *remove_button = nullptr;
		String prop_name;
		String key_name;
		int index = -1;
		Variant::Type type = Variant::VARIANT_MAX;
		Variant::Type key_type = Variant::VARIANT_MAX;
		bool as_id = false;
		bool key_as_id = false;

		[[nodiscard]] bool is_entry() const { return index >= 0; }
	};

	// The widgets under the header. They only exist while the property is unfolded.
	struct Body {
		PanelContainer *panel = nullptr;
		VBoxContainer *rows = nullptr;
		PanelContainer *add_panel = nullptr;
		Button *add_button = nullptr;
		EditorPaginator *paginator = nullptr;
	};

	Ref<EditorPropertyDictionaryObject> object;
	Button *edit = nullptr;
	EditorVariantTypePopupMenu *change_type = nullptr;
	Body body;
	LocalVector<Slot> slots;
	int page_length = 20;
	int page_index = 0;
	int changing_type_index = EditorPropertyDictionaryObject::NOT_CHANGING_TYPE;

	collection_rules::ElementType key_subtype;
	collection_rules::ElementType value_subtype;
	bool preview_value = false;
	bool updating = false;

	[[nodiscard]] bool _is_typed() const;
	[[nodiscard]] collection_rules::Labels _type_labels() const;
	void _initialize_dictionary(Variant &io_dictionary) const;
	void _show_summary(const Variant &in_dictionary, const collection_rules::Labels &in_labels, int in_size);

	void _build_body();
	void _build_add_panel();
	void _close_body();
	void _refresh_pages(int in_size);
	void _style_add_panel();

	void _add_slot(int in_index);
	void _add_slot_button(Slot &io_slot, bool in_untyped);
	void _bind_slot(Slot &io_slot, int in_index);
	void _rebind_slot(Slot &io_slot);
	void _refresh_slot(Slot &io_slot, const Dictionary &in_dict);
	void _refresh_key(Slot &io_slot);
	void _replace_key_editor(Slot &io_slot);
	void _refresh_value(Slot &io_slot, const Dictionary &in_dict);
	void _replace_value_editor(Slot &io_slot);
	void _page_changed(int in_page);

	void _edit_pressed();
	void _property_changed(const String &in_property, Variant in_value, const String &in_name_arg = "", bool in_changing = false);
	void _add_key_value();
	void _remove_pressed(int in_slot_index);
	void _change_type(Object *in_button, int in_slot_index);
	void _change_type_menu(int in_index);
	void _change_new_item_type(Variant::Type in_type);
	void _change_entry_type(int in_type);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);
	void _resource_selected(const String &in_path, Ref<Resource> in_resource);

protected:
	void _notification(int in_what);

public:
	EditorPropertyDictionary();
	void setup(PropertyHint in_hint, const String &in_hint_string = "");
	// A preview shows the contents in the header, for dictionaries used as keys.
	void set_preview_value(bool in_preview_value) { preview_value = in_preview_value; }

	virtual void update_property() override;
	virtual void make_passthrough(bool in_passthrough) override;
	virtual void update_properties_recursive() override;
	virtual bool is_colored(ColorationMode in_mode) override;
};

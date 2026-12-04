/**************************************************************************/
/*  editor_properties_array_dict.h                                        */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/translations/editor_locale_dialog.h"

class Button;
class EditorSpinSlider;
class EditorVariantTypePopupMenu;
class MarginContainer;

class EditorPropertyArrayObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyArrayObject, RefCounted);

	Variant array;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;

public:
	enum {
		NOT_CHANGING_TYPE = -1,
	};

	void set_array(const Variant &in_array);
	Variant get_array();
};

class EditorPropertyDictionaryObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyDictionaryObject, RefCounted);

	Variant new_item_key;
	Variant new_item_value;
	Dictionary dict;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;

public:
	enum {
		NOT_CHANGING_TYPE = -3,
		NEW_KEY_INDEX,
		NEW_VALUE_INDEX,
	};

	bool get_by_property_name(const String &in_name_arg, Variant &out_ret) const;
	void set_dict(const Dictionary &in_dict_arg);
	Dictionary get_dict();

	void set_new_item_key(const Variant &in_new_item);
	Variant get_new_item_key();

	void set_new_item_value(const Variant &in_new_item);
	Variant get_new_item_value();

	String get_label_for_index(int in_index);
	String get_property_name_for_index(int in_index);
	String get_key_name_for_index(int in_index);
};

class EditorPropertyArray : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyArray, EditorProperty);

	struct Slot {
		Ref<EditorPropertyArrayObject> object;
		HBoxContainer *container = nullptr;
		int index = -1;
		Variant::Type type = Variant::VARIANT_MAX;
		bool as_id = false;
		EditorProperty *prop = nullptr;
		Button *reorder_button = nullptr;
		Button *edit_button = nullptr;
		Button *remove_button = nullptr;

		void set_index(int in_idx_arg) {
			String prop_name = "indices/" + itos(in_idx_arg);
			prop->set_object_and_property(object.ptr(), prop_name);
			prop->set_label(itos(in_idx_arg));
			index = in_idx_arg;
		}
	};

	EditorVariantTypePopupMenu *change_type = nullptr;

	bool preview_value = false;
	int page_length = 20;
	int page_index = 0;
	int changing_type_index = EditorPropertyArrayObject::NOT_CHANGING_TYPE;
	Button *edit = nullptr;
	PanelContainer *container = nullptr;
	VBoxContainer *property_vbox = nullptr;
	EditorSpinSlider *size_slider = nullptr;
	Button *button_add_item = nullptr;
	EditorPaginator *paginator = nullptr;
	Variant::Type array_type;
	Variant::Type subtype;
	PropertyHint subtype_hint;
	String subtype_hint_string;
	LocalVector<Slot> slots;

	Slot reorder_slot;
	int reorder_to_index = -1;
	float reorder_mouse_y_delta = 0.0f;
	void initialize_array(Variant &in_array);
	void _update_slots_size();

	void _page_changed(int in_page);

	void _reorder_button_gui_input(const Ref<InputEvent> &in_event);
	void _reorder_button_down(int in_index);
	void _reorder_button_up();
	void _create_new_property_slot();

	void _resource_selected(const String &in_path, Ref<Resource> in_resource);

	Entity *get_base_node();

protected:
	Ref<EditorPropertyArrayObject> object;

	bool updating = false;
	bool dropping = false;

	void _notification(int in_what);

	virtual void _add_element();
	virtual void _length_changed(double in_page);
	virtual void _edit_pressed();
	virtual void _property_changed(const String &in_property, Variant in_value, const String &in_name_arg = "", bool in_changing = false);
	virtual void _change_type(Object *in_button, int in_slot_index);
	virtual void _change_type_menu(int in_index);

	virtual void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);
	virtual void _remove_pressed(int in_index);

	virtual void _button_draw();
	virtual void _button_add_item_draw();
	virtual bool _is_drop_valid(const Dictionary &in_drag_data) const;
	virtual bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	virtual void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

public:
	void setup(Variant::Type in_array_type, const String &in_hint_string = "");
	void set_preview_value(bool in_preview_value);
	virtual void make_passthrough(bool in_passthrough) override;
	virtual void update_property() override;
	virtual void update_properties_recursive() override;
	virtual bool is_colored(ColorationMode in_mode) override;
	EditorPropertyArray();
};

class EditorPropertyDictionary : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyDictionary, EditorProperty);

	struct Slot {
		Ref<EditorPropertyDictionaryObject> object;
		HBoxContainer *container = nullptr;
		int index = -1;
		Variant::Type type = Variant::VARIANT_MAX;
		Variant::Type key_type = Variant::VARIANT_MAX;
		bool as_id = false;
		bool key_as_id = false;
		EditorProperty *prop = nullptr;
		EditorProperty *prop_key = nullptr;
		Button *edit_button = nullptr;
		Button *remove_button = nullptr;
		String prop_name;
		String key_name;

		void set_index(int in_idx_arg) {
			index = in_idx_arg;
			prop_name = object->get_property_name_for_index(in_idx_arg);
			key_name = object->get_key_name_for_index(in_idx_arg);
			update_prop_or_index();
		}

		void set_prop(EditorProperty *in_prop) {
			prop->add_sibling(in_prop);
			prop->queue_destroy();
			prop = in_prop;
			update_prop_or_index();
		}

		void set_key_prop(EditorProperty *in_prop) {
			if (prop_key) {
				prop_key->add_sibling(in_prop);
				prop_key->queue_destroy();
				prop_key = in_prop;
				update_prop_or_index();
			}
		}

		void update_prop_or_index() {
			prop->set_object_and_property(object.ptr(), prop_name);
			if (prop_key) {
				prop_key->set_object_and_property(object.ptr(), key_name);
			} else {
				prop->set_label(object->get_label_for_index(index));
			}
		}
	};

	EditorVariantTypePopupMenu *change_type = nullptr;
	bool updating = false;

	bool preview_value = false;
	Ref<EditorPropertyDictionaryObject> object;
	int page_length = 20;
	int page_index = 0;
	int changing_type_index = EditorPropertyDictionaryObject::NOT_CHANGING_TYPE;
	Button *edit = nullptr;
	PanelContainer *container = nullptr;
	VBoxContainer *property_vbox = nullptr;
	PanelContainer *add_panel = nullptr;
	Button *button_add_item = nullptr;
	EditorPaginator *paginator = nullptr;
	LocalVector<Slot> slots;
	void _create_new_property_slot(int in_idx_arg);

	void _page_changed(int in_page);
	void _edit_pressed();
	void _property_changed(const String &in_property, Variant in_value, const String &in_name_arg = "", bool in_changing = false);
	void _resource_selected(const String &in_path, Ref<Resource> in_resource);
	void _change_type(Object *in_button, int in_slot_index);
	void _change_type_menu(int in_index);

	void _add_key_value();
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);
	void _remove_pressed(int in_slot_index);

	Variant::Type key_subtype;
	PropertyHint key_subtype_hint;
	String key_subtype_hint_string;
	Variant::Type value_subtype;
	PropertyHint value_subtype_hint;
	String value_subtype_hint_string;
	void initialize_dictionary(Variant &in_dictionary);

protected:
	void _notification(int in_what);

public:
	void setup(PropertyHint in_hint, const String &in_hint_string = "");
	void set_preview_value(bool in_preview_value);
	virtual void make_passthrough(bool in_passthrough) override;
	virtual void update_property() override;
	virtual void update_properties_recursive() override;
	virtual bool is_colored(ColorationMode in_mode) override;
	EditorPropertyDictionary();
};

class EditorPropertyLocalizableString : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyLocalizableString, EditorProperty);

	EditorLocaleDialog *locale_select = nullptr;

	bool updating;

	Ref<EditorPropertyDictionaryObject> object;
	int page_length = 20;
	int page_index = 0;
	Button *edit = nullptr;
	MarginContainer *container = nullptr;
	VBoxContainer *property_vbox = nullptr;
	EditorSpinSlider *size_slider = nullptr;
	Button *button_add_item = nullptr;
	EditorPaginator *paginator = nullptr;

	void _page_changed(int in_page);
	void _edit_pressed();
	void _remove_item(Object *in_button, int in_index);
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false);

	void _add_locale_popup();
	void _add_locale(const String &in_locale);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);

public:
	virtual void update_property() override;
	EditorPropertyLocalizableString();
};

/**************************************************************************/
/*  editor_property_array.h                                               */

#pragma once

#include "editor/inspector/collection_property_rules.h"
#include "editor/inspector/editor_collection_proxies.h"
#include "editor/inspector/editor_inspector.h"

class Button;
class EditorSpinSlider;
class EditorVariantTypePopupMenu;

// Edits an array or a packed array, one page of elements at a time.
class EditorPropertyArray : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyArray, EditorProperty);

	// The row that shows one element of the current page.
	struct Slot {
		HBoxContainer *container = nullptr;
		EditorProperty *prop = nullptr;
		Button *reorder_button = nullptr;
		// Elements of an untyped array can change type. Those of a typed one can only be removed.
		Button *edit_button = nullptr;
		Button *remove_button = nullptr;
		int index = -1;
		Variant::Type type = Variant::VARIANT_MAX;
		bool as_id = false;
	};

	// The widgets under the header. They only exist while the property is unfolded.
	struct Body {
		PanelContainer *panel = nullptr;
		EditorSpinSlider *size_slider = nullptr;
		VBoxContainer *rows = nullptr;
		Button *add_button = nullptr;
		EditorPaginator *paginator = nullptr;
	};

	Button *edit = nullptr;
	EditorVariantTypePopupMenu *change_type = nullptr;
	Body body;
	LocalVector<Slot> slots;
	int page_length = 20;
	int page_index = 0;
	// Set from a type change until the changed row has taken focus back.
	int changing_type_index = EditorPropertyArrayObject::NOT_CHANGING_TYPE;

	// A copy of the row under the mouse while the user drags it.
	Slot reorder_slot;
	int reorder_target = -1;
	float reorder_travel = 0.0f;

	Variant::Type array_type = Variant::NIL;
	collection_rules::ElementType subtype;
	bool preview_value = false;
	bool dropping = false;

	[[nodiscard]] bool _is_typed() const;
	[[nodiscard]] collection_rules::Labels _type_labels() const;
	void _initialize_array(Variant &io_array) const;
	void _show_summary(const Variant &in_array, const collection_rules::Labels &in_labels, int in_size);

	void _build_body();
	void _build_size_row(Control *in_parent);
	void _build_add_button(Control *in_parent);
	void _close_body();

	void _add_slot();
	void _bind_slot(Slot &io_slot, int in_index);
	void _refresh_slot(Slot &io_slot, const Variant &in_array, int in_size);
	void _replace_editor(Slot &io_slot);
	void _update_slots_size();
	void _page_changed(int in_page);

	void _reorder_button_down(int in_slot_index);
	void _reorder_button_gui_input(const Ref<InputEvent> &in_event);
	void _reorder_button_up();
	void _drag_row(float in_mouse_travel);
	void _move_dragged_row(int in_direction);
	void _commit_reorder();
	void _renumber_around_dragged(int in_page);

	[[nodiscard]] String _allowed_types() const;
	[[nodiscard]] bool _is_drop_valid(const Dictionary &in_drag_data) const;
	[[nodiscard]] bool _are_nodes_allowed(const Array &in_paths) const;
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	void _append_nodes(Variant &io_array, const Array &in_paths);
	void _set_drop_highlight(bool in_enabled);
	void _draw_drop_outline(Button *in_button);

	void _edit_pressed();
	void _length_changed(double in_length);
	void _property_changed(const String &in_property, Variant in_value, const String &in_name_arg = "", bool in_changing = false);
	void _change_type(Object *in_button, int in_slot_index);
	void _change_type_menu(int in_index);
	void _remove_pressed(int in_slot_index);
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);
	void _resource_selected(const String &in_path, Ref<Resource> in_resource);

protected:
	Ref<EditorPropertyArrayObject> object;
	bool updating = false;

	void _notification(int in_what);
	virtual void _add_element();

public:
	EditorPropertyArray();
	void setup(Variant::Type in_array_type, const String &in_hint_string = "");
	// A preview shows the contents in the header, for arrays used as dictionary keys.
	void set_preview_value(bool in_preview_value) { preview_value = in_preview_value; }

	virtual void update_property() override;
	virtual void make_passthrough(bool in_passthrough) override;
	virtual void update_properties_recursive() override;
	virtual bool is_colored(ColorationMode in_mode) override;
};

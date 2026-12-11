/**************************************************************************/
/*  editor_quick_open_dialog.h                                            */

#pragma once

#include "scene/ui/dialogs.h"

class LineEdit;
class QuickOpenResultContainer;

// Finds a file by name, to open it or to put it in a property.
class EditorQuickOpenDialog : public AcceptDialog {
	ORBLIT_CLASS(EditorQuickOpenDialog, AcceptDialog);

public:
	EditorQuickOpenDialog();

	// The callback gets the path of the picked file. With type switching, the quick open shortcuts
	// change what is listed while the dialog is up.
	void popup_dialog(const Vector<StringName> &in_base_types, const Callable &in_item_selected_callback, bool in_allow_type_switching = false);
	// As popup_dialog(), and the property shows the selection while the dialog is up.
	void popup_dialog_for_property(const Vector<StringName> &in_base_types, Object *in_obj, const StringName &in_path, const Callable &in_item_selected_callback);

protected:
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	virtual void ok_pressed() override;
	virtual void cancel_pressed() override;

	void selection_changed();
	void item_pressed(bool in_double_click);

private:
	LineEdit *search_box = nullptr;
	QuickOpenResultContainer *container = nullptr;

	Callable item_selected_callback;
	bool allow_type_switching = false;
	bool is_cycling_items = false;

	// Set only while the dialog picks for a property.
	Object *property_object = nullptr;
	StringName property_path;
	Variant initial_property_value;
	bool initial_selection_performed = false;

	[[nodiscard]] static String get_dialog_title(const Vector<StringName> &in_base_types);
	[[nodiscard]] static StringName get_shortcut_base_type(const Ref<InputEvent> &in_event);

	void _build_search_box(Control *in_parent);
	void _finish_dialog_setup(const Vector<StringName> &in_base_types);
	void _search_box_text_changed(const String &in_query);
	void _cycle_or_switch(const StringName &in_base_type);

	[[nodiscard]] bool _is_instant_preview_active() const;
	[[nodiscard]] bool _would_contain_itself(const Ref<Resource> &in_resource) const;
	void preview_property();
	void update_property();
	// Writes the property without adding an undo step.
	void _write_property(const Variant &in_value);
};

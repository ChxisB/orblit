/**************************************************************************/
/*  theme_type_editor_actions.cpp                                         */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/scene/ui/theme_item_rules.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

void ThemeTypeEditor::_update_add_button(const String &in_text, LineEdit *in_for_edit) {
	Button *add_button = Object::cast_to<Button>(in_for_edit->get_meta("button"));
	add_button->set_disabled(in_text.strip_edges().is_empty());
}

void ThemeTypeEditor::_commit_new_item(const char *in_action_name, Theme::DataType in_data_type, const String &in_item_name, const Variant &in_value) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR(in_action_name));
	undo_redo->add_do_method(edited_theme.ptr(), ThemeItemRules::get_method_name("set", in_data_type), in_item_name, edited_type, in_value);
	undo_redo->add_undo_method(edited_theme.ptr(), ThemeItemRules::get_method_name("clear", in_data_type), in_item_name, edited_type);

	// An empty pinned stylebox looks the same as the new empty one, so the undo drops the pin.
	if (in_data_type == Theme::DATA_TYPE_STYLEBOX && is_stylebox_pinned(Ref<StyleBox>())) {
		undo_redo->add_undo_method(this, "_unpin_leading_stylebox");
	}

	undo_redo->commit_action();
}

void ThemeTypeEditor::_item_add_cbk(int in_data_type, Control *in_control) {
	LineEdit *name_edit = Object::cast_to<LineEdit>(in_control);
	const String typed_name = name_edit->get_text().strip_edges();
	if (typed_name.is_empty()) {
		return;
	}

	const Theme::DataType data_type = (Theme::DataType)in_data_type;
	_commit_new_item(TTRC("Add Theme Item"), data_type, typed_name.validate_ascii_identifier(), ThemeItemRules::get_empty_value(data_type));

	name_edit->set_text("");
	_update_add_button("", name_edit);
}

void ThemeTypeEditor::_item_add_lineedit_cbk(String in_value, int in_data_type, Control *in_control) {
	_item_add_cbk(in_data_type, in_control);
}

void ThemeTypeEditor::_item_override_cbk(int in_data_type, String in_item_name) {
	const Theme::DataType data_type = (Theme::DataType)in_data_type;

	// A second click on the button must not override the item again.
	if (edited_theme->has_theme_item_nocheck(data_type, in_item_name, edited_type)) {
		return;
	}

	const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();
	_commit_new_item(TTRC("Override Theme Item"), data_type, in_item_name, ThemeItemRules::get_override_value(default_theme.ptr(), data_type, in_item_name, edited_type));
}

void ThemeTypeEditor::_item_remove_cbk(int in_data_type, String in_item_name) {
	const Theme::DataType data_type = (Theme::DataType)in_data_type;

	// A second click on the button must not remove the item again.
	if (!edited_theme->has_theme_item_nocheck(data_type, in_item_name, edited_type)) {
		return;
	}

	const bool is_stylebox = data_type == Theme::DATA_TYPE_STYLEBOX;
	const Ref<StyleBox> removed_stylebox = is_stylebox ? edited_theme->get_stylebox(in_item_name, edited_type) : Ref<StyleBox>();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Theme Item"));
	undo_redo->add_do_method(edited_theme.ptr(), ThemeItemRules::get_method_name("clear", data_type), in_item_name, edited_type);
	undo_redo->add_undo_method(edited_theme.ptr(), ThemeItemRules::get_method_name("set", data_type), in_item_name, edited_type, ThemeItemRules::get_undo_value(edited_theme.ptr(), data_type, in_item_name, edited_type));

	if (is_stylebox && is_stylebox_pinned(removed_stylebox)) {
		undo_redo->add_do_method(this, "_unpin_leading_stylebox");
		undo_redo->add_undo_method(this, "_pin_leading_stylebox", in_item_name, removed_stylebox);
	}

	undo_redo->commit_action();
}

void ThemeTypeEditor::_show_rename_row(Control *in_name_container, bool in_renaming) {
	// The children are the label, the edit and four buttons. The edit and the last two buttons belong to renaming.
	const bool shown_while_renaming[] = { false, true, false, false, true, true };
	for (int slot = 0; slot < 6; slot++) {
		Object::cast_to<Control>(in_name_container->get_child(slot))->set_visible(shown_while_renaming[slot] == in_renaming);
	}
}

void ThemeTypeEditor::_item_rename_cbk(String in_item_name, Control *in_control) {
	Object::cast_to<LineEdit>(in_control->get_child(1))->set_text(in_item_name);
	_show_rename_row(in_control, true);
}

void ThemeTypeEditor::_item_rename_canceled(Control *in_control) {
	_show_rename_row(in_control, false);
}

void ThemeTypeEditor::_item_rename_confirmed(int in_data_type, String in_item_name, Control *in_control) {
	const String typed_name = Object::cast_to<LineEdit>(in_control->get_child(1))->get_text().strip_edges();
	if (typed_name.is_empty()) {
		return;
	}

	const String new_name = typed_name.validate_ascii_identifier();
	if (new_name == in_item_name) {
		_item_rename_canceled(in_control);
		return;
	}

	const Theme::DataType data_type = (Theme::DataType)in_data_type;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Theme Item"));
	undo_redo->add_do_method(edited_theme.ptr(), ThemeItemRules::get_method_name("rename", data_type), in_item_name, new_name, edited_type);
	undo_redo->add_undo_method(edited_theme.ptr(), ThemeItemRules::get_method_name("rename", data_type), new_name, in_item_name, edited_type);

	// The pin follows its item to the new name, and goes back with it on undo.
	if (data_type == Theme::DATA_TYPE_STYLEBOX && leading_stylebox.pinned && leading_stylebox.item_name == in_item_name) {
		undo_redo->add_do_method(this, "_pin_leading_stylebox", new_name, leading_stylebox.stylebox);
		undo_redo->add_undo_method(this, "_pin_leading_stylebox", in_item_name, leading_stylebox.stylebox);
	}

	undo_redo->commit_action();
}

void ThemeTypeEditor::_item_rename_entered(String in_value, int in_data_type, String in_item_name, Control *in_control) {
	_item_rename_confirmed(in_data_type, in_item_name, in_control);
}

void ThemeTypeEditor::_record_item_change(const char *in_action_name, Theme::DataType in_data_type, const String &in_item_name, const Variant &in_value, UndoRedo::MergeMode in_merge_mode) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR(in_action_name), in_merge_mode);

	undo_redo->add_do_method(edited_theme.ptr(), ThemeItemRules::get_method_name("set", in_data_type), in_item_name, edited_type, in_value);
	if (ThemeItemRules::undo_clears_item(edited_theme.ptr(), in_data_type, in_item_name, edited_type)) {
		undo_redo->add_undo_method(edited_theme.ptr(), ThemeItemRules::get_method_name("clear", in_data_type), in_item_name, edited_type);
	} else {
		undo_redo->add_undo_method(edited_theme.ptr(), ThemeItemRules::get_method_name("set", in_data_type), in_item_name, edited_type, ThemeItemRules::get_undo_value(edited_theme.ptr(), in_data_type, in_item_name, edited_type));
	}

	if (in_data_type == Theme::DATA_TYPE_STYLEBOX) {
		undo_redo->add_do_method(this, "_change_pinned_stylebox");
		undo_redo->add_undo_method(this, "_change_pinned_stylebox");
	}

	// Pickers show the new resource only after the rebuild, which must not run inside the picker's own signal.
	if (ThemeItemRules::is_resource_kind(in_data_type)) {
		undo_redo->add_do_method(this, CoreStringName(call_deferred), "_update_type_items");
		undo_redo->add_undo_method(this, CoreStringName(call_deferred), "_update_type_items");
	}

	undo_redo->commit_action();
}

void ThemeTypeEditor::_color_item_changed(Color in_value, String in_item_name) {
	_record_item_change(TTRC("Set Color Item in Theme"), Theme::DATA_TYPE_COLOR, in_item_name, in_value, UndoRedo::MERGE_ENDS);
}

void ThemeTypeEditor::_constant_item_changed(float in_value, String in_item_name) {
	_record_item_change(TTRC("Set Constant Item in Theme"), Theme::DATA_TYPE_CONSTANT, in_item_name, in_value, UndoRedo::MERGE_DISABLE);
}

void ThemeTypeEditor::_font_size_item_changed(float in_value, String in_item_name) {
	_record_item_change(TTRC("Set Font Size Item in Theme"), Theme::DATA_TYPE_FONT_SIZE, in_item_name, in_value, UndoRedo::MERGE_DISABLE);
}

void ThemeTypeEditor::_edit_resource_item(Ref<Resource> in_resource, bool in_edit) {
	EditorNode::get_singleton()->edit_resource(in_resource);
}

void ThemeTypeEditor::_font_item_changed(Ref<Font> in_value, String in_item_name) {
	_record_item_change(TTRC("Set Font Item in Theme"), Theme::DATA_TYPE_FONT, in_item_name, in_value, UndoRedo::MERGE_DISABLE);
}

void ThemeTypeEditor::_icon_item_changed(Ref<Texture2D> in_value, String in_item_name) {
	_record_item_change(TTRC("Set Icon Item in Theme"), Theme::DATA_TYPE_ICON, in_item_name, in_value, UndoRedo::MERGE_DISABLE);
}

void ThemeTypeEditor::_stylebox_item_changed(Ref<StyleBox> in_value, String in_item_name) {
	_record_item_change(TTRC("Set Stylebox Item in Theme"), Theme::DATA_TYPE_STYLEBOX, in_item_name, in_value, UndoRedo::MERGE_DISABLE);
}

void ThemeTypeEditor::_sound_item_changed(Ref<AudioStream> in_value, String in_item_name) {
	_record_item_change(TTRC("Set Sound Item in Theme"), Theme::DATA_TYPE_SOUND, in_item_name, in_value, UndoRedo::MERGE_DISABLE);
}

void ThemeTypeEditor::_stop_following_leader() {
	if (leading_stylebox.stylebox.is_valid()) {
		leading_stylebox.stylebox->disconnect_changed(member_callable(this, &ThemeTypeEditor::_update_stylebox_from_leading));
	}
}

void ThemeTypeEditor::_follow_leader(const Ref<StyleBox> &in_stylebox) {
	// The copy is the baseline that shows which properties the user changed since the last spread.
	leading_stylebox.stylebox = in_stylebox;
	leading_stylebox.ref_stylebox = in_stylebox.is_valid() ? in_stylebox->duplicate() : Ref<Resource>();

	if (in_stylebox.is_valid()) {
		in_stylebox->connect_changed(member_callable(this, &ThemeTypeEditor::_update_stylebox_from_leading));
	}
}

void ThemeTypeEditor::_change_pinned_stylebox() {
	_stop_following_leader();
	if (leading_stylebox.pinned) {
		_follow_leader(edited_theme->get_stylebox(leading_stylebox.item_name, edited_type));
	}
}

void ThemeTypeEditor::_on_pin_leader_button_pressed(Control *in_editor_arg, String in_item_name) {
	Ref<StyleBox> picked_stylebox;
	EditorResourcePicker *picker = Object::cast_to<EditorResourcePicker>(in_editor_arg);
	if (picker) {
		picked_stylebox = picker->get_edited_resource();
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Pin Stylebox"));
	undo_redo->add_do_method(this, "_pin_leading_stylebox", in_item_name, picked_stylebox);
	if (leading_stylebox.pinned) {
		undo_redo->add_undo_method(this, "_pin_leading_stylebox", leading_stylebox.item_name, leading_stylebox.stylebox);
	} else {
		undo_redo->add_undo_method(this, "_unpin_leading_stylebox");
	}
	undo_redo->commit_action();
}

void ThemeTypeEditor::_pin_leading_stylebox(String in_item_name, Ref<StyleBox> in_stylebox) {
	_stop_following_leader();

	leading_stylebox = LeadingStylebox();
	leading_stylebox.pinned = true;
	leading_stylebox.item_name = in_item_name;
	_follow_leader(in_stylebox);

	_update_type_items();
}

void ThemeTypeEditor::_on_unpin_leader_button_pressed() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Unpin Stylebox"));
	undo_redo->add_do_method(this, "_unpin_leading_stylebox");
	undo_redo->add_undo_method(this, "_pin_leading_stylebox", leading_stylebox.item_name, leading_stylebox.stylebox);
	undo_redo->commit_action();
}

void ThemeTypeEditor::_unpin_leading_stylebox() {
	_stop_following_leader();
	leading_stylebox = LeadingStylebox();

	_update_type_items();
}

List<Ref<StyleBox>> ThemeTypeEditor::_collect_leader_siblings() const {
	List<StringName> names;
	edited_theme->get_stylebox_list(edited_type, &names);

	List<Ref<StyleBox>> siblings;
	for (const StringName &name : names) {
		const Ref<StyleBox> candidate = edited_theme->get_stylebox(name, edited_type);

		// One stylebox can serve several items, and the leader is not its own sibling.
		if (candidate != leading_stylebox.stylebox && candidate->get_class() == leading_stylebox.stylebox->get_class()) {
			siblings.push_back(candidate);
		}
	}
	return siblings;
}

void ThemeTypeEditor::_spread_leader_changes(const List<Ref<StyleBox>> &in_siblings) {
	List<PropertyInfo> properties;
	leading_stylebox.stylebox->get_property_list(&properties);

	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}

		const Variant current = leading_stylebox.stylebox->get(property.name);
		if (current == leading_stylebox.ref_stylebox->get(property.name)) {
			continue;
		}

		for (const Ref<StyleBox> &sibling : in_siblings) {
			sibling->set(property.name, current);
		}
	}
}

void ThemeTypeEditor::_update_stylebox_from_leading() {
	if (!leading_stylebox.pinned || leading_stylebox.stylebox.is_null()) {
		return;
	}
	RETURN_IF_MSG(edited_theme.is_null(), "Leading stylebox does not have an edited theme to update");

	// The theme tells its users about every property it changes. Hold that back until the whole spread is done.
	edited_theme->_freeze_change_propagation();

	_spread_leader_changes(_collect_leader_siblings());
	leading_stylebox.ref_stylebox = leading_stylebox.stylebox->duplicate();

	// One report now covers all the changes.
	edited_theme->_unfreeze_and_propagate_changes();
}

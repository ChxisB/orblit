/**************************************************************************/
/*  theme_item_editor_dialog.cpp                                          */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/scene/ui/theme_item_rules.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_bar.h"
#include "scene/ui/tab_container.h"

#include <iterator>

namespace {

// The texts that differ between the kinds of items. The rows follow the order of Theme::DataType.
struct KindTexts {
	const char *add_tip;
	const char *add_title;
	const char *rename_title;
	const char *remove_all_tip;
};

const KindTexts kind_texts[] = {
	{ TTRC("Add Color Item"), TTRC("Add Color Item"), TTRC("Rename Color Item"), TTRC("Remove All Color Items") },
	{ TTRC("Add Constant Item"), TTRC("Add Constant Item"), TTRC("Rename Constant Item"), TTRC("Remove All Constant Items") },
	{ TTRC("Add Font Item"), TTRC("Add Font Item"), TTRC("Rename Font Item"), TTRC("Remove All Font Items") },
	{ TTRC("Add Font Size Item"), TTRC("Add Font Size Item"), TTRC("Rename Font Size Item"), TTRC("Remove All Font Size Items") },
	{ TTRC("Add Icon Item"), TTRC("Add Icon Item"), TTRC("Rename Icon Item"), TTRC("Remove All Icon Items") },
	{ TTRC("Add StyleBox Item"), TTRC("Add Stylebox Item"), TTRC("Rename Stylebox Item"), TTRC("Remove All StyleBox Items") },
	{ TTRC("Add Sound Item"), TTRC("Add Sound Item"), TTRC("Rename Sound Item"), TTRC("Remove All Sound Items") },
};
static_assert(std::size(kind_texts) == Theme::DATA_TYPE_MAX, "Every theme data type needs its texts.");

} // namespace

void ThemeItemEditorDialog::ok_pressed() {
	const bool has_pending_import = import_default_theme_items->has_selected_items() || import_editor_theme_items->has_selected_items() || import_other_theme_items->has_selected_items();
	if (!has_pending_import) {
		hide();
		return;
	}

	// Closing would drop the ticked imports, so ask first.
	confirm_closing_dialog->set_text(TTRC("Import Items tab has some items selected. Selection will be lost upon closing this window.\nClose anyway?"));
	confirm_closing_dialog->popup_centered(Size2(380, 120) * EDSCALE);
}

void ThemeItemEditorDialog::_close_dialog() {
	hide();
}

// Every opening starts from the current state of the theme.
void ThemeItemEditorDialog::_dialog_about_to_show() {
	RETURN_IF_MSG(edited_theme.is_null(), "Invalid state of the Theme Editor; the Theme resource is missing.");

	_update_edit_types();

	// The default and editor themes come with the engine. The third tab waits for a theme file.
	ThemeItemImportTree *const import_trees[] = { import_default_theme_items, import_editor_theme_items, import_other_theme_items };
	const Ref<Theme> base_themes[] = { ThemeDB::get_singleton()->get_default_theme(), EditorNode::get_singleton()->get_editor_theme(), Ref<Theme>() };
	for (int tab = 0; tab < 3; tab++) {
		import_trees[tab]->set_edited_theme(edited_theme);
		if (tab < 2) {
			import_trees[tab]->set_base_theme(base_themes[tab]);
		}
		import_trees[tab]->reset_item_tree();
	}
}

void ThemeItemEditorDialog::_update_edit_types() {
	List<StringName> theme_types;
	edited_theme->get_type_list(&theme_types);
	theme_types.sort_custom<StringName::AlphCompare>();

	// The list is rebuilt from scratch, and the root row stays hidden.
	edit_type_list->clear();
	TreeItem *list_root = edit_type_list->create_item();

	TreeItem *kept_row = nullptr;
	for (const StringName &type : theme_types) {
		TreeItem *list_item = edit_type_list->create_item(list_root);
		list_item->set_text(0, type);
		list_item->set_metadata(0, type);
		list_item->set_editable(0, true);
		list_item->set_icon(0, get_theme_type_icon(type, get_editor_theme_icon(CACHED_NAME("NodeDisabled"))));
		list_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), TYPES_TREE_REMOVE_ITEM, false, TTRC("Remove Type"));

		if (type == edited_item_type) {
			kept_row = list_item;
		}
	}

	// The type that was open may be gone. Then the first one takes its place.
	if (kept_row) {
		kept_row->select(0);
	} else {
		edited_item_type = "";
		const bool has_rows = list_root->get_child_count() > 0;
		if (has_rows) {
			list_root->get_child(0)->select(0);
		}
	}

	TreeItem *selected_item = edit_type_list->get_selected();
	for (Button *add_button : edit_items_add_buttons) {
		add_button->set_disabled(!selected_item);
	}
	for (Button *remove_button : { edit_items_remove_class, edit_items_remove_custom, edit_items_remove_all }) {
		remove_button->set_disabled(!selected_item);
	}

	if (selected_item) {
		edit_items_message->set_text("");
		edit_items_message->hide();
	} else {
		edit_items_message->set_text(TTRC("Select a theme type from the list to edit its items.\nYou can add a custom type or import a type with its items from another theme."));
		edit_items_message->show();
	}

	_update_edit_item_tree(selected_item ? selected_item->get_text(0) : String());
}

void ThemeItemEditorDialog::_edited_type_selected() {
	_update_edit_item_tree(edit_type_list->get_selected()->get_text(0));
}

void ThemeItemEditorDialog::_edited_type_edited() {
	TreeItem *edited_row = edit_type_list->get_selected();
	const String new_type_name = Theme::validate_type_name(edited_row->get_text(0));
	const String old_type_name = edited_row->get_metadata(0);

	List<StringName> theme_types;
	edited_theme->get_type_list(&theme_types);
	const bool name_taken = theme_types.find(new_type_name) != nullptr;
	if (old_type_name == new_type_name || name_taken) {
		edited_row->set_text(0, old_type_name);
		return;
	}

	// The list is rebuilt after the rename, but the row should not show the old name meanwhile.
	edited_row->set_text(0, new_type_name);
	edited_row->set_metadata(0, new_type_name);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Theme Type"));
	add_theme_type_rename(undo_redo, *edited_theme, old_type_name, new_type_name);

	// Updating the item tree also stores the name in `edited_item_type`.
	undo_redo->add_do_method(this, "_update_edit_item_tree", new_type_name);
	undo_redo->add_undo_method(this, "_update_edit_item_tree", old_type_name);
	undo_redo->add_do_method(this, "_update_edit_types");
	undo_redo->add_undo_method(this, "_update_edit_types");
	undo_redo->commit_action();
}

void ThemeItemEditorDialog::_edited_type_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	if (in_button == MouseButton::LEFT && item && in_id_arg == TYPES_TREE_REMOVE_ITEM) {
		_remove_theme_type(item->get_text(0));
	}
}

void ThemeItemEditorDialog::_update_edit_item_tree(String in_item_type) {
	edited_item_type = in_item_type;

	edit_items_tree->clear();
	TreeItem *root = edit_items_tree->create_item();

	bool has_any_items = false;
	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		const Theme::DataType data_type = (Theme::DataType)slot;

		List<StringName> names;
		edited_theme->get_theme_item_list(data_type, in_item_type, &names);
		if (names.is_empty()) {
			continue;
		}
		has_any_items = true;

		TreeItem *group_row = edit_items_tree->create_item(root);
		group_row->set_metadata(0, slot);
		group_row->set_icon(0, get_editor_theme_icon(StringName(ThemeItemRules::get_icon_name(data_type))));
		group_row->set_text(0, ThemeItemRules::get_group_title(data_type));
		group_row->add_button(0, get_editor_theme_icon(CACHED_NAME("Clear")), ITEMS_TREE_REMOVE_DATA_TYPE, false, kind_texts[slot].remove_all_tip);

		names.sort_custom<StringName::AlphCompare>();
		for (const StringName &name : names) {
			TreeItem *item_row = edit_items_tree->create_item(group_row);
			item_row->set_text(0, name);
			item_row->add_button(0, get_editor_theme_icon(CACHED_NAME("Edit")), ITEMS_TREE_RENAME_ITEM, false, TTRC("Rename Item"));
			item_row->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), ITEMS_TREE_REMOVE_ITEM, false, TTRC("Remove Item"));
		}
	}

	// A selected type without items gets a hint on how to fill it.
	if (!edit_type_list->get_selected()) {
		return;
	}
	if (has_any_items) {
		edit_items_message->set_text("");
		edit_items_message->hide();
		return;
	}
	edit_items_message->set_text(TTRC("This theme type is empty.\nAdd more items to it manually or by importing from another theme."));
	edit_items_message->show();
}

void ThemeItemEditorDialog::_item_tree_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	if (in_button != MouseButton::LEFT || !item) {
		return;
	}

	if (in_id_arg == ITEMS_TREE_REMOVE_DATA_TYPE) {
		_remove_data_type_items((Theme::DataType)(int)item->get_metadata(0), edited_item_type);
		return;
	}

	const String item_name = item->get_text(0);
	const Theme::DataType data_type = (Theme::DataType)(int)item->get_parent()->get_metadata(0);
	if (in_id_arg == ITEMS_TREE_RENAME_ITEM) {
		_open_rename_theme_item_dialog(data_type, item_name);
		_update_edit_item_tree(edited_item_type);
	} else if (in_id_arg == ITEMS_TREE_REMOVE_ITEM) {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Remove Theme Item"));
		undo_redo->add_do_method(*edited_theme, "clear_theme_item", data_type, item_name, edited_item_type);
		undo_redo->add_undo_method(*edited_theme, "set_theme_item", data_type, item_name, edited_item_type, edited_theme->get_theme_item(data_type, item_name, edited_item_type));
		undo_redo->add_do_method(this, "_update_edit_item_tree", edited_item_type);
		undo_redo->add_undo_method(this, "_update_edit_item_tree", edited_item_type);
		undo_redo->commit_action();
	}
}

void ThemeItemEditorDialog::_add_theme_type() {
	const String new_type_name = Theme::validate_type_name(edit_add_type_value->get_text());
	edit_add_type_value->clear();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Theme Type"));
	undo_redo->add_do_method(*edited_theme, "add_type", new_type_name);
	undo_redo->add_undo_method(*edited_theme, "remove_type", new_type_name);
	undo_redo->add_do_method(this, "_update_edit_types");
	undo_redo->add_undo_method(this, "_update_edit_types");
	undo_redo->commit_action();
}

void ThemeItemEditorDialog::_add_theme_item(Theme::DataType in_data_type, const String &in_item_name, const String &in_item_type) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Theme Item"));

	if (in_data_type != Theme::DATA_TYPE_MAX) {
		undo_redo->add_do_method(*edited_theme, ThemeItemRules::get_method_name("set", in_data_type), in_item_name, in_item_type, ThemeItemRules::get_empty_value(in_data_type));
		undo_redo->add_undo_method(*edited_theme, ThemeItemRules::get_method_name("clear", in_data_type), in_item_name, in_item_type);
	}
	// A pinned stylebox has to be released when its creation is undone.
	if (in_data_type == Theme::DATA_TYPE_STYLEBOX && theme_type_editor->is_stylebox_pinned(edited_theme->get_stylebox(in_item_name, in_item_type))) {
		undo_redo->add_undo_method(theme_type_editor, "_unpin_leading_stylebox");
	}

	undo_redo->add_do_method(this, "_update_edit_item_tree", edited_item_type);
	undo_redo->add_undo_method(this, "_update_edit_item_tree", edited_item_type);
	undo_redo->commit_action();
}

void ThemeItemEditorDialog::_remove_theme_type(const String &in_theme_type) {
	const Ref<Theme> old_snapshot = edited_theme->duplicate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Theme Type"));
	undo_redo->add_do_method(*edited_theme, "remove_type", in_theme_type);
	// Merging cannot bring back a type without items, so the type is added by hand first.
	undo_redo->add_undo_method(*edited_theme, "add_type", in_theme_type);
	undo_redo->add_undo_method(*edited_theme, "merge_with", old_snapshot);
	undo_redo->add_do_method(this, "_update_edit_types");
	undo_redo->add_undo_method(this, "_update_edit_types");
	undo_redo->commit_action();
}

void ThemeItemEditorDialog::_apply_item_removal(const String &in_action_name, const Vector<ThemeItemRules::ItemRef> &in_items) {
	const Ref<Theme> old_snapshot = edited_theme->duplicate();
	const Ref<Theme> new_snapshot = edited_theme->duplicate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action_name);

	for (const ThemeItemRules::ItemRef &item : in_items) {
		new_snapshot->clear_theme_item(item.data_type, item.name, edited_item_type);

		// A stylebox that is pinned in the type editor is released and pinned again on undo.
		if (item.data_type == Theme::DATA_TYPE_STYLEBOX && theme_type_editor->is_stylebox_pinned(edited_theme->get_stylebox(item.name, edited_item_type))) {
			undo_redo->add_do_method(theme_type_editor, "_unpin_leading_stylebox");
			undo_redo->add_undo_method(theme_type_editor, "_pin_leading_stylebox", item.name, edited_theme->get_stylebox(item.name, edited_item_type));
		}
	}

	undo_redo->add_do_method(*edited_theme, "clear");
	undo_redo->add_do_method(*edited_theme, "merge_with", new_snapshot);
	undo_redo->add_undo_method(*edited_theme, "merge_with", old_snapshot);
	undo_redo->add_do_method(this, "_update_edit_item_tree", edited_item_type);
	undo_redo->add_undo_method(this, "_update_edit_item_tree", edited_item_type);
	undo_redo->commit_action();
}

void ThemeItemEditorDialog::_remove_data_type_items(Theme::DataType in_data_type, String in_item_type) {
	_apply_item_removal(TTR("Remove Data Type Items From Theme"), ThemeItemRules::list_items_of_kind(edited_theme.ptr(), in_item_type, in_data_type));
}

void ThemeItemEditorDialog::_remove_class_items() {
	_apply_item_removal(TTR("Remove Class Items From Theme"), ThemeItemRules::list_class_items(edited_theme.ptr(), ThemeDB::get_singleton()->get_default_theme().ptr(), edited_item_type));
}

void ThemeItemEditorDialog::_remove_custom_items() {
	_apply_item_removal(TTR("Remove Custom Items From Theme"), ThemeItemRules::list_custom_items(edited_theme.ptr(), ThemeDB::get_singleton()->get_default_theme().ptr(), edited_item_type));
}

void ThemeItemEditorDialog::_remove_all_items() {
	_apply_item_removal(TTR("Remove All Items From Theme"), ThemeItemRules::list_all_items(edited_theme.ptr(), edited_item_type));
}

void ThemeItemEditorDialog::_open_add_theme_item_dialog(int in_data_type) {
	RETURN_IF_BAD_INDEX_MSG(in_data_type, Theme::DATA_TYPE_MAX, "Theme item data type is out of bounds.");

	item_popup_mode = CREATE_THEME_ITEM;
	edit_item_data_type = (Theme::DataType)in_data_type;
	edit_theme_item_dialog->set_title(kind_texts[in_data_type].add_title);

	theme_item_name->clear();
	edit_theme_item_old_vb->hide();
	edit_theme_item_dialog->popup_centered(Size2(380, 110) * EDSCALE);
	theme_item_name->grab_focus();
}

void ThemeItemEditorDialog::_open_rename_theme_item_dialog(Theme::DataType in_data_type, String in_item_name) {
	RETURN_IF_BAD_INDEX_MSG(in_data_type, Theme::DATA_TYPE_MAX, "Theme item data type is out of bounds.");

	item_popup_mode = RENAME_THEME_ITEM;
	edit_item_data_type = in_data_type;
	edit_item_old_name = in_item_name;
	edit_theme_item_dialog->set_title(kind_texts[in_data_type].rename_title);

	edit_theme_item_old_vb->show();
	theme_item_old_name->set_text(in_item_name);
	theme_item_name->set_text(in_item_name);
	edit_theme_item_dialog->popup_centered(Size2(380, 140) * EDSCALE);
	// The field takes the focus only after the window is up.
	theme_item_name->grab_focus();
}

void ThemeItemEditorDialog::_confirm_edit_theme_item() {
	const String typed_name = theme_item_name->get_text().strip_edges().validate_ascii_identifier();

	if (item_popup_mode == CREATE_THEME_ITEM) {
		_add_theme_item(edit_item_data_type, typed_name, edited_item_type);
	} else if (item_popup_mode == RENAME_THEME_ITEM) {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Rename Theme Item"));
		undo_redo->add_do_method(*edited_theme, "rename_theme_item", edit_item_data_type, edit_item_old_name, typed_name, edited_item_type);
		undo_redo->add_undo_method(*edited_theme, "rename_theme_item", edit_item_data_type, typed_name, edit_item_old_name, edited_item_type);
		undo_redo->add_do_method(this, "_update_edit_item_tree", edited_item_type);
		undo_redo->add_undo_method(this, "_update_edit_item_tree", edited_item_type);
		undo_redo->commit_action();
	}

	// The dialog forgets what it was for, so the next opening starts clean.
	edit_item_old_name = "";
	edit_item_data_type = Theme::DATA_TYPE_MAX;
	item_popup_mode = ITEM_POPUP_MODE_MAX;
}

void ThemeItemEditorDialog::_edit_theme_item_gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}

	if (key->is_action_pressed(CACHED_NAME("ui_text_submit"), false, true)) {
		_confirm_edit_theme_item();
	} else if (!key->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		return;
	}
	// Both keys close the window, and the key must not reach the dialog behind it.
	edit_theme_item_dialog->hide();
	edit_theme_item_dialog->set_input_as_handled();
}

// The third import tab takes its items from a theme file that the user picks.
void ThemeItemEditorDialog::_open_select_another_theme() {
	// The file dialog answers through _select_another_theme_cbk.
	import_another_theme_dialog->popup_file_dialog();
}

void ThemeItemEditorDialog::_select_another_theme_cbk(const String &in_path) {
	const Ref<Theme> picked_theme = ResourceLoader::load(in_path);
	if (picked_theme.is_null()) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid file, not a Theme resource."));
		return;
	}
	if (picked_theme == edited_theme) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid file, same as the edited Theme resource."));
		return;
	}

	import_another_theme_value->set_text(in_path);
	import_other_theme_items->set_base_theme(picked_theme);
	import_other_theme_items->reset_item_tree();
}

void ThemeItemEditorDialog::_notification(int in_what) {
	if (in_what == NOTIFICATION_POSTINITIALIZE) {
		connect("about_to_popup", member_callable(this, &ThemeItemEditorDialog::_dialog_about_to_show));
		return;
	}
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}

	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		edit_items_add_buttons[slot]->set_button_icon(get_editor_theme_icon(StringName(ThemeItemRules::get_icon_name((Theme::DataType)slot))));
	}

	edit_items_remove_class->set_button_icon(get_editor_theme_icon(CACHED_NAME("Control")));
	edit_items_remove_custom->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeRemoveCustomItems")));
	edit_items_remove_all->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeRemoveAllItems")));
	edit_add_type_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	import_another_theme_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Folder")));
}

void ThemeItemEditorDialog::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_edit_types"), &ThemeItemEditorDialog::_update_edit_types);
	ClassRegistry::bind_method(D_METHOD("_update_edit_item_tree"), &ThemeItemEditorDialog::_update_edit_item_tree);
}

void ThemeItemEditorDialog::set_edited_theme(const Ref<Theme> &in_theme) {
	edited_theme = in_theme;
}

VBoxContainer *ThemeItemEditorDialog::_build_type_column() {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_custom_minimum_size(Size2(200.0, 0.0) * EDSCALE);

	Label *types_label = heap_new(Label);
	types_label->set_text(TTRC("Types:"));
	column->add_child(types_label);

	edit_type_list = heap_new(Tree);
	edit_type_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	edit_type_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	edit_type_list->set_columns(1);
	edit_type_list->set_hide_folding(true);
	edit_type_list->set_hide_root(true);
	column->add_child(edit_type_list);
	edit_type_list->connect(SCENE_NAME(item_selected), member_callable(this, &ThemeItemEditorDialog::_edited_type_selected));
	edit_type_list->connect("item_edited", member_callable(this, &ThemeItemEditorDialog::_edited_type_edited));
	edit_type_list->connect("button_clicked", member_callable(this, &ThemeItemEditorDialog::_edited_type_button_pressed));
	edit_type_list->set_theme_type_variation("TreeSecondary");

	Label *add_type_label = heap_new(Label);
	add_type_label->set_text(TTRC("Add Type:"));
	column->add_child(add_type_label);

	HBoxContainer *add_type_row = heap_new(HBoxContainer);
	column->add_child(add_type_row);
	edit_add_type_value = heap_new(LineEdit);
	edit_add_type_value->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	edit_add_type_value->connect(SCENE_NAME(text_submitted), member_callable(this, &ThemeItemEditorDialog::_add_theme_type).unbind(1));
	add_type_row->add_child(edit_add_type_value);
	edit_add_type_button = heap_new(Button);
	add_type_row->add_child(edit_add_type_button);
	edit_add_type_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemEditorDialog::_add_theme_type));
	return column;
}

Button *ThemeItemEditorDialog::_add_toolbar_button(HBoxContainer *in_toolbar, const char *in_tooltip) {
	Button *button = heap_new(Button);
	button->set_tooltip_text(in_tooltip);
	button->set_flat(true);
	button->set_disabled(true);
	in_toolbar->add_child(button);
	return button;
}

VBoxContainer *ThemeItemEditorDialog::_build_items_column() {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	HBoxContainer *toolbar = heap_new(HBoxContainer);
	column->add_child(toolbar);

	Label *add_label = heap_new(Label);
	add_label->set_text(TTRC("Add Item:"));
	toolbar->add_child(add_label);

	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		edit_items_add_buttons[slot] = _add_toolbar_button(toolbar, kind_texts[slot].add_tip);
		edit_items_add_buttons[slot]->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemEditorDialog::_open_add_theme_item_dialog).bind(slot));
	}

	toolbar->add_child(heap_new(VSeparator));

	Label *remove_label = heap_new(Label);
	remove_label->set_text(TTRC("Remove Items:"));
	toolbar->add_child(remove_label);

	edit_items_remove_class = _add_toolbar_button(toolbar, TTRC("Remove Class Items"));
	edit_items_remove_class->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemEditorDialog::_remove_class_items));
	edit_items_remove_custom = _add_toolbar_button(toolbar, TTRC("Remove Custom Items"));
	edit_items_remove_custom->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemEditorDialog::_remove_custom_items));
	edit_items_remove_all = _add_toolbar_button(toolbar, TTRC("Remove All Items"));
	edit_items_remove_all->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemEditorDialog::_remove_all_items));

	edit_items_tree = heap_new(Tree);
	edit_items_tree->set_theme_type_variation("TreeSecondary");
	edit_items_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	edit_items_tree->set_columns(1);
	edit_items_tree->set_hide_root(true);
	edit_items_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	column->add_child(edit_items_tree);
	edit_items_tree->connect("button_clicked", member_callable(this, &ThemeItemEditorDialog::_item_tree_button_pressed));

	// The message covers the whole tree and blocks its clicks while no type is picked.
	edit_items_message = heap_new(Label);
	edit_items_message->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	edit_items_message->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	edit_items_message->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	edit_items_message->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	edit_items_message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	edit_items_tree->add_child(edit_items_message);
	return column;
}

void ThemeItemEditorDialog::_build_item_name_dialog() {
	edit_theme_item_dialog = heap_new(ConfirmationDialog);
	edit_theme_item_dialog->set_title(TTRC("Add Theme Item"));
	add_child(edit_theme_item_dialog);
	VBoxContainer *body = heap_new(VBoxContainer);
	edit_theme_item_dialog->add_child(body);

	edit_theme_item_old_vb = heap_new(VBoxContainer);
	body->add_child(edit_theme_item_old_vb);
	Label *old_name_heading = heap_new(Label);
	old_name_heading->set_text(TTRC("Old Name:"));
	edit_theme_item_old_vb->add_child(old_name_heading);
	theme_item_old_name = heap_new(Label);
	edit_theme_item_old_vb->add_child(theme_item_old_name);

	Label *name_heading = heap_new(Label);
	name_heading->set_text(TTRC("Name:"));
	body->add_child(name_heading);
	theme_item_name = heap_new(LineEdit);
	body->add_child(theme_item_name);
	theme_item_name->connect(SCENE_NAME(gui_input), member_callable(this, &ThemeItemEditorDialog::_edit_theme_item_gui_input));
	edit_theme_item_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &ThemeItemEditorDialog::_confirm_edit_theme_item));
}

TabContainer *ThemeItemEditorDialog::_build_import_tabs() {
	TabContainer *import_tabs = heap_new(TabContainer);
	import_tabs->set_theme_type_variation("TabContainerInner");
	import_tabs->set_tab_alignment(TabBar::ALIGNMENT_CENTER);
	tc->add_child(import_tabs);
	tc->set_tab_title(1, TTRC("Import Items"));

	import_default_theme_items = heap_new(ThemeItemImportTree);
	import_tabs->add_child(import_default_theme_items);
	import_tabs->set_tab_title(0, TTRC("Default Theme"));
	import_default_theme_items->connect("items_imported", member_callable(this, &ThemeItemEditorDialog::_update_edit_types));

	import_editor_theme_items = heap_new(ThemeItemImportTree);
	import_tabs->add_child(import_editor_theme_items);
	import_tabs->set_tab_title(1, TTRC("Editor Theme"));
	import_editor_theme_items->connect("items_imported", member_callable(this, &ThemeItemEditorDialog::_update_edit_types));
	return import_tabs;
}

void ThemeItemEditorDialog::_build_another_theme_tab(TabContainer *in_import_tabs) {
	VBoxContainer *tab_body = heap_new(VBoxContainer);

	HBoxContainer *file_row = heap_new(HBoxContainer);
	tab_body->add_child(file_row);
	import_another_theme_value = heap_new(LineEdit);
	import_another_theme_value->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	import_another_theme_value->set_editable(false);
	file_row->add_child(import_another_theme_value);
	import_another_theme_button = heap_new(Button);
	file_row->add_child(import_another_theme_button);
	import_another_theme_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemEditorDialog::_open_select_another_theme));

	import_another_theme_dialog = heap_new(EditorFileDialog);
	import_another_theme_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	import_another_theme_dialog->set_title(TTRC("Select Another Theme Resource:"));
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("Theme", &extensions);
	for (const String &extension : extensions) {
		import_another_theme_dialog->add_filter("*." + extension, TTRC("Theme Resource"));
	}
	file_row->add_child(import_another_theme_dialog);
	import_another_theme_dialog->connect("file_selected", member_callable(this, &ThemeItemEditorDialog::_select_another_theme_cbk));

	import_other_theme_items = heap_new(ThemeItemImportTree);
	import_other_theme_items->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tab_body->add_child(import_other_theme_items);

	in_import_tabs->add_child(tab_body);
	in_import_tabs->set_tab_title(2, TTRC("Another Theme"));
	import_other_theme_items->connect("items_imported", member_callable(this, &ThemeItemEditorDialog::_update_edit_types));
}

ThemeItemEditorDialog::ThemeItemEditorDialog(ThemeTypeEditor *in_theme_type_editor) {
	set_title(TTRC("Manage Theme Items"));
	set_ok_button_text(TTRC("Close"));
	get_ok_button()->set_theme_type_variation("DialogCloseButton");
	set_hide_on_ok(false); // Closing may require a confirmation in some cases.

	theme_type_editor = in_theme_type_editor;

	tc = heap_new(TabContainer);
	add_child(tc);
	tc->set_theme_type_variation("TabContainerOdd");

	HSplitContainer *edit_split = heap_new(HSplitContainer);
	tc->add_child(edit_split);
	tc->set_tab_title(0, TTRC("Edit Items"));
	edit_split->add_child(_build_type_column());
	edit_split->add_child(_build_items_column());
	_build_item_name_dialog();

	TabContainer *import_tabs = _build_import_tabs();
	_build_another_theme_tab(import_tabs);

	confirm_closing_dialog = heap_new(ConfirmationDialog);
	confirm_closing_dialog->set_autowrap(true);
	confirm_closing_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(confirm_closing_dialog);
	confirm_closing_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &ThemeItemEditorDialog::_close_dialog));
}

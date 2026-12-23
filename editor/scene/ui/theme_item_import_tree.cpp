/**************************************************************************/
/*  theme_item_import_tree.cpp                                            */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/scene/ui/theme_item_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/texture_rect.h"

#include <iterator>

namespace {

// The side panel words of one data type. The rows follow the order of Theme::DataType.
struct PanelLook {
	const char *title;
	const char *select_all_tip;
	const char *select_full_tip;
	const char *deselect_all_tip;
};

const PanelLook panel_looks[] = {
	{ TTRC("Colors"), TTRC("Select all visible color items."), TTRC("Select all visible color items and their data."), TTRC("Deselect all visible color items.") },
	{ TTRC("Constants"), TTRC("Select all visible constant items."), TTRC("Select all visible constant items and their data."), TTRC("Deselect all visible constant items.") },
	{ TTRC("Fonts"), TTRC("Select all visible font items."), TTRC("Select all visible font items and their data."), TTRC("Deselect all visible font items.") },
	{ TTRC("Font sizes"), TTRC("Select all visible font size items."), TTRC("Select all visible font size items and their data."), TTRC("Deselect all visible font size items.") },
	{ TTRC("Icons"), TTRC("Select all visible icon items."), TTRC("Select all visible icon items and their data."), TTRC("Deselect all visible icon items.") },
	{ TTRC("Styleboxes"), TTRC("Select all visible stylebox items."), TTRC("Select all visible stylebox items and their data."), TTRC("Deselect all visible stylebox items.") },
	{ TTRC("Sounds"), TTRC("Select all visible sound items."), TTRC("Select all visible sound items and their data."), TTRC("Deselect all visible sound items.") },
};
static_assert(std::size(panel_looks) == Theme::DATA_TYPE_MAX, "Every theme data type needs a panel look.");

// The plural forms stay in literal TTRN calls, so the translation scan still finds them.
String describe_item_count(Theme::DataType in_data_type, int in_amount) {
	if (in_amount <= 0) {
		switch (in_data_type) {
			case Theme::DATA_TYPE_COLOR:
				return TTR("No colors found.");
			case Theme::DATA_TYPE_CONSTANT:
				return TTR("No constants found.");
			case Theme::DATA_TYPE_FONT:
				return TTR("No fonts found.");
			case Theme::DATA_TYPE_FONT_SIZE:
				return TTR("No font sizes found.");
			case Theme::DATA_TYPE_ICON:
				return TTR("No icons found.");
			case Theme::DATA_TYPE_STYLEBOX:
				return TTR("No styleboxes found.");
			case Theme::DATA_TYPE_SOUND:
				return TTR("No sounds found.");
			case Theme::DATA_TYPE_MAX:
				break;
		}
		return String();
	}
	switch (in_data_type) {
		case Theme::DATA_TYPE_COLOR:
			return vformat(TTRN("%d color", "%d colors", in_amount), in_amount);
		case Theme::DATA_TYPE_CONSTANT:
			return vformat(TTRN("%d constant", "%d constants", in_amount), in_amount);
		case Theme::DATA_TYPE_FONT:
			return vformat(TTRN("%d font", "%d fonts", in_amount), in_amount);
		case Theme::DATA_TYPE_FONT_SIZE:
			return vformat(TTRN("%d font size", "%d font sizes", in_amount), in_amount);
		case Theme::DATA_TYPE_ICON:
			return vformat(TTRN("%d icon", "%d icons", in_amount), in_amount);
		case Theme::DATA_TYPE_STYLEBOX:
			return vformat(TTRN("%d stylebox", "%d styleboxes", in_amount), in_amount);
		case Theme::DATA_TYPE_SOUND:
			return vformat(TTRN("%d sound", "%d sounds", in_amount), in_amount);
		case Theme::DATA_TYPE_MAX:
			break;
	}
	return String();
}

} // namespace

void ThemeItemImportTree::_setup_check_cells(TreeItem *in_row) {
	for (const int column : { IMPORT_ITEM, IMPORT_ITEM_DATA }) {
		in_row->set_cell_mode(column, TreeItem::CELL_MODE_CHECK);
		in_row->set_checked(column, false);
		in_row->set_editable(column, true);
	}
}

void ThemeItemImportTree::_update_items_tree() {
	// The hidden root has to exist even when there is no theme to list.
	import_items_tree->clear();
	TreeItem *tree_root = import_items_tree->create_item();

	if (base_theme.is_null()) {
		return;
	}

	const bool use_monospace_font = GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
	const Ref<Font> monospace_font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
	const String filter_text = import_items_filter->get_text();
	const bool is_default_theme = base_theme == ThemeDB::get_singleton()->get_default_theme();

	List<StringName> types;
	base_theme->get_type_list(&types);
	types.sort_custom<StringName::AlphCompare>();

	int amounts[Theme::DATA_TYPE_MAX] = {};
	for (DataTypePanel &panel : panels) {
		panel.tree_items.clear();
	}

	for (const StringName &type : types) {
		const String type_name = (String)type;

		TreeItem *type_node = import_items_tree->create_item(tree_root);
		type_node->set_collapsed(true);
		type_node->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
		type_node->set_meta("_can_be_imported", false);
		type_node->set_icon(0, get_theme_type_icon(type, get_editor_theme_icon(CACHED_NAME("NodeDisabled"))));
		type_node->set_text(0, type_name);
		_setup_check_cells(type_node);

		const bool type_matches = filter_text.is_empty() || type_name.containsn(filter_text);
		bool any_item_matches = false;

		for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
			const Theme::DataType data_type = (Theme::DataType)slot;

			List<StringName> names;
			if (is_default_theme) {
				// The default theme lists every registered item, even the ones it leaves unassigned.
				List<ThemeDB::ThemeItemBind> binds;
				ThemeDB::get_singleton()->get_class_items(type, &binds, false, data_type);
				for (const ThemeDB::ThemeItemBind &bind : binds) {
					names.push_back(bind.item_name);
				}
			} else {
				base_theme->get_theme_item_list(data_type, type, &names);
			}

			List<StringName> shown_names;
			bool group_has_match = false;
			for (const StringName &name : names) {
				const bool name_matches = ((String)name).containsn(filter_text);
				if (!filter_text.is_empty() && !type_matches && !name_matches) {
					continue;
				}
				// Only an item that matches by its own name opens the group, not a match on the type.
				if (!filter_text.is_empty() && name_matches) {
					any_item_matches = true;
					group_has_match = true;
				}
				shown_names.push_back(name);
			}
			if (shown_names.is_empty()) {
				continue;
			}

			TreeItem *group_node = import_items_tree->create_item(type_node);
			group_node->set_meta("_can_be_imported", false);
			group_node->set_metadata(0, slot);
			group_node->set_collapsed(!group_has_match);
			_setup_check_cells(group_node);
			group_node->set_icon(0, get_editor_theme_icon(StringName(ThemeItemRules::get_icon_name(data_type))));
			group_node->set_text(0, ThemeItemRules::get_group_title(data_type));
			amounts[slot] += shown_names.size();

			shown_names.sort_custom<StringName::AlphCompare>();
			for (const StringName &name : shown_names) {
				TreeItem *item_node = import_items_tree->create_item(group_node);
				item_node->set_meta("_can_be_imported", true);
				item_node->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
				item_node->set_text(0, name);
				_setup_check_cells(item_node);
				if (use_monospace_font) {
					item_node->set_custom_font(0, monospace_font);
				}

				// Restoring ticks the boxes the user chose earlier. Pushing the state up must not repeat the signal.
				_restore_selected_item(item_node);
				item_node->propagate_check(IMPORT_ITEM_DATA, false);
				item_node->propagate_check(IMPORT_ITEM, false);

				panels[slot].tree_items.push_back(item_node);
			}
		}

		// A type that matches the filter in no way is not shown at all.
		if (!type_matches && !any_item_matches) {
			tree_root->remove_child(type_node);
			heap_delete(type_node);
			continue;
		}

		// Matching items open their type one level deep.
		if (!filter_text.is_empty() && any_item_matches) {
			type_node->set_collapsed(false);
		}
	}

	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		const DataTypePanel &panel = panels[slot];
		const bool found = amounts[slot] > 0;
		panel.count_label->set_text(describe_item_count((Theme::DataType)slot, amounts[slot]));
		panel.select_all_button->set_visible(found);
		panel.select_full_button->set_visible(found);
		panel.deselect_all_button->set_visible(found);
	}
	select_icons_warning_hb->set_visible(amounts[Theme::DATA_TYPE_ICON] > 0);
}

void ThemeItemImportTree::_toggle_type_items(bool in_collapse) {
	TreeItem *type_node = import_items_tree->get_root() ? import_items_tree->get_root()->get_first_child() : nullptr;
	for (; type_node; type_node = type_node->get_next()) {
		type_node->set_collapsed(in_collapse);
	}
}

void ThemeItemImportTree::_filter_text_changed(const String &in_value) {
	_update_items_tree();
}

bool ThemeItemImportTree::_find_theme_item(TreeItem *in_tree_item, ThemeItem *out_item) const {
	if (!in_tree_item->get_meta("_can_be_imported")) {
		return false;
	}

	TreeItem *group_node = in_tree_item->get_parent();
	if (!group_node || group_node == import_items_tree->get_root()) {
		return false;
	}
	TreeItem *type_node = group_node->get_parent();
	if (!type_node || type_node == import_items_tree->get_root()) {
		return false;
	}

	out_item->item_name = in_tree_item->get_text(0);
	out_item->data_type = (Theme::DataType)(int)group_node->get_metadata(0);
	out_item->type_name = type_node->get_text(0);
	return true;
}

void ThemeItemImportTree::_store_selected_item(TreeItem *in_tree_item) {
	ThemeItem found;
	if (!_find_theme_item(in_tree_item, &found)) {
		return;
	}

	const bool import = in_tree_item->is_checked(IMPORT_ITEM);
	const bool with_data = in_tree_item->is_checked(IMPORT_ITEM_DATA);
	if (!import) {
		selected_items.erase(found);
	} else {
		selected_items[found] = with_data ? SELECT_IMPORT_FULL : SELECT_IMPORT_DEFINITION;
	}

	_update_total_selected(found.data_type);
}

void ThemeItemImportTree::_restore_selected_item(TreeItem *in_tree_item) {
	ThemeItem found;
	if (!_find_theme_item(in_tree_item, &found)) {
		return;
	}

	if (!selected_items.has(found)) {
		in_tree_item->set_checked(IMPORT_ITEM, false);
		in_tree_item->set_checked(IMPORT_ITEM_DATA, false);
		return;
	}

	const ItemCheckedState state = selected_items[found];
	if (state == SELECT_IMPORT_FULL) {
		in_tree_item->set_checked(IMPORT_ITEM, true);
		in_tree_item->set_checked(IMPORT_ITEM_DATA, true);
	} else if (state == SELECT_IMPORT_DEFINITION) {
		in_tree_item->set_checked(IMPORT_ITEM, true);
		in_tree_item->set_checked(IMPORT_ITEM_DATA, false);
	}
}

void ThemeItemImportTree::_update_total_selected(Theme::DataType in_data_type) {
	RETURN_IF_BAD_INDEX_MSG(in_data_type, Theme::DATA_TYPE_MAX, "Theme item data type is out of bounds.");

	int count = 0;
	for (const KeyValue<ThemeItem, ItemCheckedState> &entry : selected_items) {
		if (entry.key.data_type == in_data_type) {
			count++;
		}
	}

	Label *total_label = panels[in_data_type].total_selected_label;
	if (count == 0) {
		total_label->hide();
		return;
	}
	total_label->set_text(vformat(TTRN("%d currently selected", "%d currently selected", count), count));
	total_label->show();
}

void ThemeItemImportTree::_tree_item_edited() {
	TreeItem *edited_item = import_items_tree->get_edited();
	if (updating_tree || !edited_item) {
		return;
	}

	updating_tree = true;

	const int edited_column = import_items_tree->get_edited_column();
	// Turning the data on turns the import on too, and turning the import off drops the data.
	if (edited_item->is_checked(edited_column) && edited_column == IMPORT_ITEM_DATA) {
		edited_item->set_checked(IMPORT_ITEM, true);
		edited_item->propagate_check(IMPORT_ITEM);
	} else if (!edited_item->is_checked(edited_column) && edited_column == IMPORT_ITEM) {
		edited_item->set_checked(IMPORT_ITEM_DATA, false);
		edited_item->propagate_check(IMPORT_ITEM_DATA);
	}

	// The edited column goes up to the parent rows last.
	edited_item->propagate_check(edited_column);
	updating_tree = false;
}

void ThemeItemImportTree::_check_propagated_to_tree_item(Object *in_obj, int in_column) {
	TreeItem *item = Object::cast_to<TreeItem>(in_obj);
	// Rows with children are only headings, so they are not stored.
	if (item && !item->get_first_child()) {
		_store_selected_item(item);
	}
}

void ThemeItemImportTree::_select_all_subitems(TreeItem *in_root_item, bool in_select_with_data) {
	for (TreeItem *child = in_root_item->get_first_child(); child; child = child->get_next()) {
		child->set_checked(IMPORT_ITEM, true);
		if (in_select_with_data) {
			child->set_checked(IMPORT_ITEM_DATA, true);
		}
		_store_selected_item(child);

		_select_all_subitems(child, in_select_with_data);
	}
}

void ThemeItemImportTree::_deselect_all_subitems(TreeItem *in_root_item, bool in_deselect_completely) {
	for (TreeItem *child = in_root_item->get_first_child(); child; child = child->get_next()) {
		child->set_checked(IMPORT_ITEM_DATA, false);
		if (in_deselect_completely) {
			child->set_checked(IMPORT_ITEM, false);
		}
		_store_selected_item(child);

		_deselect_all_subitems(child, in_deselect_completely);
	}
}

void ThemeItemImportTree::_select_all_items_pressed() {
	if (!updating_tree) {
		updating_tree = true;
		_select_all_subitems(import_items_tree->get_root(), false);
		updating_tree = false;
	}
}

void ThemeItemImportTree::_select_full_items_pressed() {
	if (!updating_tree) {
		updating_tree = true;
		_select_all_subitems(import_items_tree->get_root(), true);
		updating_tree = false;
	}
}

void ThemeItemImportTree::_deselect_all_items_pressed() {
	if (!updating_tree) {
		updating_tree = true;
		_deselect_all_subitems(import_items_tree->get_root(), true);
		updating_tree = false;
	}
}

void ThemeItemImportTree::_set_data_type_checked(int in_data_type, bool in_checked, bool in_with_data) {
	RETURN_IF_BAD_INDEX_MSG(in_data_type, Theme::DATA_TYPE_MAX, "Theme item data type is out of bounds.");

	if (updating_tree) {
		return;
	}
	updating_tree = true;

	for (TreeItem *row : panels[in_data_type].tree_items) {
		if (!row) {
			continue;
		}
		row->set_checked(IMPORT_ITEM, in_checked);
		if (in_with_data) {
			row->set_checked(IMPORT_ITEM_DATA, in_checked);
		}
		row->propagate_check(IMPORT_ITEM, false);
		if (in_with_data) {
			row->propagate_check(IMPORT_ITEM_DATA, false);
		}
		_store_selected_item(row);
	}

	updating_tree = false;
}

void ThemeItemImportTree::_select_all_data_type_pressed(int in_data_type) {
	_set_data_type_checked(in_data_type, true, false);
}

void ThemeItemImportTree::_select_full_data_type_pressed(int in_data_type) {
	_set_data_type_checked(in_data_type, true, true);
}

void ThemeItemImportTree::_deselect_all_data_type_pressed(int in_data_type) {
	_set_data_type_checked(in_data_type, false, true);
}

void ThemeItemImportTree::_import_selected() {
	if (selected_items.is_empty()) {
		// There is nothing to do, but the user pressed a button, so say why.
		EditorNode::get_singleton()->show_warning(TTRC("Nothing was selected for the import."));
		return;
	}

	const Ref<Theme> old_snapshot = edited_theme->duplicate();
	const Ref<Theme> new_snapshot = edited_theme->duplicate();

	ProgressDialog *progress = ProgressDialog::get_singleton();
	progress->add_task("import_theme_items", TTR("Importing Theme Items"), selected_items.size() + 2);

	int step = 0;
	for (const KeyValue<ThemeItem, ItemCheckedState> &entry : selected_items) {
		// Most steps are not reported, which spares the editor many redraws on large themes.
		if (step % 10 == 0) {
			const Array counts = { step + 1, selected_items.size() };
			progress->task_step("import_theme_items", TTR("Importing items {n}/{n}").format(counts, "{n}"), step);
		}

		const ThemeItem &item = entry.key;
		const bool with_data = entry.value == SELECT_IMPORT_FULL;
		if (with_data || entry.value == SELECT_IMPORT_DEFINITION) {
			const Variant value = with_data ? base_theme->get_theme_item(item.data_type, item.item_name, item.type_name) : ThemeItemRules::get_empty_value(item.data_type);
			new_snapshot->set_theme_item(item.data_type, item.item_name, item.type_name, value);
		}

		step++;
	}

	// The last two steps let the editor report the finished change.
	progress->task_step("import_theme_items", TTR("Updating the editor"), step++);
	// The task stays open until the Inspector has been refreshed.
	progress->task_step("import_theme_items", TTR("Finalizing"), step++);
	progress->end_task("import_theme_items");

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Import Theme Items"));
	undo_redo->add_do_method(*edited_theme, "clear");
	undo_redo->add_do_method(*edited_theme, "merge_with", new_snapshot);
	undo_redo->add_undo_method(*edited_theme, "clear");
	undo_redo->add_undo_method(*edited_theme, "merge_with", old_snapshot);
	undo_redo->add_do_method(this, "emit_signal", CACHED_NAME("items_imported"));
	undo_redo->add_undo_method(this, "emit_signal", CACHED_NAME("items_imported"));
	undo_redo->commit_action();
}

void ThemeItemImportTree::set_edited_theme(const Ref<Theme> &in_theme) {
	edited_theme = in_theme;
}

void ThemeItemImportTree::set_base_theme(const Ref<Theme> &in_theme) {
	base_theme = in_theme;
}

void ThemeItemImportTree::reset_item_tree() {
	selected_items.clear();
	import_items_filter->clear();

	for (const DataTypePanel &panel : panels) {
		panel.total_selected_label->hide();
	}

	_update_items_tree();
}

bool ThemeItemImportTree::has_selected_items() const {
	return !selected_items.is_empty();
}

void ThemeItemImportTree::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}

	select_icons_warning_icon->set_texture(get_editor_theme_icon(CACHED_NAME("StatusWarning")));
	select_icons_warning->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	import_items_filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	// The row under the tree.
	import_expand_types_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ExpandTree")));
	import_collapse_types_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("CollapseTree")));
	import_deselect_all_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeDeselectAll")));
	import_select_full_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeSelectFull")));
	import_select_all_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeSelectAll")));

	// One block of icons for each data type in the side panel.
	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		const DataTypePanel &panel = panels[slot];
		panel.icon->set_texture(get_editor_theme_icon(StringName(ThemeItemRules::get_icon_name((Theme::DataType)slot))));
		panel.deselect_all_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeDeselectAll")));
		panel.select_all_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeSelectAll")));
		panel.select_full_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ThemeSelectFull")));
	}
}

void ThemeItemImportTree::register_members() {
	ADD_SIGNAL(MethodInfo("items_imported"));
}

void ThemeItemImportTree::_build_data_type_panel(VBoxContainer *in_parent, int in_slot) {
	DataTypePanel &panel = panels[in_slot];
	const PanelLook &look = panel_looks[in_slot];

	panel.icon = heap_new(TextureRect);
	panel.count_label = heap_new(Label);
	panel.deselect_all_button = heap_new(Button);
	panel.select_all_button = heap_new(Button);
	panel.select_full_button = heap_new(Button);
	panel.total_selected_label = heap_new(Label);

	if (in_slot > 0) {
		in_parent->add_child(heap_new(HSeparator));
	}

	HBoxContainer *heading_row = heap_new(HBoxContainer);
	in_parent->add_child(heading_row);

	HBoxContainer *title_box = heap_new(HBoxContainer);
	title_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	heading_row->add_child(title_box);
	panel.icon->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	title_box->add_child(panel.icon);
	panel.count_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	panel.count_label->set_clip_text(true);
	panel.count_label->set_text(look.title);
	title_box->add_child(panel.count_label);

	HBoxContainer *button_box = heap_new(HBoxContainer);
	button_box->set_alignment(BoxContainer::ALIGNMENT_END);
	heading_row->add_child(button_box);

	// The three buttons share one handler for every data type and differ in what they pass on.
	struct BulkButton {
		Button *button;
		const char *tooltip;
		void (ThemeItemImportTree::*handler)(int);
	};
	const BulkButton bulk_buttons[] = {
		{ panel.select_all_button, look.select_all_tip, &ThemeItemImportTree::_select_all_data_type_pressed },
		{ panel.select_full_button, look.select_full_tip, &ThemeItemImportTree::_select_full_data_type_pressed },
		{ panel.deselect_all_button, look.deselect_all_tip, &ThemeItemImportTree::_deselect_all_data_type_pressed },
	};
	for (const BulkButton &bulk : bulk_buttons) {
		bulk.button->set_flat(true);
		bulk.button->set_tooltip_text(bulk.tooltip);
		button_box->add_child(bulk.button);
		bulk.button->connect(SCENE_NAME(pressed), member_callable(this, bulk.handler).bind(in_slot));
	}

	panel.total_selected_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	panel.total_selected_label->hide();
	in_parent->add_child(panel.total_selected_label);

	if (in_slot != Theme::DATA_TYPE_ICON) {
		return;
	}

	select_icons_warning_hb = heap_new(HBoxContainer);
	in_parent->add_child(select_icons_warning_hb);

	select_icons_warning_icon = heap_new(TextureRect);
	select_icons_warning_icon->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	select_icons_warning_hb->add_child(select_icons_warning_icon);

	select_icons_warning = heap_new(Label);
	select_icons_warning->set_text(TTRC("Caution: Adding icon data may considerably increase the size of your Theme resource."));
	select_icons_warning->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	select_icons_warning->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	select_icons_warning_hb->add_child(select_icons_warning);
}

ThemeItemImportTree::ThemeItemImportTree() {
	import_items_filter = heap_new(LineEdit);
	import_items_filter->set_clear_button_enabled(true);
	import_items_filter->set_placeholder(TTRC("Filter Items"));
	add_child(import_items_filter);
	import_items_filter->connect(SCENE_NAME(text_changed), member_callable(this, &ThemeItemImportTree::_filter_text_changed));

	HBoxContainer *main_row = heap_new(HBoxContainer);
	main_row->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(main_row);

	import_items_tree = heap_new(Tree);
	import_items_tree->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	import_items_tree->set_hide_root(true);
	main_row->add_child(import_items_tree);
	import_items_tree->connect("check_propagated_to_item", member_callable(this, &ThemeItemImportTree::_check_propagated_to_tree_item));
	import_items_tree->connect("item_edited", member_callable(this, &ThemeItemImportTree::_tree_item_edited));

	import_items_tree->set_columns(3);
	import_items_tree->set_column_titles_visible(true);
	import_items_tree->set_column_title(IMPORT_ITEM_DATA, TTRC("With Data"));
	import_items_tree->set_column_title(IMPORT_ITEM, TTRC("Import"));
	// The name column takes the free width. The two check columns stay narrow.
	import_items_tree->set_column_custom_minimum_width(IMPORT_ITEM_DATA, 80 * EDSCALE);
	import_items_tree->set_column_custom_minimum_width(IMPORT_ITEM, 80 * EDSCALE);
	import_items_tree->set_column_custom_minimum_width(0, 160 * EDSCALE);
	import_items_tree->set_column_expand(IMPORT_ITEM_DATA, false);
	import_items_tree->set_column_expand(IMPORT_ITEM, false);
	import_items_tree->set_column_expand(0, true);
	for (int column = 0; column < 3; column++) {
		import_items_tree->set_column_clip_content(column, true);
	}
	import_items_tree->set_theme_type_variation("TreeSecondary");

	ScrollContainer *bulk_scroll = heap_new(ScrollContainer);
	bulk_scroll->set_custom_minimum_size(Size2(260.0, 0.0) * EDSCALE);
	bulk_scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	bulk_scroll->set_theme_type_variation("ScrollContainerSecondary");
	main_row->add_child(bulk_scroll);
	VBoxContainer *bulk_column = heap_new(VBoxContainer);
	bulk_column->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	bulk_scroll->add_child(bulk_column);

	Label *bulk_heading = heap_new(Label);
	bulk_heading->set_text(TTRC("Select by data type:"));
	bulk_column->add_child(bulk_heading);

	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		_build_data_type_panel(bulk_column, slot);
	}

	HBoxContainer *button_row = heap_new(HBoxContainer);
	add_child(button_row);

	import_collapse_types_button = heap_new(Button);
	import_collapse_types_button->set_flat(true);
	import_collapse_types_button->set_tooltip_text(TTRC("Collapse types."));
	button_row->add_child(import_collapse_types_button);
	import_collapse_types_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemImportTree::_toggle_type_items).bind(true));
	import_expand_types_button = heap_new(Button);
	import_expand_types_button->set_flat(true);
	import_expand_types_button->set_tooltip_text(TTRC("Expand types."));
	button_row->add_child(import_expand_types_button);
	import_expand_types_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemImportTree::_toggle_type_items).bind(false));

	button_row->add_child(heap_new(VSeparator));

	struct SelectionButton {
		Button **target;
		const char *text;
		const char *tooltip;
		void (ThemeItemImportTree::*handler)();
	};
	const SelectionButton selection_buttons[] = {
		{ &import_select_all_button, TTRC("Select All"), TTRC("Select all Theme items."), &ThemeItemImportTree::_select_all_items_pressed },
		{ &import_select_full_button, TTRC("Select With Data"), TTRC("Select all Theme items with item data."), &ThemeItemImportTree::_select_full_items_pressed },
		{ &import_deselect_all_button, TTRC("Deselect All"), TTRC("Deselect all Theme items."), &ThemeItemImportTree::_deselect_all_items_pressed },
	};
	for (const SelectionButton &entry : selection_buttons) {
		Button *button = heap_new(Button);
		button->set_flat(true);
		button->set_text(entry.text);
		button->set_tooltip_text(entry.tooltip);
		button_row->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(this, entry.handler));
		*entry.target = button;
	}

	button_row->add_spacer();

	Button *import_button = heap_new(Button);
	import_button->set_text(TTRC("Import Selected"));
	button_row->add_child(import_button);
	import_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeItemImportTree::_import_selected));
}

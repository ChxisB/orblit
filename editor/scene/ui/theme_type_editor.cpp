/**************************************************************************/
/*  theme_type_editor.cpp                                                 */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/scene/ui/theme_item_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/timer.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/tab_bar.h"
#include "scene/ui/tab_container.h"

#include <iterator>

namespace {

// Tab tooltips. The rows follow the order of Theme::DataType.
const char *const item_tab_tooltips[] = {
	TTRC("Colors"),
	TTRC("Constants"),
	TTRC("Fonts"),
	TTRC("Font Sizes"),
	TTRC("Icons"),
	TTRC("StyleBoxes"),
	TTRC("Sounds"),
};
static_assert(std::size(item_tab_tooltips) == Theme::DATA_TYPE_MAX, "Every theme data type needs a tab tooltip.");

} // namespace

VBoxContainer *ThemeTypeEditor::_create_item_list(Theme::DataType in_data_type) {
	VBoxContainer *tab_page = heap_new(VBoxContainer);
	tab_page->set_custom_minimum_size(Size2(0, 160) * EDSCALE);
	data_type_tabs->add_child(tab_page);
	data_type_tabs->set_tab_title(data_type_tabs->get_tab_count() - 1, "");

	ScrollContainer *scroller = heap_new(ScrollContainer);
	scroller->set_v_size_flags(SIZE_EXPAND_FILL);
	scroller->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroller->set_theme_type_variation("ScrollContainerSecondary");
	tab_page->add_child(scroller);

	VBoxContainer *row_list = heap_new(VBoxContainer);
	row_list->set_h_size_flags(SIZE_EXPAND_FILL);
	scroller->add_child(row_list);

	// The line edit and its button form the row that adds a new item.
	HBoxContainer *add_row = heap_new(HBoxContainer);
	tab_page->add_child(add_row);

	LineEdit *name_edit = heap_new(LineEdit);
	name_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	add_row->add_child(name_edit);
	name_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &ThemeTypeEditor::_item_add_lineedit_cbk).bind(in_data_type, name_edit));
	name_edit->connect(SCENE_NAME(text_changed), member_callable(this, &ThemeTypeEditor::_update_add_button).bind(name_edit));

	Button *add_button = heap_new(Button);
	add_button->set_text(TTRC("Add"));
	add_button->set_disabled(true);
	add_row->add_child(add_button);
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_item_add_cbk).bind(in_data_type, name_edit));
	name_edit->set_meta("button", add_button);

	return row_list;
}

bool ThemeTypeEditor::_is_focus_on_item_editor() {
	// The editors hold the focus while the user types. Rebuilding them then would eat the input.
	for (Entity *node = get_viewport()->gui_get_focus_owner(); node; node = node->get_parent()) {
		Control *control = Object::cast_to<Control>(node);
		if (control && focusables.has(control)) {
			return true;
		}
	}
	return false;
}

void ThemeTypeEditor::_populate_type_list(const List<StringName> &in_types) {
	theme_type_list->set_disabled(false);

	bool kept_selection = false;
	for (const StringName &type : in_types) {
		theme_type_list->add_icon_item(get_theme_type_icon(type, get_editor_theme_icon(CACHED_NAME("NodeDisabled"))), type);
		if (type == edited_type) {
			theme_type_list->select(theme_type_list->get_item_count() - 1);
			kept_selection = true;
		}
	}

	if (kept_selection) {
		_update_type_items();
		return;
	}

	// The edited type is gone from the theme, so the first type takes over.
	theme_type_list->select(0);
	_list_type_selected(0);
}

void ThemeTypeEditor::_update_type_list() {
	RETURN_IF(edited_theme.is_null());

	if (updating || _is_focus_on_item_editor()) {
		return;
	}
	updating = true;

	List<StringName> known_types;
	edited_theme->get_type_list(&known_types);
	known_types.sort_custom<StringName::AlphCompare>();

	theme_type_list->clear();
	if (known_types.is_empty()) {
		edited_type = "";
		theme_type_list->add_item(TTRC("None"));
		theme_type_list->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
		theme_type_list->set_disabled(true);
		_update_type_items();
	} else {
		_populate_type_list(known_types);
	}

	rename_type_button->set_disabled(known_types.is_empty());
	remove_type_button->set_disabled(known_types.is_empty());

	// Only now may the next change of the theme start another rebuild.
	updating = false;
}

// The timer restarts on every call, so a burst of changes ends in one rebuild.
void ThemeTypeEditor::_update_type_list_debounced() {
	update_debounce_timer->start();
}

// Picking a type in the option button makes it the edited type.
void ThemeTypeEditor::_list_type_selected(int in_index) {
	edited_type = theme_type_list->get_item_text(in_index);
	_update_type_items();
}

void ThemeTypeEditor::_add_type_button_cbk() {
	add_type_dialog->set_title(TTRC("Add Item Type"));
	add_type_dialog->set_ok_button_text(TTRC("Add Type"));
	// A new type must not duplicate one the theme has, so only the default types are offered.
	add_type_dialog->set_include_own_types(false);
	add_type_mode = ADD_THEME_TYPE;
	add_type_dialog->popup_centered(Size2(560, 420) * EDSCALE);
}

void ThemeTypeEditor::_rename_type_button_cbk() {
	theme_type_rename_dialog->reset_size();
	theme_type_rename_line_edit->set_text(edited_type);
	theme_type_rename_dialog->popup_centered();
	// The focus comes last, so the whole name is selected for typing over it.
	theme_type_rename_line_edit->grab_focus();
}

void ThemeTypeEditor::_theme_type_rename_dialog_confirmed() {
	const String new_type_name = Theme::validate_type_name(theme_type_rename_line_edit->get_text());

	List<StringName> known_types;
	edited_theme->get_type_list(&known_types);
	if (edited_type == new_type_name || known_types.find(new_type_name) != nullptr) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Theme Type"));
	add_theme_type_rename(undo_redo, edited_theme.ptr(), edited_type, new_type_name);
	undo_redo->add_do_method(this, "select_type", new_type_name);
	undo_redo->add_undo_method(this, "select_type", edited_type);
	undo_redo->commit_action();
}

void ThemeTypeEditor::_remove_type_button_cbk() {
	const Ref<Theme> before_removal = edited_theme->duplicate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Theme Type"));
	undo_redo->add_do_method(edited_theme.ptr(), "remove_type", edited_type);
	// An empty type cannot be restored by merging alone, so the undo adds it first.
	undo_redo->add_undo_method(edited_theme.ptr(), "add_type", edited_type);
	undo_redo->add_undo_method(edited_theme.ptr(), "merge_with", before_removal);
	undo_redo->commit_action();
}

void ThemeTypeEditor::_add_default_type_items() {
	const StringName own_base = edited_theme->get_type_variation_base(edited_type);
	const StringName listed_type = own_base != StringName() ? own_base : StringName(edited_type);

	const Ref<Theme> old_snapshot = edited_theme->duplicate();
	const Ref<Theme> new_snapshot = edited_theme->duplicate();

	updating = true;
	ThemeItemRules::copy_missing_items(ThemeDB::get_singleton()->get_default_theme().ptr(), new_snapshot.ptr(), listed_type, edited_type);
	updating = false;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Override All Default Theme Items"));
	undo_redo->add_do_method(edited_theme.ptr(), "merge_with", new_snapshot);
	undo_redo->add_undo_method(edited_theme.ptr(), "clear");
	undo_redo->add_undo_method(edited_theme.ptr(), "merge_with", old_snapshot);
	undo_redo->add_do_method(this, "_update_type_items");
	undo_redo->add_undo_method(this, "_update_type_items");
	undo_redo->commit_action();
}

void ThemeTypeEditor::_type_variation_changed(const String in_value) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Theme Type Variation"));

	if (in_value.is_empty()) {
		undo_redo->add_do_method(edited_theme.ptr(), "clear_type_variation", edited_type);
	} else {
		undo_redo->add_do_method(edited_theme.ptr(), "set_type_variation", edited_type, StringName(in_value));
	}

	const StringName previous_base = edited_theme->get_type_variation_base(edited_type);
	if (previous_base == StringName()) {
		undo_redo->add_undo_method(edited_theme.ptr(), "clear_type_variation", edited_type);
	} else {
		undo_redo->add_undo_method(edited_theme.ptr(), "set_type_variation", edited_type, previous_base);
	}

	undo_redo->commit_action();
}

void ThemeTypeEditor::_add_type_variation_cbk() {
	add_type_mode = ADD_VARIATION_BASE;
	add_type_dialog->set_include_own_types(true);
	add_type_dialog->set_title(TTRC("Set Variation Base Type"));
	add_type_dialog->set_ok_button_text(TTRC("Set Base Type"));
	add_type_dialog->popup_centered(Size2(560, 420) * EDSCALE);
}

void ThemeTypeEditor::_add_type_dialog_selected(const String in_type_name) {
	if (add_type_mode == ADD_THEME_TYPE) {
		select_type(in_type_name);
	} else if (add_type_mode == ADD_VARIATION_BASE) {
		_type_variation_changed(in_type_name);
	}
}

void ThemeTypeEditor::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}

	add_type_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	rename_type_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Rename")));
	remove_type_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
	type_variation_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));

	const bool classic_style = String(GET_EDITOR_SETTING("interface/theme/style")) == "Classic";
	data_type_tabs->set_theme_type_variation(classic_style ? "TabContainerOdd" : "TabContainerInner");

	for (int kind = 0; kind < Theme::DATA_TYPE_MAX; kind++) {
		data_type_tabs->set_tab_icon(kind, get_editor_theme_icon(ThemeItemRules::get_icon_name((Theme::DataType)kind)));
	}
	// The tab after the item kinds holds the settings of the type itself.
	data_type_tabs->set_tab_icon(Theme::DATA_TYPE_MAX, get_editor_theme_icon(CACHED_NAME("Tools")));
}

void ThemeTypeEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_type_items"), &ThemeTypeEditor::_update_type_items);
	ClassRegistry::bind_method(D_METHOD("_pin_leading_stylebox"), &ThemeTypeEditor::_pin_leading_stylebox);
	ClassRegistry::bind_method(D_METHOD("_unpin_leading_stylebox"), &ThemeTypeEditor::_unpin_leading_stylebox);
	ClassRegistry::bind_method(D_METHOD("_change_pinned_stylebox"), &ThemeTypeEditor::_change_pinned_stylebox);
	ClassRegistry::bind_method(D_METHOD("select_type", "type_name"), &ThemeTypeEditor::select_type);
}

void ThemeTypeEditor::set_edited_theme(const Ref<Theme> &in_theme) {
	if (edited_theme.is_valid()) {
		edited_theme->disconnect_changed(member_callable(this, &ThemeTypeEditor::_update_type_list_debounced));
	}

	edited_theme = in_theme;
	if (edited_theme.is_valid()) {
		edited_theme->connect_changed(member_callable(this, &ThemeTypeEditor::_update_type_list_debounced));
		_update_type_list();
	}

	add_type_dialog->set_edited_theme(edited_theme);
}

int ThemeTypeEditor::_find_type_row(const String &in_type_name) const {
	for (int row = 0; row < theme_type_list->get_item_count(); row++) {
		if (theme_type_list->get_item_text(row) == in_type_name) {
			return row;
		}
	}
	return -1;
}

void ThemeTypeEditor::select_type(String in_type_name) {
	edited_type = in_type_name;

	const int row = _find_type_row(edited_type);
	if (row >= 0) {
		theme_type_list->select(row);
		_update_type_items();
		return;
	}

	// A type exists in a theme once it has a slot for every kind of item.
	edited_theme->add_sound_type(edited_type);
	edited_theme->add_constant_type(edited_type);
	edited_theme->add_color_type(edited_type);
	edited_theme->add_font_size_type(edited_type);
	edited_theme->add_font_type(edited_type);
	edited_theme->add_stylebox_type(edited_type);
	edited_theme->add_icon_type(edited_type);

	_update_type_list();
}

bool ThemeTypeEditor::is_stylebox_pinned(Ref<StyleBox> in_stylebox) {
	return leading_stylebox.pinned && leading_stylebox.stylebox == in_stylebox;
}

void ThemeTypeEditor::_build_type_row(VBoxContainer *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_parent->add_child(row);

	Label *caption = heap_new(Label);
	caption->set_text(TTRC("Type:"));
	row->add_child(caption);

	theme_type_list = heap_new(OptionButton);
	theme_type_list->set_h_size_flags(SIZE_EXPAND_FILL);
	theme_type_list->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	theme_type_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	theme_type_list->set_accessibility_name(TTRC("Type"));
	// Long type lists get a search field once they pass ten entries.
	theme_type_list->set_search_bar_min_item_count(10);
	theme_type_list->set_search_bar_enabled(true);
	row->add_child(theme_type_list);
	theme_type_list->connect(SCENE_NAME(item_selected), member_callable(this, &ThemeTypeEditor::_list_type_selected));

	add_type_button = heap_new(Button);
	add_type_button->set_tooltip_text(TTRC("Add a type from a list of available types or create a new one."));
	row->add_child(add_type_button);
	add_type_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_add_type_button_cbk));

	rename_type_button = heap_new(Button);
	rename_type_button->set_disabled(true);
	rename_type_button->set_tooltip_text(TTRC("Rename current type."));
	row->add_child(rename_type_button);
	rename_type_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_rename_type_button_cbk));

	theme_type_rename_dialog = heap_new(ConfirmationDialog);
	theme_type_rename_dialog->set_min_size(Size2(256, 64) * EDSCALE);
	theme_type_rename_dialog->set_title(TTRC("Rename Theme Type"));
	add_child(theme_type_rename_dialog);
	theme_type_rename_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &ThemeTypeEditor::_theme_type_rename_dialog_confirmed));

	theme_type_rename_line_edit = heap_new(LineEdit);
	theme_type_rename_line_edit->set_select_all_on_focus(true);
	theme_type_rename_dialog->add_child(theme_type_rename_line_edit);
	// Enter in the field confirms the dialog.
	theme_type_rename_dialog->register_text_enter(theme_type_rename_line_edit);

	remove_type_button = heap_new(Button);
	remove_type_button->set_disabled(true);
	remove_type_button->set_tooltip_text(TTRC("Remove current type."));
	row->add_child(remove_type_button);
	remove_type_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_remove_type_button_cbk));
}

void ThemeTypeEditor::_build_default_items_row(VBoxContainer *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_parent->add_child(row);

	show_default_items_button = heap_new(CheckButton);
	show_default_items_button->set_h_size_flags(SIZE_EXPAND_FILL);
	show_default_items_button->set_text(TTRC("Show Default"));
	show_default_items_button->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
	show_default_items_button->set_tooltip_text(TTRC("Show default type items alongside items that have been overridden."));
	show_default_items_button->set_pressed(true);
	row->add_child(show_default_items_button);
	show_default_items_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_update_type_items));

	Button *override_all_button = heap_new(Button);
	override_all_button->set_h_size_flags(SIZE_EXPAND_FILL);
	override_all_button->set_text(TTRC("Override All"));
	override_all_button->set_tooltip_text(TTRC("Override all default type items."));
	row->add_child(override_all_button);
	override_all_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_add_default_type_items));
}

void ThemeTypeEditor::_build_item_tabs(VBoxContainer *in_parent) {
	data_type_tabs = heap_new(TabContainer);
	data_type_tabs->set_use_hidden_tabs_for_min_size(true);
	data_type_tabs->set_tab_alignment(TabBar::ALIGNMENT_CENTER);
	data_type_tabs->set_v_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(data_type_tabs);

	for (int kind = 0; kind < Theme::DATA_TYPE_MAX; kind++) {
		items_lists[kind] = _create_item_list((Theme::DataType)kind);
		data_type_tabs->set_tab_tooltip(data_type_tabs->get_tab_count() - 1, item_tab_tooltips[kind]);
	}

	_build_variation_tab();
}

void ThemeTypeEditor::_build_variation_tab() {
	VBoxContainer *page = heap_new(VBoxContainer);
	page->set_custom_minimum_size(Size2(0, 160) * EDSCALE);
	data_type_tabs->add_child(page);
	data_type_tabs->set_tab_title(data_type_tabs->get_tab_count() - 1, "");

	ScrollContainer *scroller = heap_new(ScrollContainer);
	scroller->set_v_size_flags(SIZE_EXPAND_FILL);
	scroller->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	page->add_child(scroller);

	VBoxContainer *settings = heap_new(VBoxContainer);
	settings->set_h_size_flags(SIZE_EXPAND_FILL);
	scroller->add_child(settings);

	VBoxContainer *variation_box = heap_new(VBoxContainer);
	settings->add_child(variation_box);

	HBoxContainer *base_row = heap_new(HBoxContainer);
	variation_box->add_child(base_row);

	Label *base_caption = heap_new(Label);
	base_row->add_child(base_caption);
	base_caption->set_text(TTRC("Base Type"));
	base_caption->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	type_variation_edit = heap_new(LineEdit);
	base_row->add_child(type_variation_edit);
	type_variation_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	type_variation_edit->set_accessibility_name(TTRC("Base Type"));
	type_variation_edit->connect(SCENE_NAME(text_changed), member_callable(this, &ThemeTypeEditor::_type_variation_changed));
	type_variation_edit->connect(SCENE_NAME(focus_exited), member_callable(this, &ThemeTypeEditor::_update_type_items));

	type_variation_button = heap_new(Button);
	base_row->add_child(type_variation_button);
	type_variation_button->set_tooltip_text(TTRC("Select the variation base type from a list of available types."));
	type_variation_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_add_type_variation_cbk));

	type_variation_locked = heap_new(Label);
	variation_box->add_child(type_variation_locked);
	type_variation_locked->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	type_variation_locked->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	type_variation_locked->set_text(TTRC("A type associated with a built-in class cannot be marked as a variation of another type."));
	type_variation_locked->hide();
}

ThemeTypeEditor::ThemeTypeEditor() {
	VBoxContainer *main_column = heap_new(VBoxContainer);
	add_child(main_column);

	_build_type_row(main_column);
	_build_default_items_row(main_column);
	_build_item_tabs(main_column);

	add_type_dialog = heap_new(ThemeTypeDialog);
	add_child(add_type_dialog);
	add_type_dialog->connect("type_selected", member_callable(this, &ThemeTypeEditor::_add_type_dialog_selected));

	// Several edits of the theme often come in a burst. One rebuild after the burst is enough.
	update_debounce_timer = heap_new(Timer);
	update_debounce_timer->set_one_shot(true);
	update_debounce_timer->set_wait_time(0.5);
	update_debounce_timer->connect("timeout", member_callable(this, &ThemeTypeEditor::_update_type_list));
	add_child(update_debounce_timer);
}

/**************************************************************************/
/*  history_dock.cpp                                                      */

#include "history_dock.h"

#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/tree.h"

struct SortActionsByTimestamp {
	bool operator()(const EditorUndoRedoManager::Action &l, const EditorUndoRedoManager::Action &r) const {
		return l.timestamp > r.timestamp;
	}
};

void HistoryDock::on_history_changed() {
	if (is_visible_in_stage()) {
		refresh_history();
	} else {
		need_refresh = true;
	}
}

StringName HistoryDock::get_action_icon(const String &in_name_arg) {
	// shortcut: names in another language fall back to the pencil, give actions a kind when that matters.
	static const char *const verbs[][2] = {
		{ "add", "Add" },
		{ "create", "Add" },
		{ "duplicate", "Add" },
		{ "instantiate", "Add" },
		{ "paste", "Add" },
		{ "cut", "Remove" },
		{ "delete", "Remove" },
		{ "remove", "Remove" },
		{ "move", "ToolMove" },
		{ "translate", "ToolMove" },
		{ "rotate", "ToolRotate" },
		{ "scale", "ToolScale" },
	};
	const String verb = in_name_arg.get_slice(" ", 0).to_lower();
	for (const char *const *pair : verbs) {
		if (verb == pair[0]) {
			return StringName(pair[1]);
		}
	}
	return StringName("Edit");
}

String HistoryDock::get_time_text(double in_seconds_ago) {
	if (in_seconds_ago < 60) {
		return TTR("just now");
	}
	if (in_seconds_ago < 3600) {
		return vformat(TTR("%d min ago"), int(in_seconds_ago / 60));
	}
	if (in_seconds_ago < 86400) {
		return vformat(TTR("%d h ago"), int(in_seconds_ago / 3600));
	}
	const int days = in_seconds_ago / 86400;
	return vformat(TTRN("%d day ago", "%d days ago", days), days);
}

void HistoryDock::_add_row(int in_index, const String &in_text, const StringName &in_icon, double in_timestamp) {
	TreeItem *item = action_list->create_item(action_list->get_root());
	item->set_metadata(0, in_index);
	item->set_text(0, in_text);
	item->set_tooltip_text(0, in_text);
	item->set_icon(0, get_editor_theme_icon(in_icon));
	// A trimmed cell asks for no width, and this column has none of its own.
	item->set_text_overrun_behavior(1, TextSystem::OVERRUN_NO_TRIMMING);
	item->set_metadata(2, in_timestamp);
	item->set_text_alignment(2, HORIZONTAL_ALIGNMENT_RIGHT);
}

void HistoryDock::refresh_history() {
	action_list->clear();
	action_list->create_item();
	need_refresh = false;
	bool include_scene = current_scene_chip->is_pressed();
	bool include_global = global_history_chip->is_pressed();

	const EditorUndoRedoManager::History &current_scene_history = ur_manager->get_or_create_history(EditorNode::get_editor_data().get_current_edited_scene_history_id());
	const EditorUndoRedoManager::History &global_history = ur_manager->get_or_create_history(EditorUndoRedoManager::GLOBAL_HISTORY);

	Vector<EditorUndoRedoManager::Action> full_history;
	{
		int full_size = 0;
		if (include_scene) {
			full_size += current_scene_history.redo_stack.size() + current_scene_history.undo_stack.size();
		}
		if (include_global) {
			full_size += global_history.redo_stack.size() + global_history.undo_stack.size();
		}
		full_history.resize(full_size);
	}

	int i = 0;
	if (include_scene) {
		for (const EditorUndoRedoManager::Action &E : current_scene_history.redo_stack) {
			full_history.write[i] = E;
			i++;
		}
		for (const EditorUndoRedoManager::Action &E : current_scene_history.undo_stack) {
			full_history.write[i] = E;
			i++;
		}
	}
	if (include_global) {
		for (const EditorUndoRedoManager::Action &E : global_history.redo_stack) {
			full_history.write[i] = E;
			i++;
		}
		for (const EditorUndoRedoManager::Action &E : global_history.undo_stack) {
			full_history.write[i] = E;
			i++;
		}
	}

	full_history.sort_custom<SortActionsByTimestamp>();
	action_count = full_history.size();
	_add_row(action_count, TTR("The beginning"), StringName("History"), 0);
	for (int index = action_count - 1; index >= 0; index--) {
		const EditorUndoRedoManager::Action &action = full_history[index];
		_add_row(index, action.action_name, get_action_icon(action.action_name), action.timestamp);
	}
	_update_times();
	refresh_version();
}

void HistoryDock::_update_times() {
	const double now = OS::get_singleton()->get_unix_time();
	TreeItem *root = action_list->get_root();
	for (TreeItem *item = root ? root->get_first_child() : nullptr; item; item = item->get_next()) {
		const double stamp = item->get_metadata(2);
		item->set_text(2, stamp > 0 ? get_time_text(now - stamp) : String());
	}
}

void HistoryDock::_style_rows() {
	const Color tint = get_theme_color(CACHED_NAME("dock_tint_color"), EditorStringName(Editor));
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	const Color dim = get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor));
	TreeItem *root = action_list->get_root();
	for (TreeItem *item = root ? root->get_first_child() : nullptr; item; item = item->get_next()) {
		const int index = item->get_metadata(0);
		const bool here = index == current_version;
		const bool undone = index < current_version;
		item->set_text(1, here ? TTR("You are here") : (undone ? TTR("Undone") : String()));
		for (int column = 0; column < action_list->get_columns(); column++) {
			item->clear_custom_color(column);
			item->clear_custom_bg_color(column);
			if (undone) {
				item->set_custom_color(column, dim);
			}
			if (here) {
				item->set_custom_bg_color(column, tint);
			}
		}
		item->set_custom_color(2, dim);
		item->set_icon_modulate(0, Color(1, 1, 1, undone ? 0.4 : 1.0));
		if (here) {
			item->set_custom_color(1, accent);
			// The selection follows where you are, so the arrow keys carry on from there.
			action_list->set_block_signals(true);
			item->select(0);
			action_list->set_block_signals(false);
			action_list->scroll_to_item(item);
		}
	}
	undo_button->set_disabled(current_version >= action_count);
	redo_button->set_disabled(current_version <= 0);
}

void HistoryDock::on_version_changed() {
	if (is_visible_in_stage()) {
		refresh_version();
	} else {
		need_refresh = true;
	}
}

void HistoryDock::refresh_version() {
	int idx = 0;
	bool include_scene = current_scene_chip->is_pressed();
	bool include_global = global_history_chip->is_pressed();

	const EditorUndoRedoManager::History &current_scene_history = ur_manager->get_or_create_history(EditorNode::get_editor_data().get_current_edited_scene_history_id());
	const EditorUndoRedoManager::History &global_history = ur_manager->get_or_create_history(EditorUndoRedoManager::GLOBAL_HISTORY);
	double newest_undo_timestamp = 0;

	if (include_scene && !current_scene_history.undo_stack.is_empty()) {
		newest_undo_timestamp = current_scene_history.undo_stack.front()->get().timestamp;
	}

	if (include_global && !global_history.undo_stack.is_empty()) {
		double global_undo_timestamp = global_history.undo_stack.front()->get().timestamp;
		if (global_undo_timestamp > newest_undo_timestamp) {
			newest_undo_timestamp = global_undo_timestamp;
		}
	}

	if (include_scene) {
		int skip = 0;
		for (const EditorUndoRedoManager::Action &E : current_scene_history.redo_stack) {
			if (E.timestamp < newest_undo_timestamp) {
				skip++;
			} else {
				break;
			}
		}
		idx += current_scene_history.redo_stack.size() - skip;
	}

	if (include_global) {
		int skip = 0;
		for (const EditorUndoRedoManager::Action &E : global_history.redo_stack) {
			if (E.timestamp < newest_undo_timestamp) {
				skip++;
			} else {
				break;
			}
		}
		idx += global_history.redo_stack.size() - skip;
	}

	current_version = idx;
	_style_rows();
}

void HistoryDock::save_layout_to_config(Ref<ConfigFile> &in_layout, const String &in_section) const {
	in_layout->set_value(in_section, "include_scene", current_scene_chip->is_pressed());
	in_layout->set_value(in_section, "include_global", global_history_chip->is_pressed());
}

void HistoryDock::load_layout_from_config(const Ref<ConfigFile> &in_layout, const String &in_section) {
	current_scene_chip->set_pressed_no_signal(in_layout->get_value(in_section, "include_scene", true));
	global_history_chip->set_pressed_no_signal(in_layout->get_value(in_section, "include_global", true));
	refresh_history();
}

// Undoes or redoes one action in the histories the chips show. False when there is none left.
bool HistoryDock::_apply_one(bool in_undo) {
	const bool include_scene = current_scene_chip->is_pressed();
	const bool include_global = global_history_chip->is_pressed();
	if (include_scene && include_global) {
		return in_undo ? ur_manager->undo() : ur_manager->redo();
	}
	if (!include_scene && !include_global) {
		return false;
	}
	const int history = include_scene ? EditorNode::get_editor_data().get_current_edited_scene_history_id() : EditorUndoRedoManager::GLOBAL_HISTORY;
	return in_undo ? ur_manager->undo_history(history) : ur_manager->redo_history(history);
}

void HistoryDock::seek_history(int in_index) {
	while (current_version < in_index && _apply_one(true)) {
	}
	while (current_version > in_index && _apply_one(false)) {
	}
}

void HistoryDock::_row_selected() {
	TreeItem *item = action_list->get_selected();
	if (!item) {
		return;
	}
	seek_history(item->get_metadata(0));
}

void HistoryDock::_notification(int in_notification) {
	switch (in_notification) {
		case NOTIFICATION_START: {
			EditorNode::get_singleton()->connect("scene_changed", member_callable(this, &HistoryDock::on_history_changed));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			undo_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("UndoRedo")));
			redo_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Redo")));
			on_history_changed();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage() && need_refresh) {
				refresh_history();
			}
		} break;
	}
}

HistoryDock::HistoryDock() {
	set_name(TTRC("History"));
	set_icon_name("History");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("docks/open_history", TTRC("Open History Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(DOCK_LAYOUT_VERTICAL | DOCK_LAYOUT_HORIZONTAL | DOCK_LAYOUT_FLOATING);

	ur_manager = EditorUndoRedoManager::get_singleton();
	ur_manager->connect("history_changed", member_callable(this, &HistoryDock::on_history_changed));
	ur_manager->connect("version_changed", member_callable(this, &HistoryDock::on_version_changed));

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);

	HFlowContainer *bar = heap_new(HFlowContainer);
	main_vb->add_child(bar);

	for (Button **chip : { &current_scene_chip, &global_history_chip }) {
		*chip = heap_new(Button);
		(*chip)->set_toggle_mode(true);
		(*chip)->set_pressed(true);
		(*chip)->set_theme_type_variation("EditorLogFilterButton");
		(*chip)->connect(SCENE_NAME(toggled), member_callable(this, &HistoryDock::refresh_history).unbind(1));
		bar->add_child(*chip);
	}
	current_scene_chip->set_text(TTRC("This scene"));
	global_history_chip->set_text(TTRC("Whole project"));

	Control *gap = heap_new(Control);
	gap->set_h_size_flags(SIZE_EXPAND_FILL);
	bar->add_child(gap);

	undo_button = heap_new(Button);
	undo_button->set_text(TTRC("Undo"));
	undo_button->connect(SCENE_NAME(pressed), member_callable(this, &HistoryDock::_apply_one).bind(true));
	bar->add_child(undo_button);

	redo_button = heap_new(Button);
	redo_button->set_text(TTRC("Redo"));
	redo_button->connect(SCENE_NAME(pressed), member_callable(this, &HistoryDock::_apply_one).bind(false));
	bar->add_child(redo_button);

	PanelContainer *card = heap_new(PanelContainer);
	card->set_theme_type_variation("DockCard");
	card->set_v_size_flags(SIZE_EXPAND_FILL);
	main_vb->add_child(card);

	action_list = heap_new(Tree);
	action_list->set_theme_type_variation("DockCardTree");
	action_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	action_list->set_hide_root(true);
	action_list->set_hide_folding(true);
	action_list->set_select_mode(Tree::SELECT_ROW);
	action_list->set_columns(3);
	action_list->set_column_clip_content(0, true);
	action_list->set_column_expand(1, false);
	action_list->set_column_expand(2, false);
	action_list->set_column_custom_minimum_width(2, 96 * EDSCALE);
	card->add_child(action_list);
	action_list->connect(SCENE_NAME(item_selected), member_callable(this, &HistoryDock::_row_selected), CONNECT_DEFERRED);

	Timer *clock = heap_new(Timer);
	clock->set_wait_time(30);
	clock->set_autostart(true);
	clock->connect("timeout", member_callable(this, &HistoryDock::_update_times));
	add_child(clock);
}

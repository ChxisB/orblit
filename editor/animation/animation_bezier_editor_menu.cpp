/**************************************************************************/
/*  animation_bezier_editor_menu.cpp                                      */

#include "core/string/translation_system.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"

namespace {

struct MenuEntry {
	const char *icon;
	const char *text;
	int id;
};

struct HandleChoice {
	int id;
	Animation::HandleMode mode;
	bool auto_tangent;
};

} //namespace

void AnimationBezierTrackEdit::_show_context_menu(const Ref<InputEventMouseButton> &in_event) {
	menu_insert_key = in_event->get_position();
	const bool in_curve_area = menu_insert_key.x >= timeline->get_name_limit() && menu_insert_key.x <= get_size().width;
	if (!in_curve_area || read_only) {
		return;
	}

	const Vector2 popup_pos = get_screen_position() + in_event->get_position();
	const bool picked = _try_select_at_ui_pos(in_event->get_position(), in_event->is_shift_pressed(), false);
	_fill_context_menu(picked || selection.size());

	if (menu->get_item_count()) {
		// The size is reset first, so it fits the entries just added, and then the menu is placed.
		menu->reset_size();
		menu->set_position(popup_pos);
		menu->popup();
	}
}

void AnimationBezierTrackEdit::_fill_context_menu(bool in_has_keys) {
	static const MenuEntry clipboard_entries[] = {
		{ "Duplicate", TTRC("Duplicate Selected Key(s)"), MENU_KEY_DUPLICATE },
		{ "ActionCut", TTRC("Cut Selected Key(s)"), MENU_KEY_CUT },
		{ "ActionCopy", TTRC("Copy Selected Key(s)"), MENU_KEY_COPY },
	};
	static const MenuEntry paste_entry = { "ActionPaste", TTRC("Paste Key(s)"), MENU_KEY_PASTE };
	static const MenuEntry delete_entry = { "Remove", TTRC("Delete Selected Key(s)"), MENU_KEY_DELETE };
	static const MenuEntry handle_entries[] = {
		{ "BezierHandlesFree", TTRC("Make Handles Free"), MENU_KEY_SET_HANDLE_FREE },
		{ "BezierHandlesLinear", TTRC("Make Handles Linear"), MENU_KEY_SET_HANDLE_LINEAR },
		{ "BezierHandlesBalanced", TTRC("Make Handles Balanced"), MENU_KEY_SET_HANDLE_BALANCED },
		{ "BezierHandlesMirror", TTRC("Make Handles Mirrored"), MENU_KEY_SET_HANDLE_MIRRORED },
	};
	static const MenuEntry auto_handle_entries[] = {
		{ "BezierHandlesBalanced", TTRC("Make Handles Balanced (Auto Tangent)"), MENU_KEY_SET_HANDLE_AUTO_BALANCED },
		{ "BezierHandlesMirror", TTRC("Make Handles Mirrored (Auto Tangent)"), MENU_KEY_SET_HANDLE_AUTO_MIRRORED },
	};

	const auto add_entry = [this](const MenuEntry &in_entry) {
		menu->add_icon_item(get_editor_theme_icon(StringName(in_entry.icon)), TTR(in_entry.text), in_entry.id);
	};

	menu->clear();
	menu->add_icon_item(bezier_icon, TTR("Insert Key Here"), MENU_KEY_INSERT);

	if (in_has_keys) {
		menu->add_separator();
		for (const MenuEntry &entry : clipboard_entries) {
			add_entry(entry);
		}
	}
	if (editor->is_key_clipboard_active()) {
		add_entry(paste_entry);
	}
	if (!in_has_keys) {
		return;
	}

	menu->add_separator();
	add_entry(delete_entry);
	menu->add_separator();
	for (const MenuEntry &entry : handle_entries) {
		add_entry(entry);
	}
	menu->add_separator();
	for (const MenuEntry &entry : auto_handle_entries) {
		add_entry(entry);
	}
}

void AnimationBezierTrackEdit::_menu_selected(int in_index) {
	static const HandleChoice handle_choices[] = {
		{ MENU_KEY_SET_HANDLE_FREE, Animation::HANDLE_MODE_FREE, false },
		{ MENU_KEY_SET_HANDLE_LINEAR, Animation::HANDLE_MODE_LINEAR, false },
		{ MENU_KEY_SET_HANDLE_BALANCED, Animation::HANDLE_MODE_BALANCED, false },
		{ MENU_KEY_SET_HANDLE_MIRRORED, Animation::HANDLE_MODE_MIRRORED, false },
		{ MENU_KEY_SET_HANDLE_AUTO_BALANCED, Animation::HANDLE_MODE_BALANCED, true },
		{ MENU_KEY_SET_HANDLE_AUTO_MIRRORED, Animation::HANDLE_MODE_MIRRORED, true },
	};
	for (const HandleChoice &choice : handle_choices) {
		if (choice.id == in_index) {
			_change_selected_keys_handle_mode(choice.mode, choice.auto_tangent);
			return;
		}
	}

	const real_t time = _get_view().get_time(menu_insert_key.x);
	switch (in_index) {
		case MENU_KEY_INSERT:
			_insert_key_at_menu_position(time);
			break;
		case MENU_KEY_DUPLICATE:
			duplicate_selected_keys(time, true);
			break;
		case MENU_KEY_DELETE:
			delete_selection();
			break;
		case MENU_KEY_CUT:
			copy_selected_keys(true);
			break;
		case MENU_KEY_COPY:
			copy_selected_keys(false);
			break;
		case MENU_KEY_PASTE:
			paste_keys(time, true);
			break;
	}
}

void AnimationBezierTrackEdit::_insert_key_at_menu_position(real_t in_time) {
	if (animation->get_track_count() <= 0) {
		return;
	}

	// Nudge the time forward until it is free, so the new key never lands on another one.
	real_t time = _snap_if_enabled(in_time);
	while (animation->track_find_key(selected_track, time, Animation::FIND_MODE_APPROX) != -1) {
		time += 0.001;
	}

	const Array new_point = animation->make_default_bezier_key(_get_view().get_value(menu_insert_key.y));
	const Animation::HandleMode handle_mode = (Animation::HandleMode)editor->bezier_key_mode->get_selected_id();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Bezier Point"));
	undo_redo->add_do_method(animation.ptr(), "track_insert_key", selected_track, time, new_point);
	// The handles of the new key are computed from its neighbors once it exists.
	undo_redo->add_do_method(editor, "_bezier_track_set_key_handle_mode_at_time", animation.ptr(), selected_track, time, handle_mode, Animation::HANDLE_SET_MODE_AUTO);
	// Undo drops the selection first, as the key it may name is about to go.
	undo_redo->add_undo_method(this, "_clear_selection_for_anim", animation);
	undo_redo->add_undo_method(animation.ptr(), "track_remove_key_at_time", selected_track, time);
	_add_key_frame_refresh(undo_redo);
	undo_redo->commit_action();
	queue_redraw();
}

void AnimationBezierTrackEdit::_change_selected_keys_handle_mode(Animation::HandleMode in_mode, bool in_auto) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Update Selected Key Handles"), UndoRedo::MERGE_DISABLE, animation.ptr());

	const Animation::HandleSetMode set_mode = in_auto ? Animation::HANDLE_SET_MODE_AUTO : Animation::HANDLE_SET_MODE_RESET;
	for (const IntPair &key : _get_selection_descending()) {
		// The undo puts back the mode and the handles the key had, as setting a mode can move them.
		undo_redo->add_undo_method(editor, "_bezier_track_set_key_handle_mode", animation.ptr(), key.first, key.second, animation->bezier_track_get_key_handle_mode(key.first, key.second), Animation::HANDLE_SET_MODE_NONE);
		undo_redo->add_undo_method(animation.ptr(), "bezier_track_set_key_in_handle", key.first, key.second, animation->bezier_track_get_key_in_handle(key.first, key.second));
		undo_redo->add_undo_method(animation.ptr(), "bezier_track_set_key_out_handle", key.first, key.second, animation->bezier_track_get_key_out_handle(key.first, key.second));
		undo_redo->add_do_method(editor, "_bezier_track_set_key_handle_mode", animation.ptr(), key.first, key.second, in_mode, set_mode);
	}
	_add_key_frame_refresh(undo_redo);
	undo_redo->commit_action();
}

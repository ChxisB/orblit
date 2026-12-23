/**************************************************************************/
/*  animation_player_blend.cpp                                            */

#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/option_button.h"

namespace {

// One row per animation the current one can blend into, with its blend time in the second column.
void blend_add_row(Tree *in_tree, TreeItem *in_root, const String &in_target, double in_blend_time) {
	TreeItem *row = in_tree->create_item(in_root);
	row->set_editable(0, false);
	row->set_editable(1, true);
	row->set_text(0, in_target);
	row->set_cell_mode(1, TreeItem::CELL_MODE_RANGE);
	row->set_range_config(1, 0, 3600, 0.001);
	row->set_range(1, in_blend_time);
}

// The dialogs act on the selected animation, and a refresh must not feed back into itself.
bool blend_is_blocked(bool in_refreshing, const OptionButton *in_animation) {
	return in_refreshing || !in_animation->has_selectable_items();
}

} //namespace

void AnimationPlayerEditor::_blend_editor_next_changed(const int in_idx_arg) {
	if (!animation->has_selectable_items()) {
		return;
	}

	const String current = animation->get_item_text(animation->get_selected());
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Blend Next Changed"));
	history->add_do_method(player, "animation_set_next", current, blend_editor.next->get_item_text(in_idx_arg));
	history->add_undo_method(player, "animation_set_next", current, player->animation_get_next(current));
	_record_player_changed(history);
	history->commit_action();
}

void AnimationPlayerEditor::_edit_animation_blend() {
	if (blend_is_blocked(updating_blends, animation)) {
		return;
	}

	const Size2 popup_size = Size2(400, 400) * EDSCALE;
	blend_editor.dialog->popup_centered(popup_size);
	_update_animation_blend();
}

void AnimationPlayerEditor::_update_animation_blend() {
	if (blend_is_blocked(updating_blends, animation)) {
		return;
	}

	updating_blends = true;
	blend_editor.tree->clear();
	TreeItem *root = blend_editor.tree->create_item();

	const StringName current = animation->get_item_text(animation->get_selected());
	const StringName queued = player->animation_get_next(current);

	// The first entry of the next list stands for "no animation".
	blend_editor.next->clear();
	blend_editor.next->add_item("", 0);

	bool queued_found = false;
	int entry = 0;
	for (const StringName &target : player->get_sorted_animation_list()) {
		blend_add_row(blend_editor.tree, root, target, player->get_blend_time(current, target));

		blend_editor.next->add_item(target, ++entry);
		if (target == queued) {
			blend_editor.next->select(entry);
			queued_found = true;
		}
	}

	// Reset it, or it goes out of sync and could name a deleted animation.
	if (!queued_found) {
		const int none = 0;
		player->animation_set_next(current, blend_editor.next->get_item_text(none));
		blend_editor.next->select(none);
	}
	updating_blends = false;
}

void AnimationPlayerEditor::_blend_edited() {
	if (blend_is_blocked(updating_blends, animation)) {
		return;
	}

	TreeItem *edited = blend_editor.tree->get_edited();
	if (!edited) {
		return;
	}

	const String current = animation->get_item_text(animation->get_selected());
	updating_blends = true;

	const String target = edited->get_text(0);
	const float blend_time = edited->get_range(1);
	const float previous_time = player->get_blend_time(current, target);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change Blend Time"));
	history->add_do_method(player, "set_blend_time", current, target, blend_time);
	history->add_undo_method(player, "set_blend_time", current, target, previous_time);
	_record_player_changed(history);
	history->commit_action();
	updating_blends = false;
}

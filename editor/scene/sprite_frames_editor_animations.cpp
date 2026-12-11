/**************************************************************************/
/*  sprite_frames_editor_animations.cpp                                   */

#include "editor/editor_node.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/scene/sprite_frames_editor_rules.h"
#include "editor/scene/sprite_frames_editor_undo.h"
#include "editor/settings/editor_settings.h"
#include "scene/planar/animated_sprite_planar.h"
#include "scene/spatial/sprite_spatial.h"

namespace SpriteFramesTree {

void collect_sprites(Entity *in_node, Entity *in_scene_root, const Ref<SpriteFrames> &in_frames, Vector<Entity *> &r_nodes) {
	// Nodes of other scenes that are instanced below the root keep their own frames.
	if (in_node != in_scene_root && in_node->get_owner() != in_scene_root) {
		return;
	}

	AnimatedSprite2D *planar = Object::cast_to<AnimatedSprite2D>(in_node);
	if (planar && planar->get_sprite_frames() == in_frames) {
		r_nodes.push_back(in_node);
	}
	AnimatedSprite3D *spatial = Object::cast_to<AnimatedSprite3D>(in_node);
	if (spatial && spatial->get_sprite_frames() == in_frames) {
		r_nodes.push_back(in_node);
	}

	for (int i = 0; i < in_node->get_child_count(); i++) {
		collect_sprites(in_node->get_child(i), in_scene_root, in_frames, r_nodes);
	}
}

} // namespace SpriteFramesTree

Vector<Entity *> SpriteFramesEditor::_nodes_using_frames() const {
	Vector<Entity *> nodes;
	Entity *scene_root = EditorNode::get_singleton()->get_edited_scene();
	if (scene_root) {
		SpriteFramesTree::collect_sprites(scene_root, scene_root, frames, nodes);
	}
	return nodes;
}

void SpriteFramesEditor::_queue_node_rename_do(SpriteFramesUndo &r_undo, const String &in_old_name, const String &in_new_animation, const String &in_new_autoplay) {
	for (Entity *node : _nodes_using_frames()) {
		if (String(node->call("get_animation")) == in_old_name) {
			r_undo.keep_history_fixed();
			r_undo.do_on(node, "set_animation", in_new_animation);
		}
		if (String(node->call("get_autoplay")) == in_old_name) {
			r_undo.keep_history_fixed();
			r_undo.do_on(node, "set_autoplay", in_new_autoplay);
		}
	}
}

void SpriteFramesEditor::_queue_node_rename_undo(SpriteFramesUndo &r_undo, const String &in_old_name, const String &in_new_animation, const String &in_new_autoplay) {
	for (Entity *node : _nodes_using_frames()) {
		if (String(node->call("get_animation")) == in_old_name) {
			r_undo.keep_history_fixed();
			r_undo.undo_on(node, "set_animation", in_new_animation);
		}
		if (String(node->call("get_autoplay")) == in_old_name) {
			r_undo.keep_history_fixed();
			r_undo.undo_on(node, "set_autoplay", in_new_autoplay);
		}
	}
}

void SpriteFramesEditor::_animation_add() {
	const String name = SpriteFramesRules::fresh_animation_name(*frames.ptr());

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Add Animation"));
	undo.do_frames("add_animation", name);
	undo.undo_frames("remove_animation", name);
	undo.select_animation(name, edited_anim);
	undo.commit();

	anim_tools.list->grab_focus();
}

void SpriteFramesEditor::_animation_duplicate() {
	if (updating || !frames->has_animation(edited_anim)) {
		return;
	}

	const String copy_name = SpriteFramesRules::unique_animation_name(*frames.ptr(), edited_anim);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Duplicate Animation"), UndoRedo::MERGE_DISABLE, EditorNode::get_singleton()->get_edited_scene());
	undo.do_frames("duplicate_animation", edited_anim, copy_name);
	undo.undo_frames("remove_animation", copy_name);
	undo.select_animation(copy_name, edited_anim);
	undo.commit();

	anim_tools.list->grab_focus();
}

void SpriteFramesEditor::_animation_copy() {
	if (!frames->has_animation(edited_anim)) {
		return;
	}
	EditorSettings::get_singleton()->set_resource_clipboard(ClipboardAnimation::from_sprite_frames(frames, edited_anim));
}

void SpriteFramesEditor::_animation_cut() {
	if (!frames->has_animation(edited_anim)) {
		return;
	}

	const Ref<ClipboardAnimation> clipboard = ClipboardAnimation::from_sprite_frames(frames, edited_anim);
	EditorSettings::get_singleton()->set_resource_clipboard(clipboard);
	// The frames are taken from the clipboard copy, so no confirmation is asked.
	_animation_remove_undo_redo(TTR("Cut Animation"), &clipboard->frames);
}

void SpriteFramesEditor::_animation_paste() {
	if (updating) {
		return;
	}
	const Ref<ClipboardAnimation> clipboard = EditorSettings::get_singleton()->get_resource_clipboard();
	if (clipboard.is_null()) {
		return;
	}

	const String pasted_name = SpriteFramesRules::unique_animation_name(*frames.ptr(), clipboard->name);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Paste Animation"), UndoRedo::MERGE_DISABLE, EditorNode::get_singleton()->get_edited_scene());
	undo.do_frames("add_animation", pasted_name);
	undo.undo_frames("remove_animation", pasted_name);
	undo.do_frames("set_animation_speed", pasted_name, clipboard->speed);
	undo.do_frames("set_animation_loop_mode", pasted_name, clipboard->loop);
	for (const ClipboardSpriteFrames::Frame &frame : clipboard->frames) {
		undo.do_frames("add_frame", pasted_name, frame.texture, frame.duration);
	}
	undo.select_animation(pasted_name, edited_anim);
	undo.commit();
}

void SpriteFramesEditor::_animation_remove() {
	if (updating || !frames->has_animation(edited_anim)) {
		return;
	}
	delete_dialog->set_text(TTRC("Delete Animation?"));
	delete_dialog->popup_centered();
}

void SpriteFramesEditor::_animation_remove_confirmed() {
	_animation_remove_undo_redo(TTR("Remove Animation"), nullptr);
}

void SpriteFramesEditor::_animation_remove_undo_redo(const StringName &in_action_name, const Vector<ClipboardSpriteFrames::Frame> *in_frames) {
	const StringName successor = SpriteFramesRules::neighbor_animation(*frames.ptr(), edited_anim);
	const int frame_count = frames->get_frame_count(edited_anim);

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(in_action_name);
	_queue_node_rename_do(undo, edited_anim, successor, "");
	undo.do_frames("remove_animation", edited_anim);
	undo.undo_frames("add_animation", edited_anim);
	_queue_node_rename_undo(undo, edited_anim, edited_anim, edited_anim);
	undo.undo_frames("set_animation_speed", edited_anim, frames->get_animation_speed(edited_anim));
	undo.undo_frames("set_animation_loop_mode", edited_anim, frames->get_animation_loop_mode(edited_anim));
	for (int i = 0; i < frame_count; i++) {
		// A cut brings its own copy of the frames, a plain removal reads them from the animation.
		const Ref<Texture2D> texture = in_frames ? (*in_frames)[i].texture : frames->get_frame_texture(edited_anim, i);
		const float duration = in_frames ? (*in_frames)[i].duration : frames->get_frame_duration(edited_anim, i);
		undo.undo_frames("add_frame", edited_anim, texture, duration);
	}
	undo.select_animation(successor, edited_anim);
	undo.commit();
}

void SpriteFramesEditor::_animation_name_edited() {
	if (updating || !frames->has_animation(edited_anim)) {
		return;
	}

	TreeItem *item = anim_tools.list->get_edited();
	if (!item) {
		return;
	}
	const String requested = item->get_text(0);
	if (requested == String(edited_anim)) {
		return;
	}

	const SpriteFramesRules::Rename rename = SpriteFramesRules::resolve_rename(*frames.ptr(), requested, edited_anim);
	item->set_text(0, rename.name);
	if (rename.is_current) {
		return;
	}

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Rename Animation"));
	undo.do_frames("rename_animation", edited_anim, rename.name);
	undo.undo_frames("rename_animation", rename.name, edited_anim);
	_queue_node_rename_do(undo, edited_anim, rename.name, rename.name);
	_queue_node_rename_undo(undo, edited_anim, edited_anim, edited_anim);
	undo.select_animation(rename.name, edited_anim);
	undo.commit();

	anim_tools.list->grab_focus();
}

void SpriteFramesEditor::_animation_search_text_changed(const String &in_text) {
	_update_library();
}

void SpriteFramesEditor::_animation_loop_pressed() {
	// Nothing is edited once the last animation is removed.
	if (updating || frames.is_null() || !frames->has_animation(edited_anim)) {
		return;
	}

	const SpriteFrames::LoopMode current = frames->get_animation_loop_mode(edited_anim);
	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Change Animation Loop"));
	undo.do_frames("set_animation_loop_mode", edited_anim, SpriteFramesRules::next_loop_mode(current));
	undo.undo_frames("set_animation_loop_mode", edited_anim, current);
	undo.commit_keeping_list();
	_update_anim_loop_button();
}

void SpriteFramesEditor::_animation_speed_resized() {
	anim_tools.speed->update_minimum_size();
}

void SpriteFramesEditor::_animation_speed_changed(double in_value) {
	// Nothing is edited once the last animation is removed.
	if (updating || frames.is_null() || !frames->has_animation(edited_anim)) {
		return;
	}

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Change Animation FPS"), UndoRedo::MERGE_ENDS);
	undo.do_frames("set_animation_speed", edited_anim, in_value);
	undo.undo_frames("set_animation_speed", edited_anim, frames->get_animation_speed(edited_anim));
	undo.commit_keeping_list();
}

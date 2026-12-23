/**************************************************************************/
/*  sprite_frames_editor_sprite.cpp                                       */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/scene/sprite_frames_editor_undo.h"

Vector<SpriteFramesEditor::SpriteLink> SpriteFramesEditor::_sprite_links() {
	Vector<SpriteLink> links;
	links.push_back({ "sprite_frames_changed", member_callable(this, &SpriteFramesEditor::_edit), 0 });
	links.push_back({ SCENE_NAME(animation_changed), member_callable(this, &SpriteFramesEditor::_sync_animation), CONNECT_DEFERRED });
	links.push_back({ SCENE_NAME(animation_finished), member_callable(this, &SpriteFramesEditor::_update_stop_icon), 0 });
	return links;
}

void SpriteFramesEditor::_connect_sprite_node() {
	for (const SpriteLink &link : _sprite_links()) {
		if (!animated_sprite->is_connected(link.signal, link.target)) {
			animated_sprite->connect(link.signal, link.target, link.flags);
		}
	}
}

void SpriteFramesEditor::_remove_sprite_node() {
	if (!animated_sprite) {
		return;
	}
	for (const SpriteLink &link : _sprite_links()) {
		if (animated_sprite->is_connected(link.signal, link.target)) {
			animated_sprite->disconnect(link.signal, link.target);
		}
	}
	animated_sprite = nullptr;
}

void SpriteFramesEditor::_fetch_sprite_node() {
	Entity *selected = nullptr;
	const List<Entity *> &top_nodes = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	if (top_nodes.size() == 1) {
		selected = top_nodes.front()->get();
	}

	// The node is only shown while it uses the frames of this dock.
	const bool shows_node = selected && selected->has_method("get_sprite_frames") && frames == selected->call("get_sprite_frames");
	if (shows_node) {
		animated_sprite = selected;
		_connect_sprite_node();
		_sync_animation();
	} else {
		_remove_sprite_node();
		_update_library(); // Gives the autoplay icon its first state.
	}
	playback.autoplay_container->set_visible(shows_node);
	playback.container->set_visible(shows_node);
}

void SpriteFramesEditor::_edit() {
	if (!animated_sprite) {
		return;
	}
	edit(animated_sprite->call("get_sprite_frames"));
}

void SpriteFramesEditor::_call_on_sprite(const StringName &in_method) {
	if (animated_sprite) {
		animated_sprite->call(in_method);
	}
}

void SpriteFramesEditor::_play_current(const StringName &in_method) {
	if (animated_sprite) {
		animated_sprite->call(in_method, animated_sprite->call("get_animation"));
	}
}

void SpriteFramesEditor::_play_pressed() {
	_call_on_sprite("stop");
	_play_current("play");
	_update_stop_icon();
}

void SpriteFramesEditor::_play_from_pressed() {
	_play_current("play");
	_update_stop_icon();
}

void SpriteFramesEditor::_play_bw_pressed() {
	_call_on_sprite("stop");
	_play_current("play_backwards");
	_update_stop_icon();
}

void SpriteFramesEditor::_play_bw_from_pressed() {
	_play_current("play_backwards");
	_update_stop_icon();
}

void SpriteFramesEditor::_stop_pressed() {
	if (animated_sprite) {
		_call_on_sprite(bool(animated_sprite->call("is_playing")) ? "pause" : "stop");
	}
	_update_stop_icon();
}

void SpriteFramesEditor::_autoplay_pressed() {
	if (updating) {
		return;
	}

	if (animated_sprite) {
		const String current = animated_sprite->call("get_animation");
		const String autoplayed = animated_sprite->call("get_autoplay");

		SpriteFramesUndo undo(this, frames.ptr());
		undo.begin(TTR("Toggle Autoplay"), UndoRedo::MERGE_DISABLE, animated_sprite);
		undo.do_on(animated_sprite, "set_autoplay", current == autoplayed ? String() : current);
		undo.undo_on(animated_sprite, "set_autoplay", autoplayed);
		undo.commit();
	}
	_update_library();
}

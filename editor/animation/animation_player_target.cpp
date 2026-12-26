/**************************************************************************/
/*  animation_player_target.cpp                                           */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "scene/animation/animation_tree.h"
#include "scene/resources/image_texture.h" // IWYU pragma: keep. A Ref<ImageTexture> converts to a texture.

namespace {

struct TargetReadOnly {
	bool current = false;
	bool all = true;
};

bool target_library_lists(const Ref<AnimationLibrary> &in_library, const StringName &in_library_name, const StringName &in_path) {
	LocalVector<StringName> names;
	in_library->get_animation_list(&names);

	const String prefix = AnimationPlayerRules::get_path_prefix(String(in_library_name));
	for (const StringName &listed : names) {
		if (in_path == StringName(prefix + String(listed))) {
			return true;
		}
	}
	return false;
}

// Whether the library of `in_path` can be written to, and whether any library can.
TargetReadOnly target_scan_readonly(const AnimationPlayer *in_player, const StringName &in_path) {
	LocalVector<StringName> libraries;
	in_player->get_animation_library_list(&libraries);

	TargetReadOnly result;
	for (const StringName &library_name : libraries) {
		const Ref<AnimationLibrary> library = in_player->get_animation_library(library_name);
		const bool readonly = EditorNode::get_singleton()->is_resource_read_only(library);
		result.all = result.all && readonly;
		if (target_library_lists(library, library_name, in_path)) {
			result.current = readonly;
		}
	}
	return result;
}

} //namespace

Entity *AnimationPlayerEditor::get_cached_root_node() const {
	return ObjectRegistry::get_instance<Entity>(cached_root_node_id);
}

AnimationMixer *AnimationPlayerEditor::get_editing_node() const {
	return original_node;
}

AnimationPlayer *AnimationPlayerEditor::get_player() const {
	return player;
}

AnimationMixer *AnimationPlayerEditor::fetch_mixer_for_library() const {
	// An AnimationTree keeps its libraries on the AnimationPlayer it points at.
	AnimationTree *source_tree = Object::cast_to<AnimationTree>(original_node);
	if (source_tree) {
		Entity *source_player = source_tree->get_entity_or_null(source_tree->get_animation_player());
		if (source_player) {
			return Object::cast_to<AnimationMixer>(source_player);
		}
	}
	return original_node;
}

void AnimationPlayerEditor::_pin_pressed() {
	StageDock::get_singleton()->get_tree_editor()->update_tree();
}

void AnimationPlayerEditor::_find_player() {
	if (!is_visible() || player) {
		return;
	}

	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (!edited_scene) {
		return;
	}

	TypedArray<Entity> candidates = edited_scene->find_children("", "AnimationPlayer");
	if (candidates.size() == 1) {
		// Replicating EditorNode::_plugin_over_edit to ensure an identical setup as when selecting manually.
		plugin->edit(candidates.front());
		plugin->make_visible(true);
	}
}

void AnimationPlayerEditor::_node_removed(Entity *in_node_arg) {
	if (!player || original_node != in_node_arg) {
		return;
	}

	if (is_dummy) {
		plugin->_clear_dummy_player();
	}
	player = nullptr;
	pin->set_pressed(false);
	_set_recording(false);

	set_frame_enabled(false);
	track_editor->set_animation(Ref<Animation>(), true);
	track_editor->set_root(nullptr);
	_update_player();
	_ensure_dummy_player();
}

void AnimationPlayerEditor::_watch_player(AnimationPlayer *in_player) {
	const Callable on_libraries = member_callable(this, &AnimationPlayerEditor::_animation_libraries_updated);
	if (!in_player->is_connected(CACHED_NAME("animation_list_changed"), on_libraries)) {
		in_player->connect(CACHED_NAME("animation_list_changed"), on_libraries, CONNECT_DEFERRED);
	}
	const Callable on_changed = member_callable(this, &AnimationPlayerEditor::_current_animation_changed);
	if (!in_player->is_connected(CACHED_NAME("current_animation_changed"), on_changed)) {
		in_player->connect(CACHED_NAME("current_animation_changed"), on_changed);
	}
}

void AnimationPlayerEditor::_unwatch_player(AnimationPlayer *in_player) {
	const Callable on_libraries = member_callable(this, &AnimationPlayerEditor::_animation_libraries_updated);
	if (in_player->is_connected(CACHED_NAME("animation_list_changed"), on_libraries)) {
		in_player->disconnect(CACHED_NAME("animation_list_changed"), on_libraries);
	}
	const Callable on_changed = member_callable(this, &AnimationPlayerEditor::_current_animation_changed);
	if (in_player->is_connected(CACHED_NAME("current_animation_changed"), on_changed)) {
		in_player->disconnect(CACHED_NAME("current_animation_changed"), on_changed);
	}
}

void AnimationPlayerEditor::edit(AnimationMixer *in_node_arg, AnimationPlayer *in_player, bool in_is_dummy) {
	if (player && pin->is_pressed()) {
		return; // Ignore, pinned.
	}

	const Callable on_finished = member_callable(this, &AnimationPlayerEditor::_animation_finished);
	if (player) {
		_unwatch_player(player);
		if (player->is_connected(SCENE_NAME(animation_finished), on_finished)) {
			player->disconnect(SCENE_NAME(animation_finished), on_finished);
		}
	}

	// A tree reports a change of its player, and the editor lets go of the pin then.
	AnimationTree *tree = Object::cast_to<AnimationTree>(in_node_arg);
	const Callable on_player_changed = member_callable(this, &AnimationPlayerEditor::unpin);
	if (tree && tree->is_connected(CACHED_NAME("animation_player_changed"), on_player_changed)) {
		tree->disconnect(CACHED_NAME("animation_player_changed"), on_player_changed);
	}

	if (player != in_player) {
		_set_recording(false);
	}
	original_node = in_node_arg;
	player = in_player;
	is_dummy = in_is_dummy;

	if (tree && !tree->is_connected(CACHED_NAME("animation_player_changed"), on_player_changed)) {
		tree->connect(CACHED_NAME("animation_player_changed"), on_player_changed);
	}

	if (player) {
		_watch_player(player);
		if (!player->is_connected(SCENE_NAME(animation_finished), on_finished)) {
			player->connect(SCENE_NAME(animation_finished), on_finished);
		}
		_update_player();
	}

	// Onion skinning follows the player, and stops when there is nothing to draw.
	if (onion.enabled) {
		if (player && animation->has_selectable_items()) {
			_start_onion_skinning();
		} else {
			_stop_onion_skinning();
		}
	}

	library_editor->set_animation_mixer(fetch_mixer_for_library());
	_ensure_dummy_player();
}

void AnimationPlayerEditor::ensure_visibility() {
	if (player) {
		return; // Another player is pinned, so the view stays.
	}

	_animation_edit();
}

void AnimationPlayerEditor::clear() {
	track_editor->clear();
}

Dictionary AnimationPlayerEditor::get_state() const {
	Dictionary state;
	if (is_dummy) {
		return state;
	}

	state["visible"] = is_visible_in_stage();
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (edited_scene && is_visible_in_stage() && player) {
		state["player"] = edited_scene->get_path_to(player);
		state["animation"] = player->get_assigned_animation();
		state["track_editor_state"] = track_editor->get_state();
	}
	return state;
}

void AnimationPlayerEditor::_restore_player(const Dictionary &in_state) {
	Entity *saved = EditorNode::get_singleton()->get_edited_scene()->get_entity(in_state["player"]);
	if (!Object::cast_to<AnimationPlayer>(saved) || !EditorNode::get_singleton()->get_editor_selection()->is_selected(saved)) {
		return;
	}

	if (player) {
		_unwatch_player(player);
	}
	_set_recording(false);
	player = Object::cast_to<AnimationPlayer>(saved);
	_watch_player(player);

	_update_player();
	make_visible();
	set_frame_enabled(true);
	ensure_visibility();

	if (!in_state.has("animation")) {
		return;
	}
	const String saved_animation = in_state["animation"];
	if (!saved_animation.is_empty() && player->has_animation(saved_animation)) {
		_select_anim_by_name(saved_animation);
		_animation_edit();
	}
}

void AnimationPlayerEditor::set_state(const Dictionary &in_state_arg) {
	if (!in_state_arg.has("visible") || !in_state_arg["visible"]) {
		return;
	}
	if (!EditorNode::get_singleton()->get_edited_scene()) {
		return;
	}

	if (in_state_arg.has("player")) {
		_restore_player(in_state_arg);
	}
	if (in_state_arg.has("track_editor_state")) {
		track_editor->set_state(in_state_arg["track_editor_state"]);
	}
}

void AnimationPlayerEditor::_animation_player_changed(Object *in_pl) {
	_update_player();

	const bool library_open = library_editor->is_visible();
	if (blend_editor.dialog->is_visible()) {
		_update_animation_blend();
	}
	if (library_open) {
		library_editor->update_tree();
	}
}

void AnimationPlayerEditor::_list_changed() {
	if (is_visible_in_stage()) {
		_update_player();
	}
}

void AnimationPlayerEditor::_animation_libraries_updated() {
	_animation_player_changed(player);
}

void AnimationPlayerEditor::_set_controls_disabled(bool in_disabled) {
	frame->set_editable(!in_disabled);

	Button *const controls[] = { stop, play, play_bw, play_bw_from, play_from, animation, autoplay, onion_toggle, onion_skinning };
	for (Button *control : controls) {
		control->set_disabled(in_disabled);
	}
}

void AnimationPlayerEditor::_update_animation_list_icons() {
	for (int i = 0; i < animation->get_item_count(); i++) {
		if (animation->is_item_disabled(i) || animation->is_item_separator(i)) {
			continue;
		}

		const String anim_name = animation->get_item_text(i);
		const bool is_reset = anim_name == SCENE_NAME(RESET);
		Ref<Texture2D> icon;
		if (anim_name == player->get_autoplay()) {
			icon = is_reset ? Ref<Texture2D>(autoplay_reset_icon) : autoplay_icon;
		} else if (is_reset) {
			icon = reset_icon;
		}
		animation->set_item_icon(i, icon);
	}
}

void AnimationPlayerEditor::_ensure_dummy_player() {
	const bool dummy_exists = is_dummy && player && original_node;
	if (dummy_exists) {
		// The dummy only runs while the editor is shown.
		const bool shown = is_visible();
		player->set_active(shown);
		original_node->set_editing(shown);
	}

	const int selected = animation->get_selected();
	autoplay->set_disabled(selected == -1 || animation->get_item_text(selected).is_empty() || dummy_exists);

	if (track_editor) {
		track_editor->show_dummy_player_warning(dummy_exists);
	}
}

void AnimationPlayerEditor::_fill_animation_list(ListScan &out_scan) {
	LocalVector<StringName> libraries;
	player->get_animation_library_list(&libraries);
	out_scan.all_readonly = libraries.size() > 0;

	for (const StringName &library_name : libraries) {
		if (library_name != StringName()) {
			animation->add_separator(library_name);
		}

		// Adding, removing and renaming are off when the libraries cannot be written to.
		const Ref<AnimationLibrary> anim_library = player->get_animation_library(library_name);
		const bool readonly = EditorNode::get_singleton()->is_resource_read_only(anim_library);
		if (!readonly) {
			out_scan.all_readonly = false;
		} else if (library_name == StringName()) {
			out_scan.global_readonly = true;
		}

		LocalVector<StringName> names;
		anim_library->get_animation_list(&names);
		const String prefix = AnimationPlayerRules::get_path_prefix(String(library_name));
		for (const StringName &listed : names) {
			const String path = prefix + String(listed);
			if (listed == SCENE_NAME(RESET)) {
				out_scan.reset_index = animation->get_item_count();
			}
			animation->add_item(path);
			if (player->get_assigned_animation() == path) {
				out_scan.active_idx = animation->get_selectable_item(true);
			}
			out_scan.no_anims_found = false;
		}
	}
}

void AnimationPlayerEditor::_pick_listed_animation(const ListScan &in_scan) {
	int item = in_scan.active_idx;
	if (item == -1 && animation->has_selectable_items()) {
		// The RESET animation is preferred when nothing was playing.
		item = in_scan.reset_index != -1 ? in_scan.reset_index : animation->get_selectable_item();
	}
	if (item == -1) {
		_animation_selected(0);
		return;
	}

	autoplay->set_pressed(animation->get_item_text(item) == player->get_autoplay());
	animation->select(item);
	_animation_selected(item);
}

void AnimationPlayerEditor::_show_picked_animation() {
	const Ref<Animation> anim = player->get_animation(animation->get_item_text(animation->get_selected()));
	track_editor->set_animation(anim, EditorNode::get_singleton()->is_resource_read_only(anim));

	Entity *root = player->get_entity_or_null(player->get_root_node());
	if (root) {
		track_editor->set_root(root);
	}
}

void AnimationPlayerEditor::_update_player() {
	updating = true;

	const bool no_player = player == nullptr;
	pin->set_disabled(no_player);
	tool_anim->set_disabled(no_player);
	_set_controls_disabled(no_player);
	animation->clear();

	// The flag stays set when there is no player, and the next frame notification clears it.
	if (!player) {
		AnimationPlayerEditor::get_singleton()->get_track_editor()->update_keying();
		_update_board();
		return;
	}

	ListScan scan;
	_fill_animation_list(scan);
	_set_tool_disabled(TOOL_NEW_ANIM, scan.all_readonly || (scan.no_anims_found && scan.global_readonly));
	_update_animation_list_icons();

	updating = false;
	_pick_listed_animation(scan);

	if (scan.no_anims_found) {
		_set_controls_disabled(true);
	} else {
		_show_picked_animation();
	}
	_update_animation();
	_update_board();
}

void AnimationPlayerEditor::_current_animation_changed(const StringName &in_name_arg) {
	if (!is_visible_in_stage()) {
		return;
	}
	if (finishing) {
		finishing = false; // The frame notification clears it as well, this is for safety.
		return;
	}
	if (in_name_arg.is_empty()) {
		// An empty name means the player stopped, so the timeline goes back to the start.
		const double start = 0.0;
		frame->set_value(start);
		track_editor->set_anim_pos(start);
		_update_animation();
		return;
	}

	const Ref<Animation> anim = player->get_animation(in_name_arg);
	if (anim.is_null()) {
		return;
	}

	const TargetReadOnly readonly = target_scan_readonly(player, in_name_arg);
	track_editor->set_animation(anim, EditorNode::get_singleton()->is_resource_read_only(anim));
	_update_animation();

	_set_tool_disabled(TOOL_EDIT_TRANSITIONS, false);
	_set_tool_disabled(TOOL_EDIT_RESOURCE, false);
	_set_tool_disabled(TOOL_RENAME_ANIM, readonly.current);
	_set_tool_disabled(TOOL_REMOVE_ANIM, readonly.current);
	_set_tool_disabled(TOOL_DUPLICATE_ANIM, readonly.all);
}

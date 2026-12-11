/**************************************************************************/
/*  animation_track_editor_add_track.cpp                                  */

#include "editor/animation/animation_insert_rules.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/stage_editor.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/animation/animation_player.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/tree.h"

namespace {

// Reads the key value of a position, rotation or scale track from the node it points to.
bool read_transform_key_value(Animation::TrackType in_type, Entity *in_node, Variant &out_value) {
	const Entity3D *base = Object::cast_to<Entity3D>(in_node);
	if (!base) {
		EditorNode::get_singleton()->show_warning(TTR("Track is not of type Node3D, can't insert key"));
		return false;
	}

	switch (in_type) {
		case Animation::TYPE_POSITION_3D:
			out_value = base->get_position();
			break;
		case Animation::TYPE_ROTATION_3D:
			out_value = base->get_transform().basis.operator Quaternion();
			break;
		default:
			out_value = base->get_scale();
			break;
	}
	return true;
}

bool read_blend_shape_key_value(const EntityPath &in_path, Entity *in_node, Variant &out_value) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_node);
	if (!mesh) {
		EditorNode::get_singleton()->show_warning(TTR("Track is not of type MeshInstance3D, can't insert key"));
		return false;
	}
	out_value = mesh->get_blend_shape_value(mesh->find_blend_shape_by_name(in_path.get_subname(0)));
	return true;
}

Dictionary make_empty_audio_key() {
	Dictionary key;
	key["stream"] = Ref<Resource>();
	key["start_offset"] = 0;
	key["end_offset"] = 0;
	return key;
}

} //namespace

void AnimationTrackEditor::_add_track(int in_type_arg) {
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	if (!player) {
		RETURN_AFTER_ERROR_EDITOR_MSG("No AnimationPlayer is currently being edited.");
	}
	Entity *root_node = player->get_entity_or_null(player->get_root_node());
	if (!root_node) {
		EditorNode::get_singleton()->show_warning(TTR("Not possible to add a new track without a root"));
		return;
	}
	adding_track_type = in_type_arg;

	const AnimationInsertRules::TrackTarget target = AnimationInsertRules::get_track_target(Animation::TrackType(adding_track_type));
	pick_track->set_valid_types(target.classes);
	pick_track->set_title(target.pick_title);
	pick_track->popup_scenetree_dialog(nullptr, root_node);
	pick_track->get_filter_line_edit()->clear();
	pick_track->get_filter_line_edit()->grab_focus();
}

void AnimationTrackEditor::_select_new_track_property(const EntityPath &in_path_to, const Vector<Variant::Type> &in_filter, Entity *in_node) {
	adding_track_path = in_path_to;
	prop_selector->set_type_filter(in_filter);
	prop_selector->select_property_from_instance(in_node);
}

void AnimationTrackEditor::_insert_plain_track(const EntityPath &in_path_to) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Track"));
	history->add_do_method(animation.ptr(), "add_track", adding_track_type);
	history->add_do_method(animation.ptr(), "track_set_path", animation->get_track_count(), in_path_to);
	history->add_undo_method(animation.ptr(), "remove_track", animation->get_track_count());
	history->commit_action();
}

void AnimationTrackEditor::_new_track_node_selected(EntityPath in_path) {
	RETURN_IF_NULL(root);
	Entity *node = get_entity_or_null(in_path);
	RETURN_IF_NULL(node);
	const EntityPath path_to = root->get_path_to(node, true);

	const AnimationInsertRules::TrackTarget target = AnimationInsertRules::get_track_target(Animation::TrackType(adding_track_type));
	if (!AnimationInsertRules::is_track_target_node(target, *node)) {
		EditorNode::get_singleton()->show_warning(target.wrong_node_warning);
		return;
	}
	if (adding_track_type == Animation::TYPE_ANIMATION && node == AnimationPlayerEditor::get_singleton()->get_player()) {
		EditorNode::get_singleton()->show_warning(TTR("AnimationPlayer can't animate itself, only other players."));
		return;
	}

	switch (adding_track_type) {
		case Animation::TYPE_VALUE:
			_select_new_track_property(path_to, Vector<Variant::Type>(), node);
			break;
		case Animation::TYPE_BLEND_SHAPE:
			_select_new_track_property(path_to, Vector<Variant::Type>({ Variant::FLOAT }), node);
			break;
		case Animation::TYPE_BEZIER:
			_select_new_track_property(path_to, AnimationInsertRules::get_bezier_value_types(), node);
			break;
		default:
			_insert_plain_track(path_to);
			break;
	}
}

void AnimationTrackEditor::_add_bezier_tracks(const String &in_full_path, const NewTrackOptions &in_options) {
	bool valid = false;
	const Vector<String> subindices = AnimationInsertRules::get_bezier_subindices(_probe_property_hint(in_full_path).type, valid);
	if (!valid) {
		EditorNode::get_singleton()->show_warning(TTR("Invalid track for Bezier (no suitable sub-properties)"));
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Bezier Track"));
	const int base_track = animation->get_track_count();
	for (int i = 0; i < subindices.size(); i++) {
		const int track_idx = base_track + i;
		history->add_do_method(animation.ptr(), "add_track", adding_track_type);
		history->add_do_method(animation.ptr(), "track_set_path", track_idx, in_full_path + subindices[i]);
		history->add_do_method(animation.ptr(), "track_set_interpolation_type", track_idx, in_options.interpolation);
		history->add_do_method(animation.ptr(), "track_set_interpolation_loop_wrap", track_idx, in_options.loop_wrap);
		// Each undo drops the track now at `base_track`, so they unwind in order.
		history->add_undo_method(animation.ptr(), "remove_track", base_track);
	}
	history->commit_action();
}

void AnimationTrackEditor::_add_property_track(const String &in_name_arg, const NewTrackOptions &in_options) {
	const bool is_blend_shape = adding_track_type == Animation::TYPE_BLEND_SHAPE;
	String full_path = String(adding_track_path) + ":" + in_name_arg;
	if (is_blend_shape) {
		// A blend shape property is named "blend_shapes/<name>", and the track only keeps the name.
		const PackedStringArray parts = in_name_arg.split("/");
		if (!parts.is_empty()) {
			full_path = String(adding_track_path) + ":" + parts[parts.size() - 1];
		}
	}

	const int track_idx = animation->get_track_count();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Track"));
	history->add_do_method(animation.ptr(), "add_track", adding_track_type);
	history->add_do_method(animation.ptr(), "track_set_path", track_idx, full_path);
	history->add_do_method(animation.ptr(), "track_set_interpolation_type", track_idx, in_options.interpolation);
	history->add_do_method(animation.ptr(), "track_set_interpolation_loop_wrap", track_idx, in_options.loop_wrap);
	if (!is_blend_shape) {
		history->add_do_method(animation.ptr(), "value_track_set_update_mode", track_idx, in_options.update_mode);
	}
	history->add_undo_method(animation.ptr(), "remove_track", track_idx);
	history->commit_action();
}

void AnimationTrackEditor::_new_track_property_selected(const String &in_name_arg) {
	const String full_path = String(adding_track_path) + ":" + in_name_arg;
	const NewTrackOptions options = _get_new_track_options(full_path);
	if (adding_track_type == Animation::TYPE_BEZIER) {
		_add_bezier_tracks(full_path, options);
	} else {
		_add_property_track(in_name_arg, options);
	}
}

bool AnimationTrackEditor::_read_new_key_value(int in_track, Entity *in_node, Variant &out_value) {
	const Animation::TrackType type = animation->track_get_type(in_track);
	switch (type) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			return read_transform_key_value(type, in_node, out_value);
		case Animation::TYPE_BLEND_SHAPE:
			return read_blend_shape_key_value(animation->track_get_path(in_track), in_node, out_value);
		case Animation::TYPE_VALUE: {
			EntityPath base_path;
			_find_hint_for_track(in_track, base_path, &out_value);
			return true;
		}
		case Animation::TYPE_BEZIER: {
			EntityPath base_path;
			Variant current;
			_find_hint_for_track(in_track, base_path, &current);
			out_value = animation->make_default_bezier_key(current);
			return true;
		}
		case Animation::TYPE_AUDIO:
			out_value = make_empty_audio_key();
			return true;
		case Animation::TYPE_ANIMATION:
			out_value = StringName("[stop]");
			return true;
		default:
			// Method tracks are handled before this, so every other type is covered.
			ASSERT_IN_DEV_BUILD(false);
			return true;
	}
}

void AnimationTrackEditor::_insert_key_from_track(float in_ofs, int in_track) {
	if (read_only) {
		popup_read_only_dialog();
		return;
	}

	RETURN_IF_BAD_INDEX(in_track, animation->get_track_count());

	if (snap_keys->is_pressed() && step->get_value() != 0) {
		in_ofs = snap_time(in_ofs);
	}
	resolve_insertion_offset(in_ofs);

	Entity *node = root->get_entity_or_null(animation->track_get_path(in_track));
	if (!node) {
		EditorNode::get_singleton()->show_warning(TTR("Track path is invalid, so can't add a key."));
		return;
	}

	if (animation->track_get_type(in_track) == Animation::TYPE_METHOD) {
		// The key is added when the method picker answers.
		method_selector->select_method_from_instance(node);
		insert_key_from_track_call_ofs = in_ofs;
		insert_key_from_track_call_track = in_track;
		return;
	}

	InsertData to_insert;
	to_insert.path = animation->track_get_path(in_track);
	to_insert.advance = false;
	to_insert.track_idx = in_track;
	to_insert.type = animation->track_get_type(in_track);
	// TRANSLATORS: This describes the target of new animation track, will be inserted into another string.
	to_insert.query = vformat(TTR("node '%s'"), node->get_name());
	to_insert.time = in_ofs;
	if (!_read_new_key_value(in_track, node, to_insert.value)) {
		return;
	}
	_query_insert(to_insert);
}

void AnimationTrackEditor::_add_method_key(const String &in_method) {
	const EntityPath track_path = animation->track_get_path(insert_key_from_track_call_track);
	if (!root->has_entity(track_path)) {
		EditorNode::get_singleton()->show_warning(TTR("Track path is invalid, so can't add a method key."));
		return;
	}
	Entity *base = root->get_entity_or_null(track_path);
	RETURN_IF_NULL(base);

	List<MethodInfo> methods;
	base->get_method_list(&methods);
	const MethodInfo *found = nullptr;
	for (const MethodInfo &info : methods) {
		if (info.name == in_method) {
			found = &info;
			break;
		}
	}
	if (!found) {
		EditorNode::get_singleton()->show_warning(TTR("Method not found in object:") + " " + in_method);
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Method Track Key"));
	history->add_do_method(animation.ptr(), "track_insert_key", insert_key_from_track_call_track, insert_key_from_track_call_ofs, AnimationInsertRules::make_method_key(*found));
	history->add_undo_method(this, "_clear_selection_for_anim", animation);
	history->add_undo_method(animation.ptr(), "track_remove_key_at_time", insert_key_from_track_call_track, insert_key_from_track_call_ofs);
	history->commit_action();
}

void AnimationTrackEditor::_pick_track_select_recursive(TreeItem *in_item, const String &in_filter, Vector<Entity *> &in_select_candidates) {
	if (!in_item) {
		return;
	}

	Entity *node = get_entity_or_null(EntityPath(in_item->get_metadata(0)));
	if (node && !in_filter.is_empty() && String(node->get_name()).containsn(in_filter)) {
		in_select_candidates.push_back(node);
	}
	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		_pick_track_select_recursive(child, in_filter, in_select_candidates);
	}
}

void AnimationTrackEditor::_pick_track_filter_text_changed(const String &in_newtext) {
	const String filter = pick_track->get_filter_line_edit()->get_text();
	Vector<Entity *> matches;
	_pick_track_select_recursive(pick_track->get_scene_tree()->get_scene_tree()->get_root(), filter, matches);

	Vector<String> names;
	for (const Entity *match : matches) {
		names.push_back(match->get_name());
	}
	const int best = AnimationInsertRules::pick_search_result(names, filter);
	pick_track->get_scene_tree()->set_selected(best == -1 ? nullptr : matches[best]);
}

/**************************************************************************/
/*  animation_marker_key_edit.cpp                                         */

#include "core/object/class_registry.h"
#include "editor/animation/animation_key_history.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_undo_redo_manager.h"

namespace {

constexpr const char *COLOR_PROPERTY = "color";

} //namespace

void AnimationMarkerKeyEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("_hide_script_from_inspector"), &AnimationMarkerKeyEdit::_hide_script_from_inspector);
	ClassRegistry::bind_method(D_METHOD("_hide_metadata_from_inspector"), &AnimationMarkerKeyEdit::_hide_metadata_from_inspector);
	ClassRegistry::bind_method(D_METHOD("_dont_undo_redo"), &AnimationMarkerKeyEdit::_dont_undo_redo);
	ClassRegistry::bind_method(D_METHOD("_is_read_only"), &AnimationMarkerKeyEdit::_is_read_only);
	ClassRegistry::bind_method(D_METHOD("_set_marker_name"), &AnimationMarkerKeyEdit::_set_marker_name);
}

float AnimationMarkerKeyEdit::get_time() const {
	return animation->get_marker_time(marker_name);
}

void AnimationMarkerKeyEdit::_set_marker_name(const StringName &in_name_arg) {
	marker_name = in_name_arg;
}

bool AnimationMarkerKeyEdit::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg != COLOR_PROPERTY) {
		return false;
	}

	const Color color = in_value;
	const Color previous = animation->get_marker_color(marker_name);
	if (color == previous) {
		return true;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Edit Marker Color"), UndoRedo::MERGE_ENDS);
	history->add_do_method(animation.ptr(), "set_marker_color", marker_name, color);
	history->add_undo_method(animation.ptr(), "set_marker_color", marker_name, previous);
	AnimationKeyHistory::add_queue_redraw(history, marker_edit);
	history->commit_action();
	return true;
}

bool AnimationMarkerKeyEdit::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "name") {
		out_ret = marker_name;
		return true;
	}
	if (in_name_arg == COLOR_PROPERTY) {
		out_ret = animation->get_marker_color(marker_name);
		return true;
	}
	return false;
}

void AnimationMarkerKeyEdit::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (animation.is_null()) {
		return;
	}

	// The name is shown but cannot be edited here, since names have to stay unique.
	in_list_arg->push_back(PropertyInfo(Variant::STRING_NAME, "name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_EDITOR));
	in_list_arg->push_back(PropertyInfo(Variant::COLOR, COLOR_PROPERTY, PROPERTY_HINT_COLOR_NO_ALPHA));
}

void AnimationMultiMarkerKeyEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("_hide_script_from_inspector"), &AnimationMultiMarkerKeyEdit::_hide_script_from_inspector);
	ClassRegistry::bind_method(D_METHOD("_hide_metadata_from_inspector"), &AnimationMultiMarkerKeyEdit::_hide_metadata_from_inspector);
	ClassRegistry::bind_method(D_METHOD("_dont_undo_redo"), &AnimationMultiMarkerKeyEdit::_dont_undo_redo);
	ClassRegistry::bind_method(D_METHOD("_is_read_only"), &AnimationMultiMarkerKeyEdit::_is_read_only);
}

bool AnimationMultiMarkerKeyEdit::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg != COLOR_PROPERTY) {
		return false;
	}

	const Color color = in_value;
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Multi Edit Marker Color"), UndoRedo::MERGE_ENDS);
	for (const StringName &name : marker_names) {
		history->add_do_method(animation.ptr(), "set_marker_color", name, color);
		history->add_undo_method(animation.ptr(), "set_marker_color", name, animation->get_marker_color(name));
	}
	AnimationKeyHistory::add_queue_redraw(history, marker_edit);
	history->commit_action();
	return true;
}

bool AnimationMultiMarkerKeyEdit::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg != COLOR_PROPERTY) {
		return false;
	}
	// The first marker stands for the whole selection.
	out_ret = animation->get_marker_color(marker_names[0]);
	return true;
}

void AnimationMultiMarkerKeyEdit::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (animation.is_valid()) {
		in_list_arg->push_back(PropertyInfo(Variant::COLOR, COLOR_PROPERTY, PROPERTY_HINT_COLOR_NO_ALPHA));
	}
}

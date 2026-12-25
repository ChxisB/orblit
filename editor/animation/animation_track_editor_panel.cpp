/**************************************************************************/
/*  animation_track_editor_panel.cpp                                      */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_rules.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tree.h"

void AnimationTrackEditor::register_members() {
	ClassRegistry::bind_method("_track_grab_focus", &AnimationTrackEditor::_track_grab_focus);
	ClassRegistry::bind_method("_redraw_tracks", &AnimationTrackEditor::_redraw_tracks);
	ClassRegistry::bind_method("_clear_selection_for_anim", &AnimationTrackEditor::_clear_selection_for_anim);
	ClassRegistry::bind_method("_select_at_anim", &AnimationTrackEditor::_select_at_anim);
	ClassRegistry::bind_method("_clear_selection", &AnimationTrackEditor::_clear_selection);

	ClassRegistry::bind_method(D_METHOD("_bezier_track_set_key_handle_mode", "animation", "track_idx", "key_idx", "key_handle_mode", "key_handle_set_mode"), &AnimationTrackEditor::_bezier_track_set_key_handle_mode, DEFVAL(Animation::HANDLE_SET_MODE_NONE));
	ClassRegistry::bind_method(D_METHOD("_bezier_track_set_key_handle_mode_at_time", "animation", "track_idx", "time", "key_handle_mode", "key_handle_set_mode"), &AnimationTrackEditor::_bezier_track_set_key_handle_mode_at_time, DEFVAL(Animation::HANDLE_SET_MODE_NONE));

	const auto add_float_signal = [](const char *in_signal, const char *in_argument) {
		ADD_SIGNAL(MethodInfo(in_signal, PropertyInfo(Variant::FLOAT, in_argument)));
	};
	ADD_SIGNAL(MethodInfo("timeline_changed", PropertyInfo(Variant::FLOAT, "position"), PropertyInfo(Variant::BOOL, "timeline_only"), PropertyInfo(Variant::BOOL, "update_position_only")));
	ADD_SIGNAL(MethodInfo("keying_changed"));
	add_float_signal("animation_len_changed", "len");
	add_float_signal("animation_step_changed", "step");
}

void AnimationTrackEditor::add_track_edit_plugin(const Ref<AnimationTrackEditPlugin> &in_plugin) {
	if (!track_edit_plugins.has(in_plugin)) {
		track_edit_plugins.push_back(in_plugin);
	}
}

void AnimationTrackEditor::remove_track_edit_plugin(const Ref<AnimationTrackEditPlugin> &in_plugin) {
	track_edit_plugins.erase(in_plugin);
}

void AnimationTrackEditor::set_root(Entity *in_root) {
	// The root can leave the stage without telling the editor, so the editor listens for it.
	const Callable on_exit = member_callable(this, &AnimationTrackEditor::_root_removed);
	if (root) {
		root->disconnect(SCENE_NAME(stage_exiting), on_exit);
	}
	root = in_root;
	if (root) {
		root->connect(SCENE_NAME(stage_exiting), on_exit, CONNECT_ONE_SHOT);
	}
	_update_tracks();
}

void AnimationTrackEditor::_root_removed() {
	root = nullptr;
}

void AnimationTrackEditor::update_keying() {
	bool can_key = false;
	if (is_visible_in_stage() && animation.is_valid()) {
		const Object *edited = InspectorDock::get_inspector_singleton()->get_edited_object();
		can_key = Object::cast_to<Entity>(edited) || Object::cast_to<MultiEntityEdit>(edited);
	}
	if (can_key == keying) {
		return;
	}

	keying = can_key;
	emit_signal(CACHED_NAME("keying_changed"));
}

bool AnimationTrackEditor::can_add_reset_key() const {
	if (is_global_library_read_only()) {
		return false;
	}
	for (const KeyValue<SelectedKey, KeyInfo> &entry : selection) {
		if (AnimationTrackRules::is_resettable(animation->track_get_type(entry.key.track))) {
			return true;
		}
	}
	return false;
}

void AnimationTrackEditor::show_inactive_player_warning(bool in_show) {
	inactive_player_warning->set_visible(in_show);
}

void AnimationTrackEditor::show_dummy_player_warning(bool in_show) {
	dummy_player_warning->set_visible(in_show);
}

void AnimationTrackEditor::_show_imported_anim_warning() {
	// The text stays on one line, because the translation extractor cannot read a string that spans lines.
	EditorNode::get_singleton()->show_warning(TTR("This animation belongs to an imported scene, so changes to imported tracks will not be saved.\n\nTo modify this animation, navigate to the scene's Advanced Import settings and select the animation.\nSome options, including looping, are available here. To add custom tracks, enable \"Save To File\" and\n\"Keep Custom Tracks\"."));
}

void AnimationTrackEditor::_show_dummy_player_warning() {
	EditorNode::get_singleton()->show_warning(TTR("Some AnimationPlayerEditor options are disabled since this is the dummy AnimationPlayer for preview.\n\nThe dummy player is forced active, non-deterministic, and doesn't have the root motion track. Furthermore, the original node is temporarily inactive."));
}

void AnimationTrackEditor::_show_inactive_player_warning() {
	EditorNode::get_singleton()->show_warning(TTR("AnimationPlayer is inactive. The playback will not be processed."));
}

void AnimationTrackEditor::popup_read_only_dialog() {
	read_only_dialog->popup_centered(Size2(200, 100) * EDSCALE);
}

void AnimationTrackEditor::_select_all_tracks_for_copy() {
	TreeItem *first = track_copy_select->get_root()->get_first_child();
	if (!first) {
		return;
	}

	// One unchecked track makes the button check everything. Otherwise it clears everything.
	bool all_checked = true;
	for (TreeItem *item = first; item; item = item->get_next()) {
		all_checked = all_checked && item->is_checked(0);
	}
	for (TreeItem *item = first; item; item = item->get_next()) {
		item->set_checked(0, !all_checked);
	}
}

bool AnimationTrackEditor::is_read_only() const {
	return read_only;
}

Ref<Animation> AnimationTrackEditor::get_current_animation() const {
	return animation;
}

Entity *AnimationTrackEditor::get_root() const {
	return root;
}

bool AnimationTrackEditor::has_keying() const {
	return keying;
}

void AnimationTrackEditor::cleanup() {
	set_animation(Ref<Animation>(), read_only);
}

bool AnimationTrackEditor::is_marker_selected(const StringName &in_marker) const {
	return marker_edit->is_marker_selected(in_marker);
}

PackedStringArray AnimationTrackEditor::get_selected_section() const {
	return marker_edit->get_selected_section();
}

float AnimationTrackEditor::get_marker_moving_selection_offset() const {
	return marker_edit->get_moving_selection_offset();
}

bool AnimationTrackEditor::is_marker_moving_selection() const {
	return marker_edit->is_moving_selection();
}

void AnimationTrackEditor::_on_filter_updated(const String &in_filter) {
	emit_signal(CACHED_NAME("filter_changed"));
}

void AnimationTrackEditor::_timeline_changed(float in_new_pos, bool in_timeline_only) {
	emit_signal(CACHED_NAME("timeline_changed"), in_new_pos, in_timeline_only, false);
}

void AnimationTrackEditor::set_anim_pos(float in_pos_arg) {
	timeline->set_play_position(in_pos_arg);
	marker_edit->set_play_position(in_pos_arg);
	for (AnimationTrackEdit *track_edit : track_edits) {
		track_edit->set_play_position(in_pos_arg);
	}
	_redraw_groups();
	bezier_edit->set_play_position(in_pos_arg);
	emit_signal(CACHED_NAME("timeline_changed"), in_pos_arg, true, true);
}

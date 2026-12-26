/**************************************************************************/
/*  animation_track_editor_insert.cpp                                     */

#include "core/input/input.h"
#include "core/io/file_access.h"
#include "editor/animation/animation_insert_rules.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/settings/editor_settings.h"
#include "scene/animation/animation_player.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

void AnimationTrackEditor::make_insert_queue() {
	insert_data.clear();
	insert_queue = true;
}

bool AnimationTrackEditor::_is_reset_blocked() const {
	if (is_global_library_read_only()) {
		return true;
	}
	// The RESET animation itself never gets reset tracks.
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	return player->has_animation(SCENE_NAME(RESET)) && player->get_animation(SCENE_NAME(RESET)) == animation;
}

void AnimationTrackEditor::_ask_insert_confirmation(const AnimationInsertRules::InsertSummary &in_summary, bool in_reset_allowed, bool in_confirm_setting) {
	insert_confirm_text->set_text(AnimationInsertRules::get_insert_dialog_text(in_summary, in_confirm_setting));
	insert_confirm_bezier->set_visible(in_summary.all_bezier);
	insert_confirm_reset->set_visible(in_reset_allowed);

	insert_confirm->set_ok_button_text(TTR("Create"));
	insert_confirm->popup_centered();
}

AnimationInsertRules::InsertSummary AnimationTrackEditor::_summarize_insert_queue() const {
	Vector<AnimationInsertRules::InsertCandidate> candidates;
	for (const InsertData &to_insert : insert_data) {
		AnimationInsertRules::InsertCandidate candidate;
		candidate.type = to_insert.type;
		candidate.value_type = to_insert.value.get_type();
		candidate.creates_track = to_insert.track_idx == -1;
		candidate.query = to_insert.query;
		candidates.push_back(candidate);
	}
	return AnimationInsertRules::summarize_inserts(candidates);
}

void AnimationTrackEditor::_insert_queued(const AnimationInsertRules::InsertSummary &in_summary) {
	const bool reset_allowed = !_is_reset_blocked() && in_summary.any_resettable;
	_insert_track(reset_allowed && GET_EDITOR_SETTING("editors/animation/default_create_reset_tracks"), in_summary.all_bezier && GET_EDITOR_SETTING("editors/animation/default_create_bezier_tracks"));
}

void AnimationTrackEditor::record_insert_queue() {
	// An empty queue would leave an empty step in the undo history.
	if (!insert_data.is_empty()) {
		_insert_queued(_summarize_insert_queue());
	}
	insert_queue = false;
}

void AnimationTrackEditor::commit_insert_queue() {
	const AnimationInsertRules::InsertSummary summary = _summarize_insert_queue();
	const bool reset_allowed = !_is_reset_blocked() && summary.any_resettable;

	const bool confirm_setting = GET_EDITOR_SETTING("editors/animation/confirm_insert_track");
	if (AnimationInsertRules::needs_insert_confirmation(Input::get_singleton()->is_key_pressed(Key::SHIFT), confirm_setting, summary.new_track_count)) {
		_ask_insert_confirmation(summary, reset_allowed, confirm_setting);
	} else {
		_insert_queued(summary);
	}

	insert_queue = false;
}

void AnimationTrackEditor::_query_insert(const InsertData &in_id_arg) {
	// The dialog already blocks this. The check is a safeguard.
	RETURN_IF_EDITOR_MSG(read_only, "Animation is read-only.");

	if (!insert_queue) {
		insert_data.clear();
	}

	for (const InsertData &queued : insert_data) {
		// A track is created once per frame, however many times it is asked for.
		if (queued.path == in_id_arg.path && queued.type == in_id_arg.type) {
			return;
		}
	}
	insert_data.push_back(in_id_arg);

	if (!insert_queue) {
		commit_insert_queue();
	}
}

void AnimationTrackEditor::_insert_track(bool in_reset_wanted, bool in_create_beziers) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Insert Key"));

	Ref<Animation> reset_anim;
	if (in_reset_wanted) {
		reset_anim = _create_and_get_reset_animation();
	}

	TrackIndices next_tracks(animation.ptr(), reset_anim.ptr());
	bool advance = false;
	while (insert_data.size()) {
		const InsertData &to_insert = insert_data.front()->get();
		advance = advance || to_insert.advance;
		next_tracks = _confirm_insert(to_insert, next_tracks, in_reset_wanted, reset_anim, in_create_beziers);
		insert_data.pop_front();
	}
	history->commit_action();

	if (advance) {
		_edit_menu_pressed(EDIT_GOTO_NEXT_STEP_TIMELINE_ONLY);
	}
}

void AnimationTrackEditor::_confirm_insert_list() {
	const bool create_reset = insert_confirm_reset->is_visible() && insert_confirm_reset->is_pressed();
	_insert_track(create_reset, insert_confirm_bezier->is_pressed());
}

String AnimationTrackEditor::_make_transform_track_path(Entity3D *in_node, const String &in_sub) const {
	String path = String(root->get_path_to(in_node, true));
	if (!in_sub.is_empty()) {
		path += ":" + in_sub;
	}
	return path;
}

int AnimationTrackEditor::_find_last_track(const EntityPath &in_path, Animation::TrackType in_type) const {
	int found = -1;
	for (int i = 0; i < animation->get_track_count(); i++) {
		if (animation->track_get_path(i) == in_path && animation->track_get_type(i) == in_type) {
			found = i;
		}
	}
	return found;
}

void AnimationTrackEditor::insert_transform_3d_key(Entity3D *in_node_arg, const String &in_sub, const Animation::TrackType in_type_arg, const Variant &in_value) {
	if (read_only) {
		popup_read_only_dialog();
		return;
	}

	RETURN_IF_NULL(root);
	const bool is_transform_type = in_type_arg == Animation::TYPE_POSITION_3D || in_type_arg == Animation::TYPE_ROTATION_3D || in_type_arg == Animation::TYPE_SCALE_3D;
	if (!is_transform_type) {
		return;
	}
	if (!keying || animation.is_null()) {
		return;
	}

	const EntityPath path = _make_transform_track_path(in_node_arg, in_sub);

	InsertData to_insert;
	to_insert.path = path;
	// TRANSLATORS: This describes the target of new animation track, will be inserted into another string.
	to_insert.query = vformat(TTR("node '%s'"), in_node_arg->get_name());
	to_insert.advance = false;
	to_insert.track_idx = _find_last_track(path, in_type_arg);
	to_insert.value = in_value;
	to_insert.type = in_type_arg;
	_query_insert(to_insert);
}

bool AnimationTrackEditor::has_transform_3d_track(Entity3D *in_node_arg, const String &in_sub, const Animation::TrackType in_type_arg) {
	RETURN_VALUE_IF_NULL(root, false);
	if (!keying || animation.is_null()) {
		return false;
	}
	return animation->find_track(_make_transform_track_path(in_node_arg, in_sub), in_type_arg) >= 0;
}

int AnimationTrackEditor::_find_animation_track(const String &in_path) const {
	for (int i = 0; i < animation->get_track_count(); i++) {
		if (in_path == String(animation->track_get_path(i)) && animation->track_get_type(i) == Animation::TYPE_ANIMATION) {
			return i;
		}
	}
	return -1;
}

void AnimationTrackEditor::_insert_animation_key(EntityPath in_path, const Variant &in_value) {
	if (read_only) {
		popup_read_only_dialog();
		return;
	}

	// An animation property always goes to an animation track.
	const String path = String(in_path);
	InsertData to_insert;
	to_insert.path = path;
	to_insert.track_idx = _find_animation_track(path);
	to_insert.value = in_value;
	to_insert.type = Animation::TYPE_ANIMATION;
	// TRANSLATORS: This describes the target of new animation track, will be inserted into another string.
	to_insert.query = TTR("animation");
	to_insert.advance = false;
	_query_insert(to_insert);
}

bool AnimationTrackEditor::_queue_existing_track_inserts(const EntityPath &in_path, const String &in_property, const Variant &in_value, bool in_advance) {
	bool queued = false;
	for (int i = 0; i < animation->get_track_count(); i++) {
		const Animation::TrackType type = animation->track_get_type(i);

		InsertData to_insert;
		to_insert.track_idx = i;
		to_insert.advance = in_advance;
		to_insert.type = type;
		if (type == Animation::TYPE_VALUE && animation->track_get_path(i) == in_path) {
			to_insert.path = in_path;
			to_insert.value = in_value;
			// TRANSLATORS: This describes the target of new animation track, will be inserted into another string.
			to_insert.query = vformat(TTR("property '%s'"), in_property);
		} else if (type == Animation::TYPE_BEZIER && AnimationInsertRules::get_bezier_component(String(animation->track_get_path(i)), String(in_path), in_value, to_insert.value)) {
			to_insert.path = animation->track_get_path(i);
			to_insert.query = vformat(TTR("property '%s'"), in_property);
		} else {
			continue;
		}
		_query_insert(to_insert);
		queued = true;
	}
	return queued;
}

void AnimationTrackEditor::insert_node_value_key(Entity *in_node_arg, const String &in_property, bool in_only_if_exists, bool in_advance) {
	if (read_only) {
		popup_read_only_dialog();
		return;
	}
	RETURN_IF_NULL(root);

	String path = String(root->get_path_to(in_node_arg, true));
	const Vector<StringName> subpath = EntityPath(in_property).get_as_property_path().get_subnames();
	const Variant value = in_node_arg->get_indexed(subpath);

	if (Object::cast_to<AnimationPlayer>(in_node_arg) && in_property == "current_animation") {
		if (in_node_arg == AnimationPlayerEditor::get_singleton()->get_player()) {
			EditorNode::get_singleton()->show_warning(TTR("AnimationPlayer can't animate itself, only other players."));
			return;
		}
		_insert_animation_key(path, value);
		return;
	}

	// A property inside a sub-resource is reached through the inspected path.
	EditorSelectionHistory *history = EditorNode::get_singleton()->get_editor_selection_history();
	for (int i = 1; i < history->get_path_size(); i++) {
		const String property = history->get_path_property(i);
		RETURN_IF(property.is_empty());
		path += ":" + property;
	}
	const EntityPath property_path = path + ":" + in_property;

	const bool queued = _queue_existing_track_inserts(property_path, in_property, value, in_advance);
	if (queued || in_only_if_exists) {
		return;
	}
	_queue_new_value_track(property_path, in_property, value, in_advance);
}

void AnimationTrackEditor::_queue_new_value_track(const EntityPath &in_path, const String &in_property, const Variant &in_value, bool in_advance) {
	InsertData to_insert;
	to_insert.path = in_path;
	to_insert.track_idx = -1;
	to_insert.value = in_value;
	to_insert.type = Animation::TYPE_VALUE;
	to_insert.query = vformat(TTR("property '%s'"), in_property);
	to_insert.advance = in_advance;
	_query_insert(to_insert);
}

// A node that already has 3D position, rotation or scale tracks keeps using them.
bool AnimationTrackEditor::_record_transform_3d(Entity *in_node, const String &in_property) {
	Entity3D *spatial = Object::cast_to<Entity3D>(in_node);
	if (!spatial) {
		return false;
	}

	Animation::TrackType type = Animation::TYPE_POSITION_3D;
	Variant value = spatial->get_position();
	if (in_property == "rotation") {
		type = Animation::TYPE_ROTATION_3D;
		value = spatial->get_basis().get_rotation_quaternion();
	} else if (in_property == "scale") {
		type = Animation::TYPE_SCALE_3D;
		value = spatial->get_scale();
	} else if (in_property != "position") {
		return false;
	}

	if (!has_transform_3d_track(spatial, "", type)) {
		return false;
	}
	insert_transform_3d_key(spatial, "", type, value);
	return true;
}

void AnimationTrackEditor::record_value(Entity *in_node, const String &in_property) {
	RETURN_IF_NULL(root);
	if (_record_transform_3d(in_node, in_property)) {
		return;
	}

	const Vector<StringName> subpath = EntityPath(in_property).get_as_property_path().get_subnames();
	const Variant value = in_node->get_indexed(subpath);
	const EntityPath path = String(root->get_path_to(in_node, true)) + ":" + in_property;
	if (!_queue_existing_track_inserts(path, in_property, value, false)) {
		_queue_new_value_track(path, in_property, value, false);
	}
}

void AnimationTrackEditor::insert_value_key(const String &in_property, bool in_advance) {
	if (read_only) {
		popup_read_only_dialog();
		return;
	}

	EditorSelectionHistory *history = EditorNode::get_singleton()->get_editor_selection_history();
	RETURN_IF_NULL(root);
	RETURN_IF(history->get_path_size() == 0);
	Object *edited = ObjectRegistry::get_instance(history->get_path_object(0));

	Vector<Entity *> nodes;
	const Ref<MultiEntityEdit> multi_edit(edited);
	if (multi_edit.is_valid()) {
		Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
		RETURN_IF_NULL(edited_scene);
		for (int i = 0; i < multi_edit->get_entity_count(); ++i) {
			nodes.push_back(edited_scene->get_entity(multi_edit->get_entity(i)));
		}
	} else {
		Entity *node = Object::cast_to<Entity>(edited);
		RETURN_IF_NULL(node);
		nodes.push_back(node);
	}

	// One queue for all nodes, so a single dialog or undo step covers them.
	make_insert_queue();
	for (Entity *node : nodes) {
		insert_node_value_key(node, in_property, false, in_advance);
	}
	commit_insert_queue();
}

bool AnimationTrackEditor::is_global_library_read_only() const {
	AnimationMixer *mixer = AnimationPlayerEditor::get_singleton()->fetch_mixer_for_library();
	if (!mixer || !mixer->has_animation_library("")) {
		return false;
	}
	const Ref<AnimationLibrary> library = mixer->get_animation_library("");
	if (library.is_null()) {
		return false;
	}

	String base = library->get_path();
	const int resource_part = base.find("::");
	if (resource_part != -1) {
		base = base.substr(0, resource_part);
	}
	// A library that comes from an imported scene is regenerated, so edits to it would be lost.
	return FileAccess::exists(base + ".import");
}

Ref<Animation> AnimationTrackEditor::_create_and_get_reset_animation() {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	AnimationPlayer *player = player_editor->get_player();
	if (player->has_animation(SCENE_NAME(RESET))) {
		return player->get_animation(SCENE_NAME(RESET));
	}

	Ref<AnimationLibrary> library;
	AnimationMixer *mixer = player_editor->fetch_mixer_for_library();
	if (mixer && mixer->has_animation_library("")) {
		library = mixer->get_animation_library("");
	} else if (mixer) {
		library.instantiate();
		mixer->add_animation_library("", library);
	}

	Ref<Animation> reset_anim;
	reset_anim.instantiate();
	reset_anim->set_length(ANIM_MIN_LENGTH);

	// The animation is added with the action, so undo takes it out again.
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_method(library.ptr(), "add_animation", SCENE_NAME(RESET), reset_anim);
	history->add_do_method(player_editor, "_animation_player_changed", player);
	history->add_undo_method(library.ptr(), "remove_animation", SCENE_NAME(RESET));
	history->add_undo_method(player_editor, "_animation_player_changed", player);
	return reset_anim;
}

PropertyInfo AnimationTrackEditor::_find_hint_for_track(int in_idx_arg, EntityPath &out_base_path, Variant *out_current_val) {
	out_base_path = EntityPath();
	RETURN_VALUE_IF(animation.is_null(), PropertyInfo());
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, animation->get_track_count(), PropertyInfo());
	if (!root) {
		return PropertyInfo();
	}

	const EntityPath path = animation->track_get_path(in_idx_arg);
	if (!root->has_entity_and_resource(path)) {
		return PropertyInfo();
	}

	Ref<Resource> resource;
	Vector<StringName> leftover_path;
	Entity *node = root->get_entity_and_resource(path, resource, leftover_path, true);
	if (node) {
		out_base_path = node->get_path();
	}

	// The property lives on the resource if the path ends inside one, otherwise on the node.
	Object *owner = resource.is_valid() ? static_cast<Object *>(resource.ptr()) : static_cast<Object *>(node);
	if (leftover_path.is_empty()) {
		if (out_current_val && owner) {
			*out_current_val = owner;
		}
		return PropertyInfo();
	}

	Variant property_owner;
	if (owner) {
		property_owner = owner;
		if (out_current_val) {
			*out_current_val = owner->get_indexed(leftover_path);
		}
	}
	if (property_owner.is_null()) {
		PRINT_WARNING(vformat("Could not determine track hint for '%s:%s' because its base property is null.", String(path.get_concatenated_names()), String(path.get_concatenated_subnames())));
		return PropertyInfo();
	}

	List<PropertyInfo> properties;
	property_owner.get_property_list(&properties);
	const StringName &wanted = leftover_path[leftover_path.size() - 1];
	for (const PropertyInfo &info : properties) {
		if (info.name == wanted) {
			return info;
		}
	}
	return PropertyInfo();
}

AnimationTrackEditor::NewTrackOptions AnimationTrackEditor::_get_new_track_options(const EntityPath &in_path) {
	NewTrackOptions options;

	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	if (player->has_animation(SCENE_NAME(RESET))) {
		// A track that the RESET animation already has decides how new keys on it behave.
		const Ref<Animation> reset_anim = player->get_animation(SCENE_NAME(RESET));
		int reset_track = reset_anim->find_track(in_path, Animation::TYPE_VALUE);
		if (reset_track >= 0) {
			options.update_mode = reset_anim->value_track_get_update_mode(reset_track);
		} else {
			reset_track = reset_anim->find_track(in_path, Animation::TYPE_BEZIER);
		}
		if (reset_track >= 0) {
			options.interpolation = reset_anim->track_get_interpolation_type(reset_track);
			options.loop_wrap = reset_anim->track_get_interpolation_loop_wrap(reset_track);
			return options;
		}
	}

	if (AnimationInsertRules::is_continuous_value_type(_probe_property_hint(in_path).type)) {
		options.update_mode = Animation::UPDATE_CONTINUOUS;
	}
	return options;
}

// The hint is only known for a track that exists, so a track is added for a moment and taken out again.
PropertyInfo AnimationTrackEditor::_probe_property_hint(const EntityPath &in_path) {
	const int probe_track = animation->get_track_count();
	animation->add_track(Animation::TYPE_VALUE);
	animation->track_set_path(probe_track, in_path);

	EntityPath base_path;
	const PropertyInfo hint = _find_hint_for_track(probe_track, base_path);
	animation->remove_track(probe_track);
	return hint;
}

void AnimationTrackEditor::_queue_new_track(const InsertData &in_data, const NewTrackOptions &in_options) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *anim = animation.ptr();
	history->add_do_method(anim, "add_track", in_data.type);
	history->add_do_method(anim, "track_set_path", in_data.track_idx, in_data.path);
	history->add_do_method(anim, "track_set_interpolation_type", in_data.track_idx, in_options.interpolation);
	history->add_do_method(anim, "track_set_interpolation_loop_wrap", in_data.track_idx, in_options.loop_wrap);
	if (in_data.type == Animation::TYPE_VALUE) {
		history->add_do_method(anim, "value_track_set_update_mode", in_data.track_idx, in_options.update_mode);
	}
}

Variant AnimationTrackEditor::_make_insert_value(const InsertData &in_data, float in_time) {
	switch (in_data.type) {
		case Animation::TYPE_BEZIER:
			return _make_bezier_insert_value(in_data, in_time);
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
		case Animation::TYPE_BLEND_SHAPE:
		case Animation::TYPE_VALUE:
		case Animation::TYPE_AUDIO:
		case Animation::TYPE_ANIMATION:
			return in_data.value;
		default:
			// Method keys come from the method picker, not from the insert queue.
			ASSERT_IN_DEV_BUILD(false);
			return Variant();
	}
}

// A bezier key keeps its handles when only its value changes.
Variant AnimationTrackEditor::_make_bezier_insert_value(const InsertData &in_data, float in_time) {
	int existing = -1;
	if (in_data.track_idx < animation->get_track_count()) {
		existing = animation->track_find_key(in_data.track_idx, in_time, Animation::FIND_MODE_APPROX);
	}
	bezier_edit_icon->set_disabled(false);
	if (existing == -1) {
		return animation->make_default_bezier_key(in_data.value);
	}
	Array key = animation->track_get_key_value(in_data.track_idx, existing);
	key[0] = in_data.value;
	return key;
}

void AnimationTrackEditor::_queue_insert_key(const InsertData &in_data, float in_time, const Variant &in_value, bool in_track_is_new) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *anim = animation.ptr();
	history->add_do_method(anim, "track_insert_key", in_data.track_idx, in_time, in_value);
	if (in_data.type == Animation::TYPE_BEZIER) {
		history->add_do_method(this, "_bezier_track_set_key_handle_mode_at_time", anim, in_data.track_idx, in_time, (Animation::HandleMode)bezier_key_mode->get_selected_id(), Animation::HANDLE_SET_MODE_AUTO);
	}

	if (in_track_is_new) {
		// Undo only needs to remove the track.
		history->add_undo_method(this, "_clear_selection", false);
		history->add_undo_method(anim, "remove_track", animation->get_track_count());
		return;
	}

	history->add_undo_method(anim, "track_remove_key_at_time", in_data.track_idx, in_time);
	const int existing = animation->track_find_key(in_data.track_idx, in_time, Animation::FIND_MODE_APPROX);
	if (existing != -1) {
		history->add_undo_method(anim, "track_insert_key", in_data.track_idx, in_time, animation->track_get_key_value(in_data.track_idx, existing), float(animation->track_get_key_transition(in_data.track_idx, existing)));
	}
}

bool AnimationTrackEditor::_queue_reset_track(const InsertData &in_data, const NewTrackOptions &in_options, int in_reset_track, const Ref<Animation> &in_reset_anim) {
	Animation *reset_anim = in_reset_anim.ptr();
	for (int i = 0; i < reset_anim->get_track_count(); i++) {
		if (reset_anim->track_get_path(i) == in_data.path) {
			return false;
		}
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_method(reset_anim, "add_track", in_data.type);
	history->add_do_method(reset_anim, "track_set_path", in_reset_track, in_data.path);
	if (in_data.type == Animation::TYPE_VALUE) {
		history->add_do_method(reset_anim, "value_track_set_update_mode", in_reset_track, in_options.update_mode);
	}
	history->add_do_method(reset_anim, "track_set_interpolation_type", in_reset_track, in_options.interpolation);
	history->add_do_method(reset_anim, "track_insert_key", in_reset_track, 0.0f, in_data.value);
	history->add_undo_method(reset_anim, "remove_track", reset_anim->get_track_count());
	return true;
}

AnimationTrackEditor::TrackIndices AnimationTrackEditor::_confirm_insert(InsertData in_id_arg, TrackIndices in_next_tracks, bool in_reset_wanted, Ref<Animation> in_reset_anim, bool in_create_beziers) {
	const bool create_normal_track = in_id_arg.track_idx < 0;
	const bool create_reset_track = in_reset_wanted && AnimationTrackRules::is_resettable(in_id_arg.type);

	NewTrackOptions options;
	const bool is_value_or_bezier = in_id_arg.type == Animation::TYPE_VALUE || in_id_arg.type == Animation::TYPE_BEZIER;
	if ((create_normal_track || create_reset_track) && is_value_or_bezier) {
		options = _get_new_track_options(in_id_arg.path);
	}

	if (create_normal_track && in_create_beziers) {
		bool valid = false;
		const Vector<String> subindices = AnimationInsertRules::get_bezier_subindices(in_id_arg.value.get_type(), valid);
		if (valid) {
			// A value that has components becomes one bezier track per component.
			for (const String &suffix : subindices) {
				InsertData part = in_id_arg;
				part.type = Animation::TYPE_BEZIER;
				part.value = suffix.is_empty() ? in_id_arg.value : in_id_arg.value.get(suffix.substr(1));
				part.path = String(in_id_arg.path) + suffix;
				in_next_tracks = _confirm_insert(part, in_next_tracks, in_reset_wanted, in_reset_anim, false);
			}
			return in_next_tracks;
		}
	}

	if (create_normal_track) {
		in_id_arg.track_idx = in_next_tracks.normal;
		_queue_new_track(in_id_arg, options);
	}

	const float time = in_id_arg.time == FLT_MAX ? timeline->get_play_position() : in_id_arg.time;
	const Variant value = _make_insert_value(in_id_arg, time);
	_queue_insert_key(in_id_arg, time, value, create_normal_track);
	if (create_normal_track) {
		in_next_tracks.normal++;
	}

	if (create_reset_track) {
		InsertData reset_data = in_id_arg;
		reset_data.value = value;
		if (_queue_reset_track(reset_data, options, in_next_tracks.reset, in_reset_anim)) {
			in_next_tracks.reset++;
		}
	}
	return in_next_tracks;
}
